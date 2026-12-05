#include "../../src/engine/headlamp_terrain_shadow.h"

int main()
{
    headlamp_shadow::Terrain terrain;
    // The right lamp clears the side of this narrow shelf, while the left
    // lamp crosses its top. Higher points remain visible from both lamps.
    terrain.add({-2,3,0},{0,3,0},{0,7,0});
    terrain.add({-2,3,0},{0,7,0},{-2,7,0});
    terrain.finishFrame();
    const float left[]={-1,0,1}, right[]={1,0,1};
    const double low[]={0,10,-1}, high[]={0,10,1};
    const double shelf[]={-1,4,0};
    if (!terrain.blocks(left,low) || terrain.blocks(right,low) ||
        terrain.blocks(left,high) || terrain.blocks(right,high) ||
        terrain.blocks(left,shelf)) return 1;
    // Keep both lamp answers across table growth and revisits. A third
    // origin in the same frame must never reuse either earlier answer.
    const float moved[]={2,0,1};
    for (int i=0;i<1200;++i) {
        const double sample[]={0,10+i*.0001,-1};
        if (!terrain.blocks(left,sample) || terrain.blocks(right,sample)) return 2;
    }
    if (terrain.blocks(moved,low) || !terrain.blocks(left,low)) return 3;
    terrain.add({8,3,0},{10,3,0},{10,7,0});
    terrain.finishFrame();
    return terrain.blocks(left,low) ? 1 : 0;
}
