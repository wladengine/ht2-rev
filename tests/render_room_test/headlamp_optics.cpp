#include "../../src/common/headlamp_optics.h"
#include <cstdio>
#include <initializer_list>

int main()
{
    using headlamp_optics::intensity;
    for (bool hid : {false, true}) {
        float left = intensity(false, hid, -.0875f, 0);
        float right = intensity(false, hid, .0875f, 0);
        if (right < 8.f*left || left <= 0) return 1;
        if (intensity(false, hid, .05f, .07f) >= intensity(false, hid, .05f, -.009f)) return 2;
        if (intensity(true, hid, 0, 0) <= intensity(false, hid, 0, 0)) return 3;
        if (intensity(true, hid, .1f, 0) != intensity(true, hid, -.1f, 0)) return 4;
        for (int x = -75; x <= 75; ++x)
            for (int y = -60; y <= 40; ++y)
                for (bool high : {false, true}) {
                    float v = intensity(high, hid, x*.01f, y*.01f);
                    if (!(v >= 0.f && v < 1.11f)) return 5;
                    if ((x == -75 || x == 75 || y == -60 || y == 40) && v != 0.f) return 6;
                }
    }
    if (intensity(false, true, .25f, -.035f) <= intensity(false, false, .25f, -.035f)) return 7;
    std::puts("Headlamp angular profiles passed");
}
