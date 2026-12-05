extern "C" bool __cdecl EventPool_AllowsWheelFountain();
extern "C" void __cdecl Gauge_Create(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, double, int);
extern "C" BYTE* __fastcall Fountain_Construct(BYTE*, void*, int, float, float, float, float, float, float,
                                               double, int, int, int);

namespace wheel_fountains {
static bool Check()
{
    BYTE* pool = KingBss + (0x7200c0 - 0x68a820);
    BYTE saved[20], used[500];
    memcpy(saved, pool, sizeof saved);
    F(unsigned, pool, 4) = sizeof used;
    F(BYTE*, pool, 12) = used;
    int errors = 0;
    for (int free : {0, 1, 61, 62, 63, 64, 499, 500}) {
        memset(used, 1, sizeof used);
        // An occupied slot can occur anywhere in the ring.
        for (int i = 0; i < free; ++i) used[(i * 37) % 500] = 0;
        if (EventPool_AllowsWheelFountain() != (free > 62)) ++errors;
    }
    memset(used, 1, sizeof used);
    BYTE* tables = KingBss + (0x70ebfc - 0x68a820);
    BYTE savedTables[5 * 100 * sizeof(DWORD)], expectedTables[sizeof savedTables];
    memcpy(savedTables, tables, sizeof savedTables);
    DWORD& ready = F(DWORD, KingBss, 0x70f3d0 - 0x68a820);
    DWORD savedReady = ready;
    for (int seed : {7, 29, 101}) for (int alternate : {0, 1}) {
        DWORD colors[] = {0xff1e1e1e, alternate ? 0xff323c1eu : 0xff646464u};
        alignas(DWORD) BYTE fountain[32] = {};
        srand(seed);
        Fountain_Construct(fountain, nullptr, 10, 0, 0, 0, 1, 0, 0, 1.0, (int)colors, 2, 0);
        auto destroy = reinterpret_cast<void(__fastcall*)(BYTE*, void*, int)>(*F(void**, fountain, 0));
        destroy(fountain, nullptr, 0);
        memcpy(expectedTables, tables, sizeof expectedTables);
        int next = rand();
        // 500 draws initialise the shared tables, plus three for each stream.
        srand(seed);
        for (int i = 0; i < 530; ++i) rand();
        if (rand() != next) ++errors;
        srand(seed);
        memset(tables, 0x5a, sizeof expectedTables);
        ready = 0;
        Gauge_Create(0, 0, 0, 0x3f800000, 0, 0, 7.0, alternate);
        if (rand() != next || ready != 1 || memcmp(tables, expectedTables, sizeof expectedTables)) ++errors;
    }
    memcpy(tables, savedTables, sizeof savedTables);
    ready = savedReady;
    memcpy(pool, saved, sizeof saved);
    printf("wheel fountain reserve cases=8 RNG cases=6 mismatches=%d\n", errors);
    return !errors;
}
}
