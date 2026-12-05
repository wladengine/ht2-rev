#pragma once

// The F4 and workshop control trees keep their stock coordinates. Only the paint pass
// and dispatch to that window convert between artwork and display pixels.
namespace company_panel {
struct Layout {
    int height, textHeight, origin, viewportTop, fieldWidth;
    bool scaleControlText;
    int size(int v) const { return MulDiv(v,height,768); }
    int x(int v) const { return fieldWidth + size(v-fieldWidth); }
    int y(int v) const { return size(v-origin-216)-viewportTop; }
};
extern const Layout* drawing;
class Paint {
    Layout layout;
public:
    Paint(BYTE* window,BYTE* surface,int origin,bool enhanced,bool anchorRight=false,bool scaleControlText=false);
    Paint(BYTE* window,BYTE* surface,bool centeredDialog, int referenceInset=0,bool scaleControlText=false);
    ~Paint();
};
void MapMouse(CWindow* window,InputEvent& event);
}
