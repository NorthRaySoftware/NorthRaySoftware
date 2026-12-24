// Worldbuilding › Relationships (0.38.2): the world's own kinds of relationship.
//
// Besides the built-in relationships (Friend of, Lives in, Member of...), a world can have its own: "Admires", read
// from the other side as "Admired by". They come from pasted pages (any Relationships line Writing Studio doesn't know
// becomes one) or are made here, and they're offered in "Add a relationship". The page lists them with how many links
// use each; the panel renames one (its links follow) or changes how it reads from the other side.
#include "studio_app.hpp"
#include <cwctype>
#include "cjui/dialog.hpp"

#include <algorithm>
#include <set>

namespace nrs {

using namespace studio;
using cjui::Align;
using cjui::Font;
using cjui::Rect;

static std::wstring w(const std::string& s) { return widen(s); }
static std::wstring lowercase(std::wstring s) { for (auto& c : s) c = (wchar_t)std::towlower(c); return s; }

void StudioApp::openRelations(const std::string& select) {
    openEntry({});
    wb_.relationsPage = true;
    wb_.scroll = 0;
    const auto list = lib_->customRelations(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    std::string pick = select;
    if (pick.empty() && !list.empty()) pick = list[0].label;
    setFocus(pick.empty() ? Focus{} : Focus{Focus::Relation, pick, {}});
    if (!select.empty()) focusFieldSoon_ = FName;
    invalidate();
}

bool StudioApp::askRelationWords(CustomRelation& r, const std::wstring& context) {
    std::wstring v = w(r.same ? r.label : !r.reverse.empty() ? r.reverse : guessReverseRelation(r.label));
    if (lowercase(v) == lowercase(w(r.label)) && !r.same) v.clear();
    const std::wstring text = (context.empty() ? std::wstring() : context + L"\n\n") + L"A page that says \u201C" + w(r.label) +
                              L" \u2192 Glass\u201D: on Glass\u2019s page it reads as\u2026\n\nNot sure yet? It shows there as "
                              L"\u201CLantern \u2192 " + w(r.label) + L" \u2192 this page\u201D until you say.";
    const int c = cjui::askTextChoice(hwnd(), L"On the other page", text, v, {L"Use this", L"Reads the same both ways", L"Not sure yet"});
    if (c < 0) return false;
    std::string rev = narrow(v);
    while (!rev.empty() && rev.back() == ' ') rev.pop_back();
    if (c == 1 || (c == 0 && lowercase(w(rev)) == lowercase(w(r.label)))) { r.same = true; r.reverse = r.label; }
    else if (c == 2 || rev.empty()) { r.same = false; r.reverse.clear(); }
    else { r.same = false; r.reverse = rev; r.reverse[0] = (char)std::toupper((unsigned char)r.reverse[0]); }
    return true;
}

bool StudioApp::askNewRelations(std::vector<CustomRelation>& fresh) {
    for (size_t i = 0; i < fresh.size(); ++i) {
        const std::wstring ctx = L"A new kind of relationship" + (fresh.size() > 1 ? L" (" + std::to_wstring(i + 1) + L" of " + std::to_wstring(fresh.size()) + L")" : L"") +
                                 L": \u201C" + w(fresh[i].label) + L"\u201D.";
        if (!askRelationWords(fresh[i], ctx)) return false;
    }
    return true;
}

void StudioApp::newRelation() {
    commitFields();
    const Id book = wb_.world.empty() ? wb_.book : Id{};
    auto list = lib_->customRelations(wb_.world, book);
    std::wstring name;
    if (!cjui::askText(hwnd(), L"New kind of relationship", L"How it reads on the page that has it, such as Admires, Made from or Sworn to:", name, L"Next") ||
        name.empty())
        return;
    CustomRelation r{narrow(name), {}};
    r.label[0] = (char)std::toupper((unsigned char)r.label[0]);
    if (!reverseRelation(r.label).empty()) { flash(L"\u201C" + w(r.label) + L"\u201D is built in already, with its other side: " + w(reverseRelation(r.label)) + L".", 6); return; }
    for (auto& c : list) if (lowercase(w(c.label)) == lowercase(w(r.label))) { openRelations(c.label); return; }
    if (!askRelationWords(r, {})) return;
    list.push_back(r);
    lib_->setCustomRelations(wb_.world, book, list);
    openRelations(r.label);
}

void StudioApp::drawRelations(const Rect& r) {
    const Id book = wb_.world.empty() ? wb_.book : Id{};
    const auto list = lib_->customRelations(wb_.world, book);
    gfx_.pushClip(r);
    setHitClip(r);
    const float pad = r.w > 900 ? 40 : 28;
    const float cw = std::min(r.w - pad * 2, 820.0f);
    const Rect m{r.x + pad, r.y + 26 - wb_.scroll, cw, 0};
    float y = m.y;
    y += pageHeader(m, L"WORLDBUILDING", L"Relationships",
                    L"Your world's own kinds of relationship, each with the way it reads from the other side.");
    {
        float bw = 0;
        smallButton("rel:new", m.x, y, L"New kind of relationship", [this] { newRelation(); }, &bw);
        y += 48;
    }
    gfx_.text(L"YOUR WORLD'S OWN", {m.x, y, m.w, 18}, Font::Label, pal_.inkFaint, {Align::Left, false});
    y += 26;
    if (list.empty()) {
        y += emptyState({m.x, y, m.w, 160}, cjui::Icon::People, L"No relationships of your world's own yet.", L"", {});
        y += helpText("relations66", L"Make one here, or paste a page whose Relationships use a wording Writing Studio doesn't know "
                       L"(“Admires: Jim”): it becomes one of these.", {m.x, y, m.w, 60}) + 16;
    }
    for (const auto& c : list) {
        const Rect row{m.x, y, m.w, 46};
        const std::string id = "rel:row:" + c.label;
        const bool sel = focus_.kind == Focus::Relation && focus_.id == c.label;
        addHit(id, row, [this, l = c.label] { commitFields(); setFocus({Focus::Relation, l, {}}); invalidate(); });
        accessible(id, L"Relationship: " + w(c.label), cjui::AccRole::ListItem, sel ? 1 : 0);   // (0.187)
        const float hv = hoverAmount(id);
        if (sel) gfx_.fillRounded(row, 6, pal_.surface);
        else if (hv > 0.01f) gfx_.fillRounded(row, 6, pal_.surface.withAlpha(0.6f * hv));
        if (sel) gfx_.fill({row.x, row.y + 8, 3, row.h - 16}, pal_.ribbon);
        gfx_.text(w(c.label), {row.x + 14, row.y, row.w * 0.36f, row.h}, Font::BodyStrong, pal_.ink, {Align::Left, false, true, true});
        {
            // A two-way arrow, drawn (not every font has the character).
            const float ax = row.x + row.w * 0.38f, ay = row.y + row.h / 2;
            gfx_.line(ax, ay - 3, ax + 18, ay - 3, pal_.inkFaint, 1.3f);
            gfx_.line(ax + 18, ay - 3, ax + 14, ay - 7, pal_.inkFaint, 1.3f);
            gfx_.line(ax, ay + 3, ax + 18, ay + 3, pal_.inkFaint, 1.3f);
            gfx_.line(ax, ay + 3, ax + 4, ay + 7, pal_.inkFaint, 1.3f);
        }
        // (0.150) Same both ways, or not set yet: shown with an arrow on the other page until it is.
        gfx_.text(c.same ? L"the same both ways" : c.reverse.empty() ? L"not set: shown with an arrow" : w(c.reverse),
                  {row.x + row.w * 0.38f + 30, row.y, row.w * 0.34f, row.h}, c.same || !c.reverse.empty() ? Font::Body : Font::Small,
                  c.reverse.empty() && !c.same ? cjui::hexColor(pal_.dark ? "#F5B041" : "#B9770E") : pal_.inkMuted, {Align::Left, false, true, true});
        const int uses = lib_->relationUses(wb_.world, book, c.label);
        gfx_.text(uses == 1 ? L"1 link" : std::to_wstring(uses) + L" links", {row.right() - 100, row.y, 86, row.h}, Font::Small, pal_.inkFaint,
                  {Align::Right, false, false, true});
        if (focused(id)) focusRing(row);
        gfx_.line(row.x, row.bottom(), row.right(), row.bottom(), pal_.rule);
        y += 48;
    }
    y += 24;
    gfx_.text(L"BUILT IN", {m.x, y, m.w, 18}, Font::Label, pal_.inkFaint, {Align::Left, false});
    y += 24;
    {
        std::vector<std::wstring> pairs;
        int n = 0;
        for (auto& rr : relations()) {
            if (n++ % 2) continue;   // listed in pairs: each and its other side
            pairs.push_back(rr.label == rr.reverse ? w(rr.label) : w(rr.label) + L" / " + w(rr.reverse));
        }
        y += chipFlow(pairs, m.x, y, m.w) + 20;
    }
    wb_.content = y + wb_.scroll - r.y + 40;
    wb_.scroll = std::clamp(wb_.scroll, 0.0f, std::max(0.0f, wb_.content - r.h));
    clearHitClip();
    gfx_.popClip();
}

void StudioApp::drawRelationsPanel(const Rect& r) {
    if (!(focus_ == loadedFocus_)) loadFields();
    gfx_.pushClip(r);
    setHitClip(r);
    const Rect c{r.x + 20, r.y, r.w - 40, 0};
    float y = r.y + 18 - wb_.panelScroll;
    if (focus_.kind == Focus::Relation) {
        panelHeading(c, y, L"RELATIONSHIP", true);
        y = panelField(c, y, L"Name (as it reads on the entry: Admires)", FName);
        CustomRelation cur;
        for (auto& x : lib_->customRelations(wb_.world, wb_.world.empty() ? wb_.book : Id{})) if (x.label == focus_.id) cur = x;
        if (!cur.same) y = panelField(c, y, L"From the other side (Admired by; empty if not sure yet)", FAlt);
        {   // Reads the same both ways (0.150): one wording on both pages.
            const std::wstring t = cur.same ? L"\u2713 Reads the same both ways" : L"Reads the same both ways";
            linkText("rel:same", c.x, y, t, [this, cur] {
                commitFields();
                CustomRelation u = cur;
                u.same = !cur.same;
                u.reverse = u.same ? u.label : std::string();
                const Id book = wb_.world.empty() ? wb_.book : Id{};
                lib_->renameRelation(wb_.world, book, cur.label, u);
                loadedFocus_ = Focus{};
                invalidate();
            });
            y += 32;
        }
        {   // How a link of it reads on the other page.
            const std::wstring other = cur.same ? w(cur.label) + L" Lantern" : cur.reverse.empty() ? L"Lantern \u2192 " + w(cur.label) + L" \u2192 this page"
                                                                                                 : w(cur.reverse) + L" Lantern";
            y += gfx_.text(L"Lantern\u2019s page says \u201C" + w(cur.label) + L" Glass\u201D. On Glass\u2019s page it reads \u201C" + other + L"\u201D.",
                           {c.x, y, c.w, 60}, Font::Small, pal_.inkMuted) + 10;
        }
        y += gfx_.text(L"Renaming it renames every link that uses it.", {c.x, y, c.w, 40}, Font::Small, pal_.inkFaint) + 10;
        linkText("rel:remove", c.x, y, L"Remove this kind of relationship", [this] {
            const Id book = wb_.world.empty() ? wb_.book : Id{};
            const std::string label = focus_.id;
            const int uses = lib_->relationUses(wb_.world, book, label);
            if (uses > 0) {
                const std::wstring q = L"Remove “" + w(label) + L"”?\n\n" + std::to_wstring(uses) +
                                       (uses == 1 ? L" link uses it and will be taken away too." : L" links use it and will be taken away too.");
                if (cjui::messageBox(hwnd(), q.c_str(), L"Relationships", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
            }
            loadedFocus_ = focus_ = Focus{};   // nothing to save
            std::set<Id> mine;
            for (const Entry* e : lib_->entriesOf(wb_.world, book)) mine.insert(e->id);
            for (const Id& id : mine)
                for (auto& l : lib_->linksOf(id))
                    if (l.from == id && l.label == label) lib_->removeLink(l.from, l.to, l.label);
            auto list = lib_->customRelations(wb_.world, book);
            list.erase(std::remove_if(list.begin(), list.end(), [&](const CustomRelation& x) { return x.label == label; }), list.end());
            lib_->setCustomRelations(wb_.world, book, list);
            openRelations({});
        });
        y += 34;
    } else {
        panelHeading(c, y, L"RELATIONSHIPS", true);
        y += gfx_.text(L"Pick one of your world's relationships to rename it or change how it reads from the other side.", {c.x, y, c.w, 60},
                       Font::Small, pal_.inkMuted) + 12;
    }
    wb_.panelContent = y + wb_.panelScroll - r.y + 20;
    clearHitClip();
    gfx_.popClip();
}

void StudioApp::loadRelationFields() {
    for (auto& c : lib_->customRelations(wb_.world, wb_.world.empty() ? wb_.book : Id{}))
        if (c.label == focus_.id) {
            setFieldText(FName, c.label);
            setFieldText(FAlt, c.reverse);
        }
}

void StudioApp::commitRelationFields(const Focus& f) {
    const Id book = wb_.world.empty() ? wb_.book : Id{};
    std::string label = fieldText(FName), reverse = fieldText(FAlt);
    for (auto& c : lib_->customRelations(wb_.world, book))
        if (c.label == f.id) {
            if (label.empty()) label = c.label;
            if (c.same) reverse = label;   // no other-side box while it reads the same both ways
            if (label == c.label && reverse == c.reverse) return;
            const bool same = c.same || (!reverse.empty() && lowercase(w(reverse)) == lowercase(w(label)));
            if (!lib_->renameRelation(wb_.world, book, c.label, {label, same ? label : reverse, same})) { flash(w(lib_->lastError()), 6); return; }
            if (focus_.kind == Focus::Relation && focus_.id == f.id) {
                // The name as kept (with its first letter in capitals): the panel stays on it.
                std::string kept = label;
                kept[0] = (char)std::toupper((unsigned char)kept[0]);
                focus_.id = loadedFocus_.id = kept;
            }
            return;
        }
}

}  // namespace nrs
