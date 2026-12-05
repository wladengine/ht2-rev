#pragma once

#include <stddef.h>
#include <stdint.h>

namespace ht2 {
struct AiChunk {
    const uint8_t* tag;  // Four bytes borrowed from the input.
    size_t offset;      // Absolute offset of the header.
    uint32_t length;    // Payload bytes, excluding padding.
    unsigned depth;
};

struct ParseResult {
    const char* error;  // Null on success. On truncation offset is the first unavailable byte.
    size_t offset;
};

using ChunkVisitor = void (*)(const AiChunk&, void*);

// Walk XAI framing in file order. A visitor can receive a prefix before an error.
// Leaf game-state fields are opaque. Bytes must remain available throughout the call.
ParseResult walk_ai_chunks(const uint8_t* bytes, size_t size, ChunkVisitor visit = nullptr,
                           void* context = nullptr);
}
