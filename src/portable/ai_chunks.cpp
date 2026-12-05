#include "ai_chunks.h"

#include <string.h>

namespace ht2 {
namespace {
uint32_t little32(const uint8_t* p)
{
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

enum class Layout { stream, total, players, towns, presents, list, player, player_data, state, gilt, leaf };

Layout child_layout(Layout parent, const uint8_t* tag)
{
    auto is = [tag](const char* name) { return memcmp(tag, name, 4) == 0; };
    switch (parent) {
    case Layout::stream: return Layout::total; // TOTL checked at entry
    case Layout::total:
        if (is("PLRS")) return Layout::players;
        if (is("TWNS")) return Layout::towns;
        if (is("PRSS")) return Layout::presents;
        if (is("RDDD") || is("AMBS") || is("OBSS")) return Layout::list;
        break;
    case Layout::players: if (is("PLYR")) return Layout::player; break;
    case Layout::player: if (is("PLYD")) return Layout::player_data; break;
    case Layout::player_data: if (is("SBLK")) return Layout::state; break;
    case Layout::state: if (is("GILT")) return Layout::gilt; break;
    default: break;
    }
    return Layout::leaf;
}

struct Range {
    size_t pos, end;
    size_t left() const { return end - pos; }
};

struct Walker {
    const uint8_t* bytes;
    ChunkVisitor visit;
    void* context;
    ParseResult result;

    bool fail(const char* error, size_t offset)
    {
        result = {error, offset};
        return false;
    }

    bool skip(Range& r, size_t n)
    {
        if (n > r.left()) return fail("truncated field", r.end);
        r.pos += n;
        return true;
    }

    bool children(Range r, Layout parent, unsigned depth)
    {
        while (r.left())
            if (!block(r, parent, depth)) return false;
        return true;
    }

    bool block(Range& r, Layout parent, unsigned depth)
    {
        const size_t header = r.pos;
        if (r.left() < 8) return fail("truncated header", r.end);
        const auto* tag = bytes + header;
        const uint32_t length = little32(tag + 4);
        if (parent == Layout::stream && memcmp(tag, "TOTL", 4))
            return fail("expected TOTL", header);
        r.pos += 8;
        if (length > r.left()) return fail("truncated payload", r.end);
        Range payload{r.pos, r.pos + length};
        r.pos = payload.end;
        const unsigned pad = (0u - length) & 3u;
        if (pad > r.left()) return fail("truncated padding", r.end);
        r.pos += pad;
        if (visit) visit({tag, header, length, depth}, context);

        const Layout layout = child_layout(parent, tag);
        if (parent == Layout::towns && memcmp(tag, "TOWN", 4) == 0) {
            if (!skip(payload, 4)) return false;
            if (!skip(payload, little32(bytes + payload.pos - 4))) return false;
            return children(payload, Layout::list, depth + 1);
        }
        if (parent == Layout::presents && memcmp(tag, "PRNT", 4) == 0)
            return skip(payload, 89) && children(payload, Layout::list, depth + 1);

        switch (layout) {
        case Layout::leaf: return true;
        case Layout::player: {
            const void* nul = memchr(bytes + payload.pos, 0, payload.left());
            if (!nul) return fail("unterminated player name", payload.end);
            payload.pos = static_cast<const uint8_t*>(nul) - bytes + 1;
            // Player_Load opens one record. Load_Player skips any remaining payload.
            return block(payload, layout, depth + 1);
        }
        case Layout::state:
            // Player_Save embeds one GILT after 80 scalar bytes, followed by ordinary fields.
            return skip(payload, 80) && block(payload, layout, depth + 1);
        case Layout::gilt:
            // Gilt_Load opens two CGLT records and reads 27 scalar bytes.
            return block(payload, layout, depth + 1) && block(payload, layout, depth + 1) && skip(payload, 27);
        default: return children(payload, layout, depth + 1);
        }
    }
};
}

ParseResult walk_ai_chunks(const uint8_t* bytes, size_t size, ChunkVisitor visit, void* context)
{
    Walker walker{bytes, visit, context, {nullptr, 0}};
    Range stream{0, size};
    if (walker.block(stream, Layout::stream, 0) && stream.left())
        walker.fail("trailing stream bytes", stream.pos);
    return walker.result;
}
}
