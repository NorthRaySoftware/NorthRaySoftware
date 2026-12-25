// NorthRay Capture's window: the sources made in Capture (images, text, colours, slideshows,
// screen regions) and the exact controls every item has (opacity, position and size, rotation,
// duplicating). Settings are chosen from the item's menu, with typed values where a list isn't enough.
#include "capture_window.hpp"
#include "ncap/segment.hpp"

#include "log.hpp"

#include "video/design_render.hpp"
#include "video/web_source.hpp"
#include "audio/devices.hpp"
#include "cjui/dialog.hpp"

#include "ncap/aurora_sky.hpp"
#include "ncap/sourceutil.hpp"

#include <dwrite.h>
#include <shobjidl.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <cmath>

namespace ncap {

using cjui::MenuItem;
using video::ComPtr;
using cjui::narrow;
using cjui::widen;
using nlohmann::json;
namespace su = sourceutil;

namespace {

enum : UINT {
    // Made sources' own settings (madeCommand).
    CmdImageFile = 6000,
    CmdTextEdit, CmdTextBold, CmdTextItalic, CmdTextFontOther, CmdTextSizeOther, CmdTextColourOther, CmdTextOutlineColourOther, CmdTextWrap,
    CmdColourOther, CmdBoxSize, CmdSlideFolder, CmdSlideShuffle, CmdRegionAgain,
    CmdMediaPause, CmdMediaPlay, CmdMediaRestart, CmdMediaNext, CmdMediaLoop, CmdMediaShuffle, CmdMediaFiles, CmdDesignEdit, CmdMediaFromStart,
    // Music by genre (0.27): ticks for the genres that play, every one, and a genre as its own source.
    CmdGenre0 = 6030, CmdGenreAll = 6062, CmdGenreOwn0 = 6064,
    // Web pages (0.31).
    CmdWebReload = 6710, CmdWebAddress, CmdWebCss, CmdWebCssReset, CmdWebReloadShown, CmdWebPause, CmdWebSound0 = 6720, CmdWebFps0 = 6725,
    CmdWebZoom0 = 6730,
    CmdFont0 = 6100, CmdSize0 = 6200, CmdColour0 = 6300, CmdAlign0 = 6400, CmdOutline0 = 6500, CmdOutlineColour0 = 6600, CmdSeconds0 = 6700,
    // Any item (itemExtraCommand).
    CmdSkySpeed0 = 6750, CmdSkyBright0 = 6760, CmdSkyStars = 6770, CmdSkyBrand, CmdSkyC1, CmdSkyC2, CmdSkyNight, CmdSkyPulse = 6780, CmdSkyWave, CmdSkyStyle0 = 6785,
    CmdColourCorrect = 6990,   // (0.29) after the green screen's and pointer's commands
    // A camera's background and auto-framing (0.33).
    CmdBgKeep = 6860, CmdBgBlur, CmdBgRemove, CmdBlur0 = 6865, CmdEdge0 = 6870, CmdFraming = 6875, CmdZoom0 = 6876,
    CmdOpacity0 = 6800, CmdOpacityOther = 6850, CmdPlacement, CmdRotation, CmdDuplicate, CmdUngroup, CmdBorder,
    CmdGroupWith0 = 7000, CmdAddToGroup0 = 7500, CmdFollow0 = 8000, CmdUnfollow = 8400,
};

const wchar_t* kFonts[] = {L"Segoe UI", L"Segoe UI Black", L"Bahnschrift", L"Arial", L"Arial Black", L"Calibri", L"Cambria", L"Georgia",
                           L"Times New Roman", L"Trebuchet MS", L"Verdana", L"Consolas", L"Impact", L"Comic Sans MS", L"Segoe Print", L"Segoe Script"};
const int kSizes[] = {24, 32, 48, 64, 96, 128, 200};
struct Named { const wchar_t* name; const char* hex; };
const Named kColours[] = {{L"White", "#FFFFFF"}, {L"Black", "#000000"}, {L"NorthRay teal", "#3FCF8E"}, {L"Sky blue", "#4DA3FF"},
                          {L"Purple", "#7A5CFF"},  {L"Yellow", "#FFD23F"}, {L"Red", "#E0566A"},        {L"Dark blue", "#1E2A44"}};
const char* kAligns[] = {"left", "centre", "right"};
const wchar_t* kAlignNames[] = {L"Left", L"Centre", L"Right"};
const int kOutlines[] = {0, 2, 4, 8};
const wchar_t* kOutlineNames[] = {L"None", L"Thin", L"Medium", L"Thick"};
const int kSeconds[] = {3, 5, 10, 20, 60};
const int kOpacities[] = {100, 90, 75, 50, 25, 10};
const int kWebFps[] = {15, 30, 60};
const int kWebZooms[] = {50, 75, 100, 125, 150, 200};
constexpr std::size_t kMaxGenres = 32;

su::GenreMap genreMap(const json& s) {
    su::GenreMap out;
    if (s.is_object() && s.contains("genre") && s["genre"].is_object())
        for (auto& [k, v] : s["genre"].items())
            if (v.is_string()) out[k] = v.get<std::string>();
    return out;
}

std::vector<std::string> strings(const json& s, const char* key) {
    std::vector<std::string> out;
    if (s.is_object() && s.contains(key) && s[key].is_array())
        for (auto& v : s[key])
            if (v.is_string()) out.push_back(v.get<std::string>());
    return out;
}

std::string str(const json& j, const char* k, const std::string& fallback = {}) {
    return j.is_object() && j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : fallback;
}
double num(const json& j, const char* k, double fallback) { return j.is_object() && j.contains(k) && j[k].is_number() ? j[k].get<double>() : fallback; }
bool flag(const json& j, const char* k, bool fallback) { return j.is_object() && j.contains(k) && j[k].is_boolean() ? j[k].get<bool>() : fallback; }

bool fontInstalled(const wchar_t* family) {
    static ComPtr<IDWriteFontCollection> fonts = [] {
        ComPtr<IDWriteFactory> f;
        ComPtr<IDWriteFontCollection> c;
        if (SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(f.GetAddressOf()))))
            f->GetSystemFontCollection(&c);
        return c;
    }();
    if (!fonts) return false;
    UINT32 index = 0;
    BOOL exists = FALSE;
    return SUCCEEDED(fonts->FindFamilyName(family, &index, &exists)) && exists;
}

// Windows' own file or folder picker.
bool pick(HWND owner, bool folder, const wchar_t* title, std::wstring& out) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return false;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    dlg->SetTitle(title);
    if (!folder) {
        const COMDLG_FILTERSPEC types[] = {{L"Images", L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.tif;*.tiff;*.webp;*.heic"}, {L"All files", L"*.*"}};
        dlg->SetFileTypes(2, types);
    }
    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        PWSTR path = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            out = path;
            ok = true;
            CoTaskMemFree(path);
        }
        if (item) item->Release();
    }
    dlg->Release();
    return ok;
}

// Several files at once (a playlist).
bool pickMany(HWND owner, const wchar_t* title, std::vector<std::wstring>& out) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return false;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_ALLOWMULTISELECT);
    dlg->SetTitle(title);
    const COMDLG_FILTERSPEC types[] = {{L"Video and sound", L"*.mp4;*.m4v;*.mov;*.mkv;*.avi;*.wmv;*.webm;*.mp3;*.m4a;*.aac;*.wav;*.wma;*.flac"},
                                       {L"All files", L"*.*"}};
    dlg->SetFileTypes(2, types);
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItemArray* items = nullptr;
        if (SUCCEEDED(dlg->GetResults(&items))) {
            DWORD n = 0;
            items->GetCount(&n);
            for (DWORD i = 0; i < n && i < 500; ++i) {
                IShellItem* it = nullptr;
                PWSTR p = nullptr;
                if (SUCCEEDED(items->GetItemAt(i, &it)) && SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
                    out.push_back(p);
                    CoTaskMemFree(p);
                }
                if (it) it->Release();
            }
            items->Release();
        }
    }
    dlg->Release();
    return !out.empty();
}

std::string baseName(const std::wstring& path) {
    std::wstring n = path.substr(path.find_last_of(L"\\/") + 1);
    const std::size_t dot = n.rfind(L'.');
    if (dot != std::wstring::npos && dot > 0) n.resize(dot);
    return narrow(n);
}

// ---- the screen region picker: a still of the whole desktop, dimmed, in a full-screen window
// (not a see-through one: those behave differently from PC to PC). Drag a rectangle; the part
// inside shows at full brightness. Esc or a right-click cancels.

struct RegionPick {
    POINT a{}, b{};
    bool dragging = false, done = false, cancelled = false;
    HDC still = nullptr, dim = nullptr;   // the desktop as it was, and the same darkened
    int ox = 0, oy = 0;                   // the virtual desktop's top-left
};

// Where a mouse message happened, on the screen (not where the pointer is by the time it's handled).
POINT at(HWND h, LPARAM l) {
    POINT pt{(short)LOWORD(l), (short)HIWORD(l)};
    ClientToScreen(h, &pt);
    return pt;
}

LRESULT CALLBACK pickProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto* p = reinterpret_cast<RegionPick*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    switch (m) {
        case WM_LBUTTONDOWN:
            if (p) {
                p->a = at(h, l);
                p->b = p->a;
                p->dragging = true;
                SetCapture(h);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (p && p->dragging) {
                p->b = at(h, l);
                InvalidateRect(h, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (p && p->dragging) {
                p->b = at(h, l);
                p->dragging = false;
                p->done = true;
                ReleaseCapture();
            }
            return 0;
        case WM_KEYDOWN:
        case WM_RBUTTONDOWN:
            if (p && (m == WM_RBUTTONDOWN || w == VK_ESCAPE)) {
                p->cancelled = true;
                p->done = true;
            }
            return 0;
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr, IDC_CROSS));
            return TRUE;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT rc;
            GetClientRect(h, &rc);
            // Drawn off-screen, then shown at once (no flicker while dragging).
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);
            if (p && p->dim) BitBlt(mem, 0, 0, rc.right, rc.bottom, p->dim, 0, 0, SRCCOPY);
            RECT sel{};
            if (p && (p->dragging || p->done)) {
                POINT a = p->a, b = p->b;
                ScreenToClient(h, &a);
                ScreenToClient(h, &b);
                sel = {std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)};
                if (p->still) BitBlt(mem, sel.left, sel.top, sel.right - sel.left, sel.bottom - sel.top, p->still, sel.left, sel.top, SRCCOPY);
                HBRUSH edge = CreateSolidBrush(RGB(63, 207, 142));
                RECT r = sel;
                FrameRect(mem, &r, edge);
                InflateRect(&r, 1, 1);
                FrameRect(mem, &r, edge);
                DeleteObject(edge);
            }
            SetBkMode(mem, TRANSPARENT);
            SetTextColor(mem, RGB(232, 236, 245));
            HFONT f = CreateFontW(-22, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            HGDIOBJ oldFont = SelectObject(mem, f);
            RECT t{rc.left, rc.top + 40, rc.right, rc.top + 90};
            DrawTextW(mem, L"Drag across the part of the screen to capture.   Esc or right-click cancels.", -1, &t, DT_CENTER | DT_SINGLELINE);
            if (sel.right > sel.left) {
                wchar_t s[64];
                swprintf(s, 64, L"%ld × %ld", sel.right - sel.left, sel.bottom - sel.top);
                RECT tr{sel.left, sel.bottom + 6, sel.left + 300, sel.bottom + 34};
                DrawTextW(mem, s, -1, &tr, DT_LEFT | DT_SINGLELINE);
            }
            SelectObject(mem, oldFont);
            DeleteObject(f);
            BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, oldBmp);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(h, &ps);
            return 0;
        }
        default: return DefWindowProcW(h, m, w, l);
    }
}

bool pickScreenRegion(RECT& out) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = pickProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"NorthRayCaptureRegionPick";
        registered = RegisterClassW(&wc) != 0;
    }
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int w = GetSystemMetrics(SM_CXVIRTUALSCREEN), h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    RegionPick p;
    p.ox = x;
    p.oy = y;
    // The desktop as it is now, and a darkened copy of it.
    HDC screen = GetDC(nullptr);
    p.still = CreateCompatibleDC(screen);
    p.dim = CreateCompatibleDC(screen);
    HBITMAP stillBmp = CreateCompatibleBitmap(screen, w, h), dimBmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ s0 = SelectObject(p.still, stillBmp), d0 = SelectObject(p.dim, dimBmp);
    BitBlt(p.still, 0, 0, w, h, screen, x, y, SRCCOPY | CAPTUREBLT);
    ReleaseDC(nullptr, screen);
    RECT all{0, 0, w, h};
    HBRUSH dark = CreateSolidBrush(RGB(8, 12, 24));
    FillRect(p.dim, &all, dark);
    DeleteObject(dark);
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 110, 0};   // the still at ~43% over dark blue
    GdiAlphaBlend(p.dim, 0, 0, w, h, p.still, 0, 0, w, h, bf);

    HWND win = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"NorthRayCaptureRegionPick", L"Pick a region", WS_POPUP, x, y, w, h, nullptr,
                               nullptr, GetModuleHandleW(nullptr), nullptr);
    bool ok = false;
    if (win) {
        SetWindowLongPtrW(win, GWLP_USERDATA, (LONG_PTR)&p);
        SetWindowPos(win, HWND_TOPMOST, x, y, w, h, SWP_SHOWWINDOW);
        SetForegroundWindow(win);
        SetFocus(win);
        MSG msg;
        while (!p.done && IsWindow(win) && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        DestroyWindow(win);
        if (!p.cancelled) {
            out = {std::min(p.a.x, p.b.x), std::min(p.a.y, p.b.y), std::max(p.a.x, p.b.x), std::max(p.a.y, p.b.y)};
            ok = out.right - out.left >= 8 && out.bottom - out.top >= 8;
        }
    }
    SelectObject(p.still, s0);
    SelectObject(p.dim, d0);
    DeleteObject(stillBmp);
    DeleteObject(dimBmp);
    DeleteDC(p.still);
    DeleteDC(p.dim);
    return ok;
}

// The region as settings: the monitor with its centre, and the rectangle within that monitor.
bool regionSettings(const RECT& r, json& out) {
    const POINT c{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
    for (auto& m : video::listMonitors())
        if (PtInRect(&m.rect, c)) {
            RECT in{};
            IntersectRect(&in, &r, &m.rect);
            out = {{"monitor", narrow(m.device)},
                   {"x", in.left - m.rect.left},
                   {"y", in.top - m.rect.top},
                   {"w", in.right - in.left},
                   {"h", in.bottom - in.top},
                   {"method", "auto"},
                   {"cursor", true}};
            return true;
        }
    return false;
}

}  // namespace

// ---------------------------------------------------------------- adding

bool CaptureWindow::pickImageFile(std::wstring& path) { return pick(hwnd(), false, L"Choose a picture", path); }

void CaptureWindow::addImage() {
    std::wstring path;
    if (!pick(hwnd(), false, L"Choose an image", path)) return;
    addCapture(SourceKind::Image, baseName(path), json{{"file", narrow(path)}}.dump());
}

void CaptureWindow::addText() {
    askText(L"The text (\\n starts a new line)", L"", [this](const std::wstring& v) {
        std::string t = narrow(v);
        for (std::size_t at = 0; (at = t.find("\\n", at)) != std::string::npos;) t.replace(at, 2, "\n");
        if (t.find_first_not_of(" \n") == std::string::npos) return;
        std::string name = t.substr(0, t.find('\n'));
        if (name.size() > 32) name = name.substr(0, 32);
        addCapture(SourceKind::Text, name,
                   json{{"text", t}, {"font", "Segoe UI"}, {"size", 64}, {"colour", "#FFFFFF"}, {"bold", true}, {"outline", 4}, {"outlineColour", "#000000"}}
                       .dump());
    });
}

// The aurora sky's colours from the brand kit: its main, second and night colours.
void CaptureWindow::brandSky(aurora_sky::Settings& a) const {
    const design::Brand b = video::designBrand();
    if (const auto* c = design::brandColour(b, "primary")) a.colour1 = {c->colour.r, c->colour.g, c->colour.b, 255};
    if (const auto* c = design::brandColour(b, "secondary")) a.colour2 = {c->colour.r, c->colour.g, c->colour.b, 255};
    if (const auto* c = design::brandColour(b, "night")) a.night = {c->colour.r, c->colour.g, c->colour.b, 255};
}

// After the brand kit changes: every aurora sky that follows it takes the new colours.
void CaptureWindow::brandSkies() {
    bool changed = false;
    for (auto& s : scenes_.sources()) {
        if (s.kind != SourceKind::AuroraSky && s.kind != SourceKind::AuroraPulse) continue;
        aurora_sky::Settings a = aurora_sky::fromJson(s.settings);
        if (!a.followBrand) continue;
        const aurora_sky::Settings before = a;
        themeSky(a);
        if (a == before) continue;
        scenes_.setSourceSettings(s.id, aurora_sky::toJson(a));
        changed = true;
    }
    if (changed) {
        syncSources();
        scenesChanged();
    }
}

// The brand kit's intro or outro as a video source: once through, from the start each time its scene goes
// live, and following the kit (a new video in the kit replaces it here too).
void CaptureWindow::addBrandVideo(bool intro) {
    const design::Brand b = video::designBrand();
    const std::string& file = intro ? b.intro : b.outro;
    if (file.empty()) {
        flash(L"Add an intro or outro video to the brand kit first (Brand kit… in the overlay designer › Videos).", 7);
        return;
    }
    addCapture(SourceKind::Media, intro ? "Intro" : "Outro",
               json{{"files", {file}}, {"loop", false}, {"shuffle", false}, {"volume", 1.0}, {"muted", false}, {"fromStartWhenShown", true},
                    {"brandVideo", intro ? "intro" : "outro"}}
                   .dump());
}

// After the brand kit changes: intro and outro sources take its videos, and the stinger is reloaded.
void CaptureWindow::brandVideos() {
    const design::Brand b = video::designBrand();
    bool changed = false;
    for (auto& s : scenes_.sources()) {
        if (s.kind != SourceKind::Media || s.settings.find("brandVideo") == std::string::npos) continue;
        json j = json::parse(s.settings, nullptr, false);
        if (!j.is_object() || !j.contains("brandVideo") || !j["brandVideo"].is_string()) continue;
        const std::string& want = j["brandVideo"].get<std::string>() == "intro" ? b.intro : b.outro;
        if (want.empty()) continue;   // removed from the kit: keep the last one rather than show nothing
        if (j.contains("files") && j["files"].is_array() && j["files"].size() == 1 && j["files"][0] == want) continue;
        j["files"] = json::array({want});
        scenes_.setSourceSettings(s.id, j.dump());
        changed = true;
    }
    if (changed) {
        syncSources();
        scenesChanged();
    }
    if (settings_.transition.stingerFile == kBrandStinger) applyTransitionFiles(false);
}

void CaptureWindow::addAuroraSky() {
    aurora_sky::Settings a;
    themeSky(a);
    a.width = scenes_.canvasWidth;
    a.height = scenes_.canvasHeight;
    addCapture(SourceKind::AuroraSky, "Aurora sky", aurora_sky::toJson(a));
    flash(L"An aurora sky, in your brand colours. Right-click it for speed, brightness and colours; put it at the bottom of the scene.", 7);
}

void CaptureWindow::addAuroraPulse(bool wave) {
    aurora_sky::Settings a;
    themeSky(a);
    a.width = scenes_.canvasWidth;
    a.height = scenes_.canvasHeight;
    a.wave = wave;
    addCapture(SourceKind::AuroraPulse, wave ? "Aurora wave" : "Aurora pulse", aurora_sky::toJson(a));
    flash(wave ? L"Ribbons of aurora that flow with your Stream mix like a sound wave: bass on the left, treble on the right. Right-click it for Pulse or Wave."
               : L"An aurora that moves with your Stream mix: bass on the left, treble on the right. Right-click it for Pulse or Wave.", 7);
}

// The sound visualiser: while any aurora pulse exists, the Stream mix is read through a tap (as recordings
// do), analysed (core/visualiser) and its bands handed to the video thread. From the meter timer.
void CaptureWindow::visualiserTick() {
    bool wanted = false;
    for (auto& s : scenes_.sources()) wanted |= s.kind == SourceKind::AuroraPulse;
    if (!wanted) {
        if (visTap_) {
            mixer_.removeTap(visTap_);
            visTap_.reset();
            visAnalyser_.reset();
            video::setSoundBands({}, 0);
        }
        return;
    }
    if (!visTap_) {
        visTap_ = std::make_shared<audio::Tap>(0);   // the Stream mix
        visAnalyser_ = std::make_unique<visualiser::Analyser>(audio::kRate);
        mixer_.addTap(visTap_);
    }
    float frames[512 * audio::kChannels];
    float mono[512];
    for (;;) {
        const std::size_t n = visTap_->ring.read(frames, 512);
        if (n == 0) break;
        for (std::size_t i = 0; i < n; ++i) mono[i] = 0.5f * (frames[2 * i] + frames[2 * i + 1]);
        visAnalyser_->push(mono, n);
        if (n < 512) break;
    }
    video::setSoundBands(visAnalyser_->bands(), visAnalyser_->level());
}

void CaptureWindow::addColour() {
    askText(L"The colour, as #RRGGBB (or #RRGGBBAA to see through it)", L"#1E2A44", [this](const std::wstring& v) {
        su::Rgba c;
        if (!su::parseColour(narrow(v), c)) {
            flash(L"That isn't a colour: try #1E2A44, or #00000080 for half see-through black.", 6);
            return;
        }
        addCapture(SourceKind::Colour, "Colour " + su::colourText(c),
                   json{{"colour", su::colourText(c)}, {"width", scenes_.canvasWidth}, {"height", scenes_.canvasHeight}}.dump());
    });
}

void CaptureWindow::addSlideshow() {
    std::wstring folder;
    if (!pick(hwnd(), true, L"Choose a folder of images", folder)) return;
    addCapture(SourceKind::Slideshow, "Slideshow: " + baseName(folder + L".x"),
               json{{"folder", narrow(folder)}, {"seconds", 5}, {"shuffle", false}, {"width", scenes_.canvasWidth}, {"height", scenes_.canvasHeight}}.dump());
}

void CaptureWindow::addMedia() {
    std::vector<std::wstring> files;
    if (!pickMany(hwnd(), L"Choose video or sound files (several play in turn)", files)) return;
    json list = json::array();
    for (auto& f : files) list.push_back(narrow(f));
    const std::string name = files.size() == 1 ? baseName(files[0]) : "Playlist (" + std::to_string(files.size()) + " files)";
    addCapture(SourceKind::Media, name, json{{"files", list}, {"loop", true}, {"shuffle", false}, {"volume", 1.0}, {"muted", false}}.dump());
}

// Music: every sound file in a folder (not its sub-folders), shuffled and looping, a little quieter
// than full, and ducking under the first microphone (if there is one) so talking stays clear.
void CaptureWindow::addMusic() {
    std::wstring folder;
    if (!pick(hwnd(), true, L"Choose a folder of songs", folder)) return;
    std::vector<std::string> files;
    std::error_code ec;
    for (auto it = std::filesystem::directory_iterator(std::filesystem::path(folder), ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        std::string ext = narrow(it->path().extension().wstring());
        for (char& c : ext) c = (char)std::tolower((unsigned char)c);
        if (ext == ".mp3" || ext == ".m4a" || ext == ".aac" || ext == ".wav" || ext == ".wma" || ext == ".flac") files.push_back(narrow(it->path().wstring()));
        if (files.size() >= 2000) break;
    }
    if (files.empty()) {
        flash(L"No songs in that folder (MP3, M4A, AAC, WAV, WMA or FLAC).", 6);
        return;
    }
    std::sort(files.begin(), files.end());
    addMusicFiles(files, "Music: " + baseName(folder + L".x"));
}

void CaptureWindow::addMusicFiles(const std::vector<std::string>& files, const std::string& name, const su::GenreMap& genres) {
    json s{{"files", files}, {"loop", true}, {"shuffle", true}, {"volume", 0.5}, {"muted", false}};
    if (!genres.empty()) s["genre"] = genres;   // (0.27) the genre of each file where its folder doesn't say
    std::string mic;
    for (auto& src : scenes_.sources())
        if (src.kind == SourceKind::InputAudio && src.settings.find("#synctone") == std::string::npos) {
            mic = src.id;
            s["duck"] = json{{"under", src.id}, {"amount", -12}};
            break;
        }
    addCapture(SourceKind::Media, name, s.dump());
    flash(std::to_wstring(files.size()) + L" songs, shuffled." +
              (mic.empty() ? std::wstring(L" Add your microphone, then choose Auto-duck in the music's mixer menu so it dips while you talk.")
                           : L" It dips 12 dB while " + widen(scenes_.source(mic)->name) + L" has sound (Auto-duck in its mixer menu)."),
          8);
}

void CaptureWindow::addRegion() {
    RECT r{};
    if (!pickScreenRegion(r)) return;
    json s;
    if (!regionSettings(r, s)) {
        flash(L"That region isn't on a display.", 5);
        return;
    }
    addCapture(SourceKind::Region, "Screen region", s.dump());
}

// ---------------------------------------------------------------- a made source's own settings

// ---------------------------------------------------------------- web pages (0.31)

void CaptureWindow::addWebPage() {
    askText(L"Add a web page: its address, or an HTML file on this PC", L"", [this](const std::wstring& v) {
        web::Request r;
        r.url = web::normaliseUrl(narrow(v));
        if (r.url.empty()) {
            flash(L"That isn't an address Capture can open: try example.com/overlay, or a file like C:\\Overlays\\clock.html.", 7);
            return;
        }
        r.name = web::nameFor(r.url);
        r.width = scenes_.canvasWidth;
        r.height = scenes_.canvasHeight;
        addWebFromRequest(r);
    });
}

void CaptureWindow::addWebFromRequest(const web::Request& r) {
    if (r.url.empty()) return;
    web::Page p;
    p.url = r.url;
    p.width = r.width;
    p.height = r.height;
    addCapture(SourceKind::Browser, r.name.empty() ? web::nameFor(r.url) : r.name, web::toJson(p));
    if (video::webRuntimeVersion().empty())
        flash(L"Web pages need the Microsoft Edge WebView2 runtime, which isn't on this PC. It comes with Windows 11, or from Microsoft's website.", 10);
}

// NorthRay Browser's Send to Capture (or anyone's --add-web): asked first, since it adds to what's on air.
void CaptureWindow::receiveWebRequest(const web::Request& r) {
    if (r.url.empty()) {
        flash(L"Another program asked to add a web page, but its address isn't one Capture opens.", 7);
        return;
    }
    const Scene* sc = scenes_.scene(scenes_.current());
    const std::wstring where = sc ? widen(sc->name) : L"this scene";
    if (cjui::messageBox(hwnd(), L"Add “" + widen(r.name) + L"” to " + where + L" as a web page?\n\n" + widen(r.url), L"Send to Capture",
                         MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
        return;
    addWebFromRequest(r);
    log::info("Web page sent to Capture: " + web::nameFor(r.url));
}

void CaptureWindow::changeSourceSetting(const Id& source, const char* key, const json& value) {
    const Source* src = scenes_.source(source);
    if (!src) return;
    json s = json::parse(src->settings, nullptr, false);
    if (!s.is_object()) s = json::object();
    s[key] = value;
    scenes_.setSourceSettings(source, s.dump());
    syncSources();
    scenesChanged();
}

void CaptureWindow::madeMenuItems(const Source& src, std::vector<MenuItem>& menu) {
    const json s = json::parse(src.settings, nullptr, false);
    auto colourMenu = [&](UINT first, UINT other, const std::string& current) {
        std::vector<MenuItem> v;
        for (int i = 0; i < 8; ++i) v.push_back(MenuItem::item(kColours[i].name, first + (UINT)i, {}, true, current == kColours[i].hex));
        v.push_back(MenuItem::item(L"Another colour…", other, widen(current)));
        return v;
    };
    switch (src.kind) {
        case SourceKind::Image: menu.push_back(MenuItem::item(L"Choose another image…", CmdImageFile)); break;
        case SourceKind::Text: {
            const std::string font = str(s, "font", "Segoe UI");
            std::vector<MenuItem> fonts, sizes, aligns, outlines;
            for (int i = 0; i < 16; ++i)
                if (fontInstalled(kFonts[i])) fonts.push_back(MenuItem::item(kFonts[i], CmdFont0 + (UINT)i, {}, true, widen(font) == kFonts[i]));
            fonts.push_back(MenuItem::item(L"Another font…", CmdTextFontOther, widen(font)));
            const int size = (int)num(s, "size", 64);
            for (int i = 0; i < 7; ++i) sizes.push_back(MenuItem::item(std::to_wstring(kSizes[i]) + L" pixels", CmdSize0 + (UINT)i, {}, true, size == kSizes[i]));
            sizes.push_back(MenuItem::item(L"Another size…", CmdTextSizeOther, std::to_wstring(size)));
            const std::string align = str(s, "align", "left");
            for (int i = 0; i < 3; ++i) aligns.push_back(MenuItem::item(kAlignNames[i], CmdAlign0 + (UINT)i, {}, true, align == kAligns[i]));
            const int outline = (int)num(s, "outline", 0);
            for (int i = 0; i < 4; ++i) outlines.push_back(MenuItem::item(kOutlineNames[i], CmdOutline0 + (UINT)i, {}, true, outline == kOutlines[i]));
            outlines.push_back(MenuItem::sep());
            outlines.push_back(MenuItem::sub(L"Outline colour", colourMenu(CmdOutlineColour0, CmdTextOutlineColourOther, str(s, "outlineColour", "#000000"))));
            const int wrap = (int)num(s, "wrap", 0);
            std::vector<MenuItem> text = {
                MenuItem::item(L"Edit the text…", CmdTextEdit),
                MenuItem::sub(L"Font", fonts),
                MenuItem::sub(L"Size", sizes),
                MenuItem::sub(L"Colour", colourMenu(CmdColour0, CmdTextColourOther, str(s, "colour", "#FFFFFF"))),
                MenuItem::item(L"Bold", CmdTextBold, {}, true, flag(s, "bold", false)),
                MenuItem::item(L"Italic", CmdTextItalic, {}, true, flag(s, "italic", false)),
                MenuItem::sub(L"Alignment", aligns),
                MenuItem::sub(L"Outline", outlines),
                MenuItem::item(L"Wrap lines at a width…", CmdTextWrap, wrap > 0 ? std::to_wstring(wrap) + L" px" : L"off"),
            };
            menu.push_back(MenuItem::sub(L"Text", text));
            break;
        }
        case SourceKind::Colour:
            if (src.settings.find("\"sync\"") != std::string::npos) break;
            menu.push_back(MenuItem::sub(L"Colour", colourMenu(CmdColour0, CmdColourOther, str(s, "colour", "#1E2A44"))));
            menu.push_back(MenuItem::item(L"Its own size…", CmdBoxSize, std::to_wstring((int)num(s, "width", 1920)) + L"×" + std::to_wstring((int)num(s, "height", 1080))));
            break;
        case SourceKind::Slideshow: {
            std::vector<MenuItem> secs;
            const int sec = (int)num(s, "seconds", 5);
            for (int i = 0; i < 5; ++i) secs.push_back(MenuItem::item(std::to_wstring(kSeconds[i]) + L" seconds", CmdSeconds0 + (UINT)i, {}, true, sec == kSeconds[i]));
            menu.push_back(MenuItem::item(L"Choose another folder…", CmdSlideFolder));
            menu.push_back(MenuItem::sub(L"Each image for", secs));
            menu.push_back(MenuItem::item(L"Shuffle", CmdSlideShuffle, {}, true, flag(s, "shuffle", false)));
            menu.push_back(MenuItem::item(L"Its own size…", CmdBoxSize, std::to_wstring((int)num(s, "width", 1920)) + L"×" + std::to_wstring((int)num(s, "height", 1080))));
            break;
        }
        case SourceKind::Region: menu.push_back(MenuItem::item(L"Pick the region again…", CmdRegionAgain)); break;
        case SourceKind::Browser: {   // a web page (0.31)
            const web::Page p = web::parse(src.settings);
            std::vector<MenuItem> sound, fps, zoom;
            for (int i = 0; i < 3; ++i) {
                const auto k = (web::Sound)i;
                sound.push_back(MenuItem::item(widen(web::soundLabel(k)), CmdWebSound0 + (UINT)i, k == web::Sound::Mixer ? L"Windows 11" : L"", true, p.sound == k));
            }
            for (int i = 0; i < 3; ++i) fps.push_back(MenuItem::item(std::to_wstring(kWebFps[i]) + L" a second", CmdWebFps0 + (UINT)i, {}, true, p.fps == kWebFps[i]));
            for (int i = 0; i < 6; ++i)
                zoom.push_back(MenuItem::item(std::to_wstring(kWebZooms[i]) + L"%", CmdWebZoom0 + (UINT)i, {}, true, std::lround(p.zoom * 100) == kWebZooms[i]));
            std::vector<MenuItem> page = {
                MenuItem::item(L"Refresh the page", CmdWebReload),
                MenuItem::item(L"Change the address…", CmdWebAddress, widen(web::nameFor(p.url))),
                MenuItem::item(L"Its own size…", CmdBoxSize, std::to_wstring(p.width) + L"×" + std::to_wstring(p.height)),
                MenuItem::sub(L"Sound", sound),
                MenuItem::sub(L"Frame rate", fps),
                MenuItem::sub(L"Zoom", zoom),
                MenuItem::sep(),
                MenuItem::item(L"Its own style (CSS)…", CmdWebCss, p.css == web::kDefaultCss ? L"see-through" : L"changed"),
                MenuItem::item(L"Reset to the see-through style", CmdWebCssReset, {}, p.css != web::kDefaultCss),
                MenuItem::item(L"Load again when its scene goes live", CmdWebReloadShown, L"alerts, countdowns", true, p.reloadWhenShown),
                MenuItem::item(L"Pause while no shown scene has it", CmdWebPause, L"saves power", true, p.pauseWhenHidden),
            };
            menu.push_back(MenuItem::sub(L"Web page", page));
            break;
        }
        case SourceKind::Media: {
            std::size_t files = 0;
            if (s.is_object() && s.contains("files") && s["files"].is_array()) files = s["files"].size();
            std::vector<MenuItem> media = {
                MenuItem::item(L"Pause", CmdMediaPause),
                MenuItem::item(L"Play", CmdMediaPlay),
                MenuItem::item(L"From the start", CmdMediaRestart),
                MenuItem::item(L"Next file", CmdMediaNext, {}, files > 1),
                MenuItem::sep(),
                MenuItem::item(L"Loop", CmdMediaLoop, {}, true, flag(s, "loop", true)),
                MenuItem::item(L"Shuffle", CmdMediaShuffle, {}, files > 1, flag(s, "shuffle", false)),
                MenuItem::item(L"Play from the start when its scene goes live", CmdMediaFromStart, L"intros, outros", true,
                               flag(s, "fromStartWhenShown", false)),
                MenuItem::sep(),
                MenuItem::item(L"Choose other files…", CmdMediaFiles, std::to_wstring(files) + (files == 1 ? L" file" : L" files")),
            };
            menu.push_back(MenuItem::sub(L"Video or sound", media));
            // Music in folders by genre (the free music's moods, or your own folders): which play, and one on its own (0.27).
            const su::GenreMap given = genreMap(s);
            const std::vector<std::string> all = strings(s, "files"), genres = su::genresIn(all, given), off = strings(s, "genresOff");
            if (genres.size() > 1) {
                std::vector<MenuItem> g, own;
                for (std::size_t i = 0; i < genres.size() && i < kMaxGenres; ++i) {
                    int n = 0;
                    for (auto& f : all) n += su::genreOf(f, given) == genres[i];
                    const bool on = std::find(off.begin(), off.end(), genres[i]) == off.end();
                    g.push_back(MenuItem::item(widen(genres[i]), CmdGenre0 + (UINT)i, std::to_wstring(n), true, on));
                    own.push_back(MenuItem::item(widen(genres[i]), CmdGenreOwn0 + (UINT)i, std::to_wstring(n) + (n == 1 ? L" track" : L" tracks")));
                }
                g.push_back(MenuItem::sep());
                g.push_back(MenuItem::item(L"Every genre", CmdGenreAll, {}, !off.empty()));
                menu.push_back(MenuItem::sub(L"Genres", g));
                menu.push_back(MenuItem::sub(L"Add a genre as its own music", own));
            }
            break;
        }
        case SourceKind::Design: menu.push_back(MenuItem::item(L"Edit the design…", CmdDesignEdit, L"the overlay designer")); break;
        case SourceKind::AuroraSky:
        case SourceKind::AuroraPulse: {
            const aurora_sky::Settings a = aurora_sky::fromJson(src.settings);
            const float speeds[] = {0.25f, 0.5f, 1.0f, 1.75f, 3.0f}, brights[] = {0.4f, 0.7f, 1.0f, 1.25f, 1.5f};
            const wchar_t* speedNames[] = {L"Very slow", L"Slow", L"Normal", L"Lively", L"Fast"};
            const wchar_t* brightNames[] = {L"Faint", L"Soft", L"Normal", L"Bright", L"Brightest"};
            std::vector<MenuItem> sp, br;
            for (int i = 0; i < 5; ++i) {
                sp.push_back(MenuItem::item(speedNames[i], CmdSkySpeed0 + (UINT)i, {}, true, std::fabs(a.speed - speeds[i]) < 0.01f));
                br.push_back(MenuItem::item(brightNames[i], CmdSkyBright0 + (UINT)i, {}, true, std::fabs(a.brightness - brights[i]) < 0.01f));
            }
            std::vector<MenuItem> sky;
            if (src.kind == SourceKind::AuroraPulse) {   // its style
                sky.push_back(MenuItem::item(L"Pulse", CmdSkyPulse, L"the curtains rise with the music", true, !a.wave));
                sky.push_back(MenuItem::item(L"Wave", CmdSkyWave, L"ribbons flow like a sound wave", true, a.wave));
                sky.push_back(MenuItem::sep());
            }
            std::vector<MenuItem> rest = {
                MenuItem::sub(L"Speed", sp),
                MenuItem::sub(L"Brightness", br),
                MenuItem::item(L"Stars", CmdSkyStars, {}, true, a.stars),
                MenuItem::sep(),
                MenuItem::item(L"Follows the stream's theme", CmdSkyBrand, L"its design and colours", true, a.followBrand),
                MenuItem::sub(L"Design", [&] {
                    std::vector<MenuItem> st;
                    const auto& keys = aurora_sky::styles();
                    for (std::size_t i = 0; i < keys.size() && i < 12; ++i) {
                        std::wstring name = widen(keys[i]);
                        for (auto& ts : design::themeStyles())
                            if (keys[i] == ts.key) name = widen(ts.name);
                        st.push_back(MenuItem::item(name, CmdSkyStyle0 + (UINT)i, {}, true, a.style == keys[i]));
                    }
                    return st;
                }()),
                MenuItem::item(L"Main colour…", CmdSkyC1, widen(su::colourText(a.colour1))),
                MenuItem::item(L"Second colour…", CmdSkyC2, widen(su::colourText(a.colour2))),
                MenuItem::item(L"Sky colour…", CmdSkyNight, widen(su::colourText(a.night))),
                MenuItem::item(L"Its own size…", CmdBoxSize, std::to_wstring(a.width) + L"×" + std::to_wstring(a.height)),
            };
            sky.insert(sky.end(), rest.begin(), rest.end());
            menu.push_back(MenuItem::sub(src.kind == SourceKind::AuroraPulse ? (a.wave ? L"Aurora wave" : L"Aurora pulse") : L"Aurora sky", sky));
            break;
        }
        default: break;
    }
}

bool CaptureWindow::madeCommand(UINT cmd, const Id& source) {
    const Source* src = scenes_.source(source);
    if (!src || cmd < CmdImageFile || cmd >= CmdOpacity0) return false;
    const json s = json::parse(src->settings, nullptr, false);
    auto askColour = [this, source](const char* key, const std::string& current) {
        askText(L"The colour, as #RRGGBB (or #RRGGBBAA)", widen(current), [this, source, key](const std::wstring& v) {
            su::Rgba c;
            if (!su::parseColour(narrow(v), c)) {
                flash(L"That isn't a colour: try #FFD23F.", 5);
                return;
            }
            changeSourceSetting(source, key, su::colourText(c));
        });
    };
    if ((cmd == CmdSkyPulse || cmd == CmdSkyWave) && src->kind == SourceKind::AuroraPulse) {
        aurora_sky::Settings a = aurora_sky::fromJson(src->settings);
        a.wave = cmd == CmdSkyWave;
        // A name it was given by Capture follows the style; one you chose stays.
        if (src->name == "Aurora pulse" || src->name == "Aurora wave") scenes_.renameSource(source, a.wave ? "Aurora wave" : "Aurora pulse");
        scenes_.setSourceSettings(source, aurora_sky::toJson(a));
        syncSources();
        scenesChanged();
        return true;
    }
    if (cmd >= CmdSkyStyle0 && cmd < CmdSkyStyle0 + 12 && (src->kind == SourceKind::AuroraSky || src->kind == SourceKind::AuroraPulse)) {
        aurora_sky::Settings a = aurora_sky::fromJson(src->settings);
        const auto& keys = aurora_sky::styles();
        if (cmd - CmdSkyStyle0 >= keys.size()) return true;
        a.style = keys[cmd - CmdSkyStyle0];
        a.followBrand = false;   // a design of its own, whatever the stream's theme
        scenes_.setSourceSettings(source, aurora_sky::toJson(a));
        syncSources();
        scenesChanged();
        return true;
    }
    if (cmd >= CmdSkySpeed0 && cmd <= CmdSkyNight && (src->kind == SourceKind::AuroraSky || src->kind == SourceKind::AuroraPulse)) {
        aurora_sky::Settings a = aurora_sky::fromJson(src->settings);
        const float speeds[] = {0.25f, 0.5f, 1.0f, 1.75f, 3.0f}, brights[] = {0.4f, 0.7f, 1.0f, 1.25f, 1.5f};
        if (cmd >= CmdSkySpeed0 && cmd < CmdSkySpeed0 + 5) a.speed = speeds[cmd - CmdSkySpeed0];
        else if (cmd >= CmdSkyBright0 && cmd < CmdSkyBright0 + 5) a.brightness = brights[cmd - CmdSkyBright0];
        else if (cmd == CmdSkyStars) a.stars = !a.stars;
        else if (cmd == CmdSkyBrand) {
            a.followBrand = !a.followBrand;
            if (a.followBrand) themeSky(a);
        } else {
            const char* which = cmd == CmdSkyC1 ? "colour1" : cmd == CmdSkyC2 ? "colour2" : "night";
            const su::Rgba now = cmd == CmdSkyC1 ? a.colour1 : cmd == CmdSkyC2 ? a.colour2 : a.night;
            askText(L"The colour, as #RRGGBB", widen(su::colourText(now)), [this, source, which](const std::wstring& v) {
                su::Rgba c;
                const Source* s2 = scenes_.source(source);
                if (!s2) return;
                if (!su::parseColour(narrow(v), c)) {
                    flash(L"That isn't a colour: try #3FCF8E.", 5);
                    return;
                }
                aurora_sky::Settings b = aurora_sky::fromJson(s2->settings);
                c.a = 255;
                (std::string(which) == "colour1" ? b.colour1 : std::string(which) == "colour2" ? b.colour2 : b.night) = c;
                b.followBrand = false;   // a colour of its own
                scenes_.setSourceSettings(source, aurora_sky::toJson(b));
                syncSources();
                scenesChanged();
            });
            return true;
        }
        scenes_.setSourceSettings(source, aurora_sky::toJson(a));
        syncSources();
        scenesChanged();
        return true;
    }
    if (cmd == CmdDesignEdit) {
        openDesigner(source);
        return true;
    }
    if (cmd == CmdImageFile) {
        std::wstring path;
        if (pick(hwnd(), false, L"Choose an image", path)) changeSourceSetting(source, "file", narrow(path));
    } else if (cmd == CmdTextEdit) {
        std::string t = str(s, "text");
        for (std::size_t at = 0; (at = t.find('\n', at)) != std::string::npos;) t.replace(at, 1, "\\n");
        askText(L"The text (\\n starts a new line)", widen(t), [this, source](const std::wstring& v) {
            std::string t2 = narrow(v);
            for (std::size_t at = 0; (at = t2.find("\\n", at)) != std::string::npos;) t2.replace(at, 2, "\n");
            changeSourceSetting(source, "text", t2);
        });
    } else if (cmd == CmdTextBold) changeSourceSetting(source, "bold", !flag(s, "bold", false));
    else if (cmd == CmdTextItalic) changeSourceSetting(source, "italic", !flag(s, "italic", false));
    else if (cmd == CmdTextFontOther) {
        askText(L"The font's name, as Windows lists it", widen(str(s, "font", "Segoe UI")), [this, source](const std::wstring& v) {
            if (!fontInstalled(v.c_str())) {
                flash(L"That font isn't installed: check the name in Windows' Fonts settings.", 6);
                return;
            }
            changeSourceSetting(source, "font", narrow(v));
        });
    } else if (cmd == CmdTextSizeOther) {
        askText(L"The size in pixels (6 to 600)", std::to_wstring((int)num(s, "size", 64)), [this, source](const std::wstring& v) {
            const int n = _wtoi(v.c_str());
            if (n < 6 || n > 600) {
                flash(L"Choose a size from 6 to 600 pixels.", 5);
                return;
            }
            changeSourceSetting(source, "size", n);
        });
    } else if (cmd == CmdTextColourOther || cmd == CmdColourOther) askColour("colour", str(s, "colour", "#FFFFFF"));
    else if (cmd == CmdTextOutlineColourOther) askColour("outlineColour", str(s, "outlineColour", "#000000"));
    else if (cmd == CmdTextWrap) {
        askText(L"Wrap lines at this width in pixels (0 for no wrapping)", std::to_wstring((int)num(s, "wrap", 0)), [this, source](const std::wstring& v) {
            const int n = _wtoi(v.c_str());
            if (n < 0 || n > 8192) return;
            changeSourceSetting(source, "wrap", n);
        });
    } else if (cmd == CmdBoxSize) {
        askText(L"Its own size, width × height in pixels", std::to_wstring((int)num(s, "width", 1920)) + L", " + std::to_wstring((int)num(s, "height", 1080)),
                [this, source](const std::wstring& v) {
                    su::Placement p;
                    if (!su::parsePlacement(narrow(v), p) || !p.hasX || !p.hasY || p.x < 1 || p.y < 1 || p.x > 8192 || p.y > 8192) {
                        flash(L"Type the width and height, e.g. 1920, 1080.", 5);
                        return;
                    }
                    changeSourceSetting(source, "width", (int)p.x);
                    changeSourceSetting(source, "height", (int)p.y);
                });
    } else if (cmd == CmdSlideFolder) {
        std::wstring folder;
        if (pick(hwnd(), true, L"Choose a folder of images", folder)) changeSourceSetting(source, "folder", narrow(folder));
    } else if (cmd == CmdSlideShuffle) changeSourceSetting(source, "shuffle", !flag(s, "shuffle", false));
    else if (cmd == CmdWebReload) {
        auto it = live_.find(source);
        if (it != live_.end() && it->second.capture) it->second.capture->command("reload");
    } else if (cmd == CmdWebAddress) {
        askText(L"The page's address (or an HTML file on this PC)", widen(str(s, "url", "")), [this, source](const std::wstring& v) {
            const std::string url = web::normaliseUrl(narrow(v));
            if (url.empty()) {
                flash(L"That isn't an address Capture can open: try example.com/overlay, or a file like C:\\Overlays\\clock.html.", 7);
                return;
            }
            changeSourceSetting(source, "url", url);
        });
    } else if (cmd >= CmdWebSound0 && cmd < CmdWebSound0 + 3) {
        const auto k = (web::Sound)(cmd - CmdWebSound0);
        changeSourceSetting(source, "sound", web::soundKey(k));
        if (k == web::Sound::Mixer) {
            if (!audio::applicationAudioSupported()) flash(L"A page's own mixer channel needs Windows 11; on this PC it stays silent in the mixer and plays on the speakers.", 8);
            else flash(L"The page now has its own channel in the mixer. It still plays on your speakers too, so leave it out of Desktop audio or you'll hear it twice.", 9);
        }
    } else if (cmd >= CmdWebFps0 && cmd < CmdWebFps0 + 3) changeSourceSetting(source, "fps", kWebFps[cmd - CmdWebFps0]);
    else if (cmd >= CmdWebZoom0 && cmd < CmdWebZoom0 + 6) changeSourceSetting(source, "zoom", kWebZooms[cmd - CmdWebZoom0] / 100.0);
    else if (cmd == CmdWebCss) {
        askText(L"Style added to the page (CSS)", widen(str(s, "css", web::kDefaultCss)), [this, source](const std::wstring& v) {
            changeSourceSetting(source, "css", narrow(v));
        });
    } else if (cmd == CmdWebCssReset) changeSourceSetting(source, "css", web::kDefaultCss);
    else if (cmd == CmdWebReloadShown) changeSourceSetting(source, "reloadWhenShown", !flag(s, "reloadWhenShown", false));
    else if (cmd == CmdWebPause) changeSourceSetting(source, "pauseWhenHidden", !flag(s, "pauseWhenHidden", false));
    else if (cmd == CmdRegionAgain) {
        RECT r{};
        json n;
        if (pickScreenRegion(r) && regionSettings(r, n)) {
            for (auto& [k, v] : n.items()) changeSourceSetting(source, k.c_str(), v);
        }
    } else if (cmd == CmdMediaPause || cmd == CmdMediaPlay || cmd == CmdMediaRestart || cmd == CmdMediaNext) {
        auto it = live_.find(source);
        if (it != live_.end() && it->second.capture)
            it->second.capture->command(cmd == CmdMediaPause ? "pause" : cmd == CmdMediaPlay ? "play" : cmd == CmdMediaRestart ? "restart" : "next");
    } else if (cmd == CmdMediaLoop) changeSourceSetting(source, "loop", !flag(s, "loop", true));
    else if (cmd == CmdMediaShuffle) changeSourceSetting(source, "shuffle", !flag(s, "shuffle", false));
    else if (cmd == CmdMediaFromStart) changeSourceSetting(source, "fromStartWhenShown", !flag(s, "fromStartWhenShown", false));
    else if (cmd >= CmdGenre0 && cmd < CmdGenre0 + kMaxGenres) {   // a genre on or off
        const auto genres = su::genresIn(strings(s, "files"), genreMap(s));
        const std::size_t i = cmd - CmdGenre0;
        if (i >= genres.size()) return true;
        std::vector<std::string> off = strings(s, "genresOff");
        auto it = std::find(off.begin(), off.end(), genres[i]);
        if (it != off.end()) off.erase(it);
        else off.push_back(genres[i]);
        if (off.size() >= genres.size()) flash(L"No genre is ticked, so this music is silent until you tick one.", 6);
        changeSourceSetting(source, "genresOff", off);
    } else if (cmd == CmdGenreAll) changeSourceSetting(source, "genresOff", json::array());
    else if (cmd >= CmdGenreOwn0 && cmd < CmdGenreOwn0 + kMaxGenres) {   // a genre as its own music source
        const std::vector<std::string> all = strings(s, "files");
        const su::GenreMap given = genreMap(s);
        const auto genres = su::genresIn(all, given);
        const std::size_t i = cmd - CmdGenreOwn0;
        if (i >= genres.size()) return true;
        std::vector<std::string> files;
        su::GenreMap mine;
        for (auto& f : all)
            if (su::genreOf(f, given) == genres[i]) {
                files.push_back(f);
                if (given.count(f)) mine[f] = given.at(f);
            }
        addMusicFiles(files, "Music: " + genres[i], mine);
    }
    else if (cmd == CmdMediaFiles) {
        std::vector<std::wstring> files;
        if (pickMany(hwnd(), L"Choose video or sound files", files)) {
            json list = json::array();
            for (auto& f : files) list.push_back(narrow(f));
            changeSourceSetting(source, "files", list);
        }
    } else if (cmd >= CmdFont0 && cmd < CmdFont0 + 16) changeSourceSetting(source, "font", narrow(kFonts[cmd - CmdFont0]));
    else if (cmd >= CmdSize0 && cmd < CmdSize0 + 7) changeSourceSetting(source, "size", kSizes[cmd - CmdSize0]);
    else if (cmd >= CmdColour0 && cmd < CmdColour0 + 8) changeSourceSetting(source, "colour", kColours[cmd - CmdColour0].hex);
    else if (cmd >= CmdAlign0 && cmd < CmdAlign0 + 3) changeSourceSetting(source, "align", kAligns[cmd - CmdAlign0]);
    else if (cmd >= CmdOutline0 && cmd < CmdOutline0 + 4) changeSourceSetting(source, "outline", kOutlines[cmd - CmdOutline0]);
    else if (cmd >= CmdOutlineColour0 && cmd < CmdOutlineColour0 + 8) changeSourceSetting(source, "outlineColour", kColours[cmd - CmdOutlineColour0].hex);
    else if (cmd >= CmdSeconds0 && cmd < CmdSeconds0 + 5) changeSourceSetting(source, "seconds", kSeconds[cmd - CmdSeconds0]);
    else return false;
    return true;
}

// ---------------------------------------------------------------- any item: exact placement, opacity, a copy

void CaptureWindow::itemExtraItems(const SceneItem& item, std::vector<MenuItem>& menu) {
    const bool movable = !item.locked;
    std::vector<MenuItem> op;
    const int now = (int)std::lround(shownTransform(item).opacity * 100);
    for (int i = 0; i < 6; ++i) op.push_back(MenuItem::item(std::to_wstring(kOpacities[i]) + L"%", CmdOpacity0 + (UINT)i, {}, movable, now == kOpacities[i]));
    op.push_back(MenuItem::item(L"Another amount…", CmdOpacityOther, std::to_wstring(now) + L"%", movable));
    const ItemSize sz = sizeOf(item.source);
    menu.push_back(MenuItem::item(L"Position and size…", CmdPlacement, widen(su::placementText(shownTransform(item), sz.w, sz.h)), movable && sz.w > 0));
    wchar_t deg[32];
    swprintf(deg, 32, L"%g°", std::round(shownTransform(item).rotation * 10) / 10);
    menu.push_back(MenuItem::item(L"Rotation…", CmdRotation, deg, movable));
    menu.push_back(MenuItem::sub(L"Opacity", op));
    menu.push_back(MenuItem::item(L"Border…", CmdBorder, item.border.on ? L"on" : L"rounded corners, a ring, a glow"));
    menu.push_back(MenuItem::sub(L"Green screen", keyMenuItems(item)));
    if (const Source* gs = scenes_.source(item.source); gs && canGrade(*gs)) {
        const nlohmann::json gj = nlohmann::json::parse(gs->settings, nullptr, false);
        const bool on = gj.is_object() && gj.contains("grade") && gj["grade"].is_object() && gj["grade"].value("on", false);
        menu.push_back(MenuItem::item(L"Colour correction…", CmdColourCorrect, on ? L"on" : L"brightness, warmth, looks"));
    }
    if (const Source* cs = scenes_.source(item.source); cs && cs->kind == SourceKind::Camera) {
        // Background blur or removal without a green screen, and auto-framing (0.33).
        const nlohmann::json cj = nlohmann::json::parse(cs->settings, nullptr, false);
        const segment::Effect e = cj.is_object() && cj.contains("effect") ? segment::fromJson(cj["effect"].dump()) : segment::Effect{};
        using segment::Background;
        const bool cut = e.background != Background::Keep;
        std::vector<MenuItem> bg = {
            MenuItem::item(L"Keep it", CmdBgKeep, {}, true, e.background == Background::Keep),
            MenuItem::item(L"Blur it", CmdBgBlur, {}, true, e.background == Background::Blur),
            MenuItem::item(L"Make it see-through", CmdBgRemove, L"only you show", true, e.background == Background::Remove),
            MenuItem::sep(),
        };
        const wchar_t* blurs[] = {L"Light blur", L"Medium blur", L"Strong blur"};
        for (int k = 0; k < 3; ++k) bg.push_back(MenuItem::item(blurs[k], CmdBlur0 + (UINT)k, {}, e.background == Background::Blur, e.blur == k + 1));
        bg.push_back(MenuItem::sep());
        const wchar_t* edges[] = {L"Sharp edge", L"Soft edge", L"Softer edge"};
        for (int k = 0; k < 3; ++k) bg.push_back(MenuItem::item(edges[k], CmdEdge0 + (UINT)k, {}, cut, e.edge == k + 1));
        menu.push_back(MenuItem::sub(L"Background", bg));
        std::vector<MenuItem> fr = {MenuItem::item(L"Follow me (auto-framing)", CmdFraming, {}, true, e.framing), MenuItem::sep()};
        const wchar_t* zooms[] = {L"A little closer", L"Closer", L"Very close"};
        for (int k = 0; k < 3; ++k) fr.push_back(MenuItem::item(zooms[k], CmdZoom0 + (UINT)k, {}, e.framing, e.zoom == k + 1));
        menu.push_back(MenuItem::sub(L"Auto-framing", fr));
    }
    if (const Source* src = scenes_.source(item.source);
        src && (src->kind == SourceKind::Display || src->kind == SourceKind::Window || src->kind == SourceKind::Region))
        menu.push_back(MenuItem::sub(L"Highlight the pointer", pointerMenuItems(item)));
    menu.push_back(MenuItem::item(L"Duplicate", CmdDuplicate, L"the same source"));
    const Scene* sc = scenes_.scene(scenes_.current());
    if (!sc) return;
    // Following another item (a facecam frame with its camera).
    {
        std::vector<MenuItem> targets;
        for (std::size_t k = 0; k < sc->items.size() && k < 400; ++k) {
            const SceneItem& o = sc->items[k];
            if (o.id == item.id) continue;
            const Source* os = scenes_.source(o.source);
            const bool isCamera = os && os->kind == SourceKind::Camera;
            targets.push_back(MenuItem::item(os ? widen(os->name) : L"?", CmdFollow0 + (UINT)k, isCamera ? L"camera" : L"", true, item.follow.item == o.id));
        }
        if (!item.follow.item.empty()) {
            targets.push_back(MenuItem::sep());
            targets.push_back(MenuItem::item(L"Stop following", CmdUnfollow, L"stays where it is"));
        }
        const SceneItem* f = item.follow.item.empty() ? nullptr : scenes_.item(sc->id, item.follow.item);
        const Source* fs = f ? scenes_.source(f->source) : nullptr;
        if (!targets.empty())
            menu.push_back(MenuItem::sub(fs ? L"Follows " + widen(fs->name) : std::wstring(L"Follow another item"), targets));
    }
    // Groups.
    const bool isGroup = scenes_.isGroupItem(sc->id, item.id);
    std::vector<MenuItem> others;
    for (std::size_t k = 0; k < sc->items.size() && k < 400; ++k) {
        const SceneItem& o = sc->items[k];
        if (o.id == item.id) continue;
        const Source* os = scenes_.source(o.source);
        others.push_back(MenuItem::item(os ? widen(os->name) : L"?", (isGroup ? CmdAddToGroup0 : CmdGroupWith0) + (UINT)k));
    }
    menu.push_back(MenuItem::sep());
    if (isGroup) {
        if (!others.empty()) menu.push_back(MenuItem::sub(L"Add to this group", others));
        menu.push_back(MenuItem::item(L"Ungroup", CmdUngroup, L"its sources back here"));
    } else if (!others.empty()) {
        menu.push_back(MenuItem::sub(L"Group with", others));
    }
}

// Before an item goes into or out of a scaled group: one shown at its own size gets that size written
// down, so it keeps showing the same.
static void pinSize(SceneCollection& scenes, const Id& scene, const SceneItem& i, float w, float h) {
    if ((i.transform.width > 0 && i.transform.height > 0) || w <= 0 || h <= 0) return;
    Transform t = i.transform;
    t.width = w - t.cropLeft - t.cropRight;
    t.height = h - t.cropTop - t.cropBottom;
    scenes.setTransform(scene, i.id, t);
}

bool CaptureWindow::itemExtraCommand(UINT cmd, const Id& itemId) {
    const SceneItem* item = scenes_.item(scenes_.current(), itemId);
    if (!item || cmd < CmdOpacity0) return false;
    const Id scene = scenes_.current();
    if (keyCommand(cmd, itemId)) return true;
    if (pointerCommand(cmd, itemId)) return true;
    if (cmd == CmdBorder) {
        openBorder(itemId);
        return true;
    }
    if (cmd == CmdColourCorrect) {
        openGrade(itemId);
        return true;
    }
    if (cmd >= CmdBgKeep && cmd < CmdZoom0 + 3) {   // a camera's background and auto-framing (0.33)
        const Source* cs = scenes_.source(item->source);
        if (!cs) return true;
        const nlohmann::json cj = nlohmann::json::parse(cs->settings, nullptr, false);
        segment::Effect e = cj.is_object() && cj.contains("effect") ? segment::fromJson(cj["effect"].dump()) : segment::Effect{};
        if (cmd == CmdBgKeep) e.background = segment::Background::Keep;
        else if (cmd == CmdBgBlur) e.background = segment::Background::Blur;
        else if (cmd == CmdBgRemove) e.background = segment::Background::Remove;
        else if (cmd >= CmdBlur0 && cmd < CmdBlur0 + 3) e.blur = (int)(cmd - CmdBlur0) + 1;
        else if (cmd >= CmdEdge0 && cmd < CmdEdge0 + 3) e.edge = (int)(cmd - CmdEdge0) + 1;
        else if (cmd == CmdFraming) e.framing = !e.framing;
        else if (cmd >= CmdZoom0 && cmd < CmdZoom0 + 3) e.zoom = (int)(cmd - CmdZoom0) + 1;
        else return true;
        changeSourceSetting(cs->id, "effect", nlohmann::json::parse(segment::toJson(e)));
        log::info(std::string("Camera: background ") + segment::backgroundKey(e.background) + (e.framing ? ", auto-framing on" : ""));
        return true;
    }
    if (cmd >= CmdOpacity0 && cmd < CmdOpacity0 + 6) {
        Transform t = shownTransform(*item);
        t.opacity = kOpacities[cmd - CmdOpacity0] / 100.0f;
        setTransform(itemId, t);
    } else if (cmd == CmdOpacityOther) {
        askText(L"Opacity in percent (0 is invisible, 100 solid)", std::to_wstring((int)std::lround(shownTransform(*item).opacity * 100)),
                [this, itemId](const std::wstring& v) {
                    const SceneItem* i = scenes_.item(scenes_.current(), itemId);
                    const int n = _wtoi(v.c_str());
                    if (!i || n < 0 || n > 100) return;
                    Transform t = shownTransform(*i);
                    t.opacity = n / 100.0f;
                    setTransform(itemId, t);
                });
    } else if (cmd == CmdPlacement) {
        const ItemSize sz = sizeOf(item->source);
        askText(L"x, y, width, height on the canvas (pixels; - keeps one as it is)", widen(su::placementText(shownTransform(*item), sz.w, sz.h)),
                [this, itemId](const std::wstring& v) {
                    const SceneItem* i = scenes_.item(scenes_.current(), itemId);
                    su::Placement p;
                    if (!i || !su::parsePlacement(narrow(v), p)) {
                        flash(L"Type four numbers: x, y, width, height (or just x, y).", 6);
                        return;
                    }
                    Transform t = shownTransform(*i);
                    if (p.hasX) t.x = p.x;
                    if (p.hasY) t.y = p.y;
                    if (p.hasSize) {
                        t.width = p.w;
                        t.height = p.h;
                    }
                    setTransform(itemId, t);
                });
    } else if (cmd == CmdRotation) {
        wchar_t now[32];
        swprintf(now, 32, L"%g", std::round(shownTransform(*item).rotation * 10) / 10);
        askText(L"Rotation in degrees, clockwise", now, [this, itemId](const std::wstring& v) {
            const SceneItem* i = scenes_.item(scenes_.current(), itemId);
            float d = 0;
            if (!i || !su::parseDegrees(narrow(v), d)) {
                flash(L"Type a number of degrees, e.g. 15 or -90.", 5);
                return;
            }
            Transform t = shownTransform(*i);
            t.rotation = d;
            setTransform(itemId, t);
        });
    } else if (cmd >= CmdFollow0 && cmd < CmdFollow0 + 400) {
        const Scene* sc = scenes_.scene(scene);
        const std::size_t k = cmd - CmdFollow0;
        if (!sc || k >= sc->items.size()) return true;
        const SceneItem target = sc->items[k];
        // Both need a size written down (one shown at its source's own size gets that size).
        const ItemSize a = sizeOf(item->source), b = sizeOf(target.source);
        pinSize(scenes_, scene, *item, a.w, a.h);
        pinSize(scenes_, scene, target, b.w, b.h);
        std::string err;
        const Source* ts = scenes_.source(target.source);
        const Source* is = scenes_.source(item->source);
        if (!scenes_.followItem(scene, itemId, target.id, err)) flash(widen(err), 5);
        else {
            flash((is ? widen(is->name) : L"It") + L" now moves and resizes with " + (ts ? widen(ts->name) : L"that") + L".", 5);
            log::info("Item follows another: " + (is ? is->name : "?") + " follows " + (ts ? ts->name : "?"));
        }
        scenesChanged();
    } else if (cmd == CmdUnfollow) {
        scenes_.unfollow(scene, itemId);
        scenesChanged();
    } else if (cmd >= CmdGroupWith0 && cmd < CmdGroupWith0 + 400) {
        const Scene* sc = scenes_.scene(scene);
        const std::size_t k = cmd - CmdGroupWith0;
        if (!sc || k >= sc->items.size()) return true;
        std::string err;
        const Id g = scenes_.groupItems(scene, {itemId, sc->items[k].id}, err);
        if (g.empty()) flash(widen(err), 6);
        else {
            selected_ = g;
            log::info("Grouped two sources");
            syncSources();
            scenesChanged();
        }
    } else if (cmd >= CmdAddToGroup0 && cmd < CmdAddToGroup0 + 400) {
        const Scene* sc = scenes_.scene(scene);
        const std::size_t k = cmd - CmdAddToGroup0;
        if (!sc || k >= sc->items.size()) return true;
        const SceneItem other = sc->items[k];
        const ItemSize sz = sizeOf(other.source);
        pinSize(scenes_, scene, other, sz.w, sz.h);
        std::string err;
        if (!scenes_.addToGroup(scene, itemId, other.id, err)) flash(widen(err), 7);
        else scenesChanged();
    } else if (cmd == CmdUngroup) {
        const Source* gs = scenes_.source(item->source);
        const Id inner = gs ? SceneCollection::nestedScene(*gs) : Id();
        if (const Scene* in = scenes_.scene(inner))
            for (auto i : in->items) {
                const ItemSize sz = sizeOf(i.source);
                pinSize(scenes_, inner, i, sz.w, sz.h);
            }
        std::string err;
        if (!scenes_.ungroup(scene, itemId, err)) flash(widen(err), 7);
        else {
            selected_.clear();
            scenesChanged();
        }
    } else if (cmd == CmdDuplicate) {
        const Id copy = scenes_.duplicateItem(scene, itemId);
        if (!copy.empty()) {
            selected_ = copy;
            scenesChanged();
        }
    } else {
        return false;
    }
    return true;
}

}  // namespace ncap
