#pragma once
#include "axle_samples.h"

namespace surface_samples {
struct Sample {
    int material, mode, wheel;
    short stepMs;
    bool airborne;
    float displacement, rate, travel, speed, slip, lateralSlip;
};

inline Sample next(std::uint32_t& seed, int i)
{
    const int materials[] = {1, 2, 3, 4, 5, 6, 7, 9, 10, 11};
    const short steps[] = {7, 12, 20, 50};
    Sample s = {};
    s.material = materials[i % 10];
    s.mode = i % 3;
    s.wheel = (i / 10) % 8;
    s.stepMs = steps[(i / 3) % 4];
    s.airborne = i % 31 == 0;
    s.displacement = (axle_samples::distance(seed) - 4.f) / 32.f;
    s.rate = (axle_samples::distance(seed) - 4.f) * 2.f;
    s.travel = axle_samples::distance(seed) / 4.f;
    s.speed = axle_samples::distance(seed) * 2.f;
    s.slip = axle_samples::distance(seed);
    s.lateralSlip = -axle_samples::distance(seed);
    return s;
}
}
