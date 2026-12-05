#pragma once
#include "../../src/portable/binary32.h"
#include <cstdint>
#include <cstring>

namespace plane_samples {
struct Ray {
    float plane[3], normal[3], origin[3], direction[3];
};

inline float sample(std::uint32_t& seed, float scale)
{
    seed = 1664525u * seed + 1013904223u;
    return (static_cast<int>(seed >> 8) - 8388608) * scale;
}

inline Ray next(std::uint32_t& seed)
{
    Ray ray;
    for (int axis = 0; axis < 3; ++axis) {
        ray.plane[axis] = sample(seed, 1.f / 2048);
        ray.origin[axis] = ht2::physics::storeBinary32(static_cast<double>(ray.plane[axis]) + sample(seed, 1.f / 262144));
        ray.normal[axis] = sample(seed, 1.f / 16777216);
        ray.direction[axis] = sample(seed, 1.f / 16777216);
    }
    ray.normal[2] = ht2::physics::storeBinary32(static_cast<double>(ray.normal[2]) + 1.0);
    ray.direction[2] = ht2::physics::storeBinary32(static_cast<double>(ray.direction[2]) - 1.0);
    return ray;
}

inline std::uint32_t hashWord(std::uint32_t hash, std::uint32_t word)
{
    return (hash ^ word) * 16777619u;
}
inline std::uint32_t hashHit(std::uint32_t hash, const float hit[3], double t)
{
    for (int axis = 0; axis < 3; ++axis) {
        std::uint32_t bits;
        std::memcpy(&bits, hit + axis, sizeof bits);
        hash = hashWord(hash, bits);
    }
    std::uint64_t bits;
    std::memcpy(&bits, &t, sizeof bits);
    return hashWord(hashWord(hash, static_cast<std::uint32_t>(bits)), static_cast<std::uint32_t>(bits >> 32));
}
}
