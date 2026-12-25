#include "video/sources.hpp"

#include "video/devices.hpp"
#include "video/wgc.hpp"
#include "video/wgc_session.hpp"
#include "video/web_source.hpp"

#include "nlohmann/json.hpp"
#include "ncap/segment.hpp"

#include <dwmapi.h>
#include <dxgi1_2.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <thread>
#include <vector>

#ifndef MF_E_HW_MFT_FAILED_START_STREAMING
#define MF_E_HW_MFT_FAILED_START_STREAMING _HRESULT_TYPEDEF_(0xC00D3704L)
#endif

namespace ncap::video {

using nlohmann::json;

// ------------------------------------------------------------------ the base

std::wstring VideoSource::status() const {
    std::lock_guard<std::mutex> l(m_);
    return status_;
}

void VideoSource::setStatus(const std::wstring& s, bool problem) {
    std::lock_guard<std::mutex> l(m_);
    status_ = s;
    problem_ = problem;
}

void VideoSource::setSettings(const std::string& j) {
    std::lock_guard<std::mutex> l(m_);
    pending_ = j;
    changed_ = true;
}

bool VideoSource::takeSettings(std::string& j) {
    std::lock_guard<std::mutex> l(m_);
    if (!changed_) return false;
    changed_ = false;
    j = pending_;
    return true;
}

namespace {

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

std::string str(const json& j, const char* k, const std::string& fallback = {}) {
    return j.is_object() && j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : fallback;
}
bool flag(const json& j, const char* k, bool fallback) { return j.is_object() && j.contains(k) && j[k].is_boolean() ? j[k].get<bool>() : fallback; }

std::wstring sizeText(int w, int h) { return std::to_wstring(w) + L"×" + std::to_wstring(h); }

// A picture made on another thread, handed to the video thread.
struct CpuPicture {
    std::mutex m;
    std::vector<std::uint8_t> bgra;
    int w = 0, h = 0, stride = 0;
    std::uint64_t serial = 0;
};

// Copies the newest CPU picture into the target if it's newer than `seen`.
bool upload(Gpu& gpu, CpuPicture& p, std::uint64_t& seen, Target& out) {
    std::lock_guard<std::mutex> l(p.m);
    if (p.serial == seen || p.w <= 0 || p.h <= 0) return false;
    seen = p.serial;
    if (!out.ensure(gpu.device(), p.w, p.h)) return false;
    gpu.context()->UpdateSubresource(out.tex.Get(), 0, nullptr, p.bgra.data(), (UINT)p.stride, 0);
    return true;
}

// A thread that runs `grab` about every `ms` until stopped (the GDI methods).
class Ticker {
public:
    ~Ticker() { stop(); }
    template <class F>
    void start(int ms, F grab) {
        stop();
        quit_ = false;
        t_ = std::thread([this, ms, grab]() mutable {
            while (!quit_) {
                const ULONGLONG t0 = GetTickCount64();
                grab();
                const ULONGLONG spent = GetTickCount64() - t0;
                for (ULONGLONG waited = spent; waited < (ULONGLONG)ms && !quit_; waited += 5) Sleep(5);
            }
        });
    }
    void stop() {
        quit_ = true;
        if (t_.joinable()) t_.join();
    }
    bool running() const { return t_.joinable(); }

private:
    std::thread t_;
    std::atomic<bool> quit_{false};
};

// GDI: copies part of a device context into a CPU picture (compatibility methods).
struct GdiCopy {
    HDC mem = nullptr;
    HBITMAP bmp = nullptr;
    void* bits = nullptr;
    int w = 0, h = 0;
    ~GdiCopy() { release(); }
    void release() {
        if (bmp) DeleteObject(bmp);
        if (mem) DeleteDC(mem);
        bmp = nullptr;
        mem = nullptr;
        bits = nullptr;
        w = h = 0;
    }
    bool ensure(int width, int height) {
        if (bmp && width == w && height == h) return true;
        release();
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = width;
        bi.bmiHeader.biHeight = -height;   // top-down
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        HDC screen = GetDC(nullptr);
        mem = CreateCompatibleDC(screen);
        bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        ReleaseDC(nullptr, screen);
        if (!mem || !bmp) {
            release();
            return false;
        }
        SelectObject(mem, bmp);
        w = width;
        h = height;
        return true;
    }
    // Nothing but black (sampled): the copy didn't work.
    bool blank() {
        GdiFlush();
        const std::uint32_t* px = static_cast<const std::uint32_t*>(bits);
        for (int i = 0; i < 97; ++i) {
            const int x = (int)((long long)w * ((i * 37) % 97) / 97), y = (int)((long long)h * i / 97);
            if (px[(size_t)y * w + x] & 0x00FFFFFFu) return false;
        }
        return true;
    }
    void drawCursor(int originX, int originY) {
        CURSORINFO ci{};
        ci.cbSize = sizeof ci;
        if (!GetCursorInfo(&ci) || !(ci.flags & CURSOR_SHOWING) || !ci.hCursor) return;
        ICONINFO ii{};
        if (!GetIconInfo(ci.hCursor, &ii)) return;
        DrawIconEx(mem, ci.ptScreenPos.x - originX - (int)ii.xHotspot, ci.ptScreenPos.y - originY - (int)ii.yHotspot, ci.hCursor, 0, 0, 0,
                   nullptr, DI_NORMAL);
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
    }
    void publish(CpuPicture& p) {
        GdiFlush();
        std::lock_guard<std::mutex> l(p.m);
        p.w = w;
        p.h = h;
        p.stride = w * 4;
        p.bgra.resize((size_t)w * h * 4);
        std::memcpy(p.bgra.data(), bits, p.bgra.size());
        ++p.serial;
    }
};

// Windows.Graphics.Capture: WgcSession, in video/wgc_session.hpp (shared with web pages, 0.31).

// ------------------------------------------------------------------ the mouse pointer (Duplication)

// Desktop Duplication hands over the pointer separately: its shape (in one of three formats) and
// where it is. It's drawn on top in two passes: the coloured part, then the part that inverts
// what's under it (the text cursor, for one).
struct PointerShape {
    ComPtr<ID3D11ShaderResourceView> colour, invert;
    int w = 0, h = 0;
    POINT hotspot{};
    bool anyInvert = false;

    static ComPtr<ID3D11ShaderResourceView> texture(ID3D11Device* dev, const std::vector<std::uint32_t>& px, int w, int h) {
        D3D11_TEXTURE2D_DESC d{};
        d.Width = (UINT)w;
        d.Height = (UINT)h;
        d.MipLevels = d.ArraySize = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_IMMUTABLE;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{px.data(), (UINT)w * 4, 0};
        ComPtr<ID3D11Texture2D> tex;
        ComPtr<ID3D11ShaderResourceView> srv;
        if (SUCCEEDED(dev->CreateTexture2D(&d, &init, &tex))) dev->CreateShaderResourceView(tex.Get(), nullptr, &srv);
        return srv;
    }

    void set(ID3D11Device* dev, const DXGI_OUTDUPL_POINTER_SHAPE_INFO& info, const std::vector<std::uint8_t>& buf) {
        colour.Reset();
        invert.Reset();
        anyInvert = false;
        hotspot = info.HotSpot;
        const bool mono = info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME;
        w = (int)info.Width;
        h = mono ? (int)info.Height / 2 : (int)info.Height;
        if (w <= 0 || h <= 0) return;
        std::vector<std::uint32_t> col((size_t)w * h, 0), inv((size_t)w * h, 0xFF000000u);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                std::uint32_t& c = col[(size_t)y * w + x];
                std::uint32_t& v = inv[(size_t)y * w + x];
                if (mono) {
                    const std::uint8_t andBit = (buf[(size_t)y * info.Pitch + x / 8] >> (7 - x % 8)) & 1;
                    const std::uint8_t xorBit = (buf[(size_t)(y + h) * info.Pitch + x / 8] >> (7 - x % 8)) & 1;
                    if (!andBit) c = xorBit ? 0xFFFFFFFFu : 0xFF000000u;
                    else if (xorBit) { v = 0xFFFFFFFFu; anyInvert = true; }
                } else {
                    std::uint32_t p;
                    std::memcpy(&p, buf.data() + (size_t)y * info.Pitch + (size_t)x * 4, 4);
                    if (info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_COLOR) c = p;
                    else {   // masked colour: alpha 0 = this colour; 0xFF = XOR with the screen
                        if ((p >> 24) == 0) c = p | 0xFF000000u;
                        else if (p & 0x00FFFFFFu) { v = 0xFF000000u | (p & 0x00FFFFFFu); anyInvert = true; }
                    }
                }
            }
        colour = texture(dev, col, w, h);
        if (anyInvert) invert = texture(dev, inv, w, h);
    }
};

// ------------------------------------------------------------------ display capture

enum class Method { Duplication, Wgc, Gdi };

class DisplaySource : public VideoSource {
public:
    explicit DisplaySource(const std::string& settings) { setSettings(settings); }
    ~DisplaySource() override { close(); }

    void update(Gpu& gpu) override {
        wanted();
        std::string j;
        if (takeSettings(j)) {
            const json s = json::parse(j, nullptr, false);
            device_ = widen(str(s, "monitor"));
            method_ = str(s, "method", "auto");
            cursor_ = flag(s, "cursor", true);
            close();
            retryAt_ = 0;
        }
        if (!open_ && GetTickCount64() >= retryAt_) {
            if (!open(gpu)) retryAt_ = GetTickCount64() + 2000;
        }
        if (!open_) return;
        switch (using_) {
            case Method::Duplication: pullDuplication(gpu); break;
            case Method::Wgc:
                if (wgc_.pull(gpu, out_)) picture();
                break;
            case Method::Gdi:
                if (upload(gpu, cpu_, seen_, out_)) picture();
                break;
        }
    }

    bool screenArea(RECT& r) const override {
        if (!open_ || !hasPicture_) return false;
        r = rect_;
        return true;
    }

private:
    void picture() {
        hasPicture_ = true;
        if (w_ != out_.w || h_ != out_.h) {
            w_ = out_.w;
            h_ = out_.h;
            describe();
        }
    }
    void describe() {
        const wchar_t* how = using_ == Method::Duplication ? L"Desktop Duplication" : using_ == Method::Wgc ? L"Windows Graphics Capture"
                                                                                                           : L"Compatibility mode (GDI, up to 30 fps)";
        setStatus(std::wstring(how) + L" · " + sizeText(w_, h_));
    }

    bool open(Gpu& gpu) {
        close();
        MonitorInfo mon{};
        bool found = false;
        for (auto& m : listMonitors())
            if (m.device == device_ || (device_.empty() && m.primary)) {
                mon = m;
                found = true;
                break;
            }
        if (!found) {
            setStatus(L"This display isn't connected", true);
            return false;
        }
        rect_ = mon.rect;
        std::wstring why;
        const bool any = method_ == "auto";
        if ((any || method_ == "duplication") && openDuplication(gpu, why)) using_ = Method::Duplication;
        else if ((any || method_ == "wgc") && wgc_.open(gpu, nullptr, mon.handle, cursor_, why)) using_ = Method::Wgc;
        else if (any || method_ == "gdi") {
            using_ = Method::Gdi;
            const RECT r = rect_;
            const bool cursor = cursor_;
            ticker_.start(33, [this, r, cursor] {
                if (!recentlyWanted()) return;
                const int w = r.right - r.left, h = r.bottom - r.top;
                if (!gdi_.ensure(w, h)) return;
                HDC screen = GetDC(nullptr);
                BitBlt(gdi_.mem, 0, 0, w, h, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
                ReleaseDC(nullptr, screen);
                if (cursor) gdi_.drawCursor(r.left, r.top);
                gdi_.publish(cpu_);
            });
        } else {
            setStatus(L"Can't capture this display with the chosen method: " + why, true);
            return false;
        }
        open_ = true;
        w_ = 0;   // describe() on the first picture
        setStatus(L"Starting…");
        return true;
    }

    bool openDuplication(Gpu& gpu, std::wstring& why) {
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        if (FAILED(gpu.device()->QueryInterface(IID_PPV_ARGS(&dxgi))) || FAILED(dxgi->GetAdapter(&adapter))) return false;
        ComPtr<IDXGIOutput> out;
        for (UINT i = 0; adapter->EnumOutputs(i, &out) != DXGI_ERROR_NOT_FOUND; ++i, out.Reset()) {
            DXGI_OUTPUT_DESC d{};
            if (SUCCEEDED(out->GetDesc(&d)) && (device_.empty() ? d.AttachedToDesktop != FALSE : device_ == d.DeviceName)) break;
        }
        if (!out) {
            why = L"it's on a different graphics card";
            return false;
        }
        ComPtr<IDXGIOutput1> out1;
        if (FAILED(out.As(&out1))) return false;
        const HRESULT hr = out1->DuplicateOutput(gpu.device(), &dup_);
        if (FAILED(hr)) {
            why = hr == E_ACCESSDENIED ? L"Windows is showing a protected screen" : L"Desktop Duplication isn't available";
            return false;
        }
        DXGI_OUTDUPL_DESC dd{};
        dup_->GetDesc(&dd);
        rotation_ = dd.Rotation;
        return true;
    }

    void pullDuplication(Gpu& gpu) {
        DXGI_OUTDUPL_FRAME_INFO fi{};
        ComPtr<IDXGIResource> res;
        const HRESULT hr = dup_->AcquireNextFrame(0, &fi, &res);
        if (hr == DXGI_ERROR_WAIT_TIMEOUT) return;
        if (FAILED(hr)) {
            // Lost (a mode change, a full-screen switch, the secure desktop): start again shortly.
            close();
            retryAt_ = GetTickCount64() + (hr == DXGI_ERROR_ACCESS_LOST ? 100 : 1000);
            return;
        }
        bool changed = false;
        if (fi.LastMouseUpdateTime.QuadPart != 0) {
            pointerVisible_ = fi.PointerPosition.Visible != FALSE;
            pointerAt_ = fi.PointerPosition.Position;
            changed = true;
        }
        if (fi.PointerShapeBufferSize > 0) {
            std::vector<std::uint8_t> buf(fi.PointerShapeBufferSize);
            UINT need = 0;
            DXGI_OUTDUPL_POINTER_SHAPE_INFO info{};
            if (SUCCEEDED(dup_->GetFramePointerShape((UINT)buf.size(), buf.data(), &need, &info))) pointer_.set(gpu.device(), info, buf);
        }
        if (fi.LastPresentTime.QuadPart != 0 || !desk_) {
            ComPtr<ID3D11Texture2D> tex;
            if (SUCCEEDED(res.As(&tex))) {
                D3D11_TEXTURE2D_DESC d{};
                tex->GetDesc(&d);
                D3D11_TEXTURE2D_DESC have{};
                if (desk_) desk_->GetDesc(&have);
                if (!desk_ || have.Width != d.Width || have.Height != d.Height || have.Format != d.Format) {
                    desk_.Reset();
                    deskView_.Reset();
                    D3D11_TEXTURE2D_DESC c = d;
                    c.Usage = D3D11_USAGE_DEFAULT;
                    c.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                    c.CPUAccessFlags = 0;
                    c.MiscFlags = 0;
                    c.MipLevels = c.ArraySize = 1;
                    if (SUCCEEDED(gpu.device()->CreateTexture2D(&c, nullptr, &desk_))) gpu.device()->CreateShaderResourceView(desk_.Get(), nullptr, &deskView_);
                }
                if (desk_) {
                    gpu.context()->CopyResource(desk_.Get(), tex.Get());
                    deskW_ = (int)d.Width;
                    deskH_ = (int)d.Height;
                    changed = true;
                }
            }
        }
        dup_->ReleaseFrame();
        if (changed && deskView_) compose(gpu);
    }

    // The desktop (turned the way the monitor is) and the pointer, into this source's picture.
    void compose(Gpu& gpu) {
        const bool sideways = rotation_ == DXGI_MODE_ROTATION_ROTATE90 || rotation_ == DXGI_MODE_ROTATION_ROTATE270;
        const int w = sideways ? deskH_ : deskW_, h = sideways ? deskW_ : deskH_;
        if (!out_.ensure(gpu.device(), w, h)) return;
        gpu.begin(out_.rtv.Get(), w, h);
        const Pt corners[4] = {{0, 0}, {(float)w, 0}, {(float)w, (float)h}, {0, (float)h}};
        Pt uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        if (rotation_ == DXGI_MODE_ROTATION_ROTATE90) { uv[0] = {0, 1}; uv[1] = {0, 0}; uv[2] = {1, 0}; uv[3] = {1, 1}; }
        else if (rotation_ == DXGI_MODE_ROTATION_ROTATE180) { uv[0] = {1, 1}; uv[1] = {0, 1}; uv[2] = {0, 0}; uv[3] = {1, 0}; }
        else if (rotation_ == DXGI_MODE_ROTATION_ROTATE270) { uv[0] = {1, 0}; uv[1] = {1, 1}; uv[2] = {0, 1}; uv[3] = {0, 0}; }
        gpu.setBlend(Gpu::Blend::Alpha);
        gpu.drawTexture(deskView_.Get(), corners, uv, 1, true);
        if (cursor_ && pointerVisible_ && pointer_.colour) {
            const float x = (float)(pointerAt_.x), y = (float)(pointerAt_.y), pw = (float)pointer_.w, ph = (float)pointer_.h;
            const Pt pc[4] = {{x, y}, {x + pw, y}, {x + pw, y + ph}, {x, y + ph}};
            const Pt full[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            gpu.drawTexture(pointer_.colour.Get(), pc, full, 1, false);
            if (pointer_.invert) {
                gpu.setBlend(Gpu::Blend::Invert);
                gpu.drawTexture(pointer_.invert.Get(), pc, full, 1, true);
                gpu.setBlend(Gpu::Blend::Alpha);
            }
        }
        picture();
    }

    void close() {
        ticker_.stop();
        wgc_.close();
        dup_.Reset();
        desk_.Reset();
        deskView_.Reset();
        open_ = false;
    }

    std::wstring device_;
    std::string method_ = "auto";
    bool cursor_ = true;
    bool open_ = false;
    ULONGLONG retryAt_ = 0;
    Method using_ = Method::Duplication;
    RECT rect_{};
    // Duplication
    ComPtr<IDXGIOutputDuplication> dup_;
    ComPtr<ID3D11Texture2D> desk_;
    ComPtr<ID3D11ShaderResourceView> deskView_;
    int deskW_ = 0, deskH_ = 0;
    DXGI_MODE_ROTATION rotation_ = DXGI_MODE_ROTATION_IDENTITY;
    PointerShape pointer_;
    bool pointerVisible_ = false;
    POINT pointerAt_{};
    // WGC
    WgcSession wgc_;
    // GDI
    Ticker ticker_;
    GdiCopy gdi_;
    CpuPicture cpu_;
    std::uint64_t seen_ = 0;
};

// ------------------------------------------------------------------ window capture

class WindowSource : public VideoSource {
public:
    explicit WindowSource(const std::string& settings) { setSettings(settings); }
    ~WindowSource() override { close(); }

    void update(Gpu& gpu) override {
        wanted();
        std::string j;
        if (takeSettings(j)) {
            const json s = json::parse(j, nullptr, false);
            wanted_.title = str(s, "title");
            wanted_.windowClass = str(s, "class");
            wanted_.exe = str(s, "exe");
            method_ = str(s, "method", "auto");
            cursor_ = flag(s, "cursor", true);
            close();
            retryAt_ = 0;
        }
        const ULONGLONG now = GetTickCount64();
        if (hwnd_ && !IsWindow(hwnd_)) {
            close();   // the program closed: keep the last picture until it's back
            retryAt_ = now + 500;
        }
        if (!hwnd_ && now >= retryAt_) {
            retryAt_ = now + 1000;
            HWND h = findWindow(wanted_);
            if (!h) {
                const std::string who = !wanted_.exe.empty() ? wanted_.exe : wanted_.title;
                setStatus(L"Waiting for " + widen(who) + L" to open");
            } else if (!open(gpu, h)) {
                retryAt_ = now + 3000;
            }
        }
        if (!hwnd_) return;
        if (IsIconic(hwnd_)) {
            if (!minimised_) {
                minimised_ = true;
                setStatus(L"Minimised: showing its last picture");
            }
            return;
        }
        if (minimised_) {
            minimised_ = false;
            w_ = 0;   // describe again
        }
        const bool got = using_ == Method::Wgc ? wgc_.pull(gpu, out_) : upload(gpu, cpu_, seen_, out_);
        if (got) {
            hasPicture_ = true;
            if (w_ != out_.w || h_ != out_.h) {
                w_ = out_.w;
                h_ = out_.h;
                setStatus(std::wstring(using_ == Method::Wgc ? L"Windows Graphics Capture" : L"Compatibility mode (GDI, up to 30 fps)") + L" · " +
                          sizeText(w_, h_));
            }
        }
    }

private:
    bool open(Gpu& gpu, HWND h) {
        std::wstring why;
        const bool any = method_ == "auto";
        if ((any || method_ == "wgc") && wgc_.open(gpu, h, nullptr, cursor_, why)) using_ = Method::Wgc;
        else if (any || method_ == "gdi") {
            using_ = Method::Gdi;
            const bool cursor = cursor_;
            ticker_.start(33, [this, h, cursor] {
                if (!recentlyWanted() || !IsWindow(h) || IsIconic(h)) return;
                RECT r{};
                GetWindowRect(h, &r);
                const int w = r.right - r.left, ht = r.bottom - r.top;
                if (w <= 0 || ht <= 0 || !gdi_.ensure(w, ht)) return;
                // PrintWindow asks the window to draw itself, so it works when covered. Some
                // windows (and some systems) answer with nothing; then copy what's on screen.
                if (!PrintWindow(h, gdi_.mem, 2 /* PW_RENDERFULLCONTENT */) || gdi_.blank()) {
                    HDC dc = GetWindowDC(h);
                    BitBlt(gdi_.mem, 0, 0, w, ht, dc, 0, 0, SRCCOPY);
                    ReleaseDC(h, dc);
                }
                if (cursor) gdi_.drawCursor(r.left, r.top);
                gdi_.publish(cpu_);
            });
        } else {
            setStatus(L"Can't capture this window with the chosen method: " + why, true);
            return false;
        }
        hwnd_ = h;
        minimised_ = false;
        w_ = 0;
        setStatus(L"Starting…");
        return true;
    }
    void close() {
        ticker_.stop();
        wgc_.close();
        hwnd_ = nullptr;
    }

public:
    bool screenArea(RECT& r) const override {
        if (!hwnd_ || !hasPicture_ || minimised_) return false;
        // The window as it's seen (without the invisible resizing borders), which is what's captured.
        if (FAILED(DwmGetWindowAttribute(hwnd_, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r)) && !GetWindowRect(hwnd_, &r)) return false;
        return r.right > r.left && r.bottom > r.top;
    }

private:
    WindowIdentity wanted_;
    std::string method_ = "auto";
    bool cursor_ = true;
    HWND hwnd_ = nullptr;
    bool minimised_ = false;
    ULONGLONG retryAt_ = 0;
    Method using_ = Method::Wgc;
    WgcSession wgc_;
    Ticker ticker_;
    GdiCopy gdi_;
    CpuPicture cpu_;
    std::uint64_t seen_ = 0;
};

// ------------------------------------------------------------------ cameras

// Background blur or removal and auto-framing (0.33): the shaders. uv = box.xy + t * box.zw, so the same pass
// crops for auto-framing.
const char kPersonShader[] = R"(
Texture2D tex : register(t0);
Texture2D mask : register(t1);
SamplerState s : register(s0);
cbuffer C : register(b0) { float4 pos[4]; float4 uv[4]; float4 box; float4 edge; };
struct V { float4 p : SV_Position; float2 t : TEXCOORD0; };
float4 ps(V v) : SV_Target {
    float2 u = box.xy + v.t * box.zw;
    float3 c = tex.Sample(s, u).rgb;
    float a = edge.z > 0.5 ? smoothstep(edge.x, edge.y, mask.Sample(s, u).r) : 1.0;
    return float4(c, a);
}
)";
// A blur along one direction (box.xy, one texel times the spread), 9 taps weighted like a Gaussian.
const char kBlurShader[] = R"(
Texture2D tex : register(t0);
SamplerState s : register(s0);
cbuffer C : register(b0) { float4 pos[4]; float4 uv[4]; float4 box; float4 edge; };
struct V { float4 p : SV_Position; float2 t : TEXCOORD0; };
float4 ps(V v) : SV_Target {
    const float w[5] = {0.227, 0.195, 0.122, 0.054, 0.016};
    float3 c = tex.Sample(s, v.t).rgb * w[0];
    [unroll] for (int i = 1; i < 5; ++i) {
        c += tex.Sample(s, v.t + box.xy * i).rgb * w[i];
        c += tex.Sample(s, v.t - box.xy * i).rgb * w[i];
    }
    return float4(c, 1);
}
)";

class CameraSource : public VideoSource {
public:
    explicit CameraSource(const std::string& settings) { setSettings(settings); }
    ~CameraSource() override {
        stopPerson();
        stop();
    }

    bool hasAlpha() const override { return cutOut_; }

    void update(Gpu& gpu) override {
        wanted();
        std::string j;
        if (takeSettings(j)) {
            const json s = json::parse(j, nullptr, false);
            const std::wstring link = widen(str(s, "device"));
            name_ = widen(str(s, "name"));
            // The background and framing (0.33) change without reopening the camera.
            segment::Effect e;
            if (s.is_object() && s.contains("effect")) e = segment::fromJson(s["effect"].dump());
            {
                std::lock_guard<std::mutex> l(personM_);
                effect_ = e;
            }
            if (e.active() && !personThread_.joinable()) startPerson();
            if (!e.active()) stopPerson();
            if (link != link_ || !thread_.joinable()) {
                stop();
                link_ = link;
                quit_ = false;
                thread_ = std::thread([this] { run(); });
            }
        }
        segment::Effect e;
        {
            std::lock_guard<std::mutex> l(personM_);
            e = effect_;
        }
        if (!e.active()) {
            cutOut_ = false;
            if (upload(gpu, cpu_, seen_, out_)) {
                hasPicture_ = true;
                w_ = out_.w;
                h_ = out_.h;
            }
            return;
        }
        const bool fresh = upload(gpu, cpu_, seen_, raw_);
        if (!raw_.tex) return;
        drawPerson(gpu, e, fresh);
    }

private:
    // ---------------------------------------------------------------- the person (0.33)

    void startPerson() {
        stopPerson();
        personQuit_ = false;
        personThread_ = std::thread([this] { personLoop(); });
    }
    void stopPerson() {
        personQuit_ = true;
        if (personThread_.joinable()) personThread_.join();
        std::lock_guard<std::mutex> l(personM_);
        maskBytes_.clear();
        maskSerial_ = 0;
    }

    // Its own thread: the newest camera picture, at most about 20 times a second, through the network.
    void personLoop() {
        segment::Network net;
        std::size_t size = 0;
        const std::uint8_t* model = segment::bundledModel(size);
        std::string err;
        if (!net.load(model, size, err)) {
            setStatus(L"The background effect couldn't start: " + widen(err), true);
            return;
        }
        const int W = net.inputWidth(), H = net.inputHeight();
        std::vector<float> in, mask((std::size_t)W * H);
        std::vector<std::uint8_t> bytes;
        std::uint64_t done = 0;
        while (!personQuit_) {
            const ULONGLONG t0 = GetTickCount64();
            bool have = false;
            if (recentlyWanted()) {
                std::lock_guard<std::mutex> l(cpu_.m);
                if (cpu_.serial != done && cpu_.w > 0 && cpu_.h > 0) {
                    segment::inputFromBgra(cpu_.bgra.data(), cpu_.w, cpu_.h, cpu_.stride, W, H, in);
                    done = cpu_.serial;
                    have = true;
                }
            }
            if (have) {
                net.run(in.data(), mask.data());
                segment::toBytes(mask, bytes, 0.35f);   // a little of the last frame, so the edge doesn't shimmer
                segment::Box box;
                const bool found = segment::personBox(mask, W, H, box);
                std::lock_guard<std::mutex> l(personM_);
                maskBytes_ = bytes;
                maskW_ = W;
                maskH_ = H;
                personBox_ = box;
                personFound_ = found;
                ++maskSerial_;
            }
            const ULONGLONG spent = GetTickCount64() - t0;
            for (ULONGLONG waited = spent; waited < 50 && !personQuit_; waited += 5) Sleep(5);
        }
    }

    // Video thread: the picture with its background blurred or cut out, and auto-framed.
    void drawPerson(Gpu& gpu, const segment::Effect& e, bool fresh) {
        if (!personPs_ && !personFailed_) {
            std::string err;
            personPs_ = gpu.compilePixelShader(kPersonShader, err);
            if (personPs_) blurPs_ = gpu.compilePixelShader(kBlurShader, err);
            if (!personPs_ || !blurPs_) {
                personFailed_ = true;
                setStatus(L"The background effect couldn't be drawn: " + widen(err.substr(0, 200)), true);
            }
        }
        if (!personPs_ || !blurPs_) return;
        bool haveMask = false;
        {
            std::lock_guard<std::mutex> l(personM_);
            if (maskSerial_ && maskSerial_ != maskSeen_) {
                maskSeen_ = maskSerial_;
                uploadMask(gpu, maskBytes_.data(), maskW_, maskH_);
                if (e.framing) wantedBox_ = personFound_ ? segment::frameFor(personBox_, e.zoom, (float)raw_.w / (float)raw_.h) : segment::Box{};
                found_ = personFound_;
            }
            haveMask = mask_ != nullptr;
        }
        if (!fresh && !haveMask) return;
        // Auto-framing glides at the video thread's pace.
        const ULONGLONG now = GetTickCount64();
        const float dt = lastFrame_ ? (float)(now - lastFrame_) / 1000.0f : 0.0f;
        lastFrame_ = now;
        const segment::Box box = e.framing ? framer_.step(wantedBox_, found_, dt) : segment::Box{};
        if (!e.framing) framer_.reset();
        const int W = raw_.w, H = raw_.h;
        if (!out_.ensure(gpu.device(), W, H)) return;
        const bool cut = e.background != segment::Background::Keep && haveMask;
        float lo = 0, hi = 1;
        segment::edgeRange(e.edge, lo, hi);
        const Pt full[4] = {{0, 0}, {(float)W, 0}, {(float)W, (float)H}, {0, (float)H}};
        if (e.background == segment::Background::Blur && haveMask) {
            // The background: a quarter-size copy, blurred twice (across, then down), stretched back up.
            const int sw = std::max(1, W / 4), sh = std::max(1, H / 4);
            if (!small_.ensure(gpu.device(), sw, sh) || !small2_.ensure(gpu.device(), sw, sh)) return;
            const Pt sfull[4] = {{0, 0}, {(float)sw, 0}, {(float)sw, (float)sh}, {0, (float)sh}};
            gpu.setBlend(Gpu::Blend::Replace);
            gpu.begin(small_.rtv.Get(), sw, sh);
            const float copy[8] = {box.x, box.y, box.w, box.h, 0, 1, 0, 0};
            gpu.drawWithValues(personPs_.Get(), raw_.srv.Get(), nullptr, sfull, copy);
            const float r = segment::blurRadius(e.blur) / 2;
            for (int pass = 0; pass < 2; ++pass) {
                const float across[8] = {r / sw, 0, 0, 0, 0, 0, 0, 0};
                gpu.begin(small2_.rtv.Get(), sw, sh);
                gpu.drawWithValues(blurPs_.Get(), small_.srv.Get(), nullptr, sfull, across);
                const float down[8] = {0, r / sh, 0, 0, 0, 0, 0, 0};
                gpu.begin(small_.rtv.Get(), sw, sh);
                gpu.drawWithValues(blurPs_.Get(), small2_.srv.Get(), nullptr, sfull, down);
            }
            gpu.begin(out_.rtv.Get(), W, H);
            const Pt suv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
            gpu.drawTexture(small_.srv.Get(), full, suv, 1, true);
            gpu.setBlend(Gpu::Blend::Alpha);   // the person, sharp, over it
            const float person[8] = {box.x, box.y, box.w, box.h, lo, hi, 1, 0};
            gpu.drawWithValues(personPs_.Get(), raw_.srv.Get(), mask_.Get(), full, person);
            cutOut_ = false;
        } else {
            // Removed (the person alone, see-through round them), or only framed.
            gpu.clear(out_.rtv.Get(), 0, 0, 0, 0);
            gpu.begin(out_.rtv.Get(), W, H);
            gpu.setBlend(Gpu::Blend::Replace);
            const float person[8] = {box.x, box.y, box.w, box.h, lo, hi, cut ? 1.0f : 0.0f, 0};
            gpu.drawWithValues(personPs_.Get(), raw_.srv.Get(), cut ? mask_.Get() : nullptr, full, person);
            gpu.setBlend(Gpu::Blend::Alpha);
            cutOut_ = cut;
        }
        hasPicture_ = true;
        w_ = W;
        h_ = H;
    }

    void uploadMask(Gpu& gpu, const std::uint8_t* bytes, int w, int h) {
        if (!bytes || w <= 0 || h <= 0) return;
        if (!maskTex_ || maskTexW_ != w || maskTexH_ != h) {
            D3D11_TEXTURE2D_DESC d{};
            d.Width = (UINT)w;
            d.Height = (UINT)h;
            d.MipLevels = 1;
            d.ArraySize = 1;
            d.Format = DXGI_FORMAT_R8_UNORM;
            d.SampleDesc.Count = 1;
            d.Usage = D3D11_USAGE_DEFAULT;
            d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            maskTex_.Reset();
            mask_.Reset();
            if (FAILED(gpu.device()->CreateTexture2D(&d, nullptr, &maskTex_)) ||
                FAILED(gpu.device()->CreateShaderResourceView(maskTex_.Get(), nullptr, &mask_))) {
                maskTex_.Reset();
                mask_.Reset();
                return;
            }
            maskTexW_ = w;
            maskTexH_ = h;
        }
        gpu.context()->UpdateSubresource(maskTex_.Get(), 0, nullptr, bytes, (UINT)w, 0);
    }

    void stop() {
        quit_ = true;
        if (thread_.joinable()) thread_.join();
    }

    // NORTHRAY_TEST_CAMERA=1 (a diagnostic, for checking the background effect where there's no camera, as in Wine):
    // every camera shows a drawn head-and-shoulders figure moving slowly in front of a striped wall instead.
    void runTestPicture() {
        setStatus(L"Test picture (NORTHRAY_TEST_CAMERA)");
        const int w = 1280, h = 720;
        std::vector<std::uint8_t> px((std::size_t)w * h * 4);
        const ULONGLONG start = GetTickCount64();
        while (!quit_) {
            const float t = (float)(GetTickCount64() - start) / 1000.0f;
            const float cx = w * (0.5f + 0.18f * std::sin(t * 0.4f));
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    std::uint8_t* p = px.data() + ((std::size_t)y * w + x) * 4;
                    const bool stripe = (x / 12) % 2 == 0;   // thin upright stripes: easy to see blurred
                    std::uint8_t r = stripe ? 150 : 110, g = stripe ? 160 : 120, b = stripe ? 120 : 90;
                    const float hx = (x - cx) / (w * 0.09f), hy = (y - h * 0.38f) / (h * 0.2f);
                    const float bx = (x - cx) / (w * 0.22f), by = (y - h * 1.05f) / (h * 0.5f);
                    if (bx * bx + by * by < 1) r = 51, g = 77, b = 153;
                    if (hx * hx + hy * hy < 1) r = 217, g = 166, b = 128;
                    p[0] = b, p[1] = g, p[2] = r, p[3] = 255;
                }
            if (recentlyWanted()) {
                std::lock_guard<std::mutex> l(cpu_.m);
                cpu_.w = w;
                cpu_.h = h;
                cpu_.stride = w * 4;
                cpu_.bgra = px;
                ++cpu_.serial;
            }
            for (int i = 0; i < 6 && !quit_; ++i) Sleep(5);
        }
    }

    void run() {
        if (const char* test = std::getenv("NORTHRAY_TEST_CAMERA"); test && *test == '1') {
            runTestPicture();
            return;
        }
        const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool mf = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
        while (!quit_ && mf) {
            const HRESULT hr = readUntilStopped();
            if (quit_) break;
            if (hr == E_ACCESSDENIED)
                setStatus(L"Windows' camera privacy settings are blocking desktop apps (Settings › Privacy & security › Camera)", true);
            else if (hr == MF_E_HW_MFT_FAILED_START_STREAMING || hr == HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION))
                setStatus(L"Another program is using this camera", true);
            else
                setStatus(L"The camera isn't available (unplugged or turned off?); trying again", true);
            for (int i = 0; i < 60 && !quit_; ++i) Sleep(50);   // try again in 3 s
        }
        if (mf) MFShutdown();
        if (SUCCEEDED(co)) CoUninitialize();
    }

    HRESULT readUntilStopped() {
        ComPtr<IMFAttributes> attrs;
        ComPtr<IMFMediaSource> source;
        HRESULT hr = MFCreateAttributes(&attrs, 2);
        if (SUCCEEDED(hr)) hr = attrs->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
        if (SUCCEEDED(hr)) hr = attrs->SetString(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_SYMBOLIC_LINK, link_.c_str());
        if (SUCCEEDED(hr)) hr = MFCreateDeviceSource(attrs.Get(), &source);
        if (FAILED(hr)) return hr;
        ComPtr<IMFAttributes> readerAttrs;
        ComPtr<IMFSourceReader> reader;
        MFCreateAttributes(&readerAttrs, 1);
        readerAttrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
        hr = MFCreateSourceReaderFromMediaSource(source.Get(), readerAttrs.Get(), &reader);
        if (FAILED(hr)) {
            source->Shutdown();
            return hr;
        }
        const DWORD stream = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM;
        // The camera's own format: the largest up to 1080p that manages 30 fps or more (a bigger
        // picture at 5 fps looks worse on stream than a smaller one at 30).
        ComPtr<IMFMediaType> best;
        double bestScore = -1;
        std::wstring bestDesc;
        for (DWORD i = 0;; ++i) {
            ComPtr<IMFMediaType> t;
            if (FAILED(reader->GetNativeMediaType(stream, i, &t))) break;
            UINT32 w = 0, h = 0, num = 0, den = 1;
            MFGetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, &w, &h);
            MFGetAttributeRatio(t.Get(), MF_MT_FRAME_RATE, &num, &den);
            const double fps = den ? (double)num / den : 0;
            if (w == 0 || h == 0) continue;
            double score = (double)std::min<UINT32>(w * h, 1920 * 1080) / (1920.0 * 1080.0) * 10;
            if (w * h > 1920u * 1080u) score -= 2;
            if (fps >= 29) score += 20;
            score += std::min(fps, 60.0) / 60.0;
            if (score > bestScore) {
                bestScore = score;
                best = t;
                bestDesc = sizeText((int)w, (int)h) + L" at " + std::to_wstring((int)(fps + 0.5)) + L" fps";
            }
        }
        if (best) reader->SetCurrentMediaType(stream, nullptr, best.Get());
        // Ask for 32-bit RGB; the reader converts.
        ComPtr<IMFMediaType> rgb;
        MFCreateMediaType(&rgb);
        rgb->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        rgb->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
        hr = reader->SetCurrentMediaType(stream, nullptr, rgb.Get());
        ComPtr<IMFMediaType> actual;
        if (SUCCEEDED(hr)) hr = reader->GetCurrentMediaType(stream, &actual);
        if (FAILED(hr)) {
            source->Shutdown();
            return hr;
        }
        UINT32 w = 0, h = 0;
        MFGetAttributeSize(actual.Get(), MF_MT_FRAME_SIZE, &w, &h);
        INT32 stride = (INT32)MFGetAttributeUINT32(actual.Get(), MF_MT_DEFAULT_STRIDE, w * 4);
        setStatus(bestDesc.empty() ? sizeText((int)w, (int)h) : bestDesc);
        while (!quit_) {
            DWORD flags = 0;
            ComPtr<IMFSample> sample;
            hr = reader->ReadSample(stream, 0, nullptr, &flags, nullptr, &sample);
            if (FAILED(hr) || (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_ENDOFSTREAM))) {
                if (SUCCEEDED(hr)) hr = E_FAIL;
                break;
            }
            if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
                actual.Reset();
                reader->GetCurrentMediaType(stream, &actual);
                MFGetAttributeSize(actual.Get(), MF_MT_FRAME_SIZE, &w, &h);
                stride = (INT32)MFGetAttributeUINT32(actual.Get(), MF_MT_DEFAULT_STRIDE, w * 4);
            }
            if (!sample) continue;
            ComPtr<IMFMediaBuffer> buf;
            if (FAILED(sample->ConvertToContiguousBuffer(&buf))) continue;
            BYTE* data = nullptr;
            DWORD len = 0;
            if (FAILED(buf->Lock(&data, nullptr, &len))) continue;
            const size_t row = (size_t)w * 4;
            if (len >= row * h && recentlyWanted()) {   // the camera stays open; copying waits until it's shown
                std::lock_guard<std::mutex> l(cpu_.m);
                cpu_.w = (int)w;
                cpu_.h = (int)h;
                cpu_.stride = (int)row;
                cpu_.bgra.resize(row * h);
                // A negative stride means the rows are stored bottom-up.
                for (UINT32 y = 0; y < h; ++y) {
                    const BYTE* src = stride < 0 ? data + (size_t)(h - 1 - y) * row : data + (size_t)y * (size_t)stride;
                    std::memcpy(cpu_.bgra.data() + (size_t)y * row, src, row);
                }
                ++cpu_.serial;
            }
            buf->Unlock();
        }
        source->Shutdown();
        return hr;
    }

    std::wstring link_, name_;
    std::thread thread_;
    std::atomic<bool> quit_{false};
    CpuPicture cpu_;
    std::uint64_t seen_ = 0;

    // The person (0.33). personM_ guards effect_ and the mask hand-over.
    std::mutex personM_;
    segment::Effect effect_;
    std::thread personThread_;
    std::atomic<bool> personQuit_{false};
    std::vector<std::uint8_t> maskBytes_;
    int maskW_ = 0, maskH_ = 0;
    std::uint64_t maskSerial_ = 0, maskSeen_ = 0;
    segment::Box personBox_;
    bool personFound_ = false;
    // Video thread only.
    Target raw_, small_, small2_;
    ComPtr<ID3D11Texture2D> maskTex_;
    ComPtr<ID3D11ShaderResourceView> mask_;
    int maskTexW_ = 0, maskTexH_ = 0;
    ComPtr<ID3D11PixelShader> personPs_, blurPs_;
    bool personFailed_ = false;
    std::atomic<bool> cutOut_{false};
    segment::Framer framer_;
    segment::Box wantedBox_;
    bool found_ = false;
    ULONGLONG lastFrame_ = 0;
};

// ------------------------------------------------------------------ the sync test pattern

// White for the first 33 ms of each second of the performance counter, black otherwise: with the
// sync tone (a beep at the same moments), a recording shows whether picture and sound line up.
class SyncPattern : public VideoSource {
public:
    void update(Gpu& gpu) override {
        LARGE_INTEGER f, c;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&c);
        const double t = (double)c.QuadPart / (double)f.QuadPart;
        const bool white = t - std::floor(t) < 0.033;
        if (!out_.ensure(gpu.device(), 640, 360)) return;
        if (!hasPicture_ || white != white_) {
            const float v = white ? 1.0f : 0.0f;
            gpu.clear(out_.rtv.Get(), v, v, v, 1);
            white_ = white;
            hasPicture_ = true;
            w_ = 640;
            h_ = 360;
            setStatus(L"Sync test: a white flash at the start of each second, with the test tone's beep");
        }
    }

private:
    bool white_ = false;
};

}  // namespace

std::shared_ptr<VideoSource> createVideoSource(SourceKind kind, const std::string& settings) {
    if (kind == SourceKind::Colour && settings.find("\"sync\"") != std::string::npos) return std::make_shared<SyncPattern>();
    switch (kind) {
        case SourceKind::Display: return std::make_shared<DisplaySource>(settings);
        case SourceKind::Window: return std::make_shared<WindowSource>(settings);
        case SourceKind::Camera: return std::make_shared<CameraSource>(settings);
        case SourceKind::Browser: return createWebSource(settings);
        default: return createMadeSource(kind, settings);
    }
}

}  // namespace ncap::video
