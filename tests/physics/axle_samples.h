#pragma once
#include <cstdint>
#include <cstring>

namespace axle_samples {
struct Layout { float first, middle, last; };

inline float distance(std::uint32_t& seed)
{
    seed = 1664525u * seed + 1013904223u;
    return .125f + static_cast<float>(seed >> 9) / 1048576.f;
}

inline Layout next(std::uint32_t& seed, int wheels, bool reversed)
{
    const float sign = reversed ? -1.f : 1.f;
    const float first = sign * distance(seed);
    const float middle = (wheels == 5 ? sign : -sign) * distance(seed);
    const float last = -sign * distance(seed);
    return {first, middle, last};
}

inline std::uint32_t hash(std::uint32_t result, const float* shares, int count)
{
    for (int i = 0; i < count; ++i) {
        std::uint32_t word;
        std::memcpy(&word, shares + i, sizeof word);
        result = (result ^ word) * 16777619u;
    }
    return result;
}

struct Saddle {
    Layout axles;
    float frame[12];
    float mass;
};

inline Saddle nextSaddle(std::uint32_t& seed, int wheels, bool reverse)
{
    Saddle s = {};
    s.axles = next(seed, wheels, reverse);
    s.frame[1] = distance(seed) / 16.f;
    s.frame[4] = .75f;
    s.frame[7] = -distance(seed) / 16.f;
    s.frame[10] = s.axles.last;
    // Store the complete mass once, as when generating the original x86 corpus.
    s.mass = static_cast<float>(3000.0 + static_cast<double>(distance(seed)) * 2000.0);
    return s;
}

inline std::uint32_t hashLoad(std::uint32_t digest, double load)
{
    std::uint64_t bits;
    static_assert(sizeof bits == sizeof load, "saddle loads require binary64");
    std::memcpy(&bits, &load, sizeof bits);
    digest = (digest ^ static_cast<std::uint32_t>(bits)) * 16777619u;
    return (digest ^ static_cast<std::uint32_t>(bits >> 32)) * 16777619u;
}

inline void momentLayout(std::uint32_t& seed, float* gravity, float* points, int count)
{
    // Include banked and pitched bodies with staggered contact points.
    gravity[0] = distance(seed) / 16.f - .25f;
    gravity[1] = distance(seed) / 16.f - .25f;
    gravity[2] = -1.f;
    for (int i = 0; i < count; ++i) {
        points[i*3] = (i % 2 ? 1.f : -1.f) * distance(seed);
        points[i*3+1] = distance(seed) - 4.f;
        points[i*3+2] = -distance(seed) / 4.f;
    }
}
}
