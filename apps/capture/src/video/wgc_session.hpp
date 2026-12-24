// NorthRay Capture: one Windows.Graphics.Capture session (a window, a monitor, or a visual of Capture's
// own), copied into a Target on the video thread. Moved out of sources.cpp in 0.31 so web page
// sources use the same code.
#pragma once

#include "video/gpu.hpp"
#include "video/wgc.hpp"

#include <algorithm>
#include <string>

namespace ncap::video {

class WgcSession {
public:
    ~WgcSession() { close(); }
    // The item's size, or {0,0} on failure (with `why`).
    bool open(Gpu& gpu, HWND window, HMONITOR monitor, bool cursor, std::wstring& why) {
        close();
        if (!wgc::supported()) {
            why = L"Windows Graphics Capture isn't available on this version of Windows";
            return false;
        }
        HRESULT hr = window ? wgc::itemForWindow(window, &item_) : wgc::itemForMonitor(monitor, &item_);
        if (FAILED(hr) || !item_) {
            why = L"Windows wouldn't capture it";
            return false;
        }
        return start(gpu, cursor, why);
    }
    // An item made elsewhere (a web page's visual, 0.31); the session keeps its own reference.
    bool open(Gpu& gpu, wgc::IGraphicsCaptureItem* item, std::wstring& why) {
        close();
        if (!item || !wgc::supported()) {
            why = L"Windows Graphics Capture isn't available on this version of Windows";
            return false;
        }
        item_ = item;
        item_->AddRef();
        return start(gpu, false, why);
    }

private:
    bool start(Gpu& gpu, bool cursor, std::wstring& why) {
        if (FAILED(wgc::wrapDevice(gpu.device(), &device_)) || FAILED(item_->get_Size(&size_)) ||
            FAILED(wgc::createFramePool(device_, size_, &pool_)) || FAILED(pool_->CreateCaptureSession(item_, &session_))) {
            why = L"Windows Graphics Capture couldn't start";
            close();
            return false;
        }
        wgc::IGraphicsCaptureSession2* s2 = nullptr;
        if (SUCCEEDED(session_->QueryInterface(__uuidof(wgc::IGraphicsCaptureSession2), reinterpret_cast<void**>(&s2)))) {
            s2->put_IsCursorCaptureEnabled(cursor);
            s2->Release();
        }
        // Windows 11 draws a yellow border round what's captured unless told it isn't needed.
        wgc::IGraphicsCaptureSession3* s3 = nullptr;
        if (SUCCEEDED(session_->QueryInterface(__uuidof(wgc::IGraphicsCaptureSession3), reinterpret_cast<void**>(&s3)))) {
            s3->put_IsBorderRequired(false);
            s3->Release();
        }
        if (FAILED(session_->StartCapture())) {
            why = L"Windows Graphics Capture couldn't start";
            close();
            return false;
        }
        return true;
    }

public:
    // Copies the newest frame into `out`; true if there was one.
    bool pull(Gpu& gpu, Target& out) {
        if (!pool_) return false;
        wgc::IDirect3D11CaptureFrame* frame = nullptr;
        for (;;) {   // only the newest matters
            wgc::IDirect3D11CaptureFrame* next = nullptr;
            if (FAILED(pool_->TryGetNextFrame(&next)) || !next) break;
            if (frame) closeFrame(frame);
            frame = next;
        }
        if (!frame) return false;
        bool got = false;
        wgc::SizeInt32 content{};
        IInspectable* surface = nullptr;
        if (SUCCEEDED(frame->get_ContentSize(&content)) && SUCCEEDED(frame->get_Surface(&surface)) && surface) {
            wgc::IDirect3DDxgiInterfaceAccess* access = nullptr;
            ID3D11Texture2D* tex = nullptr;
            if (SUCCEEDED(surface->QueryInterface(__uuidof(wgc::IDirect3DDxgiInterfaceAccess), reinterpret_cast<void**>(&access))) &&
                SUCCEEDED(access->GetInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&tex)))) {
                D3D11_TEXTURE2D_DESC d{};
                tex->GetDesc(&d);
                const int w = std::min<int>(content.Width, (int)d.Width), h = std::min<int>(content.Height, (int)d.Height);
                if (w > 0 && h > 0 && out.ensure(gpu.device(), w, h)) {
                    D3D11_BOX box{0, 0, 0, (UINT)w, (UINT)h, 1};
                    gpu.context()->CopySubresourceRegion(out.tex.Get(), 0, 0, 0, 0, tex, 0, &box);
                    got = true;
                }
            }
            if (tex) tex->Release();
            if (access) access->Release();
            surface->Release();
        }
        closeFrame(frame);
        // The window was resized: the pool follows, so the next frames are whole.
        if (content.Width > 0 && content.Height > 0 && (content.Width != size_.Width || content.Height != size_.Height)) {
            size_ = content;
            pool_->Recreate(device_, wgc::kPixelFormatBGRA8, 2, size_);
        }
        return got;
    }
    void close() {
        auto closeIt = [](IInspectable* p) {
            if (!p) return;
            wgc::IClosable* c = nullptr;
            if (SUCCEEDED(p->QueryInterface(__uuidof(wgc::IClosable), reinterpret_cast<void**>(&c)))) {
                c->Close();
                c->Release();
            }
        };
        closeIt(session_);
        closeIt(pool_);
        if (session_) session_->Release();
        if (pool_) pool_->Release();
        if (item_) item_->Release();
        if (device_) device_->Release();
        session_ = nullptr;
        pool_ = nullptr;
        item_ = nullptr;
        device_ = nullptr;
    }
    bool isOpen() const { return pool_ != nullptr; }

private:
    static void closeFrame(wgc::IDirect3D11CaptureFrame* f) {
        wgc::IClosable* c = nullptr;
        if (SUCCEEDED(f->QueryInterface(__uuidof(wgc::IClosable), reinterpret_cast<void**>(&c)))) {
            c->Close();
            c->Release();
        }
        f->Release();
    }
    wgc::IGraphicsCaptureItem* item_ = nullptr;
    IInspectable* device_ = nullptr;
    wgc::IDirect3D11CaptureFramePool* pool_ = nullptr;
    wgc::IGraphicsCaptureSession* session_ = nullptr;
    wgc::SizeInt32 size_{};
};

}  // namespace ncap::video
