extern "C" void __fastcall GridMesh_Reprioritise(BYTE*, void*);

namespace terrain_priorities {
static DWORD milliseconds;
static DWORD WINAPI Clock() { milliseconds += 10; return milliseconds; }
static unsigned __fastcall NoRefinement(void*, void*) { return 0; }

static bool Run(int first, int second, bool stock)
{
    alignas(DWORD) BYTE mesh[96] = {}, camera[96] = {}, nodes[70][64] = {};
    void* methods[] = {nullptr, (void*)NoRefinement};
    F(void**, camera, 0) = methods;
    F(BYTE*, mesh, 4) = camera;
    DWORD queue[3] = {};
    F(void*, mesh, 36) = queue;
    int start = 0;
    for (int ring = 0; ring < 2; ++ring) {
        int length = ring ? second : first;
        if (length) queue[ring] = (DWORD)nodes[start];
        for (int i = 0; i < length; ++i) {
            BYTE* node = nodes[start + i];
            F(BYTE*, node, 4) = nodes[start + (i + 1) % length] + 4;
            F(BYTE*, node, 8) = nodes[start + (i + length - 1) % length] + 4;
            F(float, node, 28) = float(length - i);
            F(unsigned, node, 36) = ~0u; // Culled at any allowed grid depth.
        }
        start += length;
    }
    auto refresh = stock ? reinterpret_cast<decltype(&GridMesh_Reprioritise)>(0x60c6b0) : GridMesh_Reprioritise;
    refresh(mesh, nullptr);
    bool seen[70] = {};
    int visited = 0;
    for (int ring = 0; ring < 2; ++ring) {
        BYTE* head = (BYTE*)queue[ring];
        if (!head) continue;
        BYTE* node = head;
        do {
            int index = 0;
            while (index < start && node != nodes[index]) ++index;
            if (index == start || seen[index] || F(float, node, 28) != 0)
                return false;
            seen[index] = true;
            ++visited;
            BYTE* link = F(BYTE*, node, 4);
            if (F(BYTE*, link, 4) != node + 4) return false;
            node = link - 4;
        } while (node != head);
    }
    return visited == start && queue[2] == 2u * start && !F(BYTE*, mesh, 52);
}

static bool Check()
{
    // The mapped Steam image has no import loader. Advance its one-second
    // cutoff deterministically so a revisiting traversal can finish the test.
    auto& importedClock = *reinterpret_cast<decltype(&Clock)*>(0x64b4c4);
    auto savedClock = importedClock;
    importedClock = Clock;
    milliseconds = 0;
    bool stockRevisited = !Run(3, 3, true) && milliseconds > (1 + 6) * 10;
    importedClock = savedClock;
    int errors = 0;
    for (int a : {0, 1, 3}) for (int b : {0, 1, 3})
        if (!Run(a, b, false)) ++errors;
    for (int b : {15, 16, 17, 48}) if (!Run(16, b, false)) ++errors;
    printf("terrain refresh rings=13 stockRevisited=%d mismatches=%d\n", stockRevisited, errors);
    return stockRevisited && !errors;
}
}
