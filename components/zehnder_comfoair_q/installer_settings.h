#pragma once

#include "active_errors.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace zehnder_comfoair_q
{
    // Serializes explicit installer property changes on a separate RMI client.
    // No persistent writes are scheduled or retried automatically.
    class InstallerSettings
    {
    public:
        enum Property : uint8_t { CO2_TARGET, AWAY, LOW, MEDIUM, HIGH, COUNT };
        struct Frame
        {
            uint32_t id = 0;
            std::vector<uint8_t> data;
        };

        float actual(Property p) const { return p < COUNT && known_[p] ? values_[p] : NAN; }
        const char *status() const { return status_; }
        bool busy() const { return phase_ != IDLE; }

        bool refresh()
        {
            if (busy()) return false;
            target_ = CO2_TARGET;
            current_ = CO2_TARGET;
            phase_ = REFRESH;
            status_ = "Reading";
            return true;
        }

        const ActiveErrors &errors() const { return errors_; }

        bool refresh_errors()
        {
            if (busy()) return false;
            phase_ = errors_.firmware_read() ? READ_ERRORS : ERROR_VERSION;
            return true;
        }

        bool change(Property property, float value)
        {
            if (busy()) return false;
            if (property >= COUNT || !std::isfinite(value) || std::floor(value) != value ||
                value < (property == CO2_TARGET ? 800 : 1) ||
                value > (property == CO2_TARGET ? 1200 : 600))
            {
                status_ = "Invalid value";
                return false;
            }
            target_ = property;
            current_ = property == CO2_TARGET ? CO2_TARGET : AWAY;
            wanted_ = uint16_t(value);
            phase_ = READ_BEFORE_WRITE;
            status_ = "Reading current settings";
            return true;
        }

        Frame tick(uint32_t now)
        {
            errors_.expire(now);
            if (waiting_)
            {
                if (uint32_t(now - sent_at_) < 1500) return {};
                waiting_ = false;
                fail_reply();
                // Wait out late replies after a timeout; no write cooldown.
                quiet_ = true;
                quiet_at_ = now;
            }
            if (quiet_)
            {
                if (uint32_t(now - quiet_at_) < 1500) return {};
                quiet_ = false;
            }
            if (phase_ == IDLE) return {};
            const uint8_t seq = sequence_++ & 3;
            expected_id_ = 0x1f000f41 | (uint32_t(seq) << 17);
            waiting_ = true;
            sent_at_ = now;
            const uint32_t id = 0x1f01007d | (uint32_t(seq) << 17);
            if (phase_ == ERROR_VERSION)
                return {id, {0x01, 0x01, 0x01, 0x10, 0x06}};
            if (phase_ == READ_ERRORS)
            {
                errors_.begin();
                return {id, {0x80, 0x03, 0x01}};
            }
            const auto prop = (phase_ == RANGE || phase_ == WRITE || phase_ == VERIFY) ? target_ : current_;
            const uint8_t unit = prop == CO2_TARGET ? 0x2b : 0x1e;
            const uint8_t address = prop == CO2_TARGET ? 0x05 : uint8_t(prop + 2);
            if (phase_ == WRITE)
            {
                status_ = "Writing";
                return {id, {0x03, unit, 0x01, address, uint8_t(wanted_), uint8_t(wanted_ >> 8)}};
            }
            return {id, {0x01, unit, 0x01, uint8_t(phase_ == RANGE ? 0x20 : 0x10), address}};
        }

        void receive(uint32_t id, const std::vector<uint8_t> &data)
        {
            if (!waiting_) return;
            if (phase_ == READ_ERRORS)
            {
                // In this operation only the matching sequence and client
                // address may return a fragmented RMI payload.
                if ((id & ~0xc000UL) != expected_id_) return;
                if ((id & 0xc000UL) != 0x4000UL)
                {
                    waiting_ = false;
                    errors_.invalidate();
                    phase_ = IDLE;
                    return;
                }
                const auto result = errors_.append(data, sent_at_);
                if (result != ActiveErrors::INCOMPLETE)
                {
                    waiting_ = false;
                    if (result == ActiveErrors::INVALID) errors_.invalidate();
                    phase_ = IDLE;
                }
                return;
            }
            if ((id & ~0x8000UL) != expected_id_) return;
            waiting_ = false;
            if (phase_ == ERROR_VERSION)
            {
                if (!(id & 0x8000) && data.size() == 4)
                {
                    uint32_t version = 0;
                    for (size_t i = 0; i < 4; ++i)
                        version |= uint32_t(data[i]) << (8 * i);
                    errors_.set_firmware(version);
                }
                // Even when the version could not be read, raw IDs remain useful.
                phase_ = READ_ERRORS;
                return;
            }
            if (phase_ == WRITE)
            {
                // A missing or error ACK still requires readback; never resend.
                phase_ = VERIFY;
                status_ = "Verifying";
                return;
            }
            if ((id & 0x8000) || data.size() != (phase_ == RANGE ? 4u : 2u))
            {
                fail_reply();
                return;
            }
            const uint16_t value = decode(data, 0);
            if (phase_ == RANGE)
            {
                const uint16_t maximum = decode(data, 2);
                if (value > maximum || maximum > (target_ == CO2_TARGET ? 10000 : 600) ||
                    wanted_ < value || wanted_ > maximum)
                    finish("Outside device range");
                else
                    phase_ = WRITE;
                return;
            }
            const auto prop = phase_ == VERIFY ? target_ : current_;
            if (value > (prop == CO2_TARGET ? 10000 : 600) || (prop == CO2_TARGET && value < 250))
            {
                fail_reply();
                return;
            }
            values_[prop] = value;
            known_[prop] = true;
            if (phase_ == VERIFY)
            {
                finish(value == wanted_ ? "Verified" : "Not verified");
                return;
            }
            advance_read();
        }

    private:
        enum Phase { IDLE, REFRESH, READ_BEFORE_WRITE, RANGE, WRITE, VERIFY, ERROR_VERSION, READ_ERRORS };
        ActiveErrors errors_;
        Phase phase_ = IDLE;
        Property target_ = CO2_TARGET, current_ = CO2_TARGET;
        std::array<uint16_t, COUNT> values_{};
        std::array<bool, COUNT> known_{};
        bool waiting_ = false, quiet_ = false, refresh_failed_ = false;
        uint8_t sequence_ = 0;
        uint32_t expected_id_ = 0, sent_at_ = 0, quiet_at_ = 0;
        uint16_t wanted_ = 0;
        const char *status_ = "Not read";

        static uint16_t decode(const std::vector<uint8_t> &v, size_t i)
        {
            return uint16_t(v[i]) | (uint16_t(v[i + 1]) << 8);
        }

        void finish(const char *status)
        {
            phase_ = IDLE;
            status_ = status;
            refresh_failed_ = false;
        }

        void advance_read()
        {
            if (phase_ == REFRESH)
            {
                if (current_ == HIGH)
                    finish(refresh_failed_ ? "Incomplete read" : "Settings read");
                else current_ = Property(current_ + 1);
                return;
            }
            if (target_ != CO2_TARGET && current_ != HIGH)
            {
                current_ = Property(current_ + 1);
                return;
            }
            if (values_[target_] == wanted_)
            {
                finish("Unchanged");
                return;
            }
            if (target_ != CO2_TARGET)
            {
                // Preserve commissioning order across all four freshly read presets.
                auto proposed = values_;
                proposed[target_] = wanted_;
                for (uint8_t p = AWAY; p < HIGH; ++p)
                    if (proposed[p] > proposed[p + 1])
                    {
                        finish("Invalid airflow order");
                        return;
                    }
            }
            phase_ = RANGE;
        }

        void fail_reply()
        {
            if (phase_ == ERROR_VERSION)
                phase_ = READ_ERRORS;
            else if (phase_ == READ_ERRORS)
            {
                errors_.invalidate();
                phase_ = IDLE;
            }
            else if (phase_ == WRITE)
            {
                phase_ = VERIFY;
                status_ = "Verifying";
            }
            else if (phase_ == REFRESH)
            {
                known_[current_] = false;
                refresh_failed_ = true;
                advance_read();
            }
            else
            {
                if (phase_ == READ_BEFORE_WRITE) known_[current_] = false;
                if (phase_ == VERIFY) known_[target_] = false;
                finish(phase_ == VERIFY ? "Not verified" : "Read failed");
            }
        }
    };
}
