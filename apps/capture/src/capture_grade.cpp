// NorthRay Capture's window (0.29): colour correction for a camera or any picture source. Edited in the dock below
// the live preview, like the Camera Border maker, so each change shows on the real picture as it's made. The values
// live in the source's settings ("grade"), so the camera looks the same in every scene; the compositor draws them
// (core/grade's sums in the frame shader), so changing them never restarts the camera.
#include "capture_window.hpp"

#include "ncap/grade.hpp"

#include "cjui/menu.hpp"

#include <algorithm>
#include <cmath>

namespace ncap {

using cjui::Align;
using cjui::Font;
using cjui::MenuItem;
using cjui::Rect;
using cjui::widen;
using nlohmann::json;

namespace {

grade::Grade gradeOf(const Source& s) {
    const json j = json::parse(s.settings, nullptr, false);
    return j.is_object() && j.contains("grade") ? grade::fromJson(j["grade"].dump()) : grade::Grade{};
}

}  // namespace

bool CaptureWindow::canGrade(const Source& s) const {
    return !isAudioOnly(s.kind) && s.kind != SourceKind::Scene && s.kind != SourceKind::Design && s.kind != SourceKind::Soundboard;
}

void CaptureWindow::openGrade(const Id& item) {
    const SceneItem* i = scenes_.item(scenes_.current(), item);
    const Source* s = i ? scenes_.source(i->source) : nullptr;
    if (!s || !canGrade(*s)) return;
    borderFor_.clear();
    gradeFor_ = item;
    selected_ = item;
    resetScroll();
    invalidate();
}

void CaptureWindow::drawGradeEditor(const Rect& area) {
    // Follows the selection, so another camera can be done without closing.
    if (!selected_.empty() && selected_ != gradeFor_)
        if (const SceneItem* si = scenes_.item(scenes_.current(), selected_); si && scenes_.source(si->source) && canGrade(*scenes_.source(si->source)))
            gradeFor_ = selected_;
    const SceneItem* item = scenes_.item(scenes_.current(), gradeFor_);
    const Source* src = item ? scenes_.source(item->source) : nullptr;
    if (!src) {
        gradeFor_.clear();
        return;
    }
    const Id sourceId = src->id;
    grade::Grade g = gradeOf(*src);
    auto set = [this, sourceId](grade::Grade ng) { changeSourceSetting(sourceId, "grade", json::parse(grade::toJson(ng))); };

    gfx_.fillRounded(area, 10, pal_.surface);
    const float top = beginScroll(area);
    const float pad = 18;
    float y = top + 14;
    const float x0 = area.x + pad, W = area.w - pad * 2;
    gfx_.text(L"Colour: " + widen(src->name), {x0, y, W - 470, 30}, Font::Title, pal_.ink, {Align::Left, false, true, true});
    toggle("grd:on", x0 + W - 460, y + 4, g.on, [g, set]() mutable {
        g.on = !g.on;
        set(g);
    });
    accessible("grd:on", L"Colour correction", cjui::AccRole::CheckBox, g.on ? 1 : 0);
    gfx_.text(g.on ? L"On" : L"Off", {x0 + W - 412, y + 2, 40, 26}, Font::Body, pal_.inkMuted, {Align::Left, false, true});
    button("grd:reset", {x0 + W - 360, y, 160, 32}, L"Reset", [g, set]() mutable {
        const bool on = g.on;
        g = grade::Grade{};
        g.on = on;
        set(g);
    });
    button("grd:done", {x0 + W - 190, y, 190, 32}, L"Done", [this] {
        gradeFor_.clear();
        invalidate();
    }, true);
    y += 42;
    y += gfx_.text(L"Shown live in the preview above. It belongs to the source, so " + widen(src->name) +
                       L" looks the same in every scene. Click another item in the preview to correct it too.",
                   {x0, y, W, 40}, Font::Small, pal_.inkMuted) + 10;

    // Starting points.
    {
        float px = x0;
        const auto& ps = grade::presets();
        for (std::size_t i = 0; i < ps.size(); ++i) {
            const std::wstring name = widen(ps[i].label);
            const float bw = buttonWidth(name) + 8;
            if (px + bw > x0 + W) {
                px = x0;
                y += 40;
            }
            button("grd:preset:" + std::to_string(i), {px, y, bw, 32}, name, [set, i] { set(grade::presets()[i].grade); });
            px += bw + 8;
        }
        y += 46;
    }

    // The values, in two columns when there's room.
    struct Row { const char* id; const wchar_t* label; const wchar_t* tip; float grade::Grade::*field; };
    const Row rows[] = {
        {"brightness", L"Brightness", L"Lifts or lowers the whole picture.", &grade::Grade::brightness},
        {"contrast", L"Contrast", L"Spreads the darks and lights apart, or brings them together.", &grade::Grade::contrast},
        {"saturation", L"Saturation", L"How strong the colours are; all the way left is black and white.", &grade::Grade::saturation},
        {"warmth", L"Warmth", L"Right for warmer (more orange), left for cooler (more blue): fixes the colour of your lights.", &grade::Grade::warmth},
        {"tint", L"Tint", L"Right for more magenta, left for more green: fixes a green or pink cast.", &grade::Grade::tint},
        {"gamma", L"Mid-tones", L"Lightens or darkens the middle of the picture, keeping black and white as they are.", &grade::Grade::gamma},
    };
    const bool two = W > 820;
    const float colW = two ? (W - 24) / 2 : W;
    const float startY = y;
    for (std::size_t r = 0; r < std::size(rows); ++r) {
        const Row& row = rows[r];
        const float cx = x0 + (two && r >= 3 ? colW + 24 : 0);
        const float cy = two ? startY + (float)(r % 3) * 40 : y;
        const std::string id = std::string("grd:") + row.id;
        gfx_.text(row.label, {cx, cy, 120, 28}, Font::Body, g.on ? pal_.ink : pal_.inkFaint, {Align::Left, false, true, true});
        const float v = g.*(row.field);
        slider(id, {cx + 124, cy + 6, colW - 124 - 64, 16}, (v + 100) / 200, [g, set, f = row.field](float t) mutable {
            const float nv = std::round(std::clamp(t, 0.0f, 1.0f) * 200 - 100);
            if (std::fabs(g.*f - nv) < 0.5f) return;
            g.*f = nv;
            g.on = true;
            set(g);
        });
        accessible(id, std::wstring(row.label) + L", " + std::to_wstring((int)std::lround(v)), cjui::AccRole::Slider);
        tooltip(id, row.tip);
        wchar_t num[16];
        swprintf(num, 16, L"%+d", (int)std::lround(v));
        gfx_.text(std::lround(v) == 0 ? L"0" : num, {cx + colW - 56, cy, 56, 28}, Font::Body, pal_.inkMuted, {Align::Right, false, true});
        if (!two) y += 40;
    }
    if (two) y = startY + 3 * 40;
    y += 10;

    // Looks.
    y += sectionLabel(x0, y, W, L"Look") + 4;
    std::vector<std::wstring> looks;
    for (int l = 0; l < grade::kLooks; ++l) looks.push_back(widen(grade::lookLabel((grade::Look)l)));
    y += chips("grd:look", x0, y, W, looks, (int)g.look, [g, set](int k) mutable {
        g.look = k < 0 ? grade::Look::None : (grade::Look)k;
        g.on = true;
        set(g);
    }) + 8;
    if (g.look != grade::Look::None) {
        gfx_.text(L"Strength", {x0, y, 120, 28}, Font::Body, pal_.ink, {Align::Left, false, true, true});
        slider("grd:amount", {x0 + 124, y + 6, std::min(W, 520.0f) - 124 - 64, 16}, g.lookAmount / 100, [g, set](float t) mutable {
            const float nv = std::round(std::clamp(t, 0.0f, 1.0f) * 100);
            if (std::fabs(g.lookAmount - nv) < 0.5f) return;
            g.lookAmount = nv;
            set(g);
        });
        accessible("grd:amount", L"Look strength, " + std::to_wstring((int)std::lround(g.lookAmount)) + L"%", cjui::AccRole::Slider);
        gfx_.text(std::to_wstring((int)std::lround(g.lookAmount)) + L"%", {x0 + std::min(W, 520.0f) - 56, y, 56, 28}, Font::Body, pal_.inkMuted,
                  {Align::Right, false, true});
        y += 40;
    }
    endScroll(y - top + 16);
}

}  // namespace ncap
