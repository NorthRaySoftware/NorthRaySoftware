// The picker (0.171; a window of cards since 0.189): for anything to choose, a card window over the page with a search
// box and the matches as cards under it (the current one marked) and, for lists the author adds to, a last card that adds
// what was typed. A card shows the book's cover, the entry's portrait or the item's mark when it has one, else just its
// words. Arrows move (Up and Down by rows; Left and Right while the search box is empty), Enter chooses, Esc or a click
// outside closes. With "several", cards are ticked and unticked and Done closes.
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
constexpr float kGap = 10.0f;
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
    picker_.several = false;
    picker_.onDone = nullptr;
    picker_.scroll = 0;
    for (size_t i = 0; i < picker_.items.size(); ++i)
        if (picker_.items[i].current) { picker_.sel = (int)i; break; }
    setFieldText(FPicker, "");
    focusFieldSoon_ = FPicker;
    invalidate();
}

void StudioApp::openPickerSeveral(const std::wstring& title, std::vector<PickItem> items, std::function<void()> onDone) {
    openPicker(title, std::move(items));
    picker_.several = true;
    picker_.onDone = std::move(onDone);
    picker_.sel = 0;
}

void StudioApp::closePicker() {
    if (!picker_.open) return;
    picker_.open = false;
    picker_.items.clear();
    picker_.onAdd = nullptr;
    auto done = std::move(picker_.onDone);
    picker_.onDone = nullptr;
    picker_.several = false;
    if (done) done();
    setFieldText(FPicker, "");
    ShowWindow(fields_[FPicker], SW_HIDE);
    SetFocus(hwnd());
    invalidate();
}

static float pickerWidth(float frameW) { return std::min(880.0f, std::max(260.0f, frameW - 40)); }
static float pickerTop(float frameH) { return std::max(24.0f, std::min(96.0f, frameH * 0.08f)); }

Rect StudioApp::pickerFieldRect() const {
    const float cw = pickerWidth(frameW_);
    const float x = (frameW_ - cw) / 2;
    return {x + 18 + 28, pickerTop(frameH_) + 46, cw - 36 - 28 - (picker_.several ? 96.0f : 0.0f), 34};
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
    const int n = (int)m.size() + (canAdd ? 1 : 0);
    const int cols = std::max(1, picker_.cols);
    if (vk == VK_ESCAPE) { closePicker(); return true; }
    if (vk == VK_DOWN) picker_.sel = n ? std::min(n - 1, picker_.sel + cols) : 0;
    else if (vk == VK_UP) picker_.sel = n ? std::max(0, picker_.sel - cols) : 0;
    else if (vk == VK_RIGHT) picker_.sel = n ? std::min(n - 1, picker_.sel + 1) : 0;
    else if (vk == VK_LEFT) picker_.sel = n ? std::max(0, picker_.sel - 1) : 0;
    else if (vk == VK_HOME) picker_.sel = 0;
    else if (vk == VK_END) picker_.sel = std::max(0, n - 1);
    else if (vk == VK_RETURN) {
        if (n == 0) { if (picker_.several) closePicker(); return true; }
        const int s = std::clamp(picker_.sel, 0, n - 1);
        if (s < (int)m.size()) {
            PickItem& it = picker_.items[(size_t)m[(size_t)s]];
            if (picker_.several) {
                it.current = !it.current;
                if (it.act) it.act();
                announce(it.label + (it.current ? L", ticked" : L", not ticked"));
            } else {
                auto act = it.act;
                closePicker();
                if (act) act();
            }
        } else {
            const std::wstring typed = w(fieldText(FPicker));
            auto add = picker_.onAdd;
            closePicker();
            if (add) add(typed);
        }
        invalidate();
        return true;
    } else return false;
    if (n > 0 && picker_.sel < (int)m.size()) {
        const PickItem& it = picker_.items[(size_t)m[(size_t)picker_.sel]];
        announce(it.label + (it.detail.empty() ? L"" : L", " + it.detail) + (it.current ? (picker_.several ? L", ticked" : L", chosen") : L"") + L", " +
                 std::to_wstring(picker_.sel + 1) + L" of " + std::to_wstring(n));
    }
    invalidate();
    return true;
}

// One card: the picture (a cover, a portrait or a mark) above the words when the window shows pictures, else the words.
void StudioApp::drawPickCard(const PickItem& it, const Rect& r, bool selected, bool visual) {
    softShadow(r, 10, selected ? 0.7f : 0.2f);
    gfx_.fillRounded(r, 10, selected ? pal_.surface.mix(pal_.ribbon, pal_.dark ? 0.16f : 0.08f) : pal_.surface);
    gfx_.strokeRounded(r, 10, it.current ? pal_.ribbon : selected ? pal_.ribbon.withAlpha(0.6f) : pal_.rule, it.current ? 2.0f : 1.0f);
    float ty = r.y + 10;
    if (visual) {
        const Rect pic{r.x + 10, r.y + 10, r.w - 20, r.h - 64};
        bool drawn = false;
        if (!it.book.empty())
            if (const studio::Book* b = lib_ ? lib_->book(it.book) : nullptr) {
                // A cover in the book's proportions, centred.
                const float ch = pic.h, cw2 = std::min(pic.w, ch * 0.66f);
                drawCover({pic.x + (pic.w - cw2) / 2, pic.y, cw2, ch}, *b);
                drawn = true;
            }
        if (!drawn && !it.entry.empty())
            if (const studio::Entry* e = lib_ ? lib_->entry(it.entry) : nullptr) {
                const float d = std::min(pic.w, pic.h);
                drawPortrait(*e, {pic.x + (pic.w - d) / 2, pic.y + (pic.h - d) / 2, d, d}, d / 2);
                drawn = true;
            }
        if (!drawn && !it.photo.empty()) {   // an author (0.190)
            const float d = std::min(pic.w, pic.h);
            drawAuthorPhoto(it.label, it.photo == "-" ? std::string() : it.photo, {pic.x + (pic.w - d) / 2, pic.y + (pic.h - d) / 2, d, d});
            drawn = true;
        }
        if (!drawn) {
            gfx_.fillRounded(pic, 8, pal_.sunken);
            std::wstring mk = it.mark;
            if (mk.empty() && !it.label.empty()) mk = std::wstring(1, (wchar_t)towupper(it.label[0]));
            gfx_.text(mk, pic, Font::SerifTitle, pal_.inkMuted, {Align::Center, false, false, true});
        }
        ty = pic.bottom() + 6;
    }
    const float lh = r.bottom() - ty - (it.detail.empty() ? 6 : 24);
    gfx_.text(it.label, {r.x + 10, ty, r.w - 20, std::max(18.0f, lh)}, it.current ? Font::SmallStrong : Font::Small, pal_.ink,
              {visual ? Align::Center : Align::Left, true, false, true});
    if (!it.detail.empty())
        gfx_.text(it.detail, {r.x + 10, r.bottom() - 24, r.w - 20, 18}, Font::Small, pal_.inkFaint, {visual ? Align::Center : Align::Left, false, true, true});
    if (it.current) {
        // A tick in the corner.
        const float cx = r.right() - 14, cy = r.y + 14;
        gfx_.circle(cx, cy, 8, pal_.ribbon, true);
        gfx_.line(cx - 4, cy, cx - 1, cy + 3, cjui::hexColor("#FFFFFF"), 1.8f);
        gfx_.line(cx - 1, cy + 3, cx + 4, cy - 3, cjui::hexColor("#FFFFFF"), 1.8f);
    }
}

void StudioApp::drawPicker() {
    if (!picker_.open) return;
    const float a = anim("picker#open", 1.0f, 22.0f);
    const Rect all{0, 0, frameW_, frameH_};
    gfx_.fill(all, pal_.ink.withAlpha(0.28f * a));
    addHit("picker:back", all, [this] { closePicker(); }, false);
    const auto m = pickerMatches();
    const bool canAdd = picker_.onAdd && !picker_.addLabel.empty();
    const int n = (int)m.size() + (canAdd ? 1 : 0);
    bool visual = false;
    for (const PickItem& it : picker_.items) if (!it.book.empty() || !it.entry.empty() || !it.mark.empty() || !it.photo.empty()) { visual = true; break; }
    const float cw = pickerWidth(frameW_);
    const float x = (frameW_ - cw) / 2, top = pickerTop(frameH_);
    // Cards: with pictures 150 x 170, else 180 x 62 (two lines of words and a detail).
    const float cardW = visual ? 150.0f : 180.0f, cardH = visual ? 178.0f : 62.0f;
    const float inner = cw - 36;
    const int cols = std::max(1, (int)((inner + kGap) / (cardW + kGap)));
    picker_.cols = cols;
    const float cwEach = (inner - kGap * (cols - 1)) / cols;
    const int rowsAll = (n + cols - 1) / cols;
    const float maxListH = std::max(cardH + 8, frameH_ - top - 46 - 34 - 16 - 40 - 24);
    const float listH = n ? std::min(maxListH, rowsAll * (cardH + kGap)) : 40;
    const Rect card{x, top - 8 * (1 - a), cw, 46 + 34 + 16 + listH + 30};
    addHit("picker:card", card, [] {}, false);   // a click inside is not a click outside
    softShadow(card, 14, a);
    gfx_.fillRounded(card, 14, pal_.surface);
    gfx_.strokeRounded(card, 14, pal_.rule);
    gfx_.text(picker_.title, {card.x + 18, card.y + 10, card.w - 36, 28}, Font::BodyStrong, pal_.ink, {Align::Left, false, true, true});
    const Rect sb{card.x + 18, card.y + 46, card.w - 36 - (picker_.several ? 96.0f : 0.0f), 34};
    gfx_.fillRounded(sb, 8, pal_.sunken);
    gfx_.strokeRounded(sb, 8, GetFocus() == fields_[FPicker] ? pal_.ribbon : pal_.rule);
    cjui::drawIcon(gfx_, cjui::Icon::Search, {sb.x + 8, sb.y + 9, 16, 16}, pal_.inkMuted, 1.4f);
    if (picker_.several) button("picker:done", {sb.right() + 10, sb.y, 86, 34}, L"Done", [this] { closePicker(); }, true);
    const float y0 = sb.bottom() + 12;
    picker_.sel = n ? std::clamp(picker_.sel, 0, n - 1) : 0;
    if (n == 0) {
        gfx_.text(L"Nothing matches. Try fewer letters, or another word.", {card.x + 18, y0, card.w - 36, 36}, Font::Small, pal_.inkMuted,
                  {Align::Left, false, true, true});
        return;
    }
    // Keep the chosen card in view as the arrows move; the wheel scrolls too.
    const float content = rowsAll * (cardH + kGap);
    const int selRow = picker_.sel / cols;
    const float selTop = selRow * (cardH + kGap);
    if (selTop < picker_.scroll) picker_.scroll = selTop;
    if (selTop + cardH > picker_.scroll + listH) picker_.scroll = selTop + cardH - listH;
    picker_.scroll = std::clamp(picker_.scroll, 0.0f, std::max(0.0f, content - listH));
    const Rect listR{card.x + 8, y0, card.w - 16, listH};
    pickerList_ = listR;
    pickerContent_ = content;
    gfx_.pushClip(listR);
    setHitClip(listR);
    for (int i = 0; i < n; ++i) {
        const int row = i / cols, col = i % cols;
        const Rect r{card.x + 18 + col * (cwEach + kGap), y0 + row * (cardH + kGap) - picker_.scroll + 2, cwEach, cardH};
        if (r.bottom() < listR.y || r.y > listR.bottom()) continue;
        const std::string id = "picker:row:" + std::to_string(i);
        if (i < (int)m.size()) {
            PickItem& it = picker_.items[(size_t)m[(size_t)i]];
            addHit(id, r, [this, i, idx = m[(size_t)i]] {
                picker_.sel = i;
                PickItem& x2 = picker_.items[(size_t)idx];
                if (picker_.several) { x2.current = !x2.current; if (x2.act) x2.act(); invalidate(); return; }
                auto act = x2.act;
                closePicker();
                if (act) act();
            }, false);
            accessible(id, it.label + (it.detail.empty() ? L"" : L", " + it.detail), picker_.several ? cjui::AccRole::CheckBox : cjui::AccRole::ListItem,
                       it.current ? 1 : 0);
            drawPickCard(it, r, picker_.sel == i || hovered(id), visual);
        } else {
            const std::wstring typed = w(fieldText(FPicker));
            addHit(id, r, [this, typed] { auto add = picker_.onAdd; closePicker(); if (add) add(typed); }, false);
            const std::wstring lbl = L"+ " + picker_.addLabel + (typed.empty() ? std::wstring() : L" \u201C" + typed + L"\u201D");
            accessible(id, lbl);
            const bool sel = picker_.sel == i || hovered(id);
            gfx_.fillRounded(r, 10, sel ? pal_.ribbon.withAlpha(0.12f) : pal_.sunken);
            gfx_.strokeRounded(r, 10, pal_.ribbon.withAlpha(0.6f), 1.2f);
            gfx_.text(lbl, r.inset(10), Font::SmallStrong, pal_.ribbon, {Align::Center, true, false, true});
        }
    }
    setHitClip({});
    gfx_.popClip();
    const int ticked = picker_.several ? (int)std::count_if(picker_.items.begin(), picker_.items.end(), [](const PickItem& p) { return p.current; }) : 0;
    std::wstring foot = plural(m.size(), L"match", L"matches");
    if (picker_.several) foot = std::to_wstring(ticked) + L" chosen · " + foot;
    gfx_.text(foot + (content > listH ? L" · scroll for more" : L""), {card.x + 18, card.bottom() - 26, card.w - 36, 20}, Font::Small, pal_.inkFaint,
              {Align::Left, false, true, true});
}

}  // namespace nrs
