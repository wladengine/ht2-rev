#include "../physics/axle_samples.h"
#include "../physics/grid_samples.h"

extern "C" double __fastcall Grid_HeightAt(BYTE*, void*, const float*);
extern "C" int __fastcall Ground_SweepSphere(BYTE*, void*, const float*, const float*,
                                              float, float*, float*);

extern bool fineMineContacts;

namespace ground_sweep {
static bool Check()
{
    const auto height = reinterpret_cast<decltype(&Grid_HeightAt)>(0x615da0);
    const auto sweep = reinterpret_cast<decltype(&Ground_SweepSphere)>(0x6157a0);
    static float tile[257][257][4];
    static BYTE grid[40200];
    BYTE* tiles[] = {(BYTE*)tile, (BYTE*)tile, (BYTE*)tile};
    F(BYTE**, grid, 40192) = tiles;
    F(float, grid, 40136) = 3800.f;
    F(float, grid, 40140) = 4056.f;
    F(float, grid, 40148) = -4650.f;
    F(float, grid, 40144) = -4394.f;
    F(float, grid, 40152) = F(float, grid, 40156) = 1.f;
    for (int x = 0; x < 257; ++x)
        for (int y = 0; y < 257; ++y)
            tile[x][y][0] = grid_samples::height(x, y);
    BYTE* scene[] = {nullptr, grid};
    BYTE** terrain = scene;
    gameplay::SetWorld(0x728810, 0.f);
    gameplay::SetWorld(0x728814, 1.f);
    gameplay::SetWorld(0x728818, 0.f);
    gameplay::SetWorld(0x728820, 1.f);
    gameplay::SetWorld(0x728824, 0.f);
    gameplay::SetWorld(0x728828, 0.f);
    std::uint32_t gridSeed = 81, gridHash = 2166136261u;
    int gridErrors = 0;
    for (int i = 0; i < 8192; ++i) {
        const auto cell = grid_samples::next(gridSeed, i);
        const float p[] = {3800.f + cell.x0 + 4.f*cell.u, -4650.f + cell.y0 + 4.f*cell.v, 0.f};
        const double expected = height(grid, nullptr, p);
        const double actual = Grid_HeightAt(grid, nullptr, p);
        gridHash = grid_samples::hash(gridHash, expected);
        gridErrors += memcmp(&expected, &actual, sizeof actual) != 0;
    }
    printf("grid cell heights cases=8192 steam=%08x mismatches=%d\n", gridHash, gridErrors);
    std::uint32_t seed = 81, fingerprint = 2166136261u, heightHash = 2166136261u;
    int badHeights = 0, badHits = 0, badNormals = 0, badPoints = 0, hits = 0;
    for (int i = 0; i < 4096; ++i) {
        float a[] = {3804.f + axle_samples::distance(seed)*30.f,
                     -4646.f + axle_samples::distance(seed)*30.f, 0.f};
        const double rawHeight = height(grid, nullptr, a);
        const double candidateHeight = Grid_HeightAt(grid, nullptr, a);
        heightHash = grid_samples::hash(heightHash, rawHeight);
        if (memcmp(&rawHeight, &candidateHeight, sizeof rawHeight)) ++badHeights;
        const float h = static_cast<float>(rawHeight);
        const float offset = i % 5 == 0 ? -3.f : 1.5f;
        a[2] = h + offset;
        float b[] = {a[0] + .04f*axle_samples::distance(seed),
                     a[1] - .03f*axle_samples::distance(seed), a[2] - 3.f};
        const float radius = (i % 4)*.04f;
        float ref[6] = {}, got[6] = {};
        const int expected = sweep((BYTE*)&terrain, nullptr, a, b, radius, ref, ref+3);
        const int actual = Ground_SweepSphere((BYTE*)&terrain, nullptr, a, b, radius, got, got+3);
        hits += expected != 0;
        badHits += expected != actual;
        badPoints += memcmp(ref, got, 3*sizeof(float)) != 0;
        badNormals += memcmp(ref+3, got+3, 3*sizeof(float)) != 0;
        fingerprint = axle_samples::hash(fingerprint, ref, 6);
    }
    printf("ground sweep cases=4096 hits=%d steam=%08x heights=%08x height=%d hit=%d point=%d normal=%d\n",
           hits, fingerprint, heightHash, badHeights, badHits, badPoints, badNormals);
    // A single raised interior sample is invisible to the stock four-sample cell.
    for (int x = 8; x <= 12; ++x)
        for (int y = 8; y <= 12; ++y)
            tile[x][y][0] = 10.f;
    tile[9][9][0] = 18.f;
    float crest[] = {3809.f, -4641.f}, edge[] = {3809.5f, -4641.f};
    const double coarse = Grid_HeightAt(grid, nullptr, crest);
    fineMineContacts = true;
    const double fine = Grid_HeightAt(grid, nullptr, crest);
    const double midpoint = Grid_HeightAt(grid, nullptr, edge);
    fineMineContacts = false;
    printf("mine contact step coarse=%g fine=%g midpoint=%g\n", coarse, fine, midpoint);
    return coarse == 10. && fine == 18. && midpoint == 14. && hits && !gridErrors && !badHeights && !badHits && !badPoints && !badNormals;
}
}
