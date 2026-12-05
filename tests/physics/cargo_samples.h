#pragma once
#include "../../src/portable/binary32.h"
#include "axle_samples.h"

namespace cargo_samples {
struct Sample {
    float fields[13];
    int volume, mass;
};

inline Sample next(std::uint32_t& seed, int i)
{
    Sample s = {};
    s.fields[4] = ht2::physics::storeBinary32(axle_samples::distance(seed) * 2000.f);
    s.fields[5] = ht2::physics::storeBinary32(axle_samples::distance(seed) * 10.f);
    s.fields[7] = ht2::physics::storeBinary32(axle_samples::distance(seed) * 250.f);
    s.fields[10] = 419.f;
    s.volume = (i & 1) ? 9 : 11;
    s.mass = (i & 2) ? 6 : 12;
    s.fields[s.volume] = ht2::physics::storeBinary32(i % 7 == 0 ? 0.f : axle_samples::distance(seed) * 12.f);
    s.fields[s.mass] = ht2::physics::storeBinary32(i % 11 == 0 ? 0.f : axle_samples::distance(seed) * 3000.f);
    return s;
}
}
