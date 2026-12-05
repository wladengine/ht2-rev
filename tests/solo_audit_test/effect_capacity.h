extern "C" void __fastcall RefStack_Push(BYTE*, void*, void*);
extern "C" void* __fastcall RefStack_Pop(BYTE*, void*);
extern "C" BYTE* __fastcall ShadowStack_Push(BYTE*, void*);
extern "C" BYTE* __fastcall ShadowStack_Pop(BYTE*, void*);
extern "C" BYTE* __fastcall Fx_SetVtbl89c(BYTE*, void*);
extern "C" void __fastcall Fx_SpawnAt(BYTE*, void*, int, int, const float*);

namespace effect_capacity {
static bool Stacks(bool original) {
    const auto push = original ? reinterpret_cast<decltype(&RefStack_Push)>(0x4c8040) : RefStack_Push;
    const auto pop = original ? reinterpret_cast<decltype(&RefStack_Pop)>(0x4c8080) : RefStack_Pop;
    const auto shadowPush = original ? reinterpret_cast<decltype(&ShadowStack_Push)>(0x579890) : ShadowStack_Push;
    const auto shadowPop = original ? reinterpret_cast<decltype(&ShadowStack_Pop)>(0x5798d0) : ShadowStack_Pop;
    DWORD reflection[101] = {};
    BYTE* refs = reinterpret_cast<BYTE*>(reflection);
    static BYTE frames[50][6928];
    struct { BYTE* base; unsigned depth; } shadows = {frames[0], 0};
    BYTE* pool = reinterpret_cast<BYTE*>(&shadows);
    int objects[101];
    char& logName = original ? *reinterpret_cast<char*>(0x67fb5c) : F(char, KingData, 0x67fb5c - 0x66c000);
    char saved = logName;
    logName = 0;
    bool ok = true;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i <= 100; ++i) push(refs, nullptr, &objects[i]);
        if (reflection[100] != 100) ok = false;
        for (int i = 99; i >= 0; --i) if (pop(refs, nullptr) != &objects[i]) ok = false;
        if (pop(refs, nullptr) || reflection[100]) ok = false;
        for (int i = 0; i < 50; ++i) if (shadowPush(pool, nullptr) != frames[i]) ok = false;
        if (shadowPush(pool, nullptr) || shadows.depth != 50) ok = false;
        for (int i = 49; i >= 0; --i) if (shadowPop(pool, nullptr) != frames[i]) ok = false;
        if (shadowPop(pool, nullptr) || shadows.depth) ok = false;
    }
    logName = saved;
    printf("reflection and shadow limits original=%d refillPasses=2 match=%d\n", original, ok);
    return ok;
}

static bool Spawn() {
    DWORD reflection[101] = {};
    BYTE* refs = reinterpret_cast<BYTE*>(reflection);
    BYTE manager[80] = {}, camera[1472] = {};
    BYTE*& game = F(BYTE*, KingBss, 0x6d2078 - 0x68a820);
    BYTE* previous = game;
    game = camera;
    F(BYTE*, manager, 76) = refs;
    float triangle[24] = {};
    // A patch with no receiving surfaces fails cleanly in the real builder.
    auto spawn = [&]() { Fx_SpawnAt(manager, nullptr, 0, 0, triangle); };
    spawn();
    bool ok = reflection[100] == 0;
    void* queued[100];
    for (int i = 0; i < 100; ++i) {
        queued[i] = Fx_SetVtbl89c(static_cast<BYTE*>(::operator new(2220)), nullptr);
        RefStack_Push(refs, nullptr, queued[i]);
        if (i == 98) spawn(); // Last available slot, followed by a normal rollback.
    }
    spawn(); // Full stack must retain every previously accepted patch.
    unsigned retained = reflection[100];
    while (reflection[100]) {
        unsigned i = reflection[100] - 1;
        void* patch = RefStack_Pop(refs, nullptr);
        if (i >= 100 || patch != queued[i]) ok = false;
        ::operator delete(patch);
    }
    game = previous;
    printf("reflection producer retained=%u order=%d\n", retained, ok);
    return retained == 100 && ok;
}
}
