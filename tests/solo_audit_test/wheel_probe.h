#include "../physics/probe_samples.h"

extern "C" int __fastcall Wheel_FindGround(BYTE*, void*, int, const float*, BYTE*, int);
extern "C" int __fastcall Wheels_FindGround(BYTE*);

namespace wheel_probe {
static float segments[3][6];
static int attempts, count;
static int __fastcall Query(void*, void*, int, BYTE* node)
{
    if (count >= 3) return 1;
    memcpy(segments[count], node+76, sizeof segments[count]);
    return ++count == attempts;
}
static double __cdecl Clock() { return 0; }

// Supply one known contact, then take the normal body-replaced exit on
// the next wheel, before the unrelated water and body-part queries.
static int __fastcall ContactQuery(BYTE* body, void*, int, const float*, BYTE*, int wheel)
{
    if (wheel == 0) return 1;
    F(int, body, 15444) = 1;
    return 0;
}

static bool CheckContactPoints()
{
    static BYTE stockBody[17000], candidateBody[17000];
    const auto stock = reinterpret_cast<decltype(&Wheels_FindGround)>(0x504d30);
    void* queries[] = {reinterpret_cast<void*>(0x503e30), reinterpret_cast<void*>(Wheel_FindGround)};
    BYTE saved[2][5];
    for (int i = 0; i < 2; ++i) {
        memcpy(saved[i], queries[i], sizeof saved[i]);
        Redirect(queries[i], reinterpret_cast<void*>(ContactQuery));
    }
    std::uint32_t seed = 0x81, digest = 2166136261u;
    int differences = 0;
    F(int, stockBody, 3540) = 2;
    for (int i = 0; i < 4096; ++i) {
        const auto sample = probe_samples::nextContact(seed, i);
        F(int, stockBody, 15444) = 0;
        memcpy(stockBody + 248, sample.point, sizeof sample.point);
        memcpy(stockBody + 260, sample.normal, sizeof sample.normal);
        F(float, stockBody, 3644) = sample.offset;
        memcpy(candidateBody, stockBody, sizeof stockBody);
        stock(stockBody);
        Wheels_FindGround(candidateBody);
        digest = axle_samples::hash(digest, reinterpret_cast<float*>(stockBody + 100), 3);
        differences += memcmp(stockBody + 100, candidateBody + 100, 12) != 0;
    }
    for (int i = 0; i < 2; ++i) {
        DWORD protection;
        if (!VirtualProtect(queries[i], sizeof saved[i], PAGE_EXECUTE_READWRITE, &protection)) ExitProcess(2);
        memcpy(queries[i], saved[i], sizeof saved[i]);
        FlushInstructionCache(GetCurrentProcess(), queries[i], sizeof saved[i]);
        VirtualProtect(queries[i], sizeof saved[i], protection, &protection);
    }
    printf("wheel contact points cases=4096 steam=%08x mismatches=%d\n", digest, differences);
    return differences == 0;
}

static bool Check()
{
    const auto stock = reinterpret_cast<decltype(&Wheel_FindGround)>(0x503e30);
    Redirect((void*)0x6037e0, (void*)Clock);
    static BYTE body[17000];
    void* methods[14] = {};
    methods[13] = (void*)Query;
    void** object = methods;
    const int wheel = 2;
    F(int, body, 7156 + 4*wheel) = 1;
    gameplay::SetWorld(0x702630, 0.f);
    gameplay::SetWorld(0x702634, 0.f);
    gameplay::SetWorld(0x702638, 1.f);
    std::uint32_t seed = 0x81, digest = 2166136261u;
    int errors = 0;
    for (int i = 0; i < 8192; ++i) {
        const auto sample = probe_samples::next(seed, i);
        attempts = sample.attempts;
        memcpy(body+40, sample.axis, 12);
        F(float, body, 3520) = sample.speed;
        F(float, body, 7028 + 4*wheel) = sample.spring;
        gameplay::SetWorld(0x6974c2, sample.stepMs);
        float expected[3][6];
        count = 0;
        F(DWORD, body, 272 + 248*wheel) = 0;
        stock(body, nullptr, 1, sample.hub, (BYTE*)&object, wheel);
        if (count != attempts) return false;
        memcpy(expected, segments, count * sizeof segments[0]);
        for (int j = 0; j < count; ++j)
            digest = axle_samples::hash(digest, expected[j], 6);
        count = 0;
        F(DWORD, body, 272 + 248*wheel) = 0;
        Wheel_FindGround(body, nullptr, 1, sample.hub, (BYTE*)&object, wheel);
        if (count != attempts || memcmp(expected, segments, count * sizeof segments[0])) {
            if (errors < 2) printf("wheel probe mismatch case=%d attempts=%d\n", i, count);
            ++errors;
        }
    }
    printf("wheel ground probes cases=8192 steam=%08x mismatches=%d\n", digest, errors);
    return !errors;
}
}
