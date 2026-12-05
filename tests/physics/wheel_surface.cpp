#include "wheel_surface.h"
#include "surface_samples.h"
#include <cstdio>

int main()
{
    using ht2::physics::Roughness;
    std::uint32_t seed = 0x81, digest = 2166136261u;
    for (int i = 0; i < 8192; ++i) {
        auto s = surface_samples::next(seed, i);
        const bool road = s.material == 1 || s.material == 5;
        if (s.material != 3 && (road || !s.airborne)) {
            Roughness surface;
            switch (s.material) {
            case 1: case 5: surface = Roughness::road; break;
            case 2: surface = Roughness::loose; break;
            case 4: case 7: surface = Roughness::soft; break;
            case 9: surface = Roughness::shallow; break;
            default: surface = Roughness::uneven; break;
            }
            const auto draw = ((214013u * seed + 2531011u) >> 16) & 0x7fffu;
            ht2::physics::advanceRoughness(surface, s.mode, s.speed > 10.f ? 10.f : s.speed,
                                           s.travel, static_cast<float>(s.stepMs / 1000.0),
                                           draw, s.displacement, s.rate);
        }
        digest = axle_samples::hash(digest, &s.displacement, 1);
        digest = axle_samples::hash(digest, &s.rate, 1);
    }
    std::printf("Wheel roughness fingerprint %08x\n", digest);
    return digest == 0x797f8c93u ? 0 : 1;
}
