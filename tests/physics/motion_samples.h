#pragma once
#include "axle_samples.h"

namespace motion_samples {
struct Sample {
    float force[3], torque[3], inertia[3], velocity[3], momentum[3], speed[3];
    const float* normal;
    float thresholdScale;
    bool grounded, moving;
};

inline Sample next(std::uint32_t& seed, int i)
{
    static const float normal[][3] = {{0.f, 0.f, 1.f}, {.6f, 0.f, .8f}, {0.f, -.8f, .6f}};
    Sample s = {};
    s.normal = normal[i%3];
    s.thresholdScale = i % 4 ? .02f : 10000.f;
    s.grounded = (i & 2) == 0;
    s.moving = i % 5 == 0;
    for (int k = 0; k < 3; ++k) {
        s.force[k] = axle_samples::distance(seed) * 64.f - 192.f;
        s.torque[k] = axle_samples::distance(seed) * 8.f - 32.f;
        s.inertia[k] = axle_samples::distance(seed) * 1024.f;
        s.velocity[k] = axle_samples::distance(seed) * 8.f - 32.f;
        s.momentum[k] = axle_samples::distance(seed) * 4.f - 12.f;
        s.speed[k] = axle_samples::distance(seed) - 4.f;
    }
    if (i % 16 == 15) {
        // Five times this scale equals the rounded norm, just above its
        // binary64 value. Rounding before the comparison changes the result.
        s.normal = normal[0];
        s.thresholdScale = .006298638880252838f;
        s.grounded = true;
        s.moving = false;
        s.force[0] = s.force[1] = s.force[2] = 0.f;
        s.velocity[0] = .00390625f;
        s.velocity[1] = .03125f;
    }
    return s;
}
}
