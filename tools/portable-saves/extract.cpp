#include "ai_stream_win.h"
#include <cstdio>

namespace {
struct Storage {
    IStorage* ptr = nullptr;
    ~Storage() { if (ptr) ptr->Release(); }
};

int extract(const wchar_t* profile, const wchar_t* name, const wchar_t* output)
{
    Storage root, games, slot;
    const DWORD mode = STGM_READ | STGM_SHARE_EXCLUSIVE;
    if (FAILED(StgOpenStorage(profile, nullptr, STGM_READ | STGM_SHARE_DENY_WRITE, nullptr, 0, &root.ptr)) ||
        FAILED(root.ptr->OpenStorage(L"listofgames", nullptr, mode, nullptr, 0, &games.ptr)) ||
        FAILED(games.ptr->OpenStorage(name, nullptr, mode, nullptr, 0, &slot.ptr))) {
        std::fputs("cannot open profile or save slot\n", stderr);
        return 1;
    }
    ht2::AiStreamBytes bytes;
    if (ht2::read_ai_stream(slot.ptr, bytes) != ht2::StreamError::none) {
        std::fputs("cannot read XAI stream\n", stderr);
        return 1;
    }
    FILE* f = _wfopen(output, L"wbx");
    if (!f) {
        std::fputs("cannot create new output file\n", stderr);
        return 1;
    }
    const bool written = std::fwrite(bytes.data, 1, bytes.size, f) == bytes.size;
    if (std::fclose(f) || !written) {
        _wremove(output);
        std::fputs("cannot write XAI stream\n", stderr);
        return 1;
    }
    return 0;
}
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 4) {
        std::fputs("usage: ai-save-extract PROFILE SLOT NEW-RAW-FILE\n", stderr);
        return 2;
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    const int rc = extract(argv[1], argv[2], argv[3]);
    CoUninitialize();
    return rc;
}
