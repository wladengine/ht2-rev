// Exercise the three production refresh paths without opening the game window.
namespace slot_test {
extern "C" void Save_ListEntries(const char*, BYTE*);
extern "C" void __fastcall Screen_SetPlayer(BYTE*, void*, int);
extern "C" void __fastcall SaveScreen_Command(BYTE*, void*, int);
extern "C" void __fastcall Shell51e7a0_Apply(BYTE*, void*);
extern "C" void* __stdcall Save_OpenStorage(const char*, int);
extern "C" int __fastcall Win_Activate(BYTE*, void*);
extern "C" void __fastcall List_Clear(BYTE*, void*);
extern "C" int __fastcall List_Draw(BYTE*, void*, BYTE*, int, int, int);
extern "C" void Font_DrawText(BYTE*, int, int, int, BYTE*, const BYTE*, DWORD, int);
extern "C" int __fastcall Ctl_DrawAll(BYTE*, void*, int, int, int, int);
extern "C" void Ctl_DrawFrame(BYTE*, const int*, DWORD, int, int, int, int, int, int, int, BYTE*, int);
static IStorage* profile;
static int strings;
static char drawn[16][64];

static void* __stdcall Open(const char*, int) { profile->AddRef(); return profile; }
static int __fastcall Activate(BYTE*, void*) { return 0; }
static int __fastcall Children(BYTE*, void*, int, int, int, int) { return 0; }
static void Frame(BYTE*, const int*, DWORD, int, int, int, int, int, int, int, BYTE*, int) {}
static void Text(BYTE*, int, int, int width, BYTE*, const BYTE* text, DWORD, int)
{
    if (strings >= 16 || width <= (int)strlen((const char*)text) * 6) ExitProcess(8);
    strcpy_s(drawn[strings++], (const char*)text);
}
static void Require(HRESULT hr)
{
    if (FAILED(hr)) { fprintf(stderr, "slot fixture HRESULT %08lx\n", hr); ExitProcess(8); }
}
static void Write(IStorage* games, const wchar_t* key, int year)
{
    IStorage* slot;
    Require(games->CreateStorage(key, STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, 0, &slot));
    if (!wcscmp(key, L"Thumbnail")) {
        IStream* stream;
        Require(slot->CreateStream(L"cont", STGM_WRITE | STGM_SHARE_EXCLUSIVE, 0, 0, &stream));
        BYTE header[] = {72, 54, 8, 2, 12, 4, 5, 6};
        Require(stream->Write(header, sizeof header, nullptr));
        stream->Release();
    }
    slot->Release();
    SYSTEMTIME local = {}, utc;
    local.wMonth = 6; local.wDay = 10; local.wHour = 12; local.wMinute = 34;
    local.wYear = (WORD)year;
    FILETIME ft = {};
    if (year && (!TzSpecificLocalTimeToSystemTime(nullptr, &local, &utc) || !SystemTimeToFileTime(&utc, &ft)))
        ExitProcess(8);
    Require(games->SetElementTimes(key, &ft, nullptr, &ft));
}
static bool Run()
{
    Require(CoInitialize(nullptr));
    Require(StgCreateDocfile(nullptr, STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE |
                             STGM_DELETEONRELEASE, 0, &profile));
    IStorage* games;
    Require(profile->CreateStorage(L"ListOfGames", STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, 0, &games));
    Write(games, L"Zulu", 2024);
    Write(games, L"Missing", 0);
    Write(games, L"Thumbnail", 0);
    Write(games, L"Alpha", 2025);
    Write(games, L"Beta", 2025);
    games->Release();
    Redirect((void*)Save_OpenStorage, (void*)Open);
    Redirect((void*)Win_Activate, (void*)Activate);
    Redirect((void*)Ctl_DrawAll, (void*)Children);
    Redirect((void*)Ctl_DrawFrame, (void*)Frame);
    Redirect((void*)Font_DrawText, (void*)Text);
    BYTE shell[1400] = {}, owner[720] = {}, list[352] = {}, bar[344] = {}, font[42] = {}, button[64] = {};
    SetGlobal(0x6cecd8, (int)owner);
    SetGlobal(0x6cec6c, (int)shell);
    F(int, font, 20) = 10; F(int, font, 24) = 6;
    F(void*, list, 16) = F(void*, list, 20) = font;
    F(void*, list, 340) = bar; F(int, list, 308) = 120; F(int, list, 320) = 240;
    bool ok = true;
    for (int pass = 0; pass < 2; ++pass) {
        if (pass) {
            Require(profile->OpenStorage(L"ListOfGames", nullptr, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, nullptr, 0, &games));
            Write(games, L"Zulu", 2026);
            games->Release();
        }
        const char* keys[] = {pass ? "Zulu" : "Alpha", pass ? "Alpha" : "Beta", pass ? "Beta" : "Zulu", "Thumbnail", "Missing"};
        const char* dates[] = {pass ? "10.06.2026 12:34" : "10.06.2025 12:34", "10.06.2025 12:34",
                               pass ? "10.06.2025 12:34" : "10.06.2024 12:34", "08.02.2012 04:05", "--"};
        for (int view = 0; view < 3; ++view) {
            if (view == 0) Save_ListEntries("fixture", list);
            if (view == 1) {
                F(void*, owner, 500) = list;
                Screen_SetPlayer(owner, nullptr, 0);
            }
            if (view == 2) {
                F(void*, owner, 500) = button; F(void*, owner, 504) = list;
                Shell51e7a0_Apply(owner, nullptr);
            }
            ok &= F(int, list, 328) == 5 && F(void*, list, 300) == F(void*, list, 296);
            BYTE* item = F(BYTE*, list, 296);
            strings = 0;
            List_Draw(list, nullptr, nullptr, 0, 0, 0);
            ok &= strings == (view ? 10 : 5);
            for (int i = 0; i < 5 && item; ++i, item = F(BYTE*, item, 8)) {
                ok &= strcmp(F(const char*, item, 12), keys[i]) == 0;
                if (view) ok &= !strcmp(drawn[i*2], dates[i]) && !strcmp(drawn[i*2+1], keys[i]);
                else ok &= !strcmp(drawn[i], keys[i]);
            }
            if (view == 1) {
                // Pick the second visible row, as a click on the save list does.
                F(BYTE*, list, 300) = F(BYTE*, F(BYTE*, list, 296), 8);
                SaveScreen_Command(owner + 64, nullptr, 117);
                ok &= !strcmp((const char*)owner + 372, keys[1]);
            }
            List_Clear(list, nullptr);
        }
    }
    // Follow the writer's STGM_CREATE overwrite without supplying a test
    // timestamp. The compound file must refresh this slot on its own.
    Require(profile->OpenStorage(L"ListOfGames", nullptr, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, nullptr, 0, &games));
    Write(games, L"LongOriginalSlotNameForPanel", 2027);
    games->Release();
    F(void*, owner, 500) = list;
    F(int, list, 320) = 200;
    Screen_SetPlayer(owner, nullptr, 0);
    strings = 0;
    List_Draw(list, nullptr, nullptr, 0, 0, 0);
    const char* dots = strstr(drawn[1], "...");
    ok &= strings == 12 && dots && dots != drawn[1] && dots[3] == 0;
    SaveScreen_Command(owner + 64, nullptr, 117);
    ok &= !strcmp((const char*)owner + 372, "LongOriginalSlotNameForPanel");
    List_Clear(list, nullptr);
    Require(profile->OpenStorage(L"ListOfGames", nullptr, STGM_READWRITE | STGM_SHARE_EXCLUSIVE, nullptr, 0, &games));
    FILETIME now;
    IStorage* rewritten;
    Require(games->CreateStorage(L"Thumbnail", STGM_CREATE | STGM_READWRITE | STGM_SHARE_EXCLUSIVE, 0, 0, &rewritten));
    IStream* state;
    Require(rewritten->CreateStream(L"state", STGM_WRITE | STGM_SHARE_EXCLUSIVE, 0, 0, &state));
    DWORD value = 6;
    Require(state->Write(&value, sizeof value, nullptr));
    state->Release();
    rewritten->Release();
    Require(games->OpenStorage(L"Thumbnail", nullptr, STGM_READ | STGM_SHARE_EXCLUSIVE, nullptr, 0, &rewritten));
    STATSTG fresh;
    Require(rewritten->Stat(&fresh, STATFLAG_NONAME));
    GetSystemTimeAsFileTime(&now);
    auto ticks = [](FILETIME t) { return ((LONGLONG)t.dwHighDateTime << 32) | t.dwLowDateTime; };
    LONGLONG age = ticks(now) - ticks(fresh.mtime);
    ok &= age >= -600000000 && age <= 600000000; // within one minute of the write
    rewritten->Release();
    games->Release();
    profile->Release(); CoUninitialize();
    printf("save slots: three views, overwrite, ties, missing time, row keys and captions %s\n", ok ? "PASS" : "FAIL");
    return ok;
}
}
