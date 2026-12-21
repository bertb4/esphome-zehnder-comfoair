#include "../components/zehnder_comfoair_q/co2_control.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>

using zehnder_comfoair_q::Co2Control;

int main()
{
    Co2Control control;
    auto event = control.tick(1000);
    assert(!event.registration && !event.heartbeat && !event.concentration && !event.feedback);
    control.receive(850, 2, 2, 1000);
    control.set_enabled(true);
    assert(!control.tick(1000).registration); // wait for actual unit presence
    assert(std::strcmp(control.status(), "Waiting for unit") == 0);
    control.receive_unit_heartbeat(1000);
    event = control.tick(1000);
    assert(event.registration && !event.concentration);
    assert(!control.tick(2999).registration);
    control.receive_unit_heartbeat(3000);
    event = control.tick(3000);
    assert(event.registration && event.concentration && event.ppm == 850 && event.feedback);
    control.receive_unit_heartbeat(5000);
    event = control.tick(5000);
    assert(event.heartbeat && !event.registration && !event.concentration);
    control.receive(900, 1, 2, 6000);

    // Advance a healthy bus without any extra registration frames.
    auto advance = [&](uint32_t start, uint32_t end) {
        Co2Control::Events result;
        for (uint32_t t = start; t <= end; t += 1000)
        {
            control.receive_unit_heartbeat(t);
            result = control.tick(t);
            assert(!result.registration);
        }
        return result;
    };
    event = advance(6000, 18000);
    assert(event.concentration && event.ppm == 900);
    assert(std::strcmp(control.status(), "Some sensors unavailable") == 0);
    control.receive(-1, 0, 2, 19000);
    event = advance(19000, 33000);
    assert(event.concentration && event.ppm == 0 && std::isnan(control.input()));
    control.receive(1450, 2, 2, 34000);
    event = advance(34000, 48000);
    assert(event.concentration && event.ppm == 1450);
    advance(49000, 169000);
    assert(control.output() == 0 && std::isnan(control.input()));
    // A missed deadline must not revive an expired sample.
    control.set_enabled(false);
    event = control.tick(170000);
    assert(!event.heartbeat && !event.concentration && std::isnan(control.output()));

    // Wraparound: heartbeat timeout arithmetic remains correct.
    Co2Control wrap;
    wrap.set_enabled(true);
    wrap.receive_unit_heartbeat(0xfffffff0);
    event = wrap.tick(0xfffffff0);
    assert(event.registration);
    wrap.receive_unit_heartbeat(1984);
    event = wrap.tick(1984);
    assert(event.registration && event.ppm == 0);
    wrap.receive(1350, 1, 1, 2000);
    wrap.set_send_interval(5);
    wrap.receive_unit_heartbeat(3984);
    wrap.tick(3984);
    wrap.receive_unit_heartbeat(5984);
    wrap.tick(5984);
    event = wrap.tick(6984);
    assert(event.concentration && event.ppm == 1350);

    // On a bus interruption suspend CO2 traffic until the unit returns.
    event = wrap.tick(13984);
    assert(!event.registration && !event.heartbeat && !event.concentration && !event.feedback);
    assert(!wrap.unit_online() && std::isnan(wrap.output()));
    assert(std::strcmp(wrap.status(), "Waiting for unit") == 0);
    assert(!wrap.tick(15000).registration);
    wrap.receive_unit_heartbeat(16000);
    assert(wrap.tick(16000).registration);
    wrap.receive_unit_heartbeat(18000);
    event = wrap.tick(18000);
    assert(event.registration && event.concentration && event.ppm == 1350);
    wrap.receive_unit_heartbeat(20000);
    assert(!wrap.tick(20000).registration);
    // A fast restart observed via PDO 16 also recovers, without a gap.
    wrap.receive_unit_state(1);
    wrap.receive_unit_state(0);
    wrap.receive_unit_state(0);
    wrap.receive_unit_state(1);
    assert(wrap.tick(20001).registration);
    wrap.receive_unit_heartbeat(22001);
    assert(wrap.tick(22001).registration);
    wrap.receive_unit_state(1);
    wrap.receive_unit_heartbeat(24001);
    assert(!wrap.tick(24001).registration);
    // Long outage expires Home Assistant data independently of CAN.
    wrap.tick(140000);
    wrap.receive_unit_heartbeat(140001);
    assert(wrap.tick(140001).registration);
    wrap.receive_unit_heartbeat(142001);
    event = wrap.tick(142001);
    assert(event.registration && event.concentration && event.ppm == 0);
    std::cout << "CO2 control tests passed\n";
}
