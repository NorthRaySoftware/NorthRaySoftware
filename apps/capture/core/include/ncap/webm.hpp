// NorthRay Capture: WebM export (0.35), for saving a design's animation as a video that keeps its see-through parts.
//
// Three pieces:
// - `toI420`: straight-alpha BGRA to the YUV 4:2:0 planes VP9 takes (BT.709, studio range), plus an alpha plane.
//   Portable and tested.
// - `mux`: a whole WebM file in memory from VP9 frames, with the alpha as Matroska BlockAdditions (AlphaMode 1),
//   the way Chrome, Firefox, ffmpeg and OBS read see-through WebM. Portable and tested.
// - `Vp9Encoder`: libvpx's VP9 encoder (BSD licence, bundled since 0.35), one stream for the picture and one for the
//   alpha, frame by frame. Only where libvpx was built (NCAP_HAVE_VPX): the Windows app and the native tests.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ncap::webm {

using Bytes = std::vector<std::uint8_t>;

// ---------------------------------------------------------------- colour

struct Planes {
    int width = 0, height = 0;
    Bytes y, u, v;   // y: width × height; u, v: ceil(width/2) × ceil(height/2)
    Bytes a;         // width × height, empty when the picture has no alpha
};

// `bgra` is straight (not premultiplied) alpha, `stride` bytes a row. Chroma is averaged over each 2×2 block weighted
// by alpha, so see-through neighbours don't darken a soft edge. `withAlpha` false leaves `a` empty.
void toI420(const std::uint8_t* bgra, int width, int height, int stride, bool withAlpha, Planes& out);

// True when every pixel is fully opaque (then the file needs no alpha stream).
bool opaque(const std::uint8_t* bgra, int width, int height, int stride);

// ---------------------------------------------------------------- the file

struct Frame {
    std::int64_t timeMs = 0;   // from the start; strictly increasing
    int durationMs = 0;        // how long it shows
    bool key = false;
    Bytes data;                // the VP9 frame
    Bytes alpha;               // the alpha stream's VP9 frame (same key flag), empty without alpha
};

struct Track {
    int width = 0, height = 0;
    double fps = 30;   // the usual frame rate (DefaultDuration); a frame may show longer
    bool alpha = false;
};

// The whole file: EBML header, segment with seek head, info (duration), tracks, clusters (a new one every 5 s or at
// a keyframe after 2 s), and cues for the keyframes. Empty when the input is unusable (no frames, times going
// backwards, an alpha track with a frame missing its alpha, sizes out of range).
Bytes mux(const Track& track, const std::vector<Frame>& frames, const std::string& app);

// ---------------------------------------------------------------- the encoder

struct Settings {
    int width = 0, height = 0;
    double fps = 30;
    bool alpha = true;
    int quality = 20;      // VP9 constant-quality level, 0 (best) to 63; the alpha stream uses a finer one
    int speed = 4;         // libvpx cpu-used, 0 (slowest) to 8
    int keyEveryMs = 2000;
    int threads = 0;       // 0: as many as the processor has, up to 8
};

class Vp9Encoder {
public:
    Vp9Encoder();
    ~Vp9Encoder();
    Vp9Encoder(const Vp9Encoder&) = delete;
    Vp9Encoder& operator=(const Vp9Encoder&) = delete;

    static bool available();   // built with libvpx
    bool begin(const Settings& s, std::string& error);
    // One picture (straight-alpha BGRA, the size given to begin), shown for `durationMs`.
    bool add(const std::uint8_t* bgra, int stride, int durationMs, std::string& error);
    // The finished WebM file.
    bool finish(Bytes& file, const std::string& app, std::string& error);
    int frames() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

}  // namespace ncap::webm
