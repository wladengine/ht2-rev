#pragma once
// The wrapper owns the device. Only the opt-in Win32 renderer has this bridge.
using BorrowRoadDevice = void *(__cdecl *)();
using SubmitRoadDraw = int(__cdecl *)(void *, const RoadVertex *, unsigned, RoadFrame *, const RoadShadow *,
                                      const RoadPoint *, unsigned);
static SubmitRoadDraw roadSubmit;
static bool (__cdecl* roadReady)(void*);
static BorrowRoadDevice borrowRoad;
static bool roadUnavailable;
static void *VulkanRoadDevice() {
    static bool initialized = false;
    if (!initialized) {
        initialized = true;
        wchar_t setting[2] = {};
        if (GetEnvironmentVariableW(L"HT2_VULKAN_ROAD", setting, 2) != 1 || setting[0] != L'1')
            return nullptr;
        auto wrapper = GetModuleHandleW(L"ddraw.dll");
        borrowRoad = wrapper ? (BorrowRoadDevice)GetProcAddress(wrapper, "RoadDevice") : nullptr;
        wchar_t path[MAX_PATH];
        DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
        if (!borrowRoad || !n || n >= MAX_PATH)
            return nullptr;
        auto tail = wcsrchr(path, L'\\');
        if (!tail || wcscpy_s(tail + 1, MAX_PATH - (tail + 1 - path), L"ht2-road-vulkan.dll"))
            return nullptr;
        auto module =
            LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (module) roadReady=(decltype(roadReady))GetProcAddress(module,"RoadReady");
        if (module)
            roadSubmit = (SubmitRoadDraw)GetProcAddress(module, "RoadDraw");
    }
    void* device=!roadUnavailable && roadSubmit && roadReady && borrowRoad ? borrowRoad() : nullptr;
    return device && roadReady(device) ? device : nullptr;
}
static bool SubmitVulkanRoad(const std::vector<RoadVertex> &vertices, RoadFrame &frame,
                             const std::vector<RoadShadow> &nodes, const std::vector<RoadPoint> &points) {
    void *device = borrowRoad();
    if (device && roadSubmit(device, vertices.data(), (unsigned)vertices.size(), &frame, nodes.data(),
                             points.data(), (unsigned)points.size()))
        return true;
    roadUnavailable = true;
    return false;
}
static RoadVertex VulkanRoadVertex(const headlamp_surface::Vertex &v, const float *m, HeadlampFaceNormal face,
                                   bool bank, bool highway) {
    RoadVertex result{};
    memcpy(result.local, v.position, sizeof(result.local));
    memcpy(result.uv, v.uv, sizeof(result.uv));
    for (int k = 0; k < 3; k++)
        result.world[k] =
            v.position[0] * m[k] + v.position[1] * m[3 + k] + v.position[2] * m[6 + k] + m[9 + k];
    float determinant = 0;
    for (int row = 0; row < 3; row++) {
        const float *a = m + 3 * ((row + 1) % 3);
        const float *b = m + 3 * ((row + 2) % 3);
        for (int k = 0; k < 3; k++) {
            float cofactor = a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3];
            result.normal[k] += v.normal[row] * cofactor;
            if (row == 0)
                determinant += m[k] * cofactor;
        }
    }
    float length = 0;
    for (float x : result.normal)
        length += x * x;
    if (length > 0) {
        float factor = std::copysign(1.f / std::sqrt(length), determinant);
        for (float &x : result.normal)
            x *= factor;
    }
    const float nz = result.normal[2];
    if (nz <= 0)
        return result;
    if (highway && face.weight) {
        float horizontal = face.x * face.x + face.y * face.y, limit = nz * horizontal,
              along = (result.normal[0] * face.x + result.normal[1] * face.y) * face.z;
        float t = limit > 0 ? (std::min)(1.f, (std::max)(0.f, along / limit)) : 0.f;
        float scale = 1.f / std::sqrt(t * t * horizontal + face.z * face.z);
        face.x *= t * scale;
        face.y *= t * scale;
        face.z *= scale;
    }
    if (bank) {
        float u = (std::min)(1.f, (std::max)(0.f, (nz - .67f) / .19f));
        u = u * u * (3 - 2 * u);
        for (int k = 0; k < 3; k++)
            result.normal[k] += u * ((k == 2 ? 1.f : 0.f) - result.normal[k]);
    }
    const float target[] = {face.x, face.y, face.z};
    for (int k = 0; k < 3; k++)
        result.normal[k] += face.weight * (target[k] - result.normal[k]);
    return result;
}
