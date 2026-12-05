#pragma once

#include <stdint.h>

namespace ht2 {
// One pass over the source samples. Keep the tile joins and the diagonal
// where the mine grid changes its backing tile.
inline uint16_t smoothedMineHeight(const uint16_t* tile, int index)
{
    constexpr int side = 257;
    const int x = index / side;
    const int y = index % side;
    const int h = tile[index];
    if (x == 0 || y == 0 || x == side-1 || y == side-1 || x == y)
        return tile[index];

    // 0.65 * (four-neighbour mean - height), rounded to nearest even.
    const int sum = tile[index-side] + tile[index+side] + tile[index-1] + tile[index+1];
    const int scaled = 13 * (sum - 4*h);
    const int magnitude = scaled < 0 ? -scaled : scaled;
    int delta = magnitude / 80;
    const int remainder = magnitude % 80;
    if (remainder > 40 || (remainder == 40 && (delta & 1)))
        ++delta;
    // A stock tile encodes 100 m in 65535 intervals. 163 units fit in 0.25 m.
    if (delta > 163)
        delta = 163;
    return static_cast<uint16_t>(scaled < 0 ? h-delta : h+delta);
}

// The source tile stores height only. Preserve abrupt faces by fading the
// correction across the steep edges of the smoothing stencil. The source
// spacing is 3.90625 m and the cutoffs correspond to 5.0 and 6.25 m of rise.
inline uint16_t preserveMineSteepEdges(const uint16_t* tile, int i, uint16_t candidate)
{
    constexpr int side = 257;
    constexpr int fadeStart = 3277;
    constexpr int fadeEnd = 4095;
    const int h = tile[i];
    if (candidate == h || i/side == 0 || i%side == 0 ||
        i/side == side-1 || i%side == side-1 || i/side == i%side)
        return tile[i];

    const int adjacent[] = {i-1, i+1, i-side, i+side};
    int steepestEdge = 0;
    for (int neighbour : adjacent) {
        const int rise = tile[neighbour] - h;
        const int edge = rise < 0 ? -rise : rise;
        if (edge > steepestEdge)
            steepestEdge = edge;
    }
    if (steepestEdge >= fadeEnd)
        return tile[i];
    if (steepestEdge <= fadeStart)
        return candidate;

    const int range = fadeEnd - fadeStart;
    const int correction = (int(candidate) - h) * (fadeEnd - steepestEdge);
    return static_cast<uint16_t>(h + (correction + (correction < 0 ? -range/2 : range/2))/range);
}

// A one-sample depression reverses grade on both grid axes. At the mine's
// 3.90625 m spacing, an 8% grade is 205 raw height units per interval.
inline bool closedMineFold(const uint16_t* tile, int i)
{
    constexpr int side = 257;
    const int rim = tile[i] + 205;
    return tile[i-1] >= rim && tile[i+1] >= rim &&
           tile[i-side] >= rim && tile[i+side] >= rim;
}

inline bool connectedMineFold(const uint16_t* tile, int i)
{
    constexpr int side = 257;

    // Follow the same hollow onto a sustained grade, only while it stays
    // aligned with a closed depression within three source intervals.
    for (int axis = 0; axis < 2; ++axis) {
        const int along = axis ? side : 1, across = axis ? 1 : side;
        const int h = tile[i];
        if (tile[i-across] < h+205 || tile[i+across] < h+205)
            continue;
        const int before = tile[i-along] - h, after = tile[i+along] - h;
        int uphill;
        if (before >= 512 && after <= -512)
            uphill = -1;
        else if (after >= 512 && before <= -512)
            uphill = 1;
        else
            continue;
        const int pos = axis ? i/side : i%side;
        for (int d = 1; d <= 3; ++d) {
            const int j = i + d*uphill*along;
            if (pos+d*uphill <= 0 || pos+d*uphill >= side-1 || j/side == j%side)
                break;
            if (closedMineFold(tile, j))
                return true;
        }
    }
    return false;
}

inline uint16_t softenedMineFoldHeight(const uint16_t* tile, int i)
{
    constexpr int side = 257;
    const int h = tile[i];
    const int delta = int(smoothedMineHeight(tile, i)) - h;
    if (!delta)
        return tile[i];

    const int x = i / side, y = i % side;
    int weight = 0;
    for (int dx = -2; dx <= 2; ++dx) {
        for (int dy = -2; dy <= 2; ++dy) {
            const int cx = x + dx, cy = y + dy;
            if (cx <= 0 || cy <= 0 || cx >= side-1 || cy >= side-1 || cx == cy)
                continue;
            int influence = 9 - dx*dx - dy*dy;
            if (influence <= weight)
                continue;
            const int centre = cx*side + cy;
            if (!closedMineFold(tile, centre)) {
                // Keep a lighter correction on the steep approach to a hollow.
                influence = (5*influence + 3)/6;
                if (influence <= weight || !connectedMineFold(tile, centre))
                    continue;
            }
            weight = influence;
        }
    }
    return static_cast<uint16_t>(h + (delta*weight + (delta < 0 ? -4 : 4))/9);
}
}
