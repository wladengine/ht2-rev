#include "body_motion.h"
#include "motion_samples.h"
#include <cstdio>

int main()
{
    std::uint32_t seed = 0x81, digest = 2166136261u;
    for (int i = 0; i < 8192; ++i) {
        auto s = motion_samples::next(seed, i);
        const float transverse = ht2::physics::integrateLinear(s.velocity, s.force, .02f, s.normal,
                                                               s.thresholdScale * 5.0, s.grounded && !s.moving);
        float change[3];
        ht2::physics::integrateAngular(s.momentum, s.speed, change, s.torque, s.inertia, .0078125f);
        digest = axle_samples::hash(digest, &transverse, 1);
        digest = axle_samples::hash(digest, s.velocity, 3);
        digest = axle_samples::hash(digest, s.momentum, 3);
        digest = axle_samples::hash(digest, s.speed, 3);
        digest = axle_samples::hash(digest, change, 3);
    }
    if (digest == 0x82242606) return 0;
    std::fprintf(stderr, "body motion fingerprint %08x, expected Steam 82242606\n", digest);
    return 1;
}
