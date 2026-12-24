// Page targets (0.185): how many typeset pages the book and each chapter fill, beside the target in words, and the
// spine's estimate on Typesetting. The counting is studio/pagetargets.hpp; this sets the book on a worker thread with its
// own Typesetting design a few seconds after changes stop, and draws the spine card.
#include "studio_app.hpp"

#include "cjui/dialog.hpp"

#include <algorithm>
#include <thread>

namespace nrs {

using namespace studio;
namespace pt = studio::pagetargets;
namespace ts = studio::typeset;

const pt::Counts* StudioApp::pageCounts(const Id& book) {
    if (!lib_ || book.empty()) return nullptr;
    if (pc_.book != book) {
        pc_.book = book;
        pc_.seen = -1;
        if (!pc_.busy) startPageCount();   // a book asked about for the first time is counted straight away
    }
    return pc_.countsBook == book && pc_.counts ? pc_.counts.get() : nullptr;
}

int StudioApp::chapterPages(const Id& book, const Id& node) {
    const pt::Counts* c = pageCounts(book);
    return c && c->ok ? pt::pagesOf(*lib_, *c, node) : -1;
}

// Every 2 seconds: count again once nothing has changed for 3 seconds, and not more than every 10 seconds while the
// design stays the same (a long book takes a few seconds to set).
void StudioApp::pageCountTick() {
    if (!lib_ || pc_.book.empty() || pc_.busy) return;
    if (!lib_->book(pc_.book)) { pc_.book.clear(); return; }
    const std::int64_t cc = lib_->changeCount();
    const std::string design = lib_->setting("typeset:" + pc_.book);
    if (pc_.countsBook == pc_.book && cc == pc_.counted && design == pc_.design) return;
    const unsigned long long t = GetTickCount64();
    if (cc != pc_.seen) { pc_.seen = cc; pc_.seenAt = t; return; }
    if (t - pc_.seenAt < 3000) return;
    if (design == pc_.design && t - pc_.startedAt < 10000) return;
    startPageCount();
}

void StudioApp::startPageCount() {
    if (!lib_ || pc_.busy || !lib_->book(pc_.book)) return;
    pc_.busy = true;
    pc_.startedAt = GetTickCount64();
    const Id book = pc_.book;
    const std::int64_t cc = lib_->changeCount();
    const std::string designJson = lib_->setting("typeset:" + book);
    auto source = ts::snapshot(*lib_, book);
    const ts::Design design = ts::designFromJson(designJson);
    const ts::Resources res = typesetResources(book);
    HWND target = hwnd();
    std::thread([this, source = std::move(source), design, res, target, book, cc, designJson] {
        auto counts = std::make_shared<pt::Counts>();
        try {
            *counts = pt::count(ts::typesetBook(source, design, res));
        } catch (...) {
            counts->ok = false;
        }
        auto* fn = new std::function<void()>([this, counts, book, cc, designJson] {
            pc_.busy = false;
            pc_.counts = counts;
            pc_.countsBook = book;
            pc_.counted = cc;
            pc_.design = designJson;
            invalidate();
        });
        if (!target || !PostMessageW(target, WM_APP_CALL, 0, reinterpret_cast<LPARAM>(fn))) delete fn;
    }).detach();
}

// The spine card on Typesetting: the estimate from the pages as set now, the paper and the binding.
float StudioApp::drawSpineCard(const Rect& c, float y) {
    if (!lib_ || !lib_->book(ts_.book)) return y;
    panelHeading(c, y, L"SPINE WIDTH (ESTIMATE)", false);
    const int pages = ts_.result && ts_.result->ok ? (int)ts_.result->pages.size() : -1;
    const pt::SpineSettings s = pt::spineSettings(*lib_, ts_.book);
    if (pages < 0) {
        y += gfx_.text(L"Worked out when the pages are set.", {c.x, y, c.w, 40}, Font::Small, pal_.inkMuted) + 10;
    } else {
        const pt::Spine sp = pt::spine(pages, s);
        gfx_.text(widen(pt::spineText(sp)), {c.x, y, c.w, 30}, Font::Heading, pal_.ink, {Align::Left, false, true, true});
        y += 34;
        std::wstring note = std::to_wstring(sp.pages + sp.pages % 2) + L" pages";
        if (!sp.roomForWords) note += L". Under 6 mm (0.25 in): most printers leave a spine this thin blank.";
        y += gfx_.text(note, {c.x, y, c.w, 60}, Font::Small, pal_.inkMuted) + 10;
    }
    // Binding: two choices, a segmented control.
    {
        const bool hard = s.binding == pt::Binding::Hardback;
        segmented("ts:spinebind", {c.x, y, c.w, 30}, {L"Paperback", L"Hardback"}, hard ? 1 : 0, [this](int i) {
            pt::SpineSettings n = pt::spineSettings(*lib_, ts_.book);
            n.binding = i == 1 ? pt::Binding::Hardback : pt::Binding::Paperback;
            pt::setSpineSettings(*lib_, ts_.book, n);
            invalidate();
        });
        y += 40;
    }
    // Paper: the built-in kinds and your own pages per inch.
    {
        std::wstring cur = L"Your own: " + std::to_wstring((int)pt::ppiOf(s)) + L" pages an inch";
        for (const pt::PaperKind& p : pt::papers()) if (s.paper == p.id) cur = widen(p.name);
        panelChoice("ts:spinepaper", c, y, L"Paper", cur, [this] {
            std::vector<PickItem> items;
            const pt::SpineSettings now = pt::spineSettings(*lib_, ts_.book);
            for (const pt::PaperKind& p : pt::papers()) {
                const std::string id = p.id;
                items.push_back({widen(p.name), L"", now.paper == id, [this, id] {
                    pt::SpineSettings n = pt::spineSettings(*lib_, ts_.book);
                    n.paper = id;
                    pt::setSpineSettings(*lib_, ts_.book, n);
                    invalidate();
                }});
            }
            items.push_back({L"Your own paper (pages per inch)\u2026", L"", now.paper == "own", [this] {
                pt::SpineSettings n = pt::spineSettings(*lib_, ts_.book);
                std::wstring typed = n.ownPpi > 0 ? std::to_wstring((int)n.ownPpi) : L"";
                if (!cjui::askText(hwnd(), L"Your own paper",
                                   L"How many pages make an inch of thickness (PPI), from your printer's paper details. White paper is often about "
                                   L"444, cream about 400.", typed, L"Use it"))
                    return;
                const double v = std::wcstod(typed.c_str(), nullptr);
                if (v < 100 || v > 1500) { flash(L"That doesn't look like pages per inch: printers' paper is usually 200 to 600.", 6); return; }
                n.paper = "own";
                n.ownPpi = v;
                pt::setSpineSettings(*lib_, ts_.book, n);
                invalidate();
            }});
            openPicker(L"Paper", std::move(items));
        });
    }
    y += gfx_.text(L"An estimate from the pages as set now. Your printer's cover template gives the final width, which depends on "
                   L"their paper and binding.",
                   {c.x, y, c.w, 80}, Font::Small, pal_.inkFaint) + 14;
    return y;
}

}  // namespace nrs
