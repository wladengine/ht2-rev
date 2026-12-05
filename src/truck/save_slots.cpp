#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <stdlib.h>
#include <stdio.h>
#include "save_slots.h"

struct SlotRecord {
    SaveSlot slot;
    FILETIME stamp;
};

static int __cdecl CompareSlots(const void* left, const void* right)
{
    const SlotRecord& a = *static_cast<const SlotRecord*>(left);
    const SlotRecord& b = *static_cast<const SlotRecord*>(right);
    int order = CompareFileTime(&b.stamp, &a.stamp);
    return order ? order : wcscmp(a.slot.name, b.slot.name);
}

// Older profiles can lose the directory times when a tool copies their
// streams. The original "cont" thumbnail header also records local time.
static FILETIME SlotTime(IStorage* games, const STATSTG& st)
{
    if (st.mtime.dwHighDateTime || st.mtime.dwLowDateTime)
        return st.mtime;
    IStorage* slot;
    if (FAILED(games->OpenStorage(st.pwcsName, nullptr, STGM_READ | STGM_SHARE_EXCLUSIVE, nullptr, 0, &slot)))
        return st.ctime;
    IStream* thumbnail;
    BYTE header[8];
    ULONG read = 0;
    HRESULT hr = slot->OpenStream(L"cont", nullptr, STGM_READ | STGM_SHARE_EXCLUSIVE, 0, &thumbnail);
    if (SUCCEEDED(hr)) {
        hr = thumbnail->Read(header, sizeof header, &read);
        thumbnail->Release();
    }
    slot->Release();
    if (SUCCEEDED(hr) && read == sizeof header && header[0] && header[1] && header[4] < 100) {
        SYSTEMTIME local = {}, utc;
        local.wDay = header[2];
        local.wMonth = header[3];
        local.wYear = 2000 + header[4];
        local.wHour = header[5];
        local.wMinute = header[6];
        local.wSecond = header[7];
        FILETIME stamp;
        if (TzSpecificLocalTimeToSystemTime(nullptr, &local, &utc) && SystemTimeToFileTime(&utc, &stamp))
            return stamp;
    }
    return st.ctime;
}

long ReadSaveSlots(IStorage* games, SaveSlotVisitor visit, void* context)
{
    IEnumSTATSTG* entries = nullptr;
    HRESULT hr = games->EnumElements(0, nullptr, 0, &entries);
    if (FAILED(hr))
        return hr;

    SlotRecord* rows = nullptr;
    size_t count = 0, capacity = 0;
    STATSTG st;
    while ((hr = entries->Next(1, &st, nullptr)) == S_OK) {
        if (st.type == STGTY_STORAGE && st.pwcsName && *st.pwcsName) {
            if (count == capacity) {
                size_t next = capacity ? capacity * 2 : 16;
                SlotRecord* larger = next <= SIZE_MAX / sizeof(*rows) && next > capacity
                    ? static_cast<SlotRecord*>(realloc(rows, next * sizeof(*rows))) : nullptr;
                if (!larger) {
                    CoTaskMemFree(st.pwcsName);
                    hr = E_OUTOFMEMORY;
                    break;
                }
                rows = larger;
                capacity = next;
            }
            SlotRecord& row = rows[count++];
            row.stamp = SlotTime(games, st);
            lstrcpynW(row.slot.name, st.pwcsName, 32);
            SYSTEMTIME utc, local;
            if ((row.stamp.dwHighDateTime || row.stamp.dwLowDateTime)
                && FileTimeToSystemTime(&row.stamp, &utc)
                && SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local))
                sprintf_s(row.slot.localTime, "%02u.%02u.%04u %02u:%02u",
                          local.wDay, local.wMonth, local.wYear, local.wHour, local.wMinute);
            else
                strcpy_s(row.slot.localTime, "--");
        }
        CoTaskMemFree(st.pwcsName);
    }
    entries->Release();
    if (SUCCEEDED(hr) && count) {
        qsort(rows, count, sizeof(*rows), CompareSlots);
        for (size_t i = 0; i < count; ++i)
            visit(rows[i].slot, context);
    }
    free(rows);
    return FAILED(hr) ? hr : S_OK;
}
