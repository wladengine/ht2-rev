#include "wheel_probe.h"
#include "probe_samples.h"
#include <cstdio>

int main()
{
    std::uint32_t seed = 0x81, digest = 2166136261u;
    for (int i = 0; i < 8192; ++i) {
        const auto s = probe_samples::next(seed, i);
        for (int attempt = 1; attempt <= s.attempts; ++attempt) {
            float segment[6];
            ht2::physics::wheelGroundSegment(segment, s.hub, s.axis, s.stepMs / 1000.0,
                                             s.speed, s.spring, attempt);
            digest = axle_samples::hash(digest, segment, 6);
        }
    }
    std::printf("Wheel ground probe fingerprint %08x\n", digest);
    std::uint32_t contactSeed = 0x81, contacts = 2166136261u;
    for (int i = 0; i < 4096; ++i) {
        const auto s = probe_samples::nextContact(contactSeed, i);
        float point[3];
        ht2::physics::wheelContactPoint(point, s.point, s.normal, s.offset);
        contacts = axle_samples::hash(contacts, point, 3);
    }
    std::printf("Wheel contact point fingerprint %08x\n", contacts);
    return digest == 0x6ae6dd03u && contacts == 0x8c8e27ecu ? 0 : 1;
}
