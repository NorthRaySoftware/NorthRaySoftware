// A message box in the app's own look: the palette, the aurora band, rounded corners, NorthRay buttons.
// Called like Windows' MessageBoxW (MB_OK / MB_OKCANCEL / MB_YESNO / MB_YESNOCANCEL, MB_ICON*, MB_DEFBUTTON2/3)
// and answers the same way (IDOK, IDCANCEL, IDYES, IDNO), so it replaces it one for one.
#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"
#include "cjui/gfx.hpp"
#include "cjui/window.hpp"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <functional>
#include <vector>

namespace cjui {

std::function<void(HWND)>& editHook() { static std::function<void(HWND)> h; return h; }


namespace {

const wchar_t* kDialogClass = L"CJUIDialog";
std::string hexOf(const Color& c) {
    char b[8];
    std::snprintf(b, sizeof b, "#%02X%02X%02X", (int)std::lround(std::clamp(c.r, 0.0f, 1.0f) * 255), (int)std::lround(std::clamp(c.g, 0.0f, 1.0f) * 255),
                  (int)std::lround(std::clamp(c.b, 0.0f, 1.0f) * 255));
    return b;
}

struct Btn { std::wstring label; int result; Rect r; };

struct Dialog {
    HWND hwnd = nullptr, owner = nullptr;
    Gfx gfx;
    Palette pal;
    std::wstring title, text;
    int icon = 0;                 // 0 none, 1 info, 2 question, 3 warning, 4 error
    std::vector<Btn> buttons;
    int def = 0, hover = -1, pressed = -1;
    int result = 0;
    bool done = false;
    float scale = 1, w = 460, h = 200, textH = 0;
    // Long text (a big import's list, 0.93): the box keeps to the screen and the text scrolls in its own area, by the
    // wheel or the keys, so the buttons always show. No scroll bar: a fade and a note say there's more.
    float maxH = 100000, viewH = 0, scroll = 0;
    bool scrolls = false;
    Rect textR{};
    void scrollBy(float d) {
        const float s2 = std::clamp(scroll + d, 0.0f, std::max(0.0f, textH - viewH));
        if (s2 != scroll) { scroll = s2; InvalidateRect(hwnd, nullptr, FALSE); }
    }
    int cancelResult = IDCANCEL;
    HWND edit = nullptr;          // askText's line (0.91)
    std::vector<ReviewRow>* rows = nullptr;   // reviewBox's list (suite 0.220)
    int rowHover = -1, rowFocus = 0;
    static constexpr float kRowH = 48;
    int rowAt(float x, float y) const {
        if (!rows || !textR.contains(x, y)) return -1;
        const int i = (int)((y - textR.y + scroll) / kRowH);
        return i >= 0 && i < (int)rows->size() ? i : -1;
    }
    HFONT font = nullptr;
    HBRUSH editBrush = nullptr;
    Rect editR{};
    // colourBox (suite 0.226): hue, saturation, brightness; the wheel, slider, swatches and hex box laid out.
    struct Colour {
        float h = 0, s = 0, v = 1;
        std::vector<std::pair<std::wstring, Color>> swatches;
        std::vector<Rect> swatchR;
        Rect wheel{}, slider{}, preview{}, hexR{};
        std::wstring hex;
        bool typing = false;
        int drag = 0;          // 1 the wheel, 2 the slider
        int swatchHover = -1;
    };
    Colour* colour = nullptr;
    static void hsvToRgb(float h, float s, float v, float& r, float& g, float& b) {
        const float c = v * s, hp = std::fmod(h, 360.0f) / 60.0f, x = c * (1 - std::fabs(std::fmod(hp, 2.0f) - 1)), m = v - c;
        float r1 = 0, g1 = 0, b1 = 0;
        if (hp < 1) { r1 = c; g1 = x; } else if (hp < 2) { r1 = x; g1 = c; } else if (hp < 3) { g1 = c; b1 = x; }
        else if (hp < 4) { g1 = x; b1 = c; } else if (hp < 5) { r1 = x; b1 = c; } else { r1 = c; b1 = x; }
        r = r1 + m; g = g1 + m; b = b1 + m;
    }
    static void rgbToHsv(const Color& c, float& h, float& s, float& v) {
        const float mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b}), d = mx - mn;
        v = mx;
        s = mx > 0 ? d / mx : 0;
        if (d <= 0) h = 0;
        else if (mx == c.r) h = 60 * std::fmod((c.g - c.b) / d, 6.0f);
        else if (mx == c.g) h = 60 * ((c.b - c.r) / d + 2);
        else h = 60 * ((c.r - c.g) / d + 4);
        if (h < 0) h += 360;
    }
    Color current() const {
        Color c;
        if (colour) hsvToRgb(colour->h, colour->s, colour->v, c.r, c.g, c.b);
        return c;
    }
    void setFrom(const Color& c) {
        rgbToHsv(c, colour->h, colour->s, colour->v);
        colour->hex = [&] { const std::string h = hexOf(c); return std::wstring(h.begin(), h.end()); }();
    }
    void syncHex() {
        const std::string h = hexOf(current());
        colour->hex = std::wstring(h.begin(), h.end());
    }
    void pickAt(float x, float y) {
        if (colour->drag == 1) {
            const Rect& wr = colour->wheel;
            const float cx = wr.x + wr.w / 2, cy = wr.y + wr.h / 2, rad = wr.w / 2;
            const float dx = x - cx, dy = y - cy;
            float a = std::atan2(dy, dx) * 180.0f / 3.14159265f;
            if (a < 0) a += 360;
            colour->h = a;
            colour->s = std::min(1.0f, std::sqrt(dx * dx + dy * dy) / rad);
        } else if (colour->drag == 2) {
            colour->v = std::clamp((x - colour->slider.x) / colour->slider.w, 0.0f, 1.0f);
        }
        colour->typing = false;
        syncHex();
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    void layout() {
        const float pad = 24;
        if (colour) {
            w = 470;
            const float titleH = title.empty() ? 0 : 30;
            float y = pad + 6 + titleH;
            colour->wheel = {pad, y, 220, 220};
            colour->preview = {pad + 220 + 28, y + 6, w - pad - (pad + 248), 70};
            colour->hexR = {colour->preview.x, y + 6 + 70 + 34, colour->preview.w, 34};
            y += 220 + 18;
            colour->slider = {pad, y, w - 2 * pad, 16};
            y += 16 + 22;
            colour->swatchR.clear();
            float sx = pad;
            for (size_t i = 0; i < colour->swatches.size(); ++i) {
                if (sx + 30 > w - pad + 1) { sx = pad; y += 36; }
                colour->swatchR.push_back({sx, y, 30, 30});
                sx += 35.6f;
            }
            if (!colour->swatches.empty()) y += 30 + 10;
            h = y + 24 + 38 + pad;
            float bx = w - pad;
            for (int i = (int)buttons.size() - 1; i >= 0; --i) {
                const float bw = std::max(92.0f, gfx.measureWidth(buttons[(size_t)i].label, Font::BodyStrong) + 36);
                bx -= bw;
                buttons[(size_t)i].r = {bx, h - pad - 38, bw, 38};
                bx -= 10;
            }
            return;
        }
        if (rows) {   // reviewBox: the summary, then the list in its own scrolling area
            w = 640;
            const float titleH = title.empty() ? 0 : 30;
            const float sumH = gfx.measureHeight(text, w - 2 * pad, Font::Body) + 14;
            textH = rows->size() * kRowH;
            const float fixed = pad + 6 + titleH + sumH + 24 + 38 + pad;
            viewH = std::max(kRowH * 2, std::min(textH, maxH - fixed));
            scrolls = textH > viewH;
            textR = {pad, pad + 6 + titleH + sumH, w - 2 * pad, viewH};
            h = fixed + viewH;
            float bx = w - pad;
            for (int i = (int)buttons.size() - 1; i >= 0; --i) {
                const float bw = std::max(92.0f, gfx.measureWidth(buttons[(size_t)i].label, Font::BodyStrong) + 36);
                bx -= bw;
                buttons[(size_t)i].r = {bx, h - pad - 38, bw, 38};
                bx -= 10;
            }
            return;
        }
        // Wide enough for every button in one row (suite 0.234: three long choices and Cancel were pushed off the left edge).
        {
            float need = 2 * pad;
            for (size_t i = 0; i < buttons.size(); ++i)
                need += std::max(92.0f, gfx.measureWidth(buttons[i].label, Font::BodyStrong) + 36) + (i ? 10.0f : 0.0f);
            if (need > w) w = std::min(860.0f, std::ceil(need));
        }
        const float tx = icon ? pad + 44 : pad;
        textH = gfx.measureHeight(text, w - tx - pad, Font::Body);
        const float titleH = title.empty() ? 0 : 30;
        // Room for the text: what the screen leaves once the title, buttons (and askText's line) are in.
        const float fixed = pad + 6 + titleH + 24 + 38 + pad + (edit ? 50.0f : 0.0f);
        scrolls = fixed + textH > maxH;
        if (scrolls && w < 620) {   // wider first, so fewer lines need scrolling
            w = 620;
            textH = gfx.measureHeight(text, w - tx - pad - 16, Font::Body);
            scrolls = fixed + textH > maxH;
        }
        viewH = scrolls ? std::max(80.0f, maxH - fixed) : textH;
        textR = {tx, pad + 6 + titleH, w - tx - pad, viewH};
        h = pad + 6 + titleH + std::max(viewH, icon ? 36.0f : 0.0f) + 24 + 38 + pad;
        if (edit) {
            editR = {pad, pad + 6 + titleH + textH + 14, w - 2 * pad, 36};
            h += 50;
        }
        float bx = w - pad;
        for (int i = (int)buttons.size() - 1; i >= 0; --i) {
            const float bw = std::max(92.0f, gfx.measureWidth(buttons[(size_t)i].label, Font::BodyStrong) + 36);
            bx -= bw;
            buttons[(size_t)i].r = {bx, h - pad - 38, bw, 38};
            bx -= 10;
        }
    }

    void paint() {
        if (!gfx.begin()) return;
        gfx.clear(pal.surface);
        // The aurora band along the top edge, as on every NorthRay surface.
        const Color stops[] = {hexColor("#7CF5B0"), hexColor("#2FC6A0"), hexColor("#3A8FD8"), hexColor("#9B7BE0")};
        for (int i = 0; i < 48; ++i) {
            const float t = i / 47.0f * 3;
            const int k = std::min(2, (int)t);
            gfx.fill({w * i / 48, 0, w / 48 + 1, 4}, stops[k].mix(stops[k + 1], t - k).withAlpha(pal.dark ? 0.85f : 0.95f));
        }
        gfx.strokeRounded({0, 0, w, h}, 10, pal.rule.mix(pal.inkFaint, 0.2f), 1);
        const float pad = 24;
        float y = pad + 6;
        float tx = pad;
        if (icon) {
            const Color c = icon == 3 ? hexColor(pal.dark ? "#F2B84B" : "#B7791F") : icon == 4 ? hexColor(pal.dark ? "#F97066" : "#C4382B")
                                                                                  : pal.ribbon;
            const float cx = pad + 16, cy = y + 16 + (title.empty() ? 0 : 2);
            gfx.circle(cx, cy, 16, c.withAlpha(pal.dark ? 0.22f : 0.14f), true);
            gfx.circle(cx, cy, 16, c, false, 1.6f);
            const wchar_t* glyph = icon == 1 ? L"i" : icon == 2 ? L"?" : L"!";
            gfx.text(glyph, {cx - 16, cy - 16, 32, 32}, Font::Heading, c, {Align::Center, false, false, true});
            tx = pad + 44;
        }
        if (!title.empty()) {
            gfx.text(title, {tx, y, w - tx - pad, 26}, Font::Heading, pal.ink, {Align::Left, false, true});
            y += 30;
        }
        if (colour) {
            // The wheel: hue round it, saturation out from the middle, at the slider's brightness.
            const int n = 220;
            static std::vector<std::uint8_t> px;
            px.assign((size_t)n * n * 4, 0);
            const float rad = n / 2.0f;
            for (int yy = 0; yy < n; ++yy)
                for (int xx = 0; xx < n; ++xx) {
                    const float dx = xx + 0.5f - rad, dy = yy + 0.5f - rad, dist = std::sqrt(dx * dx + dy * dy);
                    if (dist > rad) continue;
                    float a = std::atan2(dy, dx) * 180.0f / 3.14159265f;
                    if (a < 0) a += 360;
                    float r, g, b;
                    hsvToRgb(a, std::min(1.0f, dist / rad), colour->v, r, g, b);
                    const float edge = std::clamp(rad - dist, 0.0f, 1.0f);   // a soft rim
                    std::uint8_t* p = &px[((size_t)yy * n + xx) * 4];
                    p[0] = (std::uint8_t)(r * 255); p[1] = (std::uint8_t)(g * 255); p[2] = (std::uint8_t)(b * 255); p[3] = (std::uint8_t)(edge * 255);
                }
            gfx.drawPixels(L"cjui:colourwheel:" + std::to_wstring((int)(colour->v * 100)), n, n, px.data(), colour->wheel, true);
            {
                const Rect& wr = colour->wheel;
                const float a = colour->h * 3.14159265f / 180.0f, d = colour->s * wr.w / 2;
                const float mx = wr.x + wr.w / 2 + std::cos(a) * d, my = wr.y + wr.h / 2 + std::sin(a) * d;
                gfx.circle(mx, my, 8, hexColor("#FFFFFF"), false, 3);
                gfx.circle(mx, my, 8, hexColor("#10213A"), false, 1);
            }
            // The brightness slider: dark to the colour at full brightness.
            {
                const Rect& sr = colour->slider;
                const int steps = 64;
                for (int i = 0; i < steps; ++i) {
                    Color c;
                    hsvToRgb(colour->h, colour->s, (i + 0.5f) / steps, c.r, c.g, c.b);
                    gfx.fill({sr.x + sr.w * i / steps, sr.y, sr.w / steps + 1, sr.h}, c);
                }
                gfx.strokeRounded(sr, 4, pal.rule, 1);
                const float kx = sr.x + colour->v * sr.w;
                gfx.fillRounded({kx - 5, sr.y - 4, 10, sr.h + 8}, 4, hexColor("#FFFFFF"));
                gfx.strokeRounded({kx - 5, sr.y - 4, 10, sr.h + 8}, 4, hexColor("#10213A"), 1.2f);
            }
            // The colour itself, and its #RRGGBB.
            gfx.fillRounded(colour->preview, 10, current());
            gfx.strokeRounded(colour->preview, 10, pal.rule, 1);
            gfx.text(L"#RRGGBB", {colour->hexR.x, colour->hexR.y - 20, colour->hexR.w, 18}, Font::Small, pal.inkMuted, {Align::Left, false});
            gfx.fillRounded(colour->hexR, 7, pal.paper);
            gfx.strokeRounded(colour->hexR, 7, colour->typing ? pal.ribbon : pal.rule, colour->typing ? 1.5f : 1);
            gfx.text(colour->hex + (colour->typing ? L"|" : L""), colour->hexR.inset(10, 0), Font::Body, pal.ink, {Align::Left, false, false, true});
            for (size_t i = 0; i < colour->swatchR.size(); ++i) {
                const Rect& r = colour->swatchR[i];
                gfx.circle(r.x + 15, r.y + 15, 13, colour->swatches[i].second, true);
                const bool same = hexOf(colour->swatches[i].second) == hexOf(current());
                if (same || (int)i == colour->swatchHover) gfx.circle(r.x + 15, r.y + 15, 15, same ? pal.ink : pal.inkFaint, false, 2);
            }
        } else if (rows) {
            gfx.text(text, {pad, y, w - 2 * pad, textR.y - y - 8}, Font::Body, pal.inkMuted.mix(pal.ink, 0.45f));
            const Rect box = textR.inset(-6, -4);
            gfx.fillRounded(box, 8, pal.paper);
            gfx.strokeRounded(box, 8, pal.rule, 1);
            gfx.pushClip(textR);
            const Color warnC = hexColor(pal.dark ? "#F2B84B" : "#B7791F");
            for (size_t i = 0; i < rows->size(); ++i) {
                const ReviewRow& r = (*rows)[i];
                const float ry = textR.y + i * kRowH - scroll;
                if (ry + kRowH < textR.y || ry > textR.bottom()) continue;
                const Rect rr{textR.x, ry, textR.w, kRowH};
                if ((int)i == rowHover || (int)i == rowFocus) gfx.fillRounded(rr.inset(2, 2), 6, pal.ink.withAlpha((int)i == rowHover ? 0.05f : 0.03f));
                // The tick box.
                const Rect cb{rr.x + 10, ry + 14, 18, 18};
                gfx.fillRounded(cb, 4, r.ticked ? pal.ribbon : pal.surface);
                gfx.strokeRounded(cb, 4, r.ticked ? pal.ribbon : pal.inkFaint, 1.4f);
                if (r.ticked) {
                    const Color ck = pal.dark ? hexColor("#06221A") : hexColor("#FFFFFF");
                    gfx.line(cb.x + 4, cb.y + 9.5f, cb.x + 7.5f, cb.y + 13, ck, 2);
                    gfx.line(cb.x + 7.5f, cb.y + 13, cb.x + 14, cb.y + 5, ck, 2);
                }
                float tx = cb.right() + 12;
                // The tag as a chip.
                if (!r.tag.empty()) {
                    const float tw = gfx.measureWidth(r.tag, Font::SmallStrong) + 16;
                    const Rect chip{tx, ry + 7, tw, 18};
                    const Color tc = r.warn ? warnC : pal.ribbon;
                    gfx.fillRounded(chip, 9, tc.withAlpha(pal.dark ? 0.24f : 0.14f));
                    gfx.text(r.tag, chip, Font::SmallStrong, pal.ink, {Align::Center, false, true, true});
                    tx = chip.right() + 8;
                }
                std::wstring label = r.label;
                if (!r.tickedMeans.empty()) label += L"  \u2014  " + (r.ticked ? r.tickedMeans : r.untickedMeans);
                gfx.text(label, {tx, ry + 5, rr.right() - tx - 8, 22}, Font::Body, r.ticked || !r.untickedMeans.empty() ? pal.ink : pal.inkFaint,
                         {Align::Left, false, true, true});
                if (!r.detail.empty())
                    gfx.text(r.detail, {cb.right() + 12, ry + 26, rr.right() - cb.right() - 20, 18}, Font::Small, r.warn ? warnC : pal.inkMuted,
                             {Align::Left, false, true, true});
                gfx.line(rr.x + 8, ry + kRowH - 0.5f, rr.right() - 8, ry + kRowH - 0.5f, pal.rule.withAlpha(0.6f), 1);
            }
            gfx.popClip();
            if (scrolls && scroll < textH - viewH - 1)
                for (int i = 0; i < 12; ++i)
                    gfx.fill({textR.x, textR.bottom() - 24 + i * 2.0f, textR.w, 2.0f}, pal.paper.withAlpha(i / 12.0f));
        } else if (scrolls) {
            // The text as a list in its own area, scrolled.
            const Rect box = textR.inset(-8, -6);
            gfx.fillRounded(box, 8, pal.paper);
            gfx.strokeRounded(box, 8, pal.rule, 1);
            gfx.pushClip(textR);
            gfx.text(text, {textR.x, textR.y - scroll, textR.w - 16, textH + 4}, Font::Body, pal.inkMuted.mix(pal.ink, 0.45f));
            gfx.popClip();
            if (scroll < textH - viewH - 1) {
                for (int i = 0; i < 12; ++i)
                    gfx.fill({textR.x, textR.bottom() - 24 + i * 2.0f, textR.w, 2.0f}, pal.paper.withAlpha(i / 12.0f));
                gfx.text(L"More below: scroll, or use the arrow keys \u2193", {textR.x, textR.bottom() + 8, textR.w, 16}, Font::Small, pal.inkFaint,
                         {Align::Left, false, true});
            }
            // Where it is in the list: a thin mark at the side (not a bar to drag).
            const float frac = viewH / std::max(1.0f, textH);
            const float my = textR.y + (textR.h - textR.h * frac) * (scroll / std::max(1.0f, textH - viewH));
            gfx.fillRounded({textR.right() - 4, my, 3, textR.h * frac}, 1.5f, pal.inkFaint.withAlpha(0.5f));
        } else
            gfx.text(text, {tx, y, w - tx - pad, textH + 4}, Font::Body, pal.inkMuted.mix(pal.ink, 0.45f));
        if (edit) {
            gfx.fillRounded(editR, 7, pal.paper);
            gfx.strokeRounded(editR, 7, pal.ribbon, 1.5f);
        }
        for (size_t i = 0; i < buttons.size(); ++i) {
            const Btn& b = buttons[i];
            const bool primary = (int)i == def, lit = (int)i == hover, down = (int)i == pressed && lit;
            if (primary) {
                gfx.fillRounded(b.r, 8, pal.ribbon.mix(pal.ink, down ? 0.18f : lit ? 0.08f : 0.0f));
                gfx.text(b.label, b.r, Font::BodyStrong, pal.dark ? hexColor("#06221A") : hexColor("#FFFFFF"), {Align::Center, false, false, true});
            } else {
                gfx.fillRounded(b.r, 8, pal.ink.withAlpha((pal.dark ? 0.06f : 0.04f) + (down ? 0.10f : lit ? 0.06f : 0.0f)));
                gfx.strokeRounded(b.r, 8, pal.rule.mix(pal.inkFaint, lit ? 0.6f : 0.2f), 1);
                gfx.text(b.label, b.r, Font::Body, pal.ink, {Align::Center, false, false, true});
            }
        }
        gfx.end();
    }

    int buttonAt(float x, float y) const {
        for (size_t i = 0; i < buttons.size(); ++i) if (buttons[i].r.contains(x, y)) return (int)i;
        return -1;
    }
    void finish(int r) { result = r; done = true; }
};

LRESULT CALLBACK dialogProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp) {
    auto* d = reinterpret_cast<Dialog*>(GetWindowLongPtrW(hw, GWLP_USERDATA));
    if (!d) return DefWindowProcW(hw, msg, wp, lp);
    const float x = GET_X_LPARAM(lp) / d->scale, y = GET_Y_LPARAM(lp) / d->scale;
    switch (msg) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hw, &ps);
            d->paint();
            EndPaint(hw, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            const int h = d->buttonAt(x, y);
            if (h != d->hover) { d->hover = h; InvalidateRect(hw, nullptr, FALSE); }
            if (d->rows) {
                const int rh = d->rowAt(x, y);
                if (rh != d->rowHover) { d->rowHover = rh; InvalidateRect(hw, nullptr, FALSE); }
            }
            if (d->colour) {
                if (d->colour->drag) d->pickAt(x, y);
                int sh = -1;
                for (size_t i = 0; i < d->colour->swatchR.size(); ++i) if (d->colour->swatchR[i].contains(x, y)) sh = (int)i;
                if (sh != d->colour->swatchHover) {
                    d->colour->swatchHover = sh;
                    InvalidateRect(hw, nullptr, FALSE);
                }
            }
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hw, 0};
            TrackMouseEvent(&t);
            return 0;
        }
        case WM_MOUSELEAVE: d->hover = -1; InvalidateRect(hw, nullptr, FALSE); return 0;
        case WM_MOUSEWHEEL:
            if (d->scrolls) d->scrollBy(-(float)GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * 60);
            return 0;
        case WM_LBUTTONDOWN:
            if (d->colour) {
                auto& c = *d->colour;
                const float cx = c.wheel.x + c.wheel.w / 2, cy = c.wheel.y + c.wheel.h / 2;
                if (std::hypot(x - cx, y - cy) <= c.wheel.w / 2 + 2) { c.drag = 1; SetCapture(hw); d->pickAt(x, y); return 0; }
                if (c.slider.inset(-2, -8).contains(x, y)) { c.drag = 2; SetCapture(hw); d->pickAt(x, y); return 0; }
                for (size_t i = 0; i < c.swatchR.size(); ++i)
                    if (c.swatchR[i].contains(x, y)) { d->setFrom(c.swatches[i].second); c.typing = false; InvalidateRect(hw, nullptr, FALSE); return 0; }
                if (c.hexR.contains(x, y)) { c.typing = true; c.hex.clear(); InvalidateRect(hw, nullptr, FALSE); return 0; }
                c.typing = false;
            }
            if (d->rows) {
                const int r = d->rowAt(x, y);
                if (r >= 0) { (*d->rows)[(size_t)r].ticked = !(*d->rows)[(size_t)r].ticked; d->rowFocus = r; InvalidateRect(hw, nullptr, FALSE); return 0; }
            }
            d->pressed = d->buttonAt(x, y); SetCapture(hw); InvalidateRect(hw, nullptr, FALSE); return 0;
        case WM_LBUTTONUP: {
            ReleaseCapture();
            if (d->colour && d->colour->drag) { d->colour->drag = 0; return 0; }
            const int b = d->buttonAt(x, y);
            if (b >= 0 && b == d->pressed) d->finish(d->buttons[(size_t)b].result);
            d->pressed = -1;
            InvalidateRect(hw, nullptr, FALSE);
            return 0;
        }
        case WM_CHAR:
            if (d->colour && d->colour->typing) {
                auto& c = *d->colour;
                const wchar_t ch = (wchar_t)wp;
                if (ch == 8) { if (!c.hex.empty()) c.hex.pop_back(); }
                else if (std::iswxdigit(ch) && c.hex.size() < 7) { if (c.hex.empty()) c.hex = L"#"; c.hex += (wchar_t)std::towupper(ch); }
                else if (ch == L'#' && c.hex.empty()) c.hex = L"#";
                if (c.hex.size() == 7) d->setFrom(hexColor(std::string(c.hex.begin(), c.hex.end())));
                InvalidateRect(hw, nullptr, FALSE);
                return 0;
            }
            return 0;
        case WM_KEYDOWN:
            if (d->colour && d->colour->typing && wp != VK_RETURN && wp != VK_ESCAPE) return 0;   // typed as characters
            if (d->rows && !d->rows->empty() && (wp == VK_DOWN || wp == VK_UP || wp == VK_SPACE)) {
                if (wp == VK_SPACE) (*d->rows)[(size_t)d->rowFocus].ticked = !(*d->rows)[(size_t)d->rowFocus].ticked;
                else d->rowFocus = std::clamp(d->rowFocus + (wp == VK_DOWN ? 1 : -1), 0, (int)d->rows->size() - 1);
                const float top = d->rowFocus * Dialog::kRowH;
                if (top < d->scroll) d->scroll = top;
                if (top + Dialog::kRowH > d->scroll + d->viewH) d->scroll = top + Dialog::kRowH - d->viewH;
                InvalidateRect(hw, nullptr, FALSE);
                return 0;
            }
            if (d->scrolls && (wp == VK_DOWN || wp == VK_UP || wp == VK_NEXT || wp == VK_PRIOR || wp == VK_HOME || wp == VK_END)) {
                const float page = d->viewH - 30;
                d->scrollBy(wp == VK_DOWN ? 40.0f : wp == VK_UP ? -40.0f : wp == VK_NEXT ? page : wp == VK_PRIOR ? -page : wp == VK_HOME ? -1e9f : 1e9f);
                return 0;
            }
            if (wp == VK_ESCAPE) d->finish(d->cancelResult);
            else if (wp == VK_RETURN || wp == VK_SPACE) d->finish(d->buttons[(size_t)d->def].result);
            else if (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_TAB) {
                const int n = (int)d->buttons.size();
                const bool back = wp == VK_LEFT || (wp == VK_TAB && (GetKeyState(VK_SHIFT) & 0x8000));
                d->def = (d->def + (back ? n - 1 : 1)) % n;
                speak(hw, d->buttons[(size_t)d->def].label + L", button");   // (suite 0.276)
                InvalidateRect(hw, nullptr, FALSE);
            } else if (wp == 'Y' || wp == 'N' || wp == 'O') {
                for (auto& b : d->buttons)
                    if ((wp == 'Y' && b.result == IDYES) || (wp == 'N' && b.result == IDNO) || (wp == 'O' && b.result == IDOK)) d->finish(b.result);
            }
            return 0;
        case WM_CLOSE: d->finish(d->cancelResult); return 0;
        case WM_CTLCOLOREDIT: {
            const HDC dc = reinterpret_cast<HDC>(wp);
            auto rgb = [](Color c) { return RGB((int)(c.r * 255), (int)(c.g * 255), (int)(c.b * 255)); };
            SetTextColor(dc, rgb(d->pal.ink));
            SetBkColor(dc, rgb(d->pal.paper));
            if (!d->editBrush) d->editBrush = CreateSolidBrush(rgb(d->pal.paper));
            return reinterpret_cast<LRESULT>(d->editBrush);
        }
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

}  // namespace

namespace {
void registerDialogClass() {
    static bool registered = false;
    if (registered) return;
    WNDCLASSEXW wc{sizeof wc};
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = dialogProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kDialogClass;
    registered = RegisterClassExW(&wc) != 0;
}
// Shows a box whose buttons are set, and waits for its answer. `fallback` answers when it can't be drawn.
int runBox(Dialog& d, HWND /*owner*/, const std::wstring& /*text*/, const std::wstring& title, UINT icon, const std::function<int()>& fallback) {
    d.hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME & 0, kDialogClass, title.c_str(), WS_POPUP, 0, 0, 10, 10, d.owner, nullptr,
                             GetModuleHandleW(nullptr), nullptr);
    if (!d.hwnd || !d.gfx.init(d.hwnd)) {   // couldn't draw: Windows' own box still answers
        if (d.hwnd) DestroyWindow(d.hwnd);
        return fallback();
    }
    SetWindowLongPtrW(d.hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&d));
    UINT dpi = d.owner ? uiDpiOf(d.owner) : 96;   // (0.185)
    if (!dpi) dpi = 96;
    d.scale = dpi / 96.0f;
    // Drawn at the display's scale, so what's seen is where clicks land (without this, at 125% or 150%
    // the buttons were drawn smaller than their click areas: OK only worked from the keyboard).
    d.gfx.setDpi(dpi);
    {
        // The screen the owner is on: the box never grows past it.
        RECT wa{};
        MONITORINFO mi{sizeof mi};
        if (GetMonitorInfoW(MonitorFromWindow(d.owner ? d.owner : GetDesktopWindow(), MONITOR_DEFAULTTONEAREST), &mi)) wa = mi.rcWork;
        else SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        d.maxH = std::max(260.0f, (wa.bottom - wa.top) / d.scale - 80);
    }
    d.layout();
    // Centred over the owner (or the screen).
    RECT o{};
    if (d.owner && IsWindowVisible(d.owner)) GetWindowRect(d.owner, &o);
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &o, 0);
    const int pw = (int)std::lround(d.w * d.scale), ph = (int)std::lround(d.h * d.scale);
    {
        // Kept on the screen even when the owner is near an edge.
        RECT wa{};
        MONITORINFO mi{sizeof mi};
        if (GetMonitorInfoW(MonitorFromWindow(d.owner ? d.owner : GetDesktopWindow(), MONITOR_DEFAULTTONEAREST), &mi)) wa = mi.rcWork;
        else SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        int x = (o.left + o.right - pw) / 2, y = (o.top + o.bottom - ph) / 2 - (int)(20 * d.scale);
        x = std::clamp(x, (int)wa.left, std::max((int)wa.left, (int)wa.right - pw));
        y = std::clamp(y, (int)wa.top, std::max((int)wa.top, (int)wa.bottom - ph));
        SetWindowPos(d.hwnd, HWND_TOP, x, y, pw, ph, SWP_NOACTIVATE);
    }
    const DWORD round = 2;   // DWMWCP_ROUND
    DwmSetWindowAttribute(d.hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &round, sizeof round);
    d.gfx.resize((UINT)pw, (UINT)ph);
    const bool ownerWasEnabled = d.owner && IsWindowEnabled(d.owner);
    if (ownerWasEnabled) EnableWindow(d.owner, FALSE);
    showFadingIn(d.hwnd, SW_SHOW);
    SetForegroundWindow(d.hwnd);
    SetFocus(d.hwnd);
    {
        // A screen reader hears the box (suite 0.276): its title, its words, then its buttons and which one Enter presses.
        std::wstring say = title;
        if (!d.text.empty()) say += (say.empty() ? L"" : L". ") + d.text;
        if (!d.buttons.empty()) {
            say += L". Buttons: ";
            for (size_t i = 0; i < d.buttons.size(); ++i) say += (i ? L", " : L"") + d.buttons[i].label;
            say += L". " + d.buttons[(size_t)d.def].label + L" is chosen.";
        }
        speak(d.hwnd, say);
    }
    MessageBeep(icon == MB_ICONERROR ? MB_ICONHAND : icon == MB_ICONWARNING ? MB_ICONEXCLAMATION : 0);

    MSG msg;
    while (!d.done) {
        if (!GetMessageW(&msg, nullptr, 0, 0)) { PostQuitMessage((int)msg.wParam); d.result = d.cancelResult; break; }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (ownerWasEnabled) EnableWindow(d.owner, TRUE);
    SetWindowLongPtrW(d.hwnd, GWLP_USERDATA, 0);
    DestroyWindow(d.hwnd);
    if (d.owner) SetForegroundWindow(d.owner);
    return d.result;
}

}  // namespace

int messageBox(HWND owner, const std::wstring& text, const std::wstring& title, UINT flags) {
    registerDialogClass();
    Dialog d;
    d.owner = owner ? GetAncestor(owner, GA_ROOT) : nullptr;
    d.pal = menuPalette();
    d.title = title;
    d.text = text;
    const UINT icon = flags & MB_ICONMASK;
    d.icon = icon == MB_ICONINFORMATION ? 1 : icon == MB_ICONQUESTION ? 2 : icon == MB_ICONWARNING ? 3 : icon == MB_ICONERROR ? 4 : 0;
    switch (flags & MB_TYPEMASK) {
        case MB_OKCANCEL: d.buttons = {{L"OK", IDOK, {}}, {L"Cancel", IDCANCEL, {}}}; break;
        case MB_YESNO: d.buttons = {{L"Yes", IDYES, {}}, {L"No", IDNO, {}}}; d.cancelResult = IDNO; break;
        case MB_YESNOCANCEL: d.buttons = {{L"Yes", IDYES, {}}, {L"No", IDNO, {}}, {L"Cancel", IDCANCEL, {}}}; break;
        case MB_RETRYCANCEL: d.buttons = {{L"Try again", IDRETRY, {}}, {L"Cancel", IDCANCEL, {}}}; break;
        default: d.buttons = {{L"OK", IDOK, {}}}; d.cancelResult = IDOK; break;
    }
    const UINT defb = flags & MB_DEFMASK;
    d.def = std::min((int)d.buttons.size() - 1, defb == MB_DEFBUTTON2 ? 1 : defb == MB_DEFBUTTON3 ? 2 : 0);

    return runBox(d, owner, text, title, icon, [&] { return MessageBoxW(owner, text.c_str(), title.c_str(), flags); });
}

int choiceBox(HWND owner, const std::wstring& text, const std::wstring& title, const std::vector<std::wstring>& choices, int defaultChoice,
              UINT icon) {
    if (choices.empty()) return -1;
    registerDialogClass();
    Dialog d;
    d.owner = owner ? GetAncestor(owner, GA_ROOT) : nullptr;
    d.pal = menuPalette();
    d.title = title;
    d.text = text;
    icon &= MB_ICONMASK;
    d.icon = icon == MB_ICONINFORMATION ? 1 : icon == MB_ICONQUESTION ? 2 : icon == MB_ICONWARNING ? 3 : icon == MB_ICONERROR ? 4 : 0;
    for (size_t i = 0; i < choices.size(); ++i) d.buttons.push_back({choices[i], 1000 + (int)i, {}});
    d.buttons.push_back({L"Cancel", IDCANCEL, {}});
    d.cancelResult = IDCANCEL;
    d.def = std::clamp(defaultChoice, 0, (int)choices.size() - 1);
    const int r = runBox(d, owner, text, title, icon, [&] {
        // Windows' own box has only its own buttons: Yes for the first choice, No for the second.
        std::wstring t = text + L"\n\nYes: " + choices[0] + (choices.size() > 1 ? L"\nNo: " + choices[1] : L"");
        const int a = MessageBoxW(owner, t.c_str(), title.c_str(), (choices.size() > 1 ? MB_YESNOCANCEL : MB_OKCANCEL) | icon |
                                                                     (defaultChoice == 1 ? MB_DEFBUTTON2 : 0));
        return a == IDYES || a == IDOK ? 1000 : a == IDNO ? 1001 : IDCANCEL;
    });
    return r >= 1000 && r < 1000 + (int)choices.size() ? r - 1000 : -1;
}

bool colourBox(HWND owner, const std::wstring& title, ColourChoice& choice, const std::vector<std::pair<std::wstring, std::string>>& swatches,
               const std::wstring& automaticLabel) {
    registerDialogClass();
    Dialog d;
    d.owner = owner ? GetAncestor(owner, GA_ROOT) : nullptr;
    d.pal = menuPalette();
    d.title = title;
    Dialog::Colour c;
    for (const auto& [name, hx] : swatches) c.swatches.push_back({name, hexColor(hx)});
    d.colour = &c;
    d.setFrom(hexColor(choice.colour, hexColor("#3B7DD8")));
    d.buttons.push_back({L"Use this colour", IDOK, {}});
    if (!automaticLabel.empty()) d.buttons.push_back({automaticLabel, IDIGNORE, {}});
    d.buttons.push_back({L"Cancel", IDCANCEL, {}});
    d.cancelResult = IDCANCEL;
    d.def = 0;
    const int r = runBox(d, owner, L"", title, 0, [&] { return IDCANCEL; });
    if (r == IDIGNORE) { choice.automatic = true; return true; }
    if (r != IDOK) return false;
    choice.automatic = false;
    choice.colour = hexOf(d.current());
    return true;
}

int reviewBox(HWND owner, const std::wstring& title, const std::wstring& summary, std::vector<ReviewRow>& rows,
              const std::vector<std::wstring>& choices, int defaultChoice) {
    if (choices.empty()) return -1;
    registerDialogClass();
    Dialog d;
    d.owner = owner ? GetAncestor(owner, GA_ROOT) : nullptr;
    d.pal = menuPalette();
    d.title = title;
    d.text = summary;
    d.rows = &rows;
    for (size_t i = 0; i < choices.size(); ++i) d.buttons.push_back({choices[i], 1000 + (int)i, {}});
    d.buttons.push_back({L"Cancel", IDCANCEL, {}});
    d.cancelResult = IDCANCEL;
    d.def = std::clamp(defaultChoice, 0, (int)choices.size() - 1);
    const int r = runBox(d, owner, summary, title, MB_ICONQUESTION, [&] {
        std::wstring t = summary;
        for (const auto& row : rows) t += L"\n\u2022 " + row.tag + L" " + row.label;
        return MessageBoxW(owner, t.c_str(), title.c_str(), MB_OKCANCEL | MB_ICONQUESTION) == IDOK ? 1000 : IDCANCEL;
    });
    return r >= 1000 && r < 1000 + (int)choices.size() ? r - 1000 : -1;
}

bool askText(HWND owner, const std::wstring& title, const std::wstring& text, std::wstring& value, const std::wstring& okLabel) {
    return askTextChoice(owner, title, text, value, {okLabel}) == 0;
}

int askTextChoice(HWND owner, const std::wstring& title, const std::wstring& text, std::wstring& value, const std::vector<std::wstring>& choices) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{sizeof wc};
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = dialogProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"CJUIAskText";
        registered = RegisterClassExW(&wc) != 0;
    }
    Dialog d;
    d.owner = owner ? GetAncestor(owner, GA_ROOT) : nullptr;
    d.pal = menuPalette();
    d.title = title;
    d.text = text;
    d.w = 520;
    d.buttons.clear();
    for (size_t i = 0; i < choices.size(); ++i) d.buttons.push_back({choices[i], i == 0 ? IDOK : (int)(1000 + i), {}});
    d.buttons.push_back({L"Cancel", IDCANCEL, {}});
    d.hwnd = CreateWindowExW(0, L"CJUIAskText", title.c_str(), WS_POPUP, 0, 0, 10, 10, d.owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!d.hwnd || !d.gfx.init(d.hwnd)) { if (d.hwnd) DestroyWindow(d.hwnd); return -1; }
    SetWindowLongPtrW(d.hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&d));
    UINT dpi = d.owner ? uiDpiOf(d.owner) : 96;   // (0.185)
    if (!dpi) dpi = 96;
    d.scale = dpi / 96.0f;
    d.gfx.setDpi(dpi);
    d.edit = CreateWindowExW(0, L"EDIT", value.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, d.hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (d.edit && editHook()) editHook()(d.edit);
    d.layout();
    d.font = CreateFontW(-(int)std::lround(14 * d.scale), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SendMessageW(d.edit, WM_SETFONT, reinterpret_cast<WPARAM>(d.font), FALSE);
    const Rect er = d.editR;
    SetWindowPos(d.edit, nullptr, (int)std::lround((er.x + 10) * d.scale), (int)std::lround((er.y + 8) * d.scale), (int)std::lround((er.w - 20) * d.scale),
                 (int)std::lround(20 * d.scale), SWP_NOZORDER);
    RECT o{};
    if (d.owner && IsWindowVisible(d.owner)) GetWindowRect(d.owner, &o);
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &o, 0);
    const int pw = (int)std::lround(d.w * d.scale), ph = (int)std::lround(d.h * d.scale);
    SetWindowPos(d.hwnd, HWND_TOP, (o.left + o.right - pw) / 2, (o.top + o.bottom - ph) / 2 - (int)(20 * d.scale), pw, ph, SWP_NOACTIVATE);
    const DWORD round = 2;
    DwmSetWindowAttribute(d.hwnd, 33, &round, sizeof round);
    d.gfx.resize((UINT)pw, (UINT)ph);
    const bool ownerWasEnabled = d.owner && IsWindowEnabled(d.owner);
    if (ownerWasEnabled) EnableWindow(d.owner, FALSE);
    showFadingIn(d.hwnd, SW_SHOW);
    SetForegroundWindow(d.hwnd);
    SetFocus(d.edit);
    SendMessageW(d.edit, EM_SETSEL, 0, -1);
    speak(d.hwnd, title + (d.text.empty() ? L"" : L". " + d.text) + L". Type, then Enter to finish or Esc to cancel.");   // (suite 0.276)
    MSG msg;
    while (!d.done) {
        if (!GetMessageW(&msg, nullptr, 0, 0)) { PostQuitMessage((int)msg.wParam); d.result = IDCANCEL; break; }
        if (msg.message == WM_KEYDOWN && msg.hwnd == d.edit && (msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE)) {
            d.finish(msg.wParam == VK_RETURN ? IDOK : IDCANCEL);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    const int picked = d.result == IDOK ? 0 : d.result >= 1000 && d.result < 1000 + (int)choices.size() ? d.result - 1000 : -1;
    if (picked >= 0) {
        const int n = GetWindowTextLengthW(d.edit);
        std::wstring t((size_t)n, L'\0');
        if (n) GetWindowTextW(d.edit, t.data(), n + 1);
        value = t;
    }
    if (ownerWasEnabled) EnableWindow(d.owner, TRUE);
    SetWindowLongPtrW(d.hwnd, GWLP_USERDATA, 0);
    DestroyWindow(d.hwnd);
    if (d.font) DeleteObject(d.font);
    if (d.editBrush) DeleteObject(d.editBrush);
    if (d.owner) SetForegroundWindow(d.owner);
    return picked;
}

}  // namespace cjui
