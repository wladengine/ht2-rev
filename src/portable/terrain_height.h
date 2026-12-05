#pragma once
#include <cstdint>

namespace ht2 {
namespace physics {

// The diagonal changes with the four-grid-point checker pattern. Read
// only the vertices of the selected triangle. An exact row needs two.
template<class HeightAt>
inline double terrainCellHeight(std::uint32_t x0, std::uint32_t y0,
                                std::uint32_t x1, std::uint32_t y1,
                                double u, float v, HeightAt height)
{
    const float uf = static_cast<float>(u);
    if (v == 0.f || v == 1.f) {
        const auto y = v == 0.f ? y0 : y1;
        const double first = height(x0, y);
        return (height(x1, y) - first)*uf + first;
    }

    const bool flipped = ((x0 ^ y0) & 4u) != 0;
    const bool upper = flipped ? u >= 1.0 - v : u < v;
    const double first = height(flipped ? x1 : x0, y0);
    const double last = height(flipped ? x0 : x1, y1);
    const double third = height(upper == flipped ? x1 : x0, upper ? y1 : y0);
    const double edge = upper ? (third - first)*v + first : (last - third)*v + third;
    const double diagonal = static_cast<float>((last - first)*v + first);
    double weight;
    if (upper)
        weight = flipped ? (static_cast<double>(v) + uf - 1.0)/v : uf/static_cast<double>(v);
    else
        weight = flipped ? uf/(1.0 - v) : (static_cast<double>(uf) - v)/(1.0 - v);
    const float t = static_cast<float>(weight);
    return upper != flipped ? edge + (diagonal - edge)*t : diagonal + (edge - diagonal)*t;
}

} // namespace physics
} // namespace ht2
