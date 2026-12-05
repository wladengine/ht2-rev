#define NOMINMAX
#include <windows.h>
#include <d3d.h>
#include <cstring>
#include "../../src/engine/headlamp_surface.h"

int main()
{
    using namespace headlamp_surface;
    Vertex corners[] = {
        {{-4, 1, 0}, {0, 0, 1}, {0, 0, 1, 0}},
        {{ 4, 1, 0}, {0, 0, 1}, {1, 0, 1, 1}},
        {{ 4,24, 0}, {0, 0, 1}, {1, 1, 0, 1}}
    };
    float world[] = {1,0,0, 0,1,0, 0,0,1, 0,0,0};
    float lamp[] = {0,0,1, 0,1};
    // Same-height chunk boundary with a 1.28% grade on one side.
    Vertex gravel[] = {{{0,0,0}}, {{25,5,-.32f}}, {{0,23,0}}};
    auto ground = GroundHeadlampNormal(gravel[0],gravel[1],gravel[2],world);
    auto reversed = GroundHeadlampNormal(gravel[2],gravel[1],gravel[0],world);
    if (ground.weight != 1.f || std::fabs(ground.x/ground.z-.0128f) > .00001f ||
        reversed.z != ground.z || reversed.x != ground.x) return 8;
    // Cross the grass and gravel grades from the two recorded shoulders.
    for (float rise : {1.25f, -1.975f}) {
        gravel[1].position[2] = rise;
        ground = GroundHeadlampNormal(gravel[0],gravel[1],gravel[2],world);
        if (ground.weight != 1.f || std::fabs(ground.x/ground.z+rise/25.f) > .00001f) return 11;
    }
    gravel[1].position[2] = 2.5f;
    ground = GroundHeadlampNormal(gravel[0],gravel[1],gravel[2],world);
    if (!(ground.weight > 0.f && ground.weight < 1.f)) return 9;
    gravel[1].position[2] = 3.f;
    if (GroundHeadlampNormal(gravel[0],gravel[1],gravel[2],world).weight ||
        GroundHeadlampNormal(gravel[0],gravel[0],gravel[2],world).weight) return 10;
    // Nearly coplanar gravel at the 58 s wedge; the 63 s control exceeds 24%.
    for (float rise : {3.75f, 4.5f, 6.f}) {
        gravel[1].position[2] = rise;
        ground = GroundHeadlampNormal(gravel[0],gravel[1],gravel[2],world,true);
        if (rise == 3.75f && ground.weight != 1.f) return 12;
        if (rise == 4.5f && !(ground.weight > 0.f && ground.weight < 1.f)) return 13;
        if (rise == 6.f && ground.weight != 0.f) return 14;
    }
    // A narrow strip rises 10 cm from the edge of the adjoining gravel field.
    Vertex shoulder[] = {{{0,0,0}}, {{25,0,0}}, {{0,-12.5f,0}}, {{0,1.5f,.1f}}};
    WORD gravelIndices[]={0,2,1, 0,1,3};
    D3DDRAWPRIMITIVESTRIDEDDATA shoulderStreams{};
    shoulderStreams.position={shoulder[0].position,sizeof(Vertex)};
    shoulderStreams.normal={shoulder[0].normal,sizeof(Vertex)};
    shoulderStreams.textureCoords[0]={shoulder[0].uv,sizeof(Vertex)};
    std::vector<GravelSlope> slopes;
    std::vector<float> mineWeights;
    for (float rise : {.1f,.45f,2.f}) {
        shoulder[3].position[2]=rise;
        MineFloorSlopes(shoulderStreams,4,gravelIndices,6,world,slopes,mineWeights);
        if (mineWeights[0]!=mineWeights[1] || mineWeights[2]!=.85f) return 101;
        if (rise==.1f && mineWeights[0]!=.85f) return 102;
        if (rise==.45f && !(mineWeights[0]>0 && mineWeights[0]<.85f)) return 103;
        if (rise==2.f && (mineWeights[0] || mineWeights[3])) return 104;
    }
    shoulder[3].position[2]=.1f;
    {
        // Same two faces in an unindexed strip with a zero-area tail.
        Vertex strip[] = {shoulder[2],shoulder[0],shoulder[1],shoulder[3],shoulder[3]};
        auto streams=shoulderStreams;
        streams.position={strip[0].position,sizeof(Vertex)};
        streams.normal={strip[0].normal,sizeof(Vertex)};
        streams.textureCoords[0]={strip[0].uv,sizeof(Vertex)};
        WORD list[]={0,1,2, 2,1,3};
        std::vector<GravelSlope> expected;
        std::vector<float> weights;
        MineFloorSlopes(streams,5,list,6,world,expected,weights);
        MineFloorSlopes(streams,5,nullptr,5,world,slopes,mineWeights,true);
        if (weights!=mineWeights || expected!=slopes) return 105;
    }
    GravelCornerSlopes(shoulderStreams,4,gravelIndices,6,world,slopes);
    std::vector<Vertex> samples={Midpoint(shoulder[0],shoulder[1])};
    std::vector<HeadlampFaceNormal> field(1), strip(1);
    ShadeGravelTriangle(shoulder[0],shoulder[2],shoulder[1],slopes[0],slopes[2],slopes[1],samples,0,field);
    ShadeGravelTriangle(shoulder[0],shoulder[1],shoulder[3],slopes[0],slopes[1],slopes[3],samples,0,strip);
    const float sharedSlope=-.1f/(12.5f+1.5f);
    for (const auto& n : {field[0],strip[0]}) {
        if (n.weight!=1.f || std::fabs(n.y/n.z-sharedSlope)>.00001f) return 15;
    }
    // A shallow neighbor can border a face beyond the gravel fade. Only
    // the endpoints of the common edge inherit its corrected corner field.
    ShallowGravelEdges shallowEdges;
    WORD adjacent[]={1,0,3};
    CollectShallowGravelEdges(shoulderStreams,4,gravelIndices,3,world,shallowEdges);
    if (GravelEdgeWeights(adjacent,{0,.11f,1,0},shallowEdges)!=GravelSlope{1,1,0} ||
        GravelEdgeWeights(adjacent,{0,.30f,1,0},shallowEdges)!=GravelSlope{}) return 19;
    // The bank uses the gravel normal along their shared edge. Its
    // contribution fades to zero at the opposite, uphill vertex.
    std::vector<Vertex> bankSamples={samples[0],Midpoint(samples[0],shoulder[3]),shoulder[3]};
    std::vector<HeadlampFaceNormal> bankField(bankSamples.size());
    ShadeGravelTriangle(shoulder[0],shoulder[1],shoulder[3],slopes[0],slopes[1],{0,0,1},
                        bankSamples,0,bankField,{1,1,0});
    if (std::fabs(bankField[0].y-field[0].y)>.00001f || bankField[0].weight!=1.f ||
        std::fabs(bankField[1].weight-.5f)>.00001f || bankField[2].weight!=0.f) return 18;
    // Two sloping triangles have a level upper border and an internal diagonal.
    Vertex lip[]={{{0,0,.2f},{.2f,.15f,.97f}}, {{0,8,.2f},{.2f,.15f,.97f}},
                  {{1,0,0},{0,0,1}}, {{1,8,0},{0,0,1}}};
    WORD lipIndices[]={0,1,2, 2,1,3};
    shoulderStreams.position={lip[0].position,sizeof(Vertex)};
    shoulderStreams.normal={lip[0].normal,sizeof(Vertex)};
    std::vector<CrestCorrection> corrections;
    GravelCrestCorrections(shoulderStreams,4,lipIndices,6,world,corrections);
    if (corrections[2][3] || corrections[3][3]) return 16;
    for (unsigned i : {0u,1u}) {
        auto corrected=CrestHeadlampNormal(lip[i],corrections[i],world,{});
        if (!(corrected[2]>0) || std::fabs(corrected[1])>.00001f ||
            std::fabs(corrected[0]/corrected[2]-.2f/.97f)>.00001f) return 17;
    }
    Vertex bank = corners[0], verge = corners[1];
    bank.normal[2] = .30f;
    verge.normal[2] = .98f;
    if (!CanReceiveBeam(bank, bank, verge, world, lamp) || !CanReceiveBeam(bank, verge, bank, world, lamp) ||
        !CanReceiveBeam(verge, bank, bank, world, lamp) || CanReceiveBeam(bank, bank, bank, world, lamp))
        return 2;
    Vertex wall = bank;
    wall.normal[1] = -.86f;
    wall.normal[2] = .46f;
    if (!CanReceiveBeam(bank, wall, bank, world, lamp))
        return 3;
    wall.normal[1] = .86f;
    if (CanReceiveBeam(wall, wall, wall, world, lamp))
        return 4;
    Vertex canopy[] = {
        {{-3,112,0}, {0,-1,0}, {0,0}},
        {{ 3,112,0}, {0,-1,0}, {1,0}},
        {{ 3,112,8}, {0,-1,0}, {1,1}}
    };
    for (float reach : {roadSamplingDistance, 163.f, roadSamplingDistance}) {
        Batch direct, cached;
        for (const Vertex& v : canopy) {
            direct.Add(v);
            cached.Add(v);
        }
        direct.Split(0,1,2,world,lamp,12,reach);
        DrawRoadPatch(cached,0,1,2,world,lamp,reach);
        if ((direct.indices.size() > 3) != (reach > 112) ||
            cached.indices != direct.indices || cached.vertices.size() != direct.vertices.size() ||
            std::memcmp(cached.vertices.data(),direct.vertices.data(),cached.vertices.size()*sizeof(Vertex)))
            return 5;
    }
    // Two coplanar twelve-percent spans with a steeper middle shading normal.
    // Preserve the flat end stations and a genuine break in grade.
    Vertex ramp[6] = {};
    for (int j=0; j<6; ++j) {
        int station=j/2;
        ramp[j].position[0]=float(j%2)*7;
        ramp[j].position[1]=station*12.5f;
        ramp[j].position[2]=station*1.5f;
        ramp[j].normal[1]=station==1 ? -.17775f : 0.f;
        ramp[j].normal[2]=station==1 ? .98408f : 1.f;
    }
    WORD triangles[]={0,1,2,1,3,2,2,3,4,3,5,4};
    D3DDRAWPRIMITIVESTRIDEDDATA streams={};
    streams.position={ramp[0].position,sizeof(Vertex)};
    streams.normal={ramp[0].normal,sizeof(Vertex)};
    std::vector<std::array<float,3>> normals;
    if (!PlanarRampNormals(streams,6,triangles,12,normals) ||
        std::fabs(normals[2][1]/normals[2][2]+.12f)>.00001f ||
        normals[2]!=normals[3] || normals[0][1]!=0 || normals[4][1]!=0) return 6;
    ramp[4].position[2]=ramp[5].position[2]=2.f;
    if (PlanarRampNormals(streams,6,triangles,12,normals)) return 7;

    for (unsigned frame = 0; frame < 64; ++frame) {
        // Keep the same stream storage across material passes and mesh reloads.
        corners[1].uv[2] += .125f;
        corners[0].normal[1] += .001f;
        lamp[0] += .125f;
        world[10] += .25f;
        if (frame == 20) corners[2].position[1] = 31;
        if (frame == 40) world[4] = 1.5f;

        Batch reference, cached;
        for (const Vertex& corner : corners) {
            reference.Add(corner);
            cached.Add(corner);
        }
        reference.Split(0,1,2,world,lamp,12);
        DrawRoadPatch(cached,0,1,2,world,lamp);
        if (cached.indices != reference.indices || cached.vertices.size() != reference.vertices.size() ||
            std::memcmp(cached.vertices.data(),reference.vertices.data(),cached.vertices.size()*sizeof(Vertex)))
            return 1;
    }
    return 0;
}
