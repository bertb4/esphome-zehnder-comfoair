#include "../components/zehnder_comfoair_q/installer_settings.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>

using S = zehnder_comfoair_q::InstallerSettings;

static void respond(S &s, S::Frame frame, std::vector<uint8_t> data, bool error = false)
{
    assert(frame.id != 0);
    s.receive(0x1f000f41 | (frame.id & 0x60000) | (error ? 0x8000 : 0), data);
}

static std::vector<uint8_t> le(uint16_t v)
{
    return {uint8_t(v), uint8_t(v >> 8)};
}

int main()
{
    S s;
    uint32_t t = 0;
    auto poll = [&] { return s.tick(++t); };
    assert(!poll().id && std::isnan(s.actual(S::CO2_TARGET)));
    assert(s.refresh());
    const uint16_t values[] = {1050, 60, 120, 200, 300};
    for (unsigned i = 0; i < S::COUNT; ++i)
    {
        auto f = poll();
        assert(f.data[0] == 1 && f.data[3] == 0x10);
        respond(s, f, le(values[i]));
    }
    assert(!s.busy() && s.actual(S::HIGH) == 300 && !poll().id);
    assert(s.change(S::CO2_TARGET, 1050));
    auto f = poll();
    assert((f.data == std::vector<uint8_t>{1,0x2b,1,0x10,5}));
    // Unrelated node and sequence never satisfy the request.
    s.receive(0x1f000f42 | (f.id & 0x60000), le(800));
    s.receive((0x1f000f41 | (f.id & 0x60000)) ^ 0x20000, le(800));
    assert(!poll().id && s.busy());
    respond(s, f, le(1050));
    assert(!s.busy() && !poll().id); // unchanged -> no write
    assert(s.change(S::CO2_TARGET, 950));
    respond(s, poll(), le(1050));
    f = poll();
    assert(f.data[3] == 0x20);
    respond(s, f, {0x20,0x03,0xb0,0x04}); // 800..1200
    f = poll();
    assert((f.data == std::vector<uint8_t>{3,0x2b,1,5,0xb6,0x03}));
    assert(!s.change(S::LOW, 130)); // serialized, no queued writes
    respond(s, f, {});
    respond(s, poll(), le(950));
    assert(!s.busy() && s.actual(S::CO2_TARGET) == 950);
    // A second explicit change is accepted immediately.
    assert(s.change(S::LOW, 130));
    for (unsigned i = S::AWAY; i <= S::HIGH; ++i)
    {
        f = poll();
        assert(f.data[1] == 0x1e && f.data[4] == i + 2);
        respond(s, f, le(values[i]));
    }
    f = poll();
    assert(f.data[3] == 0x20 && f.data[4] == 4);
    respond(s, f, {50,0,250,0});
    f = poll();
    assert((f.data == std::vector<uint8_t>{3,0x1e,1,4,130,0}));
    // Even an error ACK must be followed by readback, not a second write.
    respond(s, f, {30}, true);
    f = poll();
    assert(f.data[0] == 1);
    respond(s, f, le(120));
    assert(!s.busy() && std::strcmp(s.status(), "Not verified") == 0);
    assert(s.change(S::MEDIUM, 400));
    for (unsigned i = S::AWAY; i <= S::HIGH; ++i) respond(s, poll(), le(values[i]));
    assert(!s.busy() && !poll().id); // ordering
    assert(s.change(S::CO2_TARGET, 800));
    respond(s, poll(), le(950));
    respond(s, poll(), {0x84,0x03,0xb0,4}); // 900..1200
    assert(!s.busy() && !poll().id);
    assert(!s.change(S::HIGH, 0) && !s.change(S::CO2_TARGET, NAN));
    assert(s.change(S::CO2_TARGET, 900));
    respond(s, poll(), le(950));
    respond(s, poll(), {0x20,3,0xb0,4});
    f = poll();
    assert(f.data[0] == 3);
    t += 1500;
    assert(!poll().id);
    t += 1500;
    f = poll();
    assert(f.data[0] == 1 && f.data[3] == 0x10);
    respond(s, f, le(900));
    assert(!s.busy() && s.actual(S::CO2_TARGET) == 900);
    assert(s.change(S::HIGH, 320));
    f = poll();
    t += 1500;
    assert(!poll().id && !s.busy()); // timeout before write
    assert(std::isnan(s.actual(S::AWAY)));
    std::cout << "Installer settings tests passed\n";
}
