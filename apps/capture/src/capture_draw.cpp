// NorthRay Capture's window: drawing on the stream (0.30).
//
// Draw (in Controls, or a hotkey) turns the preview into a page to draw on: the pen, a highlighter,
// an arrow or a box, in six colours and four sizes. What's drawn is the top layer of what goes out
// (core/ink, video/ink_source), so viewers and recordings see it. It stays when drawing is turned
// off, until Clear, or each stroke fades a few seconds after it's drawn. Ctrl+Z takes back the last
// stroke; Esc stops drawing.
#include "capture_window.hpp"

#include "log.hpp"

#include <algorithm>
#include <iterator>

namespace ncap {

using cjui::Align;
using cjui::Color;
using cjui::Font;
using cjui::Rect;
using cjui::widen;

namespace {
double inkNow() { return (double)GetTickCount64() / 1000.0; }   // the same clock as video/ink_source
const int kFades[] = {0, 3, 5, 10};
}  // namespace

void CaptureWindow::inkChanged() {
    if (!inkSource_) inkSource_ = std::make_shared<video::InkSource>();
    ink_.fadeSeconds = settings_.drawFade;
    inkSource_->setBoard(ink_, scenes_.canvasWidth, scenes_.canvasHeight);
    pushSnapshot();
    invalidate();
}

void CaptureWindow::inkTick() {
    if (ink_.prune(inkNow())) inkChanged();
}

void CaptureWindow::addInkItem(video::Items& items) const {
    if (!inkSource_ || ink_.empty()) return;
    video::DrawItem d;
    d.id = "#ink";
    d.source = inkSource_;
    d.transform.width = (float)scenes_.canvasWidth;
    d.transform.height = (float)scenes_.canvasHeight;
    items.push_back(std::move(d));
}

void CaptureWindow::setDrawMode(bool on) {
    if (drawMode_ == on) return;
    drawMode_ = on;
    if (!on && ink_.drawing()) {
        ink_.end(inkNow());
        inkChanged();
    }
    if (on) {
        gradeFor_.clear();
        borderFor_.clear();
        flash(L"Draw on the preview: viewers see it. Ctrl+Z takes back a stroke; Esc when you're done.", 5);
    } else if (!ink_.empty()) {
        flash(L"What you drew stays on stream until you clear it.", 4);
    }
    log::info(on ? "Drawing on the stream: on" : "Drawing on the stream: off");
    pushSnapshot();
    invalidate();
}

void CaptureWindow::clearDrawing() {
    if (ink_.empty()) return;
    ink_.clear();
    inkChanged();
}

bool CaptureWindow::drawMouseDown(float x, float y) {
    if (!previewLive_ || !previewInner_.contains(x, y)) return false;
    const Vec2 p = toCanvas(x, y);
    const auto& pal = ink::palette();
    const ink::Rgba c = pal[(std::size_t)std::clamp(settings_.drawColour, 0, (int)pal.size() - 1)].c;
    const float size = ink::kSizes[std::clamp(settings_.drawSize, 0, (int)std::size(ink::kSizes) - 1)] * (float)scenes_.canvasHeight / 1080.0f;
    const ink::Tool tool = ink::toolFromKey(settings_.drawTool);
    ink_.begin(tool, c, tool == ink::Tool::Highlighter ? size * 2.5f : size, {p.x, p.y});
    inkChanged();
    return true;
}

bool CaptureWindow::drawMouseMove(float x, float y, bool leftDown) {
    const bool over = previewLive_ && previewInner_.contains(x, y);
    if (over) SetCursor(LoadCursorW(nullptr, IDC_CROSS));
    if (!ink_.drawing()) return over;
    if (!leftDown) {   // the button came up somewhere we didn't hear about
        ink_.end(inkNow());
        inkChanged();
        return true;
    }
    const Vec2 p = toCanvas(x, y);
    const auto before = ink_.serial();
    ink_.extend({p.x, p.y});
    if (ink_.serial() != before) inkChanged();
    return true;
}

bool CaptureWindow::drawMouseUp() {
    if (!ink_.drawing()) return false;
    ink_.end(inkNow());
    inkChanged();
    return true;
}

float CaptureWindow::drawDrawControls(float x, float y, float w, float bottom) {
    if (y + 34 > bottom) return y;
    {
        const Rect r{x, y, w, 34};
        accessible("ctl:draw", L"Draw on the stream", cjui::AccRole::CheckBox, drawMode_ ? 1 : 0);
        addHit("ctl:draw", r, [this] { setDrawMode(!drawMode_); });
        tooltip("ctl:draw", withHotkey(drawMode_ ? L"Stop drawing (what you drew stays until you clear it)."
                                                 : L"Draw over the preview with the mouse or a pen: viewers and recordings see it.",
                                       hotkeys::Action::ToggleDraw));
        const float hv = hoverAmount("ctl:draw");
        gfx_.fillRounded(r, 8, drawMode_ ? pal_.ribbon.withAlpha(0.18f + 0.08f * hv) : pal_.ink.withAlpha((pal_.dark ? 0.07f : 0.05f) + 0.05f * hv));
        gfx_.strokeRounded(r, 8, drawMode_ ? pal_.ribbon : pal_.rule.mix(pal_.ink, 0.3f * hv), 1);
        gfx_.text(drawMode_ ? L"Drawing" : L"Draw on the stream", {r.x + 12, r.y, r.w - 24, r.h}, Font::Body, pal_.ink,
                  {Align::Left, false, true, true});
        if (w > 240) gfx_.text(drawMode_ ? L"Esc to stop" : ink_.empty() ? L"" : L"On stream", {r.x, r.y, r.w - 12, r.h}, Font::Small, pal_.inkFaint,
                               {Align::Right, false, false, true});
        if (focused("ctl:draw")) focusRing(r);
        y += 40;
    }
    if (!ink_.empty() && y + 30 <= bottom) {   // a way to take it off stream without drawing again
        button("ctl:drawclear", {x, y, w, 30}, L"Clear the drawing", [this] { clearDrawing(); });
        tooltip("ctl:drawclear", withHotkey(L"Takes everything drawn off the stream.", hotkeys::Action::ClearDrawing));
        y += 36;
    }
    return y;
}

float CaptureWindow::drawToolbarHeight(float w) const { return w >= 1080 ? 40.0f : 76.0f; }

// Under the preview while drawing: the tools, the colours, the size, fading, Undo, Clear and Done.
void CaptureWindow::drawToolbar(const Rect& r) {
    const bool oneRow = r.h < 50;
    float x = r.x, y = r.y;
    // The tools.
    std::vector<std::wstring> tools;
    for (int t = 0; t < ink::kTools; ++t) tools.push_back(widen(ink::toolLabel((ink::Tool)t)));
    float tw = 0;
    for (auto& t : tools) tw += std::max(gfx_.measureWidth(t, Font::Small), gfx_.measureWidth(t, Font::SmallStrong)) + 28;
    chips("draw:tool", x, y, tw + 4, tools, (int)ink::toolFromKey(settings_.drawTool), [this](int k) {
        if (k < 0) return;
        settings_.drawTool = ink::toolKey((ink::Tool)k);
        settings_.save(settingsPath_);
    });
    x += tw + 16;
    // The colours.
    const auto& pal = ink::palette();
    for (std::size_t i = 0; i < pal.size(); ++i) {
        const Rect d{x, y, 28, 28};
        const std::string id = "draw:colour:" + std::to_string(i);
        const bool on = (int)i == settings_.drawColour;
        accessible(id, widen(pal[i].name), cjui::AccRole::Radio, on ? 1 : 0);
        addHit(id, d, [this, i] {
            settings_.drawColour = (int)i;
            settings_.save(settingsPath_);
        });
        const Color c{pal[i].c.r / 255.0f, pal[i].c.g / 255.0f, pal[i].c.b / 255.0f, 1.0f};
        const float rad = on ? 10.0f : 8.0f + hoverAmount(id);
        gfx_.circle(d.x + 14, d.y + 14, rad, c, true);
        gfx_.circle(d.x + 14, d.y + 14, rad, cjui::hexColor("#8A94AA"), false);
        if (on) gfx_.circle(d.x + 14, d.y + 14, 13, cjui::hexColor("#FFFFFF"), false, 1.5f);
        if (focused(id)) focusRing(d);
        x += 30;
    }
    x += 12;
    if (!oneRow) {
        x = r.x;
        y += 36;
    }
    // The size.
    const std::vector<std::wstring> sizes = {L"Fine", L"Medium", L"Thick", L"Marker"};
    float sw = 0;
    for (auto& t : sizes) sw += std::max(gfx_.measureWidth(t, Font::Small), gfx_.measureWidth(t, Font::SmallStrong)) + 28;
    chips("draw:size", x, y, sw + 4, sizes, settings_.drawSize, [this](int k) {
        if (k < 0) return;
        settings_.drawSize = k;
        settings_.save(settingsPath_);
    });
    x += sw + 16;
    // Fading: one button that steps through the choices.
    int fi = 0;
    for (std::size_t i = 0; i < std::size(kFades); ++i)
        if (kFades[i] == settings_.drawFade) fi = (int)i;
    const std::wstring fadeLabel = settings_.drawFade == 0 ? std::wstring(L"Stays on") : L"Fades after " + std::to_wstring(settings_.drawFade) + L" s";
    const float fw = gfx_.measureWidth(L"Fades after 10 s", Font::Small) + 30;
    button("draw:fade", {x, y, fw, 28}, fadeLabel, [this, fi] {
        settings_.drawFade = kFades[(fi + 1) % (int)std::size(kFades)];
        settings_.save(settingsPath_);
        inkChanged();
    });
    tooltip("draw:fade", L"Whether each stroke stays until you clear it, or fades a few seconds after you draw it. Click to change.");
    // Undo, Clear and Done, at the right.
    const float bw = 84;
    float bx = r.right() - bw;
    button("draw:done", {bx, y, bw, 28}, L"Done", [this] { setDrawMode(false); });
    tooltip("draw:done", withHotkey(L"Stop drawing (Esc). What you drew stays until you clear it.", hotkeys::Action::ToggleDraw));
    bx -= bw + 6;
    button("draw:clear", {bx, y, bw, 28}, L"Clear", [this] { clearDrawing(); });
    tooltip("draw:clear", withHotkey(L"Takes everything drawn off the stream.", hotkeys::Action::ClearDrawing));
    bx -= bw + 6;
    button("draw:undo", {bx, y, bw, 28}, L"Undo", [this] {
        if (ink_.undo()) inkChanged();
    });
    tooltip("draw:undo", L"Takes back the last stroke (Ctrl+Z).");
}

}  // namespace ncap
