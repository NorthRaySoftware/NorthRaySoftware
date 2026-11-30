#include "glyph_window.hpp"

#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"
#include "cjui/northray.hpp"
#include "resource.h"
#include "version.hpp"

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cstdlib>
#include <cwctype>
#include <functional>
#include <set>
#include <cstring>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace nrg {

namespace nr = cjui::northray;
using cjui::Align;
using cjui::Color;
using cjui::Font;
using cjui::Rect;

namespace {
constexpr UINT_PTR kSaveTimer = 1, kCheckTimer = 2, kUsageTimer = 3;
constexpr float kTopH = 56, kSideW = 248, kDetailsW = 310;
const wchar_t* kClassName = L"NorthRayGlyph";

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring codeText(std::uint32_t c) {
    wchar_t b[16];
    swprintf(b, 16, L"U+%04X", (unsigned)c);
    return b;
}
// The shared symbols folder: %LOCALAPPDATA%\NorthRay\Symbols (the same path Writing Studio and Capture read).
std::string symbolsFolder() {
    PWSTR p = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) dir = std::wstring(p) + L"\\NorthRay\\Symbols";
    if (p) CoTaskMemFree(p);
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    return narrow(dir);
}
bool fileDialog(HWND owner, bool save, const wchar_t* title, const COMDLG_FILTERSPEC* types, UINT n, const wchar_t* ext,
                const std::wstring& name, std::wstring& out) {
    IFileDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                save ? __uuidof(IFileSaveDialog) : __uuidof(IFileOpenDialog), reinterpret_cast<void**>(&dlg))))
        return false;
    dlg->SetFileTypes(n, types);
    dlg->SetTitle(title);
    if (ext) dlg->SetDefaultExtension(ext);
    if (save && !name.empty()) dlg->SetFileName(name.c_str());
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | (save ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST));
    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        PWSTR p = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
            out = p;
            ok = true;
            CoTaskMemFree(p);
        }
        if (item) item->Release();
    }
    dlg->Release();
    return ok;
}
bool writeAll(const std::wstring& path, const std::string& data) {
    std::ofstream out(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(data.data(), (std::streamsize)data.size());
    return (bool)out;
}
}  // namespace

bool GlyphWindow::create(HINSTANCE inst, int show, const std::wstring& args) {
    cjui::WindowSpec spec;
    spec.instance = inst;
    spec.className = kClassName;
    spec.title = L"NorthRay Glyph";
    spec.iconId = IDI_APP;
    spec.width = 1320;
    spec.height = 840;
    spec.minWidth = 960;
    spec.minHeight = 600;
    spec.show = show;
    spec.customFrame = true;
    spec.captionHeight = kTopH;
    setCalmControls(true);
    applyTheme();
    if (!createWindow(spec)) return false;
    folder_ = symbolsFolder();
    loadSettings();
    loadSets();
    loadUsage(true);
    SetTimer(hwnd(), kUsageTimer, 3000, nullptr);   // Writing Studio's usage list, read again when it changes
    // Shown (0.3.1): cjui's createWindow leaves that to the app, as every other NorthRay app does. Glyph 0.1 to 0.3 never
    // did, so it ran with no window.
    ShowWindow(hwnd(), show);
    UpdateWindow(hwnd());
    if (!args.empty()) openFromCommand(args);
    return true;
}

// ------------------------------------------------------------------ Writing Studio (0.3)

// What Writing Studio asked for: --edit "<font>" <code in hex>, --new "<font>", --back <its window>.
void GlyphWindow::openFromCommand(const std::wstring& args) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW((L"x " + args).c_str(), &argc);
    if (!argv) return;
    std::string font;
    std::uint32_t code = 0;
    bool makeNew = false;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if ((a == L"--edit" || a == L"--new") && i + 1 < argc) {
            makeNew = a == L"--new";
            font = narrow(argv[++i]);
            if (!makeNew && i + 1 < argc && argv[i + 1][0] != L'-') code = (std::uint32_t)wcstoul(argv[++i], nullptr, 16);
        } else if (a == L"--back" && i + 1 < argc) {
            back_ = (HWND)(UINT_PTR)_wcstoui64(argv[++i], nullptr, 10);
            if (!IsWindow(back_)) back_ = nullptr;
        }
    }
    LocalFree(argv);
    if (font.empty()) { if (back_) invalidate(); return; }
    for (size_t si = 0; si < sets_.size(); ++si) {
        if (glyph::fontFileOf(sets_[si]) != font) continue;
        if (makeNew) {
            selectSymbol((int)si, sets_[si].glyphs.empty() ? -1 : 0);
            newSymbol(glyph::Kind::Any);
        } else {
            int at = -1;
            for (size_t i = 0; i < sets_[si].glyphs.size(); ++i) if (sets_[si].glyphs[i].code == code) at = (int)i;
            selectSymbol((int)si, at >= 0 ? at : (sets_[si].glyphs.empty() ? -1 : 0));
            if (at < 0) flash(L"That symbol isn't in the set any more.", 5);
        }
        search_.clear();
        invalidate();
        return;
    }
    flash(L"That set isn't in NorthRay Glyph any more.", 5);
}

void GlyphWindow::loadUsage(bool force) {
    std::error_code ec;
    const auto p = std::filesystem::path(widen(folder_)) / L"usage.json";
    const auto t = std::filesystem::last_write_time(p, ec);
    const std::string st = ec ? std::string() : std::to_string((long long)t.time_since_epoch().count());
    if (!force && st == usageStamp_) return;
    usageStamp_ = st;
    usage_ = glyph::readUsage(folder_);
    invalidate();
}

void GlyphWindow::saveNow() {
    KillTimer(hwnd(), kSaveTimer);
    onTimer(kSaveTimer);
}

// After a change: when it's to a symbol books use, and it hasn't been asked about yet this session, the change waits
// (saved as a drawing, not yet as the font Writing Studio reads) until it's said which books keep the old one.
void GlyphWindow::maybeHold() {
    const glyph::Set* s = set();
    const glyph::Glyph* g = current();
    if (!s || !g || held_.active) return;
    const std::string font = glyph::fontFileOf(*s);
    const std::string key = font + "|" + std::to_string(g->code);
    if (asked_.count(key)) return;
    const auto books = glyph::booksUsing(usage_, font, g->code);
    if (books.empty()) return;
    asked_.insert(key);
    held_ = {};
    held_.font = font;
    held_.setName = s->name;
    held_.glyphName = g->name;
    held_.code = g->code;
    for (const auto* b : books)
        if (!b->keeps(font)) held_.books.push_back({b->id, b->title, b->published, b->published});   // published come ticked
    if (held_.books.empty()) return;   // every one already keeps its own copy
    held_.active = true;
}

void GlyphWindow::finishHeld() {
    if (!held_.active) return;
    std::vector<glyph::Request> rs;
    for (const auto& b : held_.books) if (b.keep) rs.push_back({b.id, held_.font, true});
    std::string err;
    // The requests first: Writing Studio acts on them before it sees the new font, so the books kept keep the old one.
    if (!glyph::sendRequests(rs, folder_, &err)) { flash(widen(err), 6); return; }
    for (const auto& b : held_.books)
        if (b.keep)
            for (auto& ub : usage_.books)
                if (ub.id == b.id && !ub.keeps(held_.font)) ub.kept.push_back(held_.font);
    const size_t kept = rs.size(), total = held_.books.size();
    held_ = {};
    saveNow();
    flash(kept == 0 ? L"Saved: every book using it has the change." : kept == total ? L"Saved. The books keep the old version." :
          L"Saved. " + std::to_wstring(kept) + L" of " + std::to_wstring(total) + L" books keep the old version.", 6);
}

void GlyphWindow::done() {
    if (held_.active) finishHeld();
    saveNow();
    if (back_ && IsWindow(back_)) {
        if (IsIconic(back_)) ShowWindow(back_, SW_RESTORE);
        SetForegroundWindow(back_);
    }
    back_ = nullptr;
    invalidate();
}

void GlyphWindow::onDestroy() {
    // Closing with a change waiting: the books ticked keep the old version (published ones, unless changed), as asked.
    if (held_.active) finishHeld();
    else if (status_ == L"Saving…") saveNow();
}

void GlyphWindow::chooseWorld() {
    glyph::Set* s = set();
    if (!s) return;
    std::vector<cjui::MenuItem> items{cjui::MenuItem::heading(L"This set belongs to"), cjui::MenuItem::item(L"Every world (the shared library)", 1, {}, true, s->world.empty())};
    for (size_t i = 0; i < usage_.worlds.size(); ++i)
        items.push_back(cjui::MenuItem::item(widen(usage_.worlds[i].name), 10 + (UINT)i, {}, true, usage_.worlds[i].id == s->world));
    if (usage_.worlds.empty()) items.push_back(cjui::MenuItem::item(L"(Open Writing Studio once to list your worlds)", 2, {}, false));
    POINT pt;
    GetCursorPos(&pt);
    const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
    if (c == 1) { remember(); s->world.clear(); s->worldName.clear(); changed(); }
    else if (c >= 10 && c - 10 < usage_.worlds.size()) { remember(); s->world = usage_.worlds[c - 10].id; s->worldName = usage_.worlds[c - 10].name; changed(); }
}

void GlyphWindow::applyTheme() { applyPalette(nr::palette(cjui::systemPrefersDark())); }
void GlyphWindow::onSystemThemeChanged() { applyTheme(); invalidate(); }

// ------------------------------------------------------------------ settings (the print check's thinnest line)

std::wstring GlyphWindow::settingsPath() const {
    PWSTR p = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) dir = std::wstring(p) + L"\\NorthRay\\Glyph";
    if (p) CoTaskMemFree(p);
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    return dir + L"\\settings.txt";
}

void GlyphWindow::loadSettings() {
    std::ifstream in{std::filesystem::path(settingsPath())};
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("minLine=", 0) == 0) minLine_ = std::clamp(std::atof(line.c_str() + 8), 0.05, 2.0);
        else if (line.rfind("lineWidth=", 0) == 0) lineWidth_ = std::clamp(std::atof(line.c_str() + 10), 2.0, 400.0);
    }
}

void GlyphWindow::saveSettings() {
    std::ofstream out{std::filesystem::path(settingsPath()), std::ios::trunc};
    out << "minLine=" << minLine_ << "\nlineWidth=" << lineWidth_ << "\n";
}

// ------------------------------------------------------------------ the library

void GlyphWindow::loadSets() {
    sets_.clear();
    savedNames_.clear();
    for (const glyph::Published& p : glyph::catalogue(folder_)) {
        std::ifstream in(std::filesystem::path(widen(folder_ + "\\" + p.source)), std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        if (auto s = glyph::fromJson(ss.str())) { sets_.push_back(*s); savedNames_.push_back(s->name); }
    }
    if (sets_.empty()) {   // a first set to start drawing in, with one symbol
        glyph::Set s;
        s.name = "My symbols";
        glyph::Glyph g;
        g.name = "Star";
        g.code = glyph::nextCode(s);
        g.description = "a five-pointed star";
        g.contours.push_back(glyph::star(500, 330, 330, 130, 5));
        g.symmetry.cx = 500;
        g.symmetry.cy = 300;
        s.glyphs.push_back(g);
        sets_.push_back(s);
        savedNames_.push_back({});
        cur_ = 0;
        sel_ = 0;
        changed();
        return;
    }
    cur_ = 0;
    sel_ = sets_[0].glyphs.empty() ? -1 : 0;
    useOwnFonts();
    runCheck();
}

// The saved fonts in Glyph's own text too (the characters in menus and notes).
void GlyphWindow::useOwnFonts() {
    std::vector<std::wstring> files;
    for (const auto& f : glyph::fontFiles(folder_)) files.push_back(widen(f));
    std::vector<std::pair<std::uint32_t, std::uint32_t>> ranges;
    for (const auto& s : sets_) for (const auto& g : s.glyphs) if (g.code) ranges.push_back({g.code, g.code});
    gfx_.setExtraFonts(files, ranges);
}

glyph::Set* GlyphWindow::set() { return cur_ >= 0 && cur_ < (int)sets_.size() ? &sets_[(size_t)cur_] : nullptr; }
glyph::Glyph* GlyphWindow::current() {
    glyph::Set* s = set();
    return s && sel_ >= 0 && sel_ < (int)s->glyphs.size() ? &s->glyphs[(size_t)sel_] : nullptr;
}

std::uint32_t GlyphWindow::freeCode() const {
    std::set<std::uint32_t> used;
    for (const auto& st : sets_) for (const auto& g : st.glyphs) used.insert(g.code);
    for (std::uint32_t c = 0xE000; c <= 0xF8FF; ++c) if (!used.count(c)) return c;
    return 0;
}

std::wstring GlyphWindow::clashOf(const glyph::Glyph& g) const {
    for (size_t i = 0; i < sets_.size(); ++i) {
        if ((int)i == cur_) continue;
        for (const auto& o : sets_[i].glyphs)
            if (o.code == g.code)
                return L"“" + widen(sets_[i].name) + L"” uses the same character (" + codeText(g.code) + L") for “" + widen(o.name) +
                       L"”, so in your text only one of them can show. Character… gives this one its own.";
    }
    return {};
}

void GlyphWindow::clearSelection() {
    selPoint_ = {};
    selShapes_.clear();
    selLine_ = -1;
    selLines_.clear();
    pen_ = {};
    lineDraft_ = {};
}

void GlyphWindow::selectSymbol(int setIndex, int index) {
    if (setIndex != cur_) { cur_ = setIndex; undo_.clear(); redo_.clear(); }
    sel_ = index;
    clearSelection();
    if (trace_.active) cancelTrace();
    detailsScroll_ = 0;
    runCheck();
    invalidate();
}

void GlyphWindow::newSet() {
    std::wstring name = L"New symbols";
    if (!cjui::askText(hwnd(), L"A new set", L"Its name, which is also the font's name in your other apps.", name, L"Make it") || name.empty()) return;
    glyph::Set s;
    s.name = narrow(name);
    for (const auto& o : sets_)
        if (glyph::slug(o.name) == glyph::slug(s.name)) { flash(L"There's already a set with that name.", 5); return; }
    sets_.push_back(s);
    savedNames_.push_back({});
    cur_ = (int)sets_.size() - 1;
    sel_ = -1;
    undo_.clear();
    redo_.clear();
    newSymbol(glyph::Kind::Any);
}

void GlyphWindow::renameSet() {
    glyph::Set* s = set();
    if (!s) return;
    std::wstring name = widen(s->name);
    if (!cjui::askText(hwnd(), L"Rename the set", L"Its name, which is also the font's name in your other apps.", name, L"Rename") || name.empty()) return;
    for (size_t i = 0; i < sets_.size(); ++i)
        if ((int)i != cur_ && glyph::slug(sets_[i].name) == glyph::slug(narrow(name))) { flash(L"There's already a set with that name.", 5); return; }
    remember();
    s->name = narrow(name);
    changed();
}

void GlyphWindow::deleteSet() {
    glyph::Set* s = set();
    if (!s) return;
    int usedBy = 0;
    for (const auto& b : usage_.books)
        for (const auto& u : b.uses) if (u.font == glyph::fontFileOf(*s)) { ++usedBy; break; }
    if (cjui::messageBox(hwnd(), L"Delete “" + widen(s->name) + L"” and its " + std::to_wstring(s->glyphs.size()) +
                                     L" symbols? Your other apps stop offering them." +
                                     (usedBy ? L" " + std::to_wstring(usedBy) + (usedBy == 1 ? L" book uses" : L" books use") + L" it; each keeps its own copy, so they still show and print." : std::wstring()),
                         L"Delete the set", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
        return;
    std::string err;
    glyph::unpublish(savedNames_[(size_t)cur_].empty() ? s->name : savedNames_[(size_t)cur_], folder_, &err);
    sets_.erase(sets_.begin() + cur_);
    savedNames_.erase(savedNames_.begin() + cur_);
    cur_ = sets_.empty() ? -1 : 0;
    sel_ = cur_ >= 0 && !sets_[0].glyphs.empty() ? 0 : -1;
    undo_.clear();
    redo_.clear();
    clearSelection();
    if (sets_.empty()) loadSets();
    invalidate();
}

void GlyphWindow::importSet() {
    const COMDLG_FILTERSPEC types[] = {{L"NorthRay Glyph sets", L"*.nrglyph"}};
    std::wstring path;
    if (!fileDialog(hwnd(), false, L"Import a set", types, 1, L"nrglyph", {}, path)) return;
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string err;
    auto s = glyph::fromJson(ss.str(), &err);
    if (!s) { cjui::messageBox(hwnd(), widen("The set couldn't be read. " + err), L"Import a set", MB_OK | MB_ICONWARNING); return; }
    for (const auto& o : sets_)
        if (glyph::slug(o.name) == glyph::slug(s->name)) s->name += " (imported)";
    for (auto& g : s->glyphs) g.guide = {};   // another computer's guides aren't here
    sets_.push_back(*s);
    savedNames_.push_back({});
    cur_ = (int)sets_.size() - 1;
    sel_ = s->glyphs.empty() ? -1 : 0;
    undo_.clear();
    redo_.clear();
    clearSelection();
    changed();
}

// ------------------------------------------------------------------ editing

void GlyphWindow::remember() {
    if (const glyph::Set* s = set()) {
        undo_.push_back(*s);
        if (undo_.size() > 200) undo_.erase(undo_.begin());
        redo_.clear();
    }
}

void GlyphWindow::changed() {
    maybeHold();
    status_ = held_.active ? L"Waiting: say which books keep the old version" : L"Saving…";
    SetTimer(hwnd(), kSaveTimer, 700, nullptr);
    SetTimer(hwnd(), kCheckTimer, 350, nullptr);
    invalidate();
}

void GlyphWindow::onTimer(UINT_PTR id) {
    if (id == kCheckTimer) { KillTimer(hwnd(), kCheckTimer); runCheck(); invalidate(); return; }
    if (id == kUsageTimer) { loadUsage(); return; }
    if (id != kSaveTimer) return;
    KillTimer(hwnd(), kSaveTimer);
    bool ok = true;
    std::string err;
    for (size_t i = 0; i < sets_.size(); ++i) {
        // A renamed set: its old files go first, so the apps don't list it twice.
        if (!savedNames_[i].empty() && glyph::slug(savedNames_[i]) != glyph::slug(sets_[i].name)) glyph::unpublish(savedNames_[i], folder_);
        // A change waiting for the books' answer: the drawing is kept safe, the font the apps read isn't changed yet.
        if (held_.active && glyph::fontFileOf(sets_[i]) == held_.font) {
            if (!glyph::saveDrawing(sets_[i], folder_, &err)) ok = false;
            continue;
        }
        if (glyph::publish(sets_[i], folder_, &err)) savedNames_[i] = sets_[i].name;
        else ok = false;
    }
    status_ = !ok ? L"Not saved: " + widen(err)
            : held_.active ? L"Drawing saved. Writing Studio gets the change when you answer above the symbol."
                           : L"Saved. Writing Studio and Capture have these symbols.";
    useOwnFonts();
    invalidate();
}

void GlyphWindow::runCheck() {
    const glyph::Set* s = set();
    const glyph::Glyph* g = current();
    if (!s || !g) { issues_.clear(); return; }
    const double at = checkSizeOf(*g);
    if (*g == checked_ && at == checkedAt_ && minLine_ == checkedMin_) return;
    issues_ = glyph::checkPrint(*g, *s, at, minLine_);
    checked_ = *g;
    checkedAt_ = at;
    checkedMin_ = minLine_;
}

void GlyphWindow::undo() {
    glyph::Set* s = set();
    if (!s || undo_.empty()) return;
    redo_.push_back(*s);
    *s = undo_.back();
    undo_.pop_back();
    if (sel_ >= (int)s->glyphs.size()) sel_ = (int)s->glyphs.size() - 1;
    clearSelection();
    changed();
}

void GlyphWindow::redo() {
    glyph::Set* s = set();
    if (!s || redo_.empty()) return;
    undo_.push_back(*s);
    *s = redo_.back();
    redo_.pop_back();
    if (sel_ >= (int)s->glyphs.size()) sel_ = (int)s->glyphs.size() - 1;
    clearSelection();
    changed();
}

void GlyphWindow::newSymbol(glyph::Kind kind) {
    glyph::Set* s = set();
    if (!s) return;
    const std::uint32_t code = freeCode();
    if (!code) { flash(L"Every private-use character is taken. Give some symbols a character of their own (Character…).", 6); return; }
    remember();
    glyph::Glyph g = glyph::fromTemplate(kind, s->ascent, s->descent);
    g.name = kind == glyph::Kind::Any ? "Symbol " + std::to_string(s->glyphs.size() + 1) : std::string(glyph::kindLabel(kind));
    g.code = code;
    s->glyphs.push_back(g);
    sel_ = (int)s->glyphs.size() - 1;
    clearSelection();
    tool_ = Tool::Pen;
    view_ = 1;
    panX_ = panY_ = 0;
    changed();
    if (g.symmetry.active()) flash(L"Mirrored: draw one half and Glyph draws the other. Symmetry, on the right, turns it off.", 7);
}

// + New symbol: a blank one or a template sized for the job.
void GlyphWindow::chooseTemplate(bool atCursor) {
    (void)atCursor;
    POINT pt;
    GetCursorPos(&pt);
    std::vector<cjui::MenuItem> items{cjui::MenuItem::heading(L"New symbol"),
                                      cjui::MenuItem::item(L"Blank symbol", 1),
                                      cjui::MenuItem::item(L"Scene-break mark (wide, mirrored)", 2),
                                      cjui::MenuItem::item(L"Symbol in a line of text (letter-sized)", 3),
                                      cjui::MenuItem::item(L"Character icon (square)", 4),
                                      cjui::MenuItem::item(L"Chapter ornament (wide, set large)", 5)};
    const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
    const glyph::Kind k = c == 2 ? glyph::Kind::Break : c == 3 ? glyph::Kind::Inline : c == 4 ? glyph::Kind::Icon : c == 5 ? glyph::Kind::Ornament : glyph::Kind::Any;
    if (c >= 1 && c <= 5) newSymbol(k);
}

void GlyphWindow::duplicateSymbol() {
    glyph::Set* s = set();
    glyph::Glyph* g = current();
    if (!s || !g) return;
    const std::uint32_t code = freeCode();
    if (!code) return;
    remember();
    glyph::Glyph copy = *g;
    copy.name += " (copy)";
    copy.code = code;
    s->glyphs.insert(s->glyphs.begin() + sel_ + 1, copy);
    ++sel_;
    clearSelection();
    changed();
}

void GlyphWindow::deleteSymbol() {
    glyph::Set* s = set();
    if (!s || !current()) return;
    remember();
    const std::wstring name = widen(current()->name);
    s->glyphs.erase(s->glyphs.begin() + sel_);
    if (sel_ >= (int)s->glyphs.size()) sel_ = (int)s->glyphs.size() - 1;
    clearSelection();
    changed();
    flashUndo(L"Deleted “" + name + L"”.", [this] { undo(); });
}

void GlyphWindow::renameSymbol() {
    glyph::Glyph* g = current();
    if (!g) return;
    std::wstring name = widen(g->name);
    if (!cjui::askText(hwnd(), L"Rename the symbol", L"Its name, as your other apps list it.", name, L"Rename") || name.empty()) return;
    remember();
    current()->name = narrow(name);
    changed();
}

void GlyphWindow::describeSymbol() {
    glyph::Glyph* g = current();
    if (!g) return;
    std::wstring d = widen(g->description);
    if (!cjui::askText(hwnd(), L"Say what it is",
                       L"A few words, as a screen reader would say it: “a crossed-swords divider”, “a crescent moon”. Writing Studio's "
                       L"ebooks use it as the symbol's spoken name, so readers who listen hear what's there.",
                       d, L"Save"))
        return;
    remember();
    std::string t = narrow(d);
    while (!t.empty() && (t.back() == ' ' || t.back() == '.')) t.pop_back();
    current()->description = t.substr(0, 200);
    changed();
}

void GlyphWindow::tagSymbol() {
    glyph::Glyph* g = current();
    if (!g) return;
    std::wstring t;
    for (size_t i = 0; i < g->tags.size(); ++i) t += (i ? L", " : L"") + widen(g->tags[i]);
    if (!cjui::askText(hwnd(), L"Tags", L"Words to find it by, with commas between: divider, swords, night.", t, L"Save")) return;
    std::vector<std::string> tags;
    std::string all = narrow(t);
    size_t i = 0;
    while (i <= all.size()) {
        const size_t comma = std::min(all.find(',', i), all.size());
        std::string one = all.substr(i, comma - i);
        while (!one.empty() && one.front() == ' ') one.erase(one.begin());
        while (!one.empty() && one.back() == ' ') one.pop_back();
        if (!one.empty() && std::find(tags.begin(), tags.end(), one) == tags.end() && tags.size() < 30) tags.push_back(one.substr(0, 40));
        i = comma + 1;
    }
    remember();
    current()->tags = tags;
    changed();
}

void GlyphWindow::changeCharacter() {
    glyph::Glyph* g = current();
    glyph::Set* s = set();
    if (!g || !s) return;
    std::wstring v = codeText(g->code);
    if (!cjui::askText(hwnd(), L"Its character",
                       L"The character it types as: U+E000 to U+F8FF are private (they mean nothing in other fonts), or type one "
                       L"(⁂) to stand in for it in this font.",
                       v, L"Use it") || v.empty())
        return;
    std::uint32_t code = 0;
    if ((v.size() > 2 && (v[0] == L'U' || v[0] == L'u') && v[1] == L'+') || v.size() >= 4) {
        const std::wstring hex = v.size() > 2 && v[1] == L'+' ? v.substr(2) : v;
        wchar_t* end = nullptr;
        const unsigned long n = wcstoul(hex.c_str(), &end, 16);
        if (end && *end == 0) code = (std::uint32_t)n;
    }
    if (!code) {
        if (v.size() == 1) code = v[0];
        else if (v.size() == 2 && v[0] >= 0xD800 && v[0] < 0xDC00) code = 0x10000 + (((std::uint32_t)v[0] - 0xD800) << 10) + (v[1] - 0xDC00);
    }
    glyph::Set test = *s;
    test.glyphs[(size_t)sel_].code = code;
    if (const auto p = glyph::problems(test); !p.empty()) { flash(widen(p.front()), 6); return; }
    remember();
    current()->code = code;
    changed();
}

void GlyphWindow::fitWidth() {
    glyph::Glyph* g = current();
    if (!g) return;
    const glyph::Bounds b = glyph::bounds(*g);
    if (b.empty) return;
    remember();
    const double side = 60;
    glyph::translate(*current(), side - b.xMin, 0);
    current()->advance = std::round(b.xMax - b.xMin + 2 * side);
    changed();
}

void GlyphWindow::flip(bool horizontal) {
    glyph::Glyph* g = current();
    const glyph::Set* s = set();
    if (!g || !s) return;
    remember();
    const glyph::Bounds b = glyph::bounds(*g);
    const double cx = b.empty ? g->advance / 2 : (b.xMin + b.xMax) / 2, cy = b.empty ? (s->ascent - s->descent) / 2.0 : (b.yMin + b.yMax) / 2;
    glyph::scale(*current(), horizontal ? -1 : 1, horizontal ? 1 : -1, cx, cy);
    changed();
}

// ------------------------------------------------------------------ shapes

// The outline under the pointer, the one drawn last first (it's on top).
int GlyphWindow::shapeAt(float x, float y) const {
    const glyph::Glyph* g = const_cast<GlyphWindow*>(this)->current();
    if (!g) return -1;
    const double u = toU(x), v = toV(y);
    for (int c = (int)g->contours.size() - 1; c >= 0; --c) {
        const glyph::Poly p = glyph::flatten(g->contours[(size_t)c], 1);
        bool in = false;
        for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
            if ((p[i].y > v) != (p[j].y > v) && u < (p[j].x - p[i].x) * (v - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in;
        if (in) return c;
    }
    return -1;
}

int GlyphWindow::lineAt(float x, float y) const {
    const glyph::Glyph* g = const_cast<GlyphWindow*>(this)->current();
    if (!g) return -1;
    for (int l = (int)g->lines.size() - 1; l >= 0; --l) {
        const glyph::Line& ln = g->lines[(size_t)l];
        const glyph::Poly p = glyph::flattenOpen(ln.points, 1);
        const float reach = std::max(6.0f, (float)ln.width / 2 * scale_);
        for (size_t i = 0; i + 1 < p.size(); ++i) {
            const float ax = toX(p[i].x), ay = toY(p[i].y), bx = toX(p[i + 1].x), by = toY(p[i + 1].y);
            const float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
            const float t = l2 > 0 ? std::clamp(((x - ax) * dx + (y - ay) * dy) / l2, 0.0f, 1.0f) : 0;
            const float qx = ax + t * dx - x, qy = ay + t * dy - y;
            if (qx * qx + qy * qy <= reach * reach) return l;
        }
    }
    return -1;
}

// Join, Cut out and Overlap: the picked outlines become new ones. Cut out takes the one on top (drawn last) out of the rest.
void GlyphWindow::combineSelected(glyph::Combine op) {
    glyph::Glyph* g = current();
    if (!g) return;
    std::vector<int> sel = selShapes_;
    std::sort(sel.begin(), sel.end());
    sel.erase(std::unique(sel.begin(), sel.end()), sel.end());
    if (sel.size() < 2) {
        flash(L"Pick two or more shapes first: with Select, click inside one, then Shift+click the others.", 6);
        return;
    }
    std::vector<glyph::Contour> picked;
    for (int i : sel) picked.push_back(g->contours[(size_t)i]);
    std::vector<glyph::Contour> result;
    if (op == glyph::Combine::Join) result = glyph::merged(picked);
    else if (op == glyph::Combine::CutOut) {
        const glyph::Contour top = picked.back();
        picked.pop_back();
        result = glyph::combine(picked, {top}, glyph::Combine::CutOut);
    } else {
        result = {picked[0]};
        for (size_t i = 1; i < picked.size(); ++i) result = glyph::combine(result, {picked[i]}, glyph::Combine::Overlap);
    }
    remember();
    glyph::Glyph& gg = *current();
    for (auto it = sel.rbegin(); it != sel.rend(); ++it) gg.contours.erase(gg.contours.begin() + *it);
    const int at = std::min(sel.front(), (int)gg.contours.size());
    gg.contours.insert(gg.contours.begin() + at, result.begin(), result.end());
    selShapes_.clear();
    for (size_t i = 0; i < result.size(); ++i) selShapes_.push_back(at + (int)i);
    selPoint_ = {};
    changed();
    const wchar_t* what = op == glyph::Combine::Join ? L"Joined" : op == glyph::Combine::CutOut ? L"Cut out" : L"Kept the overlap";
    flashUndo(result.empty() ? std::wstring(what) + L": nothing was left." : std::wstring(what) + L".", [this] { undo(); });
}

void GlyphWindow::outlineLines(bool all) {
    glyph::Glyph* g = current();
    if (!g || g->lines.empty()) return;
    remember();
    glyph::Glyph& gg = *current();
    std::vector<glyph::Line> keep;
    for (size_t i = 0; i < gg.lines.size(); ++i) {
        if (all || (int)i == selLine_)
            for (glyph::Contour& c : glyph::outlineLine(gg.lines[i])) gg.contours.push_back(std::move(c));
        else keep.push_back(gg.lines[i]);
    }
    gg.lines = keep;
    selLine_ = -1;
    selPoint_ = {};
    changed();
    flashUndo(all ? L"Every line is a solid shape now." : L"The line is a solid shape now.", [this] { undo(); });
}

void GlyphWindow::deleteSelectedShapes() {
    glyph::Glyph* g = current();
    if (!g) return;
    remember();
    std::vector<int> sel = selShapes_;
    std::sort(sel.begin(), sel.end());
    sel.erase(std::unique(sel.begin(), sel.end()), sel.end());
    for (auto it = sel.rbegin(); it != sel.rend(); ++it)
        if (*it < (int)current()->contours.size()) current()->contours.erase(current()->contours.begin() + *it);
    const std::vector<int> lines = picked().lines;
    std::vector<int> ls = lines;
    std::sort(ls.rbegin(), ls.rend());
    for (int l : ls)
        if (l >= 0 && l < (int)current()->lines.size()) current()->lines.erase(current()->lines.begin() + l);
    clearSelection();
    changed();
}

// ------------------------------------------------------------------ picking with a box, and scaling (0.4)

glyph::Part GlyphWindow::picked() const {
    glyph::Part p;
    p.contours = selShapes_;
    p.lines = selLines_;
    if (selLine_ >= 0 && std::find(p.lines.begin(), p.lines.end(), selLine_) == p.lines.end()) p.lines.push_back(selLine_);
    std::sort(p.contours.begin(), p.contours.end());
    p.contours.erase(std::unique(p.contours.begin(), p.contours.end()), p.contours.end());
    return p;
}

std::vector<Rect> GlyphWindow::handleRects() const {
    const glyph::Glyph* g = const_cast<GlyphWindow*>(this)->current();
    if (!g || tool_ != Tool::Select || !hasPicked() || trace_.active) return {};
    const glyph::Bounds b = glyph::boundsOf(*g, picked());
    if (b.empty) return {};
    const float x0 = toX(b.xMin), x1 = toX(b.xMax), y0 = toY(b.yMax), y1 = toY(b.yMin), mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
    const float xs[8] = {x0, mx, x1, x1, x1, mx, x0, x0}, ys[8] = {y0, y0, y0, my, y1, y1, y1, my};
    std::vector<Rect> out;
    for (int i = 0; i < 8; ++i) out.push_back({xs[i] - 5, ys[i] - 5, 10, 10});
    return out;
}

int GlyphWindow::handleAt(float x, float y) const {
    const auto hs = handleRects();
    // Corners first: on a small box they overlap the sides' handles.
    for (int i : {0, 2, 4, 6, 1, 3, 5, 7})
        if (i < (int)hs.size() && hs[(size_t)i].inset(-3).contains(x, y)) return i;
    return -1;
}

void GlyphWindow::selectAll() {
    glyph::Glyph* g = current();
    if (!g) return;
    tool_ = Tool::Select;
    selPoint_ = {};
    selShapes_.clear();
    for (int c = 0; c < (int)g->contours.size(); ++c) selShapes_.push_back(c);
    selLines_.clear();
    for (int l = 0; l < (int)g->lines.size(); ++l) selLines_.push_back(l);
    selLine_ = selLines_.size() == 1 ? selLines_[0] : -1;
    invalidate();
}

void GlyphWindow::scalePicked() {
    glyph::Glyph* g = current();
    if (!g || !hasPicked()) return;
    const glyph::Bounds b = glyph::boundsOf(*g, picked());
    if (b.empty) return;
    std::wstring v = L"100";
    if (!cjui::askText(hwnd(), L"Scale", L"How big to make what's picked, as a percentage of its size now (50 is half, 200 twice). "
                                         L"Two numbers, such as 150 100, scale across and up separately. It keeps its middle.", v, L"Scale"))
        return;
    double a = 0, c = 0;
    const int n = swscanf(v.c_str(), L"%lf %lf", &a, &c);
    if (n < 1 || a <= 0 || (n == 2 && c <= 0)) return;
    if (n == 1) c = a;
    if (a > 5000 || c > 5000) return;
    remember();
    glyph::scale(*g, picked(), a / 100, c / 100, (b.xMin + b.xMax) / 2, (b.yMin + b.yMax) / 2);
    changed();
}

void GlyphWindow::finishLine(bool closed) {
    glyph::Line l = lineDraft_;
    lineDraft_ = {};
    if (closed && l.points.size() >= 3) l.points.push_back(l.points.front());
    if (l.points.size() < 2 || !current()) { invalidate(); return; }
    l.width = lineWidth_;
    l.round = lineRound_;
    remember();
    current()->lines.push_back(l);
    selLine_ = (int)current()->lines.size() - 1;
    changed();
}

// ------------------------------------------------------------------ symmetry

void GlyphWindow::setMirror(int m) {
    if (!current()) return;
    remember();
    current()->symmetry.mirror = m;
    changed();
}

void GlyphWindow::setRadial(int n) {
    if (!current()) return;
    remember();
    current()->symmetry.radial = std::clamp(n, 1, 24);
    changed();
}

void GlyphWindow::centreSymmetry() {
    glyph::Glyph* g = current();
    const glyph::Set* s = set();
    if (!g || !s) return;
    remember();
    const glyph::Frame f = glyph::frameOf(g->kind, s->ascent, s->descent);
    current()->symmetry.cx = g->kind == glyph::Kind::Any ? g->advance / 2 : f.x + f.w / 2;
    current()->symmetry.cy = f.y + f.h / 2;
    changed();
}

void GlyphWindow::finishSymmetry() {
    if (!current() || (!current()->symmetry.active() && current()->lines.empty())) return;
    remember();
    glyph::bake(*current());
    clearSelection();
    changed();
    flashUndo(L"Made into plain shapes you can edit point by point.", [this] { undo(); });
}

// ------------------------------------------------------------------ importing

std::string GlyphWindow::guidesFolder() const {
    const std::string dir = folder_ + "\\guides";
    SHCreateDirectoryExW(nullptr, widen(dir).c_str(), nullptr);
    return dir;
}

void GlyphWindow::importSvgFile() {
    glyph::Set* s = set();
    if (!s) return;
    const COMDLG_FILTERSPEC types[] = {{L"SVG pictures", L"*.svg"}};
    std::wstring path;
    if (!fileDialog(hwnd(), false, L"Import an SVG", types, 1, L"svg", {}, path)) return;
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const glyph::SvgImport r = glyph::importSvg(ss.str(), *s);
    if (!r.ok) { cjui::messageBox(hwnd(), L"Nothing was imported. " + widen(r.error), L"Import an SVG", MB_OK | MB_ICONINFORMATION); return; }
    std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
    if (const size_t dot = name.find_last_of(L'.'); dot != std::wstring::npos) name = name.substr(0, dot);
    int where = 1;   // 0: into this symbol, 1: a new one
    if (current() && (!current()->contours.empty() || !current()->lines.empty())) {
        where = cjui::choiceBox(hwnd(), L"Put the drawing from “" + name + L"” into a new symbol, or add it to “" + widen(current()->name) + L"”?",
                                L"Import an SVG", {L"New symbol", L"Add to this one"}, 0);
        if (where < 0) return;
        where = where == 0 ? 1 : 0;
    } else if (current()) where = 0;
    if (where == 1) {
        const std::uint32_t code = freeCode();
        if (!code) { flash(L"Every private-use character is taken.", 6); return; }
        remember();
        glyph::Glyph g;
        g.name = narrow(name);
        g.code = code;
        g.advance = r.width > 0 ? std::round(r.width) : s->unitsPerEm;
        g.symmetry.cx = g.advance / 2;
        g.symmetry.cy = (s->ascent - s->descent) / 2.0;
        g.contours = r.contours;
        s->glyphs.push_back(g);
        sel_ = (int)s->glyphs.size() - 1;
    } else {
        remember();
        glyph::Glyph& g = *current();
        if (g.contours.empty() && g.lines.empty() && r.width > 0) g.advance = std::round(r.width);
        for (const auto& c : r.contours) g.contours.push_back(c);
    }
    clearSelection();
    changed();
    std::wstring note = L"Imported " + std::to_wstring(r.contours.size()) + (r.contours.size() == 1 ? L" outline." : L" outlines.");
    for (const auto& n : r.notes) note += L" " + widen(n);
    flashUndo(note, [this] { undo(); }, 8);
}

// Tracing: a scan or photo of a drawing, copied into the guides folder and traced; the picture stays faded behind the
// symbol so the outlines can be tidied by eye.
void GlyphWindow::traceScan() {
    if (!current()) { flash(L"Make a symbol first (+ New symbol), then trace into it.", 5); return; }
    const COMDLG_FILTERSPEC types[] = {{L"Pictures", L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tga"}};
    std::wstring path;
    if (!fileDialog(hwnd(), false, L"Trace a scan or picture", types, 1, nullptr, {}, path)) return;
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    std::string ext = narrow(std::filesystem::path(path).extension().wstring());
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    if (ext.empty()) ext = ".png";
    startTrace(ss.str(), ext, false);
}

void GlyphWindow::retraceGuide() {
    const glyph::Glyph* g = current();
    if (!g || g->guide.file.empty()) return;
    std::ifstream in(std::filesystem::path(widen(guidesFolder() + "\\" + g->guide.file)), std::ios::binary);
    if (!in) { flash(L"The guide picture isn't in the symbols folder any more.", 5); return; }
    std::stringstream ss;
    ss << in.rdbuf();
    startTrace(ss.str(), std::filesystem::path(g->guide.file).extension().string(), true);
}

bool GlyphWindow::startTrace(const std::string& bytes, const std::string& ext, bool keepPlacement) {
    glyph::Glyph* g = current();
    const glyph::Set* s = set();
    if (!g || !s) return false;
    glyph::Gray gray;
    std::string err;
    if (!glyph::loadGrayFromMemory(bytes, gray, 1200, &err)) { cjui::messageBox(hwnd(), widen(err), L"Trace a picture", MB_OK | MB_ICONINFORMATION); return false; }
    trace_ = {};
    trace_.gray = std::move(gray);
    trace_.opt.threshold = glyph::autoThreshold(trace_.gray);
    trace_.opt.smooth = 3;
    trace_.opt.speck = std::max(2.0, std::round(std::max(trace_.gray.w, trace_.gray.h) / 150.0));
    if (keepPlacement) {
        trace_.opt.x = g->guide.x;
        trace_.opt.y = g->guide.y;
        trace_.opt.width = g->guide.width;
    } else {
        // Into the template's frame (or the em), as large as it fits.
        const glyph::Frame f = g->kind == glyph::Kind::Any ? glyph::Frame{40, -(double)s->descent + 40, g->advance - 80, (double)s->ascent + s->descent - 80, g->advance}
                                                           : glyph::frameOf(g->kind, s->ascent, s->descent);
        const double aspect = (double)trace_.gray.w / trace_.gray.h;
        if (aspect > f.w / f.h) {
            trace_.opt.width = f.w;
            trace_.opt.x = f.x;
            trace_.opt.y = f.y + f.h / 2 + f.w / aspect / 2;
        } else {
            trace_.opt.width = f.h * aspect;
            trace_.opt.x = f.x + (f.w - trace_.opt.width) / 2;
            trace_.opt.y = f.y + f.h;
        }
        // The picture kept as the symbol's guide, in the shared folder's guides\.
        char hex[16];
        std::snprintf(hex, sizeof hex, "%x", (unsigned)g->code);
        std::string name = glyph::slug(s->name) + "-" + hex + (ext.size() <= 5 ? ext : std::string(".png"));
        if (!writeAll(widen(guidesFolder() + "\\" + name), bytes)) name.clear();
        gfx_.forgetImage(widen(guidesFolder() + "\\" + name));
        remember();
        current()->guide = {name, trace_.opt.x, trace_.opt.y, trace_.opt.width, 0.35, true};
        changed();
    }
    trace_.active = true;
    tool_ = Tool::Select;
    clearSelection();
    runTrace();
    return true;
}

void GlyphWindow::runTrace() {
    trace_.result = glyph::trace(trace_.gray, trace_.opt);
    trace_.points = 0;
    for (const auto& c : trace_.result) trace_.points += (int)c.points.size();
    invalidate();
}

void GlyphWindow::applyTrace(bool replace) {
    if (!trace_.active || !current()) return;
    remember();
    glyph::Glyph& g = *current();
    if (replace) { g.contours.clear(); g.lines.clear(); }
    for (const auto& c : trace_.result) g.contours.push_back(c);
    const size_t n = trace_.result.size();
    trace_ = {};
    clearSelection();
    changed();
    flashUndo(L"Traced " + std::to_wstring(n) + (n == 1 ? L" outline. " : L" outlines. ") + L"The picture stays faded behind it as a guide; Guide, on the right, hides it.",
              [this] { undo(); }, 8);
}

void GlyphWindow::cancelTrace() {
    trace_ = {};
    invalidate();
}

// ------------------------------------------------------------------ the canvas

void GlyphWindow::layoutCanvas() {
    const glyph::Set* s = set();
    const glyph::Glyph* g = s && sel_ >= 0 && sel_ < (int)s->glyphs.size() ? &s->glyphs[(size_t)sel_] : nullptr;
    const double emH = s ? s->ascent + s->descent : 1000, emW = g ? std::max(g->advance, 200.0) : 1000;
    const float pad = 48;
    const float bodyH = canvas_.h - toolbarH_;
    const float fit = std::min((canvas_.w - 2 * pad) / (float)emW, (bodyH - 2 * pad - 30) / (float)emH);
    scale_ = std::max(0.02f, fit * view_);
    originX_ = canvas_.x + canvas_.w / 2 - (float)emW * scale_ / 2 + panX_;
    originY_ = canvas_.y + toolbarH_ + (bodyH - 30) / 2 + (float)(emH / 2 - (s ? s->descent : 200)) * scale_ + panY_;
}

GlyphWindow::PointRef GlyphWindow::pointAt(float x, float y) const {
    const auto* s = const_cast<GlyphWindow*>(this)->current();
    if (!s) return {};
    PointRef best;
    float bestD = 8 * 8;
    for (size_t c = 0; c < s->contours.size(); ++c)
        for (size_t p = 0; p < s->contours[c].points.size(); ++p) {
            const auto& pt = s->contours[c].points[p];
            const float dx = toX(pt.x) - x, dy = toY(pt.y) - y;
            if (dx * dx + dy * dy <= bestD) { bestD = dx * dx + dy * dy; best = {(int)c, (int)p, false}; }
        }
    for (size_t l = 0; l < s->lines.size(); ++l)
        for (size_t p = 0; p < s->lines[l].points.size(); ++p) {
            const auto& pt = s->lines[l].points[p];
            const float dx = toX(pt.x) - x, dy = toY(pt.y) - y;
            if (dx * dx + dy * dy <= bestD) { bestD = dx * dx + dy * dy; best = {(int)l, (int)p, true}; }
        }
    return best;
}

glyph::Contour GlyphWindow::shapeContour() const {
    const double x0 = std::min(shapeX0_, shapeX1_), x1 = std::max(shapeX0_, shapeX1_);
    const double y0 = std::min(shapeY0_, shapeY1_), y1 = std::max(shapeY0_, shapeY1_);
    const double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, r = std::max(x1 - x0, y1 - y0) / 2;
    switch (tool_) {
        case Tool::Rect: return glyph::rect(x0, y0, x1 - x0, y1 - y0);
        case Tool::Ellipse: return glyph::ellipse(cx, cy, (x1 - x0) / 2, (y1 - y0) / 2);
        case Tool::Polygon: return glyph::polygon(cx, cy, r, 6);
        case Tool::Star: return glyph::star(cx, cy, r, r * 0.42, 5);
        default: return {};
    }
}

void GlyphWindow::addContour(glyph::Contour c) {
    if (!current() || c.points.size() < 3) return;
    // Filled shapes turn clockwise, holes the other way, whichever way they were drawn.
    if (glyph::clockwise(c) == hole_) c = glyph::reverse(c);
    remember();
    current()->contours.push_back(std::move(c));
    changed();
}

void GlyphWindow::finishPen() {
    glyph::Contour c = pen_;
    pen_ = {};
    if (c.points.size() >= 3) addContour(std::move(c));
    invalidate();
}

bool GlyphWindow::ownZoomAt(float x, float y) { return canvas_.contains(x, y); }

bool GlyphWindow::onWheel(float x, float y, float deltaLines) {
    if (details_.contains(x, y)) {
        detailsScroll_ = std::clamp(detailsScroll_ - deltaLines * 40, 0.0f, std::max(0.0f, detailsContent_));
        invalidate();
        return true;
    }
    if (!canvas_.contains(x, y)) {
        if (x < canvas_.x) { sideScroll_ = std::clamp(sideScroll_ - deltaLines * 40, 0.0f, std::max(0.0f, sideContent_)); invalidate(); return true; }
        return false;
    }
    if (GetKeyState(VK_CONTROL) & 0x8000) {   // about the pointer
        const double u = toU(x), v = toV(y);
        view_ = std::clamp(view_ * (deltaLines > 0 ? 1.15f : 1 / 1.15f), 0.25f, 12.0f);
        layoutCanvas();
        panX_ += x - toX(u);
        panY_ += y - toY(v);
    } else if (GetKeyState(VK_SHIFT) & 0x8000) panX_ += deltaLines * 40;
    else panY_ += deltaLines * 40;
    invalidate();
    return true;
}

bool GlyphWindow::onMouseDown(float x, float y) {
    searchFocused_ = false;
    if (!canvas_.contains(x, y) || y < canvas_.y + toolbarH_ || !current()) return false;
    downX_ = lastX_ = x;
    downY_ = lastY_ = y;
    const DWORD now = GetTickCount();
    const bool dbl = now - lastClick_ < GetDoubleClickTime();
    lastClick_ = now;
    if (GetKeyState(VK_SPACE) & 0x8000) { panning_ = true; return true; }
    if (trace_.active) return true;   // tracing: the canvas only shows it
    const double u = snapped(toU(x)), v = snapped(toV(y));
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    switch (tool_) {
        case Tool::Select: {
            const glyph::Glyph& g = *current();
            // The symmetry's centre, to drag.
            if (g.symmetry.active()) {
                const float dx = toX(g.symmetry.cx) - x, dy = toY(g.symmetry.cy) - y;
                if (dx * dx + dy * dy < 100) { draggingCentre_ = true; dragPushed_ = false; return true; }
            }
            // A handle round what's picked: scale it (0.4).
            if (const int hnd = handleAt(x, y); hnd >= 0) {
                scaleHandle_ = hnd;
                scaleFrom_ = g;
                scaleBox_ = glyph::boundsOf(g, picked());
                dragPushed_ = false;
                return true;
            }
            selPoint_ = pointAt(x, y);
            if (selPoint_.valid()) {
                if (dbl) {   // a corner becomes a control point, and back
                    remember();
                    auto& p = selPoint_.line ? current()->lines[(size_t)selPoint_.contour].points[(size_t)selPoint_.point]
                                             : current()->contours[(size_t)selPoint_.contour].points[(size_t)selPoint_.point];
                    p.on = !p.on;
                    changed();
                    return true;
                }
                if (selPoint_.line) { selLine_ = selPoint_.contour; selShapes_.clear(); selLines_.clear(); }
                else { selLine_ = -1; selLines_.clear(); if (!shift) selShapes_ = {selPoint_.contour}; }
                dragging_ = true;
                dragPushed_ = false;
                invalidate();
                return true;
            }
            // Inside a line or a shape: pick it (Shift adds or takes away), and drag to move what's picked.
            if (const int l = lineAt(x, y); l >= 0) {
                const glyph::Part was = picked();
                const bool already = std::find(was.lines.begin(), was.lines.end(), l) != was.lines.end();
                if (shift) {   // added to what's picked, or taken back
                    std::vector<int> ls = was.lines;
                    if (already) ls.erase(std::find(ls.begin(), ls.end(), l)); else ls.push_back(l);
                    selLines_ = ls;
                    selLine_ = ls.size() == 1 && selShapes_.empty() ? ls[0] : -1;
                } else if (!already) {
                    selLine_ = l;
                    selLines_.clear();
                    selShapes_.clear();
                }
                movingShapes_ = hasPicked();
            } else if (const int c = shapeAt(x, y); c >= 0) {
                auto it = std::find(selShapes_.begin(), selShapes_.end(), c);
                if (shift) { if (it == selShapes_.end()) selShapes_.push_back(c); else selShapes_.erase(it); }
                else if (it == selShapes_.end()) { selShapes_ = {c}; selLine_ = -1; selLines_.clear(); }
                movingShapes_ = hasPicked();
            } else {
                // Empty canvas: drag a box to pick what's in it (Shift adds to what's picked).
                boxKeepShapes_ = shift ? selShapes_ : std::vector<int>{};
                boxKeepLines_ = shift ? picked().lines : std::vector<int>{};
                if (!shift) { selShapes_.clear(); selLine_ = -1; selLines_.clear(); }
                boxing_ = true;
            }
            moveU_ = u;
            moveV_ = v;
            dragPushed_ = false;
            invalidate();
            return true;
        }
        case Tool::Pen: {
            // On the first point: closed.
            if (pen_.points.size() >= 3) {
                const float dx = toX(pen_.points[0].x) - x, dy = toY(pen_.points[0].y) - y;
                if (dx * dx + dy * dy < 64) { finishPen(); return true; }
            }
            if (dbl && pen_.points.size() >= 3) { finishPen(); return true; }
            pen_.points.push_back({u, v, !shift});
            invalidate();
            return true;
        }
        case Tool::Line: {
            if (lineDraft_.points.size() >= 3) {
                const float dx = toX(lineDraft_.points[0].x) - x, dy = toY(lineDraft_.points[0].y) - y;
                if (dx * dx + dy * dy < 64) { finishLine(true); return true; }
            }
            if (dbl && lineDraft_.points.size() >= 2) { finishLine(false); return true; }
            lineDraft_.points.push_back({u, v, !shift});
            invalidate();
            return true;
        }
        default:
            shaping_ = true;
            shapeX0_ = shapeX1_ = u;
            shapeY0_ = shapeY1_ = v;
            return true;
    }
}

void GlyphWindow::onMouseMove(float x, float y, bool leftDown) {
    if (panning_ && leftDown) { panX_ += x - lastX_; panY_ += y - lastY_; lastX_ = x; lastY_ = y; invalidate(); return; }
    lastX_ = x;
    lastY_ = y;
    if (!leftDown) { if ((tool_ == Tool::Pen && !pen_.points.empty()) || (tool_ == Tool::Line && !lineDraft_.points.empty())) invalidate(); return; }
    if (!current()) return;
    if (draggingCentre_) {
        if (!dragPushed_) { remember(); dragPushed_ = true; }
        current()->symmetry.cx = snapped(toU(x));
        current()->symmetry.cy = snapped(toV(y));
        invalidate();
    } else if (dragging_ && selPoint_.valid()) {
        if (!dragPushed_) { remember(); dragPushed_ = true; }
        auto& p = selPoint_.line ? current()->lines[(size_t)selPoint_.contour].points[(size_t)selPoint_.point]
                                 : current()->contours[(size_t)selPoint_.contour].points[(size_t)selPoint_.point];
        p.x = snapped(toU(x));
        p.y = snapped(toV(y));
        invalidate();
    } else if (scaleHandle_ >= 0) {
        // From the symbol as it was, so the drag never drifts; the dragged edge lands on the grid.
        const bool keep = (GetKeyState(VK_SHIFT) & 0x8000) != 0, centre = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if (centre) altUsed_ = true;
        const glyph::Scaling sc = glyph::scalingFor(scaleBox_, scaleHandle_, snapped(toU(x)), snapped(toV(y)), keep, centre);
        if (!dragPushed_) {
            if (std::fabs(x - downX_) < 3 && std::fabs(y - downY_) < 3) return;
            glyph::Glyph now = *current();
            *current() = scaleFrom_;
            remember();
            *current() = now;
            dragPushed_ = true;
        }
        glyph::Glyph g = scaleFrom_;
        glyph::scale(g, picked(), sc.sx, sc.sy, sc.cx, sc.cy);
        *current() = g;
        invalidate();
    } else if (boxing_) {
        invalidate();
    } else if (movingShapes_) {
        const double u = snapped(toU(x)), v = snapped(toV(y)), du = u - moveU_, dv = v - moveV_;
        if (du == 0 && dv == 0) return;
        if (!dragPushed_) { remember(); dragPushed_ = true; }
        glyph::Glyph& g = *current();
        for (int c : selShapes_)
            if (c >= 0 && c < (int)g.contours.size()) for (auto& p : g.contours[(size_t)c].points) { p.x += du; p.y += dv; }
        for (int l : picked().lines)
            if (l >= 0 && l < (int)g.lines.size()) for (auto& p : g.lines[(size_t)l].points) { p.x += du; p.y += dv; }
        moveU_ = u;
        moveV_ = v;
        invalidate();
    } else if (shaping_) {
        shapeX1_ = snapped(toU(x));
        shapeY1_ = snapped(toV(y));
        if (GetKeyState(VK_SHIFT) & 0x8000) {   // square
            const double d = std::max(std::fabs(shapeX1_ - shapeX0_), std::fabs(shapeY1_ - shapeY0_));
            shapeX1_ = shapeX0_ + (shapeX1_ < shapeX0_ ? -d : d);
            shapeY1_ = shapeY0_ + (shapeY1_ < shapeY0_ ? -d : d);
        }
        invalidate();
    }
}

bool GlyphWindow::onMouseUp(float, float) {
    if (panning_) { panning_ = false; return true; }
    if (draggingCentre_) { draggingCentre_ = false; if (dragPushed_) changed(); return true; }
    if (dragging_) { dragging_ = false; if (dragPushed_) changed(); return true; }
    if (movingShapes_) { movingShapes_ = false; if (dragPushed_) changed(); return true; }
    if (scaleHandle_ >= 0) { scaleHandle_ = -1; if (dragPushed_) changed(); invalidate(); return true; }
    if (boxing_) {
        boxing_ = false;
        if (current() && (std::fabs(lastX_ - downX_) >= 4 || std::fabs(lastY_ - downY_) >= 4)) {
            const bool touching = (GetKeyState(VK_MENU) & 0x8000) != 0;
            if (touching) altUsed_ = true;
            const glyph::Part in = glyph::partIn(*current(), toU(downX_), toV(downY_), toU(lastX_), toV(lastY_), touching);
            selShapes_ = boxKeepShapes_;
            for (int c : in.contours) if (std::find(selShapes_.begin(), selShapes_.end(), c) == selShapes_.end()) selShapes_.push_back(c);
            std::vector<int> ls = boxKeepLines_;
            for (int l : in.lines) if (std::find(ls.begin(), ls.end(), l) == ls.end()) ls.push_back(l);
            selLines_ = ls;
            selLine_ = ls.size() == 1 && selShapes_.empty() ? ls[0] : -1;   // one line alone: its width under Lines
            if (selLine_ >= 0) selLines_.clear();
            selPoint_ = {};
        }
        invalidate();
        return true;
    }
    if (shaping_) {
        shaping_ = false;
        if (std::fabs(shapeX1_ - shapeX0_) >= 10 && std::fabs(shapeY1_ - shapeY0_) >= 10) addContour(shapeContour());
        invalidate();
        return true;
    }
    return false;
}

// Typing in the search box (drawn by Glyph itself): letters, Backspace, Esc.
LRESULT GlyphWindow::onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) {
    if (msg == WM_COPYDATA) {   // a second launch's arguments (Writing Studio's Edit in NorthRay Glyph)
        const auto* cd = reinterpret_cast<const COPYDATASTRUCT*>(lp);
        if (cd && cd->dwData == 0x4E524731 && cd->lpData && cd->cbData >= sizeof(wchar_t)) {
            std::wstring args(static_cast<const wchar_t*>(cd->lpData), cd->cbData / sizeof(wchar_t));
            while (!args.empty() && args.back() == 0) args.pop_back();
            openFromCommand(args);
        }
        handled = true;
        return TRUE;
    }
    // Alt let go after an Alt+drag (picking what a box touches, or scaling from the middle): not the window menu.
    if (msg == WM_SYSKEYUP && wp == VK_MENU && altUsed_) { altUsed_ = false; handled = true; return 0; }
    if (msg == WM_SETCURSOR && LOWORD(lp) == HTCLIENT) {   // a handle shows which way it stretches (0.4)
        const int h = scaleHandle_ >= 0 ? scaleHandle_ : handleAt(lastX_, lastY_);
        if (h >= 0) {
            static const LPCWSTR cur[8] = {IDC_SIZENWSE, IDC_SIZENS, IDC_SIZENESW, IDC_SIZEWE, IDC_SIZENWSE, IDC_SIZENS, IDC_SIZENESW, IDC_SIZEWE};
            SetCursor(LoadCursorW(nullptr, cur[h]));
            handled = true;
            return TRUE;
        }
    }
    if (msg == WM_CHAR && searchFocused_) {
        handled = true;
        if (wp == VK_BACK) { if (!search_.empty()) search_.pop_back(); }
        else if (wp == VK_ESCAPE) { search_.clear(); searchFocused_ = false; }
        else if (wp == VK_RETURN) searchFocused_ = false;
        else if (wp >= 32 && search_.size() < 60) search_ += (wchar_t)wp;
        sideScroll_ = 0;
        invalidate();
        return 0;
    }
    return 0;
}

bool GlyphWindow::onKeyDown(WPARAM vk, bool ctrl, bool shift) {
    if (searchFocused_ && !ctrl) return vk != VK_TAB;   // the box has the keys (WM_CHAR does the typing)
    if (ctrl && vk == 'Z') { shift ? redo() : undo(); return true; }
    if (ctrl && vk == 'Y') { redo(); return true; }
    if (ctrl && vk == 'N') { chooseTemplate(true); return true; }
    if (ctrl && vk == 'D') { duplicateSymbol(); return true; }
    if (ctrl && vk == 'E') { exportFont(); return true; }
    if (ctrl && vk == 'F') { searchFocused_ = true; invalidate(); return true; }
    if (ctrl && vk == 'J') { combineSelected(glyph::Combine::Join); return true; }
    if (ctrl && vk == 'A' && !trace_.active) { selectAll(); return true; }
    if (ctrl) return false;
    if (trace_.active) {
        if (vk == VK_ESCAPE) { cancelTrace(); return true; }
        if (vk == VK_RETURN) { applyTrace(current() && current()->contours.empty()); return true; }
        return false;
    }
    if (vk == VK_ESCAPE) {
        if (!pen_.points.empty() || !lineDraft_.points.empty()) { pen_ = {}; lineDraft_ = {}; invalidate(); return true; }
        clearSelection();
        invalidate();
        return true;
    }
    if (vk == VK_RETURN && !pen_.points.empty()) { finishPen(); return true; }
    if (vk == VK_RETURN && !lineDraft_.points.empty()) { finishLine(false); return true; }
    if (vk == 'V') { tool_ = Tool::Select; invalidate(); return true; }
    if (vk == 'P') { tool_ = Tool::Pen; invalidate(); return true; }
    if (vk == 'L') { tool_ = Tool::Line; invalidate(); return true; }
    if (vk == 'R') { tool_ = Tool::Rect; invalidate(); return true; }
    if (vk == 'E') { tool_ = Tool::Ellipse; invalidate(); return true; }
    if (vk == 'H') { hole_ = !hole_; invalidate(); return true; }
    if (vk == 'G') { snap_ = !snap_; invalidate(); return true; }
    if (vk == '0') { view_ = 1; panX_ = panY_ = 0; invalidate(); return true; }
    if ((vk == VK_DELETE || vk == VK_BACK) && current()) {
        if (!pen_.points.empty()) { pen_.points.pop_back(); invalidate(); return true; }
        if (!lineDraft_.points.empty()) { lineDraft_.points.pop_back(); invalidate(); return true; }
        if (selPoint_.valid()) {
            remember();
            glyph::Glyph& g = *current();
            if (selPoint_.line) {
                auto& pts = g.lines[(size_t)selPoint_.contour].points;
                if (shift || pts.size() <= 2) g.lines.erase(g.lines.begin() + selPoint_.contour);
                else pts.erase(pts.begin() + selPoint_.point);
            } else {
                auto& pts = g.contours[(size_t)selPoint_.contour].points;
                if (shift || pts.size() <= 3) g.contours.erase(g.contours.begin() + selPoint_.contour);   // Shift: the whole outline
                else pts.erase(pts.begin() + selPoint_.point);
            }
            clearSelection();
            changed();
            return true;
        }
        if (hasPicked()) { deleteSelectedShapes(); return true; }
        return false;
    }
    if ((vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN) && current() && (selPoint_.valid() || hasPicked())) {
        remember();
        const double d = shift ? 10 : 1;
        const double dx = vk == VK_LEFT ? -d : vk == VK_RIGHT ? d : 0, dy = vk == VK_UP ? d : vk == VK_DOWN ? -d : 0;
        glyph::Glyph& g = *current();
        if (selPoint_.valid()) {
            auto& p = selPoint_.line ? g.lines[(size_t)selPoint_.contour].points[(size_t)selPoint_.point] : g.contours[(size_t)selPoint_.contour].points[(size_t)selPoint_.point];
            p.x += dx;
            p.y += dy;
        } else {
            for (int c : selShapes_)
                if (c >= 0 && c < (int)g.contours.size()) for (auto& p : g.contours[(size_t)c].points) { p.x += dx; p.y += dy; }
            for (int l : picked().lines)
                if (l >= 0 && l < (int)g.lines.size()) for (auto& p : g.lines[(size_t)l].points) { p.x += dx; p.y += dy; }
        }
        changed();
        return true;
    }
    return false;
}

// ------------------------------------------------------------------ export

void GlyphWindow::importMenu(float, float) {
    POINT pt;
    GetCursorPos(&pt);
    const UINT c = cjui::showMenu(hwnd(), {cjui::MenuItem::item(L"An SVG picture…", 1), cjui::MenuItem::item(L"Trace a scan or picture…", 2),
                                           cjui::MenuItem::sep(), cjui::MenuItem::item(L"A set (.nrglyph)…", 3)},
                                  pt, pal_);
    if (c == 1) importSvgFile();
    else if (c == 2) traceScan();
    else if (c == 3) importSet();
}

void GlyphWindow::exportMenu(float, float) {
    POINT pt;
    GetCursorPos(&pt);
    const bool has = current() != nullptr;
    const UINT c = cjui::showMenu(hwnd(), {cjui::MenuItem::heading(L"This symbol"), cjui::MenuItem::item(L"As an SVG picture…", 1, {}, has),
                                           cjui::MenuItem::item(L"As a PNG picture…", 2, {}, has), cjui::MenuItem::heading(L"The whole set"),
                                           cjui::MenuItem::item(L"As a font (.ttf)…", 3, L"Ctrl+E"), cjui::MenuItem::item(L"Every symbol as SVG pictures…", 4),
                                           cjui::MenuItem::item(L"Every symbol as PNG pictures…", 5)},
                                  pt, pal_);
    if (c == 1) exportSvg();
    else if (c == 2) exportPng();
    else if (c == 3) exportFont();
    else if (c == 4) exportAll(false);
    else if (c == 5) exportAll(true);
}

void GlyphWindow::exportSvg() {
    const glyph::Set* s = set();
    const glyph::Glyph* g = current();
    if (!s || !g) return;
    const COMDLG_FILTERSPEC types[] = {{L"SVG pictures", L"*.svg"}};
    std::wstring path;
    if (!fileDialog(hwnd(), true, L"Save the symbol as SVG", types, 1, L"svg", widen(glyph::slug(g->name)) + L".svg", path)) return;
    if (!writeAll(path, glyph::svg(*g, *s))) { flash(L"The SVG couldn't be saved there.", 5); return; }
    flash(L"Saved " + path.substr(path.find_last_of(L"\\/") + 1) + L".");
}

namespace {
// The PNG's height and ink, asked once: true to go on.
bool askPng(HWND owner, int& px, std::uint32_t& rgb) {
    std::wstring v = std::to_wstring(px);
    if (!cjui::askText(owner, L"PNG size", L"How tall, in pixels (the full height of a line: 512 is good for covers and websites, 64 for icons).", v, L"Next")) return false;
    px = std::clamp(_wtoi(v.c_str()), 8, 4096);
    const int c = cjui::choiceBox(owner, L"Its colour, on a clear background.", L"PNG colour", {L"Black", L"White"}, 0);
    if (c < 0) return false;
    rgb = c == 1 ? 0xFFFFFF : 0x000000;
    return true;
}
bool pickFolder(HWND owner, const wchar_t* title, std::wstring& out) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFileOpenDialog), reinterpret_cast<void**>(&dlg)))) return false;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(title);
    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        PWSTR p = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out = p; ok = true; CoTaskMemFree(p); }
        if (item) item->Release();
    }
    dlg->Release();
    return ok;
}
}  // namespace

void GlyphWindow::exportPng() {
    const glyph::Set* s = set();
    const glyph::Glyph* g = current();
    if (!s || !g) return;
    int px = 512;
    std::uint32_t rgb = 0;
    if (!askPng(hwnd(), px, rgb)) return;
    const COMDLG_FILTERSPEC types[] = {{L"PNG pictures", L"*.png"}};
    std::wstring path;
    if (!fileDialog(hwnd(), true, L"Save the symbol as PNG", types, 1, L"png", widen(glyph::slug(g->name)) + L".png", path)) return;
    if (!writeAll(path, glyph::png(*g, *s, px, rgb))) { flash(L"The PNG couldn't be saved there.", 5); return; }
    flash(L"Saved " + path.substr(path.find_last_of(L"\\/") + 1) + L".");
}

void GlyphWindow::exportAll(bool asPng) {
    const glyph::Set* s = set();
    if (!s || s->glyphs.empty()) return;
    int px = 512;
    std::uint32_t rgb = 0;
    if (asPng && !askPng(hwnd(), px, rgb)) return;
    std::wstring dir;
    if (!pickFolder(hwnd(), asPng ? L"A folder for the PNG pictures" : L"A folder for the SVG pictures", dir)) return;
    const auto names = glyph::fileNames(*s, asPng ? "png" : "svg");
    int saved = 0;
    for (size_t i = 0; i < s->glyphs.size(); ++i)
        if (writeAll(dir + L"\\" + widen(names[i]), asPng ? glyph::png(s->glyphs[i], *s, px, rgb) : glyph::svg(s->glyphs[i], *s))) ++saved;
    flash(L"Saved " + std::to_wstring(saved) + L" of " + std::to_wstring(s->glyphs.size()) + (asPng ? L" PNG pictures." : L" SVG pictures."), 6);
}

void GlyphWindow::exportFont() {
    const glyph::Set* s = set();
    if (!s) return;
    std::string err;
    const std::string font = glyph::ttf(*s, &err);
    if (font.empty()) { cjui::messageBox(hwnd(), widen("The font couldn't be made. " + err), L"Save as a font", MB_OK | MB_ICONWARNING); return; }
    const COMDLG_FILTERSPEC types[] = {{L"TrueType fonts", L"*.ttf"}};
    std::wstring path;
    if (!fileDialog(hwnd(), true, L"Save the set as a font", types, 1, L"ttf", widen(glyph::slug(s->name)) + L".ttf", path)) return;
    if (!writeAll(path, font)) { flash(L"The font couldn't be saved there.", 5); return; }
    flash(L"Saved " + path.substr(path.find_last_of(L"\\/") + 1) + L". Your NorthRay apps already have it; other programs need it installed.", 8);
}

// ------------------------------------------------------------------ drawing

void GlyphWindow::drawContours(const std::vector<glyph::Contour>& cs, Color c, bool fill, float width) {
    std::vector<std::vector<cjui::Gfx::PathPoint>> v;
    for (const auto& ct : cs) {
        std::vector<cjui::Gfx::PathPoint> one;
        for (const auto& p : ct.points) one.push_back({toX(p.x), toY(p.y), p.on});
        v.push_back(std::move(one));
    }
    if (!v.empty()) gfx_.path(v, c, fill, width);
}

void GlyphWindow::dashedRect(const Rect& r, Color c, float width) {
    auto dashes = [&](float x0, float y0, float x1, float y1) {
        const float len = std::hypot(x1 - x0, y1 - y0);
        const int n = std::max(1, (int)(len / 8));
        for (int i = 0; i < n; i += 2) {
            const float a = (float)i / n, b = std::min(1.0f, (float)(i + 1) / n);
            gfx_.line(x0 + (x1 - x0) * a, y0 + (y1 - y0) * a, x0 + (x1 - x0) * b, y0 + (y1 - y0) * b, c, width);
        }
    };
    dashes(r.x, r.y, r.right(), r.y);
    dashes(r.right(), r.y, r.right(), r.bottom());
    dashes(r.right(), r.bottom(), r.x, r.bottom());
    dashes(r.x, r.bottom(), r.x, r.y);
}

float GlyphWindow::chip(const std::string& id, float x, float y, const std::wstring& label, bool on, std::function<void()> act, const std::wstring& tip) {
    const float w = gfx_.measureWidth(label, Font::Small) + 20;
    const Rect b{x, y, w, 26};
    addHit(id, b, std::move(act));
    if (!tip.empty()) tooltip(id, tip);
    gfx_.fillRounded(b, 7, on ? pal_.ribbon.withAlpha(0.18f) : pal_.surface.withAlpha(0.5f + 0.5f * hoverAmount(id)));
    gfx_.strokeRounded(b, 7, on ? pal_.ribbon : pal_.rule);
    gfx_.text(label, b, Font::Small, pal_.ink, {Align::Center, false, false, true});
    if (focused(id)) focusRing(b);
    return w + 6;
}

void GlyphWindow::drawGlyph(const glyph::Glyph& g, const glyph::Set& s, const Rect& box, Color c) {
    const double emH = s.ascent + s.descent, emW = std::max(g.advance, 1.0);
    const float k = std::min(box.w / (float)emW, box.h / (float)emH);
    const float ox = box.x + (box.w - (float)emW * k) / 2, base = box.y + (box.h - (float)emH * k) / 2 + (float)s.ascent * k;
    std::vector<std::vector<cjui::Gfx::PathPoint>> cs;
    for (const auto& ct : glyph::outlines(g)) {
        std::vector<cjui::Gfx::PathPoint> v;
        for (const auto& p : ct.points) v.push_back({ox + (float)p.x * k, base - (float)p.y * k, p.on});
        cs.push_back(std::move(v));
    }
    if (!cs.empty()) gfx_.path(cs, c, true);
}

float GlyphWindow::drawGlyphAt(const glyph::Glyph& g, const glyph::Set& s, float x, float baseline, float em, Color c) {
    const float k = em / (float)std::max(1, s.ascent + s.descent);
    std::vector<std::vector<cjui::Gfx::PathPoint>> cs;
    for (const auto& ct : glyph::outlines(g)) {
        std::vector<cjui::Gfx::PathPoint> v;
        for (const auto& p : ct.points) v.push_back({x + (float)p.x * k, baseline - (float)p.y * k, p.on});
        cs.push_back(std::move(v));
    }
    if (!cs.empty()) gfx_.path(cs, c, true);
    return (float)g.advance * k;
}

void GlyphWindow::drawFrame(float W, float H) {
    drawTop({0, 0, W, kTopH});
    const Rect area{0, kTopH, W, H - kTopH};
    const Rect inner = beginZoomArea(area);
    drawSide({inner.x, inner.y, kSideW, inner.h});
    const float dw = std::min(kDetailsW, std::max(250.0f, inner.w * 0.26f));
    canvas_ = {inner.x + kSideW, inner.y, inner.w - kSideW - dw, inner.h};
    drawCanvas(canvas_);
    details_ = {inner.right() - dw, inner.y, dw, inner.h};
    drawDetails(details_);
    drawToast(inner);
    endZoomArea();
}

void GlyphWindow::drawTop(const Rect& r) {
    nr::nightSky(gfx_, r, 0, 0.9f, 23);
    nr::auroraBand(gfx_, {r.x, r.y, r.w, 3}, pal_.dark);
    gfx_.text(L"NorthRay Glyph", {r.x + 18, r.y, 200, r.h}, Font::Wordmark, nr::kNightInk, {Align::Left, false, false, true});
    float x = r.x + 210;
    auto topButton = [&](const std::string& id, const std::wstring& label, std::function<void()> act, const std::wstring& tip) {
        const float w = gfx_.measureWidth(label, Font::Small) + 24;
        const Rect b{x, r.y + 13, w, 30};
        addHit(id, b, std::move(act));
        tooltip(id, tip);
        const float hv = hoverAmount(id);
        gfx_.fillRounded(b, 8, nr::kNightInk.withAlpha(0.06f + 0.10f * hv));
        gfx_.text(label, b, Font::Small, nr::kNightInk, {Align::Center, false, false, true});
        if (focused(id)) focusRing(b);
        x += w + 8;
    };
    topButton("top:import", L"Import ▾", [this] { importMenu(0, 0); }, L"An SVG picture, a scan or photo to trace, or a set");
    topButton("top:export", L"Export ▾", [this] { exportMenu(0, 0); }, L"This symbol as SVG or PNG, the set as a font, or every symbol as pictures");
    if (back_) topButton("top:done", L"Done: back to Writing Studio", [this] { done(); }, L"Save now and go back to Writing Studio, where the symbol is already updated");
    const float right = r.right() - drawCaptionButtons(r, true) - 12;
    if (!status_.empty())
        gfx_.text(status_, {x + 8, r.y, std::max(0.0f, right - x - 8), r.h}, Font::Small, nr::kNightMuted, {Align::Right, false, true, true});
}

bool GlyphWindow::matches(const glyph::Set& s, const glyph::Glyph& g) const {
    if (search_.empty()) return true;
    auto low = [](std::wstring t) { for (auto& c : t) c = (wchar_t)towlower(c); return t; };
    const std::wstring q = low(search_);
    std::wstring hay = low(widen(g.name) + L" " + widen(g.description) + L" " + widen(s.name) + L" " + widen(glyph::kindLabel(g.kind)));
    for (const auto& t : g.tags) hay += L" " + low(widen(t));
    // Every word of the search somewhere in it.
    size_t i = 0;
    while (i < q.size()) {
        const size_t sp = std::min(q.find(L' ', i), q.size());
        const std::wstring word = q.substr(i, sp - i);
        if (!word.empty() && hay.find(word) == std::wstring::npos) return false;
        i = sp + 1;
    }
    return true;
}

void GlyphWindow::drawSearch(const Rect& r) {
    addHit("side:search", r, [this] { searchFocused_ = true; invalidate(); });
    gfx_.fillRounded(r, 8, pal_.surface);
    gfx_.strokeRounded(r, 8, searchFocused_ ? pal_.focus : pal_.rule, searchFocused_ ? 1.5f : 1.0f);
    const float cx = r.x + 15, cy = r.y + r.h / 2 - 1;
    gfx_.circle(cx, cy, 5, pal_.inkMuted, false, 1.4f);
    gfx_.line(cx + 3.6f, cy + 3.6f, cx + 7, cy + 7, pal_.inkMuted, 1.6f);
    const Rect tr{r.x + 28, r.y, r.w - 56, r.h};
    if (search_.empty()) gfx_.text(searchFocused_ ? L"" : L"Find symbols (Ctrl+F)", tr, Font::Small, pal_.inkFaint, {Align::Left, false, true, true});
    else gfx_.text(search_, tr, Font::Small, pal_.ink, {Align::Left, false, true, true});
    if (searchFocused_) {
        const float tw = search_.empty() ? 0 : std::min(tr.w, gfx_.measureWidth(search_, Font::Small));
        gfx_.line(tr.x + tw + 1, r.y + 8, tr.x + tw + 1, r.bottom() - 8, pal_.ink, 1.2f);
    }
    if (!search_.empty()) {
        const Rect x{r.right() - 26, r.y + 4, 22, r.h - 8};
        addHit("side:searchclear", x, [this] { search_.clear(); searchFocused_ = false; invalidate(); });
        tooltip("side:searchclear", L"Clear the search (Esc)");
        gfx_.text(L"×", x, Font::Body, pal_.inkMuted.mix(pal_.ink, hoverAmount("side:searchclear")), {Align::Center, false, false, true});
    }
}

void GlyphWindow::drawSide(const Rect& r) {
    gfx_.fill(r, pal_.sunken);
    gfx_.line(r.right() - 0.5f, r.y, r.right() - 0.5f, r.bottom(), pal_.rule);
    const float x = r.x + 14, w = r.w - 28;
    drawSearch({x, r.y + 12, w, 32});
    const Rect list{r.x, r.y + 52, r.w, r.h - 52};
    gfx_.pushClip(list);
    setHitClip(list);
    float y = list.y + 6 - sideScroll_;
    const float tile = 64, gap = 8;
    const int cols = std::max(1, (int)((w + gap) / (tile + gap)));
    auto tiles = [&](const glyph::Set& s, int si, const std::vector<int>& which, bool showSet) {
        for (size_t k = 0; k < which.size(); ++k) {
            const int i = which[k];
            const glyph::Glyph& g = s.glyphs[(size_t)i];
            const Rect t{x + (float)(k % cols) * (tile + gap), y + (float)(k / cols) * (tile + 22 + gap), tile, tile};
            const std::string id = "glyph:" + std::to_string(si) + ":" + std::to_string(i);
            addHit(id, {t.x, t.y, t.w, t.h + 20}, [this, si, i] { selectSymbol(si, i); });
            std::wstring tip = widen(g.name) + L"  ·  " + codeText(g.code);
            if (showSet) tip += L"  ·  in " + widen(s.name);
            if (!g.description.empty()) tip += L"\n“" + widen(g.description) + L"”";
            tooltip(id, tip);
            const bool on = si == cur_ && i == sel_;
            gfx_.fillRounded(t, 8, pal_.surface);
            gfx_.strokeRounded(t, 8, on ? pal_.ribbon : pal_.rule.mix(pal_.inkMuted, hoverAmount(id)), on ? 2.0f : 1.0f);
            drawGlyph(g, s, t.inset(8), pal_.ink);
            gfx_.text(widen(g.name), {t.x - 4, t.bottom() + 2, t.w + 8, 16}, Font::Small, pal_.inkMuted, {Align::Center, false, true, true});
            if (focused(id)) focusRing(t);
        }
        y += (float)((which.size() + cols - 1) / cols) * (tile + 22 + gap) + 4;
    };
    if (!search_.empty()) {
        // Results from every set.
        int found = 0;
        for (size_t si = 0; si < sets_.size(); ++si) {
            std::vector<int> which;
            for (size_t i = 0; i < sets_[si].glyphs.size(); ++i) if (matches(sets_[si], sets_[si].glyphs[i])) which.push_back((int)i);
            if (which.empty()) continue;
            found += (int)which.size();
            y += sectionLabel(x, y, w, widen(sets_[si].name));
            tiles(sets_[si], (int)si, which, true);
            y += 6;
        }
        if (!found) y += gfx_.text(L"No symbol's name, description or tags has “" + search_ + L"”.", {x, y, w, 60}, Font::Small, pal_.inkMuted) + 8;
    } else {
        y += sectionLabel(x, y, w, L"SETS");
        for (size_t i = 0; i < sets_.size(); ++i) {
            const std::string id = "set:" + std::to_string(i);
            const Rect rr{x - 6, y, w + 12, 30};
            addHit(id, rr, [this, i] { if ((int)i != cur_) selectSymbol((int)i, sets_[i].glyphs.empty() ? -1 : 0); });
            const bool on = (int)i == cur_;
            if (on || hoverAmount(id) > 0.01f) gfx_.fillRounded(rr, 8, on ? pal_.ribbon.withAlpha(0.14f) : pal_.surface.withAlpha(hoverAmount(id)));
            gfx_.text(widen(sets_[i].name), {rr.x + 10, rr.y, rr.w - 60, rr.h}, on ? Font::BodyStrong : Font::Body, pal_.ink, {Align::Left, false, true, true});
            gfx_.text(std::to_wstring(sets_[i].glyphs.size()), {rr.right() - 44, rr.y, 36, rr.h}, Font::Small, pal_.inkFaint, {Align::Right, false, false, true});
            if (focused(id)) focusRing(rr);
            y += 32;
            if (on) {   // its world (0.3): one of Writing Studio's, or every world's
                const std::wstring wl = L"World: " + (sets_[i].world.empty() ? std::wstring(L"every world") : widen(sets_[i].worldName.empty() ? sets_[i].world : sets_[i].worldName)) + L" ▾";
                linkButton("side:world", x + 4, y - 2, wl, [this] { chooseWorld(); });
                tooltip("side:world", L"A set for one of your worlds is offered first in that world's books; one for every world, in all of them");
                y += 34;
            }
        }
        y += 4;
        float bx = x;
        bx += linkButton("side:newset", bx, y, L"+ New set", [this] { newSet(); });
        if (set()) {
            bx += linkButton("side:renameset", bx, y, L"Rename…", [this] { renameSet(); });
            linkButton("side:delset", bx, y, L"Delete…", [this] { deleteSet(); });
        }
        y += 40;
        if (glyph::Set* s = set()) {
            y += sectionLabel(x, y, w, L"SYMBOLS");
            std::vector<int> all;
            for (size_t i = 0; i < s->glyphs.size(); ++i) all.push_back((int)i);
            tiles(*s, cur_, all, false);
            linkButton("side:newglyph", x, y, L"+ New symbol ▾", [this] { chooseTemplate(false); });
            tooltip("side:newglyph", L"A blank symbol, or one sized for a scene break, a line of text, a character icon or a chapter ornament   Ctrl+N");
            y += 44;
        }
    }
    sideContent_ = std::max(0.0f, y + sideScroll_ - list.bottom());
    clearHitClip();
    gfx_.popClip();
}

void GlyphWindow::drawCanvas(const Rect& r) {
    gfx_.fill(r, pal_.paper);
    glyph::Set* s = set();
    glyph::Glyph* g = current();
    // The tools, in rows that wrap when the window is narrow.
    float x = r.x + 12, y = r.y + 8;
    const float right = r.right() - 12;
    auto place = [&](float w) { if (x + w > right && x > r.x + 12) { x = r.x + 12; y += 32; } };
    {
        struct T { Tool t; const wchar_t* label; const wchar_t* key; };
        static const T tools[] = {{Tool::Select, L"Select", L"V"}, {Tool::Pen, L"Pen", L"P"}, {Tool::Line, L"Line", L"L"}, {Tool::Rect, L"Rectangle", L"R"},
                                  {Tool::Ellipse, L"Ellipse", L"E"}, {Tool::Polygon, L"Hexagon", L""}, {Tool::Star, L"Star", L""}};
        for (const T& t : tools) {
            const std::string id = std::string("tool:") + narrow(t.label);
            const float w = gfx_.measureWidth(t.label, Font::Small) + 20;
            place(w);
            x += chip(id, x, y, t.label, tool_ == t.t, [this, tt = t.t] { tool_ = tt; if (tt != Tool::Pen) pen_ = {}; if (tt != Tool::Line) lineDraft_ = {}; invalidate(); },
                      std::wstring(t.label) + (t.key[0] ? std::wstring(L"   ") + t.key : L""));
        }
        x += 8;
        auto toggle = [&](const std::string& id, const std::wstring& label, bool on, std::function<void()> act, const std::wstring& tip) {
            place(gfx_.measureWidth(label, Font::Small) + 20);
            x += chip(id, x, y, label, on, std::move(act), tip);
        };
        toggle("tool:hole", L"Cut a hole", hole_, [this] { hole_ = !hole_; invalidate(); }, L"The next shape or outline cuts a hole   H");
        toggle("tool:snap", L"Snap to grid", snap_, [this] { snap_ = !snap_; invalidate(); }, L"Points land on the grid (every 10 units)   G");
        // Joining what's picked, and outlining lines.
        x += 8;
        const bool two = selShapes_.size() >= 2;
        toggle("tool:join", L"Join", false, [this] { combineSelected(glyph::Combine::Join); }, two ? L"Make the picked shapes one   Ctrl+J" : L"Pick two or more shapes with Select (Shift+click), then join them");
        toggle("tool:cut", L"Cut out", false, [this] { combineSelected(glyph::Combine::CutOut); }, L"Take the picked shape on top (drawn last) out of the others");
        toggle("tool:overlap", L"Overlap", false, [this] { combineSelected(glyph::Combine::Overlap); }, L"Keep only where the picked shapes overlap");
        // Scaling what's picked (0.4): the handles, or a percentage.
        if (g && hasPicked())
            toggle("tool:scale", L"Scale\u2026", false, [this] { scalePicked(); },
                   L"Make what's picked bigger or smaller by a percentage. Or drag the handles round it: Shift keeps its shape, Alt scales from the middle");
        if (g && !g->lines.empty())
            toggle("tool:outline", L"Outline lines", false, [this] { outlineLines(selLine_ < 0); },
                   L"Turn the picked line (or every line) into a solid shape. Lines are outlined in the font anyway; this lets you edit their edges");
    }
    toolbarH_ = y + 34 - r.y;
    if (held_.active) toolbarH_ += drawHeld({r.x + 12, r.y + toolbarH_, r.w - 24, 0}) + 8;
    if (!s || !g) {
        gfx_.text(s ? L"Make a symbol with + New symbol." : L"Make a set with + New set.", r, Font::Body, pal_.inkMuted, {Align::Center, false, false, true});
        return;
    }
    layoutCanvas();
    const Rect body{r.x, r.y + toolbarH_, r.w, r.h - toolbarH_};
    gfx_.pushClip(body);
    // The em: grid, then the lines that matter (baseline, ascent, descent, the width).
    const float left = toX(0), rightX = toX(g->advance), top = toY(s->ascent), bottom = toY(-s->descent);
    gfx_.fill({left, top, rightX - left, bottom - top}, pal_.surface);
    // The guide: the traced picture, faded behind.
    if (!g->guide.file.empty() && g->guide.shown) {
        const std::wstring path = widen(guidesFolder() + "\\" + g->guide.file);
        const auto [iw, ih] = gfx_.imageSize(path);
        if (iw && ih) {
            const float gw = (float)g->guide.width * scale_, gh = gw * (float)ih / (float)iw;
            gfx_.drawImage(path, {toX(g->guide.x), toY(g->guide.y), gw, gh}, false, (float)g->guide.opacity);
        }
    }
    if (scale_ * 50 >= 8)
        for (int u = 0; u <= (int)g->advance; u += 50) gfx_.line(toX(u), top, toX(u), bottom, pal_.rule.withAlpha(u % 100 ? 0.35f : 0.7f));
    if (scale_ * 50 >= 8)
        for (int v = -s->descent; v <= s->ascent; v += 50) gfx_.line(left, toY(v), rightX, toY(v), pal_.rule.withAlpha(v % 100 ? 0.35f : 0.7f));
    gfx_.line(left - 20, toY(0), rightX + 20, toY(0), pal_.inkMuted, 1.5f);
    gfx_.line(left, top, rightX, top, pal_.inkFaint);
    gfx_.line(left, bottom, rightX, bottom, pal_.inkFaint);
    gfx_.line(rightX, top - 10, rightX, bottom + 10, pal_.ribbon, 1.5f);
    gfx_.text(L"baseline", {left - 80, toY(0) - 9, 56, 18}, Font::Small, pal_.inkFaint, {Align::Right, false});
    gfx_.text(L"width", {rightX + 6, top - 18, 60, 16}, Font::Small, pal_.ribbon, {Align::Left, false});
    // The template's frame: where a symbol of this kind is drawn.
    if (g->kind != glyph::Kind::Any) {
        const glyph::Frame f = glyph::frameOf(g->kind, s->ascent, s->descent);
        const Rect fr{toX(f.x), toY(f.y + f.h), (float)f.w * scale_, (float)f.h * scale_};
        dashedRect(fr, pal_.focus.withAlpha(0.7f));
        gfx_.text(widen(glyph::kindLabel(g->kind)), {fr.x, fr.y - 18, 260, 16}, Font::Small, pal_.focus, {Align::Left, false});
    }
    // Symmetry: its lines and centre.
    if (g->symmetry.active()) {
        const float cx = toX(g->symmetry.cx), cy = toY(g->symmetry.cy);
        const Color a = pal_.focus.withAlpha(0.55f);
        if (g->symmetry.mirror & 1) dashedRect({cx, top - 16, 0.01f, bottom - top + 32}, a);
        if (g->symmetry.mirror & 2) dashedRect({left - 16, cy, rightX - left + 32, 0.01f}, a);
        if (g->symmetry.radial > 1)
            for (int k = 0; k < g->symmetry.radial; ++k) {
                const double ang = 3.14159265358979 / 2 - 2 * 3.14159265358979 * k / g->symmetry.radial;
                const float len = std::max(rightX - left, bottom - top);
                gfx_.line(cx, cy, cx + (float)std::cos(ang) * len, cy - (float)std::sin(ang) * len, pal_.focus.withAlpha(0.25f));
            }
        gfx_.circle(cx, cy, 7, pal_.focus, false, 1.5f);
        gfx_.line(cx - 10, cy, cx + 10, cy, pal_.focus, 1.2f);
        gfx_.line(cx, cy - 10, cx, cy + 10, pal_.focus, 1.2f);
    }
    // The symbol, filled (symmetry's copies and lines included), and its outlines with their points.
    drawGlyph(*g, *s, {left, top, rightX - left, bottom - top}, pal_.ink.withAlpha(trace_.active ? 0.25f : 0.85f));
    for (int c : selShapes_)
        if (c >= 0 && c < (int)g->contours.size()) drawContours({g->contours[(size_t)c]}, pal_.ribbon, false, 2.5f);
    const std::vector<int> pickedLines = picked().lines;
    auto linePicked = [&](int l) { return std::find(pickedLines.begin(), pickedLines.end(), l) != pickedLines.end(); };
    for (size_t l = 0; l < g->lines.size(); ++l) {   // a line's middle, faint, so it reads as a line
        const glyph::Poly p = glyph::flattenOpen(g->lines[l].points, 1);
        for (size_t i = 0; i + 1 < p.size(); ++i)
            gfx_.line(toX(p[i].x), toY(p[i].y), toX(p[i + 1].x), toY(p[i + 1].y), linePicked((int)l) ? pal_.ribbon : pal_.paper.withAlpha(0.6f), linePicked((int)l) ? 2.0f : 1.0f);
    }
    auto handles = [&](const std::vector<glyph::Point>& pts, int index, bool isLine) {
        for (size_t i = 0; i < pts.size(); ++i) {   // a control point joined to its neighbours
            if (pts[i].on) continue;
            if (isLine && (i == 0 || i + 1 == pts.size())) continue;
            const auto& a = pts[(i + pts.size() - 1) % pts.size()];
            const auto& b = pts[(i + 1) % pts.size()];
            gfx_.line(toX(a.x), toY(a.y), toX(pts[i].x), toY(pts[i].y), pal_.ribbon.withAlpha(0.6f));
            gfx_.line(toX(pts[i].x), toY(pts[i].y), toX(b.x), toY(b.y), pal_.ribbon.withAlpha(0.6f));
        }
        for (size_t i = 0; i < pts.size(); ++i) {
            const float px = toX(pts[i].x), py = toY(pts[i].y);
            const bool sel = selPoint_.contour == index && selPoint_.point == (int)i && selPoint_.line == isLine;
            const Color fillC = sel ? pal_.ribbon : pal_.paper;
            if (pts[i].on) { gfx_.fill({px - 4, py - 4, 8, 8}, fillC); gfx_.stroke({px - 4, py - 4, 8, 8}, pal_.ribbon, 1.5f); }
            else gfx_.circle(px, py, sel ? 5.0f : 4.0f, sel ? pal_.ribbon : pal_.ribbon.withAlpha(0.9f), sel, 1.5f);
        }
    };
    if (!trace_.active) {
        for (size_t c = 0; c < g->contours.size(); ++c) handles(g->contours[c].points, (int)c, false);
        for (size_t l = 0; l < g->lines.size(); ++l) handles(g->lines[l].points, (int)l, true);
    }
    // What's picked: its box and the eight handles to scale it by (0.4).
    if (const auto hs = handleRects(); !hs.empty() && !movingShapes_) {
        const Rect box{hs[0].x + 5, hs[0].y + 5, hs[4].x - hs[0].x, hs[4].y - hs[0].y};
        dashedRect(box, pal_.ribbon.withAlpha(0.8f), 1.0f);
        for (int i = 0; i < 8; ++i) {
            const Rect h = hs[(size_t)i];
            gfx_.fill(h, i == scaleHandle_ ? pal_.ribbon : pal_.paper);
            gfx_.stroke(h, pal_.ribbon, 1.5f);
        }
    }
    // The box being dragged to pick (0.4): dashed for "wholly inside", solid with Alt for "touching".
    if (boxing_) {
        const Rect br{std::min(downX_, lastX_), std::min(downY_, lastY_), std::fabs(lastX_ - downX_), std::fabs(lastY_ - downY_)};
        gfx_.fill(br, pal_.ribbon.withAlpha(0.08f));
        if (GetKeyState(VK_MENU) & 0x8000) gfx_.stroke(br, pal_.ribbon, 1.2f);
        else dashedRect(br, pal_.ribbon, 1.2f);
    }
    // A trace being tried: its outlines over the faded drawing.
    if (trace_.active) {
        drawContours(trace_.result, pal_.ink.withAlpha(0.8f), true);
        drawContours(trace_.result, pal_.ribbon, false, 1.2f);
    }
    // The print check's findings, boxed.
    for (size_t i = 0; i < issues_.size(); ++i) {
        const auto& is = issues_[i];
        if (is.xMax <= is.xMin && is.yMax <= is.yMin) continue;
        const Rect b{toX(is.xMin) - 3, toY(is.yMax) - 3, (float)(is.xMax - is.xMin) * scale_ + 6, (float)(is.yMax - is.yMin) * scale_ + 6};
        dashedRect(b, pal_.live.withAlpha((int)i == hoverIssue_ ? 1.0f : 0.6f), (int)i == hoverIssue_ ? 2.0f : 1.2f);
    }
    // The outline being drawn, the line being drawn, and the shape being dragged.
    if (!pen_.points.empty()) {
        glyph::Contour show = pen_;
        if (tool_ == Tool::Pen) show.points.push_back({snapped(toU(lastX_)), snapped(toV(lastY_)), !(GetKeyState(VK_SHIFT) & 0x8000)});
        drawContours({show}, (hole_ ? pal_.live : pal_.ribbon).withAlpha(0.18f), true);
        for (size_t i = 0; i + 1 < show.points.size(); ++i)
            gfx_.line(toX(show.points[i].x), toY(show.points[i].y), toX(show.points[i + 1].x), toY(show.points[i + 1].y), pal_.ribbon.withAlpha(0.8f), 1.2f);
        for (const auto& p : pen_.points) {
            if (p.on) gfx_.fill({toX(p.x) - 3.5f, toY(p.y) - 3.5f, 7, 7}, pal_.ribbon);
            else gfx_.circle(toX(p.x), toY(p.y), 3.5f, pal_.ribbon, false, 1.5f);
        }
    }
    if (!lineDraft_.points.empty()) {
        glyph::Line show = lineDraft_;
        if (tool_ == Tool::Line) show.points.push_back({snapped(toU(lastX_)), snapped(toV(lastY_)), true});
        show.width = lineWidth_;
        show.round = lineRound_;
        drawContours(glyph::outlineLine(show), pal_.ribbon.withAlpha(0.35f), true);
        for (const auto& p : lineDraft_.points) {
            if (p.on) gfx_.fill({toX(p.x) - 3.5f, toY(p.y) - 3.5f, 7, 7}, pal_.ribbon);
            else gfx_.circle(toX(p.x), toY(p.y), 3.5f, pal_.ribbon, false, 1.5f);
        }
    }
    if (shaping_) {
        const glyph::Contour c = shapeContour();
        drawContours({c}, (hole_ ? pal_.live : pal_.ribbon).withAlpha(0.25f), true);
        drawContours({c}, pal_.ribbon, false, 1.5f);
    }
    gfx_.popClip();
    // What the tool does, at the foot.
    const wchar_t* hint =
        trace_.active ? L"Tracing: change how it reads the picture on the right, then Replace the drawing or Add to it. Esc cancels."
        : tool_ == Tool::Select ? L"Click a shape to pick it (Shift+click picks more), or drag a box round shapes to pick them (Alt: whatever it touches); "
                                  L"Ctrl+A picks everything. Drag what's picked to move it, or a handle round it to scale it (Shift keeps its shape, "
                                  L"Alt scales from the middle). Drag a point to move it; double-click a point to make it a curve's control point, "
                                  L"or a corner again. Delete removes what's picked. Arrow keys nudge it."
        : tool_ == Tool::Pen ? L"Click to place corners; Shift+click places a curve's control point. Click the first point, double-click or "
                               L"press Enter to close the outline. Backspace takes the last point back, Esc stops."
        : tool_ == Tool::Line ? L"Click to place the line's points (Shift+click for a curve). Double-click or Enter ends it; clicking its first point makes a loop. "
                                L"Its width and ends are on the right."
                              : L"Drag to draw the shape; Shift keeps it square. Cut a hole makes it a hole in the shapes under it.";
    gfx_.text(hint, {r.x + 16, r.bottom() - 46, r.w - 32, 40}, Font::Small, pal_.inkFaint, {Align::Center, true, true});
    gfx_.text(L"Ctrl+wheel zooms, Space+drag moves, 0 fits", {r.x + 12, r.y + toolbarH_ + 4, 300, 16}, Font::Small, pal_.inkFaint.withAlpha(0.8f), {Align::Left, false});
}

// The question a change to a symbol books use waits for: which books keep the old version (published ones come ticked).
float GlyphWindow::drawHeld(const Rect& r) {
    const float pad = 12;
    float y = r.y + pad;
    const float x = r.x + pad, w = r.w - 2 * pad;
    const std::wstring q = L"“" + widen(held_.glyphName) + L"” is used in " + std::to_wstring(held_.books.size()) +
                           (held_.books.size() == 1 ? L" book" : L" books") + L". Tick the ones that keep the old version; the rest get your change.";
    const float qh = gfx_.measureHeight(q, w, Font::Small);
    // Measure the chips' rows first, for the box behind them.
    float cx = x, rows = 1;
    for (const auto& b : held_.books) {
        const float cw = gfx_.measureWidth(widen(b.title) + (b.published ? L" (published)" : L""), Font::Small) + 46;
        if (cx + cw > x + w && cx > x) { cx = x; ++rows; }
        cx += cw + 6;
    }
    const float h = pad + qh + 8 + rows * 32 + 6 + 30 + pad;
    gfx_.fillRounded({r.x, r.y, r.w, h}, 10, pal_.surface);
    gfx_.strokeRounded({r.x, r.y, r.w, h}, 10, pal_.focus, 1.5f);
    gfx_.text(q, {x, y, w, qh + 2}, Font::Small, pal_.ink);
    y += qh + 8;
    cx = x;
    for (size_t i = 0; i < held_.books.size(); ++i) {
        const auto& b = held_.books[i];
        const std::wstring label = widen(b.title) + (b.published ? L" (published)" : L"");
        const float cw = gfx_.measureWidth(label, Font::Small) + 46;
        if (cx + cw > x + w && cx > x) { cx = x; y += 32; }
        const std::string id = "held:" + std::to_string(i);
        const Rect chipR{cx, y, cw, 26};
        addHit(id, chipR, [this, i] { if (i < held_.books.size()) { held_.books[i].keep = !held_.books[i].keep; invalidate(); } });
        gfx_.fillRounded(chipR, 7, b.keep ? pal_.ribbon.withAlpha(0.16f) : pal_.paper.withAlpha(0.6f + 0.4f * hoverAmount(id)));
        gfx_.strokeRounded(chipR, 7, b.keep ? pal_.ribbon : pal_.rule);
        const Rect box{cx + 8, y + 5, 16, 16};
        gfx_.strokeRounded(box, 3, pal_.inkMuted, 1.4f);
        if (b.keep) gfx_.fillRounded(box.inset(3.5f), 2, pal_.ribbon);
        gfx_.text(label, {cx + 30, y, cw - 34, 26}, Font::Small, pal_.ink, {Align::Left, false, true, true});
        if (focused(id)) focusRing(chipR);
        cx += cw + 6;
    }
    y += 32 + 6;
    float bx = x;
    bx += linkButton("held:save", bx, y, L"Save the change", [this] { finishHeld(); });
    gfx_.text(L"Until then it's saved here but not in Writing Studio. Ctrl+Z undoes it.", {bx + 6, y, std::max(0.0f, x + w - bx - 6), 28}, Font::Small, pal_.inkMuted,
              {Align::Left, false, true, true});
    return h;
}

// Where it's used: the books Writing Studio says use this symbol, each keeping its own copy or following Glyph.
float GlyphWindow::drawUsage(float x, float y, float w, const glyph::Glyph& g, const glyph::Set& s) {
    y += sectionLabel(x, y, w, L"WHERE IT'S USED");
    if (usageStamp_.empty()) {
        return y + gfx_.text(L"Open Writing Studio once and it lists here the books using each symbol.", {x, y, w, 60}, Font::Small, pal_.inkFaint) + 14;
    }
    const std::string font = glyph::fontFileOf(s);
    const auto books = glyph::booksUsing(usage_, font, g.code);
    if (books.empty()) return y + gfx_.text(L"No book uses it yet.", {x, y, w, 40}, Font::Small, pal_.inkFaint) + 14;
    for (const auto* b : books) {
        const bool keeps = b->keeps(font);
        y += gfx_.text(widen(b->title) + (b->published ? L"  (published)" : L""), {x, y, w, 40}, Font::SmallStrong, pal_.ink) + 2;
        y += gfx_.text(keeps ? L"Keeps its own copy: your changes don't reach it." : L"Follows Glyph: it gets your changes.", {x, y, w, 40}, Font::Small, pal_.inkMuted) + 2;
        const std::string id = "use:" + b->id;
        linkButton(id, x, y, keeps ? L"Follow Glyph" : L"Keep its copy", [this, bid = b->id, font, keep = !keeps] {
            std::string err;
            if (!glyph::sendRequests({{bid, font, keep}}, folder_, &err)) { flash(widen(err), 5); return; }
            for (auto& ub : usage_.books)
                if (ub.id == bid) {
                    if (keep && !ub.keeps(font)) ub.kept.push_back(font);
                    if (!keep) ub.kept.erase(std::remove(ub.kept.begin(), ub.kept.end(), font), ub.kept.end());
                }
            flash(keep ? L"That book keeps the version it has now (the whole set)." : L"That book follows Glyph again: it gets the current version.", 6);
            invalidate();
        });
        tooltip(id, keeps ? L"It gets the current version of the set, and later changes" : L"It keeps this set as it is now; later changes don't reach it");
        y += 38;
    }
    return y + 6;
}

// ---- the details panel (scrolls)

float GlyphWindow::drawTraceDetails(float x, float y, float w) {
    y += sectionLabel(x, y, w, L"TRACE THE PICTURE");
    y += gfx_.text(L"The picture is read as ink and paper. Change these until the outlines match it, then keep them.", {x, y, w, 60}, Font::Small, pal_.inkMuted) + 10;
    auto row = [&](const std::string& id, const std::wstring& label, const std::wstring& value, std::function<void()> less, std::function<void()> more) {
        gfx_.text(label, {x, y, w * 0.55f, 26}, Font::Small, pal_.ink, {Align::Left, false, false, true});
        gfx_.text(value, {x + w * 0.5f, y, 44, 26}, Font::Body, pal_.ink, {Align::Right, false, false, true});
        float bx = x + w * 0.5f + 50;
        bx += linkButton(id + "-", bx, y, L"−", std::move(less));
        linkButton(id + "+", bx, y, L"+", std::move(more));
        y += 34;
    };
    glyph::TraceOptions& o = trace_.opt;
    row("tr:ink", L"Ink is darker than", std::to_wstring(o.threshold), [this] { trace_.opt.threshold = std::max(1, trace_.opt.threshold - 8); runTrace(); },
        [this] { trace_.opt.threshold = std::min(254, trace_.opt.threshold + 8); runTrace(); });
    linkButton("tr:auto", x, y - 4, L"Best guess", [this] { trace_.opt.threshold = glyph::autoThreshold(trace_.gray); runTrace(); });
    y += 30;
    row("tr:smooth", L"Smoothness", std::to_wstring((int)o.smooth), [this] { trace_.opt.smooth = std::max(1.0, trace_.opt.smooth - 1); runTrace(); },
        [this] { trace_.opt.smooth = std::min(15.0, trace_.opt.smooth + 1); runTrace(); });
    row("tr:speck", L"Ignore marks under (pixels)", std::to_wstring((int)o.speck), [this] { trace_.opt.speck = std::max(0.0, trace_.opt.speck - 1); runTrace(); },
        [this] { trace_.opt.speck = std::min(80.0, trace_.opt.speck + 1); runTrace(); });
    {
        const std::string id = "tr:invert";
        const Rect hit{x, y, w, 26};
        addHit(id, hit, [this] { trace_.opt.invert = !trace_.opt.invert; runTrace(); });
        const Rect cb{x, y + 4, 18, 18};
        gfx_.strokeRounded(cb, 3, pal_.inkMuted.mix(pal_.ink, hoverAmount(id)), 1.5f);
        if (o.invert) gfx_.fillRounded(cb.inset(4), 2, pal_.ribbon);
        gfx_.text(L"Light ink on a dark ground", {x + 28, y, w - 28, 26}, Font::Small, pal_.ink, {Align::Left, false, false, true});
        y += 34;
    }
    y += gfx_.text(std::to_wstring(trace_.result.size()) + (trace_.result.size() == 1 ? L" outline, " : L" outlines, ") + std::to_wstring(trace_.points) + L" points.",
                   {x, y, w, 20}, Font::Small, pal_.inkMuted) + 12;
    float bx = x;
    const bool empty = current() && current()->contours.empty() && current()->lines.empty();
    bx += linkButton("tr:replace", bx, y, empty ? L"Keep it" : L"Replace the drawing", [this] { applyTrace(true); });
    if (!empty) linkButton("tr:add", bx, y, L"Add to it", [this] { applyTrace(false); });
    y += 36;
    linkButton("tr:cancel", x, y, L"Cancel", [this] { cancelTrace(); });
    return y + 40;
}

float GlyphWindow::drawPreviews(float x, float y, float w, const glyph::Glyph& g, const glyph::Set& s) {
    y += sectionLabel(x, y, w, L"HOW IT LOOKS");
    auto note = [&](const std::wstring& t) { y += gfx_.text(t, {x, y, w, 40}, Font::Small, pal_.inkFaint) + 4; };
    // In a line of text: the book face at reading size, the symbol at the text's size on its baseline.
    {
        note(L"In a line of text");
        const Rect page{x, y, w, 34};
        gfx_.fillRounded(page, 6, Color{1, 1, 1, 1});
        const float base = y + 22, size = 15;
        float tx = x + 10;
        const std::wstring a = L"The tide turned", b = L"and the lamps were lit.";
        const Color ink{0.1f, 0.1f, 0.12f, 1};
        gfx_.text(a, {tx, base - 17, w, 22}, Font::Serif, ink, {Align::Left, false});
        tx += gfx_.measureWidth(a, Font::Serif) + 4;
        tx += drawGlyphAt(g, s, tx, base, size, ink) + 4;
        gfx_.text(b, {tx, base - 17, std::max(0.0f, x + w - tx), 22}, Font::Serif, ink, {Align::Left, false, true});
        y += 42;
    }
    // As a scene break: between paragraphs, centred, at the text's size.
    {
        note(L"As a scene break");
        const Rect page{x, y, w, 70};
        gfx_.fillRounded(page, 6, Color{1, 1, 1, 1});
        const Color bar{0.80f, 0.80f, 0.82f, 1}, ink{0.1f, 0.1f, 0.12f, 1};
        gfx_.fill({x + 12, y + 10, w - 24, 4}, bar);
        gfx_.fill({x + 12, y + 18, w * 0.6f, 4}, bar);
        const float em = 15, gw = (float)g.advance / (s.ascent + s.descent) * em;
        drawGlyphAt(g, s, x + (w - gw) / 2, y + 42, em, ink);
        gfx_.fill({x + 22, y + 54, w - 34, 4}, bar);
        gfx_.fill({x + 12, y + 62, w - 24, 4}, bar);
        y += 78;
    }
    // As icons.
    {
        note(L"As icons: 16, 24 and 48 pixels");
        float px = x;
        for (float size : {16.0f, 24.0f, 48.0f}) {
            const float bw = size * (float)std::max(0.4, g.advance / (s.ascent + s.descent));
            drawGlyph(g, s, {px, y + 48 - size, bw, size}, pal_.ink);
            px += bw + 16;
        }
        y += 58;
    }
    // In print, at the size the check uses, drawn true to size (at the screen's own scale).
    {
        const double pt = checkSizeOf(g);
        wchar_t b[96];
        swprintf(b, 96, L"On paper at %g pt (its true size when Windows' display scale is right)", pt);
        note(b);
        const float em = (float)(pt * 96.0 / 72.0) / std::max(0.25f, contentZoom());
        const Rect page{x, y, w, em * 2 + 12};
        gfx_.fillRounded(page, 6, Color{1, 1, 1, 1});
        drawGlyphAt(g, s, x + 12, y + 6 + em * 1.4f, em, Color{0, 0, 0, 1});
        y += page.h + 8;
    }
    // In ebooks: the reader's light, sepia and night pages. One colour: it takes the text's.
    {
        note(L"In an ebook: light, sepia and night pages");
        struct P { Color bg, ink; };
        const P pages[] = {{{1, 1, 1, 1}, {0.1f, 0.1f, 0.12f, 1}}, {{0.96f, 0.93f, 0.85f, 1}, {0.36f, 0.27f, 0.2f, 1}}, {{0.07f, 0.07f, 0.08f, 1}, {0.85f, 0.85f, 0.85f, 1}}};
        const float pw = (w - 12) / 3;
        for (int i = 0; i < 3; ++i) {
            const Rect pr{x + i * (pw + 6), y, pw, 44};
            gfx_.fillRounded(pr, 6, pages[i].bg);
            const float em = 22, gw = (float)g.advance / (s.ascent + s.descent) * em;
            drawGlyphAt(g, s, pr.x + (pr.w - gw) / 2, pr.y + 30, em, pages[i].ink);
        }
        y += 50;
        note(L"Symbols are one colour: they take the text's colour, so they match the page and print in black.");
    }
    return y + 8;
}

float GlyphWindow::drawCheck(float x, float y, float w, const glyph::Glyph& g) {
    y += sectionLabel(x, y, w, L"PRINT CHECK");
    {
        wchar_t b[64];
        swprintf(b, 64, L"At %g pt", checkSizeOf(g));
        gfx_.text(b, {x, y, w * 0.5f, 26}, Font::Small, pal_.ink, {Align::Left, false, false, true});
        float bx = x + w * 0.5f;
        bx += linkButton("ck:less", bx, y, L"−", [this] { if (current()) { checkSize_ = std::max(4.0, checkSizeOf(*current()) - 1); runCheck(); invalidate(); } });
        bx += linkButton("ck:more", bx, y, L"+", [this] { if (current()) { checkSize_ = std::min(72.0, checkSizeOf(*current()) + 1); runCheck(); invalidate(); } });
        if (checkSize_ > 0) linkButton("ck:usual", bx, y, L"Usual", [this] { checkSize_ = 0; runCheck(); invalidate(); });
        tooltip("ck:less", L"The smallest size it will be printed at");
        y += 32;
        swprintf(b, 64, L"Thinnest line that prints: %g pt", minLine_);
        gfx_.text(b, {x, y, w * 0.72f, 26}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
        bx = x + w * 0.72f;
        bx += linkButton("ck:minless", bx, y, L"−", [this] { minLine_ = std::max(0.05, std::round((minLine_ - 0.05) * 100) / 100); saveSettings(); runCheck(); invalidate(); });
        linkButton("ck:minmore", bx, y, L"+", [this] { minLine_ = std::min(2.0, std::round((minLine_ + 0.05) * 100) / 100); saveSettings(); runCheck(); invalidate(); });
        tooltip("ck:minless", L"0.25 pt is a common rule of thumb; your printer may ask for more");
        y += 34;
    }
    hoverIssue_ = -1;
    if (!pen_.points.empty() || !lineDraft_.points.empty()) {
        gfx_.circle(x + 4, y + 8, 3.5f, pal_.live, true);
        y += gfx_.text(L"An outline you're drawing isn't finished: click its first point to close it, or press Enter.", {x + 14, y, w - 18, 60}, Font::Small, pal_.ink) + 8;
    }
    if (issues_.empty()) {
        y += gfx_.text(L"Nothing to worry about at this size.", {x, y, w, 40}, Font::Small, pal_.inkMuted) + 8;
    } else {
        for (size_t i = 0; i < issues_.size(); ++i) {
            const std::string id = "issue:" + std::to_string(i);
            const float th = gfx_.measureHeight(widen(issues_[i].text), w - 18, Font::Small);
            const Rect hit{x - 4, y - 2, w + 8, th + 6};
            addHit(id, hit, [] {});
            if (hoverAmount(id) > 0.3f) hoverIssue_ = (int)i;
            gfx_.circle(x + 4, y + 8, 3.5f, pal_.live, true);
            y += gfx_.text(widen(issues_[i].text), {x + 14, y, w - 18, th + 4}, Font::Small, pal_.ink) + 8;
        }
        y += gfx_.text(L"Point at one to see where it is, boxed on the symbol.", {x, y, w, 40}, Font::Small, pal_.inkFaint) + 6;
    }
    return y + 8;
}

void GlyphWindow::drawDetails(const Rect& r) {
    gfx_.fill(r, pal_.sunken);
    gfx_.line(r.x + 0.5f, r.y, r.x + 0.5f, r.bottom(), pal_.rule);
    glyph::Set* s = set();
    glyph::Glyph* g = current();
    if (!s || !g) return;
    gfx_.pushClip(r);
    setHitClip(r);
    const float x = r.x + 16, w = r.w - 32;
    float y = r.y + 16 - detailsScroll_;
    if (trace_.active) {
        y = drawTraceDetails(x, y, w);
    } else {
        y += sectionLabel(x, y, w, L"SYMBOL");
        y += gfx_.text(widen(g->name), {x, y, w, 60}, Font::Heading, pal_.ink) + 4;
        gfx_.text(codeText(g->code) + (g->code >= 0xE000 && g->code <= 0xF8FF ? L"  (private)" : L"") +
                      (g->kind != glyph::Kind::Any ? L"  ·  " + widen(glyph::kindLabel(g->kind)) : L""),
                  {x, y, w, 18}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
        y += 26;
        if (const std::wstring clash = clashOf(*g); !clash.empty()) y += gfx_.text(clash, {x, y, w, 100}, Font::Small, pal_.live) + 8;
        float bx = x;
        bx += linkButton("det:rename", bx, y, L"Rename…", [this] { renameSymbol(); });
        linkButton("det:code", bx, y, L"Character…", [this] { changeCharacter(); });
        y += 34;
        // Said aloud as, and tags.
        y += gfx_.text(g->description.empty() ? L"Not described yet: ebooks can't say what it is." : L"Said aloud as “" + widen(g->description) + L"”",
                       {x, y, w, 60}, Font::Small, g->description.empty() ? pal_.inkFaint : pal_.ink) + 4;
        std::wstring tags;
        for (size_t i = 0; i < g->tags.size(); ++i) tags += (i ? L", " : L"") + widen(g->tags[i]);
        if (!tags.empty()) y += gfx_.text(L"Tags: " + tags, {x, y, w, 60}, Font::Small, pal_.inkMuted) + 4;
        bx = x;
        bx += linkButton("det:describe", bx, y + 2, L"Describe…", [this] { describeSymbol(); });
        tooltip("det:describe", L"What a screen reader says for it in an ebook");
        linkButton("det:tags", bx, y + 2, L"Tags…", [this] { tagSymbol(); });
        y += 38;
        y = drawUsage(x, y, w, *g, *s);
        bx = x;
        bx += linkButton("det:copy", bx, y, L"Copy", [this] {
            // The character, to paste into Writing Studio, Capture's text or anywhere the font is.
            const glyph::Glyph* cg = current();
            if (!cg || !OpenClipboard(hwnd())) return;
            const std::wstring t = widen(glyph::utf8(cg->code));
            EmptyClipboard();
            if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (t.size() + 1) * sizeof(wchar_t))) {
                memcpy(GlobalLock(h), t.c_str(), (t.size() + 1) * sizeof(wchar_t));
                GlobalUnlock(h);
                SetClipboardData(CF_UNICODETEXT, h);
            }
            CloseClipboard();
            flash(L"Copied. Paste it into Writing Studio or a Capture text; it shows wherever this set's font is used.", 6);
        });
        tooltip("det:copy", L"Copy its character, to paste into your writing or a Capture text");
        bx += linkButton("det:dup", bx, y, L"Duplicate", [this] { duplicateSymbol(); });
        linkButton("det:del", bx, y, L"Delete", [this] { deleteSymbol(); });
        y += 40;
        y += sectionLabel(x, y, w, L"WIDTH");
        {
            wchar_t b[32];
            swprintf(b, 32, L"%d units", (int)std::lround(g->advance));
            gfx_.text(b, {x, y, 90, 26}, Font::Body, pal_.ink, {Align::Left, false, false, true});
            float wx = x + 92;
            wx += linkButton("det:narrow", wx, y, L"−", [this] { if (current()) { remember(); current()->advance = std::max(0.0, current()->advance - 50); changed(); } });
            wx += linkButton("det:wide", wx, y, L"+", [this] { if (current()) { remember(); current()->advance += 50; changed(); } });
            linkButton("det:fit", wx, y, L"Fit", [this] { fitWidth(); });
            tooltip("det:fit", L"The width of the shape with a little room either side");
        }
        y += 40;
        y += sectionLabel(x, y, w, L"TURN");
        bx = x;
        bx += linkButton("det:fliph", bx, y, L"Flip across", [this] { flip(true); });
        linkButton("det:flipv", bx, y, L"Flip upside down", [this] { flip(false); });
        y += 44;
        // Symmetry.
        y += sectionLabel(x, y, w, L"SYMMETRY");
        {
            const int m = g->symmetry.mirror;
            float cx = x;
            const wchar_t* names[] = {L"Off", L"Across", L"Upside down", L"Both"};
            for (int i = 0; i < 4; ++i) {
                const float cw = gfx_.measureWidth(names[i], Font::Small) + 20;
                if (cx + cw > x + w && cx > x) { cx = x; y += 32; }
                cx += chip("sym:m" + std::to_string(i), cx, y, names[i], m == i, [this, i] { setMirror(i); },
                           i == 1 ? L"Draw the left or right half; Glyph mirrors it" : i == 2 ? L"Draw the top or bottom half; Glyph mirrors it" : i == 3 ? L"Draw a quarter" : L"No mirroring");
            }
            y += 34;
            wchar_t b[48];
            swprintf(b, 48, g->symmetry.radial > 1 ? L"Repeated %d times round" : L"Not repeated round", g->symmetry.radial);
            gfx_.text(b, {x, y, w * 0.62f, 26}, Font::Small, pal_.ink, {Align::Left, false, true, true});
            float rx = x + w * 0.64f;
            rx += linkButton("sym:less", rx, y, L"−", [this] { if (current()) setRadial(current()->symmetry.radial - 1); });
            linkButton("sym:more", rx, y, L"+", [this] { if (current()) setRadial(current()->symmetry.radial < 2 ? 3 : current()->symmetry.radial + 1); });
            tooltip("sym:more", L"Copies round the centre, like petals or a star: draw one and Glyph turns it round");
            y += 32;
            if (g->symmetry.active()) {
                y += gfx_.text(L"Drag the centre (the cross on the canvas) with Select to move it.", {x, y, w, 40}, Font::Small, pal_.inkFaint) + 6;
                bx = x;
                bx += linkButton("sym:centre", bx, y, L"Centre it", [this] { centreSymmetry(); });
                linkButton("sym:finish", bx, y, L"Make it plain shapes", [this] { finishSymmetry(); });
                tooltip("sym:finish", L"Join the drawing and its copies into shapes you can edit point by point (the copies stop following the drawing)");
                y += 38;
            }
        }
        // Lines.
        if (tool_ == Tool::Line || !g->lines.empty()) {
            y += sectionLabel(x, y, w, L"LINES");
            const bool picked = selLine_ >= 0 && selLine_ < (int)g->lines.size();
            const double lw = picked ? g->lines[(size_t)selLine_].width : lineWidth_;
            wchar_t b[64];
            swprintf(b, 64, picked ? L"This line: %d units wide" : L"New lines: %d units wide", (int)std::lround(lw));
            gfx_.text(b, {x, y, w * 0.68f, 26}, Font::Small, pal_.ink, {Align::Left, false, true, true});
            float lx = x + w * 0.7f;
            auto setWidth = [this](double d) {
                glyph::Glyph* cg = current();
                if (cg && selLine_ >= 0 && selLine_ < (int)cg->lines.size()) {
                    remember();
                    cg->lines[(size_t)selLine_].width = std::clamp(cg->lines[(size_t)selLine_].width + d, 2.0, 400.0);
                    changed();
                } else {
                    lineWidth_ = std::clamp(lineWidth_ + d, 2.0, 400.0);
                    saveSettings();
                    invalidate();
                }
            };
            lx += linkButton("ln:less", lx, y, L"−", [setWidth] { setWidth(-5); });
            linkButton("ln:more", lx, y, L"+", [setWidth] { setWidth(5); });
            y += 32;
            const bool round = picked ? g->lines[(size_t)selLine_].round : lineRound_;
            float cx = x;
            cx += chip("ln:round", cx, y, L"Round ends", round, [this, picked] {
                if (picked && current()) { remember(); current()->lines[(size_t)selLine_].round = true; changed(); } else { lineRound_ = true; invalidate(); }
            });
            chip("ln:square", cx, y, L"Square ends", !round, [this, picked] {
                if (picked && current()) { remember(); current()->lines[(size_t)selLine_].round = false; changed(); } else { lineRound_ = false; invalidate(); }
            });
            y += 34;
            if (!g->lines.empty()) {
                linkButton("ln:outline", x, y, picked ? L"Outline this line" : L"Outline every line", [this, picked] { outlineLines(!picked); });
                y += 38;
            }
        }
        // The guide.
        if (!g->guide.file.empty()) {
            y += sectionLabel(x, y, w, L"GUIDE");
            bx = x;
            bx += linkButton("gd:show", bx, y, g->guide.shown ? L"Hide" : L"Show", [this] { if (current()) { remember(); current()->guide.shown = !current()->guide.shown; changed(); } });
            bx += linkButton("gd:fainter", bx, y, L"Fainter", [this] { if (current()) { remember(); current()->guide.opacity = std::max(0.05, current()->guide.opacity - 0.1); changed(); } });
            linkButton("gd:stronger", bx, y, L"Stronger", [this] { if (current()) { remember(); current()->guide.opacity = std::min(1.0, current()->guide.opacity + 0.1); changed(); } });
            y += 34;
            bx = x;
            bx += linkButton("gd:retrace", bx, y, L"Trace again…", [this] { retraceGuide(); });
            linkButton("gd:remove", bx, y, L"Remove", [this] { if (current()) { remember(); current()->guide = {}; changed(); } });
            y += 40;
        }
        y = drawPreviews(x, y, w, *g, *s);
        y = drawCheck(x, y, w, *g);
        y += sectionLabel(x, y, w, L"IN YOUR APPS");
        y += gfx_.text(L"Saved as you draw into the shared symbols folder. Writing Studio offers them as symbols and scene break marks, "
                       L"prints them in books and says their descriptions in ebooks; Capture offers them in text. The font's name is “" +
                           widen(glyph::familyName(*s)) + L"”.",
                       {x, y, w, 140}, Font::Small, pal_.inkMuted) + 8;
        if (const auto p = glyph::problems(*s); !p.empty()) y += gfx_.text(widen(p.front()), {x, y, w, 60}, Font::Small, pal_.live) + 8;

    }
    detailsContent_ = std::max(0.0f, y + detailsScroll_ - r.bottom() + 16);
    detailsScroll_ = std::min(detailsScroll_, detailsContent_);
    clearHitClip();
    gfx_.popClip();
}

}  // namespace nrg
