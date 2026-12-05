#include "terrain_smoothing.h"
#include <cstdio>
#include <initializer_list>

int main()
{
    constexpr int side = 257;
    static uint16_t tile[side * side];
    for (auto& sample : tile)
        sample = 2000;
    constexpr int i = 12 * side + 34;
    // Each row is a change to one neighbour and the expected sample delta.
    const int cases[][2] = {{0,0}, {40,6}, {120,20}, {-40,-6}, {-120,-20},
                            {2000,163}, {-2000,-163}};
    for (const auto& row : cases) {
        tile[i-1] = static_cast<uint16_t>(2000 + row[0]);
        if (ht2::smoothedMineHeight(tile, i) != 2000 + row[1]) {
            std::fprintf(stderr, "Wrong smoothing for neighbour delta %d\n", row[0]);
            return 1;
        }
    }
    const int fixed[] = {0, 54, 42*side, 19*side + 256, 256*side + 71, 73*side + 73};
    for (int anchor : fixed) {
        tile[anchor] = 4000;
        if (ht2::smoothedMineHeight(tile, anchor) != 4000)
            return 1;
    }
    // A crease confined to one axis and a shallow dip retain their heights.
    for (auto& sample : tile)
        sample = 2400;
    tile[i] = 2196;
    if (ht2::softenedMineFoldHeight(tile, i) != 2196)
        return 1;
    tile[i] = tile[i+1] = 2000;
    if (ht2::softenedMineFoldHeight(tile, i) != 2000)
        return 1;

    // A sharp, isolated trough activates a bounded, tapered neighbourhood.
    tile[i+1] = 2400;
    if (ht2::softenedMineFoldHeight(tile, i) != 2163 ||
        ht2::softenedMineFoldHeight(tile, i+1) != 2342)
        return 1;
    tile[i+4] = 2700;
    if (ht2::softenedMineFoldHeight(tile, i+4) != 2700)
        return 1;
    for (int anchor : fixed) {
        tile[anchor] = 2000;
        if (ht2::softenedMineFoldHeight(tile, anchor) != 2000)
            return 1;
    }
    // Both sides of a rock edge keep their source heights. A graded dune
    // keeps the established correction, and intermediate slopes taper it.
    for (auto& sample : tile)
        sample = 3000;
    tile[i+1] = 7500;
    if (ht2::preserveMineSteepEdges(tile, i, 3163) != 3000 ||
        ht2::preserveMineSteepEdges(tile, i+1, 7337) != 7500)
        return 1;
    tile[i+1] = 6686;
    if (ht2::preserveMineSteepEdges(tile, i, 3162) != 3081 ||
        ht2::preserveMineSteepEdges(tile, i+1, 6524) != 6605)
        return 1;
    tile[i+1] = 4400;
    if (ht2::preserveMineSteepEdges(tile, i, 3163) != 3163)
        return 1;

    // A transverse hollow on a continuous steep descent qualifies in either
    // direction and on either axis. A straight grade or a shoulder does not.
    for (const int along : {1, side}) {
        const int across = along == 1 ? side : 1;
        for (const int direction : {-1, 1}) {
            for (auto& sample : tile)
                sample = 3000;
            tile[i] = 2400;
            tile[i+across] = tile[i-across] = 2700;
            tile[i+along] = 2400 + direction*512;
            tile[i-along] = 2400 - direction*512;
            if (ht2::connectedMineFold(tile, i))
                return 1;
            tile[i+3*direction*along] = 2700;
            if (!ht2::connectedMineFold(tile, i) || ht2::softenedMineFoldHeight(tile, i) != 2487)
                return 1;
            tile[i-along] = 2400 - direction*511;
            if (ht2::connectedMineFold(tile, i))
                return 1;
            tile[i-along] = 2400 - direction*512;
            tile[i+across] = 2400;
            if (ht2::connectedMineFold(tile, i))
                return 1;
        }
    }
    return 0;
}
