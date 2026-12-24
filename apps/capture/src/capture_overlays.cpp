// NorthRay Capture's window: your chat and your camera on your own screen while you're live (0.28), for you only.
// Each is a small always-on-top window that clicks go straight through and that's kept out of screen capture
// (SetWindowDisplayAffinity WDA_EXCLUDEFROMCAPTURE, Windows 10 2004 and later), so it's never in the stream even when
// Capture captures the whole display. Arrange (Settings › Streaming) makes them movable and sizable for a while, with a
// frame and a label; Done locks them where they are. The chat is drawn like the chat box design in the stream's theme;
// the camera is a picture the video engine makes about 30 times a second (Engine::setSelfView).
#include "capture_window.hpp"
#include "video/design_render.hpp"

#include "log.hpp"

#include "ncap/design.hpp"

#include <algorithm>
#include <array>
#include <cstring>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace ncap {

namespace dz = design;

namespace {

constexpr wchar_t kOverlayClass[] = L"NorthRayCaptureOverlay";
constexpr UINT_PTR kOverlayTimer = 1;

// What each overlay window knows: which one it is and the window that owns the settings.
struct OverlayData {
    CaptureWindow* owner = nullptr;
    int which = 0;   // 0 chat, 1 camera
};

LRESULT CALLBACK overlayProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto* d = reinterpret_cast<OverlayData*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    switch (msg) {
        case WM_NCHITTEST: {   // only while arranging (otherwise clicks go through): the corner sizes, the rest moves
            RECT r;
            GetWindowRect(h, &r);
            const int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
            if (x >= r.right - 22 && y >= r.bottom - 22) return HTBOTTOMRIGHT;
            return HTCAPTION;
        }
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_EXITSIZEMOVE:
        case WM_SIZE:
            if (d && d->owner) d->owner->overlayMoved(d->which, msg == WM_EXITSIZEMOVE);
            return 0;
        case WM_TIMER:
            if (wp == kOverlayTimer && d && d->owner) d->owner->overlayFrame(d->which);
            return 0;
        case WM_NCDESTROY:
            delete d;
            SetWindowLongPtrW(h, GWLP_USERDATA, 0);
            break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// Premultiplied BGRA pixels onto a layered window, at its size, with an overall opacity.
void putPixels(HWND h, int w, int ht, const std::uint8_t* bgra, float opacity) {
    if (!h || w <= 0 || ht <= 0) return;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -ht;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bmp && bits) {
        std::memcpy(bits, bgra, (size_t)w * ht * 4);
        HGDIOBJ old = SelectObject(mem, bmp);
        RECT r;
        GetWindowRect(h, &r);
        POINT at{r.left, r.top}, from{0, 0};
        SIZE sz{w, ht};
        BLENDFUNCTION bf{AC_SRC_OVER, 0, (BYTE)std::clamp((int)std::lround(opacity * 255), 0, 255), AC_SRC_ALPHA};
        UpdateLayeredWindow(h, screen, &at, &sz, mem, &from, 0, &bf, ULW_ALPHA);
        SelectObject(mem, old);
    }
    if (bmp) DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

// A frame and a label over a picture while arranging (premultiplied BGRA).
void arrangeMarks(std::vector<std::uint8_t>& px, int w, int h) {
    auto put = [&](int x, int y, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        std::uint8_t* p = &px[((size_t)y * w + x) * 4];
        p[0] = b, p[1] = g, p[2] = r, p[3] = 255;
    };
    for (int t = 0; t < 3; ++t) {   // a teal frame, dashed
        for (int x = 0; x < w; ++x)
            if ((x / 10) % 2 == 0) put(x, t, 63, 207, 142), put(x, h - 1 - t, 63, 207, 142);
        for (int y = 0; y < h; ++y)
            if ((y / 10) % 2 == 0) put(t, y, 63, 207, 142), put(w - 1 - t, y, 63, 207, 142);
    }
    for (int y = h - 20; y < h - 4; ++y)   // the sizing corner
        for (int x = w - 20; x < w - 4; ++x)
            if (x - (w - 20) + y - (h - 20) >= 14) put(x, y, 63, 207, 142);
}

}  // namespace

// Shown when it's switched on and you're live (streaming or recording), or while arranging; hidden otherwise.
void CaptureWindow::overlaysTick() {
    const bool live = streamer_.active() || recorder_.active();
    const bool want[2] = {overlayArranging_ || (live && settings_.overlayChat), overlayArranging_ || (live && settings_.overlayCamera)};
    for (int i = 0; i < 2; ++i) {
        if (want[i] && !overlays_[i]) makeOverlay(i);
        else if (!want[i] && overlays_[i]) closeOverlay(i);
    }
    // The camera: the first camera in the collection.
    if (overlays_[1]) {
        std::shared_ptr<video::VideoSource> cam;
        for (auto& s : scenes_.sources())
            if (s.kind == SourceKind::Camera) {
                auto it = live_.find(s.id);
                if (it != live_.end() && it->second.capture) cam = it->second.capture;
                break;
            }
        RECT r;
        GetWindowRect(overlays_[1], &r);
        engine_.setSelfView(cam, r.right - r.left, r.bottom - r.top);
        overlayNoCamera_ = !cam;
    } else {
        engine_.setSelfView(nullptr, 0, 0);
    }
}

void CaptureWindow::makeOverlay(int which) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{sizeof wc};
        wc.lpfnWndProc = overlayProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
        wc.lpszClassName = kOverlayClass;
        registered = RegisterClassExW(&wc) != 0;
    }
    // Where it was left, or a corner of the main screen to start with: chat right, camera bottom right.
    const int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    std::array<int, 4> r = which == 0 ? settings_.overlayChatRect : settings_.overlayCameraRect;
    if (r[2] < 80 || r[3] < 60) r = which == 0 ? std::array<int, 4>{sw - 380, 120, 340, 480} : std::array<int, 4>{sw - 340, sh - 260, 300, 169};
    const DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | (overlayArranging_ ? 0 : WS_EX_TRANSPARENT);
    HWND h = CreateWindowExW(ex, kOverlayClass, which == 0 ? L"Your chat (only you see this)" : L"Your camera (only you see this)", WS_POPUP, r[0], r[1],
                             r[2], r[3], nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!h) return;
    auto* d = new OverlayData{this, which};
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d);
    // Never in a capture of the screen (and so never in the stream).
    if (!SetWindowDisplayAffinity(h, WDA_EXCLUDEFROMCAPTURE)) {
        overlayCaptureRisk_ = true;
        log::warn("Your on-screen chat and camera can't be kept out of screen capture on this version of Windows");
    }
    overlays_[which] = h;
    overlayChatKey_.clear();
    ShowWindow(h, SW_SHOWNOACTIVATE);
    SetTimer(h, kOverlayTimer, which == 0 ? 250 : 33, nullptr);
    overlayFrame(which);
}

void CaptureWindow::closeOverlay(int which) {
    if (!overlays_[which]) return;
    DestroyWindow(overlays_[which]);
    overlays_[which] = nullptr;
    if (which == 1) engine_.setSelfView(nullptr, 0, 0);
}

// Moved or sized while arranging: kept (when the move ends), and drawn again at the new size.
void CaptureWindow::overlayMoved(int which, bool done) {
    HWND h = overlays_[which];
    if (!h) return;
    RECT r;
    GetWindowRect(h, &r);
    const std::array<int, 4> v{r.left, r.top, r.right - r.left, r.bottom - r.top};
    if (done) {
        (which == 0 ? settings_.overlayChatRect : settings_.overlayCameraRect) = v;
        settings_.save(settingsPath_);
        if (which == 1) engine_.setSelfView(nullptr, 0, 0), overlaysTick();   // the camera's picture at its new size
    }
    overlayChatKey_.clear();
    overlayFrame(which);
}

void CaptureWindow::overlayFrame(int which) {
    HWND h = overlays_[which];
    if (!h) return;
    RECT r;
    GetWindowRect(h, &r);
    const int w = r.right - r.left, ht = r.bottom - r.top;
    if (w <= 0 || ht <= 0) return;
    const float opacity = overlayArranging_ ? 1.0f : std::clamp(settings_.overlayOpacity, 0.2f, 1.0f);
    std::vector<std::uint8_t> px;
    if (which == 1) {
        const video::Engine::Thumb t = engine_.selfView();
        if (t.w == w && t.h == ht && !t.rgba.empty()) {
            if (t.gen == overlayCamGen_ && !overlayArranging_) return;   // nothing new
            overlayCamGen_ = t.gen;
            px = t.rgba;
        } else {   // no picture yet (or no camera): dark, so it can be placed
            px.assign((size_t)w * ht * 4, 0);
            for (std::size_t i = 0; i < px.size(); i += 4) px[i] = 30, px[i + 1] = 24, px[i + 2] = 20, px[i + 3] = 200;
        }
    } else {
        // The chat as the chat box design in the stream's theme, filling the window, drawn again when the messages change.
        const auto messages = video::designChat();
        std::string key = std::to_string(w) + "x" + std::to_string(ht) + (overlayArranging_ ? "A" : "") + "|" + std::to_string(GetTickCount64() / 5000);
        for (auto& m : messages) key += m.id + m.name + ":" + m.text + "\n";
        if (key == overlayChatKey_) return;
        overlayChatKey_ = key;
        dz::Document d = dz::themedTemplate("chat-box", currentTheme());
        dz::Element chat;
        for (auto& e : d.elements)
            if (e.kind == dz::Kind::Chat) chat = e;
        chat.x = 8, chat.y = 8, chat.w = (float)w - 16, chat.h = (float)ht - 16;
        chat.size = 22;
        chat.chatCount = std::max(3, ht / 70);
        chat.chatBubbles = true;   // on cards, so it reads over anything
        if (chat.chatBubble.a < 160) chat.chatBubble.a = 200;
        d.elements = {chat};
        d.width = w, d.height = ht;
        d.background = dz::Fill::none();
        video::DesignPicture pic;
        std::wstring err;
        if (!video::renderDesign(d, 1e9f, 1.0f, {}, pic, err) || pic.w != w || pic.h != ht) return;
        px.resize(pic.bgra.size());
        for (std::size_t i = 0; i < px.size(); i += 4) {   // straight to premultiplied
            const unsigned a = pic.bgra[i + 3];
            px[i] = (std::uint8_t)(pic.bgra[i] * a / 255), px[i + 1] = (std::uint8_t)(pic.bgra[i + 1] * a / 255);
            px[i + 2] = (std::uint8_t)(pic.bgra[i + 2] * a / 255), px[i + 3] = (std::uint8_t)a;
        }
        if (overlayArranging_ && messages.empty()) {   // something to see while placing it
            for (std::size_t i = 0; i < px.size(); i += 4)
                if (px[i + 3] < 120) px[i] = 30, px[i + 1] = 24, px[i + 2] = 20, px[i + 3] = 160;
        }
    }
    if (overlayArranging_) arrangeMarks(px, w, ht);
    putPixels(h, w, ht, px.data(), opacity);
}

// Settings › Streaming: the switches, how see-through, and Arrange.
float CaptureWindow::drawOverlaySettings(float x, float y, float colW) {
    using cjui::Align;
    using cjui::Font;
    const float y0 = y;
    gfx_.text(L"On your screen while live", {x, y, colW, 24}, Font::Heading, pal_.ink, {Align::Left, false, true});
    y += 28;
    y += gfx_.text(L"Your chat and your camera in small windows over your game or app while you stream or record, so you can read chat and see "
                   L"yourself. Only you see them: clicks go straight through, and they're kept out of screen capture, so they're never in the "
                   L"stream.",
                   {x, y, colW, 80}, Font::Small, pal_.inkMuted) + 10;
    auto row = [&](const std::string& id, const wchar_t* label, bool on, std::function<void()> act) {
        accessible(id, label, cjui::AccRole::CheckBox, on ? 1 : 0);
        toggle(id, x, y + 1, on, act);
        gfx_.text(label, {x + 60, y, colW - 60, 22}, Font::Body, pal_.ink, {Align::Left, false, true});
        y += 32;
    };
    row("ov:chat", L"Chat on my screen", settings_.overlayChat, [this] {
        settings_.overlayChat = !settings_.overlayChat;
        settings_.save(settingsPath_);
        overlaysTick();
        invalidate();
    });
    row("ov:camera", L"Me on my screen (your camera)", settings_.overlayCamera, [this] {
        settings_.overlayCamera = !settings_.overlayCamera;
        settings_.save(settingsPath_);
        overlaysTick();
        invalidate();
    });
    gfx_.text(L"See-through", {x, y + 6, 120, 22}, Font::Body, pal_.ink, {Align::Left, false, true});
    const float levels[] = {0.5f, 0.7f, 0.85f, 1.0f};
    int sel = -1;
    for (int i = 0; i < 4; ++i)
        if (std::fabs(settings_.overlayOpacity - levels[i]) < 0.01f) sel = i;
    segmented("ov:opacity", {x + 130, y, 320, 32}, {L"Half", L"A little", L"Barely", L"Solid"}, sel, [this](int i) {
        const float lv[] = {0.5f, 0.7f, 0.85f, 1.0f};
        settings_.overlayOpacity = lv[i];
        settings_.save(settingsPath_);
        overlayChatKey_.clear();
        overlayCamGen_ = 0;
    });
    y += 42;
    button("ov:arrange", {x, y, 200, 34}, overlayArranging_ ? L"Done" : L"Arrange…", [this] { arrangeOverlays(!overlayArranging_); }, overlayArranging_);
    gfx_.text(overlayArranging_ ? L"Drag them where you want; the bottom-right corner sizes them." : L"Shows both now so you can move and size them.",
              {x + 214, y + 7, colW - 214, 22}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
    y += 44;
    if (overlayCaptureRisk_)
        y += gfx_.text(L"This version of Windows can't keep them out of screen capture (it needs Windows 10 version 2004 or later): if you capture "
                       L"the whole screen, viewers would see them. Capture a window instead, or turn them off.",
                       {x, y, colW, 60}, Font::Small, pal_.live) + 8;
    if (overlays_[1] && overlayNoCamera_)
        y += gfx_.text(L"There's no camera in this scene collection yet, so the camera window stays empty.", {x, y, colW, 40}, Font::Small, pal_.inkFaint) + 8;
    return y - y0 + 6;
}

// Arrange: movable and sizable (clicks reach them) until Done; then click-through again.
void CaptureWindow::arrangeOverlays(bool on) {
    overlayArranging_ = on;
    for (int i = 0; i < 2; ++i) closeOverlay(i);
    overlaysTick();
    if (on) flash(L"Drag your chat and camera where you want them; the corner sizes them. Choose Done in Settings › Streaming when they're right.", 10);
    invalidate();
}

}  // namespace ncap
