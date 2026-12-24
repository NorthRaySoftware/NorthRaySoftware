#include "video/ink_source.hpp"

#include <algorithm>

namespace ncap::video {

namespace {
double nowSeconds() { return (double)GetTickCount64() / 1000.0; }
}  // namespace

void InkSource::setBoard(const ink::Board& b, int canvasW, int canvasH) {
    std::lock_guard<std::mutex> l(m_);
    board_ = b;
    cw_ = std::clamp(canvasW, 16, 8192);
    ch_ = std::clamp(canvasH, 16, 8192);
    ++serial_;
}

void InkSource::update(Gpu& gpu) {
    ink::Board b;
    int w = 0, h = 0;
    {
        std::lock_guard<std::mutex> l(m_);
        const double now = nowSeconds();
        const bool fading = board_.fading(now);
        // Redrawn when the strokes changed, on every frame while one fades, and once more after.
        if (serial_ == drawnSerial_ && !fading && !wasFading_ && hasPicture_) return;
        wasFading_ = fading;
        drawnSerial_ = serial_;
        b = board_;
        w = cw_;
        h = ch_;
    }
    ink::render(b, nowSeconds(), w, h, pixels_);
    if (!out_.ensure(gpu.device(), w, h)) return;
    gpu.context()->UpdateSubresource(out_.tex.Get(), 0, nullptr, pixels_.data(), (UINT)w * 4, 0);
    w_ = w;
    h_ = h;
    hasPicture_ = true;
    setStatus(L"Drawing on the stream");
}

}  // namespace ncap::video
