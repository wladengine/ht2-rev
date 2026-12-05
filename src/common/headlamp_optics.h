#pragma once
#include <cmath>

namespace headlamp_optics {
constexpr float mainGain=5.f, dippedGain=4.f;
constexpr float mainQuadratic=.0006f, dippedQuadratic=.0018f;
// Lamp-frame slopes, positive toward the driver's right and upward.
// Normalised intensities. The two rows nearest the low-beam cutoff use the
// shape of the UMTRI-2000-36 median at +/-5 degrees. The rest is a game fit.
inline float intensity(bool high, bool xenon, float side, float up)
{
    // A slightly broader spill for the HID preset. The central axis stays fixed.
    if (xenon) side *= .83f;
    static const float horizontal[] = {-.55f,-.175f,-.0875f,0.f,.0524f,.0875f,.175f,.55f};
    static const float vertical[] = {-.55f,-.14f,-.035f,-.00873f,0.f,.018f,.07f,.18f};
    static const float dipped[8][8] = {
        {0,0,0,0,0,0,0,0},
        {0,.18f,.36f,.50f,.52f,.44f,.23f,0},
        {0,.25f,.52f,.82f,1,.89f,.40f,0},
        {0,.041f,.069f,.117f,.922f,.544f,.141f,0},
        {0,.021f,.030f,.045f,.177f,.362f,.118f,0},
        {0,.010f,.017f,.023f,.030f,.038f,.029f,0},
        {0,.002f,.006f,.010f,.009f,.009f,.005f,0},
        {0,0,0,0,0,0,0,0}
    };
    if (high) {
        // Two smooth centred lobes: a distant hotspot plus foreground fill.
        const float v = up + .018f;
        const float core = 1.f - side*side*95.f - v*v*280.f;
        const float fill = 1.f - side*side*10.f - (up+.06f)*(up+.06f)*28.f;
        return (core > 0 ? .82f*core*core : 0.f) + (fill > 0 ? .28f*fill*fill : 0.f);
    }
    if (!(side > horizontal[0] && side < horizontal[7] && up > vertical[0] && up < vertical[7])) return 0;
    int x = 0, y = 0;
    while (side > horizontal[x+1]) ++x;
    while (up > vertical[y+1]) ++y;
    const float u = (side-horizontal[x])/(horizontal[x+1]-horizontal[x]);
    const float v = (up-vertical[y])/(vertical[y+1]-vertical[y]);
    const float bottom = dipped[y][x] + u*(dipped[y][x+1]-dipped[y][x]);
    const float top = dipped[y+1][x] + u*(dipped[y+1][x+1]-dipped[y+1][x]);
    return bottom + v*(top-bottom);
}
}
