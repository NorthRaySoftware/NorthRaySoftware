// Author profiles (0.190): the Library's Authors page, the profile's panel, and the author chooser on a book.
// The profiles are studio::authors (one list for the library, each with the worlds that author writes).
#include "studio_app.hpp"
#include "studio/authors.hpp"
#include "cjui/dialog.hpp"

#include <algorithm>
#include <map>

namespace nrs {

namespace au = studio::authors;

namespace {
std::wstring w(const std::string& s) { return cjui::widen(s); }
std::wstring plural(size_t n, const wchar_t* one, const wchar_t* many) { return std::to_wstring(n) + L" " + (n == 1 ? one : many); }
std::wstring initials(const std::wstring& name) {
    std::wstring out;
    bool start = true;
    for (wchar_t c : name) {
        if (iswspace(c) || c == L'.' || c == L'-') { start = true; continue; }
        if (start && out.size() < 2) out += (wchar_t)towupper(c);
        start = false;
    }
    return out.empty() ? std::wstring(L"?") : out;
}
}  // namespace

void StudioApp::drawAuthorPhoto(const std::wstring& name, const std::string& blob, const Rect& r) {
    const float rad = std::min(r.w, r.h) / 2;
    if (!blob.empty() && gfx_.drawImageRounded(w(lib_->blobPath(blob)), r, rad)) {
        gfx_.strokeRounded(r, rad, pal_.rule.withAlpha(0.8f), 1);
        return;
    }
    gfx_.fillRounded(r, rad, pal_.ribbon.withAlpha(pal_.dark ? 0.35f : 0.16f));
    const float side = std::min(r.w, r.h);
    gfx_.text(initials(name), r, side >= 60 ? Font::Heading : Font::SmallStrong, pal_.ribbon, {Align::Center, false, false, true});
}

std::wstring StudioApp::bookAuthorLabel(const Id& book) {
    const std::string id = au::profileOf(*lib_, book);
    if (id.empty()) return L"None (typed below)";
    const auto list = au::profiles(*lib_);
    const au::Profile* p = au::find(list, id);
    return p ? w(p->name.empty() ? std::string("Unnamed author") : p->name) : std::wstring(L"None (typed below)");
}

// Under a book's Author profile: whether its About the author page is printed, or how to get one.
float StudioApp::aboutAuthorRow(const std::string& id, const Rect& c, float y, const Id& book) {
    const std::string pid = au::profileOf(*lib_, book);
    if (pid.empty()) return y;
    const auto list = au::profiles(*lib_);
    const au::Profile* p = au::find(list, pid);
    if (!p) return y;
    if (p->bio.empty()) {
        linkText(id + ":go", c.x, y, L"Write their bio on the Authors page for an About the author page", [this, pid] {
            goTo(View::Authors);
            setFocus({Focus::Author, pid, {}});
            cardTab_["library"] = 0;
        });
        return y + 30;
    }
    gfx_.text(L"About the author page at the back", {c.x, y, c.w, 18}, Font::Small, pal_.inkMuted, {Align::Left, false});
    y += 22;
    const bool on = au::aboutPageOn(*lib_, book);
    segmented(id, {c.x, y, std::min(c.w, 220.0f), 28}, {L"Printed", L"Left out"}, on ? 0 : 1, [this, book](int i) {
        au::setAboutPageOn(*lib_, book, i == 0);
        invalidate();
    });
    return y + 40;
}

void StudioApp::newAuthor() {
    commitFields();
    auto list = au::profiles(*lib_);
    au::Profile p;
    p.id = au::newId();
    p.name = "New author";
    if (view_ == View::World && !viewId_.empty()) p.worlds.push_back(viewId_);
    list.push_back(p);
    au::saveProfiles(*lib_, list);
    if (view_ != View::Authors) goTo(View::Authors);
    setFocus({Focus::Author, p.id, {}});
    cardTab_["library"] = 0;
    renameFocused();
}

void StudioApp::authorsFromBooks() {
    commitFields();
    auto list = au::profiles(*lib_);
    const auto made = au::fromBooks(*lib_, list);
    if (made.empty()) {
        const int linked = au::linkBooksByName(*lib_);
        flash(linked ? L"Linked " + std::to_wstring(linked) + (linked == 1 ? L" book" : L" books") + L" to the authors whose names they carry."
                     : std::wstring(L"Every name your books carry already has a profile."), 6);
        invalidate();
        return;
    }
    const auto before = list;
    list.insert(list.end(), made.begin(), made.end());
    au::saveProfiles(*lib_, list);
    const int linked = au::linkBooksByName(*lib_);
    flashUndo(L"Made " + std::to_wstring(made.size()) + (made.size() == 1 ? L" author profile" : L" author profiles") + L" from your books' names, and linked " +
                  std::to_wstring(linked) + (linked == 1 ? L" book." : L" books."),
              [this, before] {
                  // Back as it was: the profiles, and the books they were just given.
                  const auto now = au::profiles(*lib_);
                  for (const studio::Book* b : lib_->liveBooks())
                      if (const std::string id = au::profileOf(*lib_, b->id); !id.empty() && !au::find(before, id)) au::setProfile(*lib_, b->id, "");
                  au::saveProfiles(*lib_, before);
                  (void)now;
                  invalidate();
              });
    invalidate();
}

void StudioApp::deleteAuthor(const std::string& id) {
    commitFields();
    const auto before = au::profiles(*lib_);
    const au::Profile* p = au::find(before, id);
    if (!p) return;
    std::vector<Id> books;
    for (const studio::Book* b : lib_->liveBooks()) if (au::profileOf(*lib_, b->id) == id) books.push_back(b->id);
    auto list = before;
    list.erase(std::remove_if(list.begin(), list.end(), [&](const au::Profile& x) { return x.id == id; }), list.end());
    for (const Id& b : books) au::setProfile(*lib_, b, "");   // they keep the names they carry, typed
    au::saveProfiles(*lib_, list);
    if (focus_.kind == Focus::Author && focus_.id == id) setFocus({});
    flashUndo(L"Removed the author " + w(p->name) + (books.empty() ? L"." : L"; their " + std::to_wstring(books.size()) + (books.size() == 1 ? L" book keeps" : L" books keep") + L" the name."),
              [this, before, books, id] {
                  au::saveProfiles(*lib_, before);
                  for (const Id& b : books) au::setProfile(*lib_, b, id);
                  invalidate();
              });
    invalidate();
}

void StudioApp::chooseBookAuthor(const Id& book) {
    const studio::Book* b = lib_->book(book);
    if (!b) return;
    commitFields();
    const auto list = au::profiles(*lib_);
    size_t here = 0;
    const auto order = au::forBook(list, b->worldId, &here);
    const std::string cur = au::profileOf(*lib_, book);
    const studio::World* wd = b->worldId.empty() ? nullptr : lib_->world(b->worldId);
    std::vector<PickItem> items;
    {
        PickItem none;
        none.label = L"None";
        none.detail = L"Type the names on the book";
        none.mark = L"\u2014";
        none.current = cur.empty();
        none.act = [this, book] { au::setProfile(*lib_, book, ""); loadFields(); invalidate(); };
        items.push_back(std::move(none));
    }
    for (size_t i = 0; i < order.size(); ++i) {
        const au::Profile& p = *order[i];
        PickItem it;
        it.label = w(p.name.empty() ? std::string("Unnamed author") : p.name);
        it.detail = i < here ? (wd ? L"Writes " + w(wd->name) : std::wstring()) : std::wstring(L"Other authors");
        if (!p.legalName.empty() && p.legalName != p.name) it.detail = (it.detail.empty() ? L"" : it.detail + L" \u00B7 ") + w(p.legalName);
        it.photo = p.photoBlob.empty() ? std::string("-") : p.photoBlob;
        it.current = p.id == cur;
        it.act = [this, book, id = p.id] {
            au::setProfile(*lib_, book, id);
            loadFields();
            invalidate();
        };
        items.push_back(std::move(it));
    }
    openPicker(wd ? L"Who wrote this book? (" + w(wd->name) + L"'s authors first)" : std::wstring(L"Who wrote this book?"), std::move(items),
               L"New author", [this, book](const std::wstring& typed) {
                   auto list = au::profiles(*lib_);
                   au::Profile p;
                   p.id = au::newId();
                   p.name = cjui::narrow(typed);
                   if (p.name.empty()) p.name = "New author";
                   if (const studio::Book* bk = lib_->book(book); bk && !bk->worldId.empty()) p.worlds.push_back(bk->worldId);
                   list.push_back(p);
                   au::saveProfiles(*lib_, list);
                   au::setProfile(*lib_, book, p.id);
                   loadFields();
                   invalidate();
               });
}

float StudioApp::pageAuthors(const Rect& r) {
    float y = r.y;
    const auto list = au::profiles(*lib_);
    y += pageHeader(r, L"AUTHOR LIBRARY", L"Authors",
                    list.empty() ? L"The names your books are written under: your own, and any pen names. Each has a bio and photo for "
                                   L"About the author, and the worlds that author writes."
                                 : plural(list.size(), L"author", L"authors") + L". Each book chooses one in its settings; change an author here "
                                   L"and every book of theirs changes too.");
    {
        float bx = r.x, bw = 0;
        smallButton("au:new", bx, y, L"New author", [this] { newAuthor(); }, &bw);
        bx += bw + 8;
        smallButton("au:frombooks", bx, y, L"Make authors from my books' names", [this] { authorsFromBooks(); }, &bw);
        y += 48;
    }
    if (list.empty()) {
        y += gfx_.text(L"Start with Make authors from my books' names: a profile for each name your books already carry (a pen name keeps "
                       L"its writer's own name with it), set to the worlds those books are in.",
                       {r.x, y, std::min(r.w, 640.0f), 60}, Font::Body, pal_.inkMuted);
        return y - r.y;
    }
    // A card for each: photo, name, own name, worlds, books.
    std::map<std::string, int> books;
    for (const studio::Book* b : lib_->liveBooks()) if (const std::string id = au::profileOf(*lib_, b->id); !id.empty()) ++books[id];
    const float cw = 300, gap = 18, ch = 132;
    const int perRow = std::max(1, (int)((r.w + gap) / (cw + gap)));
    for (size_t i = 0; i < list.size(); ++i) {
        const au::Profile& p = list[i];
        const Rect c{r.x + (i % perRow) * (cw + gap), y + (i / perRow) * (ch + gap), cw, ch};
        const std::string id = "au:" + p.id;
        const bool sel = focus_.kind == Focus::Author && focus_.id == p.id;
        addHit(id, c, [this, pid = p.id] { setFocus({Focus::Author, pid, {}}); cardTab_["library"] = 0; });
        const float hv = hoverAmount(id);
        card(c, 10, 0.4f + 0.6f * hv);
        if (sel) gfx_.strokeRounded(c.inset(-2), 11, pal_.ribbon, 2);
        drawAuthorPhoto(w(p.name), p.photoBlob, {c.x + 16, c.y + 16, 64, 64});
        const float tx = c.x + 94, tw = c.w - 110;
        gfx_.text(w(p.name.empty() ? std::string("Unnamed author") : p.name), {tx, c.y + 16, tw, 24}, Font::BodyStrong, pal_.ink, {Align::Left, false, true, true});
        float ty = c.y + 42;
        if (!p.legalName.empty() && p.legalName != p.name) {
            gfx_.text(L"Pen name of " + w(p.legalName), {tx, ty, tw, 18}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
            ty += 20;
        }
        std::wstring worlds;
        for (const Id& wid : p.worlds) if (const studio::World* wd = lib_->world(wid)) worlds += (worlds.empty() ? L"" : L", ") + w(wd->name);
        gfx_.text(worlds.empty() ? std::wstring(L"No worlds set") : L"Writes " + worlds, {tx, ty, tw, 18}, Font::Small, worlds.empty() ? pal_.inkFaint : pal_.ribbon,
                  {Align::Left, false, true, true});
        ty += 20;
        const int n = books.count(p.id) ? books[p.id] : 0;
        gfx_.text(n ? plural(n, L"book", L"books") : std::wstring(L"No books yet"), {tx, ty, tw, 18}, Font::Small, pal_.inkFaint, {Align::Left, false, true, true});
        if (!p.bio.empty())
            gfx_.text(w(p.bio), {c.x + 16, c.y + 92, c.w - 32, 34}, Font::Small, pal_.inkMuted, {Align::Left, true, false, true});
        accessible(id, w(p.name) + (worlds.empty() ? L"" : L", writes " + worlds) + L", " + (n ? plural(n, L"book", L"books") : std::wstring(L"no books")),
                   cjui::AccRole::ListItem, sel);
        if (focused(id)) focusRing(c);
    }
    const size_t rows = (list.size() + perRow - 1) / perRow;
    y += rows * (ch + gap) + 8;
    return y - r.y;
}

void StudioApp::drawAuthorPanel(const Rect& c, float& y) {
    const auto list = au::profiles(*lib_);
    const au::Profile* p = au::find(list, focus_.id);
    if (!p) return;
    panelHeading(c, y, L"AUTHOR", true);
    y = panelField(c, y, L"Name on the book (a pen name, or your own)", FName);
    y = panelField(c, y, L"Your own name, if that's a pen name", FAuthor);
    y = panelImage(c, y, L"Photo", p->photoBlob, [this] { chooseImage(Focus::Author, focus_.id, 0); }, [this] {
        auto l = au::profiles(*lib_);
        for (auto& x : l) if (x.id == focus_.id) x.photoBlob.clear();
        au::saveProfiles(*lib_, l);
    }, false);
    y = panelField(c, y, L"About the author", FSynopsis, 140);
    y = panelField(c, y, L"Website", FSubtitle);
    panelHeading(c, y, L"WORLDS THEY WRITE", false);
    const auto worlds = lib_->liveWorlds();
    if (worlds.empty())
        y += gfx_.text(L"No worlds yet.", {c.x, y, c.w, 20}, Font::Small, pal_.inkFaint) + 8;
    float lx = c.x;
    for (const studio::World* wd : worlds) {
        const std::wstring nm = w(wd->name);
        const bool on = std::find(p->worlds.begin(), p->worlds.end(), wd->id) != p->worlds.end();
        const float bw = std::min(c.w, gfx_.measureWidth(nm, Font::Small) + (on ? 40.0f : 28.0f));
        if (lx + bw > c.right() && lx > c.x) { lx = c.x; y += 36; }
        const Rect chip{lx, y, bw, 30};
        const std::string id = "au:world:" + wd->id;
        addHit(id, chip, [this, wid = wd->id] {
            commitFields();
            auto l = au::profiles(*lib_);
            for (auto& x : l)
                if (x.id == focus_.id) {
                    auto at = std::find(x.worlds.begin(), x.worlds.end(), wid);
                    if (at == x.worlds.end()) x.worlds.push_back(wid); else x.worlds.erase(at);
                }
            au::saveProfiles(*lib_, l);
            invalidate();
        });
        accessible(id, nm, cjui::AccRole::CheckBox, on);
        const float hv = hoverAmount(id);
        gfx_.fillRounded(chip, 15, on ? pal_.ribbon : pal_.surface.mix(pal_.sunken, 0.4f * hv));
        gfx_.strokeRounded(chip, 15, on ? pal_.ribbon : pal_.rule.mix(pal_.ribbon, hv));
        gfx_.text(nm, chip, Font::Small, on ? pal_.paper : pal_.ink, {Align::Center, false, true, true});
        if (focused(id)) focusRing(chip);
        lx += bw + 8;
    }
    y += 40;
    y += helpText("au:worldshelp", L"A book in one of these worlds lists this author first when you choose who wrote it, and a new book in a world "
                                   L"only this author writes is theirs from the start.", {c.x, y, c.w, 60}) + 10;
    panelHeading(c, y, L"BOOKS", false);
    int n = 0;
    for (const studio::Book* b : lib_->liveBooks()) {
        if (au::profileOf(*lib_, b->id) != p->id) continue;
        linkText("au:book:" + b->id, c.x, y, w(b->title), [this, bid = b->id] { goTo(View::Book, bid); });
        y += 24;
        ++n;
    }
    if (!n) y += gfx_.text(L"No books use this author yet. Choose them in a book's settings, under Author profile.", {c.x, y, c.w, 40}, Font::Small, pal_.inkFaint) + 8;
    y += 12;
    float bw = 0;
    smallButton("au:delete", c.x, y, L"Remove this author", [this, id = p->id] { deleteAuthor(id); }, &bw);
    y += 44;
}

}  // namespace nrs
