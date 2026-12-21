#include "../components/zehnder_comfoair_q/installer_settings.h"
#include <cassert>
#include <iostream>

using S = zehnder_comfoair_q::InstallerSettings;

static uint32_t reply_id(S::Frame frame)
{
    return 0x1f000f41 | (frame.id & 0x60000);
}

static void complete(S &s, S::Frame request, const std::array<uint8_t, 32> &flags)
{
    const auto id = reply_id(request) | 0x4000;
    for (size_t i = 0; i < 5; ++i)
    {
        const size_t start = i * 7;
        const size_t length = i == 4 ? 4 : 7;
        std::vector<uint8_t> frame{uint8_t(i | (i == 4 ? 0x80 : 0))};
        frame.insert(frame.end(), flags.begin() + start, flags.begin() + start + length);
        s.receive(id, frame);
        if (i < 4) assert(s.busy());
    }
    assert(!s.busy());
}

int main()
{
    S s;
    uint32_t t = 0;
    assert(!s.errors().known() && s.errors().messages() == "Unknown");
    assert(s.refresh_errors());
    assert(!s.change(S::LOW, 130) && !s.refresh());
    auto f = s.tick(++t);
    assert((f.data == std::vector<uint8_t>{1,1,1,0x10,6}));
    s.receive(reply_id(f), {0,0x30,0x10,0xc0}); // modern release
    f = s.tick(++t);
    assert((f.data == std::vector<uint8_t>{0x80,3,1}));
    // Unrelated response sequence or node must not affect the transaction.
    s.receive((reply_id(f) ^ 0x20000) | 0x4000, {0,1,2});
    s.receive((reply_id(f) ^ 1) | 0x4000, {0,1,2});
    assert(s.busy() && !s.errors().known());
    std::array<uint8_t,32> flags{};
    flags[67 / 8] |= 1U << (67 % 8);
    flags[102 / 8] |= 1U << (102 % 8);
    flags[255 / 8] |= 1U << (255 % 8);
    complete(s, f, flags);
    assert(s.errors().known() && s.errors().count() == 3);
    assert(s.errors().codes() == "67, 102, 255");
    assert(s.errors().messages().find("OPTION_BOX CONNECT ERROR") != std::string::npos);
    assert(s.errors().messages().find("CO2 sensor disconnected") != std::string::npos);
    assert(s.errors().messages().find("255: Unknown code") != std::string::npos);
    assert(s.errors().raw().size() == 64);
    // Next poll needs just one request; no additional write or firmware query.
    assert(s.refresh_errors());
    f = s.tick(++t);
    assert((f.data == std::vector<uint8_t>{0x80,3,1}));
    complete(s, f, {});
    assert(s.errors().known() && s.errors().count() == 0 && s.errors().messages() == "None");
    // A missing / malformed response is unknown, never a cleared alarm.
    assert(s.refresh_errors());
    f = s.tick(++t);
    s.receive(reply_id(f) | 0x4000, {2,1,2,3,4,5,6,7});
    assert(!s.busy() && !s.errors().known());
    assert(s.refresh_errors());
    f = s.tick(++t);
    s.receive(reply_id(f) | 0x8000, {30});
    assert(!s.busy() && !s.errors().known());
    assert(s.refresh_errors());
    f = s.tick(++t);
    s.receive(reply_id(f) | 0x4000, {0,1,2,3,4,5,6,7});
    t += 1500;
    assert(!s.tick(t).id && !s.busy() && !s.errors().known());
    t += 1500;
    assert(s.refresh_errors());
    f = s.tick(t);
    complete(s, f, flags);
    assert(s.errors().known());
    assert(!s.tick(t + 130000).id && !s.errors().known());

    // A legacy device gets the version-appropriate meaning of overlapping IDs.
    S legacy;
    assert(legacy.refresh_errors());
    f = legacy.tick(1);
    legacy.receive(reply_id(f), {0,0x10,0x10,0xc0});
    f = legacy.tick(2);
    flags.fill(0);
    flags[73 / 8] = 1U << (73 % 8);
    complete(legacy, f, flags);
    assert(legacy.errors().messages().find("Internal filter") != std::string::npos);

    // With no firmware reply, retain the raw codes but do not assume a layout.
    S unknown;
    assert(unknown.refresh_errors());
    f = unknown.tick(1);
    unknown.receive(reply_id(f) | 0x8000, {14});
    f = unknown.tick(2);
    complete(unknown, f, flags);
    assert(unknown.errors().messages() == "73: Unknown code");
    // All flags set: raw and count are complete, formatted states are bounded.
    assert(legacy.refresh_errors());
    f = legacy.tick(3);
    flags.fill(0xff);
    complete(legacy, f, flags);
    assert(legacy.errors().count() == 256 && legacy.errors().raw().size() == 64);
    assert(legacy.errors().messages().size() <= 255 && legacy.errors().codes().size() <= 255);
    std::cout << "Active error tests passed\n";
}
