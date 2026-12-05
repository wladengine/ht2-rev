#include "../../src/common/scene_lights.h"

extern "C" int __cdecl Traffic_ShouldEnterPhysics(BYTE*);
extern "C" int __cdecl Traffic_ShouldLeavePhysics(BYTE*);
extern "C" void __fastcall Renderer_PushLight(BYTE*, void*, const BYTE*);

namespace bukhta {
extern "C" int __fastcall Sce_5f3920(BYTE*, void*, int, BYTE*);

static bool ScopedLight() {
    using Draw = decltype(&Sce_5f3920);
    const Draw stock = reinterpret_cast<Draw>(0x5f3920);
    int errors = 0, lost = 0;
    for (int depth : {0, 18, 19, 20}) for (int enabled : {0, 1}) {
        BYTE node[144] = {};
        alignas(DWORD) BYTE renderer[8704] = {};
        F(int, node, 136) = enabled;
        F(int, renderer, 8240) = depth;
        stock(node, nullptr, 0, renderer);
        int expectedLoss = enabled && depth == 20;
        lost += depth - F(int, renderer, 8240);
        if (F(int, renderer, 8240) != depth - expectedLoss) ++errors;
        F(int, renderer, 8240) = depth;
        Sce_5f3920(node, nullptr, 0, renderer);
        if (F(int, renderer, 8240) != depth) ++errors;
    }
    printf("scoped light cases=8 stockLost=%d mismatches=%d\n", lost, errors);
    return lost == 1 && !errors;
}

static bool SceneLightCapacity() {
    void*& stockDevice = *reinterpret_cast<void**>(0x720908);
    void*& device = F(void*, KingBss, 0x720908 - 0x68a820);
    void* savedStock = stockDevice;
    void* savedDevice = device;
    stockDevice = device = nullptr;
    auto push81 = reinterpret_cast<decltype(&Renderer_PushLight)>(0x5ad180);
    int mismatches = 0;
    for (int count : {0, 18, 19, 20}) {
        alignas(DWORD) BYTE reference[8704] = {}, actual[8704] = {}, source[80] = {};
        F(int, reference, 8240) = count;
        F(float, reference, 5216) = F(float, reference, 5232) = F(float, reference, 5248) = 1;
        F(float, reference, 5252) = 75;
        F(int, source, 0) = 3;
        F(float, source, 4) = 25;
        memcpy(actual, reference, sizeof actual);
        push81(reference, nullptr, source);
        Renderer_PushLight(actual, nullptr, source);
        int expected = count < 20 ? count + 1 : count;
        if (F(int, actual, 8240) != expected || memcmp(reference, actual, sizeof actual) ||
            F(float, actual, 7828) != (count < 20 ? 100.f : 0.f))
            ++mismatches;
    }
    stockDevice = savedStock;
    device = savedDevice;
    printf("scene light admission boundaries=4 mismatches=%d\n", mismatches);
    return !mismatches;
}

extern "C" bool __cdecl Renderer_PushGlobalLight(BYTE*, const BYTE*, bool);
extern "C" void __fastcall Render_PopLight(BYTE*, void*, int);

static bool LateProjector() {
    void*& device = F(void*, KingBss, 0x720908 - 0x68a820);
    void* saved = device;
    int errors = 0;
    for (int sample = 0; sample < 7; ++sample) {
        light_lifetime::Fixture f;
        device = sample == 6 ? nullptr : &f.device;
        const int limit = device ? 255 : 20;
        alignas(DWORD) BYTE renderer[8704] = {}, lights[256][80] = {};
        F(float, renderer, 5216) = F(float, renderer, 5232) = F(float, renderer, 5248) = 1;
        for (int i = 0; i <= limit; ++i) {
            F(int, lights[i], 0) = 1;
            F(int, lights[i], 48) = i;
            F(int, lights[i], 72) = i == limit ? 140 : 70;
        }
        if (sample == 3) F(int, lights[limit-1], 72) = 140;
        if (sample == 4) F(int, lights[limit-1], 72) = 150;
        for (int i = 0; i < limit; ++i) {
            if (sample == 2 && i == limit-1)
                Renderer_PushLight(renderer, nullptr, lights[i]); // Scoped, owns its later pop.
            else if (!Renderer_PushGlobalLight(renderer, lights[i], sample == 5 && i == 4))
                ++errors;
        }
        bool accepted = Renderer_PushGlobalLight(renderer, lights[limit], sample != 1);
        if (accepted != (sample == 0) || F(int, renderer, 8240) != limit
            || F(int, renderer, 7824 + 48) != (accepted ? limit : limit-1)) ++errors;
        for (int i = limit-1; i >= 0; --i) {
            if (F(int, renderer, 7824 + 48) != (i == limit-1 && accepted ? limit : i)) ++errors;
            Render_PopLight(renderer, nullptr, 0);
        }
        if (f.manager[1] || F(int, renderer, 8240)) ++errors;
    }
    device = saved;
    printf("late player projector cases=7 errors=%d\n", errors);
    return errors == 0;
}

static bool TrafficDistances() {
    BYTE game[620] = {}, human[2000] = {}, car[21608] = {}, driver[16576] = {};
    BYTE*& stock = *reinterpret_cast<BYTE**>(0x6d2078);
    BYTE*& canonical = F(BYTE*, KingBss, 0x6d2078 - 0x68a820);
    BYTE* previousStock = stock;
    BYTE* previousCanonical = canonical;
    stock = canonical = game;
    F(BYTE*, game, 616) = human;
    F(BYTE*, car, 21600) = driver;
    auto near81 = reinterpret_cast<decltype(&Traffic_ShouldEnterPhysics)>(0x4cedd0);
    auto far81 = reinterpret_cast<decltype(&Traffic_ShouldLeavePhysics)>(0x4cee70);
    int cases = 0, mismatches = 0;
    for (float distance : {79.99f, 80.f, 99.99f, 100.f, 300.f, 300.01f})
        for (double lateral : {-0.51, -0.5, 0.0, 0.5, 0.51})
            for (int flag : {0, 2}) {
                F(float, car, 560) = distance;  // separate bodies vertically
                F(double, driver, 16568) = lateral;
                F(BYTE, driver, 16496) = (BYTE)flag;
                int nearResult = near81(car), farResult = far81(car);
                ++cases;
                if (nearResult != Traffic_ShouldEnterPhysics(car) || farResult != Traffic_ShouldLeavePhysics(car) ||
                    nearResult != (distance < 80) ||
                    farResult != (distance > 300 || (distance >= 100 && fabs(lateral) <= .5 && !flag)))
                    ++mismatches;
            }
    stock = previousStock;
    canonical = previousCanonical;
    printf("traffic distance boundaries=%d mismatches=%d\n", cases, mismatches);
    return !mismatches;
}

namespace receiver {
extern "C" long __fastcall Rn_DrawStrided(BYTE*, void*, BYTE*, int, BYTE*, int);
extern "C" long __fastcall Rn_DrawIndexedStrided(BYTE*, void*, BYTE*, int, BYTE*, BYTE*);
static DWORD states[160], material[17], vertexColor;
static SceneDeviceLight deviceLights[6];
static bool enabled[6];
static int draws;
static int __stdcall Set(void*, int slot, const SceneDeviceLight* p) { deviceLights[slot] = *p; return 0; }
static int __stdcall Enable(void*, int slot, int on) { enabled[slot] = on != 0; return 0; }
static int __stdcall SetState(void*, int k, DWORD v) { states[k] = v; return 0; }
static int __stdcall SetMat(void*, const void* p) { memcpy(material, p, sizeof material); return 0; }
static DWORD Mask() {
    DWORD mask = 0;
    for (int i = 0; i < 6; ++i)
        if (enabled[i]) mask |= 1u << (int)deviceLights[i].falloff;
    return mask;
}
static int __stdcall Draw(void*, int, DWORD format, void* layout, DWORD, DWORD) {
    vertexColor = (format & 64) && states[148] == 1 && material[0] == 0x3f000000
        ? **(DWORD**)((BYTE*)layout + 16) : 0;
    ++draws;
    return 0;
}
static int __stdcall DrawIndexed(void*, int, DWORD format, void* layout, DWORD, WORD* indices, DWORD, DWORD) {
    vertexColor = (format & 64) && states[148] == 1 ? F(DWORD*, layout, 16)[indices[0]] : 0;
    ++draws;
    return 0;
}
static bool Check() {
    int errors = 0;
    for (int reverse : {0, 1}) {
        light_lifetime::Fixture f;
        void*& rendererDevice = F(void*, KingBss, 0x720908 - 0x68a820);
        void* previous = rendererDevice;
        rendererDevice = &f.device;
        f.methods[16] = (void*)SetMat;
        f.methods[18] = (void*)Set; f.methods[44] = (void*)Enable;
        f.methods[20] = (void*)SetState;
        f.methods[29] = (void*)Draw;
        f.methods[30] = (void*)DrawIndexed;
        f.manager[0] = 2;
        memset(enabled, 0, sizeof enabled);
        memset(states, 0, sizeof states);
        states[7] = states[14] = states[137] = 1;
        states[23] = 4; states[139] = 0x333333; states[34] = 0x556677;
        float surface[17] = {.5f, .25f, 1.f, 1.f};
        Renderer_SetMeshMaterial((BYTE*)&f.device, surface, true);
        DWORD savedStates[160];
        memcpy(savedStates, states, sizeof states);
        light_lifetime::Lamp nodes[6];
        for (int i = 0; i < 6; ++i) {
            int k = reverse ? 5-i : i;
            SceneDeviceLight l = {};
            l.type = k == 0 ? 3 : (k == 3 || k == 4) ? 2 : 1;
            l.diffuse[0] = l.diffuse[1] = l.diffuse[2] = .5f;
            if (k == 2 || k == 3) {
                l.diffuse[0] = k == 2 ? .5f : 0.f;
                l.diffuse[1] = k == 3 ? .5f : 0.f;
                l.diffuse[2] = .125f;
            }
            l.pos[0] = k == 1 ? 0.f : k == 5 ? 200.f : 98.f;
            l.dir[0] = k == 3 ? 1.f : -1.f; l.phi = .2f; l.range = 10.f;
            l.falloff = (float)k; l.att0 = 1;
            F(int, nodes[i].source(), 72) = k == 0 ? 210 : k == 1 ? 180 : 140;
            Lights_Add((unsigned*)f.manager, nullptr, &l, (int)f.view, (int)nodes[i].source());
        }
        DWORD before = Mask();
        alignas(double) BYTE renderer[8704] = {}, mesh[16] = {}, mat[124] = {};
        F(int, renderer, 8620) = 1;
        F(float, renderer, 5216) = F(float, renderer, 5232) = F(float, renderer, 5248) = 1;
        F(float, renderer, 5252) = 100.f;
        F(int, mat, 44) = -1; F(int, mesh, 8) = 274;
        float position[3] = {}, normal[3] = {-1,0,0};
        DWORD layout[24] = {(DWORD)position, 0, (DWORD)normal, 0};
        F(DWORD*, mesh, 4) = layout;
        float sphere[4] = {0, 0, 0, .25f};
        {
            MeshLightScope lights(renderer, sphere);
            // Local X=8 reaches the inclusive 10 m boundary of both omitted
            // lamps at world X=98. The next metre is outside their range.
            BYTE selected[255];
            float boundary[3] = {8, 0, 0}, outside[3] = {9, 0, 0};
            auto all = lights.All();
            auto touching = lights.ForBounds(boundary, boundary, selected);
            DWORD expected = lights.Diffuse(all, boundary, normal, surface);
            if (!expected || lights.Diffuse(touching, boundary, normal, surface) != expected) ++errors;
            auto distant = lights.ForBounds(outside, outside, selected);
            if (distant.count >= all.count || lights.Diffuse(distant, outside, normal, surface) !=
                lights.Diffuse(all, outside, normal, surface)) ++errors;
            draws = 0;
            Rn_DrawStrided(renderer, nullptr, mat, 4, mesh, 3);
            if (draws != 1 || vertexColor != 0xff402040 ||
                Mask() != before || memcmp(states, savedStates, sizeof states) || memcmp(material,surface,sizeof material))
                ++errors;
            states[27] = 1;
            draws = 0;
            BYTE batch[36] = {};
            WORD indices[] = {2,1,2};
            DWORD alpha[] = {0, 0x3f000000, 0x7a000000, 0};
            F(WORD, mesh, 0) = 4;
            F(WORD, batch, 0) = 3; F(WORD*, batch, 32) = indices;
            layout[4] = (DWORD)alpha; layout[5] = 4;
            F(int, mesh, 8) |= 64;
            Rn_DrawIndexedStrided(renderer, nullptr, mat, 4, batch, mesh);
            if (draws != 1 || states[27] != 1 || states[148] || vertexColor != 0x7a402040) ++errors;
        }
        if (Mask() != before || before != 3 || !f.drain()) ++errors;
        Renderer_SetMeshMaterial((BYTE*)&f.device, surface, false);
        rendererDevice = previous;
    }
    printf("mesh lights two submission orders, opaque and translucent errors=%d\n", errors);
    return !errors;
}
}

// A device ID is assigned from the submission count. Record the IDs and the
// owners after sorting, releasing and inserting into the vacated array entry.
struct LightTrace {
    int ids[3][3], owners[3][3], counts[3], active[3];
};
static LightTrace Trace(bool stock, BYTE* view) {
    LightTrace trace = {};
    alignas(DWORD) BYTE records[4][120] = {}, sources[4][80] = {};
    unsigned manager[] = {2, 0, 0, (unsigned)records};
    DWORD point[26] = {1};
    auto add = stock ? reinterpret_cast<decltype(&Lights_Add)>(0x4cd470) : Lights_Add;
    auto pop = stock ? reinterpret_cast<decltype(&Lights_Release)>(0x4cd3c0) : Lights_Release;
    for (int i = 0; i < 4; ++i) F(int, sources[i], 72) = 141 + i;
    for (int i = 0; i < 3; ++i) add(manager, nullptr, point, (int)view, (int)sources[i]);
    for (int step = 0; step < 3; ++step) {
        if (step == 1) pop((BYTE*)manager, nullptr, (int)view);
        if (step == 2) add(manager, nullptr, point, (int)view, (int)sources[3]);
        trace.counts[step] = manager[1];
        trace.active[step] = manager[2];
        for (unsigned i = 0; i < manager[1]; ++i) {
            trace.ids[step][i] = F(int, records[i], 116);
            trace.owners[step][i] = F(int, F(BYTE*, records[i], 104), 72);
        }
    }
    return trace;
}
static bool LightOrder() {
    light_lifetime::Fixture f;
    BYTE*& view = *reinterpret_cast<BYTE**>(0x696224);
    void*& device = *reinterpret_cast<void**>(0x696260);
    BYTE* oldView = view;
    void* oldDevice = device;
    view = f.view;
    device = &f.device;
    LightTrace reference = Trace(true, f.view);
    LightTrace actual = Trace(false, f.view);
    int priorityMismatches = 0;
    auto choose81 = reinterpret_cast<decltype(&Lights_Choose)>(0x4ccf30);
    for (int kind : {1, 2, 3}) for (float offset : {0.f, 50.f, 125.f}) {
        alignas(DWORD) BYTE source[80] = {}, record[120] = {};
        F(int, source, 72) = 140;
        F(int, record, 0) = kind;
        F(float, record, 52) = offset;
        F(BYTE*, record, 104) = source;
        DWORD manager[] = {0, 1, 0, (DWORD)record};
        choose81(manager, nullptr, f.view);
        DWORD referenceScore = F(DWORD, record, 108);
        F(DWORD, record, 108) = 0;
        Lights_Choose(manager, nullptr, f.view);
        if (F(DWORD, record, 108) != referenceScore) ++priorityMismatches;
    }
    int mixedErrors = 0;
    alignas(DWORD) BYTE parent[112] = {}, sources[6][80] = {};
    F(BYTE*, f.cameraNode, 44) = parent;
    for (BYTE* node : {parent, f.cameraNode})
        for (int axis = 0; axis < 3; ++axis) F(float, node, 64 + axis * 16) = 1.f;
    F(float, f.cameraNode, 104) = 17.f;
    for (float cameraX : {-123.f, 0.f, 94.f}) {
        F(float, parent, 100) = cameraX;
        alignas(DWORD) BYTE records[2][6][120] = {};
        for (int i = 0; i < 6; ++i) {
            BYTE* entry = records[0][i];
            F(int, entry, 0) = 1 + i % 3;
            F(float, entry, 52) = float(80 - i * 25);
            F(float, entry, 56) = float(i * 3);
            F(int, sources[i], 72) = 140;
            F(BYTE*, entry, 104) = sources[i];
            F(int, entry, 116) = i;
        }
        memcpy(records[1], records[0], sizeof records[0]);
        DWORD managers[2][4] = {{3, 6, 0, (DWORD)records[0]}, {3, 6, 0, (DWORD)records[1]}};
        choose81(managers[0], nullptr, f.view);
        Lights_Choose(managers[1], nullptr, f.view);
        if (managers[0][2] != managers[1][2] || memcmp(records[0], records[1], sizeof records[0])) ++mixedErrors;
    }
    view = oldView;
    device = oldDevice;
    const LightTrace stockResult = {{{2,1,0},{2,1,0},{2,2,1}},
                                 {{143,142,141},{143,142,0},{144,143,142}},
                                 {3,2,3},{2,2,2}};
    const LightTrace expected = {{{2,1,0},{1,0,0},{2,1,0}},
                                 {{143,142,141},{142,141,0},{144,142,141}},
                                 {3,2,3},{2,2,2}};
    bool match = !memcmp(&reference,&stockResult,sizeof reference) && !memcmp(&expected,&actual,sizeof actual);
    printf("hardware light release and unique slot reuse=%d\n", match);
    printf("light distance priorities=9 mismatches=%d\n", priorityMismatches);
    printf("mixed light lists at three camera positions mismatches=%d\n", mixedErrors);
    return match && !priorityMismatches && !mixedErrors;
}
}
