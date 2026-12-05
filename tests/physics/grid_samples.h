#pragma once
#include <cstdint>
#include <cstring>

namespace grid_samples {
struct Sample {
    std::uint32_t x0, y0, x1, y1;
    float u, v;
};

inline unsigned draw(std::uint32_t& seed)
{
    seed = 1664525u*seed + 1013904223u;
    return seed >> 10;
}

inline Sample next(std::uint32_t& seed, int index)
{
    const unsigned x = (draw(seed) % 60 + 1)*4, y = (draw(seed) % 60 + 1)*4;
    unsigned u = draw(seed) % 1024, v = draw(seed) % 1024;
    switch (index % 8) {
    case 0: v = 0; break;
    case 1: u = 0; break;
    case 2: v = u; break;
    case 3: v = (1024 - u) % 1024; break;
    }
    return {x, y, u ? x+4 : x, v ? y+4 : y, u/1024.f, v/1024.f};
}

inline float height(std::uint32_t x, std::uint32_t y)
{
    return 450.f + .03125f*x - .015625f*y + ((x*7 + y*11) % 13)*.0078125f;
}

inline std::uint32_t hash(std::uint32_t value, double h)
{
    std::uint64_t bits;
    std::memcpy(&bits, &h, sizeof bits);
    value = (value ^ static_cast<std::uint32_t>(bits))*16777619u;
    return (value ^ static_cast<std::uint32_t>(bits >> 32))*16777619u;
}
}
