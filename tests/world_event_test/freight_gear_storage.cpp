#include <windows.h>
#include <objbase.h>
#include "../../src/ai/freight_gears.h"
#include <cstdio>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main()
{
    ILockBytes* bytes = nullptr;
    IStorage* storage = nullptr;
    CHECK(SUCCEEDED(CreateILockBytesOnHGlobal(nullptr, TRUE, &bytes)));
    CHECK(SUCCEEDED(StgCreateDocfileOnILockBytes(bytes, STGM_CREATE | STGM_READWRITE |
                                                  STGM_SHARE_EXCLUSIVE, 0, &storage)));
    using namespace freight_gears;
    auto& drive = Drivers()["driver"];
    drive.model = 24;
    drive.last = 9.75;
    drive.shift = {5, .375, .125};
    CHECK(Save(storage, 10, true));
    Load(storage, 100, true);
    CHECK(Drivers().size() == 1);
    auto restored = Drivers().at("driver");
    CHECK(restored.model == 24 && restored.last == 99.75 && restored.shift.gear == 5);
    CHECK(restored.shift.remaining == .375 && restored.shift.engaged == .125);
    IStream* stream = nullptr;
    CHECK(SUCCEEDED(storage->OpenStream(L"FreightGears1", nullptr,
                                         STGM_WRITE | STGM_SHARE_EXCLUSIVE, 0, &stream)));
    ULARGE_INTEGER length{};
    length.QuadPart = sizeof(Record) - 1;
    CHECK(SUCCEEDED(stream->SetSize(length)));
    stream->Release();
    Load(storage, 200, true);
    CHECK(Drivers().empty());
    CHECK(Save(storage, 200, false));
    CHECK(storage->OpenStream(L"FreightGears1", nullptr, STGM_READ | STGM_SHARE_EXCLUSIVE,
                               0, &stream) == STG_E_FILENOTFOUND);
    storage->Release();
    bytes->Release();
}
