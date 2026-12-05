#pragma once
#include "binary32.h"
#include <cmath>

namespace ht2 {
namespace physics {

// Offset the hit along the road normal. The wheel solver stores the X
// and Y displacements as floats before adding them to the contact point.
inline void wheelContactPoint(float out[3], const float hit[3], const float normal[3], float offset)
{
    const float dx = storeBinary32(static_cast<double>(normal[0]) * offset);
    const float dy = storeBinary32(static_cast<double>(normal[1]) * offset);
    const double dz = static_cast<double>(normal[2]) * offset;
    out[0] = storeBinary32(static_cast<double>(hit[0]) + dx);
    out[1] = storeBinary32(static_cast<double>(hit[1]) + dy);
    out[2] = storeBinary32(hit[2] + dz);
}

// Steam retains the X displacement through both endpoint sums. The Y and Z
// displacements reach binary32 storage before either sum.
inline void wheelGroundSegment(float segment[6], const float hub[3], const float axis[3],
                               double dt, float speed, float spring, int attempt)
{
    const float length = storeBinary32((dt * std::sqrt(static_cast<double>(speed)) + spring)
                                           * (attempt * attempt) + 1.0);
    const double dx = static_cast<double>(axis[0]) * length;
    const float dy = storeBinary32(static_cast<double>(axis[1]) * length);
    const float dz = storeBinary32(static_cast<double>(axis[2]) * length);
    segment[0] = storeBinary32(hub[0] + dx);
    segment[1] = storeBinary32(static_cast<double>(hub[1]) + dy);
    segment[2] = storeBinary32(static_cast<double>(hub[2]) + dz);
    segment[3] = storeBinary32(hub[0] - dx);
    segment[4] = storeBinary32(static_cast<double>(hub[1]) - dy);
    segment[5] = storeBinary32(static_cast<double>(hub[2]) - dz);
}

} // namespace physics
} // namespace ht2
