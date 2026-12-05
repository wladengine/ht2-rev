#include "../physics/motion_samples.h"

extern "C" void __fastcall Body_Integrate(BYTE*, void*, const float*, const float*);

namespace body_integration {
static bool Check()
{
    const auto stock = reinterpret_cast<decltype(&Body_Integrate)>(0x4fab20);
    static BYTE reference[17000], candidate[17000];
    const float rotation[12] = {.8f, .6f, 0.f, -.6f, .8f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f};
    memcpy(reference+8868, rotation, sizeof rotation);
    std::uint32_t seed = 0x81, digest = 2166136261u, motion = 2166136261u;
    int errors[6] = {};
    for (int i = 0; i < 8192; ++i) {
        const auto sample = motion_samples::next(seed, i);
        memcpy(reference+208, sample.normal, 12);
        F(float, reference, 9508) = .0078125f;
        F(float, reference, 9512) = .02f;
        F(float, reference, 9500) = sample.thresholdScale;
        F(int, reference, 6844) = sample.grounded;
        F(BYTE, reference, 6586) = sample.moving;
        memcpy(reference+8008, sample.inertia, 12);
        memcpy(reference+9012, sample.velocity, 12);
        memcpy(reference+9036, sample.momentum, 12);
        memcpy(reference+9048, sample.speed, 12);
        memcpy(candidate, reference, sizeof candidate);
        stock(reference, nullptr, sample.force, sample.torque);
        Body_Integrate(candidate, nullptr, sample.force, sample.torque);
        const int offsets[] = {3524, 9012, 9024, 9036, 9048, 9060};
        for (int group = 0; group < 6; ++group) {
            int n = group ? 3 : 1, off = offsets[group];
            digest = axle_samples::hash(digest, (const float*)(reference+off), n);
            if (off != 9024) motion = axle_samples::hash(motion, (const float*)(reference+off), n);
            if (memcmp(reference+off, candidate+off, 4*n)) {
                if (!errors[group]) printf("integrate first unequal i=%d off=%d\n", i, off);
                ++errors[group];
            }
        }
    }
    printf("body integration cases=8192 steam=%08x motion=%08x mismatches=%d/%d/%d/%d/%d/%d\n", digest, motion,
           errors[0], errors[1], errors[2], errors[3], errors[4], errors[5]);
    for (auto n : errors) if (n) return false;
    return true;
}
}
