// The side panel (0.130): what used to be a page's "⋯" and "… tools ▾" menus, drawn into the page at its right.
// Choices (Kind, Gender, Race, how its icon shows) are chips that open their options in place; actions are icon tiles
// in a grid under small headings. The same ToolItem lists still make the menus (right-click, the search box), so a
// tool is written once and shows both ways.
#include "studio_app.hpp"

#include "cjui/icons.hpp"
#include "cjui/menu.hpp"

#include <algorithm>
#include <cwctype>

namespace nrs {

using cjui::Align;
using cjui::Font;
using cjui::Rect;
using cjui::narrow;

// Asked from a function that would show a menu of choices: while capturing, record them and change nothing;
// with a pick given, use it; otherwise ask with the menu as before.
int StudioApp::choose(const std::vector<std::wstring>& items, int checked, int pick) {
    if (capture_) {
        capture_->options = items;
        capture_->current = checked;
        capture_->asked = true;
        return -1;
    }
    if (pick != -2) return pick;
    std::vector<cjui::MenuItem> menu;
    for (size_t i = 0; i < items.size(); ++i) menu.push_back(cjui::MenuItem::item(items[i], (UINT)i + 1, {}, true, (int)i == checked));
    POINT pt;
    GetCursorPos(&pt);
    const UINT c = cjui::showMenu(hwnd(), menu, pt, pal_);
    return c >= 1 && c <= items.size() ? (int)c - 1 : -1;
}

StudioApp::ToolItem StudioApp::choiceFrom(std::wstring label, std::wstring value, std::function<void(int)> run) {
    ChoiceCapture c;
    capture_ = &c;
    run(-2);
    capture_ = nullptr;
    return ToolItem::choice(std::move(label), std::move(value), c.options, c.current, [run](int i) { run(i); });
}

namespace {
// Long menu wording made short enough for a tile ("Replace all its text with what you've copied" stays, wrapped).
std::wstring tileLabel(std::wstring l) {
    while (!l.empty() && (l.back() == L'…' || l.back() == L'.')) l.pop_back();
    return l;
}
bool dangerous(const std::wstring& l) { return l.rfind(L"Move to Trash", 0) == 0 || l.rfind(L"Remove", 0) == 0 || l.rfind(L"Delete", 0) == 0; }
}  // namespace

float StudioApp::drawInspector(const Rect& r, const std::string& id, const std::wstring& title, const std::vector<ToolItem>& items, float& scroll,
                               float& content) {
    gfx_.pushClip(r);
    setHitClip(r);
    const float pad = 16, x = r.x + pad, cw = r.w - pad * 2;
    float y = r.y + 16 - scroll;
    const cjui::Color danger = pal_.dark ? cjui::hexColor("#E58A73") : cjui::hexColor("#B4442C");
    if (!title.empty()) {
        gfx_.text(title, {x, y, cw, 16}, Font::Label, pal_.inkFaint, {Align::Left, false, true});
        y += 26;
    }
    // A run of actions becomes a grid of tiles: three across (two on a narrow panel).
    std::vector<const ToolItem*> tiles;
    auto flushTiles = [&]() {
        if (tiles.empty()) return;
        const int cols = cw >= 270 ? 3 : 2;
        const float gap = 8, tw = (cw - gap * (cols - 1)) / cols;
        for (size_t i = 0; i < tiles.size(); i += (size_t)cols) {
            // A row is as tall as its longest label (up to three lines).
            float lh = 0;
            for (size_t k = i; k < std::min(tiles.size(), i + (size_t)cols); ++k)
                lh = std::max(lh, gfx_.measureHeight(tileLabel(tiles[k]->label), tw - 12, Font::Small));
            lh = std::min(lh, 46.0f);
            const float th = 40 + lh + 10;
            for (size_t k = i; k < std::min(tiles.size(), i + (size_t)cols); ++k) {
                const ToolItem& t = *tiles[k];
                const Rect b{x + (float)(k - i) * (tw + gap), y, tw, th};
                const std::string hid = id + ":t:" + narrow(t.label);
                const bool on = t.enabled && (bool)t.act;
                if (on) addHit(hid, b, [this, act = t.act] { commitFields(); act(); invalidate(); });
                const float hv = on ? hoverAmount(hid) : 0;
                const bool bad = dangerous(t.label);
                const cjui::Color ink = !on ? pal_.inkFaint : bad ? danger : pal_.ink;
                if (hv > 0.01f) softShadow(b, 10, 0.5f * hv);
                gfx_.fillRounded(b, 10, t.checked ? pal_.ribbon.withAlpha(pal_.dark ? 0.22f : 0.13f) : pal_.surface.mix(pal_.sunken, 0.25f + 0.3f * hv));
                gfx_.strokeRounded(b, 10, t.checked ? pal_.ribbon.withAlpha(0.6f) : pal_.rule.mix(bad ? danger : pal_.inkFaint, 0.4f * hv));
                const cjui::Icon ic = t.icon != cjui::Icon::None ? t.icon : cjui::iconFor(t.label);
                cjui::drawIcon(gfx_, ic != cjui::Icon::None ? ic : cjui::Icon::Spark, {b.x + (b.w - 22) / 2, b.y + 11, 22, 22}, ink, 1.6f);
                gfx_.text(tileLabel(t.label), {b.x + 6, b.y + 40, b.w - 12, lh + 2}, Font::Small, ink, {Align::Center, true, true});
                tooltip(hid, t.label);
                if (focused(hid)) focusRing(b);
            }
            y += th + gap;
        }
        tiles.clear();
        y += 4;
    };
    // Within each group (between headings and lines), its choices first, then its tiles, so a tile never sits alone
    // between two choices.
    std::vector<ToolItem> ordered;
    {
        std::vector<ToolItem> choices, actions;
        auto flush = [&] {
            for (auto& c : choices) ordered.push_back(std::move(c));
            for (auto& a : actions) ordered.push_back(std::move(a));
            choices.clear();
            actions.clear();
        };
        for (const ToolItem& t : items) {
            if (t.kind == 1 || t.kind == 2) { flush(); ordered.push_back(t); continue; }
            if (t.kind == 3 || !t.sub.empty()) choices.push_back(t);
            else actions.push_back(t);
        }
        flush();
    }
    for (const ToolItem& t : ordered) {
        if (t.kind == 1) { flushTiles(); y += 6; continue; }
        if (t.kind == 2) {
            flushTiles();
            y += 6;
            std::wstring h = t.label;
            for (auto& ch : h) ch = (wchar_t)towupper(ch);
            gfx_.text(h, {x, y, cw, 16}, Font::Label, pal_.inkFaint, {Align::Left, false, true});
            y += 22;
            continue;
        }
        // A choice, or a menu shown as one: a row with its name and a chip for what it's set to.
        const bool isChoice = t.kind == 3;
        if (isChoice || !t.sub.empty()) {
            flushTiles();
            std::vector<std::wstring> opts;
            std::vector<std::function<void()>> acts;
            int cur = -1;
            if (isChoice) {
                opts = t.options;
                cur = t.current;
            } else {
                for (const ToolItem& s : t.sub) {
                    if (s.kind != 0 || !s.sub.empty()) continue;
                    if (s.checked) cur = (int)opts.size();
                    opts.push_back(s.label);
                    acts.push_back(s.enabled ? s.act : std::function<void()>());
                }
            }
            const std::wstring value = isChoice ? (t.value.empty() ? std::wstring(L"Not set") : t.value)
                                                : cur >= 0 ? tileLabel(opts[(size_t)cur]) : std::wstring(L"Choose");
            const std::string cid = id + ":c:" + narrow(t.label);
            const bool open = inspectorOpen_ == cid;
            const Rect row{x, y, cw, 34};
            const bool usable = !opts.empty();
            if (usable) addHit(cid, row, [this, cid] { inspectorOpen_ = inspectorOpen_ == cid ? std::string() : cid; invalidate(); });
            const float hv = usable ? hoverAmount(cid) : 0;
            gfx_.fillRounded(row, 9, open ? pal_.surface : pal_.surface.mix(pal_.sunken, 0.25f + 0.3f * hv));
            gfx_.strokeRounded(row, 9, open ? pal_.ribbon.withAlpha(0.55f) : pal_.rule.mix(pal_.inkFaint, 0.4f * hv));
            float lx = row.x + 10;
            if (t.icon != cjui::Icon::None) {
                cjui::drawIcon(gfx_, t.icon, {lx, row.y + 9, 16, 16}, pal_.inkMuted, 1.4f);
                lx += 24;
            }
            // The value as a chip at the right, in its colour when it has one.
            const float vw = std::min(gfx_.measureWidth(value, Font::SmallStrong) + 22, cw * 0.58f);
            const Rect chip{row.right() - vw - 26, row.y + 6, vw, 22};
            const cjui::Color cc = t.hasChipColour ? t.chipColour : pal_.ribbon;
            gfx_.fillRounded(chip, 11, cc.withAlpha(pal_.dark ? 0.26f : 0.14f));
            gfx_.text(value, chip.inset(9, 0), Font::SmallStrong, usable ? pal_.ink : pal_.inkFaint, {Align::Center, false, true, true});
            gfx_.text(t.label, {lx, row.y, chip.x - lx - 8, row.h}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
            if (usable)
                cjui::drawIcon(gfx_, open ? cjui::Icon::Up : cjui::Icon::Down, {row.right() - 22, row.y + 11, 12, 12}, pal_.inkFaint, 1.4f);
            tooltip(cid, usable ? t.label + L": " + value : t.label);
            if (focused(cid)) focusRing(row);
            y += row.h + 6;
            if (open) {
                // Its options, as chips that wrap, the current one marked.
                float ox = x + 4, oy = y + 2;
                for (size_t i = 0; i < opts.size(); ++i) {
                    const std::wstring ol = tileLabel(opts[i]);
                    const bool hasIcon = i < t.optionIcons.size() && t.optionIcons[i] != cjui::Icon::None;
                    const bool hasSw = i < t.optionColours.size();
                    const float ow = std::min(gfx_.measureWidth(ol, (int)i == cur ? Font::SmallStrong : Font::Small) + 22 + (hasIcon || hasSw ? 20 : 0), cw - 8);
                    if (ox + ow > x + cw && ox > x + 4) { ox = x + 4; oy += 32; }
                    const Rect o{ox, oy, ow, 26};
                    const std::string oid = cid + ":" + std::to_string(i);
                    const bool sel = (int)i == cur;
                    addHit(oid, o, [this, i, pick = t.pick, act = i < acts.size() ? acts[i] : std::function<void()>()] {
                        inspectorOpen_.clear();
                        commitFields();
                        if (pick) pick((int)i);
                        else if (act) act();
                        invalidate();
                    });
                    const float oh = hoverAmount(oid);
                    gfx_.fillRounded(o, 13, sel ? pal_.ribbon.withAlpha(pal_.dark ? 0.32f : 0.2f) : pal_.paper.mix(pal_.sunken, 0.3f + 0.4f * oh));
                    gfx_.strokeRounded(o, 13, sel ? pal_.ribbon : pal_.rule.mix(pal_.inkFaint, 0.5f * oh));
                    float tx = o.x + 11;
                    if (hasSw) { gfx_.circle(tx + 6, o.y + 13, 6, t.optionColours[i], true); tx += 18; }
                    else if (hasIcon) { cjui::drawIcon(gfx_, t.optionIcons[i], {tx, o.y + 5, 16, 16}, pal_.ink, 1.4f); tx += 20; }
                    gfx_.text(ol, {tx, o.y, o.right() - tx - 8, o.h}, sel ? Font::SmallStrong : Font::Small, pal_.ink, {Align::Left, false, true, true});
                    if (focused(oid)) focusRing(o);
                    ox += ow + 6;
                }
                y = oy + 26 + 12;
            }
            continue;
        }
        tiles.push_back(&t);
    }
    flushTiles();
    content = y + scroll - r.y + 12;
    clearHitClip();
    gfx_.popClip();
    return content;
}

// The card at the right of a page (0.131): the page's own card (its design, an edition, the chapter's details) and
// its tools as two tabs; or the tools alone.
void StudioApp::toolsCard(const Rect& r, const std::string& key, const std::wstring& ownLabel, const std::function<void(const Rect&)>& drawOwn,
                          const std::vector<ToolItem>& extra) {
    std::vector<ToolItem> tools = extra;
    // Each tools menu the page registered, as a group headed by its name when there are several (a calendar's tools,
    // then the bible's); the same menu registered twice counts once.
    std::vector<std::wstring> seen;
    const bool several = pageToolGroups_.size() > 1;
    for (const auto& [label, fn] : pageToolGroups_) {
        if (!fn || std::find(seen.begin(), seen.end(), label) != seen.end()) continue;
        seen.push_back(label);
        auto items = fn();
        if (items.empty()) continue;
        if (!tools.empty()) tools.push_back(ToolItem::line());
        if (several || !extra.empty()) {
            const bool startsWithHeading = items[0].kind == 2;
            if (!startsWithHeading) tools.push_back(ToolItem::heading(label));
        }
        for (auto& t : items) tools.push_back(t);
    }
    const bool hasOwn = (bool)drawOwn, hasTools = !tools.empty();
    if (!hasOwn && !hasTools) return;
    int& tab = cardTab_[key];
    if (!hasTools) tab = 0;
    if (!hasOwn) tab = 1;
    Rect body = r;
    if (hasOwn && hasTools) {
        segmented("card:" + key, {r.x + 14, r.y + 12, r.w - 28, 30}, {ownLabel, L"Tools"}, tab, [this, key](int i) {
            cardTab_[key] = i;
            if (key == "writing") {   // Writing's tabs are its Details setting (F4)
                settings_.writingDetails = i == 0;
                if (i == 1) settings_.writingPanel = true;
                saveSettings();
            }
            toolsScroll_ = 0;
            inspectorOpen_.clear();
            invalidate();
        });
        body = {r.x, r.y + 48, r.w, r.h - 48};
    }
    if (tab == 0) { drawOwn(body); return; }
    toolsShown_ = true;
    std::wstring title = pageToolGroups_.size() == 1 ? pageToolGroups_[0].first : std::wstring();
    for (auto& ch : title) ch = (wchar_t)towupper(ch);
    drawInspector(body.inset(0, 2), "tools:" + key, hasOwn ? std::wstring() : title, tools, toolsScroll_, toolsContent_);
}

}  // namespace nrs
