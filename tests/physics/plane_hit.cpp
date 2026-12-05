#include "plane_hit.h"
#include "plane_samples.h"
#include <cmath>
#include <cstdio>

int main()
{
    std::uint32_t seed = 0x81, hash = 2166136261u;
    for (int i = 0; i < 4096; ++i) {
        auto ray = plane_samples::next(seed);
        double t;
        float hit[3];
        ht2::physics::planeHit(hit, ray.plane, ray.normal, ray.origin, ray.direction, &t);
        hash = plane_samples::hashHit(hash, hit, t);
        // A caller can reuse its origin to store the hit.
        ht2::physics::planeHit(ray.origin, ray.plane, ray.normal, ray.origin, ray.direction, nullptr);
        if (std::memcmp(hit, ray.origin, sizeof hit)) return 1;
    }
    const float floor[] = {0, 0, 0}, up[] = {0, 0, 1}, across[] = {1, 0, 0};
    float hit[3];
    double t;
    ht2::physics::planeHit(hit, floor, up, up, across, &t);
    if (!std::isinf(t) || t >= 0) return 1;
    ht2::physics::planeHit(hit, floor, up, floor, across, &t);
    if (!std::isnan(t)) return 1;
    if (hash != 0x7812c29au) {
        std::fprintf(stderr, "plane hits and fractions hash %08x, Steam 8.1 expects 7812c29a\n", hash);
        return 1;
    }
    return 0;
}
