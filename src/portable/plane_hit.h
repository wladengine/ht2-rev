#pragma once
#include "binary32.h"
#include <cstring>

namespace ht2 {
namespace physics {

inline double planeDot(const float* a, const float* b)
{
    return (static_cast<double>(a[2]) * b[2] + static_cast<double>(a[1]) * b[1])
           + static_cast<double>(a[0]) * b[0];
}

// Intersect origin + t * direction with the plane. The contact code also
// uses t for segment tests. The scaled direction has its own float store.
inline float* planeHit(float* out, const float* plane, const float* normal,
                       const float* origin, const float* direction, double* fraction)
{
    float delta[3];
    for (int i = 0; i < 3; ++i)
        delta[i] = storeBinary32(static_cast<double>(plane[i]) - origin[i]);
    const double t = planeDot(normal, delta) / planeDot(normal, direction);
    if (fraction) *fraction = t;
    const float scale = storeBinary32(t);
    float hit[3];
    for (int i = 0; i < 3; ++i) {
        const float step = storeBinary32(static_cast<double>(direction[i]) * scale);
        hit[i] = storeBinary32(static_cast<double>(origin[i]) + step);
    }
    std::memcpy(out, hit, sizeof hit);
    return out;
}
}
}
