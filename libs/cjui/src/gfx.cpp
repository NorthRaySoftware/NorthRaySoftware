#include "cjui/gfx.hpp"

#include <vector>
#include <dwrite_3.h>

// The app's own symbol fonts as DirectWrite fallback (0.186), for every Gfx of the program (its windows, menus, boxes).
static IDWriteFontFallback* fallback_ = nullptr;

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cjui {

template <class T> static void release(T*& p) { if (p) { p->Release(); p = nullptr; } }

Color hexColor(const std::string& hex, Color fallback) {
    unsigned v = 0;
    if (hex.size() != 7 || hex[0] != '#' || std::sscanf(hex.c_str() + 1, "%x", &v) != 1) return fallback;
    return {((v >> 16) & 0xFF) / 255.0f, ((v >> 8) & 0xFF) / 255.0f, (v & 0xFF) / 255.0f, 1.0f};
}

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

bool Gfx::init(HWND hwnd) {
    hwnd_ = hwnd;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&dw_))))
        return false;
    return true;
}

void Gfx::setExtraFonts(const std::vector<std::wstring>& files, const std::vector<std::pair<std::uint32_t, std::uint32_t>>& ranges) {
    if (!dw_) return;
    dropLayouts();
    if (fallback_) { fallback_->Release(); fallback_ = nullptr; }
    if (files.empty() || ranges.empty()) return;
    IDWriteFactory5* f5 = nullptr;
    if (FAILED(dw_->QueryInterface(__uuidof(IDWriteFactory5), reinterpret_cast<void**>(&f5))) || !f5) return;   // Windows 10 1703 on
    IDWriteFontSetBuilder1* builder = nullptr;
    IDWriteFontSet* set = nullptr;
    IDWriteFontCollection1* coll = nullptr;
    IDWriteFontFallbackBuilder* fb = nullptr;
    IDWriteFontFallback* system = nullptr;
    std::vector<std::wstring> families;
    if (SUCCEEDED(f5->CreateFontSetBuilder(&builder))) {
        for (const auto& f : files) {
            IDWriteFontFile* ff = nullptr;
            if (SUCCEEDED(f5->CreateFontFileReference(f.c_str(), nullptr, &ff)) && ff) { builder->AddFontFile(ff); ff->Release(); }
        }
        if (SUCCEEDED(builder->CreateFontSet(&set)) && set && SUCCEEDED(f5->CreateFontCollectionFromFontSet(set, &coll)) && coll) {
            for (UINT32 i = 0; i < coll->GetFontFamilyCount(); ++i) {
                IDWriteFontFamily1* fam = nullptr;
                IDWriteLocalizedStrings* names = nullptr;
                if (SUCCEEDED(coll->GetFontFamily(i, &fam)) && fam && SUCCEEDED(fam->GetFamilyNames(&names)) && names) {
                    UINT32 len = 0;
                    if (SUCCEEDED(names->GetStringLength(0, &len))) {
                        std::wstring n(len + 1, L'\0');
                        if (SUCCEEDED(names->GetString(0, n.data(), len + 1))) { n.resize(len); families.push_back(n); }
                    }
                }
                if (names) names->Release();
                if (fam) fam->Release();
            }
        }
    }
    if (coll && !families.empty() && SUCCEEDED(f5->CreateFontFallbackBuilder(&fb)) && fb) {
        std::vector<DWRITE_UNICODE_RANGE> rs;
        for (const auto& [a, b] : ranges) rs.push_back({a, b});
        std::vector<const wchar_t*> names;
        for (const auto& n : families) names.push_back(n.c_str());
        fb->AddMapping(rs.data(), (UINT32)rs.size(), names.data(), (UINT32)names.size(), coll, nullptr, nullptr, 1.0f);
        if (SUCCEEDED(f5->GetSystemFontFallback(&system)) && system) fb->AddMappings(system);
        IDWriteFontFallback* out = nullptr;
        if (SUCCEEDED(fb->CreateFontFallback(&out)) && out) fallback_ = out;
    }
    if (system) system->Release();
    if (fb) fb->Release();
    if (coll) coll->Release();
    if (set) set->Release();
    if (builder) builder->Release();
    f5->Release();
}

void Gfx::dropLayouts() {
    for (auto& [k, v] : layouts_) release(v.tl);
    layouts_.clear();
}

void Gfx::shutdown() {
    discardTarget();
    dropLayouts();
    for (auto& [k, f] : formats_) release(f);
    formats_.clear();
    for (auto& [k, f] : sized_) release(f);
    sized_.clear();
    release(ellipsis_);
    release(wic_);
    release(dw_);
    release(d2d_);
}

void Gfx::setDpi(float dpi) {
    dpi_ = dpi > 1 ? dpi : 96;
    if (rt_) rt_->SetDpi(dpi_, dpi_);
}

bool Gfx::createTarget() {
    if (rt_) return true;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties();
    props.dpiX = props.dpiY = dpi_;
    HRESULT hr = d2d_->CreateHwndRenderTarget(
        props, D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(rc.right - rc.left, rc.bottom - rc.top)), &rt_);
    if (FAILED(hr)) return false;
    rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    rt_->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &brush_);
    return true;
}

void Gfx::discardTarget() {
    for (auto& [p, img] : images_) { release(img.bitmap); release(img.small); }
    images_.clear();  // bitmaps belong to the render target
    release(brush_);
    release(rt_);
}

void Gfx::resize(UINT w, UINT h) {
    if (rt_) rt_->Resize(D2D1::SizeU(w, h));
}

bool Gfx::begin() {
    if (!createTarget()) return false;
    lastText_.swap(text_);
    text_.clear();
    rt_->BeginDraw();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    clips_.clear();
    zoom_ = 1;
    zoomed_ = false;
    {
        const D2D1_SIZE_F sz = rt_->GetSize();
        view_ = {0, 0, sz.width, sz.height};
    }
    // Layouts not used in the last few frames go (checked every 16 frames), and the cache never grows without bound.
    ++frame_;
    if ((frame_ & 15) == 0 || layouts_.size() > 12000)
        for (auto it = layouts_.begin(); it != layouts_.end();)
            if (it->second.used + 4 < frame_ || layouts_.size() > 12000) { release(it->second.tl); it = layouts_.erase(it); }
            else ++it;
    return true;
}

void Gfx::end() {
    if (rt_->EndDraw() == (HRESULT)D2DERR_RECREATE_TARGET) discardTarget();
}

// ------------------------------------------------------------------ images

Gfx::CachedImage* Gfx::loadImage(const std::wstring& path, unsigned cap) {
    const std::wstring key = cap == 1600 ? path : path + L"\x1#" + std::to_wstring(cap);
    auto it = images_.find(key);
    if (it != images_.end()) return it->second.failed ? nullptr : &it->second;
    CachedImage& img = images_[key];
    img.failed = true;
    if (!rt_ || path.empty()) return nullptr;
    if (!wic_ && FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic_))))
        return nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* conv = nullptr;
    bool ok = SUCCEEDED(wic_->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
              SUCCEEDED(dec->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&img.w, &img.h)) && img.w && img.h;
    IWICBitmapSource* src = frame;
    if (ok) {
        // Screen use only: keep at most ~1600 px on the long side to save memory.
        const unsigned longest = std::max(img.w, img.h);
        if (longest > cap && SUCCEEDED(wic_->CreateBitmapScaler(&scaler))) {
            const double k = (double)cap / longest;
            if (SUCCEEDED(scaler->Initialize(frame, (UINT)std::max(1.0, img.w * k), (UINT)std::max(1.0, img.h * k),
                                             WICBitmapInterpolationModeFant)))
                src = scaler;
        }
        ok = SUCCEEDED(wic_->CreateFormatConverter(&conv)) &&
             SUCCEEDED(conv->Initialize(src, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                        WICBitmapPaletteTypeMedianCut)) &&
             SUCCEEDED(rt_->CreateBitmapFromWicBitmap(conv, nullptr, &img.bitmap));
    }
    // The small copy (0.87), for pictures much bigger than a portrait.
    if (ok && cap == 1600 && std::max(img.w, img.h) > 288) {
        IWICBitmapScaler* sc = nullptr;
        IWICFormatConverter* cv = nullptr;
        const double k = 192.0 / std::max(img.w, img.h);
        if (SUCCEEDED(wic_->CreateBitmapScaler(&sc)) &&
            SUCCEEDED(sc->Initialize(frame, (UINT)std::max(1.0, img.w * k), (UINT)std::max(1.0, img.h * k), WICBitmapInterpolationModeFant)) &&
            SUCCEEDED(wic_->CreateFormatConverter(&cv)) &&
            SUCCEEDED(cv->Initialize(sc, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut)))
            rt_->CreateBitmapFromWicBitmap(cv, nullptr, &img.small);
        release(cv);
        release(sc);
    }
    release(conv);
    release(scaler);
    release(frame);
    release(dec);
    if (!ok) { release(img.bitmap); release(img.small); return nullptr; }
    img.failed = false;
    return &img;
}

ID2D1Bitmap* Gfx::bitmapFor(CachedImage& img, const Rect& dst) {
    if (img.small) {
        const D2D1_SIZE_F ss = img.small->GetSize();
        // Shown no bigger than the small copy holds (in pixels), it's as sharp and much cheaper.
        if (std::max(dst.w, dst.h) * dpiScale() * zoom_ <= std::max(ss.width, ss.height) * 1.05f) return img.small;
    }
    return img.bitmap;
}

bool Gfx::drawImageRounded(const std::wstring& path, const Rect& dst, float radius, float opacity) {
    CachedImage* img = loadImage(path);
    if (!img || !img->bitmap || dst.w <= 0 || dst.h <= 0 || !rt_) return false;
    ID2D1Bitmap* bm = bitmapFor(*img, dst);
    const D2D1_SIZE_F bs = bm->GetSize();
    // Cover: the centre of the picture, cropped to the shape's proportions.
    float sx = 0, sy = 0, sw = bs.width, sh = bs.height;
    const float ia = bs.width / bs.height, da = dst.w / dst.h;
    if (ia > da) { sw = bs.height * da; sx = (bs.width - sw) / 2; }
    else { sh = bs.width / da; sy = (bs.height - sh) / 4; }   // a portrait: nearer the top, where faces are
    ID2D1BitmapBrush* br = nullptr;
    if (FAILED(rt_->CreateBitmapBrush(bm, &br)) || !br) return false;
    br->SetInterpolationMode(D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    br->SetOpacity(opacity);
    br->SetTransform(D2D1::Matrix3x2F::Translation(-sx, -sy) * D2D1::Matrix3x2F::Scale(dst.w / sw, dst.h / sh) *
                     D2D1::Matrix3x2F::Translation(dst.x, dst.y));
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(dst.x, dst.y, dst.right(), dst.bottom()), radius, radius), br);
    br->Release();
    return true;
}

bool Gfx::drawImage(const std::wstring& path, const Rect& dst, bool cover, float opacity) {
    CachedImage* img = loadImage(path);
    if (!img || !img->bitmap || dst.w <= 0 || dst.h <= 0) return false;
    ID2D1Bitmap* bm = bitmapFor(*img, dst);
    const D2D1_SIZE_F bs = bm->GetSize();
    D2D1_RECT_F srcR = D2D1::RectF(0, 0, bs.width, bs.height);
    D2D1_RECT_F dstR = D2D1::RectF(dst.x, dst.y, dst.right(), dst.bottom());
    const float ia = bs.width / bs.height, da = dst.w / dst.h;
    if (cover) {
        if (ia > da) { const float w = bs.height * da; srcR.left = (bs.width - w) / 2; srcR.right = srcR.left + w; }
        else { const float h = bs.width / da; srcR.top = (bs.height - h) / 2; srcR.bottom = srcR.top + h; }
    } else {
        if (ia > da) { const float h = dst.w / ia; dstR.top = dst.y + (dst.h - h) / 2; dstR.bottom = dstR.top + h; }
        else { const float w = dst.h * ia; dstR.left = dst.x + (dst.w - w) / 2; dstR.right = dstR.left + w; }
    }
    rt_->DrawBitmap(bm, dstR, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, srcR);
    return true;
}

bool Gfx::drawImageSharp(const std::wstring& path, const Rect& dst, const Rect& visible, float opacity) {
    if (dst.w <= 0 || dst.h <= 0 || !rt_) return false;
    // Zoomed in past what the ordinary copy (1600 px) holds, the picture is read again at up to 8192 px and only the part on
    // screen is drawn from it, so a map stays sharp at any zoom. Zoomed out the ordinary copy is as sharp and cheaper.
    const bool big = std::max(dst.w, dst.h) * dpiScale() * zoom_ > 1600.0f;
    CachedImage* img = loadImage(path, big ? 8192u : 1600u);
    if (!img || !img->bitmap) return false;
    ID2D1Bitmap* bm = big ? img->bitmap : bitmapFor(*img, dst);
    const D2D1_SIZE_F bs = bm->GetSize();
    const float x0 = std::max(dst.x, visible.x), y0 = std::max(dst.y, visible.y);
    const float x1 = std::min(dst.right(), visible.right()), y1 = std::min(dst.bottom(), visible.bottom());
    if (x1 <= x0 || y1 <= y0) return true;   // none of it on screen
    const D2D1_RECT_F srcR = D2D1::RectF((x0 - dst.x) / dst.w * bs.width, (y0 - dst.y) / dst.h * bs.height,
                                         (x1 - dst.x) / dst.w * bs.width, (y1 - dst.y) / dst.h * bs.height);
    rt_->DrawBitmap(bm, D2D1::RectF(x0, y0, x1, y1), opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, srcR);
    return true;
}

std::pair<unsigned, unsigned> Gfx::imageSize(const std::wstring& path) {
    CachedImage* img = loadImage(path);
    return img ? std::pair<unsigned, unsigned>{img->w, img->h} : std::pair<unsigned, unsigned>{0, 0};
}

bool Gfx::drawPixels(const std::wstring& key, int w, int h, const std::uint8_t* rgba, const Rect& dst, bool useAlpha, float opacity) {
    if (!rt_) return false;
    auto it = images_.find(key);
    if (it == images_.end() || !it->second.bitmap) {
        if (w <= 0 || h <= 0 || !rgba) return false;
        std::vector<std::uint8_t> bgra((size_t)w * h * 4);
        for (size_t i = 0, n = (size_t)w * h; i < n; ++i) {
            const unsigned a = useAlpha ? rgba[i * 4 + 3] : 255;   // Direct2D wants premultiplied alpha
            bgra[i * 4] = (std::uint8_t)(rgba[i * 4 + 2] * a / 255);
            bgra[i * 4 + 1] = (std::uint8_t)(rgba[i * 4 + 1] * a / 255);
            bgra[i * 4 + 2] = (std::uint8_t)(rgba[i * 4] * a / 255);
            bgra[i * 4 + 3] = (std::uint8_t)a;
        }
        CachedImage img;
        const D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (FAILED(rt_->CreateBitmap(D2D1::SizeU(w, h), bgra.data(), (UINT32)w * 4, props, &img.bitmap))) return false;
        img.w = (unsigned)w;
        img.h = (unsigned)h;
        img.failed = false;
        if (it != images_.end()) release(it->second.bitmap);
        images_[key] = img;
        it = images_.find(key);
    }
    rt_->DrawBitmap(it->second.bitmap, D2D1::RectF(dst.x, dst.y, dst.right(), dst.bottom()), std::clamp(opacity, 0.0f, 1.0f), D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    return true;
}

bool Gfx::updatePixels(const std::wstring& key, int x, int y, int w, int h, const std::uint8_t* rgba, int stride, bool useAlpha) {
    auto it = images_.find(key);
    if (it == images_.end() || !it->second.bitmap || w <= 0 || h <= 0 || !rgba) return false;
    const int bw = (int)it->second.w, bh = (int)it->second.h;
    const int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(bw, x + w), y1 = std::min(bh, y + h);
    if (x1 <= x0 || y1 <= y0) return true;
    std::vector<std::uint8_t> bgra((size_t)(x1 - x0) * (y1 - y0) * 4);
    for (int yy = y0; yy < y1; ++yy)
        for (int xx = x0; xx < x1; ++xx) {
            const std::uint8_t* s = rgba + (size_t)(yy - y) * stride + (size_t)(xx - x) * 4;
            std::uint8_t* d = &bgra[((size_t)(yy - y0) * (x1 - x0) + (xx - x0)) * 4];
            const unsigned a = useAlpha ? s[3] : 255;
            d[0] = (std::uint8_t)(s[2] * a / 255);
            d[1] = (std::uint8_t)(s[1] * a / 255);
            d[2] = (std::uint8_t)(s[0] * a / 255);
            d[3] = (std::uint8_t)a;
        }
    const D2D1_RECT_U r = D2D1::RectU((UINT32)x0, (UINT32)y0, (UINT32)x1, (UINT32)y1);
    return SUCCEEDED(it->second.bitmap->CopyFromMemory(&r, bgra.data(), (UINT32)(x1 - x0) * 4));
}

bool Gfx::drawPixelsPart(const std::wstring& key, const Rect& src, const Rect& dst, bool nearest, float opacity) {
    if (!rt_) return false;
    auto it = images_.find(key);
    if (it == images_.end() || !it->second.bitmap) return false;
    const D2D1_RECT_F s = D2D1::RectF(src.x, src.y, src.right(), src.bottom());
    rt_->DrawBitmap(it->second.bitmap, D2D1::RectF(dst.x, dst.y, dst.right(), dst.bottom()), std::clamp(opacity, 0.0f, 1.0f),
                    nearest ? D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, &s);
    return true;
}

void Gfx::forgetImage(const std::wstring& path) {
    auto it = images_.find(path);
    if (it == images_.end()) return;
    release(it->second.bitmap);
    release(it->second.small);
    images_.erase(it);
}

// Text in colour fonts (emoji: a page's symbol, 0.87) is drawn in its own colours (D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT,
// Windows 8.1 and later; older headers don't name it).
static D2D1_DRAW_TEXT_OPTIONS textOptions(bool clip) {
    return (D2D1_DRAW_TEXT_OPTIONS)((clip ? D2D1_DRAW_TEXT_OPTIONS_CLIP : D2D1_DRAW_TEXT_OPTIONS_NONE) | 0x00000004);
}

ID2D1SolidColorBrush* Gfx::brush(Color c) {
    brush_->SetColor(D2D1::ColorF(c.r, c.g, c.b, c.a));
    return brush_;
}

void Gfx::clear(Color c) { rt_->Clear(D2D1::ColorF(c.r, c.g, c.b, c.a)); }
bool Gfx::culled(const Rect& r) const {
    const Rect& v = clips_.empty() ? view_ : clips_.back();
    return r.x + r.w < v.x - 2 || r.x > v.x + v.w + 2 || r.y + r.h < v.y - 2 || r.y > v.y + v.h + 2;
}

void Gfx::fill(const Rect& r, Color c) {
    if (culled(r)) return;
    rt_->FillRectangle(r.d2d(), brush(c));
}
void Gfx::stroke(const Rect& r, Color c, float w) {
    if (culled(r)) return;
    rt_->DrawRectangle(r.inset(w / 2).d2d(), brush(c), w);
}

void Gfx::fillRounded(const Rect& r, float rad, Color c) {
    if (culled(r)) return;
    rt_->FillRoundedRectangle(D2D1::RoundedRect(r.d2d(), rad, rad), brush(c));
}

// Drawn in bands and rings of solid colour rather than with gradient brushes,
// so it looks the same on every Direct2D (gradient-stop alpha isn't honoured everywhere).
void Gfx::fillGradient(const Rect& r, float rad, Color a, Color b, bool vertical) {
    if (!rt_ || r.w <= 0 || r.h <= 0) return;
    const float len = vertical ? r.h : r.w;
    const int n = std::clamp((int)(len / 3), 2, 96);
    const bool clip = rad > 0;
    if (clip) {
        // Round the corners by clipping to a rounded layer.
        ID2D1RoundedRectangleGeometry* geo = nullptr;
        ID2D1Factory* f = nullptr;
        rt_->GetFactory(&f);
        if (f && SUCCEEDED(f->CreateRoundedRectangleGeometry(D2D1::RoundedRect(r.d2d(), rad, rad), &geo))) {
            ID2D1Layer* layer = nullptr;
            if (SUCCEEDED(rt_->CreateLayer(nullptr, &layer))) {
                rt_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), geo), layer);
                fillGradient(r, 0, a, b, vertical);
                rt_->PopLayer();
                layer->Release();
            }
            geo->Release();
        }
        if (f) f->Release();
        return;
    }
    for (int i = 0; i < n; ++i) {
        const float t0 = (float)i / n, t1 = (float)(i + 1) / n;
        const Color c = a.mix(b, (t0 + t1) / 2);
        const Rect band = vertical ? Rect{r.x, r.y + r.h * t0, r.w, r.h * (t1 - t0) + 0.6f}
                                   : Rect{r.x + r.w * t0, r.y, r.w * (t1 - t0) + 0.6f, r.h};
        rt_->FillRectangle(band.d2d(), brush(c));
    }
}

void Gfx::glow(float cx, float cy, float rx, float ry, Color c) {
    if (!rt_ || rx <= 0 || ry <= 0) return;
    // Rings from the outside in, each adding a little: a soft falloff to clear.
    const int n = 28;
    const float each = 1.0f - std::pow(1.0f - std::clamp(c.a, 0.0f, 1.0f), 1.0f / n);
    for (int i = 0; i < n; ++i) {
        const float k = 1.0f - (float)i / n;
        const float shaped = k * k * (3 - 2 * k);   // smooth at the edge
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rx * (0.15f + 0.85f * shaped), ry * (0.15f + 0.85f * shaped)),
                         brush(c.withAlpha(each)));
    }
}

void Gfx::strokeRounded(const Rect& r, float rad, Color c, float w) {
    if (culled(r)) return;
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(r.inset(w / 2).d2d(), rad, rad), brush(c), w);
}

void Gfx::line(float x1, float y1, float x2, float y2, Color c, float w) {
    rt_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), brush(c), w);
}

void Gfx::circle(float cx, float cy, float r, Color c, bool filled, float w) {
    D2D1_ELLIPSE e = D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r);
    if (filled) rt_->FillEllipse(e, brush(c));
    else rt_->DrawEllipse(e, brush(c), w);
}

void Gfx::arc(float cx, float cy, float r, float a0, float a1, Color c, float w) {
    ID2D1PathGeometry* g = nullptr;
    if (FAILED(d2d_->CreatePathGeometry(&g))) return;
    ID2D1GeometrySink* s = nullptr;
    g->Open(&s);
    // As cubic Béziers of a quarter turn or less (2026-11): the same curve everywhere, and Wine's Direct2D, which
    // doesn't draw AddArc, draws these too.
    s->BeginFigure(D2D1::Point2F(cx + r * std::cos(a0), cy + r * std::sin(a0)), D2D1_FIGURE_BEGIN_HOLLOW);
    const float sweep = a1 - a0;
    const int n = std::max(1, (int)std::ceil(std::fabs(sweep) / 1.5708f));
    const float step = sweep / n, k = 4.0f / 3.0f * std::tan(step / 4);
    for (int i = 0; i < n; ++i) {
        const float t0 = a0 + step * i, t1 = t0 + step;
        const float x0 = cx + r * std::cos(t0), y0 = cy + r * std::sin(t0), x3 = cx + r * std::cos(t1), y3 = cy + r * std::sin(t1);
        s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(x0 - k * r * std::sin(t0), y0 + k * r * std::cos(t0)),
                                         D2D1::Point2F(x3 + k * r * std::sin(t1), y3 - k * r * std::cos(t1)), D2D1::Point2F(x3, y3)));
    }
    s->EndFigure(D2D1_FIGURE_END_OPEN);
    s->Close();
    rt_->DrawGeometry(g, brush(c), w);
    s->Release();
    g->Release();
}

void Gfx::curve(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, Color c, float w) {
    ID2D1PathGeometry* g = nullptr;
    if (FAILED(d2d_->CreatePathGeometry(&g))) return;
    ID2D1GeometrySink* s = nullptr;
    g->Open(&s);
    s->BeginFigure(D2D1::Point2F(x0, y0), D2D1_FIGURE_BEGIN_HOLLOW);
    s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), D2D1::Point2F(x3, y3)));
    s->EndFigure(D2D1_FIGURE_END_OPEN);
    s->Close();
    ID2D1StrokeStyle* style = nullptr;
    d2d_->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND), nullptr, 0, &style);
    rt_->DrawGeometry(g, brush(c), w, style);
    if (style) style->Release();
    s->Release();
    g->Release();
}

void Gfx::path(const std::vector<std::vector<PathPoint>>& contours, Color c, bool fill, float width) {
    ID2D1PathGeometry* g = nullptr;
    if (FAILED(d2d_->CreatePathGeometry(&g))) return;
    ID2D1GeometrySink* s = nullptr;
    if (FAILED(g->Open(&s))) { g->Release(); return; }
    s->SetFillMode(D2D1_FILL_MODE_WINDING);
    auto mid = [](const PathPoint& a, const PathPoint& b) { return PathPoint{(a.x + b.x) / 2, (a.y + b.y) / 2, true}; };
    for (const auto& k : contours) {
        const size_t n = k.size();
        if (n < 2) continue;
        size_t first = n;
        for (size_t i = 0; i < n; ++i) if (k[i].on) { first = i; break; }
        PathPoint start;
        std::vector<PathPoint> seq;
        if (first < n) { start = k[first]; for (size_t j = 1; j < n; ++j) seq.push_back(k[(first + j) % n]); }
        else { start = mid(k[n - 1], k[0]); seq = k; }
        s->BeginFigure(D2D1::Point2F(start.x, start.y), fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
        PathPoint ctrl;
        bool have = false;
        for (const PathPoint& p : seq) {
            if (p.on) {
                if (have) s->AddQuadraticBezier(D2D1::QuadraticBezierSegment(D2D1::Point2F(ctrl.x, ctrl.y), D2D1::Point2F(p.x, p.y)));
                else s->AddLine(D2D1::Point2F(p.x, p.y));
                have = false;
            } else {
                if (have) { const PathPoint m = mid(ctrl, p); s->AddQuadraticBezier(D2D1::QuadraticBezierSegment(D2D1::Point2F(ctrl.x, ctrl.y), D2D1::Point2F(m.x, m.y))); }
                ctrl = p;
                have = true;
            }
        }
        if (have) s->AddQuadraticBezier(D2D1::QuadraticBezierSegment(D2D1::Point2F(ctrl.x, ctrl.y), D2D1::Point2F(start.x, start.y)));
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    s->Close();
    if (fill) rt_->FillGeometry(g, brush(c));
    else rt_->DrawGeometry(g, brush(c), width);
    s->Release();
    g->Release();
}

void Gfx::bookmark(const Rect& r, Color c) {
    ID2D1PathGeometry* g = nullptr;
    if (FAILED(d2d_->CreatePathGeometry(&g))) return;
    ID2D1GeometrySink* s = nullptr;
    g->Open(&s);
    const float notch = r.w * 0.55f;
    s->BeginFigure(D2D1::Point2F(r.x, r.y), D2D1_FIGURE_BEGIN_FILLED);
    s->AddLine(D2D1::Point2F(r.right(), r.y));
    s->AddLine(D2D1::Point2F(r.right(), r.bottom()));
    s->AddLine(D2D1::Point2F(r.x + r.w / 2, r.bottom() - notch));
    s->AddLine(D2D1::Point2F(r.x, r.bottom()));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
    s->Close();
    rt_->FillGeometry(g, brush(c));
    s->Release();
    g->Release();
}

void Gfx::fillTriangle(float x1, float y1, float x2, float y2, float x3, float y3, Color c) {
    ID2D1PathGeometry* g = nullptr;
    if (FAILED(d2d_->CreatePathGeometry(&g))) return;
    ID2D1GeometrySink* s = nullptr;
    g->Open(&s);
    s->BeginFigure(D2D1::Point2F(x1, y1), D2D1_FIGURE_BEGIN_FILLED);
    s->AddLine(D2D1::Point2F(x2, y2));
    s->AddLine(D2D1::Point2F(x3, y3));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
    s->Close();
    rt_->FillGeometry(g, brush(c));
    s->Release();
    g->Release();
}

IDWriteTextFormat* Gfx::format(Font f) {
    auto it = formats_.find(f);
    if (it != formats_.end()) return it->second;

    const wchar_t* ui = L"Segoe UI Variable Text";
    const wchar_t* display = L"Segoe UI Variable Display";
    // Fall back to Segoe UI on Windows 10, which doesn't ship the Variable family.
    auto has = [&](const wchar_t* name) {
        IDWriteFontCollection* sys = nullptr;
        dw_->GetSystemFontCollection(&sys, FALSE);
        UINT32 idx = 0;
        BOOL exists = FALSE;
        if (sys) { sys->FindFamilyName(name, &idx, &exists); sys->Release(); }
        return exists == TRUE;
    };
    static int variable = -1;
    if (variable < 0) variable = has(ui) ? 1 : 0;
    if (!variable) ui = display = L"Segoe UI";

    const wchar_t* family = ui;
    float size = 14;
    DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_REGULAR;
    switch (f) {
        case Font::Body: break;
        case Font::BodyStrong: weight = DWRITE_FONT_WEIGHT_SEMI_BOLD; break;
        case Font::Small: size = 12.5f; break;
        case Font::SmallStrong: size = 12.5f; weight = DWRITE_FONT_WEIGHT_SEMI_BOLD; break;
        case Font::Label: size = 11; weight = DWRITE_FONT_WEIGHT_SEMI_BOLD; break;
        case Font::Heading: size = 17; weight = DWRITE_FONT_WEIGHT_SEMI_BOLD; family = display; break;
        case Font::Title: size = 26; weight = DWRITE_FONT_WEIGHT_SEMI_BOLD; family = display; break;
        case Font::Status: size = 22; weight = DWRITE_FONT_WEIGHT_SEMI_BOLD; family = display; break;
        case Font::Wordmark: size = 19; weight = DWRITE_FONT_WEIGHT_BOLD; family = display; break;
        case Font::WordmarkLight: size = 19; family = display; break;
        case Font::Numeric: size = 13; break;
        case Font::Monogram: size = 30; weight = DWRITE_FONT_WEIGHT_BOLD; family = display; break;
        case Font::Serif: size = 15; weight = DWRITE_FONT_WEIGHT_SEMI_BOLD; break;
        case Font::SerifTitle: size = 28; weight = DWRITE_FONT_WEIGHT_SEMI_BOLD; break;
        case Font::SerifSmall: size = 12.5f; break;
    }
    DWRITE_FONT_STYLE style = DWRITE_FONT_STYLE_NORMAL;
    if (f == Font::Serif || f == Font::SerifTitle || f == Font::SerifSmall) {
        static const wchar_t* serif = has(L"Cambria") ? L"Cambria" : has(L"Georgia") ? L"Georgia" : L"Times New Roman";
        family = serif;
        if (f == Font::SerifSmall) style = DWRITE_FONT_STYLE_ITALIC;
    }
    IDWriteTextFormat* tf = nullptr;
    // A family that isn't installed would draw nothing: fall back to the UI face.
    if (!has(family)) family = ui;
    dw_->CreateTextFormat(family, nullptr, weight, style, DWRITE_FONT_STRETCH_NORMAL, size, L"en-gb", &tf);
    formats_[f] = tf;
    return tf;
}

IDWriteTextFormat* Gfx::sizedFormat(float size, bool strong) {
    size = std::clamp(size, 8.0f, 200.0f);
    const int key = (int)std::lround(size * 10) * (strong ? -1 : 1);
    auto it = sized_.find(key);
    if (it != sized_.end()) return it->second;
    if (sized_.size() > 24) {   // sizes come and go (a size slider): keep only a few
        dropLayouts();   // they may hold these formats' addresses
        for (auto& [k, f] : sized_) release(f);
        sized_.clear();
    }
    IDWriteTextFormat* body = format(Font::Body);   // the UI face chosen there (Variable or plain Segoe UI)
    wchar_t family[100] = L"Segoe UI";
    if (body) body->GetFontFamilyName(family, 100);
    IDWriteTextFormat* tf = nullptr;
    dw_->CreateTextFormat(family, nullptr, strong ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_REGULAR, DWRITE_FONT_STYLE_NORMAL,
                          DWRITE_FONT_STRETCH_NORMAL, size, L"en-gb", &tf);
    sized_[key] = tf;
    return tf;
}

float Gfx::textSized(const std::wstring& s, const Rect& r, float size, bool strong, Color c, TextOpts o) {
    if (s.empty()) return 0;
    IDWriteTextLayout* tl = layoutWith(sizedFormat(size, strong), s, r.w, o.centerVertically ? r.h : 100000.0f, o);
    if (!tl) return 0;
    DWRITE_TEXT_METRICS m{};
    tl->GetMetrics(&m);
    // Laid out (the height is the answer, and the layout's kept) but drawn only when some of it can show (0.88).
    if (!culled({r.x + m.left, r.y + m.top, std::max(m.width, m.widthIncludingTrailingWhitespace), m.height}))
        rt_->DrawTextLayout(D2D1::Point2F(r.x, r.y), tl, brush(c), textOptions(o.ellipsis));
    tl->Release();
    return m.height;
}

float Gfx::measureSized(const std::wstring& s, float w, float size, bool strong) {
    if (s.empty()) return 0;
    IDWriteTextLayout* tl = layoutWith(sizedFormat(size, strong), s, w, 100000.0f, {});
    if (!tl) return 0;
    DWRITE_TEXT_METRICS m{};
    tl->GetMetrics(&m);
    tl->Release();
    return m.height;
}

IDWriteTextLayout* Gfx::layout(const std::wstring& s, float w, float h, Font f, const TextOpts& o) { return layoutWith(format(f), s, w, h, o); }

IDWriteTextLayout* Gfx::layoutWith(IDWriteTextFormat* tf, const std::wstring& s, float w, float h, const TextOpts& o) {
    if (!tf) return nullptr;
    // From the cache when the same words were laid out in the same box (to a quarter of a DIP) lately. The caller
    // releases what it's given, so a cached layout is handed out with a reference of its own.
    LayoutKey key{tf, s, (int)std::lround(std::max(1.0f, w) * 4), (int)std::lround(std::max(1.0f, h) * 4),
                  (o.wrap ? 1 : 0) | ((int)o.align << 1) | (o.centerVertically ? 8 : 0) | (o.strike ? 16 : 0) | (o.ellipsis ? 32 : 0)};
    if (auto it = layouts_.find(key); it != layouts_.end()) {
        it->second.used = frame_;
        it->second.tl->AddRef();
        return it->second.tl;
    }
    IDWriteTextLayout* tl = nullptr;
    if (FAILED(dw_->CreateTextLayout(s.c_str(), (UINT32)s.size(), tf, std::max(1.0f, w), std::max(1.0f, h), &tl)))
        return nullptr;
    tl->SetWordWrapping(o.wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    tl->SetTextAlignment(o.align == Align::Center ? DWRITE_TEXT_ALIGNMENT_CENTER
                         : o.align == Align::Right ? DWRITE_TEXT_ALIGNMENT_TRAILING
                                                   : DWRITE_TEXT_ALIGNMENT_LEADING);
    if (o.centerVertically) tl->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (fallback_) {   // the app's own symbol fonts first (0.186)
        IDWriteTextLayout2* t2 = nullptr;
        if (SUCCEEDED(tl->QueryInterface(__uuidof(IDWriteTextLayout2), reinterpret_cast<void**>(&t2))) && t2) {
            t2->SetFontFallback(fallback_);
            t2->Release();
        }
    }
    if (o.strike) tl->SetStrikethrough(TRUE, {0, (UINT32)s.size()});
    if (o.ellipsis) {
        if (!ellipsis_ || ellipsisOwner_ != tf) {
            release(ellipsis_);
            dw_->CreateEllipsisTrimmingSign(tf, &ellipsis_);
            ellipsisOwner_ = tf;
        }
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        tl->SetTrimming(&trim, ellipsis_);
    }
    if (s.size() <= 4000) {   // long texts (a chapter's worth) aren't kept
        tl->AddRef();
        layouts_[std::move(key)] = {tl, frame_};
    }
    return tl;
}

float Gfx::text(const std::wstring& s, const Rect& r, Font f, Color c, TextOpts o) {
    if (s.empty()) return 0;
    IDWriteTextLayout* tl = layout(s, r.w, o.centerVertically ? r.h : 10000.0f, f, o);
    if (!tl) return 0;
    DWRITE_TEXT_METRICS m{};
    tl->GetMetrics(&m);
    // Laid out (the height is the answer, and the layout's kept) but drawn only when some of it can show (0.88).
    if (!culled({r.x + m.left, r.y + m.top, std::max(m.width, m.widthIncludingTrailingWhitespace), m.height}))
        rt_->DrawTextLayout(D2D1::Point2F(r.x, r.y), tl, brush(c), textOptions(o.ellipsis));
    tl->Release();
    if (text_.size() < 4000) text_.push_back({r.x + m.left, r.y + m.top, std::min(m.width, r.w), m.height});
    return m.height;
}

float Gfx::measureHeight(const std::wstring& s, float w, Font f) {
    if (s.empty()) return 0;
    IDWriteTextLayout* tl = layout(s, w, 10000.0f, f, {});
    if (!tl) return 0;
    DWRITE_TEXT_METRICS m{};
    tl->GetMetrics(&m);
    tl->Release();
    return m.height;
}

float Gfx::measureWidth(const std::wstring& s, Font f) {
    if (s.empty()) return 0;
    TextOpts o;
    o.wrap = false;
    IDWriteTextLayout* tl = layout(s, 10000.0f, 1000.0f, f, o);
    if (!tl) return 0;
    DWRITE_TEXT_METRICS m{};
    tl->GetMetrics(&m);
    tl->Release();
    return m.widthIncludingTrailingWhitespace;
}

void Gfx::pushClip(const Rect& r) {
    rt_->PushAxisAlignedClip(r.d2d(), D2D1_ANTIALIAS_MODE_ALIASED);
    const Rect& v = clips_.empty() ? view_ : clips_.back();
    const float x0 = std::max(v.x, r.x), y0 = std::max(v.y, r.y);
    const float x1 = std::min(v.x + v.w, r.x + r.w), y1 = std::min(v.y + v.h, r.y + r.h);
    clips_.push_back({x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)});
}
void Gfx::popClip() {
    rt_->PopAxisAlignedClip();
    if (!clips_.empty()) clips_.pop_back();
}

void Gfx::beginZoom(const Rect& area, float scale) {
    if (!rt_ || zoomed_) return;
    zoomed_ = true;
    // The window's clip and the area, in window DIPs, become the zoomed space's first clip.
    const Rect& v = clips_.empty() ? view_ : clips_.back();
    const float x0 = std::max(v.x, area.x), y0 = std::max(v.y, area.y);
    const float x1 = std::min(v.x + v.w, area.x + area.w), y1 = std::min(v.y + v.h, area.y + area.h);
    rt_->PushAxisAlignedClip(Rect{x0, y0, std::max(0.0f, x1 - x0), std::max(0.0f, y1 - y0)}.d2d(), D2D1_ANTIALIAS_MODE_ALIASED);
    zoomClips_ = clips_.size();
    zoom_ = scale > 0 ? scale : 1;
    zoomX_ = area.x;
    zoomY_ = area.y;
    rt_->SetTransform(D2D1::Matrix3x2F::Scale(zoom_, zoom_, D2D1::Point2F(zoomX_, zoomY_)));
    clips_.push_back({zoomX_ + (x0 - zoomX_) / zoom_, zoomY_ + (y0 - zoomY_) / zoom_, std::max(0.0f, x1 - x0) / zoom_, std::max(0.0f, y1 - y0) / zoom_});
}

void Gfx::endZoom() {
    if (!rt_ || !zoomed_) return;
    zoomed_ = false;
    while (clips_.size() > zoomClips_ + 1) popClip();   // anything left pushed inside
    if (clips_.size() > zoomClips_) clips_.pop_back();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    rt_->PopAxisAlignedClip();
    zoom_ = 1;
}

}  // namespace cjui
