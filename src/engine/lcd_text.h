// Optional double-resolution display atlas. Metrics and software masks come
// from the original font. Only the hardware blit's source rectangle changes.
#pragma once
#include "panel_text.h"

extern "C" long __cdecl ftell(FILE* file);

namespace lcd_text {
constexpr int DoubleAtlas = 1 << 8;

constexpr int QuadAtlas = 1 << 9;

inline FILE* OpenSizedAtlas(const char* name,int density,int width,int height)
{
    if (!name || !panel_text::EnhancedFontsEnabled()) return nullptr;
    const char* names[] = {"menu","menublk","large","matrix","matrix1","matrix2","icon"};
    for (const char* base : names) {
        char expected[32], path[48];
        sprintf(expected,"%s.fon",base);
        if (_stricmp(expected,name)) continue;
        sprintf(path,"%s-%d.tga",base,density);
        FILE* file;
        if (!_stricmp(base,"icon")) {
            char shared[64];
            sprintf(shared,"lcd/%s",path);
            file=fopen(shared,"rb");
        } else file=panel_text::OpenFontAtlas(path);
        if (!file) return nullptr;
        BYTE h[18];
        if (fread(h,1,18,file)==18 && (h[17]&0xd0)==0 &&
            h[12]+256*h[13]==width*density && h[14]+256*h[15]==height*density) {
            bool indexed=h[1]==1 && h[2]==1 && h[16]==8 && h[7]==24;
            bool direct=h[1]==0 && h[2]==2 && h[16]==16;
            long bytes=18L+h[0]+(indexed ? 3L*(h[5]+256*h[6]) : 0L)
                      +long(width*density)*(height*density)*(h[16]/8);
            if ((indexed || direct) && !fseek(file,0,2) && ftell(file)>=bytes &&
                !fseek(file,0,0)) return file;
        }
        fclose(file);
        return nullptr;
    }
    return nullptr;
}

inline FILE* OpenAtlas(const char* name, int width, int height)
{
    const char* path = nullptr;
    if (!name) return nullptr;
    if (!_stricmp(name, "matrix.fon")) path = "lcd/matrix.tga";
    else if (!_stricmp(name, "matrix1.fon")) path = "lcd/matrix1.tga";
    else if (!_stricmp(name, "matrix2.fon")) path = "lcd/matrix2.tga";
    else if (!_stricmp(name, "icon.fon")) path = "lcd/icon.tga";
    if (!path || !panel_text::EnhancedFontsEnabled()) return nullptr;

    FILE* file = !_stricmp(name,"icon.fon") ? fopen(path,"rb") : panel_text::OpenFontAtlas(path+4);
    if (!file) return nullptr;
    BYTE header[18] = {};
    // The generator emits uncompressed top-down game colour words, with no ID or palette.
    bool valid = fread(header, 1, 18, file) == 18 && !header[0] && !header[1] &&
        header[2] == 2 && header[16] == 16 && header[17] == 0x20 &&
        header[12] + 256 * header[13] == 2 * width &&
        header[14] + 256 * header[15] == 2 * height;
    if (valid && !fseek(file, 0, 2) && ftell(file) == 18L + 8L * width * height &&
        !fseek(file, 0, 0))
        return file;
    fclose(file);
    return nullptr;
}
} // namespace lcd_text
