#pragma once
#include "axle_samples.h"

namespace probe_samples {
struct Sample {
    float hub[3], axis[3], speed, spring;
    short stepMs;
    int attempts;
};

struct Contact {
    float point[3], normal[3], offset;
};

inline Contact nextContact(std::uint32_t& seed, int i)
{
    Contact sample = {};
    for (int k = 0; k < 3; ++k) {
        sample.point[k] = (axle_samples::distance(seed) - 4.f) * (i % 2 ? 16.f : .03125f);
        sample.normal[k] = (axle_samples::distance(seed) - 4.f) * .25f;
    }
    sample.offset = (axle_samples::distance(seed) - 4.f) * .0625f;
    return sample;
}

inline Sample next(std::uint32_t& seed, int i)
{
    Sample s = {};
    const short steps[] = {7, 12, 20, 67};
    for (int k = 0; k < 3; ++k) {
        s.hub[k] = (axle_samples::distance(seed) - 4.f) * (i % 3 ? 1024.f : .5f);
        s.axis[k] = (axle_samples::distance(seed) - 4.f) / 4.f;
    }
    s.speed = axle_samples::distance(seed) * 16.f;
    s.spring = axle_samples::distance(seed) / 8.f;
    s.stepMs = steps[i % 4];
    s.attempts = 1 + i % 3;
    return s;
}
}
