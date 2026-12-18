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
    event = control.tick(1000);
    assert(event.registration && !event.concentration);
    assert(!control.tick(2999).registration);
    event = control.tick(3000);
    assert(event.registration && event.concentration && event.ppm == 850 && event.feedback);
    event = control.tick(5000);
    assert(event.heartbeat && !event.registration && !event.concentration);
    control.receive(900, 1, 2, 6000);
    event = control.tick(18000);
    assert(event.concentration && event.ppm == 900);
    assert(std::strcmp(control.status(), "Some sensors unavailable") == 0);
    control.receive(-1, 0, 2, 19000);
    event = control.tick(33000);
    assert(event.concentration && event.ppm == 0 && std::isnan(control.input()));
    control.receive(1450, 2, 2, 34000);
    event = control.tick(48000);
    assert(event.concentration && event.ppm == 1450);
    // Expiration must not revive data after the clock wraps.
    event = control.tick(154000);
    assert(event.concentration && event.ppm == 0 && std::isnan(control.input()));
    control.set_automatic(false);
    control.set_manual_ppm(1200);
    event = control.tick(169000);
    assert(event.concentration && event.ppm == 1200);
    control.set_enabled(false);
    event = control.tick(170000);
    assert(!event.heartbeat && !event.concentration && std::isnan(control.output()));
    control.set_automatic(true);
    control.set_enabled(true);
    event = control.tick(0xfffffff0);
    assert(event.registration);
    event = control.tick(1984);
    assert(event.registration && event.ppm == 0);
    control.receive(1350, 1, 1, 2000);
    control.set_send_interval(5);
    event = control.tick(6984);
    assert(event.concentration && event.ppm == 1350);
    std::cout << "CO2 control tests passed\n";
}
