// The Review workspace (Milestone 9): a book's changes against earlier
// versions and snapshots, its snapshots, a check of its names against the
// world's bible, and daily writing goals.
#include "studio_app.hpp"
#include "studio/goals.hpp"
#include "studio/planning.hpp"
#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"

#include "cjui/format.hpp"

#include "studio/document.hpp"
#include "studio/review.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <nlohmann/json.hpp>
#include <set>

namespace nrs {

using nlohmann::json;
using namespace studio;
namespace rv = studio::review;

static std::wstring w(const std::string& s) { return widen(s); }

static int popupMenu(HWND owner, const std::vector<std::wstring>& items, int checked = -1) {
    HMENU m = CreatePopupMenu();
    for (size_t i = 0; i < items.size(); ++i)
        AppendMenuW(m, MF_STRING | ((int)i == checked ? MF_CHECKED : 0), 1 + (UINT)i, items[i].c_str());
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, owner);
    DestroyMenu(m);
    return cmd - 1;
}

static std::wstring num(std::int64_t n) {
    std::wstring s = std::to_wstring(n < 0 ? -n : n), out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i && (s.size() - i) % 3 == 0) out += L',';
        out += s[i];
    }
    return (n < 0 ? L"-" : L"") + out;
}

static std::wstring when(Time t) { return cjui::formatDay((cj::UtcSeconds)t) + L", " + cjui::formatTime((cj::UtcSeconds)t); }

static std::string dayBefore(const std::string& day, int n) {
    std::tm t{};
    t.tm_year = std::stoi(day.substr(0, 4)) - 1900;
    t.tm_mon = std::stoi(day.substr(5, 2)) - 1;
    t.tm_mday = std::stoi(day.substr(8, 2)) - n;
    t.tm_hour = 12;
    std::mktime(&t);
    char b[16];
    std::strftime(b, sizeof b, "%Y-%m-%d", &t);
    return b;
}

int StudioApp::writingStreak() const {
    if (!lib_) return 0;
    const std::string today = Library::localDay(now());
    const auto longer = lib_->wordsWritten({}, dayBefore(today, 400));
    auto met = [&](const std::string& d) { auto it = longer.find(d); return it != longer.end() && it->second >= 1; };
    int streak = 0;
    std::string d = met(today) ? today : dayBefore(today, 1);
    while (met(d) && streak < 400) { ++streak; d = dayBefore(d, 1); }
    return streak;
}

void StudioApp::writeSummary() {
    if (!lib_) return;
    noteRecentBook();
    const std::string today = Library::localDay(now());
    const auto days = lib_->wordsWritten({}, today);
    std::int64_t wordsToday = days.count(today) ? days.at(today) : 0;
    const ManuscriptNode* n = lib_->node(currentNode_);
    // Typing not saved yet counts too, so NorthRay Capture's count moves as you write.
    if (n && liveWords_ >= 0) wordsToday = std::max<std::int64_t>(0, wordsToday + liveWords_ - n->wordCount);
    nlohmann::json j = {{"format", "northray-writing-summary"}, {"day", today},
                        {"wordsToday", wordsToday}, {"dailyGoal", dailyGoal()}, {"streak", writingStreak()}};
    // The book and chapter being written (the one in the editor), for NorthRay Capture's book card and writing scenes.
    if (n)
        if (const Book* b = lib_->book(n->bookId)) {
            j["book"] = b->title;
            j["series"] = seriesLine(b->id);
            j["cover"] = b->coverBlob.empty() ? std::string() : lib_->blobPath(b->coverBlob);
            j["chapter"] = narrow(nodeLabel(*n));
            // The chapter's own words (with any scenes inside it), typing not yet saved included.
            j["chapterWords"] = std::max<std::int64_t>(0, nodeTotalWords(n->id) + (liveWords_ >= 0 ? liveWords_ - n->wordCount : 0));
            std::int64_t total = 0;
            for (auto* top : lib_->childrenOf(b->id, {})) total += nodeTotalWords(top->id);
            if (liveWords_ >= 0) total += liveWords_ - n->wordCount;
            j["bookWords"] = std::max<std::int64_t>(0, total);
            // For NorthRay Capture's chapter, character and cast overlays (0.53). Capture hides these when it's set to
            // be spoiler-safe.
            j["chapterId"] = n->id;
            if (n->kind != NodeKind::Part) {
                j["status"] = label(n->status);
                j["target"] = n->targetWords;
            }
            auto picOf = [&](const Entry* e, bool map) {
                const std::string& blob = !e->imageBlob.empty() ? e->imageBlob : map ? e->mapBlob : e->imageBlob;
                return blob.empty() ? std::string() : lib_->blobPath(blob);
            };
            if (const Entry* pov = n->povId.empty() ? nullptr : lib_->entry(n->povId); pov && !pov->deleted)
                j["viewpoint"] = {{"name", pov->name}, {"picture", picOf(pov, false)}};
            const auto places = plan::nodePlaces(*lib_, b->id);
            if (auto it = places.find(n->id); it != places.end())
                if (const Entry* pl = lib_->entry(it->second); pl && !pl->deleted) j["place"] = {{"name", pl->name}, {"picture", picOf(pl, true)}};
            {
                const auto times = storyTimes(b->id);
                if (auto it = times.find(n->id); it != times.end()) {
                    std::string day;
                    if (it->second.placed) {
                        const std::string unit = timelineUnit(b->id);
                        char buf[32];
                        std::snprintf(buf, sizeof buf, "%g", it->second.day);
                        day = std::string(unit == "week" ? "Week " : unit == "month" ? "Month " : unit == "year" ? "Year " : "Day ") + buf;
                    }
                    if (!it->second.when.empty()) day += (day.empty() ? "" : ", ") + it->second.when;
                    if (!day.empty()) j["storyDay"] = day;
                }
            }
            {
                // Who's in it (0.59): who Planning says is there (the chapter's, then its scenes'): everyone (0.63, Capture's
                // Writing card scrolls them; at most 60); a chapter with no one chosen falls back to the characters found in its
                // text (most mentioned first, up to six).
                nlohmann::json cast = nlohmann::json::array();
                for (const Id& eid : plan::castOf(*lib_, b->id, n->id)) {
                    const Entry* e = lib_->entry(eid);
                    if (!e || e->deleted) continue;
                    cast.push_back({{"name", e->name}, {"picture", picOf(e, false)}});
                    if (cast.size() >= 60) break;
                }
                j["castChosen"] = !cast.empty();
                if (cast.empty() && (pl_.book != b->id || pl_.appearances.empty())) castCache_ = lib_->appearancesIn(b->id);
                const auto& app = pl_.book == b->id && !pl_.appearances.empty() ? pl_.appearances : castCache_;
                if (auto it = app.find(n->id); cast.empty() && it != app.end())
                    for (const Id& eid : it->second) {
                        const Entry* e = lib_->entry(eid);
                        if (!e || e->deleted || e->kind != "character") continue;
                        cast.push_back({{"name", e->name}, {"picture", picOf(e, false)}});
                        if (cast.size() >= 6) break;
                    }
                j["cast"] = cast;
            }
            if (const World* wd = b->worldId.empty() ? nullptr : lib_->world(b->worldId); wd && !wd->accent.empty()) j["worldColour"] = wd->accent;
        }
    // Which part of the Studio is open, for Capture's scene for each (0.53).
    {
        const char* ws = "library";
        switch (ws_) {
            case Workspace::Writing: ws = "writing"; break;
            case Workspace::Planning: ws = "planning"; break;
            case Workspace::Worldbuilding: ws = "worldbuilding"; break;
            case Workspace::Review: ws = "review"; break;
            case Workspace::Typesetting: case Workspace::Preview: case Workspace::Publishing: ws = "publishing"; break;
            default: break;
        }
        j["workspace"] = ws;
    }
    // Books written in lately, for NorthRay Launcher's Jump back in (0.58): it opens them with --open-book.
    {
        j["library"] = settings_.libraryFolder;
        nlohmann::json recent = nlohmann::json::array();
        for (auto& [bid, cid] : settings_.recentBooks) {
            const Book* rb = lib_->book(bid);
            if (!rb || rb->deleted) continue;
            nlohmann::json r = {{"book", rb->id}, {"title", rb->title}, {"series", seriesLine(rb->id)},
                                {"cover", rb->coverBlob.empty() ? std::string() : lib_->blobPath(rb->coverBlob)}};
            if (const ManuscriptNode* cn = cid.empty() ? nullptr : lib_->node(cid); cn && !cn->deleted && cn->bookId == rb->id) {
                r["chapterId"] = cn->id;
                r["chapter"] = narrow(nodeLabel(*cn));
            }
            std::int64_t total = 0;
            for (auto* top : lib_->childrenOf(rb->id, {})) total += nodeTotalWords(top->id);
            r["words"] = total;
            recent.push_back(r);
            if (recent.size() >= 6) break;
        }
        j["recent"] = recent;
    }
    if (sprint_.running) j["sprint"] = {{"endsAt", sprint_.end}, {"minutes", sprint_.minutes}, {"words", sprint_.words}};
    if (sprint_.lastAt) j["lastSprint"] = {{"at", sprint_.lastAt}, {"words", sprint_.lastWords}, {"minutes", sprint_.lastMinutes}, {"finished", sprint_.lastFinished}};
    const std::string text = j.dump(1);
    if (text == lastSummary_) return;
    std::string err;
    if (atomicWrite(narrow(stateDir() + L"\\summary.json"), text, err)) lastSummary_ = text;
}

// The book's revision checklist (0.116): its own once changed, else the suggested one.
std::vector<studio::goals::Item> StudioApp::revisionList(const Id& bookId) const {
    const std::string s = lib_ ? lib_->setting("revision:list:" + bookId) : std::string();
    if (s.empty()) return studio::goals::suggestedList();
    return studio::goals::parseList(s);
}

void StudioApp::setRevisionList(const Id& bookId, const std::vector<studio::goals::Item>& items) {
    lib_->setSetting("revision:list:" + bookId, studio::goals::listJson(items));
    invalidate();
}

std::int64_t StudioApp::dailyGoal() const {
    const std::string s = lib_ ? lib_->setting("goal:daily") : std::string();
    return s.empty() ? 0 : std::max<std::int64_t>(0, std::strtoll(s.c_str(), nullptr, 10));
}

// ------------------------------------------------------------- opening

void StudioApp::openReview(const Id& bookId, int section) {
    if (!lib_ || !lib_->book(bookId)) return;
    commitFields();
    if (ws_ == Workspace::Writing && editor_.ready()) editor_.send(R"({"type":"flush"})");
    if (rv_.book != bookId) {
        rv_ = {};
        rv_.book = bookId;
        // Compare the chapter being written, if it's this book's.
        if (const ManuscriptNode* n = lib_->node(currentNode_); n && n->bookId == bookId) rv_.node = n->id;
    }
    if (section >= 0) rv_.section = section;
    ws_ = Workspace::Review;
    rv_.diffKey.clear();       // compared again: the text may have changed
    rv_.namesDone = false;
    rv_.bookCompareFor.clear();
    reviewFocus();
    invalidate();
}

void StudioApp::reviewFocus() {
    if (rv_.section == 1 && !rv_.snapshot.empty()) setFocus({Focus::Snapshot, rv_.snapshot, {}});
    else if (rv_.section == 3) setFocus({Focus::Goal, rv_.book, {}});
    else setFocus({Focus::Book, rv_.book, {}});
}

void StudioApp::showReviewSection(int s) {
    commitFields();
    rv_.section = s;
    if (s == 8 || s == 9 || s == 11) {   // (0.118) the open chapter's latest text
        if (editor_.ready()) editor_.send(R"({"type":"flush"})");
    }
    if (s == 5) {   // checked afresh each time it's opened, with the open chapter as it is now
        rv_.quotesDone = false;
        if (editor_.ready()) editor_.send(R"({"type":"flush"})");
    }
    rv_.scroll = 0;
    reviewFocus();
    invalidate();
}

// What the chosen chapter is compared with: (label, document JSON).
bool StudioApp::reviewAgainst(std::wstring& label, std::string& content) const {
    if (rv_.against.rfind("v:", 0) == 0) {
        const std::int64_t vid = std::strtoll(rv_.against.c_str() + 2, nullptr, 10);
        for (const NodeVersion& v : lib_->nodeVersions(rv_.node))
            if (v.id == vid) {
                label = L"the version saved " + when(v.saved);
                content = lib_->nodeVersionContent(vid);
                return true;
            }
    } else if (rv_.against.rfind("s:", 0) == 0) {
        const Id sid = rv_.against.substr(2);
        for (const Snapshot& s : lib_->snapshotsOf(rv_.book))
            if (s.id == sid)
                for (const SnapshotNode& n : lib_->snapshotNodes(sid))
                    if (n.nodeId == rv_.node) {
                        label = L"the snapshot “" + w(s.name) + L"”";
                        content = n.content;
                        return true;
                    }
    }
    return false;
}

void StudioApp::compareWith(const Id& nodeId, const std::string& against) {
    rv_.node = nodeId;
    rv_.against = against;
    rv_.diffKey.clear();
    showReviewSection(0);
}

// ---------------------------------------------------------------- sidebar

void StudioApp::drawReviewSidebar(const Rect& r) {
    gfx_.fill(r, pal_.sunken);
    gfx_.line(r.right() - 0.5f, r.y, r.right() - 0.5f, r.bottom(), pal_.rule);
    const studio::Book* b = lib_->book(rv_.book);
    if (!b) return;
    gfx_.pushClip(r);
    setHitClip(r);
    const float x = r.x + 10, wd = r.w - 20, tx0 = x + 12, cw = wd - 24;
    float y = r.y + 14 - rv_.sideScroll;
    // (Back to the Library is on the rail, 0.66.)
    gfx_.text(L"REVIEW", {tx0, y, cw, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
    y += 20;
    y += gfx_.text(w(b->title), {tx0, y, cw, 90}, Font::SerifTitle, pal_.ink) + 22;
    struct S { const wchar_t* name; const wchar_t* note; };
    const S sections[] = {{L"Changes", L"Compare with an earlier version"},
                          {L"Snapshots", L"The whole book, saved to compare"},
                          {L"Names", L"Spellings and names not in the bible"},
                          {L"Goals", L"Words written each day"},
                          {L"Comments", L"Notes left on the text"},
                          {L"Quotes", L"Straight quotes, -- and ... left in"},
                          {L"Revision", L"Your checklist, chapter by chapter"},
                          {L"Set-ups", L"What's planted, and where it pays off"},
                          {L"Find and replace", L"In this book, or the whole series"},
                          {L"Charts", L"Viewpoints, sentences, names"},
                          {L"Editor's changes", L"Tracked changes from Word"},
                          {L"Inner text", L"Convert marks, thought tags, notes to self"}};
    for (int i : {0, 1, 2, 5, 11, 8, 6, 7, 9, 10, 4, 3}) {
        const std::string id = "side:rv:s" + std::to_string(i);
        const Rect rr{x, y, wd, 48};
        addHit(id, rr, [this, i] { showReviewSection(i); });
        const bool sel = rv_.section == i;
        const float hv = hoverAmount(id);
        if (sel) sideRowFrame({}, rr, true, 0, 0);
        else if (hv > 0.01f) gfx_.fillRounded(rr, 8, pal_.surface.withAlpha(0.6f * hv));
        gfx_.text(sections[i].name, {tx0, rr.y + 6, cw, 20}, sel ? Font::BodyStrong : Font::Body, pal_.ink, {Align::Left, false});
        gfx_.text(sections[i].note, {tx0, rr.y + 26, cw, 18}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
        if (focused(id)) focusRing(rr);
        y += 52;
    }
    // Today, at a glance.
    y += 16;
    const std::string today = Library::localDay(now());
    const auto days = lib_->wordsWritten({}, today);
    const std::int64_t written = days.count(today) ? days.at(today) : 0;
    const std::int64_t goal = dailyGoal();
    gfx_.text(L"TODAY", {tx0, y, cw, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
    y += 22;
    gfx_.text(num(written) + (goal ? L" of " + num(goal) + L" words" : L" words written"), {tx0, y, cw, 20}, Font::Body, pal_.ink,
              {Align::Left, false});
    y += 24;
    if (goal) {
        const float f = (float)std::min(1.0, (double)written / goal);
        gfx_.fillRounded({tx0, y, cw, 6}, 3, pal_.rule);
        if (f > 0) gfx_.fillRounded({tx0, y, std::max(6.0f, cw * f), 6}, 3, written >= goal ? pal_.ink : pal_.ribbon);
        y += 14;
    }
    rv_.sideContent = y + rv_.sideScroll - r.y + 20;
    clearHitClip();
    gfx_.popClip();
}

// ------------------------------------------------------------- the page

void StudioApp::drawReviewPage(const Rect& r) {
    const studio::Book* b = lib_->book(rv_.book);
    if (!b) return;
    gfx_.pushClip(r);
    setHitClip(r);
    const float pad = r.w > 900 ? 40 : 28;
    const float cw = std::min(r.w - pad * 2, 760.0f);
    const Rect m{r.x + pad, r.y + 26 - rv_.scroll, cw, 0};
    float y = m.y;
    const auto nodes = lib_->manuscriptOf(rv_.book);
    auto nodeName = [&](const ManuscriptNode* n) { return w(n->title.empty() ? std::string(label(n->kind)) : n->title); };

    if (rv_.section == 0) {
        // ---- Changes.
        y += reviewHeader(m, L"Compare a chapter or scene with a version saved while you wrote, or with a snapshot.");
        const ManuscriptNode* n = lib_->node(rv_.node);
        if (n && (n->deleted || n->bookId != rv_.book)) n = nullptr;
        if (!n) for (auto* x : nodes) if (x->kind != NodeKind::Part || x->wordCount) { n = x; rv_.node = x->id; break; }
        if (!n) {
            y += gfx_.text(L"The book has no chapters yet.", {m.x, y, cw, 24}, Font::Body, pal_.inkMuted) + 20;
        } else {
            // What to compare.
            const float half = (cw - 16) / 2;
            gfx_.text(L"Chapter or scene", {m.x, y, half, 18}, Font::Small, pal_.inkMuted, {Align::Left, false});
            gfx_.text(L"Compared with", {m.x + half + 16, y, half, 18}, Font::Small, pal_.inkMuted, {Align::Left, false});
            y += 20;
            const Rect nb{m.x, y, half, 30};
            chooserBox("rv:node", nb, nodeName(n), [this, nodes] {
                std::vector<std::wstring> items;
                int cur = -1;
                for (size_t i = 0; i < nodes.size(); ++i) {
                    const ManuscriptNode* x = nodes[i];
                    items.push_back(std::wstring(x->kind == NodeKind::Scene ? L"      " : L"") + w(x->title.empty() ? std::string(label(x->kind)) : x->title));
                    if (x->id == rv_.node) cur = (int)i;
                }
                const int i = popupMenu(hwnd(), items, cur);
                if (i < 0) return;
                rv_.node = nodes[i]->id;
                rv_.against.clear();
                rv_.diffKey.clear();
                invalidate();
            });
            // Versions saved while writing, and snapshots that have this chapter.
            std::vector<std::pair<std::string, std::wstring>> choices;
            for (const Snapshot& s : lib_->snapshotsOf(rv_.book))
                for (const SnapshotNode& sn : lib_->snapshotNodes(s.id))
                    if (sn.nodeId == n->id) { choices.push_back({"s:" + s.id, L"Snapshot: " + w(s.name) + L" (" + cjui::formatDay((cj::UtcSeconds)s.taken) + L")"}); break; }
            for (const NodeVersion& v : lib_->nodeVersions(n->id))
                choices.push_back({"v:" + std::to_string(v.id), when(v.saved) + L" · " + num(v.wordCount) + L" words" +
                                                                    (v.reason == "autosave" ? L"" : L" · " + w(v.reason))});
            if (rv_.against.empty() && !choices.empty()) rv_.against = choices.front().first;
            std::wstring againstLabel = L"Nothing saved yet";
            for (auto& c : choices) if (c.first == rv_.against) againstLabel = c.second;
            const Rect ab{m.x + half + 16, y, half, 30};
            if (choices.empty()) disabledButton(ab, againstLabel);
            else {
                chooserBox("rv:against", ab, againstLabel, [this, choices] {
                    std::vector<std::wstring> items;
                    int cur = -1;
                    for (size_t i = 0; i < choices.size(); ++i) {
                        items.push_back(choices[i].second);
                        if (choices[i].first == rv_.against) cur = (int)i;
                    }
                    const int i = popupMenu(hwnd(), items, cur);
                    if (i < 0) return;
                    rv_.against = choices[i].first;
                    rv_.diffKey.clear();
                    invalidate();
                });
            }
            y += 46;
            std::wstring label;
            std::string before;
            if (choices.empty()) {
                y += gfx_.text(L"No earlier versions yet. The Studio keeps one every ten minutes or so while you write, and a snapshot "
                               L"keeps the whole book whenever you take one.",
                               {m.x, y, cw, 60}, Font::Small, pal_.inkFaint) + 16;
            } else if (reviewAgainst(label, before)) {
                // Compare (once per choice and text).
                const std::string now = lib_->nodeContent(n->id);
                const std::string key = n->id + "|" + rv_.against + "|" + std::to_string(std::hash<std::string>{}(now));
                if (rv_.diffKey != key) {
                    rv_.diff = rv::diffText(doc::plainText(before), doc::plainText(now));
                    rv_.diffStats = rv::stats(rv_.diff);
                    rv_.diffKey = key;
                    rv_.diffLayoutW = -1;
                }
                const auto& st = rv_.diffStats;
                std::wstring summary = st.changed() ? L"Since " + label + L": " + num(st.added) + L" words added, " + num(st.removed) + L" removed."
                                                    : L"No changes since " + label + L".";
                gfx_.text(summary, {m.x, y, cw - 150, 40}, Font::Body, pal_.ink, {Align::Left, true});
                if (st.changed())
                    button("rv:restore", {m.right() - 140, y - 4, 140, 30}, L"Restore it...", [this, label, before] {
                        const std::wstring msg = L"Replace the text of this chapter with " + label +
                                                 L"? The text as it is now is kept as an earlier version, so this can be undone.";
                        if (cjui::messageBox(hwnd(), msg.c_str(), L"Restore", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
                        if (lib_->restoreNodeText(rv_.node, before)) { rv_.diffKey.clear(); rv_.against.clear(); flash(L"Restored.", 4); }
                        else flash(w(lib_->lastError()), 8);
                        invalidate();
                    });
                y += 34;
                if (!st.changed()) { y += 10; goto changesDone; }
                // Key.
                {
                    float kx = m.x;
                    gfx_.fillRounded({kx, y + 3, 14, 14}, 2, pal_.ribbon.withAlpha(0.22f));
                    gfx_.text(L"Added", {kx + 20, y, 80, 20}, Font::Small, pal_.inkMuted, {Align::Left, false});
                    kx += 80;
                    gfx_.text(L"Removed", {kx + 20, y, 80, 20}, Font::Small, pal_.live, {Align::Left, false, false, false, true});
                    gfx_.line(kx, y + 10, kx + 14, y + 10, pal_.live, 1.5f);
                    y += 30;
                }
                // The text, with the changes marked: laid out word by word once per width.
                if (rv_.diffLayoutW != cw) {
                    rv_.words.clear();
                    const float lineH = 25, spaceW = gfx_.measureWidth(L"x x", Font::Serif) - gfx_.measureWidth(L"xx", Font::Serif);
                    float x = 0, ly = 0;
                    for (const auto& p : rv_.diff) {
                        const std::wstring t = w(p.text);
                        size_t i = 0;
                        while (i < t.size()) {
                            if (t[i] == L'\n') {
                                // A paragraph break ("\n\n"): a new line with a little space.
                                size_t j = i;
                                while (j < t.size() && t[j] == L'\n') ++j;
                                if (j - i >= 2 || x > 0) { x = 0; ly += lineH + (j - i >= 2 ? 10 : 0); }
                                i = j;
                                continue;
                            }
                            if (t[i] == L' ') { ++i; continue; }
                            size_t j = i;
                            while (j < t.size() && t[j] != L' ' && t[j] != L'\n') ++j;
                            const std::wstring word = t.substr(i, j - i);
                            const float ww = gfx_.measureWidth(word, Font::Serif);
                            if (x > 0 && x + ww > cw) { x = 0; ly += lineH; }
                            rv_.words.push_back({x, ly, ww, word, (int)p.kind});
                            x += ww + spaceW;
                            i = j;
                        }
                    }
                    rv_.diffHeight = ly + lineH;
                    rv_.diffLayoutW = cw;
                }
                const float top = y;
                for (size_t wi = 0; wi < rv_.words.size(); ++wi) {
                    const auto& wd = rv_.words[wi];
                    const float wy = top + wd.y;
                    if (wy + 25 < r.y || wy > r.bottom()) continue;
                    if (wd.kind == rv::DiffPart::Added) {
                        // One shade for a run of added words on a line.
                        const bool runOn = wi + 1 < rv_.words.size() && rv_.words[wi + 1].kind == wd.kind && rv_.words[wi + 1].y == wd.y;
                        const float right = runOn ? rv_.words[wi + 1].x : wd.x + wd.w;
                        gfx_.fill({m.x + wd.x - 2, wy + 1, right - wd.x + (runOn ? 0 : 4), 22}, pal_.ribbon.withAlpha(0.18f));
                        gfx_.text(wd.text, {m.x + wd.x, wy, wd.w + 4, 24}, Font::Serif, pal_.ink, {Align::Left, false});
                    } else if (wd.kind == rv::DiffPart::Removed) {
                        gfx_.text(wd.text, {m.x + wd.x, wy, wd.w + 4, 24}, Font::Serif, pal_.live, {Align::Left, false, false, false, true});
                    } else {
                        gfx_.text(wd.text, {m.x + wd.x, wy, wd.w + 4, 24}, Font::Serif, pal_.inkMuted, {Align::Left, false});
                    }
                }
                y = top + rv_.diffHeight + 20;
            }
        changesDone:;
        }
    } else if (rv_.section == 1) {
        // ---- Snapshots.
        y += reviewHeader(m, L"A snapshot saves the whole book as it is now, to compare with later: before a revision, before sending it to an "
                        L"editor, at the end of a draft.");
        button("rv:take", {m.x, y, 190, 34}, L"Take a snapshot", [this] {
            commitFields();
            wchar_t name[64];
            const std::time_t t = std::time(nullptr);
            std::tm lt{};
            localtime_s(&lt, &t);
            wcsftime(name, 64, L"Snapshot of %d %B %Y, %H:%M", &lt);
            const Id id = lib_->takeSnapshot(rv_.book, narrow(name));
            if (id.empty()) { flash(w("Couldn't take the snapshot: " + lib_->lastError()), 8); return; }
            rv_.snapshot = id;
            rv_.bookCompareFor.clear();
            reviewFocus();
            flash(L"Snapshot taken. Give it a name in the panel on the right.", 6);
            if (fields_[FName]) { loadFields(); SetFocus(fields_[FName]); SendMessageW(fields_[FName], EM_SETSEL, 0, -1); }
        }, true);
        y += 54;
        const auto snaps = lib_->snapshotsOf(rv_.book);
        if (snaps.empty()) y += emptyState({m.x, y, cw, 180}, cjui::Icon::Camera, L"No snapshots yet.", L"", {});
        for (const Snapshot& s : snaps) {
            const std::string id = "rv:snap:" + s.id;
            const Rect rr{m.x - 8, y, cw + 16, 52};
            addHit(id, rr, [this, sid = s.id] {
                commitFields();
                rv_.snapshot = sid;
                rv_.bookCompareFor.clear();
                reviewFocus();
                invalidate();
            });
            const bool sel = rv_.snapshot == s.id;
            const float hv = hoverAmount(id);
            if (sel) sideRowFrame({}, rr, true, 0, 0);
            else if (hv > 0.01f) gfx_.fillRounded(rr, 8, pal_.surface.withAlpha(0.7f * hv));
            gfx_.text(w(s.name.empty() ? std::string("Snapshot") : s.name), {m.x + 6, y + 7, cw - 200, 20}, Font::BodyStrong, pal_.ink,
                      {Align::Left, false, true});
            gfx_.text(when(s.taken), {m.x + 6, y + 28, cw - 200, 18}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
            gfx_.text(num(s.words) + L" words", {m.right() - 190, y + 7, 190, 20}, Font::Small, pal_.inkMuted, {Align::Right, false});
            if (focused(id)) focusRing(rr);
            y += 56;
        }
        // The selected snapshot against the book now, chapter by chapter.
        const Snapshot* sel = nullptr;
        for (const Snapshot& s : snaps) if (s.id == rv_.snapshot) sel = &s;
        if (sel) {
            y += 18;
            gfx_.text(L"SINCE “" + w(sel->name) + L"”", {m.x, y, cw, 18}, Font::Label, pal_.inkFaint, {Align::Left, false, true});
            y += 28;
            if (rv_.bookCompareFor != sel->id) {
                rv_.bookCompare.clear();
                const auto then = lib_->snapshotNodes(sel->id);
                std::map<Id, const SnapshotNode*> byId;
                for (auto& sn : then) byId[sn.nodeId] = &sn;
                for (const ManuscriptNode* nd : nodes) {
                    ReviewRow row;
                    row.node = nd->id;
                    row.title = nodeName(nd);
                    auto it = byId.find(nd->id);
                    const std::string nowText = doc::plainText(lib_->nodeContent(nd->id));
                    if (it == byId.end()) { row.isNew = true; row.st.added = (std::int64_t)nd->wordCount; }
                    else row.st = rv::stats(rv::diffText(doc::plainText(it->second->content), nowText));
                    if (row.isNew || row.st.changed()) rv_.bookCompare.push_back(row);
                    if (it != byId.end()) byId.erase(it);
                }
                for (auto& [nid, sn] : byId) {
                    ReviewRow row;
                    row.node = nid;
                    row.title = w(sn->title);
                    row.gone = true;
                    row.st.removed = sn->words;
                    rv_.bookCompare.push_back(row);
                }
                rv_.bookCompareFor = sel->id;
            }
            if (rv_.bookCompare.empty()) y += gfx_.text(L"Nothing has changed since this snapshot.", {m.x, y, cw, 24}, Font::Body, pal_.inkMuted) + 12;
            std::int64_t ta = 0, tr = 0;
            for (auto& row : rv_.bookCompare) { ta += row.st.added; tr += row.st.removed; }
            if (!rv_.bookCompare.empty())
                y += gfx_.text(std::to_wstring(rv_.bookCompare.size()) + (rv_.bookCompare.size() == 1 ? L" chapter or scene changed: " : L" chapters and scenes changed: ") +
                                   num(ta) + L" words added, " + num(tr) + L" removed.",
                               {m.x, y, cw, 40}, Font::Small, pal_.inkMuted) + 10;
            for (auto& row : rv_.bookCompare) {
                const std::string id = "rv:row:" + row.node;
                const Rect rr{m.x - 8, y, cw + 16, 32};
                if (!row.gone) addHit(id, rr, [this, nid = row.node, sid = sel->id] { compareWith(nid, row_is_new_guard(nid, sid)); });
                const float hv = row.gone ? 0 : hoverAmount(id);
                if (hv > 0.01f) gfx_.fillRounded(rr, 3, pal_.surface.withAlpha(0.8f * hv));
                gfx_.text(row.title, {m.x, y, cw - 260, 32}, Font::Body, row.gone ? pal_.inkFaint : pal_.ink, {Align::Left, false, true, true});
                std::wstring what = row.isNew ? L"New since then" : row.gone ? L"Removed or moved to the Trash" : L"";
                if (!row.isNew && !row.gone) what = L"+" + num(row.st.added) + L"   −" + num(row.st.removed);
                gfx_.text(what, {m.right() - 250, y, 250, 32}, Font::Small, pal_.inkMuted, {Align::Right, false, false, true});
                gfx_.line(m.x, y + 31.5f, m.right(), y + 31.5f, pal_.rule.withAlpha(0.5f));
                y += 34;
            }
        }
    } else if (rv_.section == 2) {
        // ---- Names.
        y += reviewHeader(m, L"Names in the manuscript checked against the world's bible: spellings close to a known name, and names used "
                        L"often that aren't in it yet.");
        if (!rv_.namesDone) {
            rv_.names = rv::nameChecks(*lib_, rv_.book);
            rv_.namesDone = true;
        }
        // Names the author has said are fine.
        std::set<std::string> ignored;
        {
            const json j = json::parse(lib_->setting("names-ok:" + rv_.book), nullptr, false);
            if (j.is_array()) for (auto& x : j) if (x.is_string()) ignored.insert(x.get<std::string>());
        }
        int shown = 0;
        for (const auto& is : rv_.names) {
            if (ignored.count(is.name)) continue;
            ++shown;
            const bool variant = is.kind == rv::NameIssue::Variant;
            gfx_.circle(m.x + 7, y + 13, 6, variant ? pal_.demo : pal_.inkFaint, !variant, 1.6f);
            gfx_.text(w(is.name), {m.x + 24, y + 2, cw * 0.5f, 22}, Font::BodyStrong, pal_.ink, {Align::Left, false, true});
            std::wstring note = variant ? L"looks like " + w(is.like) : L"not in the bible";
            note += L" · " + std::to_wstring(is.count) + (is.count == 1 ? L" time" : L" times") + L" in " + std::to_wstring(is.nodes.size()) +
                    (is.nodes.size() == 1 ? L" chapter" : L" chapters");
            gfx_.text(note, {m.x + 24, y + 24, cw - 24, 18}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
            // Actions.
            float ax = m.x + 24;
            const float ay = y + 46;
            auto act = [&](const std::string& id, const std::wstring& t, std::function<void()> f) {
                ax += linkButton(id, ax, ay, t, std::move(f));   // its icon and words (0.88)
            };
            if (!is.nodes.empty())
                act("rv:nm:open:" + is.name, L"Show it", [this, nid = is.nodes.front(), nm = is.name] {
                    showInWriting(rv_.book, nid, {nm});
                });
            // Change every use in the book: to the name it looks like, or to any name in the bible.
            if (variant)
                act("rv:nm:change:" + is.name, L"Change to " + w(is.like), [this, from = is.name, to = is.like] { changeNameEverywhere(from, to); });
            else
                act("rv:nm:changeto:" + is.name, L"Change to\u2026", [this, from = is.name] {
                    const studio::Book* bk = lib_->book(rv_.book);
                    if (!bk) return;
                    // The bible's names, closest spelling first.
                    std::vector<std::string> names;
                    for (const Entry* e : bk->worldId.empty() ? lib_->entriesOf({}, bk->id) : lib_->entriesOf(bk->worldId)) {
                        names.push_back(e->name);
                        for (auto& a : e->aliases) names.push_back(a);
                    }
                    if (names.empty()) { flash(L"The bible has no names yet. Add some in Worldbuilding.", 5); return; }
                    auto dist = [](const std::wstring& a, const std::wstring& b) {
                        std::vector<int> d(b.size() + 1);
                        for (size_t j = 0; j <= b.size(); ++j) d[j] = (int)j;
                        for (size_t i = 1; i <= a.size(); ++i) {
                            int prev = d[0];
                            d[0] = (int)i;
                            for (size_t j = 1; j <= b.size(); ++j) {
                                const int t = d[j];
                                d[j] = std::min({d[j] + 1, d[j - 1] + 1, prev + (towlower(a[i - 1]) == towlower(b[j - 1]) ? 0 : 1)});
                                prev = t;
                            }
                        }
                        return d[b.size()];
                    };
                    const std::wstring wf = w(from);
                    std::stable_sort(names.begin(), names.end(), [&](const std::string& a, const std::string& b) { return dist(wf, w(a)) < dist(wf, w(b)); });
                    names.erase(std::unique(names.begin(), names.end()), names.end());
                    if (names.size() > 25) names.resize(25);
                    HMENU m = CreatePopupMenu();
                    for (size_t i = 0; i < names.size(); ++i) AppendMenuW(m, MF_STRING, 1 + (UINT)i, w(names[i]).c_str());
                    POINT pt;
                    GetCursorPos(&pt);
                    const int i = (int)cjui::trackMenu(m, pt, hwnd()) - 1;
                    DestroyMenu(m);
                    if (i >= 0) changeNameEverywhere(from, names[(size_t)i]);
                });
            if (variant)
                act("rv:nm:alias:" + is.name, L"It's another name for " + w(is.like), [this, eid = is.entryId, nm = is.name] {
                    if (const Entry* e = lib_->entry(eid)) {
                        Entry u = *e;
                        u.aliases.push_back(nm);
                        lib_->updateEntry(u);
                        rv_.namesDone = false;
                        flash(L"Added “" + w(nm) + L"” as another name for " + w(e->name) + L".", 5);
                    }
                });
            act("rv:nm:add:" + is.name, L"Add to the bible\u2026", [this, nm = is.name] {
                const studio::Book* bk = lib_->book(rv_.book);
                if (!bk) return;
                // As what kind of entry.
                HMENU m = CreatePopupMenu();
                for (size_t i = 0; i < entryKinds().size(); ++i) AppendMenuW(m, MF_STRING, 1 + (UINT)i, w(entryKindLabel(entryKinds()[i])).c_str());
                POINT pt;
                GetCursorPos(&pt);
                const int k = (int)cjui::trackMenu(m, pt, hwnd()) - 1;
                DestroyMenu(m);
                if (k < 0) return;
                const std::string kind = entryKinds()[(size_t)k];
                if (const Entry* had = lib_->findEntryNamed(bk->worldId, bk->worldId.empty() ? bk->id : Id{}, nm)) {
                    // Already there (perhaps written with the other apostrophe): never a second copy.
                    rv_.namesDone = false;
                    flash(L"\u201C" + w(had->name) + L"\u201D is already in the bible.", 5);
                    return;
                }
                const Id id = lib_->createEntry(bk->worldId, bk->worldId.empty() ? bk->id : Id{}, kind, nm);
                if (id.empty()) { flash(w(lib_->lastError()), 6); return; }
                rv_.namesDone = false;
                std::string l = entryKindLabel(kind);
                for (auto& c : l) c = (char)std::tolower((unsigned char)c);
                flash(L"Added “" + w(nm) + L"” to the bible as a " + w(l) + L".", 5);
            });
            act("rv:nm:ok:" + is.name, L"It's fine", [this, nm = is.name] {
                json j = json::parse(lib_->setting("names-ok:" + rv_.book), nullptr, false);
                if (!j.is_array()) j = json::array();
                j.push_back(nm);
                lib_->setSetting("names-ok:" + rv_.book, j.dump());
                invalidate();
            });
            y += 74;
            gfx_.line(m.x, y - 6.5f, m.right(), y - 6.5f, pal_.rule.withAlpha(0.5f));
        }
        if (!shown)
            y += gfx_.text(rv_.names.empty() ? L"Nothing to check: every name used often is in the bible, and none looks like a misspelling of one."
                                             : L"Everything here has been checked.",
                           {m.x, y, cw, 40}, Font::Body, pal_.inkMuted) + 12;
        // ---- Names that could be confused (0.152): in the bible itself, whatever the manuscript says.
        {
            std::set<std::string> fine;
            {
                const json j = json::parse(lib_->setting("clash-ok:" + rv_.book), nullptr, false);
                if (j.is_array()) for (auto& x : j) if (x.is_string()) fine.insert(x.get<std::string>());
            }
            const auto clashes = rv::nameClashes(*lib_, rv_.book);
            y += 18;
            gfx_.text(L"NAMES THAT COULD BE CONFUSED", {m.x, y, cw, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
            y += 22;
            int n = 0;
            for (const auto& c : clashes) {
                const std::string key = c.a < c.b ? c.a + "|" + c.b : c.b + "|" + c.a;
                if (fine.count(key)) continue;
                const Entry *ea = lib_->entry(c.a), *eb = lib_->entry(c.b);
                if (!ea || !eb) continue;
                ++n;
                gfx_.text(w(ea->name) + L"  \u00B7  " + w(eb->name), {m.x, y + 2, cw, 22}, Font::BodyStrong, pal_.ink, {Align::Left, false, true});
                gfx_.text(w(c.why) + L" (" + w(c.nameA) + L", " + w(c.nameB) + L")", {m.x, y + 24, cw, 18}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
                float ax = m.x;
                const float ay = y + 46;
                for (const Entry* e : {ea, eb})
                    ax += linkButton("rv:cl:" + key + ":" + e->id, ax, ay, L"Open " + w(e->name), [this, id = e->id] {
                        if (const Entry* x = lib_->entry(id)) { openWorldbuilding(x->worldId, x->worldId.empty() ? x->bookId : Id{}); openEntry(id); }
                    });
                linkButton("rv:clf:" + key, ax, ay, L"They're fine", [this, key, fine] {
                    json arr = json::array();
                    for (auto& f : fine) arr.push_back(f);
                    arr.push_back(key);
                    lib_->setSetting("clash-ok:" + rv_.book, arr.dump());
                    invalidate();
                });
                y += 84;
                gfx_.line(m.x, y - 8.5f, m.right(), y - 8.5f, pal_.rule.withAlpha(0.5f));
            }
            if (!n) y += gfx_.text(L"None: no two characters, places or groups have names that look or sound close.", {m.x, y, cw, 40}, Font::Body, pal_.inkMuted) + 12;
        }
        if (!ignored.empty()) {
            y += 10;
            linkText("rv:nm:reset", m.x, y, L"Check the names marked as fine again (" + std::to_wstring(ignored.size()) + L")", [this] {
                lib_->setSetting("names-ok:" + rv_.book, "[]");
                invalidate();
            });
            y += 30;
        }
    } else if (rv_.section == 4) {
        y = drawReviewComments(m, y);
    } else if (rv_.section == 5) {
        // ---- Straight quotes (0.110): what typing would have made curly quotes, dashes and ellipses.
        y += reviewHeader(m, L"Straight quotes and apostrophes, -- and ... left in the text, usually from pasting or importing. Fixing them "
                             L"makes them what typing makes: curly quotes, an em dash and an ellipsis. Code is left alone.");
        if (!rv_.quotesDone) {
            rv_.quotes = rv::straightQuotes(*lib_, rv_.book);
            rv_.quotesDone = true;
        }
        auto fix = [this](std::vector<Id> only) {
            if (editor_.ready()) editor_.send(R"({"type":"flush"})");
            const auto before = rv::fixStraightQuotes(*lib_, rv_.book, only);
            if (before.empty()) return;
            bool open = false;
            for (const auto& [id, t] : before) open = open || id == currentNode_;
            if (open) sendLoad();
            rv_.quotesDone = false;
            flashUndo(before.size() == 1 ? L"Fixed the quotes in 1 chapter." : L"Fixed the quotes in " + std::to_wstring(before.size()) + L" chapters.",
                      [this, before] {
                          for (const auto& [id, t] : before) lib_->saveNodeContent(id, t);
                          for (const auto& [id, t] : before) if (id == currentNode_) { sendLoad(); break; }
                          rv_.quotesDone = false;
                          invalidate();
                      });
            invalidate();
        };
        if (rv_.quotes.empty()) {
            y += gfx_.text(L"None: every quote, dash and ellipsis is as typing makes it.", {m.x, y, cw, 40}, Font::Body, pal_.inkMuted) + 12;
        } else {
            int total = 0;
            for (const auto& q : rv_.quotes) total += q.count;
            button("rv:q:all", {m.x, y, 160, 32}, L"Fix all (" + std::to_wstring(total) + L")", [fix] { fix({}); }, true);
            y += 48;
            for (const auto& q : rv_.quotes) {
                gfx_.text(w(q.title), {m.x, y, cw - 120, 22}, Font::BodyStrong, pal_.ink, {Align::Left, false, true});
                gfx_.text(std::to_wstring(q.count), {m.right() - 110, y, 100, 22}, Font::Small, pal_.inkMuted, {Align::Right, false});
                y += 24;
                y += gfx_.text(w(q.snippet), {m.x, y, cw, 40}, Font::Small, pal_.inkMuted) + 6;
                float ax = m.x;
                ax += linkButton("rv:q:show:" + q.nodeId, ax, y, L"Show it", [this, nid = q.nodeId] { showInWriting(rv_.book, nid, {}); });
                linkButton("rv:q:fix:" + q.nodeId, ax, y, L"Fix these", [fix, nid = q.nodeId] { fix({nid}); });
                y += 40;
                gfx_.line(m.x, y - 6.5f, m.right(), y - 6.5f, pal_.rule.withAlpha(0.5f));
            }
        }
    } else if (rv_.section == 8) {
        // ---- Find and replace (0.118): in this book, or every book of its series.
        namespace fr = studio::findreplace;
        y += reviewHeader(m, L"Find words in every chapter and scene, see each place, then replace them where you choose. Each chapter changed keeps "
                             L"its text before as a version, and Undo the replace puts all of them back at once.");
        std::vector<Id> books = {b->id};
        std::wstring seriesName;
        const auto series = lib_->seriesOfBook(b->id);
        if (!series.empty()) {
            seriesName = w(series[0]->name);
            if (rv_.frSeries) {
                books.clear();
                for (const studio::Book* x : lib_->booksInSeries(series[0]->id)) books.push_back(x->id);
            }
        } else {
            rv_.frSeries = false;
        }
        // What and how.
        float bx = m.x;
        auto pill = [&](const std::string& id, const std::wstring& label, std::function<void()> act, bool primary = false) {
            const float bw = std::min(cw - (bx - m.x), gfx_.measureWidth(label, Font::Body) + 34);
            button(id, {bx, y, bw, 34}, label, std::move(act), primary);
            bx += bw + 10;
        };
        pill("rv:fr:find", rv_.frFind.empty() ? L"Find…" : L"Find: " + w(rv_.frFind), [this] {
            std::wstring v = w(rv_.frFind);
            if (cjui::askText(hwnd(), L"Find", L"The words to find.", v, L"Find")) { rv_.frFind = narrow(v); rv_.frOff.clear(); invalidate(); }
        }, rv_.frFind.empty());
        pill("rv:fr:with", rv_.frWith.empty() ? L"Replace with…" : L"Replace with: " + w(rv_.frWith), [this] {
            std::wstring v = w(rv_.frWith);
            if (cjui::askText(hwnd(), L"Replace with", L"What the words found become (blank: take them out).", v, L"OK")) { rv_.frWith = narrow(v); invalidate(); }
        });
        y += 44;
        auto tick = [&](const std::string& id, float x, const std::wstring& label, bool on, std::function<void()> act) {
            const Rect bxr{x, y + 2, 20, 20};
            const float lw = gfx_.measureWidth(label, Font::Body);
            addHit(id, {x, y, 28 + lw, 24}, std::move(act));
            gfx_.fillRounded(bxr, 5, on ? pal_.ribbon : pal_.surface);
            gfx_.strokeRounded(bxr, 5, on ? pal_.ribbon : pal_.rule, 1);
            if (on) {
                gfx_.line(bxr.x + 4.5f, bxr.y + 10.5f, bxr.x + 8.5f, bxr.y + 14.5f, pal_.paper, 2);
                gfx_.line(bxr.x + 8.5f, bxr.y + 14.5f, bxr.x + 15.5f, bxr.y + 5.5f, pal_.paper, 2);
            }
            gfx_.text(label, {x + 28, y + 2, lw + 4, 22}, Font::Body, pal_.ink, {Align::Left, false});
            if (focused(id)) focusRing(bxr);
            return 28 + lw + 24;
        };
        float tx = m.x;
        tx += tick("rv:fr:case", tx, L"Match case", rv_.frCase, [this] { rv_.frCase = !rv_.frCase; invalidate(); });
        tx += tick("rv:fr:whole", tx, L"Whole words only", rv_.frWhole, [this] { rv_.frWhole = !rv_.frWhole; invalidate(); });
        if (!seriesName.empty())
            tick("rv:fr:series", tx, L"Every book in " + seriesName, rv_.frSeries, [this] { rv_.frSeries = !rv_.frSeries; rv_.frOff.clear(); invalidate(); });
        y += 40;
        // The matches, found again when anything they depend on changes.
        const fr::Options opt{rv_.frCase, rv_.frWhole};
        std::string key = rv_.frFind + "\x1f" + std::to_string(opt.matchCase) + std::to_string(opt.wholeWords) + "\x1f" + std::to_string(lib_->changesMade());
        for (auto& x : books) key += "|" + x;
        if (key != rv_.frKey) {
            rv_.frKey = key;
            rv_.frHits = rv_.frFind.empty() ? std::vector<fr::Hit>{} : fr::find(*lib_, books, rv_.frFind, opt);
        }
        if (!rv_.frUndo.empty()) {
            button("rv:fr:undo", {m.x, y, 200, 32}, L"Undo the replace", [this] {
                int n = 0;
                for (auto& [id, before] : rv_.frUndo) n += lib_->restoreNodeText(id, before) ? 1 : 0;
                if (rv_.frUndo.count(currentNode_)) sendLoad();
                rv_.frUndo.clear();
                flash(L"Put back the text of " + std::to_wstring(n) + (n == 1 ? L" chapter." : L" chapters."), 5);
                invalidate();
            });
            gfx_.text(rv_.frUndoWhat, {m.x + 214, y + 7, cw - 214, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
            y += 46;
        }
        if (rv_.frFind.empty()) {
            y += gfx_.text(L"Choose Find… to start.", {m.x, y, cw, 24}, Font::Body, pal_.inkFaint) + 10;
        } else if (rv_.frHits.empty()) {
            y += gfx_.text(L"“" + w(rv_.frFind) + L"” isn't in " + (books.size() > 1 ? L"any of the series' books." : L"this book."), {m.x, y, cw, 24}, Font::Body,
                           pal_.inkFaint) + 10;
        } else {
            int total = 0, chosen = 0, chosenParts = 0;
            for (auto& h : rv_.frHits) {
                total += h.count;
                if (!rv_.frOff.count(h.nodeId)) chosen += h.count, ++chosenParts;
            }
            gfx_.text(std::to_wstring(total) + (total == 1 ? L" match in " : L" matches in ") + std::to_wstring(rv_.frHits.size()) +
                          (rv_.frHits.size() == 1 ? L" chapter or scene" : L" chapters and scenes"),
                      {m.x, y + 6, cw - 330, 22}, Font::BodyStrong, pal_.ink, {Align::Left, false, true});
            const std::wstring go = L"Replace " + std::to_wstring(chosen) + (chosen == 1 ? L" match" : L" matches");
            if (chosen > 0)
                button("rv:fr:go", {m.right() - 320, y, 320, 34}, go + L" with “" + w(rv_.frWith.substr(0, 20)) + L"”", [this, chosen, chosenParts] {
                    const std::wstring ask = L"Replace " + std::to_wstring(chosen) + (chosen == 1 ? L" match" : L" matches") + L" of “" + w(rv_.frFind) + L"” with “" +
                                             w(rv_.frWith) + L"” in " + std::to_wstring(chosenParts) + (chosenParts == 1 ? L" chapter or scene?" : L" chapters and scenes?") +
                                             L"\n\nUndo the replace (here) puts them all back; each chapter's text before is also kept in its versions.";
                    if (cjui::messageBox(hwnd(), ask.c_str(), L"Find and replace", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
                    std::vector<Id> nodes;
                    for (auto& h : rv_.frHits) if (!rv_.frOff.count(h.nodeId)) nodes.push_back(h.nodeId);
                    std::map<Id, std::string> before;
                    const int n = studio::findreplace::replace(*lib_, nodes, rv_.frFind, rv_.frWith, {rv_.frCase, rv_.frWhole}, &before);
                    if (before.count(currentNode_)) sendLoad();   // the open chapter shows it
                    rv_.frUndo = std::move(before);
                    rv_.frUndoWhat = L"Replaced " + std::to_wstring(n) + L" “" + w(rv_.frFind) + L"” with “" + w(rv_.frWith) + L"”.";
                    rv_.frOff.clear();
                    rv_.namesDone = false;
                    flash(rv_.frUndoWhat, 6);
                    invalidate();
                }, true);
            y += 50;
            Id lastBook;
            for (const auto& h : rv_.frHits) {
                if (books.size() > 1 && h.bookId != lastBook) {   // the book's name over its chapters
                    lastBook = h.bookId;
                    if (const studio::Book* hb = lib_->book(h.bookId)) {
                        y += 6;
                        gfx_.text(w(hb->title), {m.x, y, cw, 22}, Font::Heading, pal_.ink, {Align::Left, false, true, true});
                        y += 30;
                    }
                }
                const ManuscriptNode* n = lib_->node(h.nodeId);
                if (!n) continue;
                const bool on = !rv_.frOff.count(h.nodeId);
                tick("rv:fr:t:" + h.nodeId, m.x, nodeLabel(*n), on, [this, id = h.nodeId] {
                    if (!rv_.frOff.erase(id)) rv_.frOff.insert(id);
                    invalidate();
                });
                gfx_.text(std::to_wstring(h.count) + (h.count == 1 ? L" match" : L" matches"), {m.right() - 180, y + 2, 100, 20}, Font::Small, pal_.inkMuted,
                          {Align::Right, false});
                linkButton("rv:fr:show:" + h.nodeId, m.right() - 70, y, L"Show it", [this, bid = h.bookId, nid = h.nodeId] {
                    showInWriting(bid, nid, {rv_.frFind});
                });
                y += 28;
                y += gfx_.text(w(h.snippet), {m.x + 28, y, cw - 28, 60}, Font::Small, on ? pal_.ink : pal_.inkFaint) + 12;
            }
        }
    } else if (rv_.section == 11) {
        // ---- Inner text (0.139): convert what a draft marked by hand, thought tags, notes to self.
        namespace it = studio::innertext;
        y += reviewHeader(m, L"Turn what you marked by hand in a draft (single quotes, asterisks, angle brackets...) into inner text, or into notes "
                             L"to yourself. Nothing changes until you choose Convert, and Undo puts it all back.");
        const it::Book ib = it::bookSettings(*lib_, b->id);
        const std::string dlg = ib.dialogue.empty() ? settings_.dialogueQuotes : ib.dialogue;
        const std::string nOpen = ib.noteOpen.empty() ? settings_.noteOpen : ib.noteOpen, nClose = ib.noteOpen.empty() ? settings_.noteClose : ib.noteClose;
        static const it::Marking order[] = {it::Marking::SingleQuotes, it::Marking::DoubleWithTag, it::Marking::Asterisks, it::Marking::Underscores,
                                            it::Marking::Italics, it::Marking::Angle, it::Marking::Square, it::Marking::Curly, it::Marking::TagOnly,
                                            it::Marking::Custom};
        // By value: the menu asks for the labels after this frame is drawn.
        auto markingLabel = [this, nOpen, nClose](int k) -> std::wstring {
            if (k == 10) return L"Notes to self " + w(nOpen) + L"…" + w(nClose);
            static const it::Marking ord[] = {it::Marking::SingleQuotes, it::Marking::DoubleWithTag, it::Marking::Asterisks, it::Marking::Underscores,
                                              it::Marking::Italics, it::Marking::Angle, it::Marking::Square, it::Marking::Curly, it::Marking::TagOnly,
                                              it::Marking::Custom};
            switch (ord[std::clamp(k, 0, 9)]) {
                case it::Marking::SingleQuotes: return L"‘Single quotes’";
                case it::Marking::DoubleWithTag: return L"“Double quotes” with ‘she thought’";
                case it::Marking::Asterisks: return L"*Asterisks*";
                case it::Marking::Underscores: return L"_Underscores_";
                case it::Marking::Italics: return L"Italics";
                case it::Marking::Angle: return L"<Angle brackets>";
                case it::Marking::Square: return L"[Square brackets]";
                case it::Marking::Curly: return L"{Curly brackets}";
                case it::Marking::TagOnly: return L"Plain, with ‘she thought’";
                default: return L"Your own marks: " + (rv_.itOpen.empty() ? std::wstring(L"choose…") : w(rv_.itOpen) + L"…" + w(rv_.itClose));
            }
        };
        const bool notes = rv_.itMarking == 10;
        std::wstring styleName = L"Thought";
        for (auto& st : ib.styles) if (st.id == rv_.itStyle) styleName = w(st.name);
        float bx = m.x;
        auto pill = [&](const std::string& id, const std::wstring& label, std::function<std::vector<ToolItem>()> items) {
            bx += menuButton(id, bx, y, label, std::move(items)) + 10;
        };
        pill("rv:it:mk", L"Marked with: " + markingLabel(rv_.itMarking), [this, markingLabel] {
            std::vector<ToolItem> t;
            for (int k = 0; k <= 10; ++k)
                t.push_back(ToolItem::item(markingLabel(k), [this, k] {
                    if (k == 9) {
                        std::wstring v = w(rv_.itOpen + " " + rv_.itClose);
                        if (!cjui::askText(hwnd(), L"Your own marks", L"The opening and closing marks, with a space between: ~ ~  or  << >>", v, L"Use them")) return;
                        const std::string tx = narrow(v);
                        const size_t sp = tx.find(' ');
                        if (sp == std::string::npos || sp == 0 || sp + 1 >= tx.size()) return;
                        rv_.itOpen = tx.substr(0, sp);
                        rv_.itClose = tx.substr(sp + 1);
                    }
                    rv_.itMarking = k;
                    rv_.itKey.clear(); rv_.itOff.clear(); rv_.itOn.clear();
                    invalidate();
                }, rv_.itMarking == k));
            return t;
        });
        if (!notes)
            pill("rv:it:style", L"Becomes: " + styleName, [this, ib] {
                std::vector<ToolItem> t;
                for (auto& st : ib.styles) t.push_back(ToolItem::item(w(st.name), [this, id = st.id] { rv_.itStyle = id; invalidate(); }, rv_.itStyle == st.id));
                return t;
            });
        static const wchar_t* markerNames[] = {L"Marks: taken out", L"Marks: kept", L"Marks: the style's own"};
        pill("rv:it:markers", markerNames[std::clamp(rv_.itMarkers, 0, 2)], [this] {
            std::vector<ToolItem> t;
            t.push_back(ToolItem::item(L"Take the marks out", [this] { rv_.itMarkers = 0; invalidate(); }, rv_.itMarkers == 0));
            t.push_back(ToolItem::item(L"Keep them as they are", [this] { rv_.itMarkers = 1; invalidate(); }, rv_.itMarkers == 1));
            t.push_back(ToolItem::item(L"Leave it to the style (its quotation marks are added in print)", [this] { rv_.itMarkers = 0; invalidate(); }, false));
            return t;
        });
        y += 44;
        if (!notes && rv_.itMarking != 8) {
            const Rect cb{m.x, y + 2, 20, 20};
            const std::wstring tl = L"Take out “she thought” after each (the style shows it's a thought)";
            addHit("rv:it:tags", {m.x, y, cw, 24}, [this] { rv_.itTags = !rv_.itTags; invalidate(); });
            gfx_.fillRounded(cb, 5, rv_.itTags ? pal_.ribbon : pal_.surface);
            gfx_.strokeRounded(cb, 5, rv_.itTags ? pal_.ribbon : pal_.rule, 1);
            if (rv_.itTags) {
                gfx_.line(cb.x + 4.5f, cb.y + 10.5f, cb.x + 8.5f, cb.y + 14.5f, pal_.paper, 2);
                gfx_.line(cb.x + 8.5f, cb.y + 14.5f, cb.x + 15.5f, cb.y + 5.5f, pal_.paper, 2);
            }
            gfx_.text(tl, {m.x + 28, y + 2, cw - 28, 22}, Font::Body, pal_.ink, {Align::Left, false, true});
            if (focused("rv:it:tags")) focusRing(cb);
            y += 36;
        }
        // Found again when the choice or the book changes.
        it::Find f;
        if (notes) { f.marking = it::Marking::Custom; f.open = nOpen; f.close = nClose; }
        else { f.marking = order[std::clamp(rv_.itMarking, 0, 9)]; f.open = rv_.itOpen; f.close = rv_.itClose; }
        f.dialogueSingle = dlg == "single";
        const bool ready = f.marking != it::Marking::Custom || (!f.open.empty() && !f.close.empty());
        const std::string key = b->id + "|" + std::to_string(rv_.itMarking) + "|" + f.open + "\x1f" + f.close + "|" + dlg + "|" + std::to_string(lib_->changesMade());
        if (key != rv_.itKey) {
            rv_.itKey = key;
            rv_.itHits.clear(); rv_.itTagHits.clear(); rv_.itNotes.clear();
            for (const ManuscriptNode* n : lib_->manuscriptOf(b->id)) {
                const std::string doc = lib_->nodeContent(n->id);
                if (ready) for (auto& mt : it::findIn(doc, f)) rv_.itHits.push_back({n->id, mt});
                for (auto& mt : it::thoughtTags(doc)) rv_.itTagHits.push_back({n->id, mt});
                for (auto& note : it::notesIn(doc)) rv_.itNotes.push_back({n->id, note});
            }
        }
        if (!rv_.itUndo.empty()) {
            button("rv:it:undo", {m.x, y, 200, 32}, L"Undo the conversion", [this] {
                int n = 0;
                for (auto& [id, before] : rv_.itUndo) n += lib_->restoreNodeText(id, before) ? 1 : 0;
                if (rv_.itUndo.count(currentNode_)) sendLoad();
                rv_.itUndo.clear();
                flash(L"Put back the text of " + std::to_wstring(n) + (n == 1 ? L" chapter." : L" chapters."), 5);
                invalidate();
            });
            gfx_.text(rv_.itUndoWhat, {m.x + 214, y + 7, cw - 214, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
            y += 46;
        }
        auto chosen = [this](int i) { return rv_.itHits[size_t(i)].m.unsure ? rv_.itOn.count(i) > 0 : rv_.itOff.count(i) == 0; };
        int count = 0, unsure = 0;
        for (int i = 0; i < int(rv_.itHits.size()); ++i) { count += chosen(i); unsure += rv_.itHits[size_t(i)].m.unsure; }
        if (!ready) {
            y += gfx_.text(L"Choose your own marks to look for.", {m.x, y, cw, 24}, Font::Body, pal_.inkFaint) + 10;
        } else if (rv_.itHits.empty()) {
            y += gfx_.text(L"Nothing marked that way in this book.", {m.x, y, cw, 24}, Font::Body, pal_.inkFaint) + 10;
        } else {
            std::wstring sum = std::to_wstring(rv_.itHits.size()) + (rv_.itHits.size() == 1 ? L" found" : L" found");
            if (unsure) sum += L", " + std::to_wstring(unsure) + L" to decide (left out unless you tick them)";
            gfx_.text(sum, {m.x, y + 6, cw - 250, 22}, Font::BodyStrong, pal_.ink, {Align::Left, false, true});
            if (count > 0)
                button("rv:it:go", {m.right() - 240, y, 240, 34}, L"Convert " + std::to_wstring(count) + (count == 1 ? L" place" : L" places"),
                       [this, f, notes, count, chosen] {
                    namespace it = studio::innertext;
                    if (editor_.ready()) editor_.send(R"({"type":"flush"})");
                    it::Apply a;
                    a.style = notes ? "note" : rv_.itStyle;
                    a.markers = rv_.itMarkers == 1 ? it::Markers::Keep : it::Markers::Remove;
                    a.removeTag = rv_.itTags && !notes;
                    std::map<Id, std::vector<it::Match>> by;
                    for (int i = 0; i < int(rv_.itHits.size()); ++i) if (chosen(i)) by[rv_.itHits[size_t(i)].node].push_back(rv_.itHits[size_t(i)].m);
                    std::map<Id, std::string> before;
                    for (auto& [node, list] : by) {
                        const std::string doc = lib_->nodeContent(node);
                        // Only if the chapter hasn't changed since the matches were found.
                        if (it::findIn(doc, f).size() != size_t(std::count_if(rv_.itHits.begin(), rv_.itHits.end(), [&](auto& h) { return h.node == node; })))
                            continue;
                        const std::string after = it::apply(doc, list, a);
                        if (after == doc) continue;
                        before[node] = doc;
                        lib_->restoreNodeText(node, after);
                    }
                    if (before.count(currentNode_)) sendLoad();
                    rv_.itUndo = std::move(before);
                    rv_.itUndoWhat = L"Converted " + std::to_wstring(count) + (count == 1 ? L" place." : L" places.");
                    rv_.itOff.clear(); rv_.itOn.clear(); rv_.itKey.clear();
                    flash(rv_.itUndoWhat, 6);
                    invalidate();
                }, true);
            y += 48;
            for (int i = 0; i < int(rv_.itHits.size()) && i < 400; ++i) {
                const auto& h = rv_.itHits[size_t(i)];
                const ManuscriptNode* n = lib_->node(h.node);
                const bool on = chosen(i);
                const std::string id = "rv:it:t:" + std::to_string(i);
                const Rect cb{m.x, y + 2, 20, 20};
                addHit(id, {m.x, y, cw - 90, 24}, [this, i] {
                    if (rv_.itHits[size_t(i)].m.unsure) { if (!rv_.itOn.erase(i)) rv_.itOn.insert(i); }
                    else if (!rv_.itOff.erase(i)) rv_.itOff.insert(i);
                    invalidate();
                });
                gfx_.fillRounded(cb, 5, on ? pal_.ribbon : pal_.surface);
                gfx_.strokeRounded(cb, 5, on ? pal_.ribbon : pal_.rule, 1);
                if (on) {
                    gfx_.line(cb.x + 4.5f, cb.y + 10.5f, cb.x + 8.5f, cb.y + 14.5f, pal_.paper, 2);
                    gfx_.line(cb.x + 8.5f, cb.y + 14.5f, cb.x + 15.5f, cb.y + 5.5f, pal_.paper, 2);
                }
                gfx_.text(n ? nodeLabel(*n) : std::wstring(), {m.x + 28, y + 2, cw - 120, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
                linkButton("rv:it:show:" + std::to_string(i), m.right() - 70, y, L"Show it", [this, bid = b->id, nid = h.node,
                                                                                            words = h.m.text.substr(h.m.innerStart, h.m.innerEnd - h.m.innerStart)] {
                    showInWriting(bid, nid, {words.substr(0, 60)});
                });
                y += 24;
                y += gfx_.text(w(it::snippet(h.m)), {m.x + 28, y, cw - 28, 60}, Font::Small, on ? pal_.ink : pal_.inkFaint) + 4;
                if (h.m.unsure) y += gfx_.text(w(h.m.why), {m.x + 28, y, cw - 28, 40}, Font::Small, pal_.live) + 4;
                y += 8;
            }
        }
        // Thought tags left in the text: "she thought" after a thought that's already set apart.
        y += 14;
        gfx_.text(L"THOUGHT TAGS", {m.x, y, cw, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
        y += 24;
        if (rv_.itTagHits.empty()) {
            y += gfx_.text(L"No “she thought” or “he wondered” after inner text.", {m.x, y, cw, 24}, Font::Body, pal_.inkFaint) + 10;
        } else {
            int tagsOn = 0;
            for (int i = 0; i < int(rv_.itTagHits.size()); ++i) tagsOn += !rv_.itTagOff.count(i);
            y += gfx_.text(L"Once a thought is set apart, the tag after it can often go. Untick any you'd keep.", {m.x, y, cw - 250, 40}, Font::Small,
                           pal_.inkMuted, {Align::Left, false, true});
            if (tagsOn > 0)
                button("rv:it:tagsgo", {m.right() - 240, y - 20, 240, 34}, L"Take out " + std::to_wstring(tagsOn) + (tagsOn == 1 ? L" tag" : L" tags"), [this] {
                    namespace it = studio::innertext;
                    if (editor_.ready()) editor_.send(R"({"type":"flush"})");
                    std::map<Id, std::vector<it::Match>> by;
                    int n = 0;
                    for (int i = 0; i < int(rv_.itTagHits.size()); ++i)
                        if (!rv_.itTagOff.count(i)) { by[rv_.itTagHits[size_t(i)].node].push_back(rv_.itTagHits[size_t(i)].m); ++n; }
                    std::map<Id, std::string> before;
                    for (auto& [node, list] : by) {
                        const std::string doc = lib_->nodeContent(node);
                        const std::string after = it::removeTags(doc, list);
                        if (after == doc) continue;
                        before[node] = doc;
                        lib_->restoreNodeText(node, after);
                    }
                    if (before.count(currentNode_)) sendLoad();
                    rv_.itUndo = std::move(before);
                    rv_.itUndoWhat = L"Took out " + std::to_wstring(n) + (n == 1 ? L" thought tag." : L" thought tags.");
                    rv_.itTagOff.clear(); rv_.itKey.clear();
                    flash(rv_.itUndoWhat, 6);
                    invalidate();
                });
            y += 20;
            for (int i = 0; i < int(rv_.itTagHits.size()) && i < 200; ++i) {
                const auto& h = rv_.itTagHits[size_t(i)];
                const bool on = !rv_.itTagOff.count(i);
                const std::string id = "rv:it:tag:" + std::to_string(i);
                const Rect cb{m.x, y + 2, 20, 20};
                addHit(id, {m.x, y, cw - 90, 24}, [this, i] { if (!rv_.itTagOff.erase(i)) rv_.itTagOff.insert(i); invalidate(); });
                gfx_.fillRounded(cb, 5, on ? pal_.ribbon : pal_.surface);
                gfx_.strokeRounded(cb, 5, on ? pal_.ribbon : pal_.rule, 1);
                if (on) {
                    gfx_.line(cb.x + 4.5f, cb.y + 10.5f, cb.x + 8.5f, cb.y + 14.5f, pal_.paper, 2);
                    gfx_.line(cb.x + 8.5f, cb.y + 14.5f, cb.x + 15.5f, cb.y + 5.5f, pal_.paper, 2);
                }
                std::string tag = h.m.text.substr(h.m.tagStart, h.m.tagEnd - h.m.tagStart);
                while (!tag.empty() && (tag[0] == ',' || tag[0] == ' ')) tag.erase(0, 1);
                gfx_.text(L"“" + w(tag) + L"”", {m.x + 28, y + 2, cw - 120, 20}, Font::SmallStrong, pal_.ink, {Align::Left, false, true});
                linkButton("rv:it:tshow:" + std::to_string(i), m.right() - 70, y, L"Show it", [this, bid = b->id, nid = h.node, tag] {
                    showInWriting(bid, nid, {tag});
                });
                y += 24;
                y += gfx_.text(w(it::snippet(h.m)), {m.x + 28, y, cw - 28, 60}, Font::Small, on ? pal_.ink : pal_.inkFaint) + 12;
            }
        }
        // Notes to self: everything marked as a draft note, to find before it's finished.
        y += 14;
        gfx_.text(L"NOTES TO SELF", {m.x, y, cw, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
        y += 24;
        if (rv_.itNotes.empty()) {
            y += gfx_.text(L"No notes to self. Select words in Writing and right-click › Draft note to leave one; they're never printed.",
                           {m.x, y, cw, 40}, Font::Body, pal_.inkFaint, {Align::Left, false, true}) + 10;
        } else {
            for (size_t i = 0; i < rv_.itNotes.size() && i < 300; ++i) {
                const auto& [node, text] = rv_.itNotes[i];
                const ManuscriptNode* n = lib_->node(node);
                gfx_.text(n ? nodeLabel(*n) : std::wstring(), {m.x, y, cw - 90, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
                linkButton("rv:it:nshow:" + std::to_string(i), m.right() - 70, y - 2, L"Show it", [this, bid = b->id, nid = node, t = text] {
                    showInWriting(bid, nid, {t.substr(0, 60)});
                });
                y += 22;
                y += gfx_.text(w(text.substr(0, 400)), {m.x, y, cw - 80, 80}, Font::Body, pal_.ink) + 12;
            }
        }
    } else if (rv_.section == 10) {
        // ---- Editor's changes (0.120): tracked changes from a Word file, accepted or rejected one by one.
        namespace wr = studio::wordreturn;
        y += reviewHeader(m, L"The tracked changes in a Word file your editor sent back, in the order of the book. Accept one to make it in your "
                             L"text (the text before is kept as a version) or reject it to leave your words as they are.");
        const std::string key = lib_->setting("wordchanges:" + b->id);
        if (key != rv_.wrKey) { rv_.wrKey = key; rv_.wrList = wr::pending(*lib_, b->id); }
        auto done = [this](bool ok, const Id& node) {
            if (!ok) { flash(L"That change's words can't be found any more: the text has changed since. Reject it, or make it by hand.", 7); return; }
            if (node == currentNode_) sendLoad();
            rv_.wrKey.clear();
            invalidate();
        };
        if (rv_.wrList.empty()) {
            y += gfx_.text(L"No changes waiting. Review tools ▾ › Import an editor's Word file… brings in a file your editor sent back "
                           L"with tracked changes and comments (from Save as Word or the manuscript format, or any file whose chapter headings "
                           L"are your chapter titles).",
                           {m.x, y, cw, 120}, Font::Body, pal_.inkMuted) + 12;
        } else {
            const int total = (int)rv_.wrList.size();
            gfx_.text(std::to_wstring(total) + (total == 1 ? L" change waiting" : L" changes waiting"), {m.x, y + 6, cw - 380, 22}, Font::BodyStrong, pal_.ink,
                      {Align::Left, false});
            button("rv:wr:all", {m.right() - 370, y, 180, 34}, L"Accept them all", [this, bid = b->id] {
                const auto list = studio::wordreturn::pending(*lib_, bid);
                if (cjui::messageBox(hwnd(), (L"Accept all " + std::to_wstring(list.size()) + L" changes? Each chapter keeps its text before as a version.").c_str(),
                                     L"Editor's changes", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
                int made = 0, lost = 0;
                bool reload = false;
                for (const auto& c : list) {
                    if (studio::wordreturn::accept(*lib_, bid, c.id)) { ++made; reload = reload || c.nodeId == currentNode_; }
                    else ++lost;
                }
                if (reload) sendLoad();
                rv_.wrKey.clear();
                flash(L"Made " + std::to_wstring(made) + (made == 1 ? L" change." : L" changes.") +
                          (lost ? L" " + std::to_wstring(lost) + L" couldn't be found and are still listed." : L""), 7);
                invalidate();
            });
            button("rv:wr:none", {m.right() - 180, y, 180, 34}, L"Reject them all", [this, bid = b->id] {
                if (cjui::messageBox(hwnd(), L"Reject every change that's left? Your text stays as it is.", L"Editor's changes",
                                     MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
                studio::wordreturn::setPending(*lib_, bid, {});
                rv_.wrKey.clear();
                invalidate();
            });
            y += 50;
            // Words laid out in a line that wraps: before (muted), removed (struck through), added (shaded), after (muted).
            auto flowLine = [&](const std::vector<std::pair<std::wstring, int>>& parts, float x0, float width) {
                float x = 0, ly = 0;
                const float lineH = 24, spaceW = gfx_.measureWidth(L" ", Font::Serif);
                for (const auto& [text, kind] : parts) {
                    size_t i = 0;
                    while (i < text.size()) {
                        if (text[i] == L' ' || text[i] == L'\n') { ++i; continue; }
                        size_t j = i;
                        while (j < text.size() && text[j] != L' ' && text[j] != L'\n') ++j;
                        const std::wstring word = text.substr(i, j - i);
                        const float ww = gfx_.measureWidth(word, Font::Serif);
                        if (x > 0 && x + ww > width) { x = 0; ly += lineH; }
                        const Rect wr2{x0 + x, y + ly, ww + 4, lineH};
                        if (kind == 2) {
                            gfx_.fill({wr2.x - 2, wr2.y + 1, ww + 4, 22}, pal_.ribbon.withAlpha(0.18f));
                            gfx_.text(word, wr2, Font::Serif, pal_.ink, {Align::Left, false});
                        } else if (kind == 1) gfx_.text(word, wr2, Font::Serif, pal_.live, {Align::Left, false, false, false, true});
                        else gfx_.text(word, wr2, Font::Serif, pal_.inkMuted, {Align::Left, false});
                        x += ww + spaceW;
                        i = j;
                    }
                }
                return ly + lineH;
            };
            std::string lastChapter = "\x01";
            int shown = 0;
            for (const auto& c : rv_.wrList) {
                if (++shown > 300) {
                    y += gfx_.text(std::to_wstring(total - 300) + L" more below these; accept or reject some to see them.", {m.x, y, cw, 24}, Font::Small,
                                   pal_.inkFaint) + 8;
                    break;
                }
                if (c.nodeId + c.chapter != lastChapter) {
                    lastChapter = c.nodeId + c.chapter;
                    y += 6;
                    gfx_.text(w(c.chapter.empty() ? std::string("Untitled") : c.chapter), {m.x, y, cw - 220, 22}, Font::Heading, pal_.ink,
                              {Align::Left, false, true, true});
                    linkButton("rv:wr:ch:" + c.id, m.right() - 200, y, L"Accept all in this chapter", [this, bid = b->id, nid = c.nodeId] {
                        int made = 0;
                        for (const auto& x : studio::wordreturn::pending(*lib_, bid))
                            if (x.nodeId == nid && studio::wordreturn::accept(*lib_, bid, x.id)) ++made;
                        if (nid == currentNode_) sendLoad();
                        rv_.wrKey.clear();
                        flash(L"Made " + std::to_wstring(made) + (made == 1 ? L" change" : L" changes") + L" in this chapter.", 5);
                        invalidate();
                    });
                    y += 32;
                }
                const float top = y;
                std::wstring what = c.paragraph == 1 ? L"Added a paragraph" : c.paragraph == 2 ? L"Deleted a paragraph"
                                    : c.removed.empty() ? L"Added" : c.added.empty() ? L"Deleted" : L"Changed";
                gfx_.text(what + (c.author.empty() ? L"" : L" · " + w(c.author)), {m.x + 14, y + 10, cw - 220, 18}, Font::Small, pal_.inkFaint,
                          {Align::Left, false, true});
                y += 32;
                std::vector<std::pair<std::wstring, int>> parts;
                if (c.paragraph == 1) parts = {{L"…" + w(c.before), 0}, {w(c.added), 2}};
                else if (c.paragraph == 2) parts = {{w(c.removed), 1}};
                else parts = {{(c.before.size() >= 40 ? L"…" : L"") + w(c.before), 0}, {w(c.removed), 1}, {w(c.added), 2},
                              {w(c.after) + (c.after.size() >= 40 ? L"…" : L""), 0}};
                y += flowLine(parts, m.x + 14, cw - 28 - 200) + 12;
                const float rowH = std::max(y - top, 74.0f);
                gfx_.strokeRounded({m.x, top, cw, rowH}, 10, pal_.rule);
                float bx = m.right() - 190;
                button("rv:wr:yes:" + c.id, {bx, top + 12, 86, 32}, L"Accept", [this, bid = b->id, id = c.id, nid = c.nodeId, done] {
                    done(studio::wordreturn::accept(*lib_, bid, id), nid);
                }, true);
                button("rv:wr:no:" + c.id, {bx + 94, top + 12, 86, 32}, L"Reject", [this, bid = b->id, id = c.id] {
                    studio::wordreturn::reject(*lib_, bid, id);
                    rv_.wrKey.clear();
                    invalidate();
                });
                linkButton("rv:wr:show:" + c.id, bx, top + 50, L"Show it", [this, bid = b->id, c] {
                    std::vector<std::string> words;
                    if (!c.removed.empty() && c.paragraph != 1) words.push_back(c.removed);
                    else if (!c.before.empty()) words.push_back(c.before.size() > 30 ? c.before.substr(c.before.size() - 30) : c.before);
                    showInWriting(bid, c.nodeId, words);
                });
                y = top + rowH + 10;
            }
        }
    } else if (rv_.section == 9) {
        // ---- Charts (0.118): viewpoints, sentence length, names; worked out again when the library changes.
        namespace ch = studio::charts;
        y += reviewHeader(m, L"How the book is put together, worked out from its text: whose eyes it's seen through, how long its sentences run, and "
                             L"which names come up most.");
        const std::string key = b->id + "|" + std::to_string(lib_->changesMade());
        if (key != rv_.chKey) {
            rv_.chKey = key;
            rv_.chPov.clear();
            rv_.chNames.clear();
            std::vector<int> lengths;
            std::map<Id, ReviewState::PovRow> pov;
            std::string all;
            for (const ManuscriptNode* n : lib_->manuscriptOf(b->id)) {
                if (!n || n->deleted || n->kind == NodeKind::Part) continue;
                const std::string text = studio::doc::plainText(lib_->nodeContent(n->id));
                const auto ls = ch::sentenceLengths(text);
                lengths.insert(lengths.end(), ls.begin(), ls.end());
                auto& row = pov[n->povId];
                ++row.parts;
                row.words += n->wordCount;
                all += text + "\n\n";
            }
            for (auto& [id, row] : pov) {
                if (const Entry* e = id.empty() ? nullptr : lib_->entry(id)) row.name = w(e->name), row.colour = povColour(id);
                else row.name = L"No viewpoint set", row.colour = pal_.inkFaint;
                if (row.parts) rv_.chPov.push_back(row);
            }
            std::sort(rv_.chPov.begin(), rv_.chPov.end(), [](auto& a, auto& b2) { return a.words > b2.words; });
            rv_.chHist = ch::histogram(lengths, 5, 8);
            rv_.chSentences = (int)lengths.size();
            rv_.chLongest = lengths.empty() ? 0 : *std::max_element(lengths.begin(), lengths.end());
            double sum = 0;
            for (int l : lengths) sum += l;
            rv_.chAvg = lengths.empty() ? 0 : sum / lengths.size();
            // Names: every bible entry of the book's world (other names counted with it), most named first.
            for (const Entry* e : lib_->entriesOf(b->worldId, b->worldId.empty() ? b->id : Id{})) {
                if (e->deleted) continue;
                int c = ch::countWholeWord(all, e->name);
                for (auto& a : e->aliases) c += ch::countWholeWord(all, a);
                if (c > 0) rv_.chNames.push_back({w(e->name), c});
            }
            std::sort(rv_.chNames.begin(), rv_.chNames.end(), [](auto& a, auto& b2) { return a.second > b2.second; });
            if (rv_.chNames.size() > 15) rv_.chNames.resize(15);
        }
        auto bars = [&](const std::vector<std::pair<std::wstring, double>>& rows, const std::vector<std::wstring>& notes, const std::vector<Color>& colours) {
            double top = 1;
            for (auto& r2 : rows) top = std::max(top, r2.second);
            const float labelW = std::min(220.0f, cw * 0.3f), barW = cw - labelW - 170;
            for (std::size_t i = 0; i < rows.size(); ++i) {
                gfx_.text(rows[i].first, {m.x, y + 2, labelW - 10, 20}, Font::Body, pal_.ink, {Align::Left, false, true, true});
                const float bw = std::max(3.0f, barW * (float)(rows[i].second / top));
                gfx_.fillRounded({m.x + labelW, y + 4, bw, 16}, 3, i < colours.size() ? colours[i] : pal_.ribbon);
                gfx_.text(notes[i], {m.x + labelW + bw + 8, y + 2, cw - labelW - bw - 8, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
                y += 26;
            }
        };
        auto heading = [&](const wchar_t* t) {
            y += 12;
            gfx_.text(t, {m.x, y, cw, 18}, Font::Label, pal_.inkFaint, {Align::Left, false});
            y += 26;
        };
        heading(L"WHOSE EYES");
        if (rv_.chPov.empty()) y += gfx_.text(L"No chapters yet.", {m.x, y, cw, 22}, Font::Small, pal_.inkFaint) + 6;
        else {
            std::vector<std::pair<std::wstring, double>> rows;
            std::vector<std::wstring> notes;
            std::vector<Color> cols;
            for (auto& r2 : rv_.chPov) {
                rows.push_back({r2.name, (double)r2.words});
                notes.push_back(num(r2.words) + L" words · " + std::to_wstring(r2.parts) + (r2.parts == 1 ? L" chapter or scene" : L" chapters and scenes"));
                cols.push_back(r2.colour);
            }
            bars(rows, notes, cols);
        }
        heading(L"SENTENCE LENGTH");
        if (!rv_.chSentences) y += gfx_.text(L"No sentences yet.", {m.x, y, cw, 22}, Font::Small, pal_.inkFaint) + 6;
        else {
            wchar_t avg[32];
            swprintf(avg, 32, L"%.1f", rv_.chAvg);
            gfx_.text(std::wstring(avg) + L" words on average, across " + num(rv_.chSentences) + L" sentences; the longest has " + std::to_wstring(rv_.chLongest) + L".",
                      {m.x, y, cw, 22}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
            y += 30;
            const float chh = 120, colw = cw / 8;
            int top = 1;
            for (int v : rv_.chHist) top = std::max(top, v);
            for (int i = 0; i < 8; ++i) {
                const float hh = chh * rv_.chHist[(size_t)i] / top, x0 = m.x + i * colw;
                if (hh > 0) gfx_.fillRounded({x0 + 6, y + chh - hh, colw - 12, hh}, 3, i >= 6 ? pal_.live.withAlpha(0.7f) : pal_.ribbon);
                gfx_.text(std::to_wstring(rv_.chHist[(size_t)i]), {x0, y + chh - hh - 18, colw, 16}, Font::Small, pal_.inkFaint, {Align::Center, false});
                gfx_.text(i == 7 ? L"36+" : std::to_wstring(i * 5 + 1) + L"–" + std::to_wstring(i * 5 + 5), {x0, y + chh + 6, colw, 16}, Font::Small,
                          pal_.inkMuted, {Align::Center, false});
            }
            gfx_.line(m.x, y + chh + 0.5f, m.right(), y + chh + 0.5f, pal_.rule);
            y += chh + 30;
            gfx_.text(L"Words in a sentence. Long ones (over 30 words) are shaded.", {m.x, y, cw, 18}, Font::Small, pal_.inkFaint, {Align::Left, false});
            y += 24;
        }
        heading(L"NAMES MOST USED");
        if (rv_.chNames.empty()) y += gfx_.text(L"No bible names in the text yet.", {m.x, y, cw, 22}, Font::Small, pal_.inkFaint) + 6;
        else {
            std::vector<std::pair<std::wstring, double>> rows;
            std::vector<std::wstring> notes;
            for (auto& [n, c] : rv_.chNames) rows.push_back({n, (double)c}), notes.push_back(num(c));
            bars(rows, notes, {});
            gfx_.text(L"Each bible entry's name and other names, as whole words in this book.", {m.x, y, cw, 18}, Font::Small, pal_.inkFaint, {Align::Left, false});
            y += 24;
        }
    } else if (rv_.section == 7) {
        // ---- Set-ups and pay-offs (0.117).
        namespace pl = studio::plants;
        y += reviewHeader(m, L"Select words in Writing, right-click and choose Mark as a set-up\u2026 for something you plant, or Mark as a pay-off\u2026 where it "
                             L"pays off. They're comments, so they never reach what you publish.");
        std::map<std::string, int> places;
        int k = 0;
        for (const Comment* c : lib_->commentsInBook(b->id)) places[c->id] = k++;
        const auto list = pl::threads(plantMarks(b->id), places);
        int unpaid = 0;
        for (auto& t : list) unpaid += !t.paid;
        if (list.empty()) {
            y += gfx_.text(L"No set-ups yet.", {m.x, y, cw, 30}, Font::Body, pal_.inkFaint) + 10;
        } else {
            gfx_.text(std::to_wstring(unpaid) + (unpaid == 1 ? L" set-up isn't paid off yet" : L" set-ups aren't paid off yet"), {m.x, y, cw, 24},
                      Font::BodyStrong, unpaid ? pal_.live : pal_.ink, {Align::Left, false});
            y += 34;
            auto where = [&](const std::string& commentId, float x, float& yy, const std::wstring& lead) {
                const Comment* c = lib_->comment(commentId);
                if (!c) return;
                const ManuscriptNode* n = lib_->node(c->nodeId);
                const std::wstring head = lead + (n ? nodeLabel(*n) : std::wstring(L"?"));
                gfx_.text(head, {x, yy, cw - (x - m.x) - 90, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
                linkButton("rv:pl:show:" + commentId, m.right() - 80, yy - 2, L"Show it", [this, id = commentId] { showComment(id); });
                yy += 20;
                yy += gfx_.text(L"\u201C" + w(c->quote.substr(0, 220)) + L"\u201D", {x, yy, cw - (x - m.x), 60}, Font::Small, pal_.ink) + 8;
            };
            for (const auto& t : list) {
                std::wstring title = t.setupGone ? L"A pay-off whose set-up was removed" : w(t.name);
                std::wstring state = t.setupGone ? L"" : !t.paid ? L"Not paid off yet" : t.early ? L"Paid off before it's set up" : L"Paid off";
                gfx_.text(title, {m.x, y, cw - 200, 24}, Font::BodyStrong, pal_.ink, {Align::Left, false, true, true});
                gfx_.text(state, {m.right() - 200, y + 2, 200, 20}, Font::Small, !t.paid || t.early || t.setupGone ? pal_.live : pal_.inkMuted,
                          {Align::Right, false});
                y += 28;
                if (!t.setupGone) where(t.setup, m.x + 14, y, L"Set up in ");
                for (auto& p : t.payoffs) where(p, m.x + 14, y, L"Paid off in ");
                y += 8;
                gfx_.line(m.x, y - 4.5f, m.right(), y - 4.5f, pal_.rule.withAlpha(0.5f));
                y += 6;
            }
        }
    } else if (rv_.section == 6) {
        // ---- Revision (0.116): the book's checklist, ticked chapter by chapter.
        namespace gl = studio::goals;
        y += reviewHeader(m, L"Go through each chapter with your own list and tick off what's done. Change the list in the details card on the right.");
        const std::vector<gl::Item> items = revisionList(b->id);
        std::vector<const ManuscriptNode*> chapters;
        for (const ManuscriptNode* n : lib_->manuscriptOf(b->id))
            if (n->kind == NodeKind::Chapter) chapters.push_back(n);
        int done = 0, total = (int)(items.size() * chapters.size());
        for (const ManuscriptNode* n : chapters) done += gl::ticked(items, gl::parseTicks(lib_->setting("revision:ticks:" + n->id)));
        if (items.empty()) {
            y += gfx_.text(L"The checklist is empty. Add items in the details card on the right.", {m.x, y, cw, 40}, Font::Body, pal_.inkMuted) + 14;
        } else if (chapters.empty()) {
            y += gfx_.text(L"This book has no chapters yet.", {m.x, y, cw, 40}, Font::Body, pal_.inkMuted) + 14;
        } else {
            // Overall.
            gfx_.text(std::to_wstring(total ? done * 100 / total : 0) + L"%", {m.x, y, 120, 34}, Font::Title, pal_.ink, {Align::Left, false});
            gfx_.text(std::to_wstring(done) + L" of " + std::to_wstring(total) + L" ticked across " + std::to_wstring(chapters.size()) +
                          (chapters.size() == 1 ? L" chapter" : L" chapters"),
                      {m.x + 120, y + 10, cw - 120, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
            y += 48;
            // The list, numbered: the numbers head the columns below.
            for (std::size_t k = 0; k < items.size(); ++k) {
                gfx_.text(std::to_wstring(k + 1), {m.x, y, 24, 20}, Font::BodyStrong, pal_.ribbon, {Align::Left, false});
                y += gfx_.text(w(items[k].text), {m.x + 26, y, cw - 26, 40}, Font::Small, pal_.ink) + 4;
            }
            y += 14;
            const float box = 22, gapX = 8, nameW = std::max(140.0f, cw - items.size() * (box + gapX) - 90);
            for (std::size_t k = 0; k < items.size(); ++k)
                gfx_.text(std::to_wstring(k + 1), {m.x + nameW + k * (box + gapX), y, box, 16}, Font::Small, pal_.inkFaint, {Align::Center, false});
            y += 22;
            for (const ManuscriptNode* n : chapters) {
                std::set<std::string> ticks = gl::parseTicks(lib_->setting("revision:ticks:" + n->id));
                const int mine = gl::ticked(items, ticks);
                const bool all = mine == (int)items.size();
                gfx_.text(nodeLabel(*n), {m.x, y + 2, nameW - 12, 20}, all ? Font::Body : Font::BodyStrong, all ? pal_.inkMuted : pal_.ink,
                          {Align::Left, false, true, true});
                for (std::size_t k = 0; k < items.size(); ++k) {
                    const Rect bx{m.x + nameW + k * (box + gapX), y, box, box};
                    const std::string id = "rv:rev:" + n->id + ":" + items[k].id;
                    const bool on = ticks.count(items[k].id) > 0;
                    addHit(id, bx, [this, nid = n->id, iid = items[k].id] {
                        std::set<std::string> t = studio::goals::parseTicks(lib_->setting("revision:ticks:" + nid));
                        if (!t.erase(iid)) t.insert(iid);
                        lib_->setSetting("revision:ticks:" + nid, studio::goals::ticksJson(t));
                        invalidate();
                    });
                    tooltip(id, w(items[k].text) + (on ? L" (done)" : L""));
                    const float hv = hoverAmount(id);
                    gfx_.fillRounded(bx, 5, on ? pal_.ribbon : pal_.surface.withAlpha(0.6f + 0.4f * hv));
                    gfx_.strokeRounded(bx, 5, on ? pal_.ribbon : pal_.rule, 1);
                    if (on) {   // a tick
                        gfx_.line(bx.x + 5, bx.y + 11.5f, bx.x + 9.5f, bx.y + 16, pal_.paper, 2.2f);
                        gfx_.line(bx.x + 9.5f, bx.y + 16, bx.x + 17, bx.y + 6.5f, pal_.paper, 2.2f);
                    }
                    if (focused(id)) focusRing(bx);
                }
                gfx_.text(std::to_wstring(mine) + L"/" + std::to_wstring(items.size()), {m.right() - 60, y + 2, 60, 20}, Font::Small,
                          all ? pal_.ribbon : pal_.inkMuted, {Align::Right, false});
                y += box + 10;
            }
        }
    } else {
        // ---- Goals.
        y += reviewHeader(m, L"Words you add while writing, day by day, across every book. Imported text doesn't count.");
        const std::string today = Library::localDay(now());
        const std::string from = dayBefore(today, 27);
        const auto all = lib_->wordsWritten({}, from);
        const auto mine = lib_->wordsWritten(rv_.book, from);
        const std::int64_t goal = dailyGoal();
        // Streak: days in a row (to today, or to yesterday if today isn't done yet) with any words written.
        const int streak = writingStreak();
        std::int64_t week = 0, month = 0;
        for (int i = 0; i < 28; ++i) {
            const std::string d = dayBefore(today, i);
            const std::int64_t v = all.count(d) ? all.at(d) : 0;
            month += v;
            if (i < 7) week += v;
        }
        // Figures.
        const float fw = cw / 4;
        auto figure = [&](int i, const std::wstring& big, const std::wstring& small) {
            gfx_.text(big, {m.x + fw * i, y, fw - 10, 34}, Font::Title, pal_.ink, {Align::Left, false});
            gfx_.text(small, {m.x + fw * i, y + 36, fw - 10, 18}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
        };
        const std::int64_t todayWords = all.count(today) ? all.at(today) : 0;
        figure(0, num(todayWords), goal ? L"today, of " + num(goal) : L"today");
        figure(1, num(week), L"in the last 7 days");
        figure(2, num(month), L"in the last 28 days");
        figure(3, std::to_wstring(streak), streak == 1 ? L"day in a row" : L"days in a row");
        y += 80;
        // The last 28 days.
        const float ch = 150;
        std::int64_t top = std::max<std::int64_t>(goal, 1);
        for (auto& [d, v] : all) top = std::max(top, v);
        const float bw = cw / 28;
        gfx_.line(m.x, y + ch + 0.5f, m.right(), y + ch + 0.5f, pal_.rule);
        if (goal) {
            const float gy = y + ch - ch * (float)goal / top;
            for (float gx = m.x; gx < m.right(); gx += 8) gfx_.line(gx, gy, std::min(gx + 4, m.right()), gy, pal_.inkFaint);
            gfx_.text(L"Goal", {m.right() - 60, gy - 18, 60, 16}, Font::Small, pal_.inkFaint, {Align::Right, false});
        }
        for (int i = 27; i >= 0; --i) {
            const std::string d = dayBefore(today, i);
            const std::int64_t v = all.count(d) ? all.at(d) : 0, vb = mine.count(d) ? mine.at(d) : 0;
            const float x0 = m.x + (27 - i) * bw;
            const float hAll = ch * (float)v / top, hMine = ch * (float)vb / top;
            if (v > 0) gfx_.fillRounded({x0 + 2, y + ch - hAll, bw - 4, hAll}, 2, pal_.ribbon.withAlpha(0.3f));
            if (vb > 0) gfx_.fillRounded({x0 + 2, y + ch - hMine, bw - 4, hMine}, 2, pal_.ribbon);
            if (i % 7 == 0)
                gfx_.text(w(d.substr(8, 2) + "/" + d.substr(5, 2)), {x0 - 10, y + ch + 6, bw + 20, 16}, Font::Small, pal_.inkFaint, {Align::Center, false});
        }
        y += ch + 32;
        gfx_.fillRounded({m.x, y + 3, 12, 12}, 2, pal_.ribbon);
        gfx_.text(w(b->title), {m.x + 18, y, 260, 18}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
        gfx_.fillRounded({m.x + 290, y + 3, 12, 12}, 2, pal_.ribbon.withAlpha(0.3f));
        gfx_.text(L"Other books", {m.x + 308, y, 200, 18}, Font::Small, pal_.inkMuted, {Align::Left, false});
        y += 44;
        // ---- Finishing by a date (0.116): the book's length and deadline, set in the details card.
        {
            namespace gl = studio::goals;
            gfx_.text(L"FINISHING THIS BOOK", {m.x, y, cw, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
            y += 24;
            const std::string by = planPref(b->id, "deadline", "");
            const gl::Deadline dl = gl::plan(b->wordCount, bookTarget(b->id), today, by, lib_->wordsWritten(b->id, dayBefore(today, 30)));
            if (!dl.set) {
                y += gfx_.text(bookTarget(b->id) > 0 ? L"Give this book a day to finish by, in the details card on the right, and Studio works out the words a day it needs."
                                                     : L"Give this book its length and a day to finish by, in the details card on the right, and Studio works out the words a day it needs.",
                               {m.x, y, cw, 60}, Font::Body, pal_.inkMuted) + 18;
            } else {
                auto wd = [&](const std::string& d) { return w(gl::dayWords(d)); };
                std::wstring big, line;
                Color tone = pal_.ink;
                if (dl.done) {
                    big = L"Done";
                    line = num(dl.words) + L" of " + num(dl.target) + L" words: the book has reached its length.";
                } else if (dl.passed) {
                    big = num(dl.left) + L" to go";
                    line = L"The day to finish by, " + wd(by) + L", has passed. Choose a new one in the details card.";
                    tone = pal_.live;
                } else {
                    big = num(dl.perDay) + L" a day";
                    line = num(dl.left) + L" words to go in " + std::to_wstring(dl.daysLeft) + (dl.daysLeft == 1 ? L" day" : L" days") + L", by " + wd(by) + L".";
                    tone = dl.onTrack ? pal_.ink : pal_.live;
                }
                gfx_.text(big, {m.x, y, cw, 34}, Font::Title, tone, {Align::Left, false});
                y += 40;
                y += gfx_.text(line, {m.x, y, cw, 40}, Font::Body, pal_.ink) + 4;
                if (!dl.done && !dl.passed) {
                    std::wstring pace = L"Lately you've written " + num((std::int64_t)std::lround(dl.recentPerDay)) + L" a day on it (the last 14 days). ";
                    if (dl.onTrack) pace += L"At that pace you're on track" + (dl.projected.empty() ? std::wstring(L".") : L", finishing about " + wd(dl.projected) + L".");
                    else if (dl.projected.empty()) pace += L"Write a little each day and it'll show when you'd finish.";
                    else pace += L"At that pace you'd finish about " + wd(dl.projected) + L", after the day you chose.";
                    y += gfx_.text(pace, {m.x, y, cw, 60}, Font::Small, dl.onTrack ? pal_.inkMuted : pal_.live) + 6;
                }
                // How far along: a bar.
                const float f = std::clamp((float)dl.words / (float)std::max<std::int64_t>(1, dl.target), 0.0f, 1.0f);
                gfx_.fillRounded({m.x, y + 4, cw, 8}, 4, pal_.rule);
                if (f > 0) gfx_.fillRounded({m.x, y + 4, std::max(8.0f, cw * f), 8}, 4, dl.done ? pal_.ink : pal_.ribbon);
                y += 22;
                gfx_.text(num(dl.words) + L" of " + num(dl.target) + L" words", {m.x, y, cw, 18}, Font::Small, pal_.inkMuted, {Align::Left, false});
                y += 36;
            }
        }
        // ---- The year (0.116): every day's words, every book, shaded.
        {
            namespace gl = studio::goals;
            gfx_.text(L"THE LAST YEAR", {m.x, y, cw, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
            y += 24;
            const gl::Heat hm = gl::heat(lib_->wordsWritten({}, dayBefore(today, 380)), today, 53);
            const float label = 34, gap = 3;
            const float cell = std::clamp((cw - label) / hm.weeks - gap, 6.0f, 16.0f);
            const float gx0 = m.x + label, gy0 = y + 18;
            const Color shades[] = {pal_.rule.withAlpha(0.55f), pal_.ribbon.withAlpha(0.3f), pal_.ribbon.withAlpha(0.5f), pal_.ribbon.withAlpha(0.75f), pal_.ribbon};
            static const wchar_t* kDays[] = {L"Mon", L"", L"Wed", L"", L"Fri", L"", L""};
            for (int r = 0; r < 7; ++r)
                if (*kDays[r]) gfx_.text(kDays[r], {m.x, gy0 + r * (cell + gap) - 2, label - 4, cell + 4}, Font::Small, pal_.inkFaint, {Align::Left, false});
            std::string lastMonth;
            for (std::size_t i = 0; i < hm.days.size(); ++i) {
                const auto& d = hm.days[i];
                const int col = (int)(i / 7), row = (int)(i % 7);
                const float cx = gx0 + col * (cell + gap), cy = gy0 + row * (cell + gap);
                if (row == 0 && d.day.substr(5, 2) != lastMonth && d.day.substr(8, 2) <= "07") {   // a month's name over its first week
                    lastMonth = d.day.substr(5, 2);
                    static const wchar_t* kM[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
                    gfx_.text(kM[std::stoi(lastMonth) - 1], {cx, y, 40, 16}, Font::Small, pal_.inkFaint, {Align::Left, false});
                }
                if (d.future) continue;
                const Rect c{cx, cy, cell, cell};
                gfx_.fillRounded(c, 2, shades[d.level]);
                if (d.day == today) gfx_.strokeRounded(c.inset(-1.5f), 3, pal_.ink, 1.2f);
                const std::string hid = "rv:heat:" + d.day;
                addHit(hid, c, [] {}, false);
                tooltip(hid, w(gl::dayWords(d.day)) + L": " + (d.words ? num(d.words) + L" words" : std::wstring(L"nothing written")));
            }
            y = gy0 + 7 * (cell + gap) + 12;
            // Less to more.
            float lx = m.right() - 5 * (cell + gap) - 80;
            gfx_.text(L"Less", {lx - 40, y - 2, 36, 16}, Font::Small, pal_.inkFaint, {Align::Right, false});
            for (int k = 0; k < 5; ++k) gfx_.fillRounded({lx + k * (cell + gap), y, cell, cell}, 2, shades[k]);
            gfx_.text(L"More", {lx + 5 * (cell + gap) + 4, y - 2, 40, 16}, Font::Small, pal_.inkFaint, {Align::Left, false});
            std::wstring facts = std::to_wstring(hm.daysWritten) + (hm.daysWritten == 1 ? L" day" : L" days") + L" written, " + num(hm.total) + L" words";
            if (hm.best > 0) facts += L" · best day " + num(hm.best) + L" (" + w(gl::dayWords(hm.bestDay)) + L")";
            facts += L" · longest run " + std::to_wstring(hm.longestStreak) + (hm.longestStreak == 1 ? L" day" : L" days");
            gfx_.text(facts, {m.x, y - 2, lx - m.x - 50, 36}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
            y += 40;
        }
    }
    rv_.content = y + rv_.scroll - r.y + 40;
    rv_.scroll = std::clamp(rv_.scroll, 0.0f, std::max(0.0f, rv_.content - r.h));
    clearHitClip();
    gfx_.popClip();
}

std::string StudioApp::row_is_new_guard(const Id& nodeId, const Id& snapshotId) const {
    // A chapter new since the snapshot has nothing there to compare with: its own versions instead.
    for (const SnapshotNode& sn : lib_->snapshotNodes(snapshotId)) if (sn.nodeId == nodeId) return "s:" + snapshotId;
    return {};
}

void StudioApp::drawReviewPanel(const Rect& r) {
    if (!panelAsCard_) {   // as a card (0.71), that's its background
        gfx_.fill(r, pal_.paper.mix(pal_.surface, 0.5f));
        gfx_.line(r.x + 0.5f, r.y, r.x + 0.5f, r.bottom(), pal_.rule);
    }
    if (!(focus_ == loadedFocus_)) loadFields();
    gfx_.pushClip(r);
    setHitClip(r);
    const Rect c{r.x + 20, r.y, r.w - 40, 0};
    float y = r.y + 18;
    if (rv_.section == 0) {
        panelHeading(c, y, L"CHANGES", true);
        y += gfx_.text(L"Added words are shaded, removed ones struck through. Restoring keeps today's text as a version.",
                       {c.x, y, c.w, 200}, Font::Small, pal_.inkMuted) + 14;
    } else if (rv_.section == 1) {
        bool any = false;
        for (const Snapshot& s : lib_->snapshotsOf(rv_.book))
            if (s.id == rv_.snapshot) {
                any = true;
                panelHeading(c, y, L"SNAPSHOT", true);
                y = panelField(c, y, L"Name", FName);
                gfx_.text(L"Taken " + when(s.taken), {c.x, y, c.w, 18}, Font::Small, pal_.inkMuted, {Align::Left, false});
                y += 22;
                gfx_.text(num(s.words) + L" words in " + std::to_wstring(s.parts) + L" chapters, scenes and parts", {c.x, y, c.w, 18}, Font::Small,
                          pal_.inkMuted, {Align::Left, false, true});
                y += 34;
                linkText("rv:snap:remove", c.x, y, L"Remove this snapshot", [this, sid = s.id, name = s.name] {
                    const std::wstring msg = L"Remove the snapshot “" + w(name) + L"”? The book itself isn't changed.";
                    if (cjui::messageBox(hwnd(), msg.c_str(), L"Remove snapshot", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
                    focus_ = {};
                    loadedFocus_ = {Focus::None, "-", ""};
                    lib_->removeSnapshot(sid);
                    rv_.snapshot.clear();
                    reviewFocus();
                    invalidate();
                });
                y += 34;
            }
        if (!any) {
            panelHeading(c, y, L"SNAPSHOTS", true);
            y += gfx_.text(L"Select a snapshot to see what has changed since, chapter by chapter.",
                           {c.x, y, c.w, 200}, Font::Small, pal_.inkMuted) + 14;
        }
    } else if (rv_.section == 2) {
        panelHeading(c, y, L"NAMES", true);
        y += gfx_.text(L"Likely misspellings of the bible's names come first, then names the bible doesn't have.",
                       {c.x, y, c.w, 300}, Font::Small, pal_.inkMuted) + 14;
    } else if (rv_.section == 5) {
        panelHeading(c, y, L"QUOTES", true);
        y += helpText("review1466", L"Pasting and typing already make quotes curly. Paste as plain text (Ctrl+Shift+V, or the text's right-click menu) "
                       L"leaves the source's bold and italics behind.", {c.x, y, c.w, 300}) + 14;
    } else if (rv_.section == 11) {
        panelHeading(c, y, L"INNER TEXT", true);
        y += helpText("review11", L"Matches inside dialogue are skipped, following speech across paragraphs. Ones that could be read more than one "
                       L"way (an apostrophe that might close a quote, a few words in italics) are left for you to tick. How each style looks is "
                       L"set in Typesetting › Inner text; how your dialogue is quoted in Settings, or for this book in Typesetting.", {c.x, y, c.w, 300}) + 14;
    } else if (rv_.section == 8) {
        panelHeading(c, y, L"FIND AND REPLACE", true);
        y += helpText("review1470", L"Untick a chapter to leave it as it is. Words are found within text that has the same look: a word half in italics isn't "
                       L"found. Names are safer changed from Names, which also updates the bible.", {c.x, y, c.w, 300}) + 14;
    } else if (rv_.section == 10) {
        panelHeading(c, y, L"EDITOR'S CHANGES", true);
        y += helpText("review1474", L"Struck-through words are what the editor took out; shaded words are what they put in. A change is found again by "
                       L"the words around it, so it still works after other edits nearby; if those words have changed too, it says so and "
                       L"you can reject it and make it by hand. The editor's comments are with the book's other comments.", {c.x, y, c.w, 300}) + 14;
    } else if (rv_.section == 9) {
        panelHeading(c, y, L"CHARTS", true);
        y += helpText("review1480", L"Worked out again whenever the book changes. A viewpoint is set on each chapter or scene in Planning or from its scene break.", {c.x, y, c.w, 300}) + 14;
    } else if (rv_.section == 7) {
        panelHeading(c, y, L"SET-UPS AND PAY-OFFS", true);
        y += helpText("review1484", L"A set-up is something planted early (an object, a skill, a promise) and its pay-off is where it matters. Each is a comment "
                       L"on the words, labelled Set-up or Pays off; delete the comment to take it away. A set-up can have more than one pay-off.", {c.x, y, c.w, 200}) + 14;
    } else if (rv_.section == 6) {
        // The checklist itself (0.116): the book's own, or the suggested one until it's changed.
        panelHeading(c, y, L"YOUR CHECKLIST", true);
        std::vector<studio::goals::Item> items = revisionList(rv_.book);
        y += gfx_.text(L"The same list for every chapter of this book. Click an item to reword it.", {c.x, y, c.w, 60}, Font::Small, pal_.inkMuted) + 10;
        for (std::size_t k = 0; k < items.size(); ++k) {
            const std::string id = "rv:revitem:" + items[k].id;
            const float h = std::max(22.0f, gfx_.measureHeight(std::to_wstring(k + 1) + L". " + w(items[k].text), c.w - 70, Font::Body));
            addHit(id, {c.x, y, c.w - 64, h}, [this, k] {
                auto list = revisionList(rv_.book);
                if (k >= list.size()) return;
                std::wstring v = w(list[k].text);
                if (!cjui::askText(hwnd(), L"Checklist item", L"What to check in each chapter.", v, L"Save") || v.empty()) return;
                list[k].text = narrow(v).substr(0, 300);
                setRevisionList(rv_.book, list);
            });
            gfx_.text(std::to_wstring(k + 1) + L". " + w(items[k].text), {c.x, y, c.w - 70, h + 4}, Font::Body,
                      hovered(id) ? pal_.ribbon : pal_.ink);
            linkText("rv:revdel:" + items[k].id, c.right() - 56, y, L"Remove", [this, k] {
                auto list = revisionList(rv_.book);
                if (k >= list.size()) return;
                list.erase(list.begin() + (long)k);
                setRevisionList(rv_.book, list);
            });
            y += h + 8;
        }
        y += 6;
        button("rv:revadd", {c.x, y, c.w, 32}, L"Add an item…", [this] {
            std::wstring v;
            if (!cjui::askText(hwnd(), L"Add to the checklist", L"Something to check in each chapter.", v, L"Add") || v.empty()) return;
            auto list = revisionList(rv_.book);
            if (list.size() >= 40) return;
            list.push_back({studio::goals::newItemId(list), narrow(v).substr(0, 300)});
            setRevisionList(rv_.book, list);
        });
        y += 44;
        linkText("rv:revreset", c.x, y, L"Use the suggested list again", [this] {
            if (cjui::messageBox(hwnd(), L"Put back the suggested checklist? Ticks for items you keep stay; ticks for items you added are kept too, "
                                         L"in case you add them again.", L"Revision checklist", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
                return;
            lib_->setSetting("revision:list:" + rv_.book, std::string());
            invalidate();
        });
        y += 30;
    } else if (rv_.section == 4) {
        panelHeading(c, y, L"COMMENTS", true);
        y += gfx_.text(L"Select words in Writing and press Ctrl+Alt+M to comment. Comments never reach what you publish.",
                       {c.x, y, c.w, 400}, Font::Small, pal_.inkMuted) + 14;
    } else {
        panelHeading(c, y, L"YOUR GOAL", true);
        y = panelField(c, y, L"Words a day (blank: none)", FTarget);
        y += gfx_.text(L"Counted across every book. A streak is the days in a row you've written anything.",
                       {c.x, y, c.w, 100}, Font::Small, pal_.inkMuted) + 14;
        // This book: its length and the day to finish it by (0.116).
        panelHeading(c, y, L"THIS BOOK", true);
        y = panelField(c, y, L"Its length (words)", FNumber);
        y = panelField(c, y, L"Finish by (a date, e.g. 31 March 2027)", FWhen);
        if (rv_.dateError)
            y += gfx_.text(L"That isn't a date Studio can read. Try 31 March 2027 or 2027-03-31.", {c.x, y, c.w, 40}, Font::Small, pal_.live) + 6;
        y += gfx_.text(L"Blank the date to have no deadline. The length is the same as the book's target in Planning.", {c.x, y, c.w, 60}, Font::Small,
                       pal_.inkMuted) + 14;
    }
    clearHitClip();
    gfx_.popClip();
}

// Review's "Change to": every use of a name in the book, after asking.
void StudioApp::changeNameEverywhere(const std::string& from, const std::string& to) {
    const studio::Book* bk = lib_->book(rv_.book);
    if (!bk || from == to) return;
    const std::wstring ask = L"Change every “" + w(from) + L"” in " + w(bk->title) + L" to “" + w(to) + L"”?\n\n"
                             L"Each chapter's text before the change is kept in its versions (Review › Changes), so it can be put back.";
    if (cjui::messageBox(hwnd(), ask.c_str(), L"Change a name", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    std::vector<Id> changed;
    const int n = review::replaceName(*lib_, rv_.book, from, to, &changed);
    if (std::find(changed.begin(), changed.end(), currentNode_) != changed.end()) sendLoad();   // the open chapter shows it
    rv_.namesDone = false;
    flash(n == 0 ? L"“" + w(from) + L"” wasn't found to change."
                 : L"Changed " + std::to_wstring(n) + (n == 1 ? L" use" : L" uses") + L" in " + std::to_wstring(changed.size()) +
                       (changed.size() == 1 ? L" chapter." : L" chapters."), 6);
    invalidate();
}

}  // namespace nrs
