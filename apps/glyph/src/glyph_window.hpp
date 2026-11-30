// NorthRay Glyph (0.2): the window. Symbol sets down the side (with a search), the chosen symbol on a canvas in the
// middle with the select, pen, line and shape tools, joining and cutting shapes, symmetry, a traced scan as a guide, and
// its details on the right: what it's called and said aloud as, how it looks at real size, and the print check. Every
// change is saved into the shared symbols folder at once, so Writing Studio and Capture pick it up without an import.
#pragma once

#include "cjui/window.hpp"
#include "glyph/glyph.hpp"
#include "glyph/tools.hpp"

#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace nrg {

class GlyphWindow : public cjui::AppWindow {
public:
    bool create(HINSTANCE inst, int show, const std::wstring& args = {});
    void openFromCommand(const std::wstring& args);   // --edit <font> <code>, --new <font>, --back <window> (0.3)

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
    LRESULT onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) override;
    void onDestroy() override;

private:
    enum class Tool { Select, Pen, Line, Rect, Ellipse, Polygon, Star };
    struct PointRef {
        int contour = -1, point = -1;
        bool line = false;   // a point of one of the open lines (contour is then the line's index)
        bool valid() const { return contour >= 0 && point >= 0; }
    };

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
    void selectSymbol(int set, int index);
    glyph::Set* set();
    std::uint32_t freeCode() const;   // a private character no set uses (0.2: sets no longer share them)
    std::wstring clashOf(const glyph::Glyph& g) const;   // another set using the same character
    glyph::Glyph* current();

    // ---- editing
    std::vector<glyph::Set> undo_, redo_;
    void remember();              // before a change: an undo step
    void changed();               // after one: saved and shared a moment later, and checked again
    void undo();
    void redo();
    void newSymbol(glyph::Kind kind);
    void chooseTemplate(bool atCursor);
    void duplicateSymbol();
    void deleteSymbol();
    void renameSymbol();
    void describeSymbol();
    void tagSymbol();
    void changeCharacter();
    void fitWidth();
    void flip(bool horizontal);
    void clearSelection();

    // ---- shapes: selecting, moving, joining
    std::vector<int> selShapes_;  // whole outlines picked with the Select tool (in the order picked)
    int selLine_ = -1;            // an open line picked
    std::vector<int> selLines_;   // more lines, picked with a box (0.4)
    bool movingShapes_ = false;
    // 0.4: picking with a box dragged on the canvas, and scaling what's picked by the handles round it.
    bool boxing_ = false;
    std::vector<int> boxKeepShapes_, boxKeepLines_;   // what was picked before (Shift adds to it)
    int scaleHandle_ = -1;        // the handle being dragged (0..7 round from the top left), or -1
    glyph::Glyph scaleFrom_;      // the symbol as it was when the drag started
    glyph::Bounds scaleBox_;
    bool altUsed_ = false;        // Alt held for the drag: its release mustn't open the window menu
    glyph::Part picked() const;   // the outlines and lines picked
    bool hasPicked() const { return !selShapes_.empty() || selLine_ >= 0 || !selLines_.empty(); }
    std::vector<cjui::Rect> handleRects() const;   // the eight handles, on screen (none when nothing is picked)
    int handleAt(float x, float y) const;
    void selectAll();
    void scalePicked();           // Scale…: by a percentage typed
    int shapeAt(float x, float y) const;
    int lineAt(float x, float y) const;
    void combineSelected(glyph::Combine op);
    void outlineLines(bool all);
    void deleteSelectedShapes();

    // ---- lines
    double lineWidth_ = 40;
    bool lineRound_ = true;
    glyph::Line lineDraft_;       // the line being drawn
    void finishLine(bool closed);

    // ---- symmetry
    bool draggingCentre_ = false;
    void setMirror(int m);
    void setRadial(int n);
    void centreSymmetry();
    void finishSymmetry();

    // ---- importing: SVG, and a traced scan kept as a guide
    struct Trace {
        bool active = false;
        glyph::Gray gray;
        glyph::TraceOptions opt;
        std::vector<glyph::Contour> result;
        int points = 0;
    } trace_;
    std::string guidesFolder() const;
    void importSvgFile();
    void traceScan();
    void retraceGuide();
    bool startTrace(const std::string& bytes, const std::string& extension, bool keepPlacement);
    void runTrace();
    void applyTrace(bool replace);
    void cancelTrace();

    // ---- the print check (worked out a moment after each change)
    std::vector<glyph::PrintIssue> issues_;
    glyph::Glyph checked_;
    double checkedAt_ = -1, checkedMin_ = -1;
    double checkSize_ = 0;        // 0: the symbol's kind's usual smallest size
    double minLine_ = 0.25;       // the thinnest line that prints, in points
    double checkSizeOf(const glyph::Glyph& g) const { return checkSize_ > 0 ? checkSize_ : glyph::printSizeOf(g.kind); }
    void runCheck();
    std::wstring settingsPath() const;
    void loadSettings();
    void saveSettings();

    // ---- Writing Studio (0.3): where symbols are used, books keeping their copy, a change waiting for an answer,
    // editing for Writing Studio and going back with Done, and a set's world
    glyph::Usage usage_;
    std::string usageStamp_;
    HWND back_ = nullptr;         // Writing Studio, when it opened Glyph on a symbol (Done goes back to it)
    struct Held {
        bool active = false;
        std::string font, setName, glyphName;
        std::uint32_t code = 0;
        struct Book { std::string id, title; bool published = false, keep = false; };
        std::vector<Book> books;
    } held_;
    std::set<std::string> asked_;   // "font|code": asked once each, this session
    void loadUsage(bool force = false);
    void saveNow();
    void finishHeld();            // the books' answer given: requests sent, then the change saved and shared
    void done();                  // Done: saved, and back to Writing Studio
    void chooseWorld();
    void maybeHold();             // after a change: a symbol books use waits for the answer
    float drawUsage(float x, float y, float w, const glyph::Glyph& g, const glyph::Set& s);
    float drawHeld(const cjui::Rect& r);   // the question over the canvas; returns its height

    // ---- searching every set
    std::wstring search_;
    bool searchFocused_ = false;
    bool matches(const glyph::Set& s, const glyph::Glyph& g) const;

    // ---- the canvas
    Tool tool_ = Tool::Pen;
    bool hole_ = false;           // the next shape cuts a hole
    bool snap_ = true;            // to the grid (10 units)
    float view_ = 1.0f;           // the canvas's own zoom
    float panX_ = 0, panY_ = 0;
    cjui::Rect canvas_{};
    float toolbarH_ = 76;
    float scale_ = 1, originX_ = 0, originY_ = 0;   // font units to DIPs: x = originX + u * scale, y = originY - v * scale
    PointRef selPoint_;
    bool dragging_ = false, dragPushed_ = false, panning_ = false;
    float downX_ = 0, downY_ = 0, lastX_ = 0, lastY_ = 0;
    double moveU_ = 0, moveV_ = 0;   // where a move of shapes started, in font units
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
    void drawSearch(const cjui::Rect& r);
    void drawCanvas(const cjui::Rect& r);
    void drawDetails(const cjui::Rect& r);
    float drawTraceDetails(float x, float y, float w);
    float drawPreviews(float x, float y, float w, const glyph::Glyph& g, const glyph::Set& s);
    float drawCheck(float x, float y, float w, const glyph::Glyph& g);
    void drawGlyph(const glyph::Glyph& g, const glyph::Set& s, const cjui::Rect& box, cjui::Color c);
    // The symbol with its em `em` DIPs tall, its baseline at `baseline` and its left at `x`; returns its width.
    float drawGlyphAt(const glyph::Glyph& g, const glyph::Set& s, float x, float baseline, float em, cjui::Color c);
    void drawContours(const std::vector<glyph::Contour>& cs, cjui::Color c, bool fill, float width = 1.0f);
    void dashedRect(const cjui::Rect& r, cjui::Color c, float width = 1.0f);
    float chip(const std::string& id, float x, float y, const std::wstring& label, bool on, std::function<void()> act, const std::wstring& tip = {});
    float sideScroll_ = 0, sideContent_ = 0;
    float detailsScroll_ = 0, detailsContent_ = 0;
    cjui::Rect details_{};
    int hoverIssue_ = -1;
    std::wstring status_;         // "Saved: in Writing Studio and Capture"

    // ---- export
    void exportSvg();
    void exportPng();
    void exportFont();
    void exportAll(bool png);
    void importMenu(float x, float y);
    void exportMenu(float x, float y);
    void applyTheme();
    void useOwnFonts();
};

}  // namespace nrg
