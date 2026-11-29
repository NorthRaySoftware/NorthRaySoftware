// NorthRay Glyph and Writing Studio (Studio 0.113, Glyph 0.3): each book's own copy of the Glyph sets it uses (kept or
// following Glyph), the usage list Glyph shows under a symbol, Glyph's requests, sets gone from Glyph, the symbol
// chooser (a book's world's sets first, Edit in NorthRay Glyph), inserting symbols in Writing and their short codes.
#include "studio_app.hpp"
#include "studio/glyphlink.hpp"
#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"
#include "cjui/packages.hpp"

#include <algorithm>
#include <cstdio>

namespace nrs {

using namespace studio;
using nlohmann::json;
static std::wstring w(const std::string& s) { return widen(s); }
namespace gl = studio::glyphlink;

std::string StudioApp::bookWorld(const Id& book) const {
    const studio::Book* b = lib_ ? lib_->book(book) : nullptr;
    return b ? b->worldId : std::string();
}

std::vector<gl::Set> StudioApp::glyphSets() const {
    std::vector<gl::Set> out;
    for (const auto& p : symbols_) {
        gl::Set s;
        s.font = p.font;
        s.path = symbolsFolder_ + "\\" + p.font;
        s.name = p.name;
        s.world = p.world;
        for (const auto& g : p.glyphs) if (g.code) s.chars.push_back({g.code, g.name, g.description});
        out.push_back(std::move(s));
    }
    return out;
}

// Brings the books' copies up to date with Glyph (and Glyph's requests), and writes the usage list Glyph reads.
void StudioApp::syncGlyph(const std::vector<gl::Request>& own) {
    glyphTicks_ = 0;
    if (!lib_ || symbolsFolder_.empty()) return;
    std::vector<gl::Request> reqs;
    const auto pending = glyph::pendingRequests(symbolsFolder_);
    for (const auto& [file, r] : pending) if (!r.book.empty()) reqs.push_back({r.book, r.font, r.keep});
    for (const auto& r : own) reqs.push_back(r);
    const gl::SyncResult res = gl::sync(*lib_, glyphSets(), reqs);
    for (const auto& [file, r] : pending) glyph::doneWith(file);
    // The usage list, for Glyph's "Where it's used".
    glyph::Usage u;
    for (const auto& b : res.books) {
        glyph::Usage::Book ub;
        ub.id = b.id;
        ub.title = b.title;
        ub.world = b.world;
        ub.published = b.published;
        for (const auto& [font, code] : b.uses) ub.uses.push_back({font, code});
        ub.kept = b.kept;
        u.books.push_back(std::move(ub));
    }
    for (const auto& w : lib_->worlds()) if (!w.deleted) u.worlds.push_back({w.id, w.name});
    glyph::writeUsage(u, symbolsFolder_);
    // A set gone from Glyph: said once, and the book keeps printing from its own copy.
    for (const auto& [book, set] : res.newlyMissing) {
        if (!glyphMissingSaid_.insert(book + "|" + set).second) continue;
        const studio::Book* b = lib_->book(book);
        flash(L"The symbol set “" + w(set) + L"” is gone from NorthRay Glyph. " + (b ? L"“" + w(b->title) + L"”" : std::wstring(L"The book")) +
                  L" keeps its own copy, so its symbols still show and print.", 8);
    }
    if (res.changed && ws_ == Workspace::Typesetting && !ts_.book.empty()) SetTimer(hwnd(), 4 /* kTypesetTimer */, 400, nullptr);
    if (res.changed) invalidate();
}

// The fonts (as before) and, for short codes, the symbols of the open book's world and every world's.
void StudioApp::sendSymbols() {
    if (!editor_.ready()) return;
    const ManuscriptNode* n = lib_ && !currentNode_.empty() ? lib_->node(currentNode_) : nullptr;
    const std::vector<gl::Set> sets = glyphSets();
    json chars = json::array();
    for (const gl::Set* s : gl::setsFor(sets, n ? bookWorld(n->bookId) : std::string()))
        for (const auto& c : s->chars) {
            const std::string sn = gl::shortName(c.name);
            if (sn.empty()) continue;
            chars.push_back({{"c", glyph::utf8(c.code)}, {"n", sn}, {"name", c.name}, {"set", s->name}});
        }
    editor_.send(json{{"type", "symbols"}, {"fonts", symbolsJson()}, {"chars", chars}}.dump());
}

// The symbol chooser: `world`'s sets first, then every world's, then other worlds' under one heading; each set's last
// item edits one of its symbols in NorthRay Glyph, and there's a way to draw a new one.
std::string StudioApp::pickGlyphSymbol(const std::wstring& title, const std::string& world) {
    (void)title;
    refreshSymbols();
    const std::vector<gl::Set> sets = glyphSets();
    std::vector<cjui::MenuItem> items;
    std::vector<std::uint32_t> codes;                                   // 1.. : a symbol chosen
    std::vector<std::pair<std::string, std::uint32_t>> edits;           // 5000.. : edit one in Glyph
    auto setMenu = [&](const gl::Set& s) {
        std::vector<cjui::MenuItem> sub, edit;
        for (const auto& c : s.chars) {
            codes.push_back(c.code);
            sub.push_back(cjui::MenuItem::item(w(glyph::utf8(c.code)) + L"   " + w(c.name), (UINT)codes.size()));
            edits.push_back({s.font, c.code});
            edit.push_back(cjui::MenuItem::item(w(glyph::utf8(c.code)) + L"   " + w(c.name), 5000 + (UINT)edits.size() - 1));
        }
        edits.push_back({s.font, 0});
        edit.push_back(cjui::MenuItem::sep());
        edit.push_back(cjui::MenuItem::item(L"Draw a new one in this set…", 5000 + (UINT)edits.size() - 1));
        sub.push_back(cjui::MenuItem::sep());
        sub.push_back(cjui::MenuItem::sub(L"Edit in NorthRay Glyph", edit));
        return cjui::MenuItem::sub(w(s.name), sub);
    };
    const auto mine = gl::setsFor(sets, world, false);
    bool worldHeading = false, sharedHeading = false;
    for (const gl::Set* s : mine) {
        if (!world.empty() && s->world == world && !worldHeading) {
            const studio::World* wd = lib_->world(world);
            items.push_back(cjui::MenuItem::heading(wd ? L"This world's: " + w(wd->name) : std::wstring(L"This world's")));
            worldHeading = true;
        }
        if (s->world.empty() && !sharedHeading && worldHeading) { items.push_back(cjui::MenuItem::heading(L"Every world's")); sharedHeading = true; }
        items.push_back(setMenu(*s));
    }
    std::vector<cjui::MenuItem> others;
    for (const gl::Set& s : sets) if (!s.world.empty() && s.world != world) others.push_back(setMenu(s));
    if (!others.empty()) items.push_back(cjui::MenuItem::sub(L"Other worlds' sets", others));
    if (!items.empty()) items.push_back(cjui::MenuItem::sep());
    items.push_back(cjui::MenuItem::item(L"Open NorthRay Glyph to draw a symbol…", 9000));
    POINT pt;
    GetCursorPos(&pt);
    const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
    if (c == 9000) { openInGlyph({}, 0, true); return {}; }
    if (c >= 5000 && c - 5000 < edits.size()) {
        const auto& [font, code] = edits[c - 5000];
        openInGlyph(font, code, code == 0);
        return {};
    }
    if (!c || c > codes.size()) {
        if (sets.empty() && c == 0) flash(L"No symbols yet: draw some in NorthRay Glyph and they appear here as you save.", 6);
        return {};
    }
    return glyph::utf8(codes[c - 1]);
}

// Opens NorthRay Glyph on a symbol (or a new one in a set), with Done to come straight back here once it's saved.
void StudioApp::openInGlyph(const std::string& font, std::uint32_t code, bool newSymbol) {
    const cjui::InstalledInfo inst = cjui::findInstalledApp("glyph", "NorthRayGlyph.exe");
    if (!inst.found || inst.exe.empty()) {
        flash(L"NorthRay Glyph isn't installed. Get it from NorthRay Launcher, then try again.", 7);
        return;
    }
    wchar_t hex[16], back[32];
    swprintf(hex, 16, L"%X", (unsigned)code);
    swprintf(back, 32, L"%llu", (unsigned long long)(UINT_PTR)hwnd());
    std::wstring cmd = L"\"" + inst.exe + L"\"";
    if (!font.empty()) cmd += (newSymbol ? L" --new \"" : L" --edit \"") + w(font) + L"\"" + (newSymbol ? L"" : L" " + std::wstring(hex));
    cmd += L" --back " + std::wstring(back);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    std::wstring line = cmd;
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, inst.dir.c_str(), &si, &pi)) {
        flash(L"NorthRay Glyph couldn't be started.", 6);
        return;
    }
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    flash(font.empty() ? L"Opening NorthRay Glyph." : L"Opening NorthRay Glyph. Choose Done there and you're back here, with the symbol updated.", 6);
}

// Writing: a symbol at the cursor, from the chooser.
void StudioApp::insertGlyphSymbol() {
    const ManuscriptNode* n = lib_ && !currentNode_.empty() ? lib_->node(currentNode_) : nullptr;
    if (!n || !editor_.ready()) return;
    const std::string s = pickGlyphSymbol(L"Insert a symbol", bookWorld(n->bookId));
    if (s.empty()) return;
    editor_.send(json{{"type", "insertText"}, {"text", s}}.dump());
}

}  // namespace nrs
