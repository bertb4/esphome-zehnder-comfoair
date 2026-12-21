#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace zehnder_comfoair_q
{
    // GETACTIVEERRORS returns a 32-byte payload in five RMI fragments.
    // The bit-to-error interpretation is inferred from the ComfoConnect
    // alarm protocol. Keep the complete raw payload for hardware validation.
    class ActiveErrors
    {
    public:
        enum Result { INCOMPLETE, COMPLETE, INVALID };

        void begin() { received_ = 0; next_index_ = 0; }
        void invalidate() { known_ = false; begin(); }
        bool known() const { return known_; }
        void expire(uint32_t now)
        {
            if (known_ && uint32_t(now - last_read_) >= 130000U)
                known_ = false;
        }

        void set_firmware(uint32_t version)
        {
            // R1.4.0 uses a different mapping from ID 70 onward.
            // Avoid guessing the layout when the version cannot be decoded.
            if (version == 0xc0101000U)
                layout_ = LEGACY;
            else if ((version & 0xc0000000U) == 0xc0000000U &&
                     version > 0xc0101000U && version != 0xffffffffU)
                layout_ = MODERN;
            else
                layout_ = UNKNOWN_LAYOUT;
            firmware_read_ = true;
        }

        bool firmware_read() const { return firmware_read_; }

        Result append(const std::vector<uint8_t> &data, uint32_t now)
        {
            if (data.size() < 2 || data.size() > 8)
                return INVALID;
            const uint8_t index = data[0] & 0x7f;
            const bool last = (data[0] & 0x80) != 0;
            const size_t size = data.size() - 1;
            if (index != next_index_ || received_ + size > pending_.size() ||
                (last ? received_ + size != pending_.size() :
                        size != 7 || received_ + size >= pending_.size()))
                return INVALID;
            for (size_t i = 0; i < size; ++i)
                pending_[received_ + i] = data[i + 1];
            received_ += size;
            ++next_index_;
            if (!last)
                return INCOMPLETE;
            flags_ = pending_;
            known_ = true;
            last_read_ = now;
            begin();
            return COMPLETE;
        }

        unsigned count() const
        {
            unsigned n = 0;
            if (known_)
                for (unsigned id = 0; id < 256; ++id)
                    if (active(id)) ++n;
            return n;
        }

        std::string codes() const { return format(false); }
        std::string messages() const { return format(true); }

        std::string raw() const
        {
            if (!known_) return "Unknown";
            static constexpr char HEX[] = "0123456789ABCDEF";
            std::string out;
            for (auto byte : flags_)
            {
                out += HEX[byte >> 4];
                out += HEX[byte & 15];
            }
            return out;
        }

    private:
        enum Layout { UNKNOWN_LAYOUT, LEGACY, MODERN };
        Layout layout_ = UNKNOWN_LAYOUT;
        bool firmware_read_ = false, known_ = false;
        uint32_t last_read_ = 0;
        std::array<uint8_t, 32> flags_{}, pending_{};
        size_t received_ = 0;
        uint8_t next_index_ = 0;

        bool active(unsigned id) const
        {
            return (flags_[id / 8] & (1U << (id % 8))) != 0;
        }

        // Short diagnostic labels for documented IDs. Unknown IDs are
        // preserved numerically rather than guessed. Refer to protocol docs
        // for full device-specific explanations.
        const char *label(unsigned id) const
        {
            switch (id)
            {
            case 21: return "Critical overheating";
            case 22: return "Heat recovery temperature high";
            case 23: return "Extract temperature sensor fault";
            case 24: return "Extract temperature out of range";
            case 25: return "Exhaust temperature sensor fault";
            case 26: return "Exhaust temperature out of range";
            case 27: return "Outdoor temperature sensor fault";
            case 28: return "Outdoor temperature out of range";
            case 29: return "Preconditioned outdoor sensor fault";
            case 30: return "Preconditioned outdoor temperature out of range";
            case 31: return "Supply temperature sensor fault";
            case 32: return "Supply temperature out of range";
            case 33: return "Commissioning required";
            case 34: return "Front panel open";
            case 35: return "Preheater position incorrect";
            case 37: case 38: return "Preheater fault";
            case 39: return "Extract humidity sensor fault";
            case 41: return "Exhaust humidity sensor fault";
            case 43: return "Outdoor humidity sensor fault";
            case 45: return "Preconditioned outdoor humidity sensor fault";
            case 47: return "Supply humidity sensor fault";
            case 49: return "Exhaust airflow sensor fault";
            case 50: return "Supply airflow sensor fault";
            case 51: case 55: return "Exhaust fan fault";
            case 52: case 56: return "Supply fan fault";
            case 53: return "Exhaust resistance high";
            case 54: return "Supply resistance high";
            case 57: return "Exhaust airflow target not met";
            case 58: return "Supply airflow target not met";
            case 59: return "Preheater temperature target not met";
            case 60: return "Supply temperature target not met";
            case 61: return "Supply temperature too low";
            case 62: return "Airflow balance fault";
            case 63: case 69: return "Postheater disconnected";
            case 64: return "ComfoCool supply temperature fault";
            case 65: return "Room temperature sensor disconnected";
            case 66: return "RF hardware disconnected";
            case 67: return "OPTION_BOX CONNECT ERROR";
            case 68: return "Preheater disconnected";
            default: break;
            }
            if (layout_ == LEGACY)
            {
                if (id >= 70 && id <= 80) id += 4;
                else if (id >= 81 && id <= 86) id += 8;
                else return nullptr;
            }
            else if (layout_ != MODERN)
                return nullptr;
            switch (id)
            {
            case 70: return "Analog input 1 disconnected";
            case 71: return "Analog input 2 disconnected";
            case 72: return "Analog input 3 disconnected";
            case 73: return "Analog input 4 disconnected";
            case 74: return "ComfoHood disconnected";
            case 75: return "ComfoCool disconnected";
            case 76: return "ComfoFond disconnected";
            case 77: return "Internal filter replacement due";
            case 78: return "External filter maintenance due";
            case 79: return "Filter replacement approaching";
            case 80: return "Service mode";
            case 81: return "Preheater communication fault";
            case 82: return "ComfoHood temperature fault";
            case 83: return "Postheater temperature fault";
            case 84: return "ComfoFond outdoor temperature fault";
            case 85: return "Analog input 1 fault";
            case 86: return "Analog input 2 fault";
            case 87: return "Analog input 3 fault";
            case 88: return "Analog input 4 fault";
            case 89: return "Manual bypass";
            case 90: return "ComfoCool overheating";
            case 91: return "ComfoCool compressor fault";
            case 92: return "ComfoCool room temperature sensor fault";
            case 93: return "ComfoCool condenser temperature sensor fault";
            case 94: return "ComfoCool supply temperature sensor fault";
            case 95: return "ComfoHood temperature high";
            case 96: return "ComfoHood active";
            case 99: return "Configuration fault";
            case 100: return "Error analysis in progress";
            case 101: return "ComfoNet communication fault";
            case 102: return "CO2 sensor disconnected";
            case 103: return "Too many CO2 sensors in zone";
            case 104: return "CO2 sensor fault";
            case 105: return "I2C communication fault";
            default: return nullptr;
            }
        }

        std::string format(bool include_labels) const
        {
            if (!known_) return "Unknown";
            const unsigned total = count();
            if (!total) return "None";
            std::string out;
            unsigned included = 0;
            for (unsigned id = 0; id < 256; ++id)
            {
                if (!active(id)) continue;
                std::string entry = std::to_string(id);
                if (include_labels)
                {
                    entry += ": ";
                    const auto *name = label(id);
                    entry += name ? name : "Unknown code";
                }
                // Home Assistant states are limited to 255 characters.
                if (out.size() + entry.size() + 2 > 230)
                    break;
                if (!out.empty()) out += ", ";
                out += entry;
                ++included;
            }
            if (included < total)
                out += " (+" + std::to_string(total - included) + " more)";
            return out;
        }
    };
}
