#pragma once
#include "binary32.h"
#include <cmath>

namespace ht2 {
namespace physics {

// A single rear wheel carries the entire rear share on a three-wheel body.
inline void twoAxleShares(float front, float rear, bool pairedRear, double pairScale, float* out)
{
    const double span = static_cast<double>(rear) - front;
    out[0] = out[1] = static_cast<float>(rear / span * pairScale);
    const double rearShare = front / (static_cast<double>(front) - rear);
    out[2] = static_cast<float>(pairedRear ? rearShare * pairScale : rearShare);
    if (pairedRear) out[3] = out[2];
}

// The tandem receives four equal shares. Steam stores the sum of its hub
// positions and the reciprocal used by the opposite axle as binary32.
inline void tandemShares(float tandemA, float tandemB, float opposite, bool pairedOpposite,
                         double numerator, double pairScale, float* tandem, float* singleAxle)
{
    const float sum = static_cast<float>(static_cast<double>(tandemA) + tandemB);
    const double reciprocal = numerator / (sum - 2.0 * opposite);
    const float wheel = static_cast<float>(-(reciprocal * opposite) * pairScale);
    tandem[0] = tandem[1] = tandem[2] = tandem[3] = wheel;
    const double axle = static_cast<double>(sum) * static_cast<float>(reciprocal);
    singleAxle[0] = static_cast<float>(pairedOpposite ? axle * pairScale : axle);
    if (pairedOpposite) singleAxle[1] = singleAxle[0];
}

// Seven- and eight-wheel bodies distribute weight by the lengths of the
// contact points' lever arms about the gravity axis. Multiplying all the
// other arms also handles a single contact on the axis without division.
inline void momentShares(const float gravity[3], const float* contacts, int count,
                         float unit, float sumBase, float* shares)
{
    constexpr int maxWheels = 8;
    if (count < 1 || count > maxWheels) return;
    float length[maxWheels], weights[maxWheels];
    for (int i = 0; i < count; ++i) {
        const float* point = contacts + 3*i;
        const float x = storeBinary32(static_cast<double>(gravity[1])*point[2] - static_cast<double>(gravity[2])*point[1]);
        const float y = storeBinary32(static_cast<double>(gravity[2])*point[0] - static_cast<double>(gravity[0])*point[2]);
        const float z = storeBinary32(static_cast<double>(gravity[0])*point[1] - static_cast<double>(gravity[1])*point[0]);
        const double xy = static_cast<double>(x)*x + static_cast<double>(y)*y;
        length[i] = storeBinary32(std::sqrt(xy + static_cast<double>(z)*z));
    }
    double sum = sumBase;
    for (int i = 0; i < count; ++i) {
        float product = 1.f;
        for (int j = 0; j < count; ++j)
            product = storeBinary32(static_cast<double>(product) * (i == j ? unit : length[j]));
        weights[i] = product;
        sum += product;
    }
    const float reciprocal = storeBinary32(unit / sum);
    for (int i = 0; i < count; ++i)
        shares[i] = storeBinary32(static_cast<double>(reciprocal) * weights[i]);
}

// The force on an individual wheel and the total on the driven axle have
// separate binary32 stores. The axle uses the product before the first store.
inline float wheelLoad(float grip, float normalForce, bool driven, float& drivenTotal)
{
    const double product = static_cast<double>(grip) * normalForce;
    if (driven)
        drivenTotal = storeBinary32(product + drivenTotal);
    return storeBinary32(product);
}

// The engine force and the wheel's stored load multiply before division.
// The only binary32 store in this calculation is the resulting share.
inline float driveForceShare(float wheel, float engine, float drivenTotal)
{
    return storeBinary32((static_cast<double>(wheel) * engine) / drivenTotal);
}

// A locked wheel opposes its contact velocity. Steam keeps the scaled
// load in the register until each directional component is stored.
inline void slidingBrakeForce(float load, float contactFraction, const float* direction, float* out)
{
    const double force = contactFraction < 1.f ? -static_cast<double>(contactFraction) * load : -load;
    for (int axis = 0; axis < 3; ++axis)
        out[axis] = static_cast<float>(force * direction[axis]);
}

// Mass setup supplies its unrounded share of the weight. Reapplying a
// trailer load starts from the weight already stored for this wheel.
inline float springRate(double weight, float length, float travel, float preloadFraction)
{
    const double deflection = length - static_cast<double>(preloadFraction) * travel;
    return static_cast<float>(weight / ((deflection / length + 1.0) * deflection));
}

} // namespace physics
} // namespace ht2
