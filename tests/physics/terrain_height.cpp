#include "terrain_height.h"
#include "grid_samples.h"
#include <cstdio>

int main()
{
    std::uint32_t seed = 81, digest = 2166136261u;
    for (int i = 0; i < 8192; ++i) {
        const auto cell = grid_samples::next(seed, i);
        const double h = ht2::physics::terrainCellHeight(cell.x0, cell.y0, cell.x1, cell.y1,
                                                         cell.u, cell.v, grid_samples::height);
        digest = grid_samples::hash(digest, h);
    }
    std::printf("Terrain height fingerprint %08x\n", digest);
    return digest == 0x03046554u ? 0 : 1;
}
