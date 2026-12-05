#include "../physics/axle_samples.h"

extern "C" void __cdecl WheelLoads_ComputeThreeWheelShares(const BYTE*, float*);
extern "C" void __cdecl WheelLoads_ComputeFourWheelShares(const BYTE*, float*);
extern "C" void __cdecl WheelLoads_ComputeFiveWheelShares(const BYTE*, float*);
extern "C" void __cdecl WheelLoads_ComputeSixWheelShares(const BYTE*, float*);
extern "C" void __cdecl WheelLoads_NormalizeMomentWeights(const float*, const float*, float*, int);

namespace axle_shares {
static bool Check()
{
    using Compute = decltype(&WheelLoads_ComputeThreeWheelShares);
    const Compute compute[] = {WheelLoads_ComputeThreeWheelShares, WheelLoads_ComputeFourWheelShares,
                               WheelLoads_ComputeFiveWheelShares, WheelLoads_ComputeSixWheelShares};
    const DWORD addresses[] = {0x4ef210, 0x4ef240, 0x4ef280, 0x4ef2d0};
    bool passed = true;
    for (int count = 3; count <= 6; ++count) {
        std::uint32_t seed = 0x81, digest = 2166136261u;
        int errors = 0;
        for (int i = 0; i < 4096; ++i) {
            const auto layout = axle_samples::next(seed, count, (i & 1) != 0);
            float hubs[18] = {};
            hubs[1] = layout.first;
            hubs[7] = layout.middle;
            hubs[13] = layout.last;
            float expected[8] = {}, actual[8] = {};
            reinterpret_cast<Compute>(addresses[count - 3])(reinterpret_cast<const BYTE*>(hubs), expected);
            compute[count - 3](reinterpret_cast<const BYTE*>(hubs), actual);
            digest = axle_samples::hash(digest, expected, count);
            if (memcmp(expected, actual, sizeof actual)) ++errors;
        }
        printf("axle shares wheels=%d layouts=4096 steam=%08x mismatches=%d\n", count, digest, errors);
        if (errors) passed = false;
    }
    const auto original = reinterpret_cast<decltype(&WheelLoads_NormalizeMomentWeights)>(0x4ef330);
    for (int count = 7; count <= 8; ++count) {
        std::uint32_t seed = 0x81, digest = 2166136261u;
        int errors = 0;
        for (int i = 0; i < 4096; ++i) {
            float gravity[3], points[24], expected[8] = {}, actual[8] = {};
            axle_samples::momentLayout(seed, gravity, points, count);
            original(gravity, points, expected, count);
            WheelLoads_NormalizeMomentWeights(gravity, points, actual, count);
            digest = axle_samples::hash(digest, expected, count);
            if (memcmp(expected, actual, sizeof actual)) ++errors;
        }
        printf("wheel moment weights wheels=%d layouts=4096 steam=%08x mismatches=%d\n", count, digest, errors);
        if (errors) passed = false;
    }
    return passed;
}
}
