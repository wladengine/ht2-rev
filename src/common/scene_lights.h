#pragma once

#include <windows.h>

// D3DLIGHT7, passed by value by the original shell entry point.
struct SceneDeviceLight {
    int type;
    float diffuse[4], specular[4], ambient[4], pos[3], dir[3];
    float range, falloff, att0, att1, att2, theta, phi;
};
static_assert(sizeof(SceneDeviceLight) == 104, "D3DLIGHT7 layout");
extern "C" void __cdecl Renderer_SetMeshMaterial(BYTE* device, const float* values, bool lit);

bool TerrainBlocksPlayerLamp(const float* lamp,const double* receiver);

enum class HeadlampReceiver { Ordinary, SignFront, Bank, Highway };

// World-space face direction and its weight in the headlamp diffuse term.
struct HeadlampFaceNormal {
    float x, y, z, weight;
};

// A mesh can collect all intersecting lights for per-vertex diffuse shading.
class MeshLightScope {
public:
    MeshLightScope(BYTE* renderer, const float* sphere);
    ~MeshLightScope();
    MeshLightScope(const MeshLightScope&) = delete;
    MeshLightScope& operator=(const MeshLightScope&) = delete;
    static MeshLightScope* Supplemental();
    void DeviceHeadlamps(bool enable) const;
    struct Candidates { const BYTE* ids; int count; };
#ifdef HT2_VULKAN_ROAD
    int ExportColorLights(struct ColorLight* out, bool& shadows) const;
    void ExportColorVertex(struct ColorVertex& out, const float* p, const float* n) const;
#endif
    Candidates All() const { return {ids, used}; }
    Candidates ForBounds(const float* low, const float* high, BYTE (&selected)[255]) const;
    DWORD Diffuse(Candidates candidates, const float* position, const float* normal, const float* material,
                  const HeadlampFaceNormal* face = nullptr, HeadlampReceiver receiver = HeadlampReceiver::Ordinary) const;
private:
    static MeshLightScope* active;
    MeshLightScope* previous;
    BYTE* manager = nullptr;
    BYTE ids[255];
    const float* world;
    float normalTransform[9];
    int used = 0;
};
