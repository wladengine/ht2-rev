#pragma once

#include <objbase.h>

namespace ht2 {
// The slot owns XAI. Keep the allocation alive through the legacy decoder and its callbacks.
struct AiStreamBytes {
    BYTE* data = nullptr;
    ULONG size = 0;
    AiStreamBytes() = default;
    AiStreamBytes(const AiStreamBytes&) = delete;
    AiStreamBytes& operator=(const AiStreamBytes&) = delete;
    ~AiStreamBytes() { CoTaskMemFree(data); }
};

enum class StreamError { none, open, read };

inline bool read_stream_bytes(IStream* stream, AiStreamBytes& bytes)
{
    STATSTG st{};
    HRESULT hr = stream->Stat(&st, STATFLAG_NONAME);
    // The x86 game represents cursor differences and rounded block sizes as signed ints.
    if (SUCCEEDED(hr) && st.cbSize.QuadPart <= 0x7fffffffu) {
        const ULONG size = st.cbSize.LowPart;
        BYTE* data = static_cast<BYTE*>(CoTaskMemAlloc(size ? size : 1));
        ULONG read = 0;
        if (data && stream->Read(data, size, &read) == S_OK && read == size) {
            CoTaskMemFree(bytes.data);
            bytes.data = data;
            bytes.size = size;
            return true;
        }
        CoTaskMemFree(data);
    }
    return false;
}

inline StreamError read_ai_stream(IStorage* slot, AiStreamBytes& bytes)
{
    IStream* stream;
    if (FAILED(slot->OpenStream(L"XAI", nullptr, STGM_READ | STGM_SHARE_EXCLUSIVE, 0, &stream)))
        return StreamError::open;
    const bool ok = read_stream_bytes(stream, bytes);
    stream->Release();
    return ok ? StreamError::none : StreamError::read;
}
}
