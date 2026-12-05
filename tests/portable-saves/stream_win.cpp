#include "ai_stream_win.h"

#include <cstdio>
#include <cstring>

// A real memory stream starting partway through yields fewer bytes than Stat reports.
// This exercises the same short-read contract as a backing store that ends early.
int main()
{
    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream))) return 2;
    const BYTE source[] = {'T', 'O', 'T', 'L', 0, 0, 0, 0};
    ULONG written = 0;
    if (stream->Write(source, sizeof source, &written) != S_OK || written != sizeof source) return 2;
    ht2::AiStreamBytes bytes;
    LARGE_INTEGER start{};
    if (FAILED(stream->Seek(start, STREAM_SEEK_SET, nullptr))) return 2;
    if (!ht2::read_stream_bytes(stream, bytes) || bytes.size != sizeof source ||
        std::memcmp(bytes.data, source, sizeof source)) return 1;
    start.QuadPart = 1;
    if (FAILED(stream->Seek(start, STREAM_SEEK_SET, nullptr))) return 2;
    const bool accepted = ht2::read_stream_bytes(stream, bytes);
    stream->Release();
    if (accepted) {
        std::fputs("accepted a short IStream read\n", stderr);
        return 1;
    }
    return 0;
}
