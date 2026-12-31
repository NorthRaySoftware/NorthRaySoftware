// Several books as one PDF (0.189): the window to choose them (with the card picker), put them in order and export.
// Each book is typeset in its own Typesetting design on a background thread, then all go into one PDF
// (typeset::writePdfOf), each page at its own book's size, with a bookmark for each book.
#include "studio_app.hpp"
#include "cjui/dialog.hpp"

#include <thread>

namespace nrs {

namespace ts = studio::typeset;

namespace {
std::wstring w(const std::string& s) { return cjui::widen(s); }
std::string narrowed(const std::wstring& s) { return cjui::narrow(s); }
}  // namespace

void StudioApp::openCombinedPdf(std::vector<Id> books) {
    if (!lib_) return;
    commitFields();
    books.erase(std::remove_if(books.begin(), books.end(), [&](const Id& b) { const studio::Book* x = lib_->book(b); return !x || x->deleted; }),
                books.end());
    cp_.open = true;
    cp_.books = std::move(books);
    cp_.status.clear();
    if (cp_.books.empty()) addCombinedBooks();   // straight to choosing
    invalidate();
}

void StudioApp::addCombinedBooks() {
    std::vector<PickItem> items;
    for (const studio::Book* b : lib_->liveBooks()) {
        PickItem it;
        it.label = w(b->title);
        const std::wstring series = seriesLine(*b);
        it.detail = series;
        it.book = b->id;
        it.current = std::find(cp_.books.begin(), cp_.books.end(), b->id) != cp_.books.end();
        it.act = [this, id = b->id] {
            auto at = std::find(cp_.books.begin(), cp_.books.end(), id);
            if (at == cp_.books.end()) cp_.books.push_back(id);
            else cp_.books.erase(at);
            invalidate();
        };
        items.push_back(std::move(it));
    }
    openPickerSeveral(L"Books for the PDF: tick them in the order you want", std::move(items), [this] { invalidate(); });
}

void StudioApp::drawCombinedPdf() {
    if (!cp_.open) return;
    const float a = anim("cpdf#open", 1.0f, 22.0f);
    const Rect all{0, 0, frameW_, frameH_};
    gfx_.fill(all, pal_.ink.withAlpha(0.28f * a));
    addHit("cpdf:back", all, [this] { if (!cp_.busy) { cp_.open = false; invalidate(); } }, false);
    const float cw = std::min(680.0f, std::max(300.0f, frameW_ - 40));
    const float x = (frameW_ - cw) / 2, top = std::max(24.0f, std::min(80.0f, frameH_ * 0.07f));
    const float rowH = 64;
    const float listMax = std::max(rowH, frameH_ - top - 230);
    const float listH = cp_.books.empty() ? 60.0f : std::min(listMax, cp_.books.size() * (rowH + 6));
    const Rect card{x, top - 8 * (1 - a), cw, 110 + listH + 96};
    addHit("cpdf:card", card, [] {}, false);
    softShadow(card, 14, a);
    gfx_.fillRounded(card, 14, pal_.surface);
    gfx_.strokeRounded(card, 14, pal_.rule);
    gfx_.text(L"Books as one PDF", {card.x + 20, card.y + 14, card.w - 40, 28}, Font::Heading, pal_.ink, {Align::Left, false, true, true});
    gfx_.text(L"Each book is set in its own Typesetting design, one after another in this order, with a bookmark for each.",
              {card.x + 20, card.y + 46, card.w - 40, 40}, Font::Small, pal_.inkMuted, {Align::Left, true, false, true});
    float y = card.y + 92;
    const Rect listR{card.x + 12, y, card.w - 24, listH};
    if (cp_.books.empty())
        gfx_.text(L"No books yet. Add some to start.", {listR.x + 8, y + 18, listR.w - 16, 24}, Font::Body, pal_.inkMuted, {Align::Left, false, true});
    gfx_.pushClip(listR);
    for (size_t i = 0; i < cp_.books.size(); ++i) {
        const studio::Book* b = lib_->book(cp_.books[i]);
        if (!b) continue;
        const Rect r{listR.x, y + i * (rowH + 6), listR.w, rowH};
        if (r.y > listR.bottom()) break;
        gfx_.fillRounded(r, 8, pal_.sunken.withAlpha(0.6f));
        gfx_.text(std::to_wstring(i + 1), {r.x + 8, r.y, 22, r.h}, Font::BodyStrong, pal_.inkFaint, {Align::Center, false, false, true});
        drawCover({r.x + 34, r.y + 6, 34, r.h - 12}, *b);
        const float tx = r.x + 78;
        const float btnW = 290;
        gfx_.text(w(b->title), {tx, r.y + 10, r.w - (tx - r.x) - btnW, 22}, Font::BodyStrong, pal_.ink, {Align::Left, false, true, true});
        gfx_.text(seriesLine(*b), {tx, r.y + 34, r.w - (tx - r.x) - btnW, 18}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
        const std::string n = std::to_string(i);
        if (!cp_.busy) {   // right to left: Remove, Move down, Move up, each where it always is
            const float rmW = 84, downW = 102, upW = 90;
            const float yb = r.y + 18;
            linkButton("cpdf:rm:" + n, r.right() - rmW, yb, L"Remove", [this, i] { cp_.books.erase(cp_.books.begin() + (long)i); invalidate(); });
            accessible("cpdf:rm:" + n, L"Remove " + w(b->title));
            if (i + 1 < cp_.books.size()) {
                linkButton("cpdf:down:" + n, r.right() - rmW - downW, yb, L"Move down", [this, i] { std::swap(cp_.books[i], cp_.books[i + 1]); invalidate(); });
                accessible("cpdf:down:" + n, L"Move " + w(b->title) + L" down");
            }
            if (i > 0) {
                linkButton("cpdf:up:" + n, r.right() - rmW - downW - upW, yb, L"Move up", [this, i] { std::swap(cp_.books[i], cp_.books[i - 1]); invalidate(); });
                accessible("cpdf:up:" + n, L"Move " + w(b->title) + L" up");
            }
        }
    }
    gfx_.popClip();
    y = listR.bottom() + 14;
    float bx = card.x + 20, bw = 0;
    if (!cp_.busy) {
        smallButton("cpdf:add", bx, y, L"+ Add books…", [this] { addCombinedBooks(); }, &bw);
        bx += bw + 10;
        if (!cp_.books.empty()) button("cpdf:export", {card.right() - 20 - 140 - 96, y - 2, 140, 34}, L"Export PDF…", [this] { exportCombinedPdf(); }, true);
        else disabledButton({card.right() - 20 - 140 - 96, y - 2, 140, 34}, L"Export PDF…");
        button("cpdf:close", {card.right() - 20 - 86, y - 2, 86, 34}, L"Close", [this] { cp_.open = false; invalidate(); });
    }
    if (!cp_.status.empty())
        gfx_.text(cp_.status, {card.x + 20, y + 42, card.w - 40, 40}, Font::Small, cp_.busy ? pal_.ribbon : pal_.inkMuted, {Align::Left, true, false, true});
}

void StudioApp::exportCombinedPdf() {
    if (cp_.books.empty() || cp_.busy || !lib_) return;
    commitFields();
    // Its name: the series when they're all one series, else the first book's title and how many more.
    std::wstring title;
    {
        Id series;
        bool same = true;
        for (const Id& id : cp_.books) {
            Id s;
            const auto of = lib_->seriesOfBook(id);
            if (!of.empty()) s = of.front()->id;
            if (series.empty() && same) series = s;
            if (s.empty() || s != series) same = false;
        }
        if (same && !series.empty())
            if (const studio::Series* s = lib_->seriesById(series)) title = w(s->name);
        if (title.empty()) {
            const studio::Book* first = lib_->book(cp_.books.front());
            title = (first ? w(first->title) : std::wstring(L"Books")) +
                    (cp_.books.size() > 1 ? L" and " + std::to_wstring(cp_.books.size() - 1) + L" more" : L"");
        }
    }
    const std::wstring path = askSavePath(L"PDF", L"*.pdf", L"pdf", title, L"Export the books as one PDF");
    if (path.empty()) return;
    struct Job { ts::Source source; ts::Design design; ts::Resources res; };
    auto jobs = std::make_shared<std::vector<Job>>();
    for (const Id& id : cp_.books) {
        if (!lib_->book(id)) continue;
        jobs->push_back({ts::snapshot(*lib_, id), ts::designFromJson(lib_->setting("typeset:" + id)), typesetResources(id)});
    }
    cp_.busy = true;
    cp_.status = L"Setting " + std::to_wstring(jobs->size()) + (jobs->size() == 1 ? L" book" : L" books") + L"… a long book takes a little while.";
    announce(cp_.status);
    invalidate();
    HWND target = hwnd();
    const std::string out = narrowed(path), docTitle = narrowed(title);
    std::thread([this, jobs, target, out, docTitle, path] {
        std::vector<ts::Book> books;
        auto skipped = std::make_shared<std::vector<std::string>>();
        std::string err;
        bool ok = true;
        size_t pages = 0;
        try {
            for (const Job& j : *jobs) {
                if (j.source.sections.empty()) { skipped->push_back(j.source.title); continue; }   // no chapters yet: left out, and said
                books.push_back(ts::typesetBook(j.source, j.design, j.res));
                if (!books.back().ok) { ok = false; err = books.back().title + ": " + books.back().error; break; }
                pages += books.back().pages.size();
            }
            if (ok && books.empty()) { ok = false; err = "None of these books has a chapter yet."; }
            if (ok) {
                std::vector<const ts::Book*> ptrs;
                for (const ts::Book& b : books) ptrs.push_back(&b);
                ok = ts::writePdfOf(ptrs, docTitle, books.empty() ? std::string() : books.front().author, out, err);
            }
        } catch (const std::exception& e) {
            ok = false;
            err = std::string("Typesetting stopped: ") + e.what();
        }
        const size_t count = books.size();
        auto* fn = new std::function<void()>([this, ok, err, pages, count, path, skipped] {
            cp_.busy = false;
            const std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
            if (ok) {
                cp_.status = L"Exported " + std::to_wstring(count) + (count == 1 ? L" book" : L" books") + L" (" + std::to_wstring(pages) + L" pages) to " + name + L".";
                if (!skipped->empty()) {
                    std::wstring list;
                    for (const auto& t : *skipped) list += (list.empty() ? L"" : L", ") + w(t);
                    cp_.status += L" Left out, with no chapters yet: " + list + L".";
                }
                flash(cp_.status, 8);
            } else {
                cp_.status = L"The PDF couldn't be written.";
                cjui::messageBox(hwnd(), w("The PDF couldn't be written.\n\n" + err).c_str(), L"Books as one PDF", MB_OK | MB_ICONWARNING);
            }
            invalidate();
        });
        if (!target || !PostMessageW(target, WM_APP_CALL, 0, reinterpret_cast<LPARAM>(fn))) delete fn;
    }).detach();
}

}  // namespace nrs
