#include "../physics/cargo_samples.h"

extern "C" int __fastcall Limit_Share(BYTE*, void*, float*, float*);

namespace cargo_load {
// Capacity (kg and cubic metres), minimum carried mass, and the two demands.
// Real vehicles can pass their own stored demands back into the allocator.
static bool Check()
{
    const auto stock = reinterpret_cast<decltype(&Limit_Share)>(0x556780);
    int errors = 0, counts[3] = {};
    std::uint32_t seed = 0x81, digest = 2166136261u;
    for (int i = 0; i < 8192; ++i) {
        auto sample = cargo_samples::next(seed, i);
        auto rebuilt = sample;
        float* expected = sample.fields;
        float* actual = rebuilt.fields;
        const int which = stock(reinterpret_cast<BYTE*>(expected), nullptr, expected+sample.volume, expected+sample.mass);
        const int got = Limit_Share(reinterpret_cast<BYTE*>(actual), nullptr, actual+sample.volume, actual+sample.mass);
        if (which < 0 || which > 2) return false;
        ++counts[which];
        digest = axle_samples::hash((digest ^ which) * 16777619u, expected, 13);
        if (got != which || memcmp(actual, expected, sizeof sample.fields)) {
            if (!errors) printf("cargo load first unequal case=%d bound=%d/%d\n", i, which, got);
            ++errors;
        }
    }
    printf("cargo allocation cases=8192 bounds=%d/%d/%d steam=%08x mismatches=%d\n",
           counts[0], counts[1], counts[2], digest, errors);
    return !errors && counts[0] && counts[1] && counts[2];
}
}
