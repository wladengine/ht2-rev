#pragma once
#include <cmath>

namespace ht2 {
namespace physics {

// One 15-bit game RNG draw drives a wheel's vertical displacement and rate.
// The caller owns the material gates and draws, including gravel effects.
enum class Roughness { road, loose, uneven, soft, shallow };

inline void advanceRoughness(Roughness surface, int mode, float speed, float travel,
                             float dt, unsigned draw, float& displacement, float& rate)
{
    float range, maxRate, maxDisplacement;
    double kick;
    const double v = displacement, k = speed;
    if (surface == Roughness::road || surface == Roughness::loose) {
        const bool loose = surface == Roughness::loose;
        if (mode == 2) {
            maxRate = static_cast<float>(k * (loose ? .05 : .003));
            range = static_cast<float>(travel * .05);
        } else if (mode == 1) {
            maxRate = static_cast<float>(k * (loose ? .1 : .03));
            range = static_cast<float>(travel * (loose ? .2 : .1));
        } else {
            maxRate = static_cast<float>(k * (loose ? .5 : 1.0));
            range = static_cast<float>(travel * (loose ? .5 : .2));
        }
        kick = .1 / (dt + .01) * k * (loose ? 2.0 : 1.0) / (k + 10.0);
        maxDisplacement = loose ? .1f : .02f;
    } else if (surface == Roughness::uneven) {
        range = .2f;
        maxRate = 10.f;
        maxDisplacement = .3f;
        kick = k / (k + 10.0);
    } else {
        const bool shallow = surface == Roughness::shallow;
        range = maxDisplacement = shallow ? .05f : .3f;
        maxRate = shallow ? 2.f : 10.f;
        kick = k * 5.0 / (k + 10.0);
    }
    const bool uneven = surface == Roughness::uneven;
    const float fraction = static_cast<float>(uneven ? std::fabs(v) * (1.0 / .2f)
                                                    : std::fabs(v) / range);
    const double bias = uneven ? (v + range) * 2.5 : (v + range) / (2.0 * range);
    const double response = (surface == Roughness::soft || surface == Roughness::shallow)
        ? fraction : std::sqrt(static_cast<double>(fraction));
    const float damped = static_cast<float>((1.0 - fraction) * rate);
    const double random = draw * static_cast<double>(1.f / 32767.f);
    rate = static_cast<float>((random - bias) * kick * (response * .9 + .1) + damped);
    if (rate > maxRate) rate = maxRate;
    if (rate < -maxRate) rate = -maxRate;
    displacement = static_cast<float>(static_cast<double>(dt) * rate + v);
    if (displacement > maxDisplacement) displacement = maxDisplacement;
    if (displacement < -maxDisplacement) displacement = -maxDisplacement;
}

} // namespace physics
} // namespace ht2
