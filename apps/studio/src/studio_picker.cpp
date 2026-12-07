// The searchable picker (0.171): for any long list, a card over the page with a search box, the matches listed under it
// (the current one marked) and, for lists the author adds to, a last row that adds what was typed. Up/Down move, Enter
// chooses, Esc or a click outside closes. Short lists don't come here: they are chips or a segmented control.
#include "studio_app.hpp"

#include <algorithm>

namespace nrs {

namespace {
std::wstring w(const std::string& s) { return cjui::widen(s); }
std::wstring lowerW(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}
std::wstring plural(size_t n, const wchar_t* one, const wchar_t* many) { return std::to_wstring(n) + L" " + (n == 1 ? one : many); }
constexpr int kMaxRows = 10;
constexpr float kRowH = 34.0f;
}  // namespace

void StudioApp::openPicker(const std::wstring& title, std::vector<PickItem> items, const std::wstring& addLabel,
                           std::function<void(const std::wstring&)> onAdd) {
    commitFields();
    picker_.open = true;
    picker_.title = title;
    picker_.items = std::move(items);
    picker_.addLabel = addLabel;
    picker_.onAdd = std::move(onAdd);
    picker_.sel = 0;
    for (size_t i = 0; i < picker_.items.size(); ++i)
        if (picker_.items[i].current) { picker_.sel = (int)i; break; }
    setFieldText(FPicker, "");
    focusFieldSoon_ = FPicker;
    invalidate();
}

void StudioApp::closePicker() {
    if (!picker_.open) return;
    picker_.open = false;
    picker_.items.clear();
    picker_.onAdd = nullptr;
    setFieldText(FPicker, "");
    ShowWindow(fields_[FPicker], SW_HIDE);
    SetFocus(hwnd());
    invalidate();
}

Rect StudioApp::pickerFieldRect() const {
    const float cw = std::min(520.0f, std::max(240.0f, frameW_ - 40));
    const float x = (frameW_ - cw) / 2;
    return {x + 18 + 28, 96 + 46, cw - 36 - 28, 34};
}

// Indices into items of what matches the typed words (all of them, anywhere in the label or detail).
std::vector<int> StudioApp::pickerMatches() const {
    std::vector<std::wstring> words;
    {
        const std::wstring q = lowerW(w(fieldText(FPicker)));
        std::wstring cur;
        for (wchar_t c : q) {
            if (c == L' ') { if (!cur.empty()) words.push_back(cur); cur.clear(); }
            else cur += c;
        }
        if (!cur.empty()) words.push_back(cur);
    }
    std::vector<int> out;
    for (size_t i = 0; i < picker_.items.size(); ++i) {
        const std::wstring t = lowerW(picker_.items[i].label + L" " + picker_.items[i].detail);
        bool ok = true;
        for (auto& wd : words) if (t.find(wd) == std::wstring::npos) { ok = false; break; }
        if (ok) out.push_back((int)i);
    }
    return out;
}

bool StudioApp::pickerKey(WPARAM vk) {
    if (!picker_.open) return false;
    const auto m = pickerMatches();
    const bool canAdd = picker_.onAdd && !picker_.addLabel.empty();
    const int rows = std::min((int)m.size(), kMaxRows) + (canAdd ? 1 : 0);
    if (vk == VK_ESCAPE) { closePicker(); return true; }
    if (vk == VK_DOWN) picker_.sel = rows ? (picker_.sel + 1) % rows : 0;
    else if (vk == VK_UP) picker_.sel = rows ? (picker_.sel + rows - 1) % rows : 0;
    else if (vk == VK_RETURN) {
        if (rows == 0) return true;
        const int s = std::clamp(picker_.sel, 0, rows - 1);
        if (s < (int)std::min((int)m.size(), kMaxRows)) {
            auto act = picker_.items[(size_t)m[(size_t)s]].act;
            closePicker();
            if (act) act();
        } else {
            const std::wstring typed = w(fieldText(FPicker));
            auto add = picker_.onAdd;
            closePicker();
            if (add) add(typed);
        }
        return true;
    } else return false;
    invalidate();
    return true;
}

void StudioApp::drawPicker() {
    if (!picker_.open) return;
    const float a = anim("picker#open", 1.0f, 22.0f);
    const Rect all{0, 0, frameW_, frameH_};
    gfx_.fill(all, pal_.ink.withAlpha(0.28f * a));
    addHit("picker:back", all, [this] { closePicker(); }, false);
    const auto m = pickerMatches();
    const bool canAdd = picker_.onAdd && !picker_.addLabel.empty();
    const int shown = std::min((int)m.size(), kMaxRows);
    const int rows = shown + (canAdd ? 1 : 0);
    const float cw = std::min(520.0f, std::max(240.0f, frameW_ - 40));
    const float x = (frameW_ - cw) / 2;
    const float listH = rows ? rows * kRowH + 8 : 40;
    const float more = (int)m.size() > shown ? 24.0f : 0.0f;
    const Rect card{x, 96 - 8 * (1 - a), cw, 46 + 34 + 16 + listH + more + 14 + 22};
    addHit("picker:card", card, [] {}, false);   // a click inside is not a click outside
    softShadow(card, 14, a);
    gfx_.fillRounded(card, 14, pal_.surface);
    gfx_.strokeRounded(card, 14, pal_.rule);
    gfx_.text(picker_.title, {card.x + 18, card.y + 10, card.w - 36, 28}, Font::BodyStrong, pal_.ink, {Align::Left, false, true, true});
    const Rect sb{card.x + 18, card.y + 46, card.w - 36, 34};
    gfx_.fillRounded(sb, 8, pal_.sunken);
    gfx_.strokeRounded(sb, 8, GetFocus() == fields_[FPicker] ? pal_.ribbon : pal_.rule);
    cjui::drawIcon(gfx_, cjui::Icon::Search, {sb.x + 8, sb.y + 9, 16, 16}, pal_.inkMuted, 1.4f);
    float y = sb.bottom() + 12;
    picker_.sel = rows ? std::clamp(picker_.sel, 0, rows - 1) : 0;
    if (rows == 0) {
        gfx_.text(L"Nothing matches. Try fewer letters, or another word.", {card.x + 18, y, card.w - 36, 36}, Font::Small, pal_.inkMuted,
                  {Align::Left, false, true, true});
        y += 40;
    } else {
        const float selY = slideTo("picker#sel", y + 4 + kRowH * picker_.sel);
        gfx_.fillRounded({card.x + 8, selY, card.w - 16, kRowH}, 8, pal_.ribbon.withAlpha(pal_.dark ? 0.18f : 0.12f));
        for (int i = 0; i < rows; ++i) {
            const Rect r{card.x + 8, y + 4 + kRowH * i, card.w - 16, kRowH};
            const std::string id = "picker:row:" + std::to_string(i);
            if (i < shown) {
                const PickItem& it = picker_.items[(size_t)m[(size_t)i]];
                addHit(id, r, [this, act = it.act] { closePicker(); if (act) act(); }, false);
                if (hovered(id) && picker_.sel != i) gfx_.fillRounded(r, 8, pal_.ink.withAlpha(0.04f));
                if (it.current) gfx_.circle(r.x + 14, r.y + kRowH / 2, 4, pal_.ribbon, true);
                const float dw = it.detail.empty() ? 0 : std::min(gfx_.measureWidth(it.detail, Font::Small) + 8, r.w * 0.4f);
                gfx_.text(it.label, {r.x + 28, r.y, r.w - 40 - dw, kRowH}, it.current ? Font::BodyStrong : Font::Body, pal_.ink,
                          {Align::Left, false, true, true});
                if (dw > 0) gfx_.text(it.detail, {r.right() - dw - 8, r.y, dw, kRowH}, Font::Small, pal_.inkFaint, {Align::Right, false, true, true});
            } else {
                const std::wstring typed = w(fieldText(FPicker));
                addHit(id, r, [this, typed] { auto add = picker_.onAdd; closePicker(); if (add) add(typed); }, false);
                if (hovered(id) && picker_.sel != i) gfx_.fillRounded(r, 8, pal_.ink.withAlpha(0.04f));
                gfx_.text(L"+ " + picker_.addLabel + (typed.empty() ? std::wstring() : L" “" + typed + L"”"),
                          {r.x + 14, r.y, r.w - 28, kRowH}, Font::BodyStrong, pal_.ribbon, {Align::Left, false, true, true});
            }
        }
        y += listH;
    }
    if (more > 0)
        gfx_.text(plural((size_t)((int)m.size() - shown), L"more match", L"more matches") + L". Keep typing to narrow them.",
                  {card.x + 18, y, card.w - 36, 22}, Font::Small, pal_.inkFaint, {Align::Left, false, true, true});
}

}  // namespace nrs
