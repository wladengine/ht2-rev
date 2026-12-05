// The table artwork has fixed column widths. Sample a grayscale glyph at the
// displayed width, then blend its coverage over the actual panel background.
#define NOMINMAX
#include "king.h"
#include <d3d.h>
#undef small
#include <algorithm>
#include <vector>
#include "panel_text.h"
#include "company_panel.h"

extern "C" int __cdecl Video_BitDepth();
extern "C" size_t __cdecl fread(void*, size_t, size_t, FILE*);
KING_VAR(IDirect3DDevice7*, panelDevice, 720908)
KING_VAR(BYTE*, displayView, 69684c)

namespace company_panel {
const Layout* drawing;
static Layout input;
static CWindow* inputWindow;

Paint::Paint(BYTE* window,BYTE* surface,int origin,bool enhanced,bool anchorRight,bool scaleControlText)
{
    BYTE* root=*(BYTE**)(surface+96);
    layout.height=*(WORD*)((root ? root : surface)+2);
    layout.textHeight=layout.height;
    layout.fieldWidth=anchorRight ? *(WORD*)surface : 0;
    layout.origin=origin;
    layout.scaleControlText=scaleControlText;
    layout.viewportTop=root ? *(int*)(surface+104) : 0;
    input=layout;
    inputWindow=enhanced ? (CWindow*)window : nullptr;
    drawing=enhanced ? &layout : nullptr;
}
// Centered dialogs use the stock control coordinates. The radio picker uses a
// child surface below the dashboard, so its reference origin includes that inset.
Paint::Paint(BYTE* window,BYTE* surface,bool centeredDialog,int referenceInset,bool scaleControlText)
    : Paint(window,surface,(int(*(WORD*)(surface+2))+referenceInset-768)/2-216-referenceInset,centeredDialog,false,scaleControlText)
{
    layout.fieldWidth=*(WORD*)surface/2;
    if (centeredDialog && referenceInset==50) {
        layout.height=panel_text::InstrumentLayoutHeight(layout.textHeight);
        layout.viewportTop-=(layout.textHeight-layout.height)/2;
    }
    input=layout;
}
Paint::~Paint() { drawing=nullptr; }

void MapMouse(CWindow* window,InputEvent& ev)
{
    if (window!=inputWindow || !window) return;
    ev.x=(short)(input.fieldWidth+MulDiv(ev.x-input.fieldWidth,768,input.height));
    ev.y=(short)(MulDiv(ev.y+input.viewportTop,768,input.height)+input.origin+216);
}
}

namespace panel_text {
static FILE* OpenAtlas(const char* basename,bool fallback)
{
    static const char* families[] = {"", "Classic", "JetBrains", "Terminus", "Iosevka"};
    unsigned family = g_pApp && g_pApp->m_iniFile ? GetPrivateProfileIntA("ENV","PanelTypeface",3,g_pApp->m_iniFile) : 0;
    char path[80];
    if (family && family < sizeof families/sizeof families[0]) {
        sprintf(path,"lcd/%s/%s",families[family],basename);
        if (FILE* f = fopen(path,"rb")) return f;
        if (!fallback) return nullptr;
    }
    sprintf(path,"lcd/%s",basename);
    return fopen(path,"rb");
}

FILE* OpenFontAtlas(const char* basename) { return OpenAtlas(basename,true); }

namespace {
constexpr int side = 256, cell = 16;
BYTE advances[256], mask[side*side];
bool attempted, loaded;
BYTE inkTop[256], inkEnd[256];

bool triedHigh=false;
std::vector<BYTE> highMask;

struct SizeAtlas {
    bool attempted = false;
    std::vector<BYTE> coverage;
    BYTE top[256]{}, end[256]{};
};
SizeAtlas sizes[65];

const BYTE* ExactCoverage(int height)
{
    if (height < 8 || height > 64) return nullptr;
    SizeAtlas& atlas = sizes[height];
    if (!atlas.attempted) {
        atlas.attempted = true;
        char name[32], magic[8];
        BYTE metrics[256];
        sprintf(name, "panel-%d.alpha", height);
        if (FILE* f = OpenAtlas(name,false)) {
            if (fread(magic,1,8,f)==8 && !memcmp(magic,"HT2SIZE1",8) &&
                fread(metrics,1,256,f)==256 && !memcmp(metrics,advances,256)) {
                atlas.coverage.resize(256*height*height);
                if (fread(atlas.coverage.data(),1,atlas.coverage.size(),f)!=atlas.coverage.size())
                    atlas.coverage.clear();
                else for (int c=0;c<256;++c) {
                    atlas.top[c]=height;
                    const int columns=(advances[c]*height+8)/16;
                    for (int row=0;row<height;++row) {
                        const BYTE* line=atlas.coverage.data()+((c/16*height+row)*16+c%16)*height;
                        if (std::any_of(line,line+columns,[](BYTE alpha){return alpha>=64;})) {
                            atlas.top[c]=std::min<int>(atlas.top[c],row);
                            atlas.end[c]=row+1;
                        }
                    }
                }
            }
            fclose(f);
        }
    }
    return atlas.coverage.empty() ? nullptr : atlas.coverage.data();
}

void LoadHighCoverage()
{
    triedHigh=true;
    FILE* file=OpenAtlas("panel4.alpha",false);
    if (!file) return;
    char magic[8];
    BYTE metrics[256];
    if (fread(magic,1,8,file)==8 && !memcmp(magic,"HT2PAN4X",8) &&
        fread(metrics,1,sizeof(metrics),file)==sizeof(metrics) && !memcmp(metrics,advances,sizeof(metrics))) {
        highMask.resize(4*side*4*side);
        if (fread(highMask.data(),1,highMask.size(),file)!=highMask.size()) highMask.clear();
    }
    fclose(file);
}

bool Load()
{
    FILE* file = OpenFontAtlas("panel.alpha");
    if (!file) return false;
    char magic[8];
    bool valid = fread(magic, 1, 8, file) == 8 && !memcmp(magic, "HT2PANEL", 8) &&
        fread(advances, 1, sizeof advances, file) == sizeof advances &&
        fread(mask, 1, sizeof mask, file) == sizeof mask;
    fclose(file);
    for (BYTE advance : advances)
        if (advance > cell) return false;
    if (valid) {
        for (int c=0; c<256; ++c) {
            inkTop[c]=cell; inkEnd[c]=0;
            for (int y=0; y<cell; ++y)
                for (int x=0; x<advances[c]; ++x)
                    if (mask[(c/16*cell+y)*side+c%16*cell+x] >= 64) {
                        inkTop[c]=std::min<int>(inkTop[c],y);
                        inkEnd[c]=y+1;
                    }
        }
    }
    return valid;
}

struct Pixel { float x, y, z, rhw; DWORD color, specular; float u, v; };
std::vector<Pixel> pixels;

void AppendGlyph(BYTE code, int x, int top, int width, int visibleWidth, DWORD rgb, int height, bool high, const BYTE* exact)
{
    const int density=high ? 4 : 1;
    const int rows=exact ? height : cell*density, stride=16*rows;
    const int natural=exact ? std::max(1,(advances[code]*height+8)/16) : advances[code]*density;
    const BYTE* glyph=(exact ? exact : high ? highMask.data() : mask)+(code/16)*rows*stride+(code%16)*rows;
    for (int col = 0; col < visibleWidth; ++col) {
        // Sample at the centre of the output pixel, in 8.8 source coordinates.
        int u = std::max(0, ((2*col+1)*natural*128)/width - 128);
        int left = u >> 8, right = std::min(natural-1, left+1), fraction = u & 255;
        for (int row = 0; row < height; ++row) {
            int v = height == rows ? row*256 : std::max(0, ((2*row+1)*rows*128)/height-128);
            const BYTE* line = glyph + (v >> 8)*stride;
            DWORD alpha = (line[left]*(256-fraction) + line[right]*fraction + 128) >> 8;
            if (v & 255) {
                const BYTE* next = glyph + std::min(rows-1,(v >> 8)+1)*stride;
                DWORD below = (next[left]*(256-fraction) + next[right]*fraction + 128) >> 8;
                alpha = (alpha*(256-(v & 255)) + below*(v & 255) + 128) >> 8;
            }
            if (alpha)
                pixels.push_back({(float)(x+col), (float)(top+row), 0.0001f, 1.f,
                                  rgb | (alpha << 24), 0xff000000, 0.f, 0.f});
        }
    }
}
}

int InstrumentLayoutHeight(int height)
{
    if ((height!=1080 && height!=1440 && height!=2160) || !g_pApp || !g_pApp->m_iniFile) return height;
    static int family=-1;
    if (family<0) {
        family=0;
        if (EnhancedFontsEnabled() && GetPrivateProfileIntA("ENV","FontSizedInstruments",0,g_pApp->m_iniFile))
            family=GetPrivateProfileIntA("ENV","PanelTypeface",3,g_pApp->m_iniFile);
    }
    if (family!=1 && family!=3) return height;
    // The original LCD text cell was 12 px tall on a 768 px playfield.
    int ppem=height==1080 ? 16 : height==2160 ? 32 : family==1 ? 18 : 20;
    return ppem*(768/12);
}

int DashboardLayoutHeight(int playfieldHeight)
{
    // At QHD the unchanged speed and time digits need the 20 px layout
    // even when the adjoining Classic letters use the 18 px strike.
    int layout=InstrumentLayoutHeight(playfieldHeight);
    return playfieldHeight==1440 ? (std::max)(layout,20*64) : layout;
}

int DashboardHeight(int playfieldHeight)
{
    constexpr int referenceHeight = 768;
    constexpr int referenceDashboardHeight = 50;
    if (playfieldHeight <= referenceHeight)
        return referenceDashboardHeight;
    return (std::max)(referenceDashboardHeight, MulDiv(referenceDashboardHeight, DashboardLayoutHeight(playfieldHeight), referenceHeight));
}

bool EnhancedFontsEnabled()
{
    return g_pApp && g_pApp->m_iniFile &&
           GetPrivateProfileIntA("ENV", "EnhancedFonts", 0, g_pApp->m_iniFile) == 1;
}

extern "C" void ReleasePanelArt();
void Release()
{
    ReleasePanelArt();
    company_panel::inputWindow=nullptr;
    attempted = loaded = triedHigh = false;
    for (auto& atlas : sizes) atlas = SizeAtlas{};
    std::vector<BYTE>().swap(highMask);
    std::vector<Pixel>().swap(pixels);
}

// The front-end lists are rendered into an indexed software surface. Use
// the selected face within the legacy advances and the existing row pitch.
bool DrawMenuText(BYTE* surface, int x, int baseline, int width, BYTE* font,
                  const char* text, BYTE color, int rowHeight)
{
    if (!font || !text || *(int*)(surface+116) || *(WORD*)(surface+4)!=1 || Video_BitDepth()!=1)
        return false;
    const unsigned flags=*(DWORD*)font;
    const unsigned sheet=flags>>16;
    if (!(flags & 1) || sheet<1 || sheet>6) return false;
    int line = *(int*)(font+20);
    int height = std::min(16,rowHeight-1);
    if (height<line || height<8) return false;
    if (!attempted) { attempted=true; loaded=EnhancedFontsEnabled() && Load(); }
    const BYTE* atlas=loaded ? ExactCoverage(height) : nullptr;
    if (!atlas) return false;
    for (const BYTE* p=(const BYTE*)text; *p; ++p)
        if (!advances[*p]) return false;
    BYTE* bits=*(BYTE**)(surface+24+4*(*(int*)(surface+16)));
    int top=baseline-line+1-(height-line)/2;
    if (!bits || top<0 || top+height>*(WORD*)(surface+2) || x<0) return false;
    const int pitch=*(WORD*)(surface+6);
    for (const BYTE* p=(const BYTE*)text; *p; ++p) {
        const int advance=(*(BYTE**)(font+12))[*p], pre=(*(BYTE**)(font+16))[*p];
        if (advance>=width) break;
        int step=advance-pre;
        const BYTE* glyph=atlas+((*p/16)*height*16+*p%16)*height;
        int natural=(advances[*p]*height+8)/16;
        int left=natural, right=0;
        for (int y=0;y<height;++y)
            for (int col=0;col<natural;++col)
                if (glyph[y*16*height+col]>=112) {
                    left=std::min(left,col);
                    right=std::max(right,col+1);
                }
        int inkWidth=right-left;
        int span=std::min(step-1,inkWidth);
        if (span>0) {
            int origin=x+(step-1-span)/2;
            if (origin+span>*(WORD*)surface) break;
            for (int y=0;y<height;++y) {
                BYTE* row=bits+(top+y)*pitch+origin;
                const BYTE* source=glyph+y*16*height+left;
                int strongest=0, best=0;
                bool painted=false;
                for (int col=0;col<span;++col) {
                    const int begin=col*inkWidth, end=begin+inkWidth;
                    int sum=0;
                    for (int sx=begin/span;sx*span<end;++sx) {
                        int overlap=std::min(end,(sx+1)*span)-std::max(begin,sx*span);
                        sum+=source[sx]*overlap;
                    }
                    if (sum>strongest) { strongest=sum; best=col; }
                    if (sum>=112*inkWidth) { row[col]=color; painted=true; }
                }
                // The indexed surface has no intermediate coverage. Keep the
                // centre stroke of narrow i/l/1 when it straddles two columns.
                if (!painted && strongest && std::any_of(source,source+inkWidth,
                                                         [](BYTE a){ return a>=112; }))
                    row[best]=color;
            }
        }
        x+=step;
        width-=step;
    }
    return true;
}

static bool DrawSized(BYTE* surface, int x, int baseline, int width, const char* text, DWORD rgb, bool rightAligned, int height, int boxHeight=0,bool field=false,int referenceWidth=0)
{
    auto* s = (CSurface*)surface;
    // The driving view is a child surface below the 50-pixel dashboard.
    CSurface* screen = displayView ? *(CSurface**)(displayView+12) : nullptr;
    if (!s || !text || !screen || (!field && !boxHeight && (screen->width < 1600 || screen->height < 1200)) || *(int*)(surface+116) != 1 ||
        !panelDevice || width <= 0) return false;
    if (!attempted) { attempted = true; loaded = EnhancedFontsEnabled() && Load(); }
    if (!loaded) return false;
    const BYTE* exact=ExactCoverage(height);
    const BYTE* tops=exact ? sizes[height].top : inkTop;
    const BYTE* ends=exact ? sizes[height].end : inkEnd;
    int length = 0, first=exact ? height : cell, end=0;
    for (const BYTE* p = (const BYTE*)text; *p; ++p) {
        if (!advances[*p]) return false;
        length += advances[*p];
        first=std::min<int>(first,tops[*p]); end=std::max<int>(end,ends[*p]);
        if ((!boxHeight || referenceWidth) && 7*length > 10*(referenceWidth ? referenceWidth : width)) return false;
    }
    if (!length) return true;
    int extent = std::min(width, (length*height+cell/2)/cell);
    if (rightAligned) x -= extent;
    // Leave room below Д and other descenders above the next row divider.
    int top = baseline - height - 1;
    if (boxHeight) {
        if (!field) x += (width-extent)/2;
        if (!exact) {
            first=(first*height+cell/2)/cell;
            end=(end*height+cell/2)/cell;
        }
        top = baseline + (boxHeight-end+first)/2-first;
    }
    if (x < 0 || top < 0 || x+extent > s->width || top+height > s->height) return false;
    Rect r;
    s->GetRect(&r);
    bool high=!exact && height>cell;
    if (high && !triedHigh) LoadHighCoverage();
    pixels.clear();
    const bool fitted=extent < (length*height+cell/2)/cell;
    int pen = 0, from = 0;
    for (const BYTE* p = (const BYTE*)text; *p; ++p) {
        pen += advances[*p];
        int to = (pen*extent + length/2)/length;
        int glyphWidth = to-from;
        if (exact && screen->height>=1080) {
            // Keep the original pen and field extent. Use a single sampling
            // width per glyph, independent of the preceding characters.
            glyphWidth = fitted ? advances[*p]*extent/length : (advances[*p]*height+cell/2)/cell;
        }
        if (*p != ' ') AppendGlyph(*p, r.left+x+from, r.top+top, glyphWidth, std::min(glyphWidth,extent-from), rgb, height, high && !highMask.empty(),exact);
        from = to;
    }
    if (pixels.empty()) return true;
    auto* d = panelDevice;
    if (FAILED(d->BeginScene())) return false;
    // Same untextured UI pass and postconditions as Window_DrawLine.
    d->SetTexture(0, nullptr);
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_DISABLE);
    d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    d->SetRenderState(D3DRENDERSTATE_ALPHABLENDENABLE, TRUE);
    HRESULT hr = d->DrawPrimitive(D3DPT_POINTLIST, D3DFVF_TLVERTEX, pixels.data(),
                                  (DWORD)pixels.size(), 0);
    d->SetRenderState(D3DRENDERSTATE_ALPHABLENDENABLE, FALSE);
    d->EndScene();
    return SUCCEEDED(hr);
}
bool Draw(BYTE* surface, int x, int baseline, int width, const char* text, DWORD rgb, bool rightAligned)
{
    return DrawSized(surface,x,baseline,width,text,rgb,rightAligned,cell);
}

bool DrawCompanyValue(BYTE* surface,int x,int baseline,int width,const char* text,DWORD ink,bool right)
{
    if (const auto* f=company_panel::drawing)
        return DrawSized(surface,f->x(x),f->y(baseline),f->size(width),text,ink,right,f->size(cell),0,true,width);
    return Draw(surface,x,baseline,width,text,ink,right);
}

bool DrawCell(BYTE* surface, int left, int top, int width, int height, const char* text, DWORD rgb)
{
    if (const auto* f=company_panel::drawing)
        return DrawSized(surface,f->x(left),f->y(top),f->size(width),text,rgb,false,
                         f->size(cell),f->size(height));
    return DrawSized(surface,left,top,width,text,rgb,false,cell,height);
}

bool DrawCell(BYTE* surface, int x, int top, int width, int height, const char* text, DWORD rgb, int glyphHeight)
{
    return DrawSized(surface,x,top,width,text,rgb,false,glyphHeight,height);
}

bool DrawField(BYTE* surface,int x,int baseline,int width,const char* text,DWORD ink,int height,bool right)
{
    return DrawSized(surface,x,baseline,width,text,ink,right,height,0,true);
}

// The length guard is measured in atlas pixels before the card transform.
bool DrawScaledField(BYTE* surface,int x,int baseline,int width,const char* text,DWORD ink,int height,int referenceWidth)
{
    return DrawSized(surface,x,baseline,width,text,ink,false,height,0,true,referenceWidth);
}

bool DrawRowLabel(BYTE* surface,int x,int top,int width,int rowHeight,const char* text,DWORD ink,int glyphHeight,int fitWidth)
{
    return DrawSized(surface,x,top,width,text,ink,false,glyphHeight,rowHeight,true,fitWidth);
}

bool DrawTall(BYTE* surface, int x, int baseline, int width, const char* text, DWORD rgb, int height)
{
    return height >= cell && height <= 3*cell &&
           DrawSized(surface,x,baseline,width,text,rgb,false,height);
}
}
