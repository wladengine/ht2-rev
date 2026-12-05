#include "../physics/surface_samples.h"

extern "C" int __fastcall Wheel_Surface(BYTE*, void*, BYTE*, int);

namespace wheel_surface {
static bool Check()
{
    const auto stock = reinterpret_cast<decltype(&Wheel_Surface)>(0x502780);
    // Both copies draw from the same seeded CRT, once per matching test.
    Redirect((void*)0x61edde, (void*)rand);
    static BYTE original[17000], candidate[17000];
    BYTE contact[128] = {};
    const float params[] = {.75f, .00390625f};
    int material[] = {1, 1, 2, (int)params};
    F(int*, contact, 100) = material;
    gameplay::SetWorld(0x69784c, 0);
    gameplay::SetWorld(0x696bdc, 1.f);
    std::uint32_t seed = 0x81, digest = 2166136261u;
    int errors[10] = {}, badDraws = 0, other = 0;
    for (int i = 0; i < 8192; ++i) {
        const auto s = surface_samples::next(seed, i);
        int which = i % 10, wheel = s.wheel;
        material[1] = s.material;
        memset(original, 0, sizeof original);
        F(float, original, 16164) = 1.f;
        F(int, original, 10092) = s.mode;
        F(WORD, original, 6564 + 2*wheel) = s.airborne;
        F(float, original, 3644 + 4*wheel) = s.displacement;
        F(float, original, 3676 + 4*wheel) = s.rate;
        F(float, original, 8092 + 4*wheel) = s.travel;
        F(float, original, 6500 + 4*wheel) = s.speed;
        F(float, original, 6748 + 4*wheel) = s.slip;
        F(float, original, 6780 + 4*wheel) = s.lateralSlip;
        gameplay::SetWorld(0x6974c2, s.stepMs);
        memcpy(candidate, original, sizeof original);
        srand(seed);
        const int type = stock(original, nullptr, contact, wheel);
        const int nextDraw = rand();
        srand(seed);
        const int rebuilt = Wheel_Surface(candidate, nullptr, contact, wheel);
        if (rand() != nextDraw) ++badDraws;
        if (type != rebuilt || type != material[1]) ++other;
        if (memcmp(original, candidate, sizeof original)) {
            if (!errors[which]) {
                for (int off = 0; off < (int)sizeof original; off += 4)
                    if (F(DWORD, original, off) != F(DWORD, candidate, off))
                        printf("surface kind=%d i=%d off=%d stock=%08x candidate=%08x\n",
                               type, i, off, F(DWORD, original, off), F(DWORD, candidate, off));
            }
            ++errors[which];
        }
        for (int off : {3644, 3676}) digest = axle_samples::hash(digest, (float*)(original+off+4*wheel), 1);
    }
    printf("wheel surface cases=8192 steam=%08x RNG=%d kind=%d by material", digest, badDraws, other);
    for (int n : errors) printf(" %d", n);
    puts("");
    for (int n : errors) if (n) return false;
    return !badDraws && !other;
}
}
