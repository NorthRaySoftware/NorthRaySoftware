#include "glyph_window.hpp"

#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"
#include "cjui/northray.hpp"
#include "resource.h"
#include "version.hpp"

#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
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
constexpr UINT_PTR kSaveTimer = 1;
constexpr float kTopH = 56, kSideW = 248, kDetailsW = 280;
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

bool GlyphWindow::create(HINSTANCE inst, int show) {
    cjui::WindowSpec spec;
    spec.instance = inst;
    spec.className = kClassName;
    spec.title = L"NorthRay Glyph";
    spec.iconId = IDI_APP;
    spec.width = 1240;
    spec.height = 800;
    spec.minWidth = 900;
    spec.minHeight = 560;
    spec.show = show;
    spec.customFrame = true;
    spec.captionHeight = kTopH;
    setCalmControls(true);
    applyTheme();
    if (!createWindow(spec)) return false;
    folder_ = symbolsFolder();
    loadSets();
    return true;
}

void GlyphWindow::applyTheme() { applyPalette(nr::palette(cjui::systemPrefersDark())); }
void GlyphWindow::onSystemThemeChanged() { applyTheme(); invalidate(); }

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
        g.contours.push_back(glyph::star(500, 330, 330, 130, 5));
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
    newSymbol();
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
    if (cjui::messageBox(hwnd(), L"Delete “" + widen(s->name) + L"” and its " + std::to_wstring(s->glyphs.size()) +
                                     L" symbols? Your other apps stop showing them. Books already typeset keep what they printed.",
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
    sets_.push_back(*s);
    savedNames_.push_back({});
    cur_ = (int)sets_.size() - 1;
    sel_ = s->glyphs.empty() ? -1 : 0;
    undo_.clear();
    redo_.clear();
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
    status_ = L"Saving…";
    SetTimer(hwnd(), kSaveTimer, 700, nullptr);
    invalidate();
}

void GlyphWindow::onTimer(UINT_PTR id) {
    if (id != kSaveTimer) return;
    KillTimer(hwnd(), kSaveTimer);
    bool ok = true;
    std::string err;
    for (size_t i = 0; i < sets_.size(); ++i) {
        // A renamed set: its old files go first, so the apps don't list it twice.
        if (!savedNames_[i].empty() && glyph::slug(savedNames_[i]) != glyph::slug(sets_[i].name)) glyph::unpublish(savedNames_[i], folder_);
        if (glyph::publish(sets_[i], folder_, &err)) savedNames_[i] = sets_[i].name;
        else ok = false;
    }
    status_ = ok ? L"Saved. Writing Studio and Capture have these symbols." : L"Not saved: " + widen(err);
    useOwnFonts();
    invalidate();
}

void GlyphWindow::undo() {
    glyph::Set* s = set();
    if (!s || undo_.empty()) return;
    redo_.push_back(*s);
    *s = undo_.back();
    undo_.pop_back();
    if (sel_ >= (int)s->glyphs.size()) sel_ = (int)s->glyphs.size() - 1;
    selPoint_ = {};
    changed();
}

void GlyphWindow::redo() {
    glyph::Set* s = set();
    if (!s || redo_.empty()) return;
    undo_.push_back(*s);
    *s = redo_.back();
    redo_.pop_back();
    if (sel_ >= (int)s->glyphs.size()) sel_ = (int)s->glyphs.size() - 1;
    selPoint_ = {};
    changed();
}

void GlyphWindow::newSymbol() {
    glyph::Set* s = set();
    if (!s) return;
    const std::uint32_t code = glyph::nextCode(*s);
    if (!code) { flash(L"This set has used every private-use character. Start another set.", 6); return; }
    remember();
    glyph::Glyph g;
    g.name = "Symbol " + std::to_string(s->glyphs.size() + 1);
    g.code = code;
    g.advance = s->unitsPerEm;
    s->glyphs.push_back(g);
    sel_ = (int)s->glyphs.size() - 1;
    selPoint_ = {};
    pen_ = {};
    tool_ = Tool::Pen;
    changed();
}

void GlyphWindow::duplicateSymbol() {
    glyph::Set* s = set();
    glyph::Glyph* g = current();
    if (!s || !g) return;
    const std::uint32_t code = glyph::nextCode(*s);
    if (!code) return;
    remember();
    glyph::Glyph copy = *g;
    copy.name += " (copy)";
    copy.code = code;
    s->glyphs.insert(s->glyphs.begin() + sel_ + 1, copy);
    ++sel_;
    changed();
}

void GlyphWindow::deleteSymbol() {
    glyph::Set* s = set();
    if (!s || !current()) return;
    remember();
    const std::wstring name = widen(current()->name);
    s->glyphs.erase(s->glyphs.begin() + sel_);
    if (sel_ >= (int)s->glyphs.size()) sel_ = (int)s->glyphs.size() - 1;
    selPoint_ = {};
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

// ------------------------------------------------------------------ the canvas

void GlyphWindow::layoutCanvas() {
    const glyph::Set* s = set();
    const glyph::Glyph* g = s && sel_ >= 0 && sel_ < (int)s->glyphs.size() ? &s->glyphs[(size_t)sel_] : nullptr;
    const double emH = s ? s->ascent + s->descent : 1000, emW = g ? std::max(g->advance, 200.0) : 1000;
    const float pad = 48;
    const float fit = std::min((canvas_.w - 2 * pad) / (float)emW, (canvas_.h - 2 * pad - 40) / (float)emH);
    scale_ = std::max(0.02f, fit * view_);
    originX_ = canvas_.x + canvas_.w / 2 - (float)emW * scale_ / 2 + panX_;
    originY_ = canvas_.y + 40 + (canvas_.h - 40) / 2 + (float)(emH / 2 - (s ? s->descent : 200)) * scale_ + panY_;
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
            if (dx * dx + dy * dy <= bestD) { bestD = dx * dx + dy * dy; best = {(int)c, (int)p}; }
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
    if (!canvas_.contains(x, y) || y < canvas_.y + 40 || !current()) return false;
    downX_ = lastX_ = x;
    downY_ = lastY_ = y;
    const DWORD now = GetTickCount();
    const bool dbl = now - lastClick_ < GetDoubleClickTime();
    lastClick_ = now;
    if (GetKeyState(VK_SPACE) & 0x8000) { panning_ = true; return true; }
    const double u = snapped(toU(x)), v = snapped(toV(y));
    switch (tool_) {
        case Tool::Select: {
            selPoint_ = pointAt(x, y);
            if (selPoint_.valid() && dbl) {   // a corner becomes a control point, and back
                remember();
                auto& p = current()->contours[(size_t)selPoint_.contour].points[(size_t)selPoint_.point];
                p.on = !p.on;
                changed();
                return true;
            }
            dragging_ = selPoint_.valid();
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
            const bool control = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            pen_.points.push_back({u, v, !control});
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
    if (!leftDown) { if (tool_ == Tool::Pen && !pen_.points.empty()) invalidate(); return; }
    if (dragging_ && selPoint_.valid() && current()) {
        if (!dragPushed_) { remember(); dragPushed_ = true; }
        auto& p = current()->contours[(size_t)selPoint_.contour].points[(size_t)selPoint_.point];
        p.x = snapped(toU(x));
        p.y = snapped(toV(y));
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
    if (dragging_) { dragging_ = false; if (dragPushed_) changed(); return true; }
    if (shaping_) {
        shaping_ = false;
        if (std::fabs(shapeX1_ - shapeX0_) >= 10 && std::fabs(shapeY1_ - shapeY0_) >= 10) addContour(shapeContour());
        invalidate();
        return true;
    }
    return false;
}

bool GlyphWindow::onKeyDown(WPARAM vk, bool ctrl, bool shift) {
    if (ctrl && vk == 'Z') { shift ? redo() : undo(); return true; }
    if (ctrl && vk == 'Y') { redo(); return true; }
    if (ctrl && vk == 'N') { newSymbol(); return true; }
    if (ctrl && vk == 'D') { duplicateSymbol(); return true; }
    if (ctrl && vk == 'E') { exportFont(); return true; }
    if (ctrl) return false;
    if (vk == VK_ESCAPE) { if (!pen_.points.empty()) { pen_ = {}; invalidate(); return true; } selPoint_ = {}; invalidate(); return true; }
    if (vk == VK_RETURN && !pen_.points.empty()) { finishPen(); return true; }
    if (vk == 'V') { tool_ = Tool::Select; invalidate(); return true; }
    if (vk == 'P') { tool_ = Tool::Pen; invalidate(); return true; }
    if (vk == 'R') { tool_ = Tool::Rect; invalidate(); return true; }
    if (vk == 'E') { tool_ = Tool::Ellipse; invalidate(); return true; }
    if (vk == 'H') { hole_ = !hole_; invalidate(); return true; }
    if (vk == 'G') { snap_ = !snap_; invalidate(); return true; }
    if (vk == '0') { view_ = 1; panX_ = panY_ = 0; invalidate(); return true; }
    if ((vk == VK_DELETE || vk == VK_BACK) && current()) {
        if (!pen_.points.empty()) { pen_.points.pop_back(); invalidate(); return true; }
        if (!selPoint_.valid()) return false;
        remember();
        auto& cs = current()->contours;
        auto& pts = cs[(size_t)selPoint_.contour].points;
        if (shift || pts.size() <= 3) cs.erase(cs.begin() + selPoint_.contour);   // Shift: the whole outline
        else pts.erase(pts.begin() + selPoint_.point);
        selPoint_ = {};
        changed();
        return true;
    }
    if ((vk == VK_LEFT || vk == VK_RIGHT || vk == VK_UP || vk == VK_DOWN) && selPoint_.valid() && current()) {
        remember();
        const double d = shift ? 10 : 1;
        auto& p = current()->contours[(size_t)selPoint_.contour].points[(size_t)selPoint_.point];
        if (vk == VK_LEFT) p.x -= d;
        if (vk == VK_RIGHT) p.x += d;
        if (vk == VK_UP) p.y += d;
        if (vk == VK_DOWN) p.y -= d;
        changed();
        return true;
    }
    return false;
}

// ------------------------------------------------------------------ export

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

void GlyphWindow::drawGlyph(const glyph::Glyph& g, const glyph::Set& s, const Rect& box, Color c) {
    const double emH = s.ascent + s.descent, emW = std::max(g.advance, 1.0);
    const float k = std::min(box.w / (float)emW, box.h / (float)emH);
    const float ox = box.x + (box.w - (float)emW * k) / 2, base = box.y + (box.h - (float)emH * k) / 2 + (float)s.ascent * k;
    std::vector<std::vector<cjui::Gfx::PathPoint>> cs;
    for (const auto& ct : g.contours) {
        std::vector<cjui::Gfx::PathPoint> v;
        for (const auto& p : ct.points) v.push_back({ox + (float)p.x * k, base - (float)p.y * k, p.on});
        cs.push_back(std::move(v));
    }
    if (!cs.empty()) gfx_.path(cs, c, true);
}

void GlyphWindow::drawFrame(float W, float H) {
    drawTop({0, 0, W, kTopH});
    const Rect area{0, kTopH, W, H - kTopH};
    const Rect inner = beginZoomArea(area);
    drawSide({inner.x, inner.y, kSideW, inner.h});
    const float dw = std::min(kDetailsW, std::max(220.0f, inner.w * 0.24f));
    canvas_ = {inner.x + kSideW, inner.y, inner.w - kSideW - dw, inner.h};
    drawCanvas(canvas_);
    drawDetails({inner.right() - dw, inner.y, dw, inner.h});
    drawToast(inner);
    endZoomArea();
}

void GlyphWindow::drawTop(const Rect& r) {
    nr::nightSky(gfx_, r, 0, 0.9f, 23);
    nr::auroraBand(gfx_, {r.x, r.y, r.w, 3}, pal_.dark);
    gfx_.text(L"NorthRay Glyph", {r.x + 18, r.y, 200, r.h}, Font::Wordmark, nr::kNightInk, {Align::Left, false, false, true});
    float x = r.x + 210;
    auto topButton = [&](const std::string& id, const std::wstring& label, std::function<void()> act) {
        const float w = gfx_.measureWidth(label, Font::Small) + 24;
        const Rect b{x, r.y + 13, w, 30};
        addHit(id, b, std::move(act));
        const float hv = hoverAmount(id);
        gfx_.fillRounded(b, 8, nr::kNightInk.withAlpha(0.06f + 0.10f * hv));
        gfx_.text(label, b, Font::Small, nr::kNightInk, {Align::Center, false, false, true});
        if (focused(id)) focusRing(b);
        x += w + 8;
    };
    topButton("top:svg", L"Save symbol as SVG…", [this] { exportSvg(); });
    topButton("top:font", L"Save set as a font…", [this] { exportFont(); });
    topButton("top:import", L"Import a set…", [this] { importSet(); });
    const float right = r.right() - drawCaptionButtons(r, true) - 12;
    if (!status_.empty())
        gfx_.text(status_, {x + 8, r.y, std::max(0.0f, right - x - 8), r.h}, Font::Small, nr::kNightMuted, {Align::Right, false, true, true});
}

void GlyphWindow::drawSide(const Rect& r) {
    gfx_.fill(r, pal_.sunken);
    gfx_.line(r.right() - 0.5f, r.y, r.right() - 0.5f, r.bottom(), pal_.rule);
    gfx_.pushClip(r);
    setHitClip(r);
    const float x = r.x + 14, w = r.w - 28;
    float y = r.y + 16 - sideScroll_;
    y += sectionLabel(x, y, w, L"SETS");
    for (size_t i = 0; i < sets_.size(); ++i) {
        const std::string id = "set:" + std::to_string(i);
        const Rect rr{x - 6, y, w + 12, 30};
        addHit(id, rr, [this, i] { if ((int)i != cur_) { cur_ = (int)i; sel_ = sets_[i].glyphs.empty() ? -1 : 0; undo_.clear(); redo_.clear(); pen_ = {}; selPoint_ = {}; } invalidate(); });
        const bool on = (int)i == cur_;
        if (on || hoverAmount(id) > 0.01f) gfx_.fillRounded(rr, 8, on ? pal_.ribbon.withAlpha(0.14f) : pal_.surface.withAlpha(hoverAmount(id)));
        gfx_.text(widen(sets_[i].name), {rr.x + 10, rr.y, rr.w - 60, rr.h}, on ? Font::BodyStrong : Font::Body, pal_.ink, {Align::Left, false, true, true});
        gfx_.text(std::to_wstring(sets_[i].glyphs.size()), {rr.right() - 44, rr.y, 36, rr.h}, Font::Small, pal_.inkFaint, {Align::Right, false, false, true});
        if (focused(id)) focusRing(rr);
        y += 32;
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
        const float tile = 64, gap = 8;
        const int cols = std::max(1, (int)((w + gap) / (tile + gap)));
        for (size_t i = 0; i < s->glyphs.size(); ++i) {
            const Rect t{x + (float)(i % cols) * (tile + gap), y + (float)(i / cols) * (tile + 22 + gap), tile, tile};
            const std::string id = "glyph:" + std::to_string(i);
            addHit(id, {t.x, t.y, t.w, t.h + 20}, [this, i] { sel_ = (int)i; selPoint_ = {}; pen_ = {}; invalidate(); });
            tooltip(id, widen(s->glyphs[i].name) + L"  ·  " + codeText(s->glyphs[i].code));
            const bool on = (int)i == sel_;
            gfx_.fillRounded(t, 8, pal_.surface);
            gfx_.strokeRounded(t, 8, on ? pal_.ribbon : pal_.rule.mix(pal_.inkMuted, hoverAmount(id)), on ? 2.0f : 1.0f);
            drawGlyph(s->glyphs[i], *s, t.inset(8), pal_.ink);
            gfx_.text(widen(s->glyphs[i].name), {t.x - 4, t.bottom() + 2, t.w + 8, 16}, Font::Small, pal_.inkMuted, {Align::Center, false, true, true});
            if (focused(id)) focusRing(t);
        }
        y += (float)((s->glyphs.size() + cols - 1) / cols) * (tile + 22 + gap) + 4;
        linkButton("side:newglyph", x, y, L"+ New symbol", [this] { newSymbol(); });
        y += 44;
    }
    sideContent_ = std::max(0.0f, y + sideScroll_ - r.bottom());
    clearHitClip();
    gfx_.popClip();
}

void GlyphWindow::drawCanvas(const Rect& r) {
    gfx_.fill(r, pal_.paper);
    // The tools, along the top.
    {
        struct T { Tool t; const wchar_t* label; const wchar_t* key; };
        static const T tools[] = {{Tool::Select, L"Select", L"V"}, {Tool::Pen, L"Pen", L"P"}, {Tool::Rect, L"Rectangle", L"R"},
                                  {Tool::Ellipse, L"Ellipse", L"E"}, {Tool::Polygon, L"Hexagon", L""}, {Tool::Star, L"Star", L""}};
        float x = r.x + 12;
        for (const T& t : tools) {
            const std::string id = std::string("tool:") + narrow(t.label);
            const float w = gfx_.measureWidth(t.label, Font::Small) + 22;
            const Rect b{x, r.y + 8, w, 28};
            addHit(id, b, [this, tt = t.t] { tool_ = tt; if (tt != Tool::Pen) pen_ = {}; invalidate(); });
            tooltip(id, std::wstring(t.label) + (t.key[0] ? std::wstring(L"   ") + t.key : L""));
            const bool on = tool_ == t.t;
            gfx_.fillRounded(b, 7, on ? pal_.ribbon.withAlpha(0.18f) : pal_.surface.withAlpha(0.5f + 0.5f * hoverAmount(id)));
            gfx_.strokeRounded(b, 7, on ? pal_.ribbon : pal_.rule);
            gfx_.text(t.label, b, Font::Small, pal_.ink, {Align::Center, false, false, true});
            if (focused(id)) focusRing(b);
            x += w + 6;
        }
        x += 10;
        auto toggle = [&](const std::string& id, const std::wstring& label, bool on, std::function<void()> flip, const std::wstring& tip) {
            const float w = gfx_.measureWidth(label, Font::Small) + 22;
            const Rect b{x, r.y + 8, w, 28};
            addHit(id, b, std::move(flip));
            tooltip(id, tip);
            gfx_.fillRounded(b, 7, on ? pal_.ribbon.withAlpha(0.18f) : pal_.surface.withAlpha(0.5f + 0.5f * hoverAmount(id)));
            gfx_.strokeRounded(b, 7, on ? pal_.ribbon : pal_.rule);
            gfx_.text(label, b, Font::Small, pal_.ink, {Align::Center, false, false, true});
            x += w + 6;
        };
        toggle("tool:hole", L"Cut a hole", hole_, [this] { hole_ = !hole_; invalidate(); }, L"The next shape or outline cuts a hole   H");
        toggle("tool:snap", L"Snap to grid", snap_, [this] { snap_ = !snap_; invalidate(); }, L"Points land on the grid (every 10 units)   G");
    }
    glyph::Set* s = set();
    glyph::Glyph* g = current();
    if (!s || !g) {
        gfx_.text(s ? L"Make a symbol with + New symbol." : L"Make a set with + New set.", r, Font::Body, pal_.inkMuted, {Align::Center, false, false, true});
        return;
    }
    layoutCanvas();
    const Rect body{r.x, r.y + 40, r.w, r.h - 40};
    gfx_.pushClip(body);
    // The em: grid, then the lines that matter (baseline, ascent, descent, the width).
    const float left = toX(0), right = toX(g->advance), top = toY(s->ascent), bottom = toY(-s->descent);
    gfx_.fill({left, top, right - left, bottom - top}, pal_.surface);
    if (scale_ * 50 >= 8)
        for (int u = 0; u <= (int)g->advance; u += 50) gfx_.line(toX(u), top, toX(u), bottom, pal_.rule.withAlpha(u % 100 ? 0.35f : 0.7f));
    if (scale_ * 50 >= 8)
        for (int v = -s->descent; v <= s->ascent; v += 50) gfx_.line(left, toY(v), right, toY(v), pal_.rule.withAlpha(v % 100 ? 0.35f : 0.7f));
    gfx_.line(left - 20, toY(0), right + 20, toY(0), pal_.inkMuted, 1.5f);
    gfx_.line(left, top, right, top, pal_.inkFaint);
    gfx_.line(left, bottom, right, bottom, pal_.inkFaint);
    gfx_.line(right, top - 10, right, bottom + 10, pal_.ribbon, 1.5f);
    gfx_.text(L"baseline", {left - 80, toY(0) - 9, 56, 18}, Font::Small, pal_.inkFaint, {Align::Right, false});
    gfx_.text(L"width", {right + 6, top - 18, 60, 16}, Font::Small, pal_.ribbon, {Align::Left, false});
    // The symbol, filled, and its outlines with their points.
    drawGlyph(*g, *s, {left, top, right - left, bottom - top}, pal_.ink.withAlpha(0.85f));
    for (size_t c = 0; c < g->contours.size(); ++c) {
        const auto& pts = g->contours[c].points;
        for (size_t i = 0; i < pts.size(); ++i) {   // handles: a control point joined to its neighbours
            if (pts[i].on) continue;
            const auto& a = pts[(i + pts.size() - 1) % pts.size()];
            const auto& b = pts[(i + 1) % pts.size()];
            gfx_.line(toX(a.x), toY(a.y), toX(pts[i].x), toY(pts[i].y), pal_.ribbon.withAlpha(0.6f));
            gfx_.line(toX(pts[i].x), toY(pts[i].y), toX(b.x), toY(b.y), pal_.ribbon.withAlpha(0.6f));
        }
        for (size_t i = 0; i < pts.size(); ++i) {
            const float px = toX(pts[i].x), py = toY(pts[i].y);
            const bool sel = selPoint_.contour == (int)c && selPoint_.point == (int)i;
            const Color fillC = sel ? pal_.ribbon : pal_.paper;
            if (pts[i].on) { gfx_.fill({px - 4, py - 4, 8, 8}, fillC); gfx_.stroke({px - 4, py - 4, 8, 8}, pal_.ribbon, 1.5f); }
            else gfx_.circle(px, py, sel ? 5.0f : 4.0f, sel ? pal_.ribbon : pal_.ribbon.withAlpha(0.9f), sel, 1.5f);
        }
    }
    // The outline being drawn, and the shape being dragged.
    if (!pen_.points.empty()) {
        glyph::Contour show = pen_;
        if (tool_ == Tool::Pen) show.points.push_back({snapped(toU(lastX_)), snapped(toV(lastY_)), !(GetKeyState(VK_SHIFT) & 0x8000)});
        std::vector<std::vector<cjui::Gfx::PathPoint>> cs(1);
        for (const auto& p : show.points) cs[0].push_back({toX(p.x), toY(p.y), p.on});
        gfx_.path(cs, (hole_ ? pal_.live : pal_.ribbon).withAlpha(0.18f), true);
        for (size_t i = 0; i + 1 < show.points.size(); ++i)
            gfx_.line(toX(show.points[i].x), toY(show.points[i].y), toX(show.points[i + 1].x), toY(show.points[i + 1].y), pal_.ribbon.withAlpha(0.8f), 1.2f);
        for (const auto& p : pen_.points) {
            if (p.on) gfx_.fill({toX(p.x) - 3.5f, toY(p.y) - 3.5f, 7, 7}, pal_.ribbon);
            else gfx_.circle(toX(p.x), toY(p.y), 3.5f, pal_.ribbon, false, 1.5f);
        }
    }
    if (shaping_) {
        const glyph::Contour c = shapeContour();
        std::vector<std::vector<cjui::Gfx::PathPoint>> cs(1);
        for (const auto& p : c.points) cs[0].push_back({toX(p.x), toY(p.y), p.on});
        gfx_.path(cs, (hole_ ? pal_.live : pal_.ribbon).withAlpha(0.25f), true);
        gfx_.path(cs, pal_.ribbon, false, 1.5f);
    }
    gfx_.popClip();
    // What the tool does, at the foot.
    const wchar_t* hint = tool_ == Tool::Select ? L"Drag a point to move it. Double-click a point to make it a curve's control point, or a corner again. "
                                                   L"Delete removes it; Shift+Delete removes its whole outline. Arrow keys nudge it."
                          : tool_ == Tool::Pen ? L"Click to place corners; Shift+click places a curve's control point. Click the first point, double-click or "
                                                 L"press Enter to close the outline. Backspace takes the last point back, Esc stops."
                                               : L"Drag to draw the shape; Shift keeps it square. Cut a hole makes it a hole in the shapes under it.";
    gfx_.text(hint, {r.x + 16, r.bottom() - 46, r.w - 32, 40}, Font::Small, pal_.inkFaint, {Align::Center, true, true});
    gfx_.text(L"Ctrl+wheel zooms, Space+drag moves, 0 fits", {r.x + 12, r.y + 44, 300, 16}, Font::Small, pal_.inkFaint.withAlpha(0.8f), {Align::Left, false});
}

void GlyphWindow::drawDetails(const Rect& r) {
    gfx_.fill(r, pal_.sunken);
    gfx_.line(r.x + 0.5f, r.y, r.x + 0.5f, r.bottom(), pal_.rule);
    glyph::Set* s = set();
    glyph::Glyph* g = current();
    const float x = r.x + 16, w = r.w - 32;
    float y = r.y + 16;
    if (!s || !g) return;
    y += sectionLabel(x, y, w, L"SYMBOL");
    y += gfx_.text(widen(g->name), {x, y, w, 60}, Font::Heading, pal_.ink) + 4;
    gfx_.text(codeText(g->code) + (g->code >= 0xE000 && g->code <= 0xF8FF ? L"  (private)" : L""), {x, y, w, 18}, Font::Small, pal_.inkMuted, {Align::Left, false});
    y += 26;
    float bx = x;
    bx += linkButton("det:rename", bx, y, L"Rename…", [this] { renameSymbol(); });
    linkButton("det:code", bx, y, L"Character…", [this] { changeCharacter(); });
    y += 34;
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
    // Previews at the sizes it's used.
    y += sectionLabel(x, y, w, L"AT SIZE");
    {
        float px = x;
        for (float size : {16.0f, 24.0f, 48.0f, 96.0f}) {
            const float bw = size * (float)std::max(0.3, g->advance / (s->ascent + s->descent));
            if (px + bw > x + w && px > x) { px = x; y += 100; }
            drawGlyph(*g, *s, {px, y + 96 - size, bw, size}, pal_.ink);
            px += bw + 14;
        }
        y += 108;
    }
    y += sectionLabel(x, y, w, L"IN YOUR APPS");
    y += gfx_.text(L"Saved as you draw into the shared symbols folder. Writing Studio offers them as symbols and scene break marks and "
                   L"prints them in books; Capture offers them in text. The font's name is “" + widen(glyph::familyName(*s)) + L"”.",
                   {x, y, w, 120}, Font::Small, pal_.inkMuted) + 8;
    if (const auto p = glyph::problems(*s); !p.empty())
        gfx_.text(widen(p.front()), {x, y, w, 60}, Font::Small, pal_.live);
}

}  // namespace nrg
