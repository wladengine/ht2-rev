#pragma once
#include "binary32.h"
#include <cmath>

namespace ht2 {
namespace physics {

// Apply the force increment, then measure motion perpendicular to the
// contact normal. A grounded body below the threshold retains only motion
// along that normal. The comparison uses the norm before its binary32 store.
inline float integrateLinear(float velocity[3], const float force[3], float step,
                             const float normal[3], double threshold, bool groundLock)
{
    for (int i = 0; i < 3; ++i) {
        const float change = storeBinary32(static_cast<double>(step) * force[i]);
        velocity[i] = storeBinary32(static_cast<double>(velocity[i]) + change);
    }
    const double nx = normal[0], ny = normal[1], nz = normal[2];
    const double cx = ny * velocity[2] - nz * velocity[1];
    const double cy = nz * velocity[0] - nx * velocity[2];
    const double cz = nx * velocity[1] - ny * velocity[0];
    const float x = storeBinary32(cy * nz - cz * ny);
    const float y = storeBinary32(cz * nx - cx * nz);
    const float z = storeBinary32(cx * ny - cy * nx);
    const double transverse = std::sqrt(static_cast<double>(x) * x + static_cast<double>(y) * y
                                      + static_cast<double>(z) * z);
    if (groundLock && threshold > transverse) {
        const double along = nz * velocity[2] + ny * velocity[1] + nx * velocity[0];
        velocity[0] = storeBinary32(along * nx);
        velocity[1] = storeBinary32(along * ny);
        velocity[2] = storeBinary32(along * nz);
    }
    return storeBinary32(transverse);
}

inline void integrateAngular(float momentum[3], float speed[3], float change[3],
                             const float torque[3], const float inertia[3], float step)
{
    for (int i = 0; i < 3; ++i) {
        const float stepTorque = storeBinary32(static_cast<double>(step) * torque[i]);
        const float impulse = storeBinary32(static_cast<double>(stepTorque) * inertia[i]);
        momentum[i] = storeBinary32(static_cast<double>(momentum[i]) + impulse);
        const float next = storeBinary32(static_cast<double>(momentum[i]) / inertia[i]);
        change[i] = storeBinary32(static_cast<double>(next) - speed[i]);
        speed[i] = next;
    }
}

} // namespace physics
} // namespace ht2
