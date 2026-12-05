#pragma once
#include "axle_samples.h"

namespace brake_samples {
struct Contact {
    float load, contactFraction, direction[3];
};

inline Contact next(std::uint32_t& seed, int i)
{
    Contact c;
    c.load = axle_samples::distance(seed) * 2048.f;
    c.contactFraction = axle_samples::distance(seed) / 8.f;
    if (i % 8 == 0) c.contactFraction = 1.f;
    if (i % 8 == 1) c.contactFraction = 1.25f;
    for (float& axis : c.direction)
        axis = (axle_samples::distance(seed) - 4.f) / 4.f;
    return c;
}

struct DriveLayout {
    int count;
    float engine, load[8];
    bool driven[8], grounded[8];
};

inline DriveLayout driveLayout(std::uint32_t& seed, int i)
{
    DriveLayout layout = {};
    layout.count = 3 + i % 6;
    layout.engine = (i % 2 ? -8.f : 8.f) * axle_samples::distance(seed);
    for (int j = 0; j < layout.count; ++j) {
        layout.load[j] = 2048.f * axle_samples::distance(seed);
        layout.grounded[j] = (i + j) % 5 != 0;
        layout.driven[j] = (i + j) % 3 != 0;
    }
    return layout;
}
}
