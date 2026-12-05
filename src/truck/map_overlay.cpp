// Native-resolution road coverage and filtered vehicle sprites for the map.
#include "king.h"
#include "x87.h"
#include <d3d.h>
#undef small
#include <algorithm>
#include <cmath>
#include <vector>
#include "map_overlay.h"

KING_VAR(IDirect3DDevice7*, mapDevice, 720908)
KING_VAR(IDirectDraw7*, mapDraw, 72090c)
KING_VAR(IDirectDrawSurface7*, mapBack, 7208fc)

namespace map_overlay {
namespace {
bool enabled;

struct Road { double x0, y0, x1, y1; int id; short visible, reserved; };
static_assert(sizeof(Road) == 40, "map segment layout");
struct Vertex { float x, y, z, rhw; DWORD color, specular; float u, v; };
struct CachedIcon {
    IDirectDrawSurface7* source;
    IDirectDrawSurface7* detail;
};
std::vector<CachedIcon> icons;

IDirectDrawSurface7* MakeIcon(IDirectDrawSurface7* source, int w, int h)
{
    DDSURFACEDESC2 from = {}, to = {};
    from.dwSize = sizeof from;
    if (FAILED(source->Lock(nullptr, &from, DDLOCK_WAIT | DDLOCK_READONLY, nullptr)))
        return nullptr;
    // Read just once per unique animation frame, from its system-memory sprite.
    std::vector<WORD> pixels((w+2)*(h+2), 0);
    bool usable = from.lpSurface && from.dwWidth >= (DWORD)w && from.dwHeight >= (DWORD)h &&
                  from.ddpfPixelFormat.dwRGBBitCount == 16 && from.lPitch >= w*2;
    if (usable)
        for (int y = 0; y < h; ++y)
            memcpy(&pixels[(y+1)*(w+2)+1], (BYTE*)from.lpSurface + y*from.lPitch, w*2);
    source->Unlock(nullptr);
    if (!usable) return nullptr;

    IDirectDrawSurface7* dest = nullptr;
    to.dwSize = sizeof to;
    to.dwFlags = DDSD_CAPS | DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT;
    to.ddsCaps.dwCaps = DDSCAPS_SYSTEMMEMORY;
    to.dwWidth = 2*w+4;
    to.dwHeight = 2*h+4;
    to.ddpfPixelFormat = from.ddpfPixelFormat;
    if (FAILED(mapDraw->CreateSurface(&to, &dest, nullptr))) return nullptr;
    DDCOLORKEY key = {};
    DDSURFACEDESC2 lock = {};
    lock.dwSize = sizeof lock;
    if (FAILED(dest->SetColorKey(DDCKEY_SRCBLT, &key)) ||
        FAILED(dest->Lock(nullptr, &lock, DDLOCK_WAIT, nullptr))) {
        dest->Release();
        return nullptr;
    }
    for (DWORD row = 0; row < to.dwHeight; ++row)
        memset((BYTE*)lock.lpSurface + row*lock.lPitch, 0, to.dwWidth*2);
    for (int y = 0; y < h; ++y) {
        const WORD* p = &pixels[(y+1)*(w+2)+1];
        for (int j = 0; j < 2; ++j) {
            WORD* out = (WORD*)((BYTE*)lock.lpSurface + (2+2*y+j)*lock.lPitch)+2;
            for (int x = 0; x < w; ++x) {
                WORD top = p[x-w-2], bottom = p[x+w+2], left = p[x-1], right = p[x+1];
                WORD edge = j ? bottom : top;
                bool corner = top != bottom && left != right;
                out[2*x] = corner && left == edge ? edge : p[x];
                out[2*x+1] = corner && right == edge ? edge : p[x];
            }
        }
    }
    dest->Unlock(nullptr);
    return dest;
}
} // namespace

void ReleaseImages()
{
    for (auto& icon : icons) {
        if (icon.detail) icon.detail->Release();
        icon.source->Release();
    }
    icons.clear();
}

void Configure()
{
    ReleaseImages();
    enabled = g_pApp && GetPrivateProfileIntA("ENV", "SmoothMap", 0, g_pApp->m_iniFile) == 1;
}

bool DrawRoads(BYTE* surface, const BYTE* records, int count, bool reveal,
               double scale, double ox, double oy, bool zoom)
{
    if (!enabled || !mapDevice || *(int*)(surface+116) != 1) return false;
    CSurface* s = (CSurface*)surface;
    Rect rect;
    s->GetRect(&rect);
    const int left = zoom ? s->width/20 : 0, right = zoom ? s->width/3-left : s->width-1;
    const int top = zoom ? s->height/4 : 0, bottom = zoom ? s->height-top : s->height-1;
    // One draw per batch. Each strip tapers from solid green at its centre
    // to transparent one pixel away. Keep the projected endpoints fractional.
    Vertex vertices[6*2*48];
    unsigned used = 0;
    const Road* roads = (const Road*)records;
    mapDevice->SetTexture(0, nullptr);
    mapDevice->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_DISABLE);
    mapDevice->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    mapDevice->SetRenderState(D3DRENDERSTATE_ALPHABLENDENABLE, TRUE);
    bool drawn = true;
    auto flush = [&]() {
        if (used && FAILED(mapDevice->DrawPrimitive(D3DPT_TRIANGLELIST, D3DFVF_TLVERTEX, vertices, used, 0)))
            drawn = false;
        used = 0;
    };
    for (int i = 0; i < count && drawn; ++i) {
        const Road& r = roads[i];
        if (!reveal && !r.visible) continue;
        double ax = r.x0*scale+ox, ay = r.y0*scale+oy;
        double bx = r.x1*scale+ox, by = r.y1*scale+oy;
        // Match the legacy local-map visibility rule at its border.
        if (zoom && ((int)ax<left || (int)ax>right || (int)ay<top || (int)ay>bottom ||
                     (int)bx<left || (int)bx>right || (int)by<top || (int)by>bottom)) continue;
        double dx = bx-ax, dy = by-ay, length = x87_sqrt(dx*dx+dy*dy);
        if (!(length > 0.0001)) continue;
        double nx = -dy/length, ny = dx/length;
        Vertex strip[6];
        for (int j = 0; j < 3; ++j) {
            DWORD color = j == 1 ? 0xff00fc78 : 0x0000fc78;
            double off = j-1;
            strip[2*j] = {(float)(rect.left+ax+off*nx), (float)(rect.top+ay+off*ny),
                          0.0001f, 1.0f, color, 0xff000000, 0, 0};
            strip[2*j+1] = {(float)(rect.left+bx+off*nx), (float)(rect.top+by+off*ny),
                            0.0001f, 1.0f, color, 0xff000000, 0, 0};
        }
        // Match the winding used by the game's 2D camera.
        for (unsigned idx : {0u,2u,1u,2u,3u,1u,2u,4u,3u,4u,5u,3u})
            vertices[used++] = strip[idx];
        if (used == sizeof(vertices)/sizeof(vertices[0])) flush();
    }
    flush();
    mapDevice->SetRenderState(D3DRENDERSTATE_ALPHABLENDENABLE, FALSE);
    return drawn;
}

bool DrawVehicle(BYTE* surface, double x, double y, BYTE* image)
{
    if (!enabled || !mapDraw || !mapBack || !image || !(image[28]&1) ||
        *(int*)(surface+116) != 1) return false;
    int w = *(WORD*)(image+4), h = *(WORD*)(image+6);
    auto* source = *(IDirectDrawSurface7**)(image+36);
    if (!source || !w || !h || w>128 || h>128) return false;
    auto it = std::find_if(icons.begin(), icons.end(), [source](const CachedIcon& i){return i.source == source;});
    if (it == icons.end()) {
        source->AddRef();
        icons.push_back({source, MakeIcon(source,w,h)});
        it = icons.end()-1;
    }
    if (!it->detail) return false;
    CSurface* s = (CSurface*)surface;
    // Centre a 2x source crop on the closest half pixel. Its two-texel
    // transparent border lets the filtered icon cross integer positions.
    int hx = (int)floor(2*x+0.5), hy = (int)floor(2*y+0.5);
    int px = hx>>1, py = hy>>1;
    RECT dst = {px, py, px+w+(hx&1), py+h+(hy&1)};
    if (dst.left<0 || dst.top<0 || dst.right>s->width || dst.bottom>s->height)
        return false;
    int sx = 2-(hx&1), sy = 2-(hy&1);
    RECT src = {sx,sy,sx+2*(dst.right-dst.left),sy+2*(dst.bottom-dst.top)};
    Rect parent;
    s->GetRect(&parent);
    OffsetRect(&dst, parent.left, parent.top);
    return SUCCEEDED(mapBack->Blt(&dst,it->detail,&src,DDBLT_WAIT|DDBLT_KEYSRC,nullptr));
}
} // namespace map_overlay
