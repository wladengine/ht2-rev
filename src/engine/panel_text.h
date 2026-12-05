#pragma once

namespace panel_text {
constexpr DWORD moneyColor = 0xffe5a8;
bool EnhancedFontsEnabled();
bool DrawMenuText(BYTE* surface,int x,int baseline,int width,BYTE* font,const char* text,BYTE color,int rowHeight);
int DashboardHeight(int playfieldHeight);
int InstrumentLayoutHeight(int playfieldHeight);
int DashboardLayoutHeight(int playfieldHeight);
FILE* OpenFontAtlas(const char* basename);
// The table artwork supplies the space available for each field.
bool Draw(BYTE* surface, int x, int baseline, int width, const char* text, DWORD rgb, bool rightAligned = false);
bool DrawField(BYTE*,int x,int baseline,int width,const char*,DWORD ink,int height,bool right);
bool DrawScaledField(BYTE*,int x,int baseline,int width,const char*,DWORD ink,int height,int referenceWidth);
bool DrawRowLabel(BYTE*,int x,int top,int width,int rowHeight,const char*,DWORD ink,int glyphHeight,int fitWidth=0);
bool DrawTall(BYTE* surface, int x, int baseline, int width, const char* text, DWORD rgb, int height);
void Release();
bool DrawCell(BYTE*, int, int, int, int, const char*, DWORD);
bool DrawCell(BYTE*, int, int, int, int, const char*, DWORD, int glyphHeight);
bool DrawCompanyValue(BYTE*,int x,int baseline,int width,const char*,DWORD,bool right=false);
int DrawCompanyControls(BYTE* owner, BYTE* nameList, BYTE* surface, bool center);
}
