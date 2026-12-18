#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

namespace zehnder_comfoair_q
{
    // Transport-independent state for the optional ComfoNet CO2 accessory.
    // No persistent writes are needed for sensor samples or heartbeats.
    class Co2Control
    {
    public:
        struct Events
        {
            bool registration = false;
            bool heartbeat = false;
            bool concentration = false;
            bool feedback = false;
            uint16_t ppm = 0;
        };

        void set_enabled(bool enabled)
        {
            if (enabled_ == enabled)
                return;
            enabled_ = enabled;
            running_ = false;
            output_ = NAN;
        }

        bool enabled() const { return enabled_; }
        void set_automatic(bool automatic) { automatic_ = automatic; }

        void set_manual_ppm(float ppm)
        {
            if (std::isfinite(ppm) && ppm >= 400 && ppm <= 1800)
                manual_ppm_ = uint16_t(std::lround(ppm));
        }

        void set_send_interval(float seconds)
        {
            if (std::isfinite(seconds) && seconds >= 2 && seconds <= 30)
                send_interval_ = uint32_t(seconds * 1000);
        }

        void set_heartbeat_interval(float seconds)
        {
            if (std::isfinite(seconds) && seconds >= 1 && seconds <= 2)
                heartbeat_interval_ = uint32_t(seconds * 1000);
        }

        void set_feedback_interval(float seconds)
        {
            if (std::isfinite(seconds) && seconds >= 10 && seconds <= 60)
                feedback_interval_ = uint32_t(seconds * 1000);
        }

        void receive(float ppm, int valid_sensors, int total_sensors, uint32_t now)
        {
            has_input_ = std::isfinite(ppm) && ppm >= 250 && ppm <= 10000 &&
                         total_sensors > 0 && valid_sensors > 0 && valid_sensors <= total_sensors;
            input_ = has_input_ ? ppm : NAN;
            partial_ = has_input_ && valid_sensors < total_sensors;
            last_input_ = now;
        }

        float input() const { return has_input_ ? input_ : NAN; }
        float output() const { return output_; }
        const char *status() const
        {
            if (!enabled_)
                return "Off";
            if (!running_ || registration_left_ != 0)
                return "Connecting";
            if (!automatic_)
                return "Manual";
            if (!has_input_)
                return "No sensor data";
            return partial_ ? "Some sensors unavailable" : "Home Assistant";
        }

        Events tick(uint32_t now)
        {
            Events events;
            // Expire the sample permanently, even if millis() later wraps.
            if (has_input_ && uint32_t(now - last_input_) >= 120000U)
            {
                has_input_ = false;
                input_ = NAN;
            }
            if (!enabled_)
                return events;
            if (!running_)
            {
                running_ = true;
                registration_left_ = 2;
                last_heartbeat_ = now - heartbeat_interval_;
                last_send_ = now - send_interval_;
                last_feedback_ = now - feedback_interval_;
            }
            if (uint32_t(now - last_heartbeat_) >= heartbeat_interval_)
            {
                last_heartbeat_ = now;
                if (registration_left_ != 0)
                {
                    --registration_left_;
                    events.registration = true;
                }
                else
                    events.heartbeat = true;
            }
            if (registration_left_ != 0)
                return events;
            if (uint32_t(now - last_send_) >= send_interval_)
            {
                last_send_ = now;
                events.concentration = true;
                // Zero is a synthetic no-demand fallback, not measured CO2.
                events.ppm = automatic_ ? (has_input_ ? uint16_t(std::lround(input_)) : 0) : manual_ppm_;
                output_ = events.ppm;
            }
            if (uint32_t(now - last_feedback_) >= feedback_interval_)
            {
                last_feedback_ = now;
                events.feedback = true;
            }
            return events;
        }

    private:
        bool enabled_ = false;
        bool running_ = false;
        bool automatic_ = true;
        bool has_input_ = false;
        bool partial_ = false;
        uint8_t registration_left_ = 0;
        uint16_t manual_ppm_ = 1050;
        float input_ = NAN;
        float output_ = NAN;
        uint32_t last_input_ = 0;
        uint32_t last_heartbeat_ = 0;
        uint32_t last_send_ = 0;
        uint32_t last_feedback_ = 0;
        uint32_t heartbeat_interval_ = 2000;
        uint32_t send_interval_ = 15000;
        uint32_t feedback_interval_ = 30000;
    };
}
