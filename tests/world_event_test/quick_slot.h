#pragma once

#include <objbase.h>
#pragma comment(lib, "ole32.lib")

struct QuickSlot {
    IStorage *root = nullptr, *games = nullptr, *slot = nullptr;

    explicit QuickSlot(const wchar_t* name = L"\x0411.\x0421\x041e\x0425\x0420") {
        require(SUCCEEDED(CoInitialize(nullptr)), "COM");
        require(SUCCEEDED(StgOpenStorage(L"respawn.pl1", nullptr, STGM_READ | STGM_SHARE_DENY_WRITE, nullptr, 0, &root)),
                "open copied profile");
        require(
            SUCCEEDED(root->OpenStorage(L"listofgames", nullptr, STGM_READ | STGM_SHARE_EXCLUSIVE, nullptr, 0, &games)),
            "listofgames");
        require(SUCCEEDED(games->OpenStorage(name, nullptr,
                                             STGM_READ | STGM_SHARE_EXCLUSIVE, nullptr, 0, &slot)),
                "quick slot");
    }

    void startCampaign(BYTE* settings) {
        settings[24] = 1;
        field<double>(settings, 0) = 1.;
        ROUTINE(Ai_StartGame, 0x434780)(reinterpret_cast<const char*>(slot), 0, settings);
    }

    ~QuickSlot() {
        slot->Release();
        games->Release();
        root->Release();
        CoUninitialize();
    }
};
