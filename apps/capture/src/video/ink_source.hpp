// NorthRay Capture: drawing on the stream (0.30), as the top layer of the program. The window owns
// the strokes (core/ink) and hands this source a copy whenever they change; the video thread draws
// them into a canvas-sized picture only when they've changed, or while one fades.
#pragma once

#include "video/sources.hpp"

#include "ncap/ink.hpp"

#include <mutex>
#include <vector>

namespace ncap::video {

class InkSource : public VideoSource {
public:
    bool hasAlpha() const override { return true; }
    // UI thread.
    void setBoard(const ink::Board& b, int canvasW, int canvasH);
    // Video thread.
    void update(Gpu& gpu) override;

private:
    std::mutex m_;
    ink::Board board_;
    int cw_ = 1920, ch_ = 1080;
    std::uint64_t serial_ = 0, drawnSerial_ = ~0ULL;
    bool wasFading_ = false;
    std::vector<std::uint8_t> pixels_;
};

}  // namespace ncap::video
