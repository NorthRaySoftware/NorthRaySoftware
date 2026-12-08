#include "studio/worldmaps.hpp"
#include "drawing_window.hpp"

#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"
#include "cjui/northray.hpp"
#include "resource.h"
#include "studio/palette.hpp"
#include "version.hpp"

#include <nlohmann/json.hpp>

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace nrd {

namespace nr = cjui::northray;
using cjui::Align;
using cjui::Color;
using cjui::Font;
using cjui::Rect;
using draw::Brush;
using draw::IRect;
using draw::Rgba;

namespace {
constexpr UINT_PTR kAirTimer = 2, kLibraryTimer = 3;
constexpr float kTopH = 56, kRailW = 76, kPanelW = 300;
const wchar_t* kClassName = L"NorthRayDrawing";
const wchar_t* kCanvasKey = L"nrd:canvas";
const wchar_t* kSelKey = L"nrd:selection";
const Rgba kParchment{239, 228, 202, 255};

std::wstring widen(const std::string& s) { return cjui::widen(s); }
std::string narrow(const std::wstring& w) { return cjui::narrow(w); }

std::wstring knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) out = p;
    if (p) CoTaskMemFree(p);
    return out;
}
std::string readAll(const std::wstring& path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
bool writeAll(const std::wstring& path, const std::string& bytes) {
    const std::wstring tmp = path + L".saving";
    {
        std::ofstream out(std::filesystem::path(tmp), std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(bytes.data(), (std::streamsize)bytes.size());
        if (!out) return false;
    }
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}
bool fileDialog(HWND owner, bool save, const wchar_t* title, const COMDLG_FILTERSPEC* types, UINT n, const wchar_t* ext,
                std::wstring& path, const std::wstring& name = {}) {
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
        if (SUCCEEDED(dlg->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { path = p; ok = true; CoTaskMemFree(p); }
        if (item) item->Release();
    }
    dlg->Release();
    return ok;
}
std::wstring exeDir() {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return std::filesystem::path(exe).parent_path().wstring();
}
Color colourOf(Rgba c) { return Color{c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f}; }
Rgba fromHsv(float h, float s, float v) {
    h = std::fmod(std::fmod(h, 360.0f) + 360.0f, 360.0f);
    const float c = v * s, x = c * (1 - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1)), m = v - c;
    float r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; } else if (h < 120) { r = x; g = c; } else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; } else if (h < 300) { r = x; b = c; } else { r = c; b = x; }
    auto to = [&](float f) { return (std::uint8_t)std::lround(std::clamp(f + m, 0.0f, 1.0f) * 255); };
    return {to(r), to(g), to(b), 255};
}
void toHsv(Rgba c, float& h, float& s, float& v) {
    const float r = c.r / 255.f, g = c.g / 255.f, b = c.b / 255.f;
    const float mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    v = mx;
    s = mx > 0 ? d / mx : 0;
    if (d <= 0) return;   // grey: the hue stays as it was
    if (mx == r) h = 60 * std::fmod((g - b) / d, 6.0f);
    else if (mx == g) h = 60 * ((b - r) / d + 2);
    else h = 60 * ((r - g) / d + 4);
    if (h < 0) h += 360;
}
std::wstring sizeText(const draw::Document& d) { return std::to_wstring(d.w) + L" × " + std::to_wstring(d.h); }
// The area that changed between two states of the drawing (by tiles), for undo and redo.
IRect changedArea(const draw::Document& a, const draw::Document& b) {
    const IRect all{0, 0, b.w, b.h};
    if (a.w != b.w || a.h != b.h || a.layers.size() != b.layers.size() || !(a.paper == b.paper)) return all;
    IRect r;
    for (std::size_t i = 0; i < a.layers.size(); ++i) {
        const auto& x = a.layers[i];
        const auto& y = b.layers[i];
        if (x.id != y.id || x.kind != y.kind || x.visible != y.visible || x.opacity != y.opacity || x.blend != y.blend || x.hasMask != y.hasMask ||
            x.maskOn != y.maskOn || draw::shapesVersion(x.shapes) != draw::shapesVersion(y.shapes))
            return all;
        for (int t = 0; t < (int)x.pixels.tiles.size() && t < (int)y.pixels.tiles.size(); ++t)
            if (x.pixels.tiles[(size_t)t] != y.pixels.tiles[(size_t)t] || (t < (int)x.mask.tiles.size() && x.mask.tiles[(size_t)t] != y.mask.tiles[(size_t)t])) {
                const int tx = t % x.pixels.tw, ty = t / x.pixels.tw;
                r = r.unite({tx * draw::kTile, ty * draw::kTile, (tx + 1) * draw::kTile, (ty + 1) * draw::kTile});
            }
    }
    return r.intersect(all);
}
}  // namespace

// ------------------------------------------------------------------ start

bool DrawingWindow::create(HINSTANCE inst, int show, const std::wstring& command) {
    cjui::WindowSpec spec;
    spec.instance = inst;
    spec.className = kClassName;
    spec.title = L"NorthRay Drawing";
    spec.iconId = IDI_APP;
    spec.width = 1400;
    spec.height = 880;
    spec.minWidth = 1000;
    spec.minHeight = 620;
    spec.show = show;
    spec.customFrame = true;
    spec.captionHeight = kTopH;
    setCalmControls(true);
    applyTheme();
    if (!createWindow(spec)) return false;
    for (int k = (int)Brush::Kind::Pen; k <= (int)Brush::Kind::Road; ++k) brushes_[(Brush::Kind)k] = draw::presetFor((Brush::Kind)k);
    findFonts();
    setDocument(draw::newDocument(2400, 1600), {});
    openFromCommand(command);
    SetTimer(hwnd(), kLibraryTimer, 3000, nullptr);
    DragAcceptFiles(hwnd(), TRUE);   // a picture dropped on the window becomes a layer
    ShowWindow(hwnd(), show);   // cjui leaves showing it to the app
    UpdateWindow(hwnd());
    return true;
}

void DrawingWindow::applyTheme() { applyPalette(nr::palette(cjui::systemPrefersDark())); }
void DrawingWindow::onSystemThemeChanged() { applyTheme(); invalidate(); }

void DrawingWindow::openFromCommand(const std::wstring& command) {
    if (command.empty()) return;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(command.c_str(), &argc);
    if (!argv) return;
    std::string folder, artwork, map, page, piece;
    std::wstring file;
    for (int i = 0; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--library" && i + 1 < argc) folder = narrow(argv[++i]);
        else if (a == L"--artwork" && i + 1 < argc) artwork = narrow(argv[++i]);
        else if (a == L"--map" && i + 1 < argc) map = narrow(argv[++i]);
        else if (a == L"--page" && i + 1 < argc) page = narrow(argv[++i]);
        else if (a == L"--piece" && i + 1 < argc) piece = narrow(argv[++i]);
        else if (!a.empty() && a[0] != L'-') file = a;
    }
    LocalFree(argv);
    if (!page.empty()) {
        // From a page's palette in Writing Studio: link the page to the drawing that's open (or a fresh one) and show its palette.
        if (ensureLibrary(folder)) linkPage(page);
    } else if ((!artwork.empty() || !map.empty() || !piece.empty() || !file.empty()) && !confirmDiscard()) return;
    if (!page.empty()) {
    } else if (!artwork.empty() || !map.empty() || !piece.empty()) {
        if (!ensureLibrary(folder)) return;
        if (!piece.empty()) openPiece(piece);
        else if (!map.empty()) openMap(map);
        else openArtwork(artwork);
    } else if (!file.empty()) openPath(file);
    if (IsIconic(hwnd())) ShowWindow(hwnd(), SW_RESTORE);
    SetForegroundWindow(hwnd());
}

// ------------------------------------------------------------------ the drawing

void DrawingWindow::setDocument(draw::Document d, const std::wstring& path) {
    doc_ = std::move(d);
    hist_.clear();
    caches_.clear();
    draw::updateCaches(doc_, caches_);
    cur_ = std::max(0, (int)doc_.layers.size() - 1);
    onMask_ = false;
    path_ = path;
    unsaved_ = false;
    selShapeIndex_ = -1;
    view_.clear();
    draw::composite(doc_, {0, 0, doc_.w, doc_.h}, view_, &caches_);
    gfx_.forgetImage(kCanvasKey);
    bitmapMade_ = false;
    dirty_ = {};
    fitted_ = false;
    selChanged_ = true;
    pins_.clear();
    if (!doc_.mapEntryId.empty()) loadPins();
    invalidate();
}

void DrawingWindow::remember(const std::string& what) {
    hist_.push(doc_, what);
    unsaved_ = true;
}

void DrawingWindow::changed(const IRect& area, bool shapes) {
    if (shapes) draw::updateCaches(doc_, caches_);
    dirty_ = dirty_.unite(area.intersect({0, 0, doc_.w, doc_.h}));
    timelapse_.capture(doc_, (std::int64_t)GetTickCount64());
    invalidate();
}

void DrawingWindow::undo() {
    const draw::Document before = doc_;
    if (!hist_.undo(doc_)) { flash(L"Nothing to undo.", 2); return; }
    if (doc_.w != before.w || doc_.h != before.h) {
        const draw::Document now = doc_;
        auto h = std::move(hist_);
        setDocument(now, path_);
        hist_ = std::move(h);
        unsaved_ = true;
        return;
    }
    cur_ = std::clamp(cur_, 0, (int)doc_.layers.size() - 1);
    selChanged_ = true;
    unsaved_ = true;
    changed(changedArea(before, doc_), true);
}

void DrawingWindow::redo() {
    const draw::Document before = doc_;
    if (!hist_.redo(doc_)) { flash(L"Nothing to redo.", 2); return; }
    if (doc_.w != before.w || doc_.h != before.h) {
        const draw::Document now = doc_;
        auto h = std::move(hist_);
        setDocument(now, path_);
        hist_ = std::move(h);
        unsaved_ = true;
        return;
    }
    cur_ = std::clamp(cur_, 0, (int)doc_.layers.size() - 1);
    selChanged_ = true;
    unsaved_ = true;
    changed(changedArea(before, doc_), true);
}

draw::Layer* DrawingWindow::layer() {
    if (cur_ < 0 || cur_ >= (int)doc_.layers.size()) return nullptr;
    return &doc_.layers[(size_t)cur_];
}

bool DrawingWindow::canPaint(bool quiet) {
    draw::Layer* l = layer();
    if (!l) return false;
    auto say = [&](const wchar_t* m) { if (!quiet) flash(m, 5); return false; };
    if (l->locked) return say(L"This layer is locked. Unlock it in Layers to draw on it.");
    if (!l->visible) return say(L"This layer is hidden. Show it in Layers to draw on it.");
    if (l->kind == draw::Layer::Kind::Vector && !onMask_) return say(L"This is a shapes layer. Choose a picture layer to paint, or + Layer for a new one.");
    return true;
}

Brush::Kind DrawingWindow::activeKind() const { return doc_.map && tool_ == Tool::Brush && draw::isMapBrush(mapKind_) ? mapKind_ : paintKind_; }

Brush& DrawingWindow::brush() { return brushes_[activeKind()]; }

void DrawingWindow::setColour(Rgba c, bool keepHsv) {
    colour_ = c;
    colour_.a = 255;
    if (!keepHsv) toHsv(colour_, hue_, sat_, val_);
    invalidate();
}

void DrawingWindow::useColour() {
    recent_.erase(std::remove(recent_.begin(), recent_.end(), colour_), recent_.end());
    recent_.insert(recent_.begin(), colour_);
    if (recent_.size() > 12) recent_.resize(12);
}

void DrawingWindow::findFonts() {
    fonts_.clear();
    // The fonts shipped beside the app (fonts\<name>\<Name>-Regular.ttf), then a few of Windows' own.
    struct Known { const wchar_t* folder; const wchar_t* name; };
    const Known shipped[] = {{L"cinzel", L"Cinzel"}, {L"im-fell-english", L"IM Fell English"}, {L"eb-garamond", L"EB Garamond"},
                             {L"medievalsharp", L"MedievalSharp"}, {L"uncial-antiqua", L"Uncial Antiqua"}, {L"crimson-text", L"Crimson Text"},
                             {L"source-sans-3", L"Source Sans 3"}};
    const std::wstring dir = exeDir() + L"\\fonts\\";
    std::error_code ec;
    for (const auto& k : shipped)
        for (const auto& e : std::filesystem::directory_iterator(dir + k.folder, ec)) {
            const std::wstring f = e.path().filename().wstring();
            if (f.size() > 12 && f.compare(f.size() - 12, 12, L"-Regular.ttf") == 0) { fonts_.push_back({k.name, narrow(e.path().wstring())}); break; }
        }
    const std::wstring win = knownFolder(FOLDERID_Fonts) + L"\\";
    const std::pair<const wchar_t*, const wchar_t*> windows[] = {{L"Georgia", L"georgia.ttf"}, {L"Palatino Linotype", L"pala.ttf"},
                                                                 {L"Constantia", L"constan.ttf"}, {L"Segoe UI", L"segoeui.ttf"}};
    for (auto& [name, file] : windows)
        if (GetFileAttributesW((win + file).c_str()) != INVALID_FILE_ATTRIBUTES) fonts_.push_back({name, narrow(win + file)});
    std::vector<std::string> files;
    for (auto& f : fonts_) files.push_back(f.second);
    draw::setFallbackFonts(files);
}

std::string DrawingWindow::fontFile() const { return font_ >= 0 && font_ < (int)fonts_.size() ? fonts_[(size_t)font_].second : std::string(); }

// ------------------------------------------------------------------ what's shown

void DrawingWindow::refreshView() {
    if (dirty_.empty()) return;
    std::vector<std::uint8_t> buf;
    draw::composite(doc_, dirty_, buf, &caches_);
    const int w = dirty_.w();
    for (int y = 0; y < dirty_.h(); ++y)
        std::copy(buf.begin() + (std::ptrdiff_t)y * w * 4, buf.begin() + (std::ptrdiff_t)(y + 1) * w * 4,
                  view_.begin() + ((std::ptrdiff_t)(dirty_.y0 + y) * doc_.w + dirty_.x0) * 4);
    if (bitmapMade_) gfx_.updatePixels(kCanvasKey, dirty_.x0, dirty_.y0, w, dirty_.h(), buf.data(), w * 4, true);
    dirty_ = {};
}

void DrawingWindow::fitView() {
    if (canvas_.w <= 0 || canvas_.h <= 0) return;
    scale_ = std::min((canvas_.w - 60) / doc_.w, (canvas_.h - 60) / doc_.h);
    scale_ = std::clamp(scale_, 0.01f, 8.0f);
    offX_ = (canvas_.w - doc_.w * scale_) / 2;
    offY_ = (canvas_.h - doc_.h * scale_) / 2;
    fitted_ = true;
    invalidate();
}

void DrawingWindow::zoomAt(float sx, float sy, float factor) {
    const float dx = toDocX(sx), dy = toDocY(sy);
    scale_ = std::clamp(scale_ * factor, 0.02f, 32.0f);
    offX_ = sx - canvas_.x - dx * scale_;
    offY_ = sy - canvas_.y - dy * scale_;
    invalidate();
}

// The selection's edge as a picture over the canvas: pixels on its border, dark and light in turn.
void DrawingWindow::makeSelectionEdge() {
    selChanged_ = false;
    gfx_.forgetImage(kSelKey);
    selEdge_.clear();
    selBox_ = doc_.hasSelection ? draw::selectionBounds(doc_) : IRect{};
    if (selBox_.empty()) return;
    const int w = selBox_.w(), h = selBox_.h();
    if ((long long)w * h > 40LL * 1000 * 1000) return;   // too big to outline: its box is drawn instead
    selEdge_.assign((size_t)w * h * 4, 0);
    auto in = [&](int x, int y) {
        const std::uint8_t* m = doc_.selection.at(x, y);
        return m && *m > 127;
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int gx = selBox_.x0 + x, gy = selBox_.y0 + y;
            if (!in(gx, gy)) continue;
            if (in(gx - 1, gy) && in(gx + 1, gy) && in(gx, gy - 1) && in(gx, gy + 1)) continue;
            std::uint8_t* p = &selEdge_[((size_t)y * w + x) * 4];
            const bool dark = ((gx + gy) / 4) % 2 == 0;
            p[0] = p[1] = p[2] = dark ? 20 : 250;
            p[3] = 255;
        }
}

// ------------------------------------------------------------------ input

namespace {
bool keyDown(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }
}

bool DrawingWindow::onMouseDown(float x, float y) {
    if (!canvas_.contains(x, y)) return false;
    Input in{x, y, 1, false};
    press(in, keyDown(VK_SHIFT), keyDown(VK_MENU));
    return true;
}

void DrawingWindow::onMouseMove(float x, float y, bool leftDown) {
    if (down_ && leftDown) { drag({x, y, 1, false}); return; }
    if (canvas_.contains(x, y)) invalidate();   // the brush outline follows
}

bool DrawingWindow::onMouseUp(float x, float y) {
    if (!down_) return false;
    release({x, y, 1, false});
    return true;
}

bool DrawingWindow::pointerInput(UINT msg, WPARAM wp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INPUT_TYPE type = PT_POINTER;
    if (!GetPointerType(id, &type) || (type != PT_PEN && type != PT_TOUCH)) return false;
    POINTER_INFO info{};
    float pressure = 1;
    bool eraser = false;
    if (type == PT_PEN) {
        POINTER_PEN_INFO pen{};
        if (!GetPointerPenInfo(id, &pen)) return false;
        info = pen.pointerInfo;
        if (pen.penMask & PEN_MASK_PRESSURE) pressure = std::clamp(pen.pressure / 1024.0f, 0.02f, 1.0f);
        eraser = (pen.penFlags & (PEN_FLAG_ERASER | PEN_FLAG_INVERTED)) != 0;
    } else if (!GetPointerInfo(id, &info)) return false;
    POINT p = info.ptPixelLocation;
    ScreenToClient(hwnd(), &p);
    float x = p.x / gfx_.dpiScale(), y = p.y / gfx_.dpiScale();
    toArea(x, y);
    if (msg == WM_POINTERDOWN && !canvas_.contains(x, y)) return false;   // the panels take it as a click
    if (type == PT_TOUCH) {
        if (msg == WM_POINTERUP) touches_.erase(id);
        else touches_[id] = {x, y};
        if (touches_.size() >= 2) {
            // Two fingers: pan and zoom. A stroke just started with the first finger is taken back.
            if (down_) { cancelStroke(); down_ = false; }
            auto it = touches_.begin();
            const auto a = it->second, b = std::next(it)->second;
            const float dist = std::hypot(a.first - b.first, a.second - b.second), cx = (a.first + b.first) / 2, cy = (a.second + b.second) / 2;
            if (pinchDist_ > 0) {
                offX_ += cx - pinchCX_;
                offY_ += cy - pinchCY_;
                if (dist > 10) zoomAt(cx, cy, dist / pinchDist_);
            }
            pinchDist_ = dist;
            pinchCX_ = cx;
            pinchCY_ = cy;
            invalidate();
            return true;
        }
        pinchDist_ = 0;
    }
    const Input in{x, y, pressure, eraser};
    if (msg == WM_POINTERDOWN) { if (touches_.size() <= 1) press(in, keyDown(VK_SHIFT), keyDown(VK_MENU)); }
    else if (msg == WM_POINTERUPDATE) { if (down_) drag(in); else invalidate(); }
    else if (msg == WM_POINTERUP) { if (down_) release(in); }
    return true;
}

void DrawingWindow::cancelStroke() {
    if (stroke_) {   // the stroke so far is taken back (it stays in Redo)
        stroke_.reset();
        undo();
    }
    if (airTimer_) { KillTimer(hwnd(), kAirTimer); airTimer_ = 0; }
    lasso_.clear();
}

void DrawingWindow::press(const Input& in, bool shift, bool alt) {
    down_ = true;
    downSX_ = lastSX_ = in.x;
    downSY_ = lastSY_ = in.y;
    downDoc_ = lastDoc_ = {toDocX(in.x), toDocY(in.y), in.pressure};
    movedX_ = movedY_ = 0;
    if (spaceHeld_ || keyDown(VK_MBUTTON)) { panning_ = true; return; }
    panning_ = false;
    draw::Layer* l = layer();
    if (!l) return;
    const float dx = downDoc_.x, dy = downDoc_.y;
    Tool t = tool_;
    if (alt && (t == Tool::Brush || t == Tool::Eraser || t == Tool::Fill)) t = Tool::Picker;   // Alt picks a colour
    switch (t) {
        case Tool::Brush:
        case Tool::Eraser: {
            if (!canPaint()) { down_ = false; return; }
            remember(t == Tool::Eraser || in.eraser ? "Erase" : "Brush stroke");
            Brush b = brush();
            if (t == Tool::Eraser) b = brushes_[paintKind_ == Brush::Kind::Airbrush ? Brush::Kind::Soft : paintKind_];
            b.erase = t == Tool::Eraser || in.eraser;
            b.seed = (std::uint32_t)GetTickCount();
            if (onMask_ && l->hasMask) {
                const std::uint8_t v = (std::uint8_t)((colour_.r * 30 + colour_.g * 59 + colour_.b * 11) / 100);   // black hides, white shows
                stroke_ = std::make_unique<draw::Stroke>(b, v, l->mask, doc_.hasSelection ? &doc_.selection : nullptr);
                changed(stroke_->add(downDoc_, nullptr, &l->mask));
            } else {
                stroke_ = std::make_unique<draw::Stroke>(b, colour_, l->pixels, doc_.hasSelection ? &doc_.selection : nullptr, l->alphaLock);
                stroke_->paper = doc_.paper.a ? doc_.paper : Rgba{255, 255, 255, 255};
                changed(stroke_->add(downDoc_, &l->pixels, nullptr));
            }
            if (b.kind == Brush::Kind::Airbrush) airTimer_ = SetTimer(hwnd(), kAirTimer, 40, nullptr);
            break;
        }
        case Tool::Fill: {
            down_ = false;
            if (!canPaint()) return;
            const draw::Coverage c = draw::floodArea(doc_, cur_, (int)dx, (int)dy, fillTolerance_, fillAll_);
            if (c.empty()) return;
            remember("Fill");
            if (onMask_ && l->hasMask)
                changed(draw::paintMask(l->mask, c, (std::uint8_t)((colour_.r * 30 + colour_.g * 59 + colour_.b * 11) / 100), 1,
                                        doc_.hasSelection ? &doc_.selection : nullptr));
            else changed(draw::paint(l->pixels, c, colour_, 1, draw::PaintMode::Normal, doc_.hasSelection ? &doc_.selection : nullptr, l->alphaLock));
            useColour();
            break;
        }
        case Tool::Picker: {
            down_ = false;
            if (dx < 0 || dy < 0 || dx >= doc_.w || dy >= doc_.h) return;
            const Rgba c = draw::sample(doc_, (int)dx, (int)dy, &caches_);
            if (c.a) setColour(c);
            break;
        }
        case Tool::Select:
            lasso_ = {downDoc_};
            (void)shift;
            break;
        case Tool::Move: {
            if (l->locked) { flash(L"This layer is locked.", 4); down_ = false; return; }
            remember("Move");
            dragShape_ = -1;
            if (l->kind == draw::Layer::Kind::Vector) {
                dragShape_ = draw::shapeAt(l->shapes, dx, dy, 6 / scale_);
                selShapeIndex_ = dragShape_;
            }
            break;
        }
        case Tool::Shape:
        case Tool::Text:
        case Tool::Compass:
        case Tool::ScaleBar:
            lasso_ = {downDoc_};
            break;
        case Tool::Pin: {
            dragPin_ = -1;
            for (int i = (int)pins_.size() - 1; i >= 0; --i)
                if (std::hypot(toScrX(pins_[(size_t)i].x * doc_.w) - in.x, toScrY(pins_[(size_t)i].y * doc_.h) - in.y) < 14) { dragPin_ = i; break; }
            if (dragPin_ < 0) {
                down_ = false;
                addPin(dx, dy);
            }
            break;
        }
    }
    invalidate();
}

void DrawingWindow::drag(const Input& in) {
    if (panning_) {
        offX_ += in.x - lastSX_;
        offY_ += in.y - lastSY_;
        lastSX_ = in.x;
        lastSY_ = in.y;
        invalidate();
        return;
    }
    const draw::Pt p{toDocX(in.x), toDocY(in.y), in.pressure};
    lastSX_ = in.x;
    lastSY_ = in.y;
    draw::Layer* l = layer();
    switch (tool_) {
        case Tool::Brush:
        case Tool::Eraser:
            if (stroke_ && l) {
                const IRect r = onMask_ && l->hasMask ? stroke_->add(p, nullptr, &l->mask) : stroke_->add(p, &l->pixels, nullptr);
                if (stroke_->isMap()) invalidate();
                else changed(r);
            }
            break;
        case Tool::Select:
            if (selShape_ == SelShape::Lasso) lasso_.push_back(p);
            else lasso_ = {downDoc_, p};
            invalidate();
            break;
        case Tool::Text:
            lasso_.push_back(p);
            invalidate();
            break;
        case Tool::Shape:
        case Tool::Compass:
        case Tool::ScaleBar:
            lasso_ = {downDoc_, p};
            invalidate();
            break;
        case Tool::Move: {
            if (!l) break;
            const int tx = (int)std::lround(p.x - downDoc_.x), ty = (int)std::lround(p.y - downDoc_.y);
            const int ddx = tx - movedX_, ddy = ty - movedY_;
            if (!ddx && !ddy) break;
            movedX_ = tx;
            movedY_ = ty;
            if (l->kind == draw::Layer::Kind::Vector && dragShape_ >= 0 && dragShape_ < (int)l->shapes.size()) {
                for (auto& q : l->shapes[(size_t)dragShape_].pts) { q.x += ddx; q.y += ddy; }
                changed({0, 0, doc_.w, doc_.h}, true);
            } else {
                const IRect r = draw::moveSelection(doc_, cur_, ddx, ddy);
                selChanged_ = true;
                changed(r, l->kind == draw::Layer::Kind::Vector);
            }
            break;
        }
        case Tool::Pin:
            if (dragPin_ >= 0 && dragPin_ < (int)pins_.size()) {
                pins_[(size_t)dragPin_].x = std::clamp(p.x / doc_.w, 0.0f, 1.0f);
                pins_[(size_t)dragPin_].y = std::clamp(p.y / doc_.h, 0.0f, 1.0f);
                unsaved_ = true;
                invalidate();
            }
            break;
        default: break;
    }
    lastDoc_ = p;
}

namespace {
// The layer for labels, roses and bars: the chosen one if it's a shapes layer, else a "Labels" layer on top.
int shapesLayerFor(draw::Document& d, int cur, const char* name) {
    if (cur >= 0 && cur < (int)d.layers.size() && d.layers[(size_t)cur].kind == draw::Layer::Kind::Vector && !d.layers[(size_t)cur].locked) return cur;
    for (int i = (int)d.layers.size() - 1; i >= 0; --i)
        if (d.layers[(size_t)i].kind == draw::Layer::Kind::Vector && d.layers[(size_t)i].name == name && !d.layers[(size_t)i].locked) return i;
    draw::addLayer(d, draw::Layer::Kind::Vector, name);
    return (int)d.layers.size() - 1;
}
}  // namespace

void DrawingWindow::release(const Input& in) {
    if (!down_) return;
    down_ = false;
    if (airTimer_) { KillTimer(hwnd(), kAirTimer); airTimer_ = 0; }
    if (panning_) { panning_ = false; return; }
    const draw::Pt p{toDocX(in.x), toDocY(in.y), in.pressure};
    const bool tiny = std::hypot(in.x - downSX_, in.y - downSY_) < 4;
    draw::Layer* l = layer();
    switch (tool_) {
        case Tool::Brush:
        case Tool::Eraser:
            if (stroke_ && l) {
                stroke_->add(p, onMask_ && l->hasMask ? nullptr : &l->pixels, onMask_ && l->hasMask ? &l->mask : nullptr);
                changed(onMask_ && l->hasMask ? stroke_->finish(nullptr, &l->mask) : stroke_->finish(&l->pixels, nullptr));
                if (tool_ == Tool::Brush) useColour();
            }
            stroke_.reset();
            break;
        case Tool::Select: {
            const draw::SelectOp op = keyDown(VK_SHIFT) ? draw::SelectOp::Add : keyDown(VK_MENU) ? draw::SelectOp::Subtract : draw::SelectOp::Replace;
            if (tiny && selShape_ != SelShape::Lasso) {
                if (doc_.hasSelection && op == draw::SelectOp::Replace) { remember("Select nothing"); draw::selectNone(doc_); selChanged_ = true; }
            } else {
                draw::Polygon poly;
                if (selShape_ == SelShape::Lasso) poly = lasso_;
                else {
                    const float x0 = std::min(downDoc_.x, p.x), x1 = std::max(downDoc_.x, p.x), y0 = std::min(downDoc_.y, p.y), y1 = std::max(downDoc_.y, p.y);
                    poly = selShape_ == SelShape::Rect ? draw::rectPolygon(std::round(x0), std::round(y0), std::round(x1), std::round(y1))
                                                       : draw::ellipsePolygon((x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2, (y1 - y0) / 2);
                }
                if (poly.size() >= 3) {
                    remember("Select");
                    draw::select(doc_, draw::fill({poly}, {0, 0, doc_.w, doc_.h}), op);
                    selChanged_ = true;
                }
            }
            lasso_.clear();
            break;
        }
        case Tool::Shape: {
            if (tiny) { lasso_.clear(); break; }
            remember("Shape");
            const int li = shapesLayerFor(doc_, cur_, "Shapes");
            cur_ = li;
            draw::Shape s;
            s.kind = shapeKind_ == ShapeKind::Line ? draw::Shape::Kind::Line : shapeKind_ == ShapeKind::Rect ? draw::Shape::Kind::Rect : draw::Shape::Kind::Ellipse;
            s.pts = {downDoc_, p};
            s.stroke = colour_;
            s.width = shapeWidth_;
            if (shapeFill_ && s.kind != draw::Shape::Kind::Line) s.fill = colour_;
            doc_.layers[(size_t)li].shapes.push_back(s);
            useColour();
            lasso_.clear();
            changed(s.bounds(), true);
            break;
        }
        case Tool::Text: {
            std::vector<draw::Pt> path = lasso_;
            lasso_.clear();
            if (tiny || path.size() < 2) path = {{downDoc_.x - labelSize_ * 3, downDoc_.y, 1}, {downDoc_.x + labelSize_ * 3, downDoc_.y, 1}};
            // A smoother line for the letters to follow: every few pixels.
            std::vector<draw::Pt> smooth;
            for (const auto& q : path)
                if (smooth.empty() || std::hypot(q.x - smooth.back().x, q.y - smooth.back().y) > std::max(4.0f, labelSize_ * 0.4f)) smooth.push_back(q);
            if (smooth.size() < 2) smooth.push_back(path.back());
            std::wstring text;
            if (!cjui::askText(hwnd(), L"A label", L"Its words. They follow the line you drew, read left to right.", text, L"Place it") || text.empty()) {
                invalidate();
                break;
            }
            remember("Label");
            const int li = shapesLayerFor(doc_, cur_, "Labels");
            cur_ = li;
            draw::Shape s;
            s.kind = draw::Shape::Kind::Label;
            s.pts = smooth;
            s.text = narrow(text);
            s.font = fontFile();
            s.size = labelSize_;
            s.halo = labelHalo_;
            s.stroke = colour_;
            doc_.layers[(size_t)li].shapes.push_back(s);
            useColour();
            changed({0, 0, doc_.w, doc_.h}, true);
            break;
        }
        case Tool::Compass:
        case Tool::ScaleBar: {
            lasso_.clear();
            draw::Shape s;
            s.kind = tool_ == Tool::Compass ? draw::Shape::Kind::Compass : draw::Shape::Kind::ScaleBar;
            draw::Pt end = p;
            if (tiny) end = {downDoc_.x + (tool_ == Tool::Compass ? 90.f : 300.f), downDoc_.y, 1};
            s.pts = {downDoc_, end};
            s.stroke = colour_;
            s.font = fontFile();
            s.width = 3;
            if (tool_ == Tool::ScaleBar) {
                std::wstring text = L"100 miles";
                if (!cjui::askText(hwnd(), L"A scale bar", L"The distance it stands for, as it's written at its end: 100 miles, 50 leagues, 3 days' ride.", text,
                                   L"Place it") || text.empty()) {
                    invalidate();
                    break;
                }
                s.text = narrow(text);
                s.size = std::max(16.0f, labelSize_ * 0.7f);
            }
            remember(tool_ == Tool::Compass ? "Compass rose" : "Scale bar");
            const int li = shapesLayerFor(doc_, cur_, "Labels");
            cur_ = li;
            doc_.layers[(size_t)li].shapes.push_back(s);
            changed({0, 0, doc_.w, doc_.h}, true);
            break;
        }
        case Tool::Move:
            dragShape_ = -1;
            if (l) l->pixels.compact();
            break;
        case Tool::Pin:
            dragPin_ = -1;
            break;
        default: break;
    }
    invalidate();
}

bool DrawingWindow::onWheel(float x, float y, float deltaLines) {
    if (panel_.contains(x, y)) {
        panelScroll_ = std::clamp(panelScroll_ - deltaLines * 40, 0.0f, std::max(0.0f, panelContent_));
        invalidate();
        return true;
    }
    if (!canvas_.contains(x, y)) return false;
    if (keyDown(VK_CONTROL) || !keyDown(VK_SHIFT)) zoomAt(x, y, std::pow(1.15f, deltaLines));
    else offX_ += deltaLines * 60, invalidate();
    return true;
}

bool DrawingWindow::onRightClick(float x, float y) {
    if (panel_.contains(x, y)) {   // a layer's menu
        const std::string h = hitAt(x, y);
        if (h.rfind("ly:", 0) == 0 || h.rfind("lyv:", 0) == 0) {
            const std::uint32_t id = (std::uint32_t)std::stoul(h.substr(h.find(':') + 1));
            const int i = draw::layerIndex(doc_, id);
            if (i >= 0) { layerMenu(i, x, y); return true; }
        }
        return false;
    }
    if (!canvas_.contains(x, y)) return false;
    using cjui::MenuItem;
    enum { Undo = 1, Redo, All, None, Invert, Clear, Fill, DelShape, Pick };
    std::vector<MenuItem> items = {MenuItem::item(L"Undo", Undo, L"Ctrl+Z", hist_.canUndo()), MenuItem::item(L"Redo", Redo, L"Ctrl+Y", hist_.canRedo()),
                                   MenuItem::sep(), MenuItem::item(L"Pick this colour", Pick, L"Alt+click"), MenuItem::sep(),
                                   MenuItem::item(L"Select all", All, L"Ctrl+A"), MenuItem::item(L"Select nothing", None, L"Ctrl+D", doc_.hasSelection),
                                   MenuItem::item(L"Invert the selection", Invert, L"Ctrl+Shift+I"),
                                   MenuItem::item(doc_.hasSelection ? L"Clear what's selected" : L"Clear the layer", Clear, L"Delete"),
                                   MenuItem::item(doc_.hasSelection ? L"Fill what's selected" : L"Fill the layer", Fill)};
    draw::Layer* l = layer();
    const bool vec = l && l->kind == draw::Layer::Kind::Vector;
    const int shape = vec ? draw::shapeAt(l->shapes, toDocX(x), toDocY(y), 6 / scale_) : -1;
    if (shape >= 0) items.push_back(MenuItem::item(L"Delete this shape", DelShape));
    POINT pt;
    GetCursorPos(&pt);
    const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
    switch (c) {
        case Undo: undo(); break;
        case Redo: redo(); break;
        case Pick: { const Rgba s = draw::sample(doc_, (int)toDocX(x), (int)toDocY(y), &caches_); if (s.a) setColour(s); break; }
        case All: remember("Select all"); draw::selectAll(doc_); selChanged_ = true; break;
        case None: remember("Select nothing"); draw::selectNone(doc_); selChanged_ = true; break;
        case Invert: remember("Invert the selection"); draw::invertSelection(doc_); selChanged_ = true; break;
        case Clear: if (canPaint()) { remember("Clear"); changed(draw::clearSelection(doc_, cur_)); } break;
        case Fill: if (canPaint()) { remember("Fill"); changed(draw::fillSelection(doc_, cur_, colour_)); useColour(); } break;
        case DelShape:
            remember("Delete a shape");
            l->shapes.erase(l->shapes.begin() + shape);
            selShapeIndex_ = -1;
            changed({0, 0, doc_.w, doc_.h}, true);
            break;
        default: break;
    }
    invalidate();
    return true;
}

bool DrawingWindow::onKeyDown(WPARAM vk, bool ctrl, bool shift) {
    if (ctrl) {
        switch (vk) {
            case 'Z': shift ? redo() : undo(); return true;
            case 'Y': redo(); return true;
            case 'S': save(shift); return true;
            case 'O': openFile(); return true;
            case 'N': newDrawing(); return true;
            case 'E': exportPng(); return true;
            case 'A': remember("Select all"); draw::selectAll(doc_); selChanged_ = true; invalidate(); return true;
            case 'D': if (doc_.hasSelection) { remember("Select nothing"); draw::selectNone(doc_); selChanged_ = true; invalidate(); } return true;
            case 'I': if (shift) { remember("Invert the selection"); draw::invertSelection(doc_); selChanged_ = true; invalidate(); } return true;
            case '0': fitView(); return true;
            case '1': { const float k = 1 / scale_; zoomAt(canvas_.x + canvas_.w / 2, canvas_.y + canvas_.h / 2, k); return true; }
            case VK_OEM_PLUS: case VK_ADD: zoomAt(canvas_.x + canvas_.w / 2, canvas_.y + canvas_.h / 2, 1.25f); return true;
            case VK_OEM_MINUS: case VK_SUBTRACT: zoomAt(canvas_.x + canvas_.w / 2, canvas_.y + canvas_.h / 2, 0.8f); return true;
            default: return false;
        }
    }
    switch (vk) {
        case 'B': tool_ = Tool::Brush; break;
        case 'E': tool_ = Tool::Eraser; break;
        case 'G': tool_ = Tool::Fill; break;
        case 'I': tool_ = Tool::Picker; break;
        case 'M': tool_ = Tool::Select; break;
        case 'V': tool_ = Tool::Move; break;
        case 'U': tool_ = Tool::Shape; break;
        case 'T': tool_ = Tool::Text; break;
        case VK_OEM_4: brush().size = std::max(1.0f, brush().size / 1.2f); break;    // [
        case VK_OEM_6: brush().size = std::min(1000.0f, brush().size * 1.2f); break; // ]
        case VK_SPACE: spaceHeld_ = true; return true;
        case VK_DELETE:
        case VK_BACK: {
            draw::Layer* l = layer();
            if (l && l->kind == draw::Layer::Kind::Vector && selShapeIndex_ >= 0 && selShapeIndex_ < (int)l->shapes.size()) {
                remember("Delete a shape");
                l->shapes.erase(l->shapes.begin() + selShapeIndex_);
                selShapeIndex_ = -1;
                changed({0, 0, doc_.w, doc_.h}, true);
            } else if (canPaint()) {
                remember("Clear");
                changed(draw::clearSelection(doc_, cur_));
            }
            break;
        }
        case VK_ESCAPE:
            if (down_) { cancelStroke(); down_ = false; }
            else if (doc_.hasSelection) { remember("Select nothing"); draw::selectNone(doc_); selChanged_ = true; }
            break;
        default: return false;
    }
    invalidate();
    return true;
}

LRESULT DrawingWindow::onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) {
    switch (msg) {
        case WM_POINTERDOWN:
        case WM_POINTERUPDATE:
        case WM_POINTERUP:
            if (pointerInput(msg, wp)) { handled = true; return 0; }
            return 0;
        case WM_KEYUP:
            if (wp == VK_SPACE) spaceHeld_ = false;
            return 0;
        case WM_COPYDATA: {
            const auto* cd = reinterpret_cast<const COPYDATASTRUCT*>(lp);
            if (cd && cd->dwData == kOpenMessage && cd->cbData >= sizeof(wchar_t) && cd->cbData < 65536) {
                handled = true;
                openFromCommand(std::wstring(static_cast<const wchar_t*>(cd->lpData), cd->cbData / sizeof(wchar_t) - 1));
                return TRUE;
            }
            return 0;
        }
        case WM_CLOSE:
            if (!confirmDiscard()) { handled = true; return 0; }
            return 0;
        case WM_DROPFILES: {
            wchar_t f[MAX_PATH];
            if (DragQueryFileW(reinterpret_cast<HDROP>(wp), 0, f, MAX_PATH)) {
                const std::wstring path = f;
                std::wstring ext = std::filesystem::path(path).extension().wstring();
                for (auto& c : ext) c = (wchar_t)towlower(c);
                if (ext == L".nrdraw") { if (confirmDiscard()) openPath(path); }
                else {
                    int w = 0, h = 0;
                    std::vector<std::uint8_t> rgba;
                    if (draw::decodeImage(readAll(path), w, h, rgba)) {
                        remember("Picture as a layer");
                        draw::addPictureLayer(doc_, narrow(std::filesystem::path(path).stem().wstring()), w, h, rgba, true);
                        cur_ = (int)doc_.layers.size() - 1;
                        changed({0, 0, doc_.w, doc_.h});
                    } else flash(L"That file isn't a picture NorthRay Drawing can read (PNG, JPEG, BMP, GIF or TGA).", 6);
                }
            }
            DragFinish(reinterpret_cast<HDROP>(wp));
            handled = true;
            return 0;
        }
        default: return 0;
    }
}

void DrawingWindow::onTimer(UINT_PTR id) {
    if (id == kAirTimer && down_ && stroke_) {
        draw::Layer* l = layer();
        if (l) changed(onMask_ && l->hasMask ? stroke_->add(lastDoc_, nullptr, &l->mask) : stroke_->add(lastDoc_, &l->pixels, nullptr));
        return;
    }
    if (id == kLibraryTimer && lib_ && lib_->changedElsewhere()) {
        lib_->reload();   // places and pictures added in Writing Studio
        if (!doc_.mapEntryId.empty())
            for (auto& p : pins_)
                if (const studio::Entry* e = lib_->entry(p.entry)) p.name = widen(e->name);
        invalidate();
    }
}

// ------------------------------------------------------------------ files

bool DrawingWindow::confirmDiscard() {
    if (!unsaved_) return true;
    const int c = cjui::choiceBox(hwnd(), L"“" + (doc_.title.empty() ? std::wstring(L"Untitled") : widen(doc_.title)) + L"” has changes that aren't saved.",
                                  L"NorthRay Drawing", {L"Save them", L"Don't save", L"Cancel"}, 0);
    if (c == 0) return save(false);
    return c == 1;
}

void DrawingWindow::newDrawing() {
    if (!confirmDiscard()) return;
    const int c = cjui::choiceBox(hwnd(), L"What size? You can change it later (Canvas size… under Export ▾).", L"A new drawing",
                                  {L"Landscape (2400 × 1600)", L"Portrait page, A4 at 300 dpi (2480 × 3508)", L"Square (2048 × 2048)",
                                   L"A map (3600 × 2400, parchment, map mode)", L"Your own size…"},
                                  0);
    int w = 2400, h = 1600;
    bool map = false;
    switch (c) {
        case 0: break;
        case 1: w = 2480; h = 3508; break;
        case 2: w = 2048; h = 2048; break;
        case 3: w = 3600; h = 2400; map = true; break;
        case 4: {
            std::wstring v = L"2400 x 1600";
            if (!cjui::askText(hwnd(), L"Its size", L"Width × height in pixels, up to 12000 each: 3000 x 2000.", v, L"Make it")) return;
            if (swscanf(v.c_str(), L"%d %*[x×X*] %d", &w, &h) != 2 || w < 16 || h < 16 || w > draw::kMaxSide || h > draw::kMaxSide) {
                flash(L"Give two numbers from 16 to 12000, such as 3000 x 2000.", 6);
                return;
            }
            break;
        }
        default: return;
    }
    draw::Document d = draw::newDocument(w, h, map ? kParchment : Rgba{255, 255, 255, 255}, map);
    if (map) {
        draw::addLayer(d, draw::Layer::Kind::Raster, "Water");
        draw::addLayer(d, draw::Layer::Kind::Raster, "Features");
        draw::addLayer(d, draw::Layer::Kind::Vector, "Labels");
        mapKind_ = Brush::Kind::Coast;
    }
    timelapse_ = {};
    setDocument(std::move(d), {});
    if (map) cur_ = 0;
}

void DrawingWindow::openFile() {
    if (!confirmDiscard()) return;
    const COMDLG_FILTERSPEC types[] = {{L"Drawings and pictures", L"*.nrdraw;*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tga"}, {L"NorthRay drawings", L"*.nrdraw"}};
    std::wstring path;
    if (fileDialog(hwnd(), false, L"Open a drawing or a picture", types, 2, nullptr, path)) openPath(path);
}

void DrawingWindow::openPath(const std::wstring& path) {
    const std::string bytes = readAll(path);
    if (bytes.empty()) { flash(L"That file couldn't be read.", 5); return; }
    std::wstring ext = std::filesystem::path(path).extension().wstring();
    for (auto& c : ext) c = (wchar_t)towlower(c);
    if (ext == L".nrdraw") {
        draw::Document d;
        draw::Timelapse t;
        std::string err;
        if (!draw::loadFile(bytes, d, &t, err)) { cjui::messageBox(hwnd(), widen(err), L"NorthRay Drawing", MB_OK | MB_ICONWARNING); return; }
        timelapse_ = std::move(t);
        if (d.title.empty()) d.title = narrow(std::filesystem::path(path).stem().wstring());
        setDocument(std::move(d), path);
        if (!doc_.mapEntryId.empty() || !doc_.artworkId.empty() || !doc_.pieceKey.empty()) ensureLibrary();
        if (!doc_.mapEntryId.empty()) loadPins();
        return;
    }
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
    if (!draw::decodeImage(bytes, w, h, rgba)) { flash(L"That isn't a picture NorthRay Drawing can read (PNG, JPEG, BMP, GIF or TGA).", 6); return; }
    if (w > draw::kMaxSide || h > draw::kMaxSide) { flash(L"That picture is larger than 12000 pixels a side.", 6); return; }
    timelapse_ = {};
    setDocument(draw::documentFromPicture(w, h, rgba, narrow(std::filesystem::path(path).stem().wstring())), {});
    flash(L"Opened as a new drawing. Save keeps it as a NorthRay drawing; Export ▾ › A PNG picture writes a picture again.", 7);
}

bool DrawingWindow::save(bool as) {
    std::wstring path = path_;
    if (as || path.empty()) {
        const COMDLG_FILTERSPEC types[] = {{L"NorthRay drawing", L"*.nrdraw"}};
        if (!fileDialog(hwnd(), true, L"Save the drawing", types, 1, L"nrdraw", path, doc_.title.empty() ? L"Drawing" : widen(doc_.title))) return false;
    }
    const std::string bytes = draw::saveFile(doc_, &timelapse_);
    if (bytes.empty() || !writeAll(path, bytes)) {
        cjui::messageBox(hwnd(), L"The drawing couldn't be saved there. Check there's room on the drive and that the folder can be written to.",
                         L"Not saved", MB_OK | MB_ICONWARNING);
        return false;
    }
    path_ = path;
    if (doc_.title.empty()) doc_.title = narrow(std::filesystem::path(path).stem().wstring());
    unsaved_ = false;
    flash(L"Saved.", 2);
    invalidate();
    return true;
}

void DrawingWindow::exportPng() {
    const COMDLG_FILTERSPEC types[] = {{L"PNG picture", L"*.png"}};
    std::wstring path;
    if (!fileDialog(hwnd(), true, L"Export as a PNG picture", types, 1, L"png", path, doc_.title.empty() ? L"Drawing" : widen(doc_.title))) return;
    if (!writeAll(path, draw::flattenPng(doc_))) { flash(L"The picture couldn't be written there.", 6); return; }
    flash(L"Exported.", 3);
}

void DrawingWindow::exportGif() {
    if (timelapse_.frames.size() < 2) { flash(L"There's no timelapse yet: it grows as you draw (a picture a second at most).", 6); return; }
    const COMDLG_FILTERSPEC types[] = {{L"Animated GIF", L"*.gif"}};
    std::wstring path;
    if (!fileDialog(hwnd(), true, L"Export the timelapse", types, 1, L"gif", path, (doc_.title.empty() ? std::wstring(L"Drawing") : widen(doc_.title)) + L" timelapse"))
        return;
    const std::string gif = draw::timelapseGif(timelapse_);
    if (gif.empty() || !writeAll(path, gif)) { flash(L"The timelapse couldn't be written there.", 6); return; }
    flash(L"Exported the timelapse (" + std::to_wstring(timelapse_.frames.size()) + L" pictures).", 4);
}

void DrawingWindow::importPicture() {
    const COMDLG_FILTERSPEC types[] = {{L"Pictures", L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tga"}};
    std::wstring path;
    if (!fileDialog(hwnd(), false, L"A picture as a new layer", types, 1, nullptr, path)) return;
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
    if (!draw::decodeImage(readAll(path), w, h, rgba)) { flash(L"That isn't a picture NorthRay Drawing can read.", 6); return; }
    remember("Picture as a layer");
    draw::addPictureLayer(doc_, narrow(std::filesystem::path(path).stem().wstring()), w, h, rgba, true);
    cur_ = (int)doc_.layers.size() - 1;
    changed({0, 0, doc_.w, doc_.h});
}

void DrawingWindow::canvasSize() {
    std::wstring v = std::to_wstring(doc_.w) + L" x " + std::to_wstring(doc_.h);
    if (!cjui::askText(hwnd(), L"Canvas size", L"Width × height in pixels. The drawing stays centred; anything outside is cut off.", v, L"Change it")) return;
    int w = 0, h = 0;
    if (swscanf(v.c_str(), L"%d %*[x×X*] %d", &w, &h) != 2 || w < 16 || h < 16 || w > draw::kMaxSide || h > draw::kMaxSide) {
        flash(L"Give two numbers from 16 to 12000, such as 3000 x 2000.", 6);
        return;
    }
    remember("Canvas size");
    draw::Document d = doc_;
    draw::resizeCanvas(d, w, h, (w - doc_.w) / 2, (h - doc_.h) / 2);
    auto hist = std::move(hist_);
    const auto lapse = timelapse_;
    setDocument(std::move(d), path_);
    hist_ = std::move(hist);
    timelapse_ = lapse;
    unsaved_ = true;
}

void DrawingWindow::exportMenu(float, float) {
    using cjui::MenuItem;
    enum { Png = 1, Gif, Studio, Size, Picture };
    const bool linked = !doc_.mapEntryId.empty();
    const bool onMap = !doc_.pieceKey.empty();
    std::vector<MenuItem> items = {
        MenuItem::item(L"A PNG picture…", Png, L"Ctrl+E"),
        MenuItem::item(L"The timelapse as an animated GIF…", Gif, L"", timelapse_.frames.size() >= 2),
        MenuItem::sep(),
        MenuItem::item(onMap ? L"Save to the map picture in Writing Studio" : linked ? L"Save to the place's map in Writing Studio" : L"Save to Writing Studio's Artwork", Studio),
        MenuItem::sep(),
        MenuItem::item(L"Bring in a picture as a layer…", Picture),
        MenuItem::item(L"Canvas size…", Size),
    };
    POINT pt;
    GetCursorPos(&pt);
    switch (cjui::showMenu(hwnd(), items, pt, pal_)) {
        case Png: exportPng(); break;
        case Gif: exportGif(); break;
        case Studio: saveToLibrary(); break;
        case Picture: importPicture(); break;
        case Size: canvasSize(); break;
        default: break;
    }
}

// ------------------------------------------------------------------ Writing Studio's library

std::string DrawingWindow::studioLibraryFolder() const {
    const std::string text = readAll(knownFolder(FOLDERID_LocalAppData) + L"\\NorthRay\\Writing Studio\\settings.json");
    const auto j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_object()) {
        const std::string f = j.value("libraryFolder", std::string());
        if (!f.empty()) return f;
    }
    return narrow(knownFolder(FOLDERID_Profile) + L"\\Writing Studio Library");
}

bool DrawingWindow::ensureLibrary(const std::string& folderIn) {
    const std::string folder = folderIn.empty() ? (libFolder_.empty() ? studioLibraryFolder() : libFolder_) : folderIn;
    if (lib_ && folder == libFolder_) return true;
    std::error_code ec;
    if (!std::filesystem::exists(std::filesystem::path(widen(folder)) / L"library.db", ec)) {
        cjui::messageBox(hwnd(), L"There's no Writing Studio library at " + widen(folder) + L". Open Writing Studio once to make one.",
                         L"Writing Studio's library", MB_OK | MB_ICONINFORMATION);
        return false;
    }
    studio::OpenResult r;
    auto lib = studio::Library::open(folder, r, false);   // no backup: Writing Studio keeps those
    if (!lib) { flash(L"Writing Studio's library couldn't be opened: " + widen(r.error), 8); return false; }
    lib_ = std::move(lib);
    libFolder_ = folder;
    lib_->changedElsewhere();   // from now on
    return true;
}

void DrawingWindow::loadPins() {
    pins_.clear();
    if (!lib_ || doc_.mapEntryId.empty()) return;
    const studio::Entry* e = lib_->entry(doc_.mapEntryId);
    if (!e) return;
    for (const auto& p : e->pins) {
        const studio::Entry* o = lib_->entry(p.entry);
        if (!o || o->deleted) continue;
        pins_.push_back({p.entry, widen(o->name), (float)p.x, (float)p.y});
    }
}

void DrawingWindow::addPin(float dx, float dy) {
    if (doc_.mapEntryId.empty() || !lib_) {
        flash(L"Pins belong to a place's map in Writing Studio's bible: open one with Open ▾ › A place's map, then pin its places here.", 8);
        return;
    }
    const studio::Entry* map = lib_->entry(doc_.mapEntryId);
    if (!map) return;
    std::set<std::string> pinned;
    for (auto& p : pins_) pinned.insert(p.entry);
    using cjui::MenuItem;
    std::vector<MenuItem> items{MenuItem::heading(L"PIN ON THE MAP")};
    std::vector<std::string> ids;
    for (const studio::Entry* e : lib_->entriesOf(map->worldId, map->worldId.empty() ? map->bookId : studio::Id{})) {
        if (e->id == map->id || pinned.count(e->id) || ids.size() >= 60) continue;
        if (e->kind != "place" && e->kind != "realm" && e->kind != "group" && e->kind != "event" && e->kind != "character") continue;
        ids.push_back(e->id);
        items.push_back(MenuItem::item(widen(e->name) + L"   (" + widen(e->kind) + L")", (UINT)ids.size()));
    }
    if (ids.empty()) { flash(L"Every place in this world is already pinned (or the bible has none yet).", 6); return; }
    POINT pt;
    GetCursorPos(&pt);
    const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
    if (c < 1 || c > ids.size()) return;
    const studio::Entry* e = lib_->entry(ids[c - 1]);
    pins_.push_back({ids[c - 1], e ? widen(e->name) : L"", std::clamp(dx / doc_.w, 0.0f, 1.0f), std::clamp(dy / doc_.h, 0.0f, 1.0f)});
    unsaved_ = true;
    flash(L"Pinned. Save to the place's map (Export ▾) to show it in Writing Studio.", 5);
    invalidate();
}

void DrawingWindow::chooseFromLibrary(bool maps) {
    if (!confirmDiscard() || !ensureLibrary()) return;
    using cjui::MenuItem;
    std::vector<MenuItem> items;
    std::vector<std::string> ids;
    if (maps) {
        items.push_back(MenuItem::heading(L"A PLACE'S MAP"));
        for (const auto& w : lib_->worlds()) {
            if (w.deleted) continue;
            for (const studio::Entry* e : lib_->entriesOf(w.id)) {
                if ((e->kind != "place" && e->kind != "realm") || ids.size() >= 80) continue;
                ids.push_back(e->id);
                items.push_back(MenuItem::item(widen(e->name) + L"   · " + widen(w.name) + (e->mapBlob.empty() ? L"   (no map yet)" : L""), (UINT)ids.size()));
            }
        }
        if (ids.empty()) { flash(L"Writing Studio's bible has no places or realms yet. Add one there, then draw its map here.", 7); return; }
    } else {
        items.push_back(MenuItem::heading(L"WRITING STUDIO'S ARTWORK"));
        for (const studio::Artwork* a : lib_->liveArtworks()) {
            if (ids.size() >= 60) break;
            ids.push_back(a->id);
            items.push_back(MenuItem::item((a->name.empty() ? std::wstring(L"Untitled picture") : widen(a->name)) + L"   (" + std::to_wstring(a->width) + L" × " +
                                               std::to_wstring(a->height) + L")",
                                           (UINT)ids.size()));
        }
        if (ids.empty()) { flash(L"Writing Studio's Artwork has no pictures yet.", 6); return; }
    }
    POINT pt;
    GetCursorPos(&pt);
    const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
    if (c < 1 || c > ids.size()) return;
    if (maps) openMap(ids[c - 1]);
    else openArtwork(ids[c - 1]);
}

void DrawingWindow::openArtwork(const std::string& id) {
    if (!lib_) return;
    const studio::Artwork* a = lib_->artwork(id);
    if (!a) { flash(L"That picture isn't in Writing Studio's Artwork any more.", 6); return; }
    // Its drawing, with layers and timelapse, when it was made here; else the picture itself.
    const std::string src = lib_->setting("drawing:art:" + id);
    if (!src.empty()) {
        draw::Document d;
        draw::Timelapse t;
        std::string err;
        if (draw::loadFile(readAll(widen(lib_->blobPath(src))), d, &t, err)) {
            d.artworkId = id;
            timelapse_ = std::move(t);
            setDocument(std::move(d), {});
            return;
        }
    }
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
    if (!draw::decodeImage(readAll(widen(lib_->blobPath(a->blob))), w, h, rgba)) { flash(L"That picture couldn't be read.", 6); return; }
    draw::Document d = draw::documentFromPicture(w, h, rgba, a->name);
    d.artworkId = id;
    timelapse_ = {};
    setDocument(std::move(d), {});
}

void DrawingWindow::openPiece(const std::string& key) {
    if (!lib_) return;
    const size_t a = key.find(','), b = a == std::string::npos ? a : key.find(',', a + 1);
    if (b == std::string::npos) { flash(L"That map picture couldn't be found.", 6); return; }
    const std::string scope = key.substr(0, a), mapId = key.substr(a + 1, b - a - 1), pieceId = key.substr(b + 1);
    std::string blob, name;
    for (const auto& m : studio::worldmaps::load(*lib_, scope))
        if (m.id == mapId)
            for (const auto& p : m.pieces)
                if (p.id == pieceId) { blob = p.blob; name = p.name.empty() ? m.name : p.name; }
    if (blob.empty()) { flash(L"That picture isn't on the map any more.", 6); return; }
    // Its drawing, with layers and timelapse, when it was edited here before; else the picture itself.
    const std::string src = lib_->setting("drawing:piece:" + pieceId);
    if (!src.empty()) {
        draw::Document d;
        draw::Timelapse t;
        std::string err;
        if (draw::loadFile(readAll(widen(lib_->blobPath(src))), d, &t, err)) {
            d.pieceKey = key;
            timelapse_ = std::move(t);
            setDocument(std::move(d), {});
            return;
        }
    }
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
    if (!draw::decodeImage(readAll(widen(lib_->blobPath(blob))), w, h, rgba)) { flash(L"That picture couldn't be read.", 6); return; }
    draw::Document d = draw::documentFromPicture(w, h, rgba, name);
    d.pieceKey = key;
    timelapse_ = {};
    setDocument(std::move(d), {});
    flash(L"A picture from the map. Export ▾ › Save to the map picture puts what you draw back on the map.", 8);
}

void DrawingWindow::openMap(const std::string& entryId) {
    if (!lib_) return;
    const studio::Entry* e = lib_->entry(entryId);
    if (!e) { flash(L"That place isn't in the bible any more.", 6); return; }
    draw::Document d;
    bool done = false;
    const std::string src = lib_->setting("drawing:map:" + entryId);
    if (!src.empty()) {
        draw::Timelapse t;
        std::string err;
        if (draw::loadFile(readAll(widen(lib_->blobPath(src))), d, &t, err)) { timelapse_ = std::move(t); done = true; }
    }
    if (!done && !e->mapBlob.empty()) {
        int w = 0, h = 0;
        std::vector<std::uint8_t> rgba;
        if (draw::decodeImage(readAll(widen(lib_->blobPath(e->mapBlob))), w, h, rgba)) {
            d = draw::documentFromPicture(w, h, rgba, e->name);
            d.layers[0].name = "The map as it was";
            draw::addLayer(d, draw::Layer::Kind::Raster, "Features");
            draw::addLayer(d, draw::Layer::Kind::Vector, "Labels");
            timelapse_ = {};
            done = true;
        }
    }
    if (!done) {
        d = draw::newDocument(3600, 2400, kParchment, true);
        draw::addLayer(d, draw::Layer::Kind::Raster, "Water");
        draw::addLayer(d, draw::Layer::Kind::Raster, "Features");
        draw::addLayer(d, draw::Layer::Kind::Vector, "Labels");
        timelapse_ = {};
    }
    d.map = true;
    d.mapEntryId = entryId;
    d.title = e->name + " map";
    setDocument(std::move(d), {});
    cur_ = 0;
    flash(L"The map of " + widen(e->name) + L". Pin its places with the Pin tool; Export ▾ › Save to the place's map shows it in Writing Studio.", 8);
}

void DrawingWindow::saveToLibrary() {
    if (!ensureLibrary()) return;
    const std::string png = draw::flattenPng(doc_);
    const std::string source = lib_->storeBlob(draw::saveFile(doc_, &timelapse_));
    if (png.empty() || source.empty()) { flash(L"It couldn't be saved into the library: " + widen(lib_->lastError()), 8); return; }
    if (!doc_.pieceKey.empty()) {   // a picture on a world map: the same place on the map, now this picture
        const size_t a = doc_.pieceKey.find(','), b = a == std::string::npos ? a : doc_.pieceKey.find(',', a + 1);
        if (b == std::string::npos) { flash(L"That map picture couldn't be found.", 6); return; }
        const std::string scope = doc_.pieceKey.substr(0, a), mapId = doc_.pieceKey.substr(a + 1, b - a - 1), pieceId = doc_.pieceKey.substr(b + 1);
        auto maps = studio::worldmaps::load(*lib_, scope);
        bool found = false;
        const std::string newBlob = lib_->storeBlob(png);
        for (auto& m : maps)
            if (m.id == mapId)
                for (auto& p : m.pieces)
                    if (p.id == pieceId && !newBlob.empty()) {
                        // Its size on the map keeps its width; the height follows the new picture's shape.
                        const double ratio = doc_.h > 0 && doc_.w > 0 ? (double)doc_.h / doc_.w : p.h / std::max(1.0, p.w);
                        p.blob = newBlob;
                        p.h = p.w * ratio;
                        found = true;
                    }
        if (!found || !studio::worldmaps::save(*lib_, scope, maps)) { flash(L"The picture couldn't be put back on the map.", 8); return; }
        lib_->setSetting("drawing:piece:" + pieceId, source);
        flash(L"Saved. The map in Writing Studio shows the new picture.", 6);
    } else if (!doc_.mapEntryId.empty()) {
        const studio::Entry* e = lib_->entry(doc_.mapEntryId);
        if (!e) { flash(L"That place isn't in the bible any more.", 6); return; }
        studio::Entry u = *e;
        u.mapBlob = lib_->storeBlob(png);
        u.pins.clear();
        for (auto& p : pins_) u.pins.push_back({p.entry, p.x, p.y});
        if (u.mapBlob.empty() || !lib_->updateEntry(u)) { flash(L"The map couldn't be saved: " + widen(lib_->lastError()), 8); return; }
        lib_->setSetting("drawing:map:" + doc_.mapEntryId, source);
        flash(L"Saved as " + widen(e->name) + L"'s map in Writing Studio, with " + std::to_wstring(pins_.size()) + L" pins.", 6);
    } else {
        const bool had = !doc_.artworkId.empty();
        const studio::Id id = lib_->addArtwork(png, doc_.title.empty() ? std::string("Drawing") : doc_.title, "Drawn in NorthRay Drawing");
        if (id.empty()) { flash(L"It couldn't be added to Writing Studio's Artwork: " + widen(lib_->lastError()), 8); return; }
        lib_->setSetting("drawing:art:" + id, source);
        const bool same = had && id == doc_.artworkId;
        doc_.artworkId = id;
        flash(had && !same ? L"Saved to Writing Studio's Artwork as a new picture. Chapters using the earlier one keep it until you choose this one."
                           : L"Saved to Writing Studio's Artwork.",
              8);
    }
    unsaved_ = path_.empty() ? false : unsaved_;
    invalidate();
}

// ------------------------------------------------------------------ layers

void DrawingWindow::layerMenu(int index, float, float) {
    if (index < 0 || index >= (int)doc_.layers.size()) return;
    cur_ = index;
    draw::Layer& l = doc_.layers[(size_t)index];
    using cjui::MenuItem;
    enum { Rename = 1, Dup, Merge, Del, AddMask, DelMask, MaskOn, OnMask, Lock, Alpha, Up, Down, Pixels, BlendBase = 100 };
    std::vector<MenuItem> blends;
    for (std::size_t i = 0; i < draw::blendModes().size(); ++i)
        blends.push_back(MenuItem::item(widen(draw::blendModes()[i].second), (UINT)(BlendBase + i), L"", true, draw::blendModes()[i].first == l.blend));
    std::vector<MenuItem> items = {MenuItem::item(L"Rename…", Rename), MenuItem::item(L"Duplicate", Dup),
                                   MenuItem::item(L"Merge down", Merge, L"", index > 0), MenuItem::item(L"Delete", Del, L"", doc_.layers.size() > 1),
                                   MenuItem::sep(), MenuItem::sub(L"Blend mode", blends),
                                   MenuItem::item(L"Locked", Lock, L"", true, l.locked),
                                   MenuItem::item(L"Keep its transparency (paint only where it's drawn)", Alpha, L"", l.kind == draw::Layer::Kind::Raster, l.alphaLock),
                                   MenuItem::sep()};
    if (!l.hasMask) items.push_back(MenuItem::item(L"Add a mask", AddMask));
    else {
        items.push_back(MenuItem::item(onMask_ ? L"Draw on the layer" : L"Draw on the mask", OnMask));
        items.push_back(MenuItem::item(L"Mask on", MaskOn, L"", true, l.maskOn));
        items.push_back(MenuItem::item(L"Remove the mask", DelMask));
    }
    items.push_back(MenuItem::sep());
    items.push_back(MenuItem::item(L"Move up", Up, L"", index + 1 < (int)doc_.layers.size()));
    items.push_back(MenuItem::item(L"Move down", Down, L"", index > 0));
    if (l.kind == draw::Layer::Kind::Vector) items.push_back(MenuItem::item(L"Turn into pixels", Pixels));
    POINT pt;
    GetCursorPos(&pt);
    const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
    const IRect all{0, 0, doc_.w, doc_.h};
    if (c >= BlendBase && c < BlendBase + draw::blendModes().size()) {
        remember("Blend mode");
        doc_.layers[(size_t)index].blend = draw::blendModes()[c - BlendBase].first;
        changed(all);
        return;
    }
    switch (c) {
        case Rename: {
            std::wstring v = widen(l.name);
            if (!cjui::askText(hwnd(), L"Rename the layer", L"Its name.", v, L"Rename") || v.empty()) return;
            remember("Rename a layer");
            doc_.layers[(size_t)index].name = narrow(v);
            break;
        }
        case Dup: remember("Duplicate a layer"); draw::duplicateLayer(doc_, index); cur_ = index + 1; changed(all, true); break;
        case Merge: remember("Merge down"); draw::mergeDown(doc_, index); cur_ = index - 1; changed(all, true); break;
        case Del:
            remember("Delete a layer");
            doc_.layers.erase(doc_.layers.begin() + index);
            cur_ = std::clamp(index - 1, 0, (int)doc_.layers.size() - 1);
            onMask_ = false;
            changed(all, true);
            flashUndo(L"Deleted the layer.", [this] { undo(); });
            break;
        case AddMask: remember("Add a mask"); doc_.layers[(size_t)index].hasMask = true; doc_.layers[(size_t)index].mask.resize(doc_.w, doc_.h, 255); onMask_ = true;
            flash(L"Drawing on the mask: black hides the layer, white shows it again.", 6); break;
        case DelMask: remember("Remove a mask"); doc_.layers[(size_t)index].hasMask = false; doc_.layers[(size_t)index].mask.clear(); onMask_ = false; changed(all); break;
        case MaskOn: remember("Mask on or off"); doc_.layers[(size_t)index].maskOn = !l.maskOn; changed(all); break;
        case OnMask: onMask_ = !onMask_; break;
        case Lock: remember("Lock"); doc_.layers[(size_t)index].locked = !l.locked; break;
        case Alpha: remember("Keep transparency"); doc_.layers[(size_t)index].alphaLock = !l.alphaLock; break;
        case Up: remember("Move a layer"); std::swap(doc_.layers[(size_t)index], doc_.layers[(size_t)index + 1]); cur_ = index + 1; changed(all); break;
        case Down: remember("Move a layer"); std::swap(doc_.layers[(size_t)index], doc_.layers[(size_t)index - 1]); cur_ = index - 1; changed(all); break;
        case Pixels: remember("Turn into pixels"); draw::flattenVector(doc_.layers[(size_t)index], doc_.w, doc_.h); changed(all, true); break;
        default: break;
    }
    invalidate();
}

// ------------------------------------------------------------------ drawing the window

float DrawingWindow::chip(const std::string& id, float x, float y, const std::wstring& label, bool on, std::function<void()> act, const std::wstring& tip) {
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

void DrawingWindow::drawFrame(float W, float H) {
    if (selChanged_) makeSelectionEdge();
    drawTop({0, 0, W, kTopH});
    const Rect inner = beginZoomArea({0, kTopH, W, H - kTopH});
    drawRail({inner.x, inner.y, kRailW, inner.h});
    panel_ = {inner.right() - kPanelW, inner.y, kPanelW, inner.h};
    drawCanvas({inner.x + kRailW, inner.y, inner.w - kRailW - kPanelW, inner.h});
    drawPanel(panel_);
    drawToast(inner);
    endZoomArea();
}

void DrawingWindow::drawTop(const Rect& r) {
    nr::nightSky(gfx_, r, 0, 0.9f, 37);
    nr::auroraBand(gfx_, {r.x, r.y, r.w, 3}, pal_.dark);
    gfx_.text(L"NorthRay Drawing", {r.x + 18, r.y, 220, r.h}, Font::Wordmark, nr::kNightInk, {Align::Left, false, false, true});
    float x = r.x + 230;
    const float y = r.y + (r.h - 30) / 2;
    auto bar = [&](const std::string& id, const std::wstring& label, std::function<void()> act, const std::wstring& tip) {
        const float w = gfx_.measureWidth(label, Font::Small) + 22;
        const Rect b{x, y, w, 30};
        addHit(id, b, std::move(act));
        tooltip(id, tip);
        const float hv = hoverAmount(id);
        gfx_.fillRounded(b, 8, Color{1, 1, 1, 0.06f + 0.1f * hv});
        gfx_.text(label, b, Font::Small, nr::kNightInk, {Align::Center, false, false, true});
        if (focused(id)) focusRing(b);
        x += w + 6;
    };
    bar("top:new", L"New", [this] { newDrawing(); }, L"A new drawing or map   Ctrl+N");
    bar("top:open", L"Open ▾", [this] {
        using cjui::MenuItem;
        POINT pt;
        GetCursorPos(&pt);
        switch (cjui::showMenu(hwnd(), {MenuItem::item(L"A drawing or a picture…", 1, L"Ctrl+O"), MenuItem::sep(),
                                        MenuItem::item(L"A picture from Writing Studio's Artwork…", 2), MenuItem::item(L"A place's map from Writing Studio's bible…", 3)},
                                pt, pal_)) {
            case 1: openFile(); break;
            case 2: chooseFromLibrary(false); break;
            case 3: chooseFromLibrary(true); break;
            default: break;
        }
    }, L"A drawing, a picture, or art and maps from Writing Studio");
    bar("top:save", L"Save", [this] { save(false); }, L"Save the drawing, with its layers and timelapse   Ctrl+S (Ctrl+Shift+S: as another file)");
    bar("top:export", L"Export ▾", [this] { exportMenu(0, 0); }, L"A picture, the timelapse, or into Writing Studio");
    x += 10;
    bar("top:undo", L"↶ Undo", [this] { undo(); }, hist_.canUndo() ? L"Undo " + widen(hist_.undoName()) + L"   Ctrl+Z" : L"Nothing to undo");
    bar("top:redo", L"↷ Redo", [this] { redo(); }, hist_.canRedo() ? L"Redo " + widen(hist_.redoName()) + L"   Ctrl+Y" : L"Nothing to redo");
    x += 10;
    bar("top:map", doc_.map ? L"◉ Map mode" : L"○ Map mode", [this] {
        remember(doc_.map ? "Map mode off" : "Map mode on");
        doc_.map = !doc_.map;
        if (doc_.map && !draw::isMapBrush(mapKind_)) mapKind_ = Brush::Kind::Coast;
        if (!doc_.map && (tool_ == Tool::Compass || tool_ == Tool::ScaleBar || tool_ == Tool::Pin)) tool_ = Tool::Brush;
        invalidate();
    }, L"Map brushes (coast, rivers, mountains, hills, forests, roads), labels along a line, compass roses, scale bars and pins");
    const float right = r.right() - drawCaptionButtons(r, true) - 12;
    std::wstring title = (doc_.title.empty() ? std::wstring(L"Untitled") : widen(doc_.title)) + (unsaved_ ? L" •" : L"");
    if (!doc_.mapEntryId.empty()) title += L"   (a place's map in Writing Studio)";
    else if (!doc_.artworkId.empty()) title += L"   (from Writing Studio's Artwork)";
    gfx_.text(title, {x + 10, r.y, std::max(0.0f, right - x - 10), r.h}, Font::Small, nr::kNightMuted, {Align::Right, false, true, true});
}

void DrawingWindow::drawRail(const Rect& r) {
    gfx_.fill(r, pal_.sunken);
    gfx_.line(r.right() - 0.5f, r.y, r.right() - 0.5f, r.bottom(), pal_.rule);
    struct T { Tool t; const wchar_t* label; const wchar_t* tip; bool map; };
    static const T tools[] = {
        {Tool::Brush, L"Brush", L"Paint with the brush   B (Alt+click picks a colour)", false},
        {Tool::Eraser, L"Erase", L"Erase   E", false},
        {Tool::Fill, L"Fill", L"Fill an area of one colour   G", false},
        {Tool::Picker, L"Pick", L"Pick a colour from the drawing   I", false},
        {Tool::Select, L"Select", L"Select an area: painting stays inside it   M (Shift adds, Alt takes away)", false},
        {Tool::Move, L"Move", L"Move what's selected, the layer, or a shape   V", false},
        {Tool::Shape, L"Shape", L"Lines, boxes and ellipses on a shapes layer   U", false},
        {Tool::Text, L"Label", L"A label: drag along the line its words should follow   T", false},
        {Tool::Compass, L"Rose", L"A compass rose: drag from its centre outwards", true},
        {Tool::ScaleBar, L"Scale", L"A scale bar: drag along it", true},
        {Tool::Pin, L"Pin", L"Pin a place from the bible on this map; drag a pin to move it", true},
    };
    float y = r.y + 12;
    for (const auto& t : tools) {
        if (t.map && !doc_.map) continue;
        const std::string id = "tool:" + std::to_string((int)t.t);
        const Rect b{r.x + 8, y, r.w - 16, 40};
        addHit(id, b, [this, tt = t.t] { tool_ = tt; invalidate(); });
        tooltip(id, t.tip);
        const bool on = tool_ == t.t;
        gfx_.fillRounded(b, 9, on ? pal_.ribbon.withAlpha(0.2f) : pal_.surface.withAlpha(hoverAmount(id)));
        if (on) gfx_.strokeRounded(b, 9, pal_.ribbon);
        gfx_.text(t.label, b, on ? Font::SmallStrong : Font::Small, pal_.ink, {Align::Center, false, false, true});
        if (focused(id)) focusRing(b);
        y += 44;
    }
    // The colour, as a swatch at the bottom.
    const Rect sw{r.x + 14, r.bottom() - 62, r.w - 28, 44};
    gfx_.fillRounded(sw, 9, colourOf(colour_));
    gfx_.strokeRounded(sw, 9, pal_.rule);
}

void DrawingWindow::drawCanvas(const Rect& r) {
    canvas_ = r;
    gfx_.fill(r, pal_.dark ? Color{0.09f, 0.1f, 0.12f, 1} : Color{0.86f, 0.87f, 0.89f, 1});
    if (!fitted_) fitView();
    gfx_.pushClip(r);
    const Rect page{toScrX(0), toScrY(0), doc_.w * scale_, doc_.h * scale_};
    // A checkerboard behind transparent paper.
    if (doc_.paper.a < 255) {
        const float cell = 10;
        const Rect vis{std::max(page.x, r.x), std::max(page.y, r.y), 0, 0};
        const float x1 = std::min(page.right(), r.right()), y1 = std::min(page.bottom(), r.bottom());
        gfx_.fill({vis.x, vis.y, x1 - vis.x, y1 - vis.y}, Color{1, 1, 1, 1});
        for (float yy = page.y; yy < y1; yy += cell) {
            if (yy + cell < r.y) continue;
            for (float xx = page.x + (((int)((yy - page.y) / cell)) % 2) * cell; xx < x1; xx += cell * 2)
                if (xx + cell >= r.x) gfx_.fill({xx, yy, std::min(cell, x1 - xx), std::min(cell, y1 - yy)}, Color{0.85f, 0.85f, 0.87f, 1});
        }
    } else {
        softShadow(page, 2, 1);
    }
    refreshView();
    if (!bitmapMade_) {
        bitmapMade_ = gfx_.drawPixels(kCanvasKey, doc_.w, doc_.h, view_.data(), page, true);
        bitmapW_ = doc_.w;
        bitmapH_ = doc_.h;
    } else {
        gfx_.drawPixelsPart(kCanvasKey, {0, 0, (float)doc_.w, (float)doc_.h}, page, scale_ >= 2.0f);
    }
    // The selection's edge.
    if (doc_.hasSelection && !selBox_.empty()) {
        const Rect sb{toScrX((float)selBox_.x0), toScrY((float)selBox_.y0), selBox_.w() * scale_, selBox_.h() * scale_};
        if (!selEdge_.empty() && !gfx_.drawPixelsPart(kSelKey, {0, 0, (float)selBox_.w(), (float)selBox_.h()}, sb, true))
            gfx_.drawPixels(kSelKey, selBox_.w(), selBox_.h(), selEdge_.data(), sb, true);
        if (selEdge_.empty() || scale_ < 0.5f) gfx_.stroke(sb, pal_.focus, 1.2f);
    }
    // What's being dragged out.
    const Color guide = pal_.focus;
    if (down_ && !lasso_.empty()) {
        if ((tool_ == Tool::Select && selShape_ == SelShape::Lasso) || tool_ == Tool::Text)
            for (std::size_t i = 1; i < lasso_.size(); ++i) gfx_.line(toScrX(lasso_[i - 1].x), toScrY(lasso_[i - 1].y), toScrX(lasso_[i].x), toScrY(lasso_[i].y), guide, 1.5f);
        else if (lasso_.size() >= 2) {
            const float x0 = toScrX(lasso_[0].x), y0 = toScrY(lasso_[0].y), x1 = toScrX(lasso_[1].x), y1 = toScrY(lasso_[1].y);
            const Rect box{std::min(x0, x1), std::min(y0, y1), std::fabs(x1 - x0), std::fabs(y1 - y0)};
            const bool ellipse = (tool_ == Tool::Select && selShape_ == SelShape::Ellipse) || (tool_ == Tool::Shape && shapeKind_ == ShapeKind::Ellipse);
            if (tool_ == Tool::Compass) gfx_.circle(x0, y0, std::hypot(x1 - x0, y1 - y0), guide, false, 1.5f);
            else if (tool_ == Tool::ScaleBar || (tool_ == Tool::Shape && shapeKind_ == ShapeKind::Line)) gfx_.line(x0, y0, x1, y1, guide, 1.5f);
            else if (ellipse) gfx_.circle(box.x + box.w / 2, box.y + box.h / 2, 0, guide, false), gfx_.strokeRounded(box, std::min(box.w, box.h) / 2, guide, 1.5f);
            else gfx_.stroke(box, guide, 1.5f);
        }
    }
    if (stroke_ && stroke_->isMap()) {
        const auto& p = stroke_->path();
        for (std::size_t i = 1; i < p.size(); ++i) gfx_.line(toScrX(p[i - 1].x), toScrY(p[i - 1].y), toScrX(p[i].x), toScrY(p[i].y), colourOf(colour_).withAlpha(0.7f), 2);
    }
    // The chosen shape on a shapes layer.
    if (tool_ == Tool::Move && layer() && layer()->kind == draw::Layer::Kind::Vector && selShapeIndex_ >= 0 && selShapeIndex_ < (int)layer()->shapes.size()) {
        const IRect b = layer()->shapes[(size_t)selShapeIndex_].bounds();
        gfx_.stroke({toScrX((float)b.x0), toScrY((float)b.y0), b.w() * scale_, b.h() * scale_}, guide, 1.2f);
    }
    // Pins of a place's map.
    if (doc_.map && !pins_.empty())
        for (std::size_t i = 0; i < pins_.size(); ++i) {
            const float px = toScrX(pins_[i].x * doc_.w), py = toScrY(pins_[i].y * doc_.h);
            gfx_.circle(px, py - 10, 7, pal_.live, true);
            gfx_.circle(px, py - 10, 7, Color{1, 1, 1, 0.9f}, false, 1.5f);
            gfx_.line(px, py - 3, px, py, pal_.live, 2);
            const float tw = gfx_.measureWidth(pins_[i].name, Font::Small) + 12;
            const Rect lb{px + 10, py - 22, tw, 20};
            gfx_.fillRounded(lb, 6, pal_.surface.withAlpha(0.92f));
            gfx_.text(pins_[i].name, lb, Font::Small, pal_.ink, {Align::Center, false, false, true});
        }
    // The brush's outline under the pointer.
    const float mx = mouseX(), my = mouseY();
    if (r.contains(mx, my) && !panning_ && (tool_ == Tool::Brush || tool_ == Tool::Eraser)) {
        const float d = (tool_ == Tool::Eraser ? brushes_[paintKind_ == Brush::Kind::Airbrush ? Brush::Kind::Soft : paintKind_].size : brush().size) * scale_;
        gfx_.circle(mx, my, std::max(2.0f, d / 2), Color{0, 0, 0, 0.55f}, false, 1.0f);
        gfx_.circle(mx, my, std::max(2.0f, d / 2) + 1, Color{1, 1, 1, 0.55f}, false, 1.0f);
    }
    gfx_.popClip();
    // Zoom and size, bottom left.
    const std::wstring info = std::to_wstring((int)std::lround(scale_ * 100)) + L"%   ·   " + sizeText(doc_) + (onMask_ ? L"   ·   drawing on the mask" : L"");
    gfx_.text(info, {r.x + 12, r.bottom() - 28, r.w - 24, 22}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
}

void DrawingWindow::drawPanel(const Rect& r) {
    gfx_.fill(r, pal_.sunken);
    gfx_.line(r.x + 0.5f, r.y, r.x + 0.5f, r.bottom(), pal_.rule);
    gfx_.pushClip(r);
    setHitClip(r);
    const float x = r.x + 16, w = r.w - 32;
    float y = r.y + 14 - panelScroll_;
    drawColour(x, y, w);
    drawToolOptions(x, y, w);
    drawLayers(x, y, w);
    y += gfx_.text(L"Everything here is drawn by hand. NorthRay Drawing has no generative AI.", {x, y, w, 40}, Font::Small, pal_.inkFaint) + 16;
    panelContent_ = std::max(0.0f, y + panelScroll_ - r.bottom());
    clearHitClip();
    gfx_.popClip();
}

void DrawingWindow::drawColour(float x, float& y, float w) {
    y += sectionLabel(x, y, w, L"COLOUR");
    const Rect sw{x, y, 54, 54};
    gfx_.fillRounded(sw, 9, colourOf(colour_));
    gfx_.strokeRounded(sw, 9, pal_.rule);
    linkButton("col:hex", x + 64, y + 14, widen(draw::hex(colour_)), [this] {
        std::wstring v = widen(draw::hex(colour_));
        if (!cjui::askText(hwnd(), L"The colour", L"As #RRGGBB.", v, L"Use it")) return;
        setColour(draw::hex(narrow(v)));
    });
    y += 62;
    // Hue, saturation and brightness.
    auto row = [&](const std::string& id, const wchar_t* label, float value, std::function<void(float)> set) {
        gfx_.text(label, {x, y, 76, 24}, Font::Small, pal_.inkMuted, {Align::Left, false, false, true});
        slider(id, {x + 80, y + 2, w - 80, 20}, value, std::move(set));
        y += 28;
    };
    // A strip of hues above the hue slider.
    for (int i = 0; i < 36; ++i) gfx_.fill({x + 80 + (w - 80) * i / 36.0f, y - 4, (w - 80) / 36.0f + 0.5f, 3}, colourOf(fromHsv(i * 10.0f, 0.8f, 0.9f)));
    row("col:h", L"Hue", hue_ / 360.0f, [this](float v) { hue_ = v * 360; setColour(fromHsv(hue_, sat_, val_), true); });
    row("col:s", L"Strength", sat_, [this](float v) { sat_ = v; setColour(fromHsv(hue_, sat_, val_), true); });
    row("col:v", L"Brightness", val_, [this](float v) { val_ = v; setColour(fromHsv(hue_, sat_, val_), true); });
    // Swatches: a basic set, map colours in map mode, then the recent ones.
    static const char* basic[] = {"#181C28", "#FFFFFF", "#7A7F8C", "#C8352E", "#E8883A", "#F2C94C", "#3E9B4F", "#2F80C8", "#6A4FC8", "#8B5A2B"};
    static const char* mapCols[] = {"#4A3A2A", "#EFE4CA", "#9CC3D8", "#5B8DB3", "#6F8F4E", "#3F5E34", "#A68B5B", "#8C7B6B", "#B04A3A", "#D9C9A0"};
    auto swatches = [&](const char* const* list, int n, const std::string& prefix) {
        float cx = x;
        for (int i = 0; i < n; ++i) {
            const Rgba c = draw::hex(list[i]);
            const std::string id = prefix + std::to_string(i);
            const Rect b{cx, y, 22, 22};
            addHit(id, b, [this, c] { setColour(c); });
            gfx_.fillRounded(b, 5, colourOf(c));
            gfx_.strokeRounded(b, 5, c == colour_ ? pal_.focus : pal_.rule, c == colour_ ? 2.0f : 1.0f);
            cx += 26;
            if (cx + 22 > x + w) { cx = x; y += 26; }
        }
        if (cx > x) y += 26;
    };
    swatches(basic, 10, "sw:b");
    if (doc_.map) swatches(mapCols, 10, "sw:m");
    if (!recent_.empty()) {
        std::vector<std::string> hexes;
        for (auto& c : recent_) hexes.push_back(draw::hex(c));
        std::vector<const char*> ptrs;
        for (auto& s : hexes) ptrs.push_back(s.c_str());
        swatches(ptrs.data(), (int)ptrs.size(), "sw:r");
    }
    drawBiblePalettes(x, y, w);
    y += 8;
}

// ------------------------------------------------------------------ bible palettes (0.2)

std::vector<std::string> DrawingWindow::linkedPages() const {
    std::vector<std::string> out = doc_.pageIds;
    if (!doc_.mapEntryId.empty() && std::find(out.begin(), out.end(), doc_.mapEntryId) == out.end()) out.push_back(doc_.mapEntryId);
    return out;
}

// The palette is the page's own, so a change here is a change on the page, and one made in Writing Studio shows here when
// the library timer reloads. Each write starts from the page as it is now, so neither side puts back an old copy.
void DrawingWindow::setPagePalette(const std::string& id, const std::vector<studio::Entry::Swatch>& p) {
    if (!lib_) return;
    lib_->reload();
    const studio::Entry* e = lib_->entry(id);
    if (!e) { flash(L"That page isn't in the bible any more.", 6); return; }
    studio::Entry u = *e;
    u.palette = p;
    if (!lib_->updateEntry(u)) { flash(L"The palette couldn't be saved: " + widen(lib_->lastError()), 8); return; }
    lib_->changedElsewhere();   // our own write isn't news
    invalidate();
}

void DrawingWindow::linkPage(const std::string& given) {
    if (!lib_ && !ensureLibrary()) return;
    std::string id = given;
    if (id.empty()) {
        using cjui::MenuItem;
        std::vector<MenuItem> items = {MenuItem::heading(L"LINK A BIBLE PAGE")};
        std::vector<std::string> ids;
        const auto have = linkedPages();
        for (const auto& w : lib_->worlds()) {
            if (w.deleted) continue;
            for (const studio::Entry* e : lib_->entriesOf(w.id)) {
                if (ids.size() >= 80 || std::find(have.begin(), have.end(), e->id) != have.end()) continue;
                ids.push_back(e->id);
                items.push_back(MenuItem::item(widen(e->name) + L"   (" + widen(e->kind) + L")" + (e->palette.empty() ? L"" : L"   ·  " + std::to_wstring(e->palette.size()) + L" colours"), (UINT)ids.size()));
            }
        }
        if (ids.empty()) { flash(L"There are no more bible pages to link.", 6); return; }
        POINT pt;
        GetCursorPos(&pt);
        const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
        if (c < 1 || c > ids.size()) return;
        id = ids[c - 1];
    }
    if (!lib_->entry(id)) { flash(L"That page isn't in the bible.", 6); return; }
    if (std::find(doc_.pageIds.begin(), doc_.pageIds.end(), id) == doc_.pageIds.end() && doc_.pageIds.size() < 12) {
        doc_.pageIds.push_back(id);
        unsaved_ = true;
    }
    invalidate();
}

void DrawingWindow::pageMenu(const std::string& id) {
    using cjui::MenuItem;
    enum { Add = 1, Import, Gpl, Ase, Unlink, Picture };
    const studio::Entry* e = lib_ ? lib_->entry(id) : nullptr;
    if (!e) return;
    std::vector<MenuItem> items = {
        MenuItem::item(L"Add the colour in use (" + widen(draw::hex(colour_)) + L")…", Add),
        MenuItem::item(L"Add colours from a palette file…", Import),
        MenuItem::sep(),
        MenuItem::item(L"Export as .gpl (GIMP, Krita)…", Gpl, L"", !e->palette.empty()),
        MenuItem::item(L"Export as .ase (Adobe)…", Ase, L"", !e->palette.empty()),
    };
    const bool own = std::find(doc_.pageIds.begin(), doc_.pageIds.end(), id) != doc_.pageIds.end();
    if (own) { items.push_back(MenuItem::sep()); items.push_back(MenuItem::item(L"Unlink this page", Unlink)); }
    POINT pt;
    GetCursorPos(&pt);
    const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
    auto swatches = e->palette;
    switch (c) {
        case Add: {
            const std::string hx = draw::hex(colour_);
            std::wstring name;
            if (!cjui::askText(hwnd(), L"Add to the palette", L"What is this colour for? (Hair, Cloak, Banner.) It can stay blank.", name, L"Add it")) return;
            std::string n = narrow(name);
            while (!n.empty() && n.back() == ' ') n.pop_back();
            const size_t before = swatches.size();
            studio::palette::mergeInto(swatches, {{n, studio::palette::normHex(hx)}});
            if (swatches.size() == before) { flash(L"The palette has that already.", 5); return; }
            setPagePalette(id, swatches);
            flash(L"Added to " + widen(e->name) + L"'s palette. It shows in Writing Studio too.", 5);
            break;
        }
        case Import: {
            const COMDLG_FILTERSPEC types[] = {{L"Palette files", L"*.gpl;*.ase"}};
            std::wstring path;
            if (!fileDialog(hwnd(), false, L"Add colours from a palette file", types, 1, nullptr, path)) return;
            const auto got = studio::palette::fromFile(readAll(path));
            if (got.empty()) { flash(L"That file has no colours this can read (GIMP, Krita .gpl; Adobe .ase).", 6); return; }
            const size_t before = swatches.size();
            studio::palette::mergeInto(swatches, got);
            if (swatches.size() == before) { flash(L"Every colour in that file is in the palette already.", 5); return; }
            setPagePalette(id, swatches);
            flash(L"Added " + std::to_wstring(swatches.size() - before) + L" colours.", 5);
            break;
        }
        case Gpl:
        case Ase: {
            const bool ase = c == Ase;
            const COMDLG_FILTERSPEC types[] = {{ase ? L"Adobe palette" : L"GIMP and Krita palette", ase ? L"*.ase" : L"*.gpl"}};
            std::wstring path;
            if (!fileDialog(hwnd(), true, L"Export the palette", types, 1, ase ? L"ase" : L"gpl", path, widen(e->name) + L" palette")) return;
            std::ofstream out(path.c_str(), std::ios::binary);
            out << (ase ? studio::palette::toAse(e->name, e->palette) : studio::palette::toGpl(e->name, e->palette));
            flash(out ? L"Palette saved." : L"Couldn't save the palette there.", 5);
            break;
        }
        case Unlink:
            doc_.pageIds.erase(std::remove(doc_.pageIds.begin(), doc_.pageIds.end(), id), doc_.pageIds.end());
            unsaved_ = true;
            invalidate();
            break;
        default: break;
    }
}

void DrawingWindow::drawBiblePalettes(float x, float& y, float w) {
    y += 6;
    y += sectionLabel(x, y, w, L"BIBLE PALETTES");
    const auto pages = linkedPages();
    if (!lib_ || pages.empty()) {
        gfx_.text(L"Link a bible page to use its named colours here, and add the ones you find back to it.", {x, y, w, 40}, Font::Small, pal_.inkMuted,
                  {Align::Left, true, false, false});
        y += 44;
    }
    for (const std::string& id : pages) {
        const studio::Entry* e = lib_ ? lib_->entry(id) : nullptr;
        if (!e) continue;
        gfx_.text(widen(e->name), {x, y, w - 36, 22}, Font::Small, pal_.ink, {Align::Left, false, false, true});
        addHit("bp:menu:" + id, {x + w - 30, y, 30, 22}, [this, id] { pageMenu(id); });
        gfx_.text(L"\u22EF", {x + w - 30, y, 30, 22}, Font::Small, pal_.inkMuted, {Align::Center, false, false, true});
        y += 24;
        float cx = x;
        for (size_t i = 0; i < e->palette.size() && i < 60; ++i) {
            const auto& s = e->palette[i];
            const Rgba c = draw::hex(s.hex);
            const Rect b{cx, y, 22, 22};
            addHit("bp:" + id + ":" + std::to_string(i), b, [this, c, n = widen(s.name), hx = s.hex] {
                setColour(c);
                flash((n.empty() ? std::wstring(L"Unnamed") : n) + L"   " + widen(hx), 3);
            });
            gfx_.fillRounded(b, 5, colourOf(c));
            gfx_.strokeRounded(b, 5, c == colour_ ? pal_.focus : pal_.rule, c == colour_ ? 2.0f : 1.0f);
            cx += 26;
            if (cx + 22 > x + w) { cx = x; y += 26; }
        }
        if (cx > x || e->palette.empty()) y += 26;
        if (e->palette.empty()) {
            gfx_.text(L"No colours yet. \u22EF adds the one in use.", {x, y - 24, w, 22}, Font::Small, pal_.inkMuted, {Align::Left, false, false, true});
        }
    }
    linkButton("bp:link", x, y, L"Link a bible page\u2026", [this] { linkPage(); });
    y += 30;
}

void DrawingWindow::drawToolOptions(float x, float& y, float w) {
    auto sliderRow = [&](const std::string& id, const std::wstring& label, float value01, const std::wstring& shown, std::function<void(float)> set) {
        gfx_.text(label, {x, y, 76, 24}, Font::Small, pal_.inkMuted, {Align::Left, false, false, true});
        slider(id, {x + 80, y + 2, w - 130, 20}, value01, std::move(set));
        gfx_.text(shown, {x + w - 46, y, 46, 24}, Font::Small, pal_.ink, {Align::Right, false, false, true});
        y += 28;
    };
    auto chips = [&](const std::vector<std::pair<std::wstring, bool>>& options, const std::string& prefix, std::function<void(int)> pick) {
        float cx = x;
        for (std::size_t i = 0; i < options.size(); ++i) {
            const float bw = gfx_.measureWidth(options[i].first, Font::Small) + 26;
            if (cx + bw > x + w) { cx = x; y += 32; }
            cx += chip(prefix + std::to_string(i), cx, y, options[i].first, options[i].second, [pick, i] { pick((int)i); });
        }
        y += 34;
    };
    // Brush size on a curve: fine control for small brushes.
    auto sizeRow = [&](Brush& b) {
        const float v = std::log(b.size) / std::log(600.0f);
        sliderRow("br:size", L"Size", std::clamp(v, 0.0f, 1.0f), std::to_wstring((int)std::lround(b.size)) + L" px", [this, &b](float t) {
            b.size = std::clamp(std::pow(600.0f, t), 1.0f, 600.0f);
            invalidate();
        });
    };
    switch (tool_) {
        case Tool::Brush:
        case Tool::Eraser: {
            y += sectionLabel(x, y, w, tool_ == Tool::Eraser ? L"ERASER" : L"BRUSH");
            if (tool_ == Tool::Brush) {
                std::vector<std::pair<std::wstring, bool>> opts;
                const Brush::Kind paint[] = {Brush::Kind::Pen, Brush::Kind::Pencil, Brush::Kind::Soft, Brush::Kind::Airbrush, Brush::Kind::Marker};
                const bool mapOn = doc_.map && draw::isMapBrush(mapKind_);
                for (auto k : paint) opts.push_back({widen(draw::brushName(k)), !mapOn && paintKind_ == k});
                chips(opts, "bk:", [this, paint](int i) { paintKind_ = paint[i]; if (doc_.map) mapKind_ = paint[i]; invalidate(); });
                if (doc_.map) {
                    gfx_.text(L"MAP BRUSHES", {x, y, w, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
                    y += 20;
                    const Brush::Kind mapKinds[] = {Brush::Kind::Coast, Brush::Kind::River, Brush::Kind::Mountains, Brush::Kind::Hills, Brush::Kind::Forest, Brush::Kind::Road};
                    std::vector<std::pair<std::wstring, bool>> mopts;
                    for (auto k : mapKinds) mopts.push_back({widen(draw::brushName(k)), mapOn && mapKind_ == k});
                    chips(mopts, "mk:", [this, mapKinds](int i) { mapKind_ = mapKinds[i]; invalidate(); });
                }
            }
            const Brush::Kind k = tool_ == Tool::Eraser ? (paintKind_ == Brush::Kind::Airbrush ? Brush::Kind::Soft : paintKind_) : activeKind();
            Brush& b = brushes_[k];
            sizeRow(b);
            sliderRow("br:op", L"Opacity", b.opacity, std::to_wstring((int)std::lround(b.opacity * 100)) + L"%", [this, &b](float t) { b.opacity = std::max(0.02f, t); invalidate(); });
            if (!draw::isMapBrush(k))
                sliderRow("br:hard", L"Hardness", b.hardness, std::to_wstring((int)std::lround(b.hardness * 100)) + L"%", [this, &b](float t) { b.hardness = t; invalidate(); });
            sliderRow("br:smooth", L"Smoothing", b.smoothing, std::to_wstring((int)std::lround(b.smoothing * 100)) + L"%", [this, &b](float t) { b.smoothing = t; invalidate(); });
            if (k == Brush::Kind::Coast) {
                gfx_.text(L"Water lines", {x, y, 76, 26}, Font::Small, pal_.inkMuted, {Align::Left, false, false, true});
                float cx = x + 80;
                cx += chip("rip:0", cx, y, L"None", b.ripples == 0, [&b, this] { b.ripples = 0; invalidate(); });
                cx += chip("rip:l", cx, y, L"Left", b.ripples == -1, [&b, this] { b.ripples = -1; invalidate(); }, L"On the left of the way you draw");
                chip("rip:r", cx, y, L"Right", b.ripples == 1, [&b, this] { b.ripples = 1; invalidate(); }, L"On the right of the way you draw");
                y += 34;
            }
            if (!draw::isMapBrush(k)) {
                float cx = x;
                cx += chip("pr:size", cx, y, L"Pressure: size", b.pressureSize, [&b, this] { b.pressureSize = !b.pressureSize; invalidate(); },
                           L"A pen pressed harder draws thicker (a mouse or finger always draws full size)");
                chip("pr:op", cx, y, L"Pressure: opacity", b.pressureOpacity, [&b, this] { b.pressureOpacity = !b.pressureOpacity; invalidate(); },
                     L"A pen pressed harder draws darker");
                y += 34;
            }
            if (draw::isMapBrush(k))
                y += gfx_.text(L"Draw the line: the shapes appear when you lift the pointer. Mountains and forests hide what's behind them.", {x, y, w, 50}, Font::Small,
                               pal_.inkMuted) + 8;
            break;
        }
        case Tool::Fill:
            y += sectionLabel(x, y, w, L"FILL");
            sliderRow("fill:tol", L"Tolerance", fillTolerance_ / 128.0f, std::to_wstring(fillTolerance_), [this](float t) { fillTolerance_ = (int)std::lround(t * 128); invalidate(); });
            chips({{L"By what's shown", fillAll_}, {L"By this layer", !fillAll_}}, "fill:by", [this](int i) { fillAll_ = i == 0; invalidate(); });
            break;
        case Tool::Picker:
            y += sectionLabel(x, y, w, L"PICK A COLOUR");
            y += gfx_.text(L"Click the drawing to take its colour there. Alt+click does the same with the brush, eraser or fill.", {x, y, w, 50}, Font::Small, pal_.inkMuted) + 10;
            break;
        case Tool::Select: {
            y += sectionLabel(x, y, w, L"SELECT");
            chips({{L"Box", selShape_ == SelShape::Rect}, {L"Ellipse", selShape_ == SelShape::Ellipse}, {L"Lasso", selShape_ == SelShape::Lasso}}, "sel:",
                  [this](int i) { selShape_ = (SelShape)i; invalidate(); });
            y += gfx_.text(L"Shift adds to the selection, Alt takes away. Painting, filling and erasing stay inside it; Move moves what's in it.", {x, y, w, 60},
                           Font::Small, pal_.inkMuted) + 8;
            float cx = x;
            cx += linkButton("sel:all", cx, y, L"All", [this] { remember("Select all"); draw::selectAll(doc_); selChanged_ = true; invalidate(); });
            cx += linkButton("sel:none", cx, y, L"None", [this] { remember("Select nothing"); draw::selectNone(doc_); selChanged_ = true; invalidate(); });
            linkButton("sel:inv", cx, y, L"Invert", [this] { remember("Invert the selection"); draw::invertSelection(doc_); selChanged_ = true; invalidate(); });
            y += 38;
            cx = x;
            cx += linkButton("sel:clear", cx, y, L"Clear it", [this] { if (canPaint()) { remember("Clear"); changed(draw::clearSelection(doc_, cur_)); } });
            linkButton("sel:fill", cx, y, L"Fill it", [this] { if (canPaint()) { remember("Fill"); changed(draw::fillSelection(doc_, cur_, colour_)); useColour(); } });
            y += 42;
            break;
        }
        case Tool::Move:
            y += sectionLabel(x, y, w, L"MOVE");
            y += gfx_.text(L"Drag to move what's selected on this layer, or the whole layer. On a shapes layer, drag a shape to move it; Delete removes the one "
                           L"you chose.",
                           {x, y, w, 70}, Font::Small, pal_.inkMuted) + 10;
            break;
        case Tool::Shape:
            y += sectionLabel(x, y, w, L"SHAPES");
            chips({{L"Line", shapeKind_ == ShapeKind::Line}, {L"Box", shapeKind_ == ShapeKind::Rect}, {L"Ellipse", shapeKind_ == ShapeKind::Ellipse}}, "shp:",
                  [this](int i) { shapeKind_ = (ShapeKind)i; invalidate(); });
            sliderRow("shp:w", L"Line width", std::clamp(shapeWidth_ / 60.0f, 0.0f, 1.0f), std::to_wstring((int)std::lround(shapeWidth_)) + L" px",
                      [this](float t) { shapeWidth_ = std::max(0.5f, t * 60); invalidate(); });
            chip("shp:fill", x, y, L"Filled", shapeFill_, [this] { shapeFill_ = !shapeFill_; invalidate(); }, L"Boxes and ellipses filled with the colour");
            y += 34;
            y += gfx_.text(L"Shapes go on a shapes layer and stay editable: move them, or delete one, with Move.", {x, y, w, 50}, Font::Small, pal_.inkMuted) + 8;
            break;
        case Tool::Text:
        case Tool::Compass:
        case Tool::ScaleBar: {
            y += sectionLabel(x, y, w, tool_ == Tool::Text ? L"LABELS" : tool_ == Tool::Compass ? L"COMPASS ROSE" : L"SCALE BAR");
            std::vector<std::pair<std::wstring, bool>> opts;
            for (std::size_t i = 0; i < fonts_.size(); ++i) opts.push_back({fonts_[i].first, (int)i == font_});
            if (opts.empty()) y += gfx_.text(L"No fonts were found for lettering.", {x, y, w, 30}, Font::Small, pal_.live) + 6;
            else chips(opts, "font:", [this](int i) { font_ = i; invalidate(); });
            if (tool_ != Tool::Compass)
                sliderRow("lab:size", L"Size", std::clamp((labelSize_ - 8) / 192.0f, 0.0f, 1.0f), std::to_wstring((int)std::lround(labelSize_)) + L" px",
                          [this](float t) { labelSize_ = 8 + t * 192; invalidate(); });
            if (tool_ == Tool::Text) {
                chip("lab:halo", x, y, L"Halo", labelHalo_, [this] { labelHalo_ = !labelHalo_; invalidate(); }, L"A paper-coloured edge round the letters, so they read over the map");
                y += 34;
                y += gfx_.text(L"Drag along the line the words should follow (a click makes a straight one), then type them.", {x, y, w, 50}, Font::Small,
                               pal_.inkMuted) + 8;
            }
            break;
        }
        case Tool::Pin: {
            y += sectionLabel(x, y, w, L"PINS");
            if (doc_.mapEntryId.empty() || !lib_)
                y += gfx_.text(L"Pins belong to a place's map in Writing Studio's bible. Open one with Open ▾ › A place's map, then click to pin its places.", {x, y, w, 70},
                               Font::Small, pal_.inkMuted) + 8;
            else {
                const studio::Entry* e = lib_->entry(doc_.mapEntryId);
                y += gfx_.text(L"The map of " + (e ? widen(e->name) : std::wstring(L"a place")) + L": click to pin a place, drag a pin to move it. Save to the place's "
                                                                                                  L"map (Export ▾) to show them in Writing Studio.",
                               {x, y, w, 80}, Font::Small, pal_.inkMuted) + 8;
                for (std::size_t i = 0; i < pins_.size(); ++i) {
                    gfx_.text(pins_[i].name, {x, y, w - 80, 24}, Font::Small, pal_.ink, {Align::Left, false, true, true});
                    linkButton("pin:x" + std::to_string(i), x + w - 74, y - 2, L"Unpin", [this, i] { if (i < pins_.size()) { pins_.erase(pins_.begin() + i); unsaved_ = true; invalidate(); } });
                    y += 30;
                }
            }
            break;
        }
    }
    y += 6;
}

void DrawingWindow::drawLayers(float x, float& y, float w) {
    y += sectionLabel(x, y, w, L"LAYERS");
    {
        float cx = x;
        cx += linkButton("ly:add", cx, y, L"+ Layer", [this] {
            remember("Add a layer");
            draw::addLayer(doc_, draw::Layer::Kind::Raster, "", cur_ + 1);
            cur_ = cur_ + 1;
            onMask_ = false;
            invalidate();
        });
        linkButton("ly:addv", cx, y, L"+ Shapes", [this] {
            remember("Add a shapes layer");
            draw::addLayer(doc_, draw::Layer::Kind::Vector, "", cur_ + 1);
            cur_ = cur_ + 1;
            onMask_ = false;
            invalidate();
        });
        y += 38;
    }
    for (int i = (int)doc_.layers.size() - 1; i >= 0; --i) {
        const draw::Layer& l = doc_.layers[(size_t)i];
        const std::string id = "ly:" + std::to_string(l.id);
        const Rect row{x - 4, y, w + 8, 34};
        addHit(id, row, [this, i] { if (cur_ != i) onMask_ = false; cur_ = i; selShapeIndex_ = -1; invalidate(); });
        tooltip(id, L"Right-click for its blend mode, mask, merging and more");
        const bool on = i == cur_;
        if (on || hoverAmount(id) > 0.01f) gfx_.fillRounded(row, 8, on ? pal_.ribbon.withAlpha(0.15f) : pal_.surface.withAlpha(hoverAmount(id)));
        // Seen or hidden.
        const std::string eye = "lyv:" + std::to_string(l.id);
        addHit(eye, {row.x + 4, row.y + 5, 26, 24}, [this, i] {
            remember("Show or hide a layer");
            doc_.layers[(size_t)i].visible = !doc_.layers[(size_t)i].visible;
            changed({0, 0, doc_.w, doc_.h});
        });
        tooltip(eye, l.visible ? L"Hide it" : L"Show it");
        gfx_.text(l.visible ? L"◉" : L"○", {row.x + 4, row.y, 26, row.h}, Font::Body, l.visible ? pal_.ink : pal_.inkFaint, {Align::Center, false, false, true});
        std::wstring name = widen(l.name);
        if (l.kind == draw::Layer::Kind::Vector) name += L"  · shapes";
        if (l.hasMask) name += on && onMask_ ? L"  · on its mask" : L"  · mask";
        if (l.blend != draw::Blend::Normal) name += L"  · " + widen(draw::blendModes()[(size_t)l.blend].second);
        gfx_.text(name, {row.x + 34, row.y, row.w - 70, row.h}, on ? Font::SmallStrong : Font::Small, l.visible ? pal_.ink : pal_.inkFaint, {Align::Left, false, true, true});
        if (l.locked) gfx_.text(L"🔒", {row.right() - 34, row.y, 26, row.h}, Font::Small, pal_.inkMuted, {Align::Center, false, false, true});
        if (focused(id)) focusRing(row);
        y += 36;
    }
    if (const draw::Layer* l = layer()) {
        y += 4;
        gfx_.text(L"Opacity", {x, y, 76, 24}, Font::Small, pal_.inkMuted, {Align::Left, false, false, true});
        slider("ly:op", {x + 80, y + 2, w - 130, 20}, l->opacity, [this](float t) {
            if (draw::Layer* m = layer()) {
                if (!hist_.canUndo() || hist_.undoName() != "Layer opacity") remember("Layer opacity");
                m->opacity = t;
                changed({0, 0, doc_.w, doc_.h});
            }
        });
        gfx_.text(std::to_wstring((int)std::lround(l->opacity * 100)) + L"%", {x + w - 46, y, 46, 24}, Font::Small, pal_.ink, {Align::Right, false, false, true});
        y += 30;
        linkButton("ly:more", x, y, L"More for this layer…", [this] { layerMenu(cur_, 0, 0); });
        y += 40;
    }
}

}  // namespace nrd
