// NorthRay Glyph (0.1): the window. Symbol sets down the side, the chosen symbol on a canvas in the middle with the
// select, pen and shape tools, and its details and previews on the right. Every change is saved into the shared symbols
// folder at once, so Writing Studio and Capture pick it up without an import.
#pragma once

#include "cjui/window.hpp"
#include "glyph/glyph.hpp"

#include <cmath>
#include <string>
#include <vector>

namespace nrg {

class GlyphWindow : public cjui::AppWindow {
public:
    bool create(HINSTANCE inst, int show);

protected:
    void drawFrame(float W, float H) override;
    bool onKeyDown(WPARAM vk, bool ctrl, bool shift) override;
    bool onMouseDown(float x, float y) override;
    void onMouseMove(float x, float y, bool leftDown) override;
    bool onMouseUp(float x, float y) override;
    bool onWheel(float x, float y, float deltaLines) override;
    void onTimer(UINT_PTR id) override;
    void onSystemThemeChanged() override;
    bool ownZoomAt(float x, float y) override;

private:
    enum class Tool { Select, Pen, Rect, Ellipse, Polygon, Star };
    struct PointRef { int contour = -1, point = -1; bool valid() const { return contour >= 0 && point >= 0; } };

    // ---- the library (the shared symbols folder)
    std::string folder_;
    std::vector<glyph::Set> sets_;
    int cur_ = -1, sel_ = -1;
    std::vector<std::string> savedNames_;   // each set's name as last published (a renamed set's old files go)
    void loadSets();
    void newSet();
    void renameSet();
    void deleteSet();
    void importSet();
    glyph::Set* set();
    glyph::Glyph* current();

    // ---- editing
    std::vector<glyph::Set> undo_, redo_;
    void remember();              // before a change: an undo step
    void changed();               // after one: saved and shared a moment later
    void undo();
    void redo();
    void newSymbol();
    void duplicateSymbol();
    void deleteSymbol();
    void renameSymbol();
    void changeCharacter();
    void fitWidth();
    void flip(bool horizontal);

    // ---- the canvas
    Tool tool_ = Tool::Pen;
    bool hole_ = false;           // the next shape cuts a hole
    bool snap_ = true;            // to the grid (10 units)
    float view_ = 1.0f;           // the canvas's own zoom
    float panX_ = 0, panY_ = 0;
    cjui::Rect canvas_{};
    float scale_ = 1, originX_ = 0, originY_ = 0;   // font units to DIPs: x = originX + u * scale, y = originY - v * scale
    PointRef selPoint_;
    bool dragging_ = false, dragPushed_ = false, panning_ = false;
    float downX_ = 0, downY_ = 0, lastX_ = 0, lastY_ = 0;
    DWORD lastClick_ = 0;
    glyph::Contour pen_;          // the outline being drawn with the pen
    bool shaping_ = false;
    double shapeX0_ = 0, shapeY0_ = 0, shapeX1_ = 0, shapeY1_ = 0;
    void layoutCanvas();
    float toX(double u) const { return originX_ + (float)u * scale_; }
    float toY(double v) const { return originY_ - (float)v * scale_; }
    double toU(float x) const { return (x - originX_) / scale_; }
    double toV(float y) const { return (originY_ - y) / scale_; }
    double snapped(double v) const { return snap_ ? std::round(v / 10) * 10 : std::round(v); }
    PointRef pointAt(float x, float y) const;
    glyph::Contour shapeContour() const;
    void finishPen();
    void addContour(glyph::Contour c);

    // ---- drawing
    void drawTop(const cjui::Rect& r);
    void drawSide(const cjui::Rect& r);
    void drawCanvas(const cjui::Rect& r);
    void drawDetails(const cjui::Rect& r);
    void drawGlyph(const glyph::Glyph& g, const glyph::Set& s, const cjui::Rect& box, cjui::Color c);
    float sideScroll_ = 0, sideContent_ = 0;
    std::wstring status_;         // "Saved: in Writing Studio and Capture"

    // ---- export
    void exportSvg();
    void exportFont();
    void applyTheme();
    void useOwnFonts();
};

}  // namespace nrg
