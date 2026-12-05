#pragma once
struct RoadVertex {
    float world[3], normal[3], uv[2], local[3];
};
struct RoadLamp {
    float pos[4], right[4], forward[4], up[4], rgb[4], attenuation[4];
};
struct RoadFrame {
    float worldView[16], projection[16];
    RoadLamp lamps[2];
    float material[4];
    unsigned nodeCount;
    float fogStart, fogEnd;
    unsigned shadowFrame;
};
struct RoadShadow {
    float low[4], high[4], leaf[4];
};
struct RoadPoint {
    float xyz[4];
};

static_assert(sizeof(RoadFrame) == 352, "Vulkan road uniform ABI");
static_assert(sizeof(RoadVertex) == 44, "Vulkan road vertex ABI");

struct ColorVertex {
    float point[4], normal[4], face[4];
};
struct ColorLight {
    RoadLamp lamp;
    float direction[4], cone[4];
};
struct ColorParams {
    unsigned vertices, lights, nodes, receiver;
    float material[4];
};
static_assert(sizeof(ColorVertex)==48 && sizeof(ColorLight)==128 && sizeof(ColorParams)==32, "Color compute ABI");
