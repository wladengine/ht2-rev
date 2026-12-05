#include "ai_chunks.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void print_chunk(const ht2::AiChunk& chunk, void*)
{
    std::printf("%u\t", chunk.depth);
    for (unsigned i = 0; i < 4; ++i) {
        const unsigned c = chunk.tag[i];
        if (c >= 33 && c <= 126 && c != '\\') std::putchar(c);
        else std::printf("\\x%02X", c);
    }
    std::printf("\t%zu\t%u\n", chunk.offset, static_cast<unsigned>(chunk.length));
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
#else
int main(int argc, char** argv)
#endif
{
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
#endif
    if (argc != 2) {
        std::fputs("usage: ai-save-list RAW-FILE\n", stderr);
        return 2;
    }
    std::ifstream input(std::filesystem::path(argv[1]), std::ios::binary | std::ios::ate);
    const std::streamoff size = input.tellg();
    if (size < 0 || size > 0x7fffffff) {
        std::fputs("cannot open input or unsupported stream size\n", stderr);
        return 1;
    }
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    if (!input.seekg(0) || (size && !input.read(reinterpret_cast<char*>(bytes.data()), size))) {
        std::fputs("cannot read input\n", stderr);
        return 1;
    }
    const auto result = ht2::walk_ai_chunks(bytes.data(), bytes.size(), print_chunk);
    if (result.error) {
        std::fprintf(stderr, "%s at byte %zu\n", result.error, result.offset);
        return 1;
    }
    return 0;
}
