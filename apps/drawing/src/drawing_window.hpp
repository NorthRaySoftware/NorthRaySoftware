// NorthRay Drawing (0.1): the window. Tools down the left, the canvas in the middle, colour, brush and layers on the
// right. Map mode adds map brushes, labels along a line, compass roses, scale bars and the pins of a place's map in
// Writing Studio's bible. The pictures themselves are made by libs/drawcore; this draws them and takes the input:
// mouse, touch (one finger draws, two pan and zoom) and pens with pressure, through Windows' pointer messages.
#pragma once

#include "cjui/window.hpp"
#include "draw/draw.hpp"
#include "studio/library.hpp"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nrd {

constexpr ULONG_PTR kOpenMessage = 0x3144524E;   // "NRD1": a second launch's command line

class DrawingWindow : public cjui::AppWindow {
public:
    // command: a .nrdraw or picture file, or --library "<folder>" with --artwork <id> or --map <entry id>.
    bool create(HINSTANCE inst, int show, const std::wstring& command = {});
    void openFromCommand(const std::wstring& command);

protected:
    void drawFrame(float W, float H) override;
    bool onKeyDown(WPARAM vk, bool ctrl, bool shift) override;
    bool onMouseDown(float x, float y) override;
    void onMouseMove(float x, float y, bool leftDown) override;
    bool onMouseUp(float x, float y) override;
    bool onRightClick(float x, float y) override;
    bool onWheel(float x, float y, float deltaLines) override;
    bool ownZoomAt(float x, float y) override { return canvas_.contains(x, y); }
    void onTimer(UINT_PTR id) override;
    void onSystemThemeChanged() override;
    LRESULT onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) override;

private:
    // ---- the drawing
    draw::Document doc_;
    draw::History hist_;
    draw::Timelapse timelapse_;
    std::vector<draw::VectorCache> caches_;
    int cur_ = 0;                    // the layer being drawn on
    bool onMask_ = false;            // drawing on its mask
    std::wstring path_;              // its .nrdraw file, if saved to one
    bool unsaved_ = false;
    void setDocument(draw::Document d, const std::wstring& path);
    void remember(const std::string& what);   // before a change: undo, and the drawing has changed
    void changed(const draw::IRect& area, bool shapes = false);   // after one: redraw that much
    void undo();
    void redo();
    draw::Layer* layer();
    bool canPaint(bool quiet = false);

    // ---- what's shown
    std::vector<std::uint8_t> view_;   // the composite, straight RGBA, the drawing's size
    draw::IRect dirty_;
    bool bitmapMade_ = false;
    int bitmapW_ = 0, bitmapH_ = 0;
    void refreshView();
    cjui::Rect canvas_{};
    float scale_ = 1, offX_ = 0, offY_ = 0;   // screen = canvas + off + doc * scale
    bool fitted_ = false;
    void fitView();
    void zoomAt(float sx, float sy, float factor);
    float toDocX(float sx) const { return (sx - canvas_.x - offX_) / scale_; }
    float toDocY(float sy) const { return (sy - canvas_.y - offY_) / scale_; }
    float toScrX(float dx) const { return canvas_.x + offX_ + dx * scale_; }
    float toScrY(float dy) const { return canvas_.y + offY_ + dy * scale_; }
    // The selection's edge, drawn over the canvas (remade when the selection changes).
    std::vector<std::uint8_t> selEdge_;
    draw::IRect selBox_;
    bool selChanged_ = true;
    void makeSelectionEdge();

    // ---- tools
    enum class Tool { Brush, Eraser, Fill, Picker, Select, Move, Shape, Text, Compass, ScaleBar, Pin };
    Tool tool_ = Tool::Brush;
    std::map<draw::Brush::Kind, draw::Brush> brushes_;
    draw::Brush::Kind paintKind_ = draw::Brush::Kind::Pen, mapKind_ = draw::Brush::Kind::Coast;
    draw::Brush::Kind activeKind() const;
    draw::Brush& brush();
    draw::Rgba colour_{24, 28, 40, 255};
    std::vector<draw::Rgba> recent_;
    float hue_ = 220, sat_ = 0.4f, val_ = 0.16f;   // the colour as hue, saturation, value
    void setColour(draw::Rgba c, bool keepHsv = false);
    void useColour();   // it goes to the front of the recent ones
    enum class SelShape { Rect, Ellipse, Lasso } selShape_ = SelShape::Rect;
    enum class ShapeKind { Line, Rect, Ellipse } shapeKind_ = ShapeKind::Line;
    bool shapeFill_ = false;
    float shapeWidth_ = 4;
    int fillTolerance_ = 32;
    bool fillAll_ = true;            // fill by what's shown, not only the layer
    // Labels
    std::vector<std::pair<std::wstring, std::string>> fonts_;   // name, file
    int font_ = 0;
    float labelSize_ = 36;
    bool labelHalo_ = true;
    void findFonts();
    std::string fontFile() const;

    // ---- input
    struct Input { float x = 0, y = 0, pressure = 1; bool eraser = false; };
    std::unique_ptr<draw::Stroke> stroke_;
    bool down_ = false, panning_ = false, spaceHeld_ = false;
    float downSX_ = 0, downSY_ = 0, lastSX_ = 0, lastSY_ = 0;
    draw::Pt downDoc_, lastDoc_;
    std::vector<draw::Pt> lasso_;    // the lasso's or a label's path, in the drawing
    int movedX_ = 0, movedY_ = 0;
    int dragShape_ = -1;             // a shape being moved (Move on a shapes layer)
    int selShapeIndex_ = -1;         // the shape chosen with Move
    UINT_PTR airTimer_ = 0;
    void press(const Input& in, bool shift, bool alt);
    void drag(const Input& in);
    void release(const Input& in);
    void cancelStroke();
    // Touch: fingers down by pointer id; two at once pan and zoom.
    std::map<UINT32, std::pair<float, float>> touches_;
    float pinchDist_ = 0, pinchCX_ = 0, pinchCY_ = 0;
    bool pointerInput(UINT msg, WPARAM wp);

    // ---- map mode and Writing Studio's library
    std::unique_ptr<studio::Library> lib_;
    std::string libFolder_;
    std::string studioLibraryFolder() const;
    bool ensureLibrary(const std::string& folder = {});
    struct Pin { std::string entry; std::wstring name; float x = 0, y = 0; };   // x, y: 0..1 across the map
    std::vector<Pin> pins_;
    int dragPin_ = -1;
    void loadPins();
    void addPin(float docX, float docY);
    void openArtwork(const std::string& id);
    void openMap(const std::string& entryId);
    void openPiece(const std::string& key);   // a picture on a world map in Writing Studio ("scope,map,piece")
    void chooseFromLibrary(bool maps);
    void saveToLibrary();

    // ---- bible palettes (0.2): the palettes of the pages this drawing is linked to, shared with Writing Studio
    std::vector<std::string> linkedPages() const;   // the pages, then the map's place
    void drawBiblePalettes(float x, float& y, float w);
    void linkPage(const std::string& id = {});
    void pageMenu(const std::string& id);
    void setPagePalette(const std::string& id, const std::vector<studio::Entry::Swatch>& p);

    // ---- files
    void newDrawing();
    void openFile();
    void openPath(const std::wstring& path);
    bool save(bool as);
    void exportMenu(float x, float y);
    void exportPng();
    void exportGif();
    void importPicture();
    bool confirmDiscard();
    void canvasSize();

    // ---- layers
    void layerMenu(int index, float x, float y);

    // ---- drawing the window
    void drawTop(const cjui::Rect& r);
    void drawRail(const cjui::Rect& r);
    void drawCanvas(const cjui::Rect& r);
    void drawPanel(const cjui::Rect& r);
    void drawColour(float x, float& y, float w);
    void drawToolOptions(float x, float& y, float w);
    void drawLayers(float x, float& y, float w);
    float panelScroll_ = 0, panelContent_ = 0;
    cjui::Rect panel_{};
    float chip(const std::string& id, float x, float y, const std::wstring& label, bool on, std::function<void()> act, const std::wstring& tip = {});
    void applyTheme();
};

}  // namespace nrd
