extern "C" void __fastcall Car_LampShadows(BYTE*, void*);
extern "C" int __cdecl Shadow_SubmitWithMaterial(int, int, int, int, int);
extern "C" void __cdecl Shadow_SubmitVehiclePolygon(int, int, int, int, int);

namespace shadow_geometry {
struct Record {
    int branch, count, material, tree;
    float corners[12], lights[8][6];
};
static Record recorded;

static void Capture(int branch, int nodes, int count, int points, int material, int tree)
{
    recorded.branch = branch;
    recorded.count = count;
    recorded.material = material;
    recorded.tree = tree;
    memcpy(recorded.corners, (void*)points, sizeof recorded.corners);
    if (count < 0 || count > 8) return;
    for (int i = 0; i < count; ++i)
        memcpy(recorded.lights[i], (BYTE*)nodes + i*208 + 52, sizeof recorded.lights[i]);
}
static int __cdecl Direct(int n, int c, int p, int m, int t) { Capture(1, n, c, p, m, t); return 1; }
static void __cdecl FromBody(int n, int c, int p, int m, int t) { Capture(2, n, c, p, m, t); }

static bool Check()
{
    static BYTE truck[22400], body[17000], shell[1600], player[1600], weather[600];
    const float basis[12] = {1,0,0, 0,1,0, 0,0,1, 3,5,7};
    gameplay::SetWorld(0x6cec6c, shell+0);
    gameplay::SetWorld(0x6d2078, player+0);
    gameplay::SetWorld(0x6f33ac, weather+0);
    gameplay::SetWorld(0x6f33c0, 1);
    gameplay::SetWorld(0x697db8+8, 17);
    memcpy(truck+516, basis, sizeof basis);
    memcpy(truck+708, basis, sizeof basis);
    F(BYTE*, truck, 21600) = body;
    F(int, shell, 1300) = 2;
    F(int, body, 9784) = 3;
    F(int, body, 13120) = 3;
    for (int i = 0; i < 4; ++i) {
        F(Wc_V, truck, 3848+12*i) = Wc_V{float(i), float(2-i), .25f};
        F(Wc_V, truck, 10284+12*i) = Wc_V{float(i), 2.f, 1.f};
        F(Wc_V, truck, 10332+12*i) = Wc_V{.5f, float(i), -1.f};
        BYTE* lamp = body+11112+248*i;
        F(WORD, lamp, 0) = 1;
        F(WORD, lamp, 2) = i == 1;
        F(Wc_V, lamp, 60) = Wc_V{float(i), 8.f, 3.f};
        F(Wc_V, lamp, 72) = Wc_V{0.f, 1.f, -.5f};
    }
    Redirect((void*)0x4bb350, (void*)Direct);
    Redirect((void*)Shadow_SubmitWithMaterial, (void*)Direct);
    Redirect((void*)0x4bb270, (void*)FromBody);
    Redirect((void*)Shadow_SubmitVehiclePolygon, (void*)FromBody);
    const int branches[] = {0, 0, 1, 1, 2};
    const int counts[] = {0, 0, 4, 2, 2};
    int errors = 0;
    for (int i = 0; i < 5; ++i) {
        F(int, truck, 9616) = i == 0;
        F(int, truck, 388) = i != 4;
        F(int, truck, 10924) = i == 4;
        F(BYTE, truck, 20900) = i == 1 ? 0 : 8;
        F(BYTE, truck, 10273) = i == 3 ? 5 : 15;
        recorded = {};
        reinterpret_cast<decltype(&Car_LampShadows)>(0x552940)(truck, nullptr);
        const Record reference = recorded;
        recorded = {};
        Car_LampShadows(truck, nullptr);
        if (memcmp(&recorded, &reference, sizeof recorded) || reference.branch != branches[i]
            || reference.count != counts[i] || (branches[i] && reference.material != 17)) ++errors;
    }
    printf("vehicle shadow geometry cases=5 mismatches=%d\n", errors);
    return errors == 0;
}
}
