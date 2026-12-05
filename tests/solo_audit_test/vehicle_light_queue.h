extern "C" void __cdecl EffectList_AddLight(const DWORD*, int, int, const DWORD*, int, int, const void*);
extern "C" void __cdecl VehicleLight_QueueLamp(BYTE*, const Wc_V*, const Wc_V*, int, int);
extern "C" void __cdecl VehicleLight_QueueProjectedMark(const Wc_V*, const Wc_V*, int, int, int);

namespace vehicle_light_queue {
static int allocations;
static bool failAllocation;
alignas(DWORD) static BYTE record[264];
static void* __cdecl Allocate(size_t size)
{
    ++allocations;
    return !failAllocation && size <= sizeof record ? record : nullptr;
}

static bool Check(bool original)
{
    const auto beam = original ? reinterpret_cast<decltype(&EffectList_AddLight)>(0x4b81c0) : EffectList_AddLight;
    const auto lamp = original ? reinterpret_cast<decltype(&VehicleLight_QueueLamp)>(0x4b8320) : VehicleLight_QueueLamp;
    const auto mark = original ? reinterpret_cast<decltype(&VehicleLight_QueueProjectedMark)>(0x4b83f0) : VehicleLight_QueueProjectedMark;
    BYTE*& list = original ? *reinterpret_cast<BYTE**>(0x6961f4) : F(BYTE*, KingBss, 0x6961f4 - 0x68a820);
    BYTE* savedList = list;
    BYTE header[40] = {};
    BYTE* slots[256] = {};
    list = header;
    F(BYTE**, header, 32) = slots;
    const Wc_V position = {1, 2, 3}, direction = {0, 1, 0};
    BYTE* allocate = original ? reinterpret_cast<BYTE*>(0x632643)
        : reinterpret_cast<BYTE*>(static_cast<void* (__cdecl*)(size_t)>(&::operator new));
    BYTE savedCode[5];
    memcpy(savedCode, allocate, sizeof savedCode);
    Redirect(allocate, reinterpret_cast<void*>(Allocate));
    int leaks = 0, nullEntries = 0, errors = 0;
    for (int type = 1; type <= 3; ++type) {
        auto submit = [&]() {
            if (type == 1)
                beam(reinterpret_cast<const DWORD*>(&position), 0, 0,
                     reinterpret_cast<const DWORD*>(&direction), 0, 0, nullptr);
            else if (type == 2) lamp(header, &position, &direction, 1, 2);
            else mark(&position, &direction, 1, 0, 2);
        };
        F(unsigned, header, 36) = 254;
        allocations = 0;
        failAllocation = false;
        submit();
        if (allocations != 1 || F(unsigned, header, 36) != 255 || slots[254] != record || F(int, record, 4) != type)
            ++errors;
        allocations = 0;
        submit();
        leaks += allocations;
        if (F(unsigned, header, 36) != 255 || slots[254] != record || slots[255]) ++errors;
        F(unsigned, header, 36) = 254;
        slots[254] = header;
        failAllocation = true;
        submit();
        if (F(unsigned, header, 36) == 255 && !slots[254]) ++nullEntries;
        else if (F(unsigned, header, 36) != 254 || slots[254] != header) ++errors;
    }
    // Restore the host allocator before any subsequent CRT work.
    DWORD protection;
    if (!VirtualProtect(allocate, sizeof savedCode, PAGE_EXECUTE_READWRITE, &protection)) ExitProcess(2);
    memcpy(allocate, savedCode, sizeof savedCode);
    FlushInstructionCache(GetCurrentProcess(), allocate, sizeof savedCode);
    VirtualProtect(allocate, sizeof savedCode, protection, &protection);
    list = savedList;
    printf("vehicle light queue original=%d full allocations=%d null entries=%d errors=%d\n",
           original, leaks, nullEntries, errors);
    return !errors && leaks == (original ? 3 : 0) && nullEntries == (original ? 3 : 0);
}
}
