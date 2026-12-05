#include "mine_tiles.h"
#include <d3d9.h>
#include <d3dcompiler.h>
extern "C" { bool triplanarRock=false; }
#include <map>
#include <array>
#include <vector>
// terrain_grid.cpp - small functions of tgreed.cpp of the terrain library:
// the terrain mesh's coordinate nodes, height samples of the 3x3 tiles,
// and accessors.

#include "king.h"
#include <math.h>

#define F(type, p, off) (*(type*)((BYTE*)(p) + (off)))

extern "C" {

// [FUN_61b8a0]
WORD* __fastcall TNode_Init(BYTE* self, void*, const DWORD* p, WORD v)
{
    WORD* a = (WORD*)operator new(2);
    if (a)
        *a = v;
    F(WORD*, self, 0) = a;
    F(DWORD, self, 8) = p[0];
    F(DWORD, self, 12) = p[1];
    F(int, self, 4) = 0;
    return a;
}

// [FUN_61bc90] the height at (x, y) of the tiles at +40192
float __fastcall TGrid_Height(BYTE* self, void*, const DWORD* xy)
{
    DWORD x = xy[0], y = xy[1];
    BYTE** t = F(BYTE**, self, 40192);
    DWORD tx = x / 257, ty = y / 257;
    BYTE* table;
    if (tx == 3 || ty == 3)
        table = t[1];
    else if (2 - tx != ty)
        table = t[2];
    else if (tx == 0)
        table = ty == 2 && 771 - y <= 257 - x ? t[1] : t[0];
    else if (tx == 2 && ty == 0)
        table = 771 - x <= 257 - y ? t[1] : t[0];
    else
        table = t[0];
    return *(float*)(table + ((x % 257) * 257 + y % 257) * 16);
}

// [FUN_61c140]
float __fastcall TGrid_Get16(BYTE* self, void*)
{
    return F(float, self, 16);
}

// [FUN_61c150]
float __fastcall TGrid_Get20(BYTE* self, void*)
{
    return F(float, self, 20);
}

// [FUN_61c170]
int __fastcall TGrid_Get36(BYTE* self, void*)
{
    return F(int, self, 36);
}

// [FUN_61c200]
int __fastcall TGrid_Set(BYTE* self, void*, int a, int b, int c, BYTE* d)
{
    F(int, self, 4) = a;
    F(int, self, 12) = c;
    F(int, self, 8) = b;
    F(BYTE*, self, 28) = d;
    if (d)
        F(int, self, 24) = F(int, d, 16);
    return 1;
}

}

extern "C" void __fastcall Shell_Nop(void*, int);
extern "C" void FUN_50d190(); KING_ALIAS("_FUN_50d190", "@Shell_Nop@8")    // a 16-byte record's destructor
KING_VAR(char, g_vtbl65338c, 65338c)
KING_VAR(char, g_vtbl6533a8, 6533a8)

extern "C" {

// [FUN_61b920] destructor: frees the three 66049-record tables at +40192
void __fastcall TGrid61b920_Destroy(BYTE* self, void*)
{
    F(void*, self, 0) = &g_vtbl65338c;
    F(int, self, 104) = 0;
    F(int, self, 100) = 0;
    BYTE** d = F(BYTE**, self, 40192);
    if (!d)
        goto done;
    for (int k = 0; k < 3; k++) {
        BYTE* p = d[k];
        if (p) {
            for (int i = 66049 - 1; i >= 0; i--)
                Shell_Nop(p + i * 16, 0);
            operator delete(p);
            d[k] = 0;
        }
    }
    operator delete(d);
    F(BYTE**, self, 40192) = 0;
done:
    F(void*, self, 0) = &g_vtbl6533a8;
}

}

#include <string.h>
// [FUN_61c250] the midpoint of two grid nodes' positions and normals, with b's remaining four values
extern "C" DWORD* __cdecl GridNode_Midpoint(DWORD* out, const float* a, const float* b)
{
    double s3 = (double)a[3] + b[3];
    float f4 = (float)((double)a[4] + b[4]);
    float f5 = (float)((double)a[5] + b[5]);
    float r[10];
    r[3] = (float)(s3 * 0.5f);
    r[4] = (float)((double)f4 * 0.5f);
    r[5] = (float)((double)f5 * 0.5f);
    double s0 = (double)a[0] + b[0];
    float f1 = (float)((double)a[1] + b[1]);
    float f2 = (float)((double)a[2] + b[2]);
    r[0] = (float)(s0 * 0.5f);
    r[1] = (float)((double)f1 * 0.5f);
    r[2] = (float)((double)f2 * 0.5f);
    r[6] = b[6]; r[7] = b[7]; r[8] = b[8]; r[9] = b[9];
    memcpy(out, r, 40);
    return out;
}

#include "x87.h"
extern "C" void FUN_6072b0(); KING_ALIAS("_FUN_6072b0", "_Grid_DeepestLevel")    // the deepest level allowed

// [FUN_61ba10] the terrain grid's refinement priority of a node: 0 when hidden or too deep, else by distance and the view wedges
extern "C" double __fastcall TGridCamera_NodePriority(BYTE* s, void*, BYTE* node)
{
    if (F(unsigned, node, 24) >= CallThis<unsigned>(FUN_6072b0, s))
        return 0.0f;
    float px = F(float, node, 32), py = F(float, node, 36), pz = F(float, node, 40);
    double dy = (double)py - F(float, s, 8);
    double dx = (double)px - F(float, s, 4);
    double dd = x87_hypot(dx, dy) - pz;
    float d = (float)dd;
    if (!(dd > 0.0f)) return 1000.0f;
    if (d > 1500.0f) return 0.0f;
    if (!(d >= 50.0f)) return 1000.0f;
    double ex = (double)px - F(float, s, 4);
    float exf = (float)ex;
    double ey = (double)py - F(float, s, 8);
    float eyf = (float)ey;
    float mz = -pz;
    if (!(ey * F(float, s, 60) - ex * F(float, s, 64) >= mz)) return 0.0f;
    if (!(ey * F(float, s, 68) - ex * F(float, s, 72) >= mz)) return 0.0f;
    if (F(unsigned, node, 24) < 8) return 10.0f / ((double)d + 1.0f);
    if (!(d >= 500.0f)) return (double)F(float, node, 20) / d;
    if ((double)eyf * F(float, s, 76) - (double)exf * F(float, s, 80) >= mz
        && (double)eyf * F(float, s, 84) - (double)exf * F(float, s, 88) >= mz)
        return (double)F(float, node, 20) / d;
    return (double)F(float, node, 20) * 0.5f / d;
}

struct Vec3G { float x, y, z; };
extern "C" void __fastcall Tile_Normal(BYTE* self, void*, DWORD x, DWORD y, DWORD* out);
extern "C" float __fastcall Tile_Height(BYTE* self, void*, DWORD x, DWORD y);
KING_VAR(Vec3G, g_tileNormal724378, 724378)

// the height table of the tile a grid point lies in (as in TGrid_Height)
static BYTE* TGrid_TableAt(BYTE* self, DWORD x, DWORD y)
{
    BYTE** t = F(BYTE**, self, 40192);
    DWORD tx = x / 257, ty = y / 257;
    if (tx == 3 || ty == 3)
        return t[1];
    if (2 - tx != ty)
        return t[2];
    if (tx == 0)
        return ty == 2 && 771 - y <= 257 - x ? t[1] : t[0];
    if (tx == 2 && ty == 0)
        return 771 - x <= 257 - y ? t[1] : t[0];
    return t[0];
}

// [FUN_608c70] the node p of grid point xy {x, y}: world x/y, height, normal, the scaled offsets
extern "C" float* __fastcall TGrid_MakeNode(BYTE* self, void*, float* p, const DWORD* xy)
{
    DWORD X = xy[0], Y = xy[1];
    double fx = (double)(__int64)X;
    float xf = (float)fx;
    double x1 = fx - F(float, self, 40184);
    float a = (float)(x1 * 0.125f);
    double fy = (double)(__int64)Y;
    float yf = (float)fy;
    double y1 = fy - F(float, self, 40188);
    float y1f = (float)y1;
    float b = (float)(y1 * 0.125f);
    float c = (float)(x1 * 0.3333333432674408f);
    float d = (float)((double)y1f * 0.3333333432674408f);
    Tile_Normal(TGrid_TableAt(self, X, Y), 0, X, Y, (DWORD*)&g_tileNormal724378);
    double h = (double)Tile_Height(TGrid_TableAt(self, X, Y), 0, X, Y);
    p[0] = (float)((double)xf * F(float, self, 40152) + F(float, self, 40136));
    p[1] = (float)((double)yf * F(float, self, 40156) + F(float, self, 40148));
    p[2] = (float)h;
    *(Vec3G*)(p + 3) = g_tileNormal724378;
    p[6] = a;
    p[7] = b;
    p[8] = c;
    p[9] = d;
    return p;
}

extern "C" void __fastcall GridBase_SetCameraAndOrigin(BYTE* self, void*, const DWORD* position, const float* direction, const DWORD* origin);
KING_VAR(char, g_tgrid72c108b, 72c108)

// the four view edge normals at +offset for a view half-angle
static void TGrid_ViewEdges(BYTE* s, int offset, float angle, float nx, float ny)
{
    float c = (float)x87_cos(angle);
    double sn = x87_sin(angle);
    float sny = (float)(sn * ny);
    double cnx = (double)c * nx;
    float cnxf = (float)cnx;
    F(float, s, offset) = (float)(cnx + sny);
    float cny = (float)((double)c * ny);
    double snx = sn * nx;
    F(float, s, offset + 4) = (float)((double)cny - snx);
    F(float, s, offset + 8) = (float)-((double)cnxf - sny);
    F(float, s, offset + 12) = (float)-(snx + cny);
}

// [FUN_614ce0] moves the terrain grid's centre with the camera in whole steps (+52/+56) and updates the view edges
extern "C" void __fastcall TGrid_FollowCamera(BYTE* s, void*, const float* pos, const float* dir, const DWORD* origin)
{
    GridBase_SetCameraAndOrigin(s, 0, (const DWORD*)pos, dir, origin);
    double gx = ((double)pos[0] - F(float, s, 40136)) / F(float, s, 40152);
    float gy = (float)(((double)pos[1] - F(float, s, 40148)) / F(float, s, 40156));
    double ax = gx - F(float, s, 40184);
    if (ax < 0) ax = -ax;
    if (ax >= F(float, s, 52)) {
        double two = (double)F(float, s, 52) + F(float, s, 52);
        if (!(ax < two))
            F(float, s, 40184) = (float)gx;
        else if (gx > F(float, s, 40184))
            F(float, s, 40184) = (float)((double)F(float, s, 40184) + F(float, s, 52));
        else
            F(float, s, 40184) = (float)((double)F(float, s, 40184) - F(float, s, 52));
        F(int, s, 40116) = 1;
    }
    double ay = (double)gy - F(float, s, 40188);
    if (ay < 0) ay = -ay;
    if (ay >= F(float, s, 56)) {
        double two = (double)F(float, s, 56) + F(float, s, 56);
        if (!(ay < two))
            F(float, s, 40188) = gy;
        else if (gy > F(float, s, 40188))
            F(float, s, 40188) = (float)((double)F(float, s, 40188) + F(float, s, 56));
        else
            F(float, s, 40188) = (float)((double)F(float, s, 40188) - F(float, s, 56));
        F(int, s, 40116) = 1;
    }
    float fx = F(float, s, 16), fy = F(float, s, 20);
    float len = (float)x87_sqrt((double)fy * fy + (double)fx * fx);
    float nx = (float)((double)fx / len);
    float ny = (float)((double)fy / len);
    TGrid_ViewEdges(s, 60, TGrid_Get16((BYTE*)&g_tgrid72c108b, 0), nx, ny);
    TGrid_ViewEdges(s, 76, TGrid_Get20((BYTE*)&g_tgrid72c108b, 0), nx, ny);
}

// ---------------------------------------------------------------------------
// Small virtual methods and static initializers.

extern "C" void FUN_61b920(); KING_ALIAS("_FUN_61b920", "@TGrid61b920_Destroy@8")
extern "C" int __fastcall TGrid_Get36(BYTE* self, void*);
extern "C" void FUN_61c170(); KING_ALIAS("_FUN_61c170", "@TGrid_Get36@8")

static BYTE* Tgr_DeleteAfter(BYTE* self, int flags, void (*dtor)())
{
    CallThis(dtor, self);
    if (flags & 1)
        operator delete(self);
    return self;
}
// [$L_61b900]
extern "C" BYTE* __fastcall Tgr61b900_DeletingDestructor(BYTE* s, void*, int flags) { return Tgr_DeleteAfter(s, flags, FUN_61b920); }

// static initializers of constants
KING_VAR(DWORD, g_tgr72c0f0, 72c0f0)
KING_VAR(DWORD, g_tgr72c0f4, 72c0f4)
KING_VAR(DWORD, g_tgr72c0f8, 72c0f8)
KING_VAR(float, g_tgr64c258, 64c258)
KING_VAR(float, g_tgr64d4e8, 64d4e8)
KING_VAR(float, g_tgr6533c4, 6533c4)
KING_VAR(float, g_tgr6533c8, 6533c8)
KING_VAR(float, g_tgr6533cc, 6533cc)
KING_VAR(float, g_tgr6533d8, 6533d8)
KING_VAR(float, g_tgr6533e8, 6533e8)
KING_VAR(float, g_tgr6533ec, 6533ec)
KING_VAR(float, g_tgr6533f0, 6533f0)
KING_VAR(float, g_tgr72c0e0, 72c0e0)
KING_VAR(float, g_tgr72c0e8, 72c0e8)
KING_VAR(float, g_tgr72c0ec, 72c0ec)
KING_VAR(float, g_tgr72c130, 72c130)
KING_VAR(float, g_tgr72c138, 72c138)
KING_VAR(float, g_tgr72c140, 72c140)
KING_VAR(float, g_tgr72c148, 72c148)
// [$L_61bff0]
extern "C" void __cdecl TgrInit_61bff0() { g_tgr72c0e0 = (float)((double)g_tgr6533c4 + (double)g_tgr6533c4); }
// [$L_61c010]
extern "C" void __cdecl TgrInit_61c010() { g_tgr72c0e8 = (float)((double)g_tgr6533c8 + (double)g_tgr6533c8); }
// [$L_61c060]
extern "C" void __cdecl TgrInit_61c060() { g_tgr72c0f0 = 0x0; g_tgr72c0f4 = 0x0; g_tgr72c0f8 = 0x0; }
// [$L_61c090]
extern "C" void __cdecl TgrInit_61c090() { g_tgr72c130 = (float)((double)g_tgr6533d8 + (double)g_tgr6533d8); }
// [$L_61c190]
extern "C" void __cdecl TgrInit_61c190() { g_tgr72c138 = (float)((double)g_tgr6533e8 + (double)g_tgr6533e8); }
// [$L_61c1e0]
extern "C" void __cdecl TgrInit_61c1e0() { g_tgr72c140 = (float)((double)g_tgr6533ec + (double)g_tgr6533ec); }
// [$L_61c230]
extern "C" void __cdecl TgrInit_61c230() { g_tgr72c148 = (float)((double)g_tgr6533f0 + (double)g_tgr6533f0); }
// [$L_61c030]
extern "C" void __cdecl TgrInit_61c030() { g_tgr72c0ec = (float)((double)g_tgr6533cc - g_tgr64d4e8 - g_tgr64c258); }
typedef char AsmLabel[1];
KING_VAR(AsmLabel, g_tgr72c108, 72c108)
KING_VAR(AsmLabel, g_tgr6533a8, 6533a8)

// [$L_61bfd0]
extern "C" int __cdecl Tgr_61bfd0() { return TGrid_Get36((BYTE*)g_tgr72c108, 0); }
// [$L_61bfe0]
extern "C" void __fastcall Tgr_Set92(BYTE* s, void*, int v) { F(int, s, 92) = v; }
// [$L_61bbc0]
extern "C" void __fastcall Tgr_Clear96(BYTE* s)
{
    F(int, s, 96) = 0;
    F(int, s, 100) = 0;
    F(int, s, 104) = 0;
}
// [$L_61b8e0] the base destructor (vtable 6533a8) inlined
extern "C" BYTE* __fastcall Tgr61b8e0_DeletingDestructor(BYTE* s, void*, int flags)
{
    F(void*, s, 0) = g_tgr6533a8;
    if (flags & 1)
        operator delete(s);
    return s;
}

// ---------------------------------------------------------------------------
// More virtual methods and static initializers.

KING_VAR(float, g_tgr72c0cc, 72c0cc)

// [$L_61bbd0] a triangle (a, b, c vertices of +92, 40 bytes each) to the list below the water level
// 72c0cc (+108, count +100) or to the other list (+20106, count +104)
extern "C" void __fastcall Tgr_AddTriangle(BYTE* s, void*, unsigned a, unsigned b, unsigned c, int)
{
    BYTE* v = F(BYTE*, s, 92);
    bool below = !(F(float, v, (a & 0xffff) * 40 + 8) >= g_tgr72c0cc)
              && !(F(float, v, (b & 0xffff) * 40 + 8) >= g_tgr72c0cc)
              && !(F(float, v, (c & 0xffff) * 40 + 8) >= g_tgr72c0cc);
    int cnt = below ? 100 : 104;
    int base = below ? 108 : 20106;
    int n = F(int, s, cnt);
    F(WORD, s, base + n * 2) = (WORD)a;
    F(WORD, s, base + F(int, s, cnt) * 2 + 2) = (WORD)c;
    F(WORD, s, base + F(int, s, cnt) * 2 + 4) = (WORD)b;
    F(int, s, cnt) += 3;
}

// ---------------------------------------------------------------------------
// More virtual methods.

extern "C" void __fastcall Material_Select(BYTE* self, void*, BYTE* m, int lit, int c, int n);
extern "C" const char* __cdecl Dd_ErrorText(DWORD hr, const char* where);

// a method of the Direct3D device d (vtable slot at byte offset off)
template <class... A>
static int Tgr_Dev(void* d, unsigned off, A... args)
{
    void* fn = *(void**)(*(char**)d + off);
    return ((int(__stdcall*)(void*, A...))fn)(d, args...);
}

// Refine the submitted surface locally when the finer collision lattice is active.
bool refineMineSurface = false;
extern bool fineMineContacts;
extern bool roundMineToes, smoothMineTerrain, softenMineFolds;
bool preparedMineTiles=false;
bool sharedMineCliff=false;
extern unsigned mineTileGeneration;
extern "C" double __fastcall Grid_HeightAt(BYTE *, void *, const float *);

namespace {
struct MineVertex {
    float v[10];
}; // XYZ, normal, two UV pairs
// D2GI exposes its borrowed D3D9 device. Leave transforms, lighting,
// depth and fog to the existing pipeline; replace only rock sampling.
struct RockPass {
    IDirect3DDevice9* device=nullptr;
    IDirect3DPixelShader9* previous=nullptr;
    IDirect3DVertexBuffer9* stream=nullptr;
    IDirect3DVertexDeclaration9* declaration=nullptr;
    UINT offset=0,stride=0;
    DWORD oldFVF=0;
    IDirect3DBaseTexture9* oldTexture=nullptr;
    DWORD minFilter=0,magFilter=0;
    // A world-fixed normal field prevents projection changes at mesh LOD
    // boundaries. This is read-only sampling, independent of lighting normals.
    static IDirect3DTexture9* slope(IDirect3DDevice9* d,BYTE* grid){
        static IDirect3DTexture9* map=nullptr;
        static IDirect3DDevice9* owner=nullptr;
        static BYTE* source=nullptr;
        static unsigned generation;
        if(owner==d && source==grid && generation==mineTileGeneration)return map;
        if(map)map->Release();
        owner=d;source=grid;generation=mineTileGeneration;map=nullptr;
        constexpr int N=1024;
        if(FAILED(d->CreateTexture(N,N,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&map,nullptr)))return nullptr;
        D3DLOCKED_RECT lock;
        if(FAILED(map->LockRect(0,&lock,nullptr,0))){map->Release();map=nullptr;return nullptr;}
        const float step=3000.f/N;
        std::vector<float> h(N*N);
        for(int y=0;y<N;++y)for(int x=0;x<N;++x){
            float p[]={2050+(x+.5f)*step,-6000+(y+.5f)*step,0};
            h[x+y*N]=float(Grid_HeightAt(grid,nullptr,p));
        }
        for(int y=0;y<N;++y)for(int x=0;x<N;++x){
            float dx=h[min(x+1,N-1)+y*N]-h[max(x-1,0)+y*N];
            float dy=h[x+min(y+1,N-1)*N]-h[x+max(y-1,0)*N];
            float scale=127.f/sqrtf(dx*dx+dy*dy+4*step*step);
            ((DWORD*)((BYTE*)lock.pBits+y*lock.Pitch))[x]=D3DCOLOR_XRGB(
                int(128+dx*scale),int(128+dy*scale),int(128+2*step*scale));
        }
        map->UnlockRect(0);
        return map;
    }
    void restore(){
        if(!device)return;
        device->SetTexture(1,oldTexture);
        device->SetSamplerState(1,D3DSAMP_MINFILTER,minFilter);
        device->SetSamplerState(1,D3DSAMP_MAGFILTER,magFilter);
        device->SetPixelShader(previous);
        if(oldFVF)device->SetFVF(oldFVF);
        else device->SetVertexDeclaration(declaration);
        device->SetStreamSource(0,stream,offset,stride);
        device=nullptr;
    }
    struct Vertex { float p[6], uvz[3], normal[3]; };
    template<bool shaft=false> static IDirect3DPixelShader9* shader(IDirect3DDevice9* d) {
        static IDirect3DDevice9* owner=nullptr;
        static IDirect3DPixelShader9* ps=nullptr;
        if(owner==d)return ps;
        if(ps)ps->Release();
        ps=nullptr;owner=d;
        static auto lib=LoadLibraryExW(L"d3dcompiler_47.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        static auto compile=lib?(decltype(&D3DCompile))GetProcAddress(lib,"D3DCompile"):nullptr;
        if(!compile)return nullptr;
        static const char source[]=R"(
sampler2D rock : register(s0);
sampler2D slopeMap : register(s1);
float4 main(float4 light:COLOR0,float3 p:TEXCOORD0,float3 n:TEXCOORD1):COLOR {
    float3 gradient=tex2D(slopeMap,clamp(n.xy,0.00049,0.99951)).rgb-128.0/255.0;
    float3 w=max(abs(normalize(gradient))-0.24,0);
    w*=w; w*=w;
    w/=max(0.0001,w.x+w.y+w.z);
    float4 top=tex2D(rock,p.xy);
    float4 a=tex2D(rock,p.yz);
    float4 b=tex2D(rock,p.xz);
    return (top*w.z+a*w.x+b*w.y)*light;
})";
        static const char wall[]=R"(sampler2D rock:register(s0);
// Integrate four subpixel samples in the projected pixel footprint.
// A small floor in texels softens bilinear slope changes at magnification.
// The original UV and the lighting term are deliberately left untouched.
float4 filteredRock(float2 uv, float2 radius){
    return .25*(tex2D(rock,uv+radius)+tex2D(rock,uv-radius)
               +tex2D(rock,uv+float2(radius.x,-radius.y))
               +tex2D(rock,uv+float2(-radius.x,radius.y)));
}
float4 face(float2 q){
    q.x+=.16*sin(q.y*1.9);
    float2 t=1-smoothstep(0,.12,abs(frac(q+.5)-.5));
    float2 radius=clamp(.25*fwidth(q),.18/128.,.5/128.);
    return lerp(lerp(filteredRock(q,radius),filteredRock(q+float2(.5,0),radius),t.x),
                lerp(filteredRock(q+float2(0,.5),radius),filteredRock(q+.5,radius),t.x),t.y);
}
float4 main(float4 light:COLOR0,float2 uv:TEXCOORD0,float3 p:TEXCOORD1,float3 n:TEXCOORD2):COLOR{
    float3 a=abs(n)/max(length(n),.0001);
    float steep=(1-smoothstep(.35,.75,a.z))*smoothstep(.05,.25,length(n));
    // Fade outside the Shakhty approach; shared material names also
    // occur on unrelated mountains.
    float2 region=abs(p.xy-float2(400,-2000));
    steep*=1-smoothstep(500,600,max(region.x,region.y));
    float2 w=a.xy*a.xy;w*=w;
    float4 side=lerp(face(p.zx/24),face(p.zy/24),w.x/max(.0001,w.x+w.y));
    return light*lerp(tex2D(rock,uv),side,steep);
})";
        ID3DBlob* code=nullptr;
        if(SUCCEEDED(compile(shaft?wall:source,shaft?sizeof(wall)-1:sizeof(source)-1,nullptr,nullptr,nullptr,"main",shaft?"ps_3_0":"ps_2_0",0,0,&code,nullptr))){
            d->CreatePixelShader((DWORD*)code->GetBufferPointer(),&ps);
            code->Release();
        }
        return ps;
    }
    static bool enabled(BYTE* grid){
        return triplanarRock && F(float,grid,40136)==2050 && F(float,grid,40148)==-6000 &&
               F(float,grid,40140)==5050 && F(float,grid,40144)==-3000;
    }
    static IDirect3DDevice9* rockDevice(BYTE* grid){
        return enabled(grid)?borrowDevice():nullptr;
    }
    static IDirect3DDevice9* borrowDevice(){
        using Borrow=IDirect3DDevice9*(__cdecl*)();
        auto wrapper=GetModuleHandleW(L"ddraw.dll");
        auto borrow=wrapper?(Borrow)GetProcAddress(wrapper,"RoadDevice"):nullptr;
        return borrow?borrow():nullptr;
    }
    // Tile generation and contact heights are final after Terrain_ReadTiles.
    // Keep the draw-time cache lookup for late device creation/replacement.
    static bool prepare(BYTE* grid){
        auto d=rockDevice(grid);
        if(!d)return false;
        if(shader(d)){
            if(auto map=slope(d,grid))map->PreLoad();
        }
        return true;
    }
    RockPass(BYTE* grid,BYTE* material) {
        if(!triplanarRock || !material || strcmp((char*)material,"ter100"))return;
        auto d=rockDevice(grid);
        if(!d)return;
        auto map=slope(d,grid);
        if(!map || FAILED(d->GetTexture(1,&oldTexture)) ||
           FAILED(d->GetSamplerState(1,D3DSAMP_MINFILTER,&minFilter)) ||
           FAILED(d->GetSamplerState(1,D3DSAMP_MAGFILTER,&magFilter)))return;
        auto ps=shader(d);
        if(!ps || FAILED(d->GetPixelShader(&previous)))return;
        if(FAILED(d->GetFVF(&oldFVF)) ||
           (!oldFVF && FAILED(d->GetVertexDeclaration(&declaration))) ||
           FAILED(d->GetStreamSource(0,&stream,&offset,&stride)))return;
        if(SUCCEEDED(d->SetPixelShader(ps))){
            device=d;
            if(FAILED(d->SetTexture(1,map)) ||
               FAILED(d->SetSamplerState(1,D3DSAMP_MINFILTER,D3DTEXF_LINEAR)) ||
               FAILED(d->SetSamplerState(1,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR))){restore();return;}
            if(FAILED(d->SetFVF(530|D3DFVF_TEXCOORDSIZE3(0)|D3DFVF_TEXCOORDSIZE3(1))))restore();
        }
    }
    ~RockPass(){
        restore();
        if(oldTexture)oldTexture->Release();
        if(stream)stream->Release();
        if(declaration)declaration->Release();
        if(previous)previous->Release();
    }
    int draw(void* dev,const MineVertex* src,int count,const WORD* ids=nullptr,int n=0){
        if(!device)return ids?Tgr_Dev(dev,104,4,530,src,count,ids,n,0):Tgr_Dev(dev,100,4,530,src,count,0);
        static std::vector<Vertex> batch;
        int size=ids?n:count;
        batch.resize(size);
        for(int i=0;i<size;++i){
            const float* v=src[ids?ids[i]:i].v;
            auto& t=batch[i];
            memcpy(t.p,v,24);
            t.uvz[0]=v[6];t.uvz[1]=v[7];t.uvz[2]=(v[2]-450.f)/31.25f;
            t.normal[0]=(v[0]-2050)/3000;t.normal[1]=(v[1]+6000)/3000;t.normal[2]=0;
        }
        HRESULT hr=device->DrawPrimitiveUP(D3DPT_TRIANGLELIST,size/3,batch.data(),sizeof(Vertex));
        if(FAILED(hr)){
            restore();
            return draw(dev,src,count,ids,n);
        }
        return hr;
    }
};
extern "C" { bool shaftRock=false; }
// Strided D3D7 streams passed as pointer/stride pairs. Preserve the
// original lighting normal, vertex colour and UV in the D3D9 draw.
extern "C" bool DrawShaftRock(int prim,DWORD format,const void* layout,DWORD count,
                              const WORD* indices,DWORD elements){
    if(prim!=4 || (format!=0x112 && format!=0x152))return false;
    struct Channel {const BYTE* data; DWORD step;};
    const auto* s=static_cast<const Channel*>(layout);
    if(!count || !s[0].data || !s[1].data || !s[4].data)return false;
    bool nearExit=false;
    for(DWORD i=0;i<count && !nearExit;++i){
        const float* p=(const float*)(s[0].data+i*s[0].step);
        nearExit=fabs(p[0]-400)<700 && fabs(p[1]+2000)<700;
    }
    if(!nearExit)return false;
    auto d=RockPass::borrowDevice();
    auto ps=d?RockPass::shader<true>(d):nullptr;
    if(!ps)return false;
    struct V {float xyz[3],normal[3];DWORD color;float uv[2],pos[3],axis[3];};
    static std::vector<V> v;
    DWORD size=indices?elements:count;
    v.resize(size);
    for(DWORD j=0;j<size;++j){
        DWORD i=indices?indices[j]:j;
        if(i>=count)return false;
        auto get=[&](int k){return s[k].data+i*s[k].step;};
        auto& t=v[j];
        memcpy(t.xyz,get(0),12);memcpy(t.normal,get(1),12);
        memcpy(t.pos,t.xyz,12);memcpy(t.axis,t.normal,12);
        memcpy(t.uv,get(4),8);
        t.color=(format&64)&&s[2].data?*(const DWORD*)get(2):0xffffffff;
    }
    RockPass state(nullptr,nullptr);
    if(FAILED(d->GetPixelShader(&state.previous)) || FAILED(d->GetFVF(&state.oldFVF)) ||
       (!state.oldFVF && FAILED(d->GetVertexDeclaration(&state.declaration))) ||
       FAILED(d->GetStreamSource(0,&state.stream,&state.offset,&state.stride)))return false;
    if(FAILED(d->SetPixelShader(ps)))return false;
    DWORD fvf=0x352|D3DFVF_TEXCOORDSIZE3(1)|D3DFVF_TEXCOORDSIZE3(2);
    bool ok=SUCCEEDED(d->SetFVF(fvf)) &&
        SUCCEEDED(d->DrawPrimitiveUP(D3DPT_TRIANGLELIST,size/3,v.data(),sizeof(V)));
    d->SetPixelShader(state.previous);
    if(state.oldFVF)d->SetFVF(state.oldFVF);
    else d->SetVertexDeclaration(state.declaration);
    d->SetStreamSource(0,state.stream,state.offset,state.stride);
    return ok;
}
struct LocalSurface {
    RockPass* rock;
    // Chebyshev distances in metres give the truck a square of full detail.
    static constexpr float innerRadius = 16.f;
    static constexpr float outerRadius = 28.f;
    static constexpr int batchCapacity = 768;
    BYTE *grid;
    void *device;
    float x, y, step, exterior;
    MineVertex batch[batchCapacity];
    int count;

    static MineVertex midpoint(const MineVertex &a, const MineVertex &b) {
        MineVertex out;
        for (int i = 0; i < 10; ++i)
            out.v[i] = (a.v[i] + b.v[i]) * 0.5f;
        return out;
    }
    void flush() {
        if (count) {
            const int hr = rock->draw(device,batch,count);
            if (hr < 0)
                Dd_ErrorText(hr, 0);
            count = 0;
        }
    }
    void vertex(MineVertex p) {
        const float distance = max(fabsf(x - p.v[0]), fabsf(y - p.v[1]));
        if (distance < outerRadius && p.v[0] > F(float, grid, 40136) && p.v[0] < F(float, grid, 40140) &&
            p.v[1] > F(float, grid, 40148) && p.v[1] < F(float, grid, 40144)) {
            const float weight = min(1.f, (outerRadius - distance) / (outerRadius - innerRadius));
            p.v[2] += exterior * weight * (float)(Grid_HeightAt(grid, 0, p.v) - p.v[2]);
        }
        emit(p);
    }
    void emit(const MineVertex& p) {
        batch[count++] = p;
        if (count == batchCapacity)
            flush();
    }
    bool outside(const MineVertex &a, const MineVertex &b, const MineVertex &c) const {
        if(mine_tiles::route.active &&
           max(a.v[0],max(b.v[0],c.v[0]))>x+(-224) && min(a.v[0],min(b.v[0],c.v[0]))<x+224 &&
           max(a.v[1],max(b.v[1],c.v[1]))>y+(-224) && min(a.v[1],min(b.v[1],c.v[1]))<y+224 &&
           mine_tiles::route.overlaps(
           min(a.v[0],min(b.v[0],c.v[0])),max(a.v[0],max(b.v[0],c.v[0])),
           min(a.v[1],min(b.v[1],c.v[1])),max(a.v[1],max(b.v[1],c.v[1]))))
            return false;
        using D=mine_tiles::Dune;
        if(mine_tiles::dune.active &&
           max(a.v[0],max(b.v[0],c.v[0]))>2050+D::west*step && min(a.v[0],min(b.v[0],c.v[0]))<2050+D::east*step &&
           max(a.v[1],max(b.v[1],c.v[1]))>-6000+D::south*step && min(a.v[1],min(b.v[1],c.v[1]))<-6000+D::north*step)
            return false;
        using S=mine_tiles::Shore;
        if(mine_tiles::shore.active &&
           max(a.v[0],max(b.v[0],c.v[0]))>S::west && min(a.v[0],min(b.v[0],c.v[0]))<S::east &&
           max(a.v[1],max(b.v[1],c.v[1]))>S::south && min(a.v[1],min(b.v[1],c.v[1]))<S::north)
            return false;
        if(mine_tiles::cliff.active &&
           max(a.v[0],max(b.v[0],c.v[0]))>3550 && min(a.v[0],min(b.v[0],c.v[0]))<3800 &&
           max(a.v[1],max(b.v[1],c.v[1]))>-4125 && min(a.v[1],min(b.v[1],c.v[1]))<-4000)
            return false;
        for (int k = 0; k < 2; ++k) {
            const float centre = k ? y : x;
            if (min(a.v[k], min(b.v[k], c.v[k])) >= centre + outerRadius || max(a.v[k], max(b.v[k], c.v[k])) <= centre - outerRadius)
                return true;
        }
        return false;
    }
#include "mine_subdivision.inc"
    bool refined(const MineVertex& a,const MineVertex& b,const MineVertex& c){
        if(!roundMineToes)return false;
        for(const MineVertex* p:{&a,&b,&c})
            if(max(fabsf(x-p->v[0]),fabsf(y-p->v[1]))>=innerRadius ||
               p->v[0]<=F(float,grid,40136)||p->v[0]>=F(float,grid,40140)||
               p->v[1]<=F(float,grid,40148)||p->v[1]>=F(float,grid,40144))return false;
        static std::map<std::array<unsigned,30>,Patch> cache;
        static unsigned generation;
        static size_t points;
        static BYTE* owner;
        if(owner!=grid||generation!=mineTileGeneration||points>180000||cache.size()>8192){
            cache.clear();points=0;generation=mineTileGeneration;owner=grid;
        }
        std::array<unsigned,30> key;
        memcpy(key.data(),&a,40);memcpy(key.data()+10,&b,40);memcpy(key.data()+20,&c,40);
        Patch& patch=cache[key];
        if(patch.empty()){
            auto init=[&](const MineVertex& m){
                float h=float(Grid_HeightAt(grid,0,m.v));
                return Point{m,h,h};
            };
            split(patch,init(a),init(b),init(c),0);
            points+=patch.capacity();
        }
        for(const Point& p:patch){
            MineVertex m=p.source;
            float dist=max(fabsf(x-m.v[0]),fabsf(y-m.v[1]));
            // Fade to the original triangle before its neighbours leave
            // the inner square (base edges are at most one grid step).
            float w=max(0.f,min(1.f,(12.f-dist)*.25f));
            m.v[2]=p.plane+exterior*w*w*(3-2*w)*(p.height-p.plane);
            emit(m);
        }
        return true;
    }
    bool baked(const MineVertex&a,const MineVertex&b,const MineVertex&c){
        if(!preparedMineTiles||!roundMineToes||smoothMineTerrain||softenMineFolds||
           !g_pWnd6cec6c||g_pWnd6cec6c->m_1316||step!=3.90625f)return false;
        static mine_tiles::Store store;
        static unsigned generation;
        static BYTE *owner;
        using Key=std::array<unsigned,30>;
        static std::map<Key,Patch> patches;
        static size_t used;
        if(owner!=grid||generation!=mineTileGeneration){
            owner=grid;generation=mineTileGeneration;
            patches.clear();used=0;store.reset();
        }
        if(!store.ready && !mine_tiles::cliff.active && !mine_tiles::route.active)return false;
        if(used>(mine_tiles::route.active?1500000u:240000u)||patches.size()>(mine_tiles::route.active?32768u:4096u)){patches.clear();used=0;}
        Key key;
        memcpy(key.data(),&a,40);memcpy(key.data()+10,&b,40);memcpy(key.data()+20,&c,40);
        auto& patch=patches[key];
        if(patch.empty()){
            double bx=b.v[0]-a.v[0],by=b.v[1]-a.v[1],cx=c.v[0]-a.v[0],cy=c.v[1]-a.v[1];
            double det=bx*cy-by*cx;
            if(!det)return false;
            int lo[2],hi[2];
            double origin[]={F(float,grid,40136),F(float,grid,40148)};
            for(int k=0;k<2;++k){
                lo[k]=int(floor((min(a.v[k],min(b.v[k],c.v[k]))-origin[k])/step));
                hi[k]=int(ceil((max(a.v[k],max(b.v[k],c.v[k]))-origin[k])/step));
                if(lo[k]<0||hi[k]>768)return false;
            }
            for(int i=lo[0];i<hi[0];++i)for(int j=lo[1];j<hi[1];++j){
                using D=mine_tiles::Dune;
                bool rounded=mine_tiles::dune.contains(i,j);
                auto tile=rounded?&mine_tiles::dune.mesh:mine_tiles::cliff.tile(i/32,j/32);
                if(!tile)tile=mine_tiles::shore.tile(i/32,j/32);
                if(!tile && mine_tiles::route.active && mine_tiles::route.resident[i/32][j/32])
                    tile=mine_tiles::route.pinned.get(i/32,j/32);
                if(!tile && store.ready)tile=store.get(i/32,j/32);
                if(!tile){patch.clear();return false;}
                int cell=rounded?D::cell(i,j):i%32*32+j%32;
                for(unsigned id=tile->start[cell];id<tile->start[cell+1];id+=3){
                    mine_tiles::Corner poly[10];
                    for(int k=0;k<3;++k){
                        auto q=tile->xyz[tile->index[id+k]];
                        double dx=origin[0]+(rounded?D::west*step:125*(i/32))+q[0]-a.v[0];
                        double dy=origin[1]+(rounded?D::south*step:125*(j/32))+q[1]-a.v[1];
                        poly[k]={(dx*cy-dy*cx)/det,(dy*bx-dx*by)/det,q[2]};
                    }
                    int n=3;
                    for(int k=0;k<3&&n>=3;++k)n=mine_tiles::clip(poly,n,k);
                    for(int k=1;k+1<n;++k){
                        auto p=poly[0],q=poly[k],r=poly[k+1];
                        double area=(q.u-p.u)*(r.v-p.v)-(q.v-p.v)*(r.u-p.u);
                        if(fabs(area)<1e-14)continue;
                        if(area<0)std::swap(q,r);
                        for(auto v:{p,q,r}){
                            MineVertex src;
                            for(int m=0;m<10;++m)
                                src.v[m]=float((1-v.u-v.v)*a.v[m]+v.u*b.v[m]+v.v*c.v[m]);
                            // Baked patches use plane for the static minimum detail weight.
                            float fixed=mine_tiles::route.active?mine_tiles::route.weight(src.v[0],src.v[1]):0;
                            patch.push_back({src,fixed,float(v.z)});
                        }
                    }
                }
            }
            used+=patch.capacity();
        }
        if(patch.empty())return false;
        for(auto& pt:patch){
            MineVertex m=pt.source;

            float dist=max(fabsf(m.v[0]-x),fabsf(m.v[1]-y));
            float routeWeight=pt.plane*max(0.f,min(1.f,(224.f-dist)/64.f));
            if(routeWeight>=1){m.v[2]=exterior==1 ? pt.height : m.v[2]+exterior*(pt.height-m.v[2]);emit(m);continue;}
            float w=max(0.f,min(1.f,(outerRadius-dist)/(outerRadius-innerRadius)));
            if(mine_tiles::cliff.active){
                float fixed=mine_tiles::Cliff::weight((m.v[0]-2050.)/3.90625,(m.v[1]+6000.)/3.90625);
                if(fixed>w)w=fixed;
            }
            if(mine_tiles::shore.active){
                float fixed=mine_tiles::Shore::weight(m.v[0],m.v[1]);
                if(fixed>w)w=fixed;
            }
            if(mine_tiles::dune.active){
                float fixed=float(mine_tiles::Dune::weight((m.v[0]-2050.)/step,(m.v[1]+6000.)/step));
                if(fixed>w)w=fixed;
            }
            m.v[2]+=exterior*max(w,routeWeight)*(pt.height-m.v[2]);
            emit(m);
        }
        return true;
    }
    void triangle(const MineVertex &a, const MineVertex &b, const MineVertex &c) {
        if (!outside(a, b, c)) {
            const float ab = length2(a, b), bc = length2(b, c), ca = length2(c, a);
            const MineVertex *u = &a, *v = &b, *w = &c;
            if (bc > ab && bc >= ca) {
                u = &b;
                v = &c;
                w = &a;
            } else if (ca > ab && ca > bc) {
                u = &c;
                v = &a;
                w = &b;
            }
            if(preparedMineTiles && length2(*u,*v)<=1024 && baked(a,b,c))return;
            // Binary-triangle grid. Bisect the fine cell diagonal once more:
            // both possible physics diagonals then pass along triangle edges.
            if (length2(*u, *v) > step * step * 1.01f) {
                const MineVertex m = midpoint(*u, *v);
                triangle(*u, m, *w);
                triangle(m, *v, *w);
                return;
            }
        }
        if(refined(a,b,c))return;
        vertex(a);
        vertex(b);
        vertex(c);
    }
};
} // namespace

// [$L_61bf20] draws the two triangle lists (+108 count +100, +20106 count +104) with their textures
extern "C" void __fastcall Tgr_Draw(BYTE *s, void *, void *dev, BYTE *b) {
    Tgr_Dev(dev, 80, 136, 1);
    Material_Select(b, 0, (BYTE *)(F(int, s, 40104)), 1, 0, 0);
    if (refineMineSurface && fineMineContacts && g_p6d2078 && g_p6d2078->m_616) {
        BYTE *item = (BYTE *)g_p6d2078->m_616 + 16;
        const float *pose = (float *)(item + (F(int, item, 1440) ? 1792 : 500));
        LocalSurface surface;
        surface.grid = s;
        surface.device = dev;
        surface.x = pose[9];
        surface.y = pose[10];
        surface.step = F(float, s, 40152);
        surface.count = 0;
        const float dx = max(F(float,s,40136)-surface.x, surface.x-F(float,s,40140));
        const float dy = max(F(float,s,40148)-surface.y, surface.y-F(float,s,40144));
        surface.exterior = mine_tiles::exteriorWeight(max(dx,dy), LocalSurface::outerRadius);
        if (surface.step > 0 && F(float, s, 40156) == surface.step &&
            mine_tiles::nearGrid(surface.x, surface.y, F(float,s,40136), F(float,s,40140),
                                 F(float,s,40148), F(float,s,40144), LocalSurface::outerRadius)) {
            const MineVertex *vertices = F(MineVertex *, s, 92);
            for (int group = 0; group < 2; ++group) {
                if (group)
                    Material_Select(b, 0, F(BYTE *, s, 40112), 1, 0, 0);
                RockPass pass(s,group?F(BYTE*,s,40112):nullptr);
                surface.rock=&pass;
                const WORD *ids = (WORD *)(s + (group ? 20106 : 108));
                const int n = F(int, s, group ? 104 : 100);
                int start = 0;
                for (int i = 0; i < n; i += 3) {
                    const MineVertex &a = vertices[ids[i]], &v = vertices[ids[i + 1]], &c = vertices[ids[i + 2]];
                    if (surface.outside(a, v, c))
                        continue;
                    if (i > start) {
                        const int hr =
                            pass.draw(dev,vertices,F(int,s,96),ids+start,i-start);
                        if (hr < 0)
                            Dd_ErrorText(hr, 0);
                    }
                    surface.triangle(a, v, c);
                    start = i + 3;
                }
                surface.flush();
                if (start < n) {
                    const int hr = pass.draw(dev,vertices,F(int,s,96),ids+start,n-start);
                    if (hr < 0)
                        Dd_ErrorText(hr, 0);
                }
            }
            return;
        }
    }
    if (F(int, s, 100)) {
        int r = Tgr_Dev(dev, 104, 4, 530, F(int, s, 92), F(int, s, 96), s + 108, F(int, s, 100), 0);
        if (r < 0)
            Dd_ErrorText(r, 0);
    }
    Material_Select(b, 0, (BYTE*)(F(int, s, 40112)), 1, 0, 0);
    if (F(int, s, 104)) {
        RockPass pass(s,F(BYTE*,s,40112));
        int r = pass.draw(dev,F(MineVertex*,s,92),F(int,s,96),(WORD*)(s+20106),F(int,s,104));
        if (r < 0)
            Dd_ErrorText(r, 0);
    }
}

// ---------------------------------------------------------------------------
// Grid setup (exception frame dropped).

extern "C" int __fastcall Terrain_ReadTiles(BYTE* s, void*, FILE** f, int n);
extern "C" void FUN_60aad0(); KING_ALIAS("_FUN_60aad0", "_Grd_ReportError")
extern "C" void Tgr_VecCtor(); KING_ALIAS("_Tgr_VecCtor", "??_L@YGXPAXIHP6EX0@Z1@Z")
extern "C" BYTE* __fastcall Cell61bee0_Construct(BYTE* s);
KING_VAR(AsmLabel, s_q27_6724f8, 6724f8)
KING_VAR(AsmLabel, s_q27_685dac, 685dac)
KING_VAR(AsmLabel, s_q27_6724b0, 6724b0)

static BYTE* Tgr_NewCells()
{
    BYTE* p = (BYTE*)operator new(1056784);
    if (p)
        CallStd(Tgr_VecCtor, p, 16, 66049, (BYTE*)Cell61bee0_Construct, FUN_50d190);
    return p;
}
// D2GI may expose the device only after the first BeginScene.
static BYTE* pendingRockGrid=nullptr;
KING_VAR(BYTE*, rockTerrain, 6f33b4)
extern "C" void PreparePendingRock(){
    if(shaftRock){
        static bool ready=false;
        if(!ready)if(auto d=RockPass::borrowDevice()){
            RockPass::shader<true>(d);
            ready=true;
        }
    }
    // Only dereference a grid still owned by the active terrain.
    if(!pendingRockGrid || !rockTerrain)return;
    BYTE* mesh=F(BYTE*,rockTerrain,0);
    if(mesh && F(BYTE*,mesh,4)==pendingRockGrid && RockPass::prepare(pendingRockGrid))
        pendingRockGrid=nullptr;
}
// [$L_61bd40] (a, b): three planes of 257x257 cells (+40192) and the grid's table loaded; 0 and an error report
// if that fails
extern "C" int __fastcall Tgr_Setup(BYTE* s, void*, int a, int b)
{
    F(int, s, 44) = a;
    F(int, s, 48) = b;
    F(DWORD, s, 40184) = 1189765120;
    F(DWORD, s, 40188) = 1189765120;
    BYTE** t = (BYTE**)operator new(12);
    if (t) {
        t[0] = Tgr_NewCells();
        t[1] = Tgr_NewCells();
        t[2] = Tgr_NewCells();
    }
    F(BYTE**, s, 40192) = t;
    if (t && Terrain_ReadTiles((BYTE*)t, 0, (FILE**)(F(int, s, 40196)), F(int, s, 40200))) {
        pendingRockGrid=RockPass::enabled(s) && !RockPass::prepare(s) ? s : nullptr;
        return 1;
    }
    CallC(FUN_60aad0, 2289444628u, (const char*)s_q27_6724b0, (const char*)s_q27_685dac, 175, (const char*)s_q27_6724f8);
    return 0;
}

// ---------------------------------------------------------------------------
// Destructor thunks: the vtable, then the base destructor; static object cleanups.

KING_VAR(AsmLabel, g_q46_72c108, 72c108)
extern "C" void* __fastcall Object_Get24(BYTE* self);    // [$L_61c180], in mfc.cpp
extern "C" int __fastcall Grid_Get32(BYTE* s);
extern "C" BYTE* __fastcall Grid61c0f0_Construct(BYTE* s);
// [FUN_6072b0] the deepest level allowed (+24 of the static grid 72c108)
extern "C" int __cdecl Grid_DeepestLevel(void)
{
    return (int)(INT_PTR)Object_Get24((BYTE*)g_q46_72c108);
}
// [FUN_6072c0] the +32 value of the static grid 72c108
extern "C" int __cdecl Grid_Level32(void)
{
    return Grid_Get32((BYTE*)g_q46_72c108);
}
// [FUN_61c0c0] constructs the static grid 72c108
extern "C" int __cdecl Grid72c108_Construct(void)
{
    return (int)Grid61c0f0_Construct((BYTE*)g_q46_72c108);
}

// [$L_61bee0] constructor: cleared
extern "C" BYTE* __fastcall Cell61bee0_Construct(BYTE* s)
{
    memset(s, 0, 16);
    return s;
}

// [$L_61c160] +32 of s
extern "C" int __fastcall Grid_Get32(BYTE* s) { return F(int, s, 32); }

KING_VAR(double, g_q159_64f788, 64f788)
KING_VAR(double, g_q159_6533e0, 6533e0)
// [$L_61c0f0] constructor: the grid defaults (cell size 8, the cosines of the two limit angles, 12 and 3000)
extern "C" BYTE* __fastcall Grid61c0f0_Construct(BYTE* s)
{
    float c = (float)x87_cos(g_q159_64f788);
    F(int, s, 24) = 12;
    F(int, s, 28) = 12;
    F(DWORD, s, 0) = 1090519040;
    F(DWORD, s, 4) = 1090519040;
    F(DWORD, s, 16) = 1065749138;
    F(DWORD, s, 20) = 1061752795;
    F(int, s, 32) = 3000;
    F(int, s, 36) = 3000;
    F(float, s, 8) = c;
    F(float, s, 12) = (float)x87_cos(g_q159_6533e0);
    return s;
}

extern "C" int __cdecl atexit(void(__cdecl* fn)(void));
extern "C" void FUN_5e48f0(); KING_ALIAS("_FUN_5e48f0", "_Fw_Nop")
// [$L_61c0e0] the static grid 72c108's (empty) teardown
extern "C" void __cdecl Grid72c108_Destroy(void) { CallThis(FUN_5e48f0, (void*)&g_tgrid72c108b); }
// [$L_61c0d0] registers it at exit
extern "C" int __cdecl Grid72c108_AtExit(void) { return atexit(Grid72c108_Destroy); }
// [$L_61c0b0] the static initializer of 72c108
extern "C" int __cdecl Grid72c108_Init(void)
{
    Grid72c108_Construct();
    return Grid72c108_AtExit();
}
// [$L_61ba00] sets the base vtable 6533a8
extern "C" void __fastcall TGridBase_SetVtbl(BYTE* s) { F(void*, s, 0) = g_tgr6533a8; }

// === gzip's inflate (FUN_62ee00 .. FUN_630020, inflate.c of gzip 1.2.4)

#include <stdlib.h>

extern "C" int __cdecl Gz_FillInbuf(int eof_ok);
extern "C" void __cdecl Gz_FlushWindow();
KING_VAR(unsigned, g_gzInptr, 736684)
KING_VAR(unsigned, g_gzInsize, 736680)
KING_VAR(BYTE, g_gzInbuf, 72e634)
KING_VAR(BYTE, g_gzSlide, 75ae90)                 // the 32 KB window
KING_VAR(unsigned, g_gzOutcnt, 736688)            // also the window position wp
KING_VAR(DWORD, g_gzBb, 77e3f4)                   // the bit buffer
KING_VAR(unsigned, g_gzBk, 77e3f8)                // and its bit count
KING_VAR(unsigned, g_gzHufts, 77e3fc)
KING_VAR(WORD, g_gzMaskBits, 68a6f4)
KING_VAR(unsigned, g_gzBorder, 68a5b0)            // the bit length code order
KING_VAR(WORD, g_gzCplens, 68a5fc)
KING_VAR(WORD, g_gzCplext, 68a63c)
KING_VAR(WORD, g_gzCpdist, 68a67c)
KING_VAR(WORD, g_gzCpdext, 68a6b8)
KING_VAR(int, g_gzLbits, 68a718)
KING_VAR(int, g_gzDbits, 68a71c)
KING_VAR(char, g_gz68a73c, 68a73c)                // " incomplete literal tree\n"
KING_VAR(char, g_gz68a720, 68a720)                // " incomplete distance tree\n"
extern "C" int __cdecl Gz_fprintf(void* f, const char* fmt, ...); KING_ALIAS("_Gz_fprintf", "_fprintf")

struct GzHuft
{
    BYTE e;                                         // extra bits or operation
    BYTE b;                                         // bits in this code or subcode
    WORD pad;
    union
    {
        WORD n;                                     // literal, length base or distance base
        GzHuft* t;                                  // the next table
    } v;
};

#define GZ_WSIZE 0x8000
#define GZ_NEXTBYTE() (g_gzInptr < g_gzInsize ? (unsigned)(&g_gzInbuf)[g_gzInptr++] : (unsigned)(BYTE)Gz_FillInbuf(0))
#define GZ_NEEDBITS(n)                       \
    while (k < (unsigned)(n))                \
    {                                        \
        b |= (DWORD)GZ_NEXTBYTE() << k;      \
        k += 8;                              \
    }
#define GZ_DUMPBITS(n) \
    {                  \
        b >>= (n);     \
        k -= (n);      \
    }
#define GZ_MASK(n) ((&g_gzMaskBits)[n])

static void Gz_FlushOutput(unsigned w)
{
    g_gzOutcnt = w;
    Gz_FlushWindow();
}

extern "C" {

// [FUN_62f2a0] huft_free: the tables linked from t (each block's link sits before it); 0
int __cdecl Gz_HuftFree(GzHuft* t)
{
    GzHuft* p = t;
    while (p)
    {
        GzHuft* q = (--p)->v.t;
        free(p);
        p = q;
    }
    return 0;
}

// [FUN_62ee00] huft_build: decoding tables for the n code lengths b (values below s are literals, the rest
// bases d with extra bits e) into *t, lookup bits in *m; 0, 1 incomplete, 2 bad lengths, 3 out of memory
int __cdecl Gz_HuftBuild(unsigned* b, unsigned n, unsigned s, WORD* d, WORD* e, GzHuft** t, int* m)
{
    unsigned a, c[17], f, i, j, *p, v[288], x[17], *xp, z;
    int g, h, k, l, w, y;
    GzHuft *q, r, *u[16];
    memset(c, 0, sizeof c);
    p = b;
    i = n;
    do
    {
        c[*p]++;
        p++;
    } while (--i);
    if (c[0] == n)
    {
        *t = 0;
        *m = 0;
        return 0;
    }
    l = *m;
    for (j = 1; j <= 16; j++)
        if (c[j])
            break;
    k = j;
    if ((unsigned)l < j)
        l = j;
    for (i = 16; i; i--)
        if (c[i])
            break;
    g = i;
    if ((unsigned)l > i)
        l = i;
    *m = l;
    for (y = 1 << j; j < i; j++, y <<= 1)
        if ((y -= c[j]) < 0)
            return 2;
    if ((y -= c[i]) < 0)
        return 2;
    c[i] += y;
    x[1] = j = 0;
    p = c + 1;
    xp = x + 2;
    while (--i)
        *xp++ = (j += *p++);
    p = b;
    i = 0;
    do
    {
        if ((j = *p++) != 0)
            v[x[j]++] = i;
    } while (++i < n);
    x[0] = i = 0;
    p = v;
    h = -1;
    w = -l;
    u[0] = 0;
    q = 0;
    z = 0;
    for (; k <= g; k++)
    {
        a = c[k];
        while (a--)
        {
            while (k > w + l)
            {
                h++;
                w += l;
                z = (z = g - w) > (unsigned)l ? l : z;
                if ((f = 1 << (j = k - w)) > a + 1)
                {
                    f -= a + 1;
                    xp = c + k;
                    while (++j < z)
                    {
                        if ((f <<= 1) <= *++xp)
                            break;
                        f -= *xp;
                    }
                }
                z = 1 << j;
                if ((q = (GzHuft*)malloc((z + 1) * sizeof(GzHuft))) == 0)
                {
                    if (h)
                        Gz_HuftFree(u[0]);
                    return 3;
                }
                g_gzHufts += z + 1;
                *t = q + 1;
                *(t = &(q->v.t)) = 0;
                u[h] = ++q;
                if (h)
                {
                    x[h] = i;
                    r.b = (BYTE)l;
                    r.e = (BYTE)(16 + j);
                    r.v.t = q;
                    j = i >> (w - l);
                    u[h - 1][j] = r;
                }
            }
            r.b = (BYTE)(k - w);
            if (p >= v + n)
                r.e = 99;
            else if (*p < s)
            {
                r.e = (BYTE)(*p < 256 ? 16 : 15);
                r.v.n = (WORD)*p;
                p++;
            }
            else
            {
                r.e = (BYTE)e[*p - s];
                r.v.n = d[*p++ - s];
            }
            f = 1 << (k - w);
            for (j = i >> w; j < z; j += f)
                q[j] = r;
            for (j = 1 << (k - 1); i & j; j >>= 1)
                i ^= j;
            i ^= j;
            while ((i & ((1 << w) - 1)) != x[h])
            {
                h--;
                w -= l;
            }
        }
    }
    return y != 0 && g != 1;
}

// [FUN_62f2d0] inflate_codes: the literals and matches of a block through the tables tl / td into the window;
// 0 at the end of the block, 1 on a bad code
int __cdecl Gz_InflateCodes(GzHuft* tl, GzHuft* td, int bl, int bd)
{
    unsigned e, n, d, w, ml, md, k;
    GzHuft* t;
    DWORD b;
    b = g_gzBb;
    k = g_gzBk;
    w = g_gzOutcnt;
    ml = GZ_MASK(bl);
    md = GZ_MASK(bd);
    for (;;)
    {
        GZ_NEEDBITS(bl)
        if ((e = (t = tl + ((unsigned)b & ml))->e) > 16)
            do
            {
                if (e == 99)
                    return 1;
                GZ_DUMPBITS(t->b)
                e -= 16;
                GZ_NEEDBITS(e)
            } while ((e = (t = t->v.t + ((unsigned)b & GZ_MASK(e)))->e) > 16);
        GZ_DUMPBITS(t->b)
        if (e == 16)
        {
            (&g_gzSlide)[w++] = (BYTE)t->v.n;
            if (w == GZ_WSIZE)
            {
                Gz_FlushOutput(w);
                w = 0;
            }
        }
        else
        {
            if (e == 15)
                break;
            GZ_NEEDBITS(e)
            n = t->v.n + ((unsigned)b & GZ_MASK(e));
            GZ_DUMPBITS(e)
            GZ_NEEDBITS(bd)
            if ((e = (t = td + ((unsigned)b & md))->e) > 16)
                do
                {
                    if (e == 99)
                        return 1;
                    GZ_DUMPBITS(t->b)
                    e -= 16;
                    GZ_NEEDBITS(e)
                } while ((e = (t = t->v.t + ((unsigned)b & GZ_MASK(e)))->e) > 16);
            GZ_DUMPBITS(t->b)
            GZ_NEEDBITS(e)
            d = w - t->v.n - ((unsigned)b & GZ_MASK(e));
            GZ_DUMPBITS(e)
            do
            {
                n -= (e = (e = GZ_WSIZE - ((d &= GZ_WSIZE - 1) > w ? d : w)) > n ? n : e);
                if (w - d >= e)
                {
                    memcpy(&g_gzSlide + w, &g_gzSlide + d, e);
                    w += e;
                    d += e;
                }
                else
                    do
                    {
                        (&g_gzSlide)[w++] = (&g_gzSlide)[d++];
                    } while (--e);
                if (w == GZ_WSIZE)
                {
                    Gz_FlushOutput(w);
                    w = 0;
                }
            } while (n);
        }
    }
    g_gzOutcnt = w;
    g_gzBb = b;
    g_gzBk = k;
    return 0;
}

// [$L_62f6c0] inflate_stored: a stored block copied to the window; 1 when its length check fails
int __cdecl Gz_InflateStored()
{
    unsigned n, w, k;
    DWORD b;
    b = g_gzBb;
    k = g_gzBk;
    w = g_gzOutcnt;
    n = k & 7;
    GZ_DUMPBITS(n)
    GZ_NEEDBITS(16)
    n = (unsigned)b & 0xffff;
    GZ_DUMPBITS(16)
    GZ_NEEDBITS(16)
    if (n != (unsigned)(~b & 0xffff))
        return 1;
    GZ_DUMPBITS(16)
    while (n--)
    {
        GZ_NEEDBITS(8)
        (&g_gzSlide)[w++] = (BYTE)b;
        if (w == GZ_WSIZE)
        {
            Gz_FlushOutput(w);
            w = 0;
        }
        GZ_DUMPBITS(8)
    }
    g_gzOutcnt = w;
    g_gzBb = b;
    g_gzBk = k;
    return 0;
}

// [$L_62f840] inflate_fixed: a block with the fixed Huffman codes
int __cdecl Gz_InflateFixed()
{
    int i, bl, bd;
    GzHuft *tl, *td;
    unsigned l[288];
    for (i = 0; i < 144; i++)
        l[i] = 8;
    for (; i < 256; i++)
        l[i] = 9;
    for (; i < 280; i++)
        l[i] = 7;
    for (; i < 288; i++)
        l[i] = 8;
    bl = 7;
    if ((i = Gz_HuftBuild(l, 288, 257, &g_gzCplens, &g_gzCplext, &tl, &bl)) != 0)
        return i;
    for (i = 0; i < 30; i++)
        l[i] = 5;
    bd = 5;
    if ((i = Gz_HuftBuild(l, 30, 0, &g_gzCpdist, &g_gzCpdext, &td, &bd)) > 1)
    {
        Gz_HuftFree(tl);
        return i;
    }
    if (Gz_InflateCodes(tl, td, bl, bd))
        return 1;
    Gz_HuftFree(tl);
    Gz_HuftFree(td);
    return 0;
}

// [$L_62f980] inflate_dynamic: a block with its own Huffman codes
int __cdecl Gz_InflateDynamic()
{
    int i, bl, bd;
    unsigned j, l, m, n, nb, nl, nd, k;
    GzHuft *tl, *td;
    unsigned ll[286 + 30];
    DWORD b;
    b = g_gzBb;
    k = g_gzBk;
    GZ_NEEDBITS(5)
    nl = 257 + ((unsigned)b & 0x1f);
    GZ_DUMPBITS(5)
    GZ_NEEDBITS(5)
    nd = 1 + ((unsigned)b & 0x1f);
    GZ_DUMPBITS(5)
    GZ_NEEDBITS(4)
    nb = 4 + ((unsigned)b & 0xf);
    GZ_DUMPBITS(4)
    if (nl > 286 || nd > 30)
        return 1;
    for (j = 0; j < nb; j++)
    {
        GZ_NEEDBITS(3)
        ll[(&g_gzBorder)[j]] = (unsigned)b & 7;
        GZ_DUMPBITS(3)
    }
    for (; j < 19; j++)
        ll[(&g_gzBorder)[j]] = 0;
    bl = 7;
    if ((i = Gz_HuftBuild(ll, 19, 19, 0, 0, &tl, &bl)) != 0)
    {
        if (i == 1)
            Gz_HuftFree(tl);
        return i;
    }
    n = nl + nd;
    m = GZ_MASK(bl);
    i = l = 0;
    while ((unsigned)i < n)
    {
        GZ_NEEDBITS(bl)
        j = (td = tl + ((unsigned)b & m))->b;
        GZ_DUMPBITS(j)
        j = td->v.n;
        if (j < 16)
            ll[i++] = l = j;
        else if (j == 16)
        {
            GZ_NEEDBITS(2)
            j = 3 + ((unsigned)b & 3);
            GZ_DUMPBITS(2)
            if ((unsigned)i + j > n)
                return 1;
            while (j--)
                ll[i++] = l;
        }
        else if (j == 17)
        {
            GZ_NEEDBITS(3)
            j = 3 + ((unsigned)b & 7);
            GZ_DUMPBITS(3)
            if ((unsigned)i + j > n)
                return 1;
            while (j--)
                ll[i++] = 0;
            l = 0;
        }
        else
        {
            GZ_NEEDBITS(7)
            j = 11 + ((unsigned)b & 0x7f);
            GZ_DUMPBITS(7)
            if ((unsigned)i + j > n)
                return 1;
            while (j--)
                ll[i++] = 0;
            l = 0;
        }
    }
    Gz_HuftFree(tl);
    g_gzBb = b;
    g_gzBk = k;
    bl = g_gzLbits;
    if ((i = Gz_HuftBuild(ll, nl, 257, &g_gzCplens, &g_gzCplext, &tl, &bl)) != 0)
    {
        if (i == 1)
        {
            Gz_fprintf(CRT_STREAM(2), &g_gz68a73c);
            Gz_HuftFree(tl);
        }
        return i;
    }
    bd = g_gzDbits;
    if ((i = Gz_HuftBuild(ll + nl, nd, 0, &g_gzCpdist, &g_gzCpdext, &td, &bd)) != 0)
    {
        if (i == 1)
        {
            Gz_fprintf(CRT_STREAM(2), &g_gz68a720);
            Gz_HuftFree(td);
        }
        Gz_HuftFree(tl);
        return i;
    }
    if (Gz_InflateCodes(tl, td, bl, bd))
        return 1;
    Gz_HuftFree(tl);
    Gz_HuftFree(td);
    return 0;
}

// [FUN_62ff30] inflate_block: the next block (*e set on the last one) by its kind
int __cdecl Gz_InflateBlock(int* e)
{
    unsigned t, k;
    DWORD b;
    b = g_gzBb;
    k = g_gzBk;
    GZ_NEEDBITS(1)
    *e = (int)b & 1;
    GZ_DUMPBITS(1)
    GZ_NEEDBITS(2)
    t = (unsigned)b & 3;
    GZ_DUMPBITS(2)
    g_gzBb = b;
    g_gzBk = k;
    if (t == 2)
        return Gz_InflateDynamic();
    if (t == 0)
        return Gz_InflateStored();
    if (t == 1)
        return Gz_InflateFixed();
    return 2;
}

// [FUN_630020] inflate: a whole deflated stream, the unused input bytes given back; 0 or an error
int __cdecl Gz_Inflate()
{
    int e, r;
    unsigned h;
    g_gzOutcnt = 0;
    g_gzBk = 0;
    g_gzBb = 0;
    h = 0;
    do
    {
        g_gzHufts = 0;
        if ((r = Gz_InflateBlock(&e)) != 0)
            return r;
        if (g_gzHufts > h)
            h = g_gzHufts;
    } while (!e);
    while (g_gzBk >= 8)
    {
        g_gzBk -= 8;
        g_gzInptr--;
    }
    Gz_FlushWindow();
    return 0;
}

} // extern "C"

// === gzip's trees.c and bits.c, and longest_match / fill_window of deflate.c (gzip 1.2.4)

extern "C" void __cdecl Gz_FlushOutbuf();
extern "C" int __cdecl Gz_FileRead(char* buf, unsigned size);    // file_read (gzip.cpp)

struct GzCt
{
    WORD fc;                                        // frequency or code
    WORD dl;                                        // father node or length
};
struct GzDesc
{
    GzCt* dyn_tree;
    GzCt* static_tree;
    int* extra_bits;
    int extra_base;
    int elems;
    int max_length;
    int max_code;
};

KING_VAR(GzCt, g_gzDynL, 77d08c)                  // [286 + 286 + 1]
KING_VAR(GzCt, g_gzDynD, 77e2f0)                  // [2 * 30 + 1]
KING_VAR(GzCt, g_gzStaticL, 77cae8)               // [288]
KING_VAR(GzCt, g_gzStaticD, 77cf6c)               // [30]
KING_VAR(GzCt, g_gzBlTree, 77cfec)                // [2 * 19 + 1]
KING_VAR(WORD, g_gzBlCount, 77b504)               // [16]
KING_VAR(int, g_gzHeap, 77d9f8)                   // [573]
KING_VAR(int, g_gzHeapLen, 77b4fc)
KING_VAR(int, g_gzHeapMax, 77b500)
KING_VAR(BYTE, g_gzDepth, 77c8a8)
KING_VAR(BYTE, g_gzLengthCode, 77b528)            // [256]
KING_VAR(BYTE, g_gzDistCode, 77c6a0)              // [512]
KING_VAR(int, g_gzBaseLength, 77c628)             // [29]
KING_VAR(int, g_gzBaseDist, 77d980)               // [30]
KING_VAR(WORD, g_gzDBuf, 76afd0)
KING_VAR(BYTE, g_gzFlagBuf, 77b628)
KING_VAR(unsigned, g_gzLastLit, 77cfe4)
KING_VAR(unsigned, g_gzLastDist, 77cf68)
KING_VAR(unsigned, g_gzLastFlags, 77d088)
KING_VAR(BYTE, g_gzFlags, 77b525)
KING_VAR(BYTE, g_gzFlagBit, 77b524)
KING_VAR(DWORD, g_gzOptLen, 77c8a4)
KING_VAR(DWORD, g_gzStaticLen, 77c8a0)
KING_VAR(DWORD, g_gzCompressedLen, 77c69c)
KING_VAR(DWORD, g_gzInputLen, 77b4f8)
KING_VAR(WORD*, g_gzFileType, 77e2ec)
KING_VAR(int*, g_gzFileMethod, 77cfe8)
KING_VAR(int, g_gzLevel, 6897d8)
KING_VAR(unsigned, g_gzStrstart, 77b4cc)
KING_VAR(long, g_gzBlockStart, 77b4f0)
KING_VAR(int, g_gzExtraLbits, 68a408)             // [29]
KING_VAR(int, g_gzExtraDbits, 68a47c)             // [30]
KING_VAR(BYTE, g_gzBlOrder, 68a59c)               // [19]
KING_VAR(GzDesc, g_gzLDesc, 68a540)
KING_VAR(GzDesc, g_gzDDesc, 68a560)
KING_VAR(GzDesc, g_gzBlDesc, 68a580)
KING_VAR(WORD, g_gzBiBuf, 77e3e4)
KING_VAR(int, g_gzBiValid, 77e3e8)
KING_VAR(BYTE, g_gzOutbuf, 73668c)                // [16384]
KING_VAR(int, g_gzZfile, 77e3ec)
KING_VAR(void*, g_gzReadBuf, 77e3f0)
KING_VAR(unsigned, g_gzMaxChain, 77b4e0)
KING_VAR(unsigned, g_gzPrevLength, 77b4c8)
KING_VAR(unsigned, g_gzGoodMatch, 77b4e8)
KING_VAR(unsigned, g_gzMatchStart, 77b4ec)
KING_VAR(int, g_gzNiceMatch, 77b4dc)
KING_VAR(WORD, g_gzPrev, 73ae90)                  // [32768]
KING_VAR(WORD, g_gzHead, 74ae90)                  // [32768]
KING_VAR(DWORD, g_gzWindowSize, 68a3a0)
KING_VAR(unsigned, g_gzLookahead, 77b4f4)
KING_VAR(int, g_gzEofile, 77b4d8)

#define GZ_OUTBUFSIZ 16384
#define GZ_HEAP_SIZE 573
#define GZ_SMALLER(tree, n, m) \
    ((tree)[n].fc < (tree)[m].fc || ((tree)[n].fc == (tree)[m].fc && (&g_gzDepth)[n] <= (&g_gzDepth)[m]))

static void Gz_PutByte(unsigned c)
{
    (&g_gzOutbuf)[g_gzOutcnt++] = (BYTE)c;
    if (g_gzOutcnt == GZ_OUTBUFSIZ)
        Gz_FlushOutbuf();
}

static void Gz_PutShort(unsigned w)
{
    if (g_gzOutcnt < GZ_OUTBUFSIZ - 2)
    {
        (&g_gzOutbuf)[g_gzOutcnt++] = (BYTE)(w & 0xff);
        (&g_gzOutbuf)[g_gzOutcnt++] = (BYTE)((WORD)w >> 8);
    }
    else
    {
        Gz_PutByte((BYTE)(w & 0xff));
        Gz_PutByte((BYTE)((WORD)w >> 8));
    }
}

extern "C" {

// [FUN_62ebf0] bi_reverse: the low len bits of code reversed
unsigned __cdecl Gz_BiReverse(unsigned code, int len)
{
    unsigned res = 0;
    do
    {
        res |= code & 1;
        code >>= 1, res <<= 1;
    } while (--len > 0);
    return res >> 1;
}

// [FUN_62eb10] send_bits: value's length bits into the bit buffer
void __cdecl Gz_SendBits(int value, int length)
{
    if (g_gzBiValid > 16 - length)
    {
        g_gzBiBuf |= (WORD)(value << g_gzBiValid);
        Gz_PutShort(g_gzBiBuf);
        g_gzBiBuf = (WORD)((WORD)value >> (16 - g_gzBiValid));
        g_gzBiValid += length - 16;
    }
    else
    {
        g_gzBiBuf |= (WORD)(value << g_gzBiValid);
        g_gzBiValid += length;
    }
}

// [FUN_62eae0] bi_init: writing to zipfile through file_read
void __cdecl Gz_BiInit(int zipfile)
{
    g_gzReadBuf = (void*)Gz_FileRead;
    g_gzZfile = zipfile;
    g_gzBiBuf = 0;
    g_gzBiValid = 0;
}

// [FUN_62ec10] bi_windup: the bit buffer flushed to a byte boundary
void __cdecl Gz_BiWindup()
{
    if (g_gzBiValid > 8)
        Gz_PutShort(g_gzBiBuf);
    else if (g_gzBiValid > 0)
        Gz_PutByte(g_gzBiBuf);
    g_gzBiBuf = 0;
    g_gzBiValid = 0;
}

// [FUN_62ece0] copy_block: a stored block, with its length header if asked
void __cdecl Gz_CopyBlock(const char* buf, unsigned len, int header)
{
    Gz_BiWindup();
    if (header)
    {
        Gz_PutShort((WORD)len);
        Gz_PutShort((WORD)~len);
    }
    while (len--)
        Gz_PutByte(*buf++);
}

// [FUN_62ddd0] init_block: a new block's statistics
void __cdecl Gz_InitBlock()
{
    int n;
    for (n = 0; n < 286; n++)
        (&g_gzDynL)[n].fc = 0;
    for (n = 0; n < 30; n++)
        (&g_gzDynD)[n].fc = 0;
    for (n = 0; n < 19; n++)
        (&g_gzBlTree)[n].fc = 0;
    (&g_gzDynL)[256].fc = 1;
    g_gzStaticLen = g_gzOptLen = 0;
    g_gzLastFlags = g_gzLastDist = g_gzLastLit = 0;
    g_gzFlags = 0;
    g_gzFlagBit = 1;
}

// [FUN_62de40] gen_codes: the codes of tree from the bit length counts
void __cdecl Gz_GenCodes(GzCt* tree, int max_code)
{
    WORD next_code[16];
    WORD code = 0;
    for (int bits = 1; bits <= 15; bits++)
        next_code[bits] = code = (WORD)((code + (&g_gzBlCount)[bits - 1]) << 1);
    for (int n = 0; n <= max_code; n++)
    {
        int len = tree[n].dl;
        if (len == 0)
            continue;
        tree[n].fc = (WORD)Gz_BiReverse(next_code[len]++, len);
    }
}

// [FUN_62e1d0] pqdownheap: the heap restored from node k down
void __cdecl Gz_PqDownHeap(GzCt* tree, int k)
{
    int* heap = &g_gzHeap;
    int v = heap[k];
    int j = k << 1;
    while (j <= g_gzHeapLen)
    {
        if (j < g_gzHeapLen && GZ_SMALLER(tree, heap[j + 1], heap[j]))
            j++;
        if (GZ_SMALLER(tree, v, heap[j]))
            break;
        heap[k] = heap[j];
        k = j;
        j <<= 1;
    }
    heap[k] = v;
}

// [FUN_62e270] gen_bitlen: the optimal bit lengths of a tree, limited to max_length
void __cdecl Gz_GenBitlen(GzDesc* desc)
{
    GzCt* tree = desc->dyn_tree;
    int* extra = desc->extra_bits;
    int base = desc->extra_base;
    int max_code = desc->max_code;
    int max_length = desc->max_length;
    GzCt* stree = desc->static_tree;
    int* heap = &g_gzHeap;
    WORD* bl_count = &g_gzBlCount;
    int h, n, m, bits, xbits, overflow = 0;
    WORD f;
    for (bits = 0; bits <= 15; bits++)
        bl_count[bits] = 0;
    tree[heap[g_gzHeapMax]].dl = 0;
    for (h = g_gzHeapMax + 1; h < GZ_HEAP_SIZE; h++)
    {
        n = heap[h];
        bits = tree[tree[n].dl].dl + 1;
        if (bits > max_length)
            bits = max_length, overflow++;
        tree[n].dl = (WORD)bits;
        if (n > max_code)
            continue;
        bl_count[bits]++;
        xbits = 0;
        if (n >= base)
            xbits = extra[n - base];
        f = tree[n].fc;
        g_gzOptLen += (DWORD)f * (bits + xbits);
        if (stree)
            g_gzStaticLen += (DWORD)f * (stree[n].dl + xbits);
    }
    if (overflow == 0)
        return;
    do
    {
        bits = max_length - 1;
        while (bl_count[bits] == 0)
            bits--;
        bl_count[bits]--;
        bl_count[bits + 1] += 2;
        bl_count[max_length]--;
        overflow -= 2;
    } while (overflow > 0);
    for (bits = max_length; bits != 0; bits--)
    {
        n = bl_count[bits];
        while (n != 0)
        {
            m = heap[--h];
            if (m > max_code)
                continue;
            if (tree[m].dl != (unsigned)bits)
            {
                g_gzOptLen += ((long)bits - (long)tree[m].dl) * (long)tree[m].fc;
                tree[m].dl = (WORD)bits;
            }
            n--;
        }
    }
}

// [FUN_62e000] build_tree: a Huffman tree for desc, its lengths and codes
void __cdecl Gz_BuildTree(GzDesc* desc)
{
    GzCt* tree = desc->dyn_tree;
    GzCt* stree = desc->static_tree;
    int elems = desc->elems;
    int* heap = &g_gzHeap;
    BYTE* depth = &g_gzDepth;
    int n, m, max_code = -1, node = elems;
    g_gzHeapLen = 0, g_gzHeapMax = GZ_HEAP_SIZE;
    for (n = 0; n < elems; n++)
    {
        if (tree[n].fc != 0)
        {
            heap[++g_gzHeapLen] = max_code = n;
            depth[n] = 0;
        }
        else
            tree[n].dl = 0;
    }
    while (g_gzHeapLen < 2)
    {
        int nw = heap[++g_gzHeapLen] = (max_code < 2 ? ++max_code : 0);
        tree[nw].fc = 1;
        depth[nw] = 0;
        g_gzOptLen--;
        if (stree)
            g_gzStaticLen -= stree[nw].dl;
    }
    desc->max_code = max_code;
    for (n = g_gzHeapLen / 2; n >= 1; n--)
        Gz_PqDownHeap(tree, n);
    do
    {
        n = heap[1];
        heap[1] = heap[g_gzHeapLen--];
        Gz_PqDownHeap(tree, 1);
        m = heap[1];
        heap[--g_gzHeapMax] = n;
        heap[--g_gzHeapMax] = m;
        tree[node].fc = (WORD)(tree[n].fc + tree[m].fc);
        depth[node] = (BYTE)((depth[n] >= depth[m] ? depth[n] : depth[m]) + 1);
        tree[n].dl = tree[m].dl = (WORD)node;
        heap[1] = node++;
        Gz_PqDownHeap(tree, 1);
    } while (g_gzHeapLen >= 2);
    heap[--g_gzHeapMax] = heap[1];
    Gz_GenBitlen(desc);
    Gz_GenCodes(tree, max_code);
}

// [FUN_62e4d0] scan_tree: the run lengths of tree's code lengths counted into bl_tree
void __cdecl Gz_ScanTree(GzCt* tree, int max_code)
{
    GzCt* bl = &g_gzBlTree;
    int n, prevlen = -1, curlen, nextlen = tree[0].dl, count = 0, max_count = 7, min_count = 4;
    if (nextlen == 0)
        max_count = 138, min_count = 3;
    tree[max_code + 1].dl = (WORD)0xffff;
    for (n = 0; n <= max_code; n++)
    {
        curlen = nextlen;
        nextlen = tree[n + 1].dl;
        if (++count < max_count && curlen == nextlen)
            continue;
        else if (count < min_count)
            bl[curlen].fc += (WORD)count;
        else if (curlen != 0)
        {
            if (curlen != prevlen)
                bl[curlen].fc++;
            bl[16].fc++;
        }
        else if (count <= 10)
            bl[17].fc++;
        else
            bl[18].fc++;
        count = 0;
        prevlen = curlen;
        if (nextlen == 0)
            max_count = 138, min_count = 3;
        else if (curlen == nextlen)
            max_count = 6, min_count = 3;
        else
            max_count = 7, min_count = 4;
    }
}

static void Gz_SendCode(int c, const GzCt* tree)
{
    Gz_SendBits(tree[c].fc, tree[c].dl);
}

// [FUN_62e640] send_tree: tree's code lengths sent in their run length form
void __cdecl Gz_SendTree(GzCt* tree, int max_code)
{
    GzCt* bl = &g_gzBlTree;
    int n, prevlen = -1, curlen, nextlen = tree[0].dl, count = 0, max_count = 7, min_count = 4;
    if (nextlen == 0)
        max_count = 138, min_count = 3;
    for (n = 0; n <= max_code; n++)
    {
        curlen = nextlen;
        nextlen = tree[n + 1].dl;
        if (++count < max_count && curlen == nextlen)
            continue;
        else if (count < min_count)
        {
            do
            {
                Gz_SendCode(curlen, bl);
            } while (--count != 0);
        }
        else if (curlen != 0)
        {
            if (curlen != prevlen)
            {
                Gz_SendCode(curlen, bl);
                count--;
            }
            Gz_SendCode(16, bl);
            Gz_SendBits(count - 3, 2);
        }
        else if (count <= 10)
        {
            Gz_SendCode(17, bl);
            Gz_SendBits(count - 3, 3);
        }
        else
        {
            Gz_SendCode(18, bl);
            Gz_SendBits(count - 11, 7);
        }
        count = 0;
        prevlen = curlen;
        if (nextlen == 0)
            max_count = 138, min_count = 3;
        else if (curlen == nextlen)
            max_count = 6, min_count = 3;
        else
            max_count = 7, min_count = 4;
    }
}

// [FUN_62e470] build_bl_tree: the bit length tree; the last of its codes to send
int __cdecl Gz_BuildBlTree()
{
    int max_blindex;
    Gz_ScanTree(&g_gzDynL, g_gzLDesc.max_code);
    Gz_ScanTree(&g_gzDynD, g_gzDDesc.max_code);
    Gz_BuildTree(&g_gzBlDesc);
    for (max_blindex = 18; max_blindex >= 3; max_blindex--)
        if ((&g_gzBlTree)[(&g_gzBlOrder)[max_blindex]].dl != 0)
            break;
    g_gzOptLen += 3 * (max_blindex + 1) + 5 + 5 + 4;
    return max_blindex;
}

// [FUN_62e5c0] send_all_trees: the dynamic trees' header
void __cdecl Gz_SendAllTrees(int lcodes, int dcodes, int blcodes)
{
    Gz_SendBits(lcodes - 257, 5);
    Gz_SendBits(dcodes - 1, 5);
    Gz_SendBits(blcodes - 4, 4);
    for (int rank = 0; rank < blcodes; rank++)
        Gz_SendBits((&g_gzBlTree)[(&g_gzBlOrder)[rank]].dl, 3);
    Gz_SendTree(&g_gzDynL, lcodes - 1);
    Gz_SendTree(&g_gzDynD, dcodes - 1);
}

// [FUN_62e910] compress_block: the block's literals and matches through the trees
void __cdecl Gz_CompressBlock(GzCt* ltree, GzCt* dtree)
{
    unsigned dist, lx = 0, dx = 0, fx = 0, code;
    int lc, extra;
    BYTE flag = 0;
    if (g_gzLastLit != 0)
        do
        {
            if ((lx & 7) == 0)
                flag = (&g_gzFlagBuf)[fx++];
            lc = (&g_gzInbuf)[lx++];
            if ((flag & 1) == 0)
                Gz_SendCode(lc, ltree);
            else
            {
                code = (&g_gzLengthCode)[lc];
                Gz_SendCode(code + 256 + 1, ltree);
                extra = (&g_gzExtraLbits)[code];
                if (extra != 0)
                {
                    lc -= (&g_gzBaseLength)[code];
                    Gz_SendBits(lc, extra);
                }
                dist = (&g_gzDBuf)[dx++];
                code = dist < 256 ? (&g_gzDistCode)[dist] : (&g_gzDistCode)[256 + (dist >> 7)];
                Gz_SendCode(code, dtree);
                extra = (&g_gzExtraDbits)[code];
                if (extra != 0)
                {
                    dist -= (&g_gzBaseDist)[code];
                    Gz_SendBits(dist, extra);
                }
            }
            flag >>= 1;
        } while (lx < g_gzLastLit);
    Gz_SendCode(256, ltree);
}

// [FUN_62ea70] set_file_type: binary or ascii by the literal counts
void __cdecl Gz_SetFileType()
{
    int n = 0;
    unsigned ascii_freq = 0, bin_freq = 0;
    while (n < 7)
        bin_freq += (&g_gzDynL)[n++].fc;
    while (n < 128)
        ascii_freq += (&g_gzDynL)[n++].fc;
    while (n < 256)
        bin_freq += (&g_gzDynL)[n++].fc;
    *g_gzFileType = bin_freq > (ascii_freq >> 2) ? 0 : 1;
}

// [FUN_62deb0] flush_block: the block written stored, with the fixed or with its own trees, whichever is
// shortest; the compressed length so far
DWORD __cdecl Gz_FlushBlock(const char* buf, DWORD stored_len, int eof)
{
    DWORD opt_lenb, static_lenb;
    (&g_gzFlagBuf)[g_gzLastFlags] = g_gzFlags;
    if (*g_gzFileType == (WORD)0xffff)
        Gz_SetFileType();
    Gz_BuildTree(&g_gzLDesc);
    Gz_BuildTree(&g_gzDDesc);
    int max_blindex = Gz_BuildBlTree();
    opt_lenb = (g_gzOptLen + 3 + 7) >> 3;
    static_lenb = (g_gzStaticLen + 3 + 7) >> 3;
    g_gzInputLen += stored_len;
    if (static_lenb <= opt_lenb)
        opt_lenb = static_lenb;
    if (stored_len + 4 <= opt_lenb && buf != 0)
    {
        Gz_SendBits((0 << 1) + eof, 3);
        g_gzCompressedLen = (g_gzCompressedLen + 3 + 7) & ~7L;
        g_gzCompressedLen += (stored_len + 4) << 3;
        Gz_CopyBlock(buf, (unsigned)stored_len, 1);
    }
    else if (static_lenb == opt_lenb)
    {
        Gz_SendBits((1 << 1) + eof, 3);
        Gz_CompressBlock(&g_gzStaticL, &g_gzStaticD);
        g_gzCompressedLen += 3 + g_gzStaticLen;
    }
    else
    {
        Gz_SendBits((2 << 1) + eof, 3);
        Gz_SendAllTrees(g_gzLDesc.max_code + 1, g_gzDDesc.max_code + 1, max_blindex + 1);
        Gz_CompressBlock(&g_gzDynL, &g_gzDynD);
        g_gzCompressedLen += 3 + g_gzOptLen;
    }
    Gz_InitBlock();
    if (eof)
    {
        Gz_BiWindup();
        g_gzCompressedLen += 7;
    }
    return g_gzCompressedLen >> 3;
}

// [FUN_62e7b0] ct_tally: a literal (dist 0) or a match recorded; whether the block should be flushed now
int __cdecl Gz_CtTally(int dist, int lc)
{
    (&g_gzInbuf)[g_gzLastLit++] = (BYTE)lc;
    if (dist == 0)
        (&g_gzDynL)[lc].fc++;
    else
    {
        dist--;
        (&g_gzDynL)[(&g_gzLengthCode)[lc] + 256 + 1].fc++;
        (&g_gzDynD)[dist < 256 ? (&g_gzDistCode)[dist] : (&g_gzDistCode)[256 + (dist >> 7)]].fc++;
        (&g_gzDBuf)[g_gzLastDist++] = (WORD)dist;
        g_gzFlags |= g_gzFlagBit;
    }
    g_gzFlagBit <<= 1;
    if ((g_gzLastLit & 7) == 0)
    {
        (&g_gzFlagBuf)[g_gzLastFlags++] = g_gzFlags;
        g_gzFlags = 0, g_gzFlagBit = 1;
    }
    if (g_gzLevel > 2 && (g_gzLastLit & 0xfff) == 0)
    {
        DWORD out_length = (DWORD)g_gzLastLit * 8L;
        DWORD in_length = (DWORD)g_gzStrstart - g_gzBlockStart;
        for (int dcode = 0; dcode < 30; dcode++)
            out_length += (DWORD)(&g_gzDynD)[dcode].fc * (5L + (&g_gzExtraDbits)[dcode]);
        out_length >>= 3;
        if (g_gzLastDist < g_gzLastLit / 2 && out_length < in_length / 2)
            return 1;
    }
    return g_gzLastLit == 0x8000 - 1 || g_gzLastDist == 0x8000;
}

// [FUN_62dba0] ct_init: the static trees and code tables set up once; attr gets the file type
void __cdecl Gz_CtInit(WORD* attr, int* methodp)
{
    int n, bits, length, code, dist;
    g_gzFileType = attr;
    g_gzFileMethod = methodp;
    g_gzCompressedLen = g_gzInputLen = 0L;
    if ((&g_gzStaticD)[0].dl != 0)
        return;
    length = 0;
    for (code = 0; code < 28; code++)
    {
        (&g_gzBaseLength)[code] = length;
        for (n = 0; n < (1 << (&g_gzExtraLbits)[code]); n++)
            (&g_gzLengthCode)[length++] = (BYTE)code;
    }
    (&g_gzLengthCode)[length - 1] = (BYTE)code;
    dist = 0;
    for (code = 0; code < 16; code++)
    {
        (&g_gzBaseDist)[code] = dist;
        for (n = 0; n < (1 << (&g_gzExtraDbits)[code]); n++)
            (&g_gzDistCode)[dist++] = (BYTE)code;
    }
    dist >>= 7;
    for (; code < 30; code++)
    {
        (&g_gzBaseDist)[code] = dist << 7;
        for (n = 0; n < (1 << ((&g_gzExtraDbits)[code] - 7)); n++)
            (&g_gzDistCode)[256 + dist++] = (BYTE)code;
    }
    for (bits = 0; bits <= 15; bits++)
        (&g_gzBlCount)[bits] = 0;
    GzCt* sl = &g_gzStaticL;
    n = 0;
    while (n <= 143)
        sl[n++].dl = 8, (&g_gzBlCount)[8]++;
    while (n <= 255)
        sl[n++].dl = 9, (&g_gzBlCount)[9]++;
    while (n <= 279)
        sl[n++].dl = 7, (&g_gzBlCount)[7]++;
    while (n <= 287)
        sl[n++].dl = 8, (&g_gzBlCount)[8]++;
    Gz_GenCodes(sl, 286 + 1);
    for (n = 0; n < 30; n++)
    {
        (&g_gzStaticD)[n].dl = 5;
        (&g_gzStaticD)[n].fc = (WORD)Gz_BiReverse(n, 5);
    }
    Gz_InitBlock();
}

// [FUN_62d400] longest_match: the longest match at strstart along the hash chain from cur_match (its start in
// match_start)
int __cdecl Gz_LongestMatch(unsigned cur_match)
{
    BYTE* window = &g_gzSlide;
    unsigned chain_length = g_gzMaxChain;
    BYTE* scan = window + g_gzStrstart;
    BYTE* match;
    int len;
    int best_len = g_gzPrevLength;
    unsigned limit = g_gzStrstart > 32506 ? g_gzStrstart - 32506 : 0;
    BYTE* strend = window + g_gzStrstart + 258;
    BYTE scan_end1 = scan[best_len - 1];
    BYTE scan_end = scan[best_len];
    if (g_gzPrevLength >= g_gzGoodMatch)
        chain_length >>= 2;
    do
    {
        match = window + cur_match;
        if (match[best_len] != scan_end || match[best_len - 1] != scan_end1 || *match != *scan || *++match != scan[1])
            continue;
        scan += 2, match++;
        do
        {
        } while (*++scan == *++match && *++scan == *++match && *++scan == *++match && *++scan == *++match
                 && *++scan == *++match && *++scan == *++match && *++scan == *++match && *++scan == *++match
                 && scan < strend);
        len = 258 - (int)(strend - scan);
        scan = strend - 258;
        if (len > best_len)
        {
            g_gzMatchStart = cur_match;
            best_len = len;
            if (len >= g_gzNiceMatch)
                break;
            scan_end1 = scan[best_len - 1];
            scan_end = scan[best_len];
        }
    } while ((cur_match = (&g_gzPrev)[cur_match & 0x7fff]) > limit && --chain_length != 0);
    return best_len;
}

// [FUN_62d550] fill_window: more input read into the window, sliding it by 32 KB when needed
void __cdecl Gz_FillWindow()
{
    unsigned n, m;
    unsigned more = (unsigned)(g_gzWindowSize - (DWORD)g_gzLookahead - (DWORD)g_gzStrstart);
    BYTE* window = &g_gzSlide;
    if (more == (unsigned)-1)
        more--;
    else if (g_gzStrstart >= 0x8000 + 32506)
    {
        memcpy(window, window + 0x8000, 0x8000);
        g_gzMatchStart -= 0x8000;
        g_gzStrstart -= 0x8000;
        g_gzBlockStart -= 0x8000L;
        for (n = 0; n < 0x8000; n++)
        {
            m = (&g_gzHead)[n];
            (&g_gzHead)[n] = (WORD)(m >= 0x8000 ? m - 0x8000 : 0);
        }
        for (n = 0; n < 0x8000; n++)
        {
            m = (&g_gzPrev)[n];
            (&g_gzPrev)[n] = (WORD)(m >= 0x8000 ? m - 0x8000 : 0);
        }
        more += 0x8000;
    }
    if (!g_gzEofile)
    {
        n = ((unsigned(__cdecl*)(char*, unsigned))g_gzReadBuf)((char*)window + g_gzStrstart + g_gzLookahead, more);
        if (n == 0 || n == (unsigned)-1)
            g_gzEofile = 1;
        else
            g_gzLookahead += n;
    }
}

} // extern "C"
