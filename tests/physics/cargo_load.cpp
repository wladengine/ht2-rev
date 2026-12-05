#include "cargo_load.h"
#include "cargo_samples.h"
#include <cstdio>

int main()
{
    std::uint32_t seed = 0x81, digest = 2166136261u;
    for (int i = 0; i < 8192; ++i) {
        auto sample = cargo_samples::next(seed, i);
        float* f = sample.fields;
        int state;
        static_assert(sizeof state == sizeof(float), "legacy hold state is 32 bits");
        std::memcpy(&state, f+10, sizeof state);
        const int limit = ht2::physics::loadCargo({f[4], f[5], f[7]}, f[sample.volume], f[sample.mass],
                                                  f[9], f[6], f[8], state);
        std::memcpy(f+10, &state, sizeof state);
        digest = axle_samples::hash((digest ^ limit) * 16777619u, f, 13);
    }
    if (digest == 0x4b34a33d) return 0;
    std::fprintf(stderr, "cargo load fingerprint %08x, expected Steam 4b34a33d\n", digest);
    return 1;
}
