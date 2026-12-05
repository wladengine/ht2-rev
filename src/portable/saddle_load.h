#pragma once

namespace ht2 {
namespace physics {

inline float hitchLongitudinalPosition(const float* frame, const float* hitch)
{
    return static_cast<float>(static_cast<double>(frame[1]) * hitch[0]
                            + static_cast<double>(frame[4]) * hitch[1]
                            + static_cast<double>(frame[7]) * hitch[2] + frame[10]);
}

// Steam uses a binary32 gravity constant for the single axle and a
// binary64 constant for the tandem. The return is also used before casting
// to float by the hitch solver.
inline double singleAxleSaddleLoad(float axle, float hitch, float mass, float gravity)
{
    const double arm = axle;
    return arm * mass * gravity / (arm - hitch);
}

inline double tandemSaddleLoad(float axleA, float axleB, float front, float mass, double gravity)
{
    const double tandem = static_cast<double>(axleA) + axleB;
    const double span = tandem - 2.0 * front;
    return (1.0 / span) * tandem * mass * gravity;
}

} // namespace physics
} // namespace ht2
