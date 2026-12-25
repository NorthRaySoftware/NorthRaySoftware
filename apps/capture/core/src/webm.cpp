// NorthRay Capture: WebM export (see webm.hpp).
#include "ncap/webm.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <thread>

#ifdef NCAP_HAVE_VPX
#include <vpx/vp8cx.h>
#include <vpx/vpx_encoder.h>
#endif

namespace ncap::webm {

// ---------------------------------------------------------------- colour

namespace {

// BT.709, studio range, in 16.16 fixed point (Kr 0.2126, Kb 0.0722).
inline std::uint8_t lumaOf(int r, int g, int b) {
    const int y = (11966 * r + 40254 * g + 4064 * b + 32768) >> 16;   // 219/255 × (Kr, Kg, Kb) × 65536
    return (std::uint8_t)(16 + y);
}
inline std::uint8_t clamp8(int v) { return (std::uint8_t)std::clamp(v, 0, 255); }

}  // namespace

void toI420(const std::uint8_t* bgra, int w, int h, int stride, bool withAlpha, Planes& out) {
    out.width = w;
    out.height = h;
    const int cw = (w + 1) / 2, ch = (h + 1) / 2;
    out.y.assign((std::size_t)w * h, 16);
    out.u.assign((std::size_t)cw * ch, 128);
    out.v.assign((std::size_t)cw * ch, 128);
    if (withAlpha) out.a.assign((std::size_t)w * h, 0);
    else out.a.clear();
    if (w <= 0 || h <= 0 || !bgra) return;
    for (int y = 0; y < h; y++) {
        const std::uint8_t* p = bgra + (std::size_t)y * stride;
        std::uint8_t* yr = out.y.data() + (std::size_t)y * w;
        for (int x = 0; x < w; x++, p += 4) yr[x] = lumaOf(p[2], p[1], p[0]);
        if (withAlpha) {
            p = bgra + (std::size_t)y * stride;
            std::uint8_t* ar = out.a.data() + (std::size_t)y * w;
            for (int x = 0; x < w; x++) ar[x] = p[x * 4 + 3];
        }
    }
    // Chroma: each 2×2 block's colour, weighted by alpha (a block that's wholly see-through: a plain average).
    for (int cy = 0; cy < ch; cy++)
        for (int cx = 0; cx < cw; cx++) {
            std::int64_t r = 0, g = 0, b = 0, wsum = 0;
            int pr = 0, pg = 0, pb = 0, n = 0;
            for (int dy = 0; dy < 2; dy++)
                for (int dx = 0; dx < 2; dx++) {
                    const int x = cx * 2 + dx, y = cy * 2 + dy;
                    if (x >= w || y >= h) continue;
                    const std::uint8_t* p = bgra + (std::size_t)y * stride + (std::size_t)x * 4;
                    const int a = withAlpha ? p[3] : 255;
                    r += (std::int64_t)p[2] * a, g += (std::int64_t)p[1] * a, b += (std::int64_t)p[0] * a, wsum += a;
                    pr += p[2], pg += p[1], pb += p[0], n++;
                }
            double R, G, B;
            if (wsum > 0) R = (double)r / wsum, G = (double)g / wsum, B = (double)b / wsum;
            else R = (double)pr / n, G = (double)pg / n, B = (double)pb / n;
            // Cb = (B - Y') / 1.8556, Cr = (R - Y') / 1.5748, scaled by 224/255 around 128.
            const double Y = 0.2126 * R + 0.7152 * G + 0.0722 * B;
            const std::size_t i = (std::size_t)cy * cw + cx;
            out.u[i] = clamp8((int)std::lround(128 + (B - Y) / 1.8556 * 224.0 / 255.0));
            out.v[i] = clamp8((int)std::lround(128 + (R - Y) / 1.5748 * 224.0 / 255.0));
        }
}

bool opaque(const std::uint8_t* bgra, int w, int h, int stride) {
    for (int y = 0; y < h; y++) {
        const std::uint8_t* p = bgra + (std::size_t)y * stride + 3;
        for (int x = 0; x < w; x++, p += 4)
            if (*p != 255) return false;
    }
    return true;
}

// ---------------------------------------------------------------- EBML

namespace {

void putId(Bytes& b, std::uint32_t id) {
    int n = id >= 0x1000000 ? 4 : id >= 0x10000 ? 3 : id >= 0x100 ? 2 : 1;
    for (int i = n - 1; i >= 0; i--) b.push_back((std::uint8_t)(id >> (8 * i)));
}

void putSize(Bytes& b, std::uint64_t v) {
    int n = 1;
    while (n < 8 && v >= (1ull << (7 * n)) - 1) n++;
    for (int i = n - 1; i >= 0; i--) {
        std::uint8_t byte = (std::uint8_t)(v >> (8 * i));
        if (i == n - 1) byte |= (std::uint8_t)(0x80 >> (n - 1));
        b.push_back(byte);
    }
}

void element(Bytes& b, std::uint32_t id, const Bytes& body) {
    putId(b, id);
    putSize(b, body.size());
    b.insert(b.end(), body.begin(), body.end());
}

void uintEl(Bytes& b, std::uint32_t id, std::uint64_t v, int fixed = 0) {
    int n = 1;
    while (n < 8 && (v >> (8 * n))) n++;
    if (fixed) n = fixed;
    putId(b, id);
    putSize(b, (std::uint64_t)n);
    for (int i = n - 1; i >= 0; i--) b.push_back((std::uint8_t)(v >> (8 * i)));
}

void intEl(Bytes& b, std::uint32_t id, std::int64_t v) {
    int n = 1;
    while (n < 8 && (v < -(1ll << (8 * n - 1)) || v >= (1ll << (8 * n - 1)))) n++;
    putId(b, id);
    putSize(b, (std::uint64_t)n);
    for (int i = n - 1; i >= 0; i--) b.push_back((std::uint8_t)((std::uint64_t)v >> (8 * i)));
}

void floatEl(Bytes& b, std::uint32_t id, double v) {
    std::uint64_t bits;
    std::memcpy(&bits, &v, 8);
    putId(b, id);
    putSize(b, 8);
    for (int i = 7; i >= 0; i--) b.push_back((std::uint8_t)(bits >> (8 * i)));
}

void stringEl(Bytes& b, std::uint32_t id, const std::string& s) {
    putId(b, id);
    putSize(b, s.size());
    b.insert(b.end(), s.begin(), s.end());
}

void append(Bytes& b, const Bytes& more) { b.insert(b.end(), more.begin(), more.end()); }

// Matroska element IDs used here.
enum : std::uint32_t {
    kEBML = 0x1A45DFA3, kEBMLVersion = 0x4286, kEBMLReadVersion = 0x42F7, kEBMLMaxIDLength = 0x42F2, kEBMLMaxSizeLength = 0x42F3,
    kDocType = 0x4282, kDocTypeVersion = 0x4287, kDocTypeReadVersion = 0x4285,
    kSegment = 0x18538067, kSeekHead = 0x114D9B74, kSeek = 0x4DBB, kSeekID = 0x53AB, kSeekPosition = 0x53AC,
    kInfo = 0x1549A966, kTimestampScale = 0x2AD7B1, kDuration = 0x4489, kMuxingApp = 0x4D80, kWritingApp = 0x5741,
    kTracks = 0x1654AE6B, kTrackEntry = 0xAE, kTrackNumber = 0xD7, kTrackUID = 0x73C5, kTrackType = 0x83, kFlagLacing = 0x9C,
    kCodecID = 0x86, kDefaultDuration = 0x23E383, kMaxBlockAdditionID = 0x55EE, kVideo = 0xE0, kPixelWidth = 0xB0,
    kPixelHeight = 0xBA, kAlphaMode = 0x53C0,
    kCluster = 0x1F43B675, kTimestamp = 0xE7, kSimpleBlock = 0xA3, kBlockGroup = 0xA0, kBlock = 0xA1, kBlockDuration = 0x9B,
    kReferenceBlock = 0xFB, kBlockAdditions = 0x75A1, kBlockMore = 0xA6, kBlockAddID = 0xEE, kBlockAdditional = 0xA5,
    kCues = 0x1C53BB6B, kCuePoint = 0xBB, kCueTime = 0xB3, kCueTrackPositions = 0xB7, kCueTrack = 0xF7, kCueClusterPosition = 0xF1,
};

// Track 1, the time relative to the cluster, flags, then the frame.
Bytes blockBody(int rel, std::uint8_t flags, const Bytes& data) {
    Bytes b;
    b.push_back(0x81);
    b.push_back((std::uint8_t)((rel >> 8) & 0xFF));
    b.push_back((std::uint8_t)(rel & 0xFF));
    b.push_back(flags);
    append(b, data);
    return b;
}

}  // namespace

Bytes mux(const Track& t, const std::vector<Frame>& frames, const std::string& app) {
    if (frames.empty() || t.width <= 0 || t.height <= 0 || t.width > 16384 || t.height > 16384 || !(t.fps > 0)) return {};
    for (std::size_t i = 0; i < frames.size(); i++) {
        const Frame& f = frames[i];
        if (f.data.empty() || f.durationMs <= 0 || f.timeMs < 0) return {};
        if (i && f.timeMs <= frames[i - 1].timeMs) return {};
        if (t.alpha && f.alpha.empty()) return {};
    }
    if (!frames[0].key) return {};

    Bytes head;
    {
        Bytes e;
        uintEl(e, kEBMLVersion, 1);
        uintEl(e, kEBMLReadVersion, 1);
        uintEl(e, kEBMLMaxIDLength, 4);
        uintEl(e, kEBMLMaxSizeLength, 8);
        stringEl(e, kDocType, "webm");
        uintEl(e, kDocTypeVersion, 4);
        uintEl(e, kDocTypeReadVersion, 2);
        element(head, kEBML, e);
    }
    const std::int64_t endMs = frames.back().timeMs + frames.back().durationMs;
    Bytes info;
    {
        Bytes e;
        uintEl(e, kTimestampScale, 1000000);   // times in milliseconds
        floatEl(e, kDuration, (double)endMs);
        stringEl(e, kMuxingApp, app);
        stringEl(e, kWritingApp, app);
        element(info, kInfo, e);
    }
    Bytes tracks;
    {
        Bytes video, entry, all;
        uintEl(video, kPixelWidth, (std::uint64_t)t.width);
        uintEl(video, kPixelHeight, (std::uint64_t)t.height);
        if (t.alpha) uintEl(video, kAlphaMode, 1);
        uintEl(entry, kTrackNumber, 1);
        uintEl(entry, kTrackUID, 0x4E52574D);   // "NRWM": the file has one track, so any fixed number will do
        uintEl(entry, kTrackType, 1);
        uintEl(entry, kFlagLacing, 0);
        stringEl(entry, kCodecID, "V_VP9");
        uintEl(entry, kDefaultDuration, (std::uint64_t)std::llround(1e9 / t.fps));
        if (t.alpha) uintEl(entry, kMaxBlockAdditionID, 1);
        element(entry, kVideo, video);
        element(all, kTrackEntry, entry);
        element(tracks, kTracks, all);
    }

    // Clusters, with where each starts (relative to the clusters' start, made absolute below) for the cues.
    struct Cue { std::int64_t timeMs; std::size_t clusterOffset; };
    std::vector<Cue> cues;
    Bytes clusters;
    std::size_t i = 0;
    while (i < frames.size()) {
        const std::int64_t base = frames[i].timeMs;
        const std::size_t clusterAt = clusters.size();
        Bytes body;
        uintEl(body, kTimestamp, (std::uint64_t)base);
        bool first = true;
        for (; i < frames.size(); i++) {
            const Frame& f = frames[i];
            const std::int64_t rel = f.timeMs - base;
            if (!first && (rel > 30000 || rel >= 5000 || (f.key && rel >= 2000))) break;
            if (f.key) cues.push_back({f.timeMs, clusterAt});
            const bool last = i + 1 == frames.size();
            const bool longer = last || frames[i + 1].timeMs - f.timeMs != f.durationMs;
            if (!t.alpha && !longer) {
                element(body, kSimpleBlock, blockBody((int)rel, f.key ? 0x80 : 0x00, f.data));
            } else {
                // A BlockGroup: for the alpha (BlockAdditions, ID 1) and for the last frame's own duration.
                Bytes g;
                element(g, kBlock, blockBody((int)rel, 0x00, f.data));
                if (longer) uintEl(g, kBlockDuration, (std::uint64_t)f.durationMs);
                if (!f.key) intEl(g, kReferenceBlock, frames[i - 1].timeMs - f.timeMs);
                if (t.alpha) {
                    Bytes more, adds;
                    uintEl(more, kBlockAddID, 1);
                    element(more, kBlockAdditional, f.alpha);
                    element(adds, kBlockMore, more);
                    element(g, kBlockAdditions, adds);
                }
                element(body, kBlockGroup, g);
            }
            first = false;
        }
        element(clusters, kCluster, body);
    }

    // The seek head points at info, tracks and cues; its positions are fixed at 8 bytes so its size is known first.
    auto seekHead = [&](std::uint64_t infoAt, std::uint64_t tracksAt, std::uint64_t cuesAt) {
        Bytes all, out;
        const std::pair<std::uint32_t, std::uint64_t> items[] = {{kInfo, infoAt}, {kTracks, tracksAt}, {kCues, cuesAt}};
        for (auto& [id, at] : items) {
            Bytes s, idBytes;
            putId(idBytes, id);
            element(s, kSeekID, idBytes);
            uintEl(s, kSeekPosition, at, 8);
            element(all, kSeek, s);
        }
        element(out, kSeekHead, all);
        return out;
    };
    const std::size_t seekSize = seekHead(0, 0, 0).size();
    const std::uint64_t infoAt = seekSize, tracksAt = infoAt + info.size(), clustersAt = tracksAt + tracks.size();
    const std::uint64_t cuesAt = clustersAt + clusters.size();
    Bytes cueBytes;
    {
        Bytes all;
        for (auto& c : cues) {
            Bytes pos, point;
            uintEl(pos, kCueTrack, 1);
            uintEl(pos, kCueClusterPosition, clustersAt + c.clusterOffset);
            uintEl(point, kCueTime, (std::uint64_t)c.timeMs);
            element(point, kCueTrackPositions, pos);
            element(all, kCuePoint, point);
        }
        element(cueBytes, kCues, all);
    }
    Bytes segment = seekHead(infoAt, tracksAt, cuesAt);
    append(segment, info);
    append(segment, tracks);
    append(segment, clusters);
    append(segment, cueBytes);

    Bytes file = head;
    putId(file, kSegment);
    putSize(file, segment.size());
    append(file, segment);
    return file;
}

// ---------------------------------------------------------------- the encoder

#ifdef NCAP_HAVE_VPX

struct Vp9Encoder::Impl {
    Settings s;
    vpx_codec_ctx_t colour{}, alpha{};
    bool colourOpen = false, alphaOpen = false;
    vpx_image_t img{}, aimg{};
    Planes planes;
    Bytes neutral;   // 128s for the alpha picture's chroma
    std::vector<Frame> frames;
    std::int64_t timeMs = 0, lastKeyMs = -1;

    ~Impl() {
        if (colourOpen) vpx_codec_destroy(&colour);
        if (alphaOpen) vpx_codec_destroy(&alpha);
    }

    bool open(vpx_codec_ctx_t& ctx, int quality, std::string& error) {
        vpx_codec_enc_cfg_t cfg;
        if (vpx_codec_enc_config_default(vpx_codec_vp9_cx(), &cfg, 0) != VPX_CODEC_OK) {
            error = "VP9 encoder settings unavailable";
            return false;
        }
        cfg.g_w = (unsigned)s.width;
        cfg.g_h = (unsigned)s.height;
        cfg.g_timebase = {1, 1000};
        cfg.g_lag_in_frames = 0;        // one packet per picture, so the two streams stay in step
        cfg.g_error_resilient = 0;
        cfg.rc_end_usage = VPX_Q;
        cfg.rc_min_quantizer = 0;
        cfg.rc_max_quantizer = 63;
        cfg.rc_dropframe_thresh = 0;
        cfg.kf_mode = VPX_KF_DISABLED;  // keyframes are forced on both streams together
        const unsigned hw = std::max(1u, std::thread::hardware_concurrency());
        cfg.g_threads = (unsigned)(s.threads > 0 ? s.threads : (int)std::min(8u, hw));
        if (vpx_codec_enc_init(&ctx, vpx_codec_vp9_cx(), &cfg, 0) != VPX_CODEC_OK) {
            error = std::string("The VP9 encoder couldn't start: ") + vpx_codec_error(&ctx);
            return false;
        }
        vpx_codec_control(&ctx, VP8E_SET_CPUUSED, std::clamp(s.speed, 0, 8));
        vpx_codec_control(&ctx, VP8E_SET_CQ_LEVEL, std::clamp(quality, 0, 63));
        vpx_codec_control(&ctx, VP9E_SET_ROW_MT, 1);
        vpx_codec_control(&ctx, VP9E_SET_TILE_COLUMNS, s.width >= 1280 ? 2 : s.width >= 640 ? 1 : 0);
        vpx_codec_control(&ctx, VP8E_SET_ENABLEAUTOALTREF, 0);
        vpx_codec_control(&ctx, VP9E_SET_COLOR_SPACE, VPX_CS_BT_709);
        vpx_codec_control(&ctx, VP9E_SET_COLOR_RANGE, VPX_CR_STUDIO_RANGE);
        return true;
    }

    // Runs one picture through one encoder; the one packet comes back in `out`.
    bool encode(vpx_codec_ctx_t& ctx, vpx_image_t* image, std::int64_t pts, int duration, bool key, Bytes& out, bool& gotKey,
                std::string& error) {
        if (vpx_codec_encode(&ctx, image, pts, (unsigned long)duration, key ? VPX_EFLAG_FORCE_KF : 0, VPX_DL_GOOD_QUALITY) != VPX_CODEC_OK) {
            error = std::string("VP9 encoding failed: ") + vpx_codec_error(&ctx);
            return false;
        }
        vpx_codec_iter_t it = nullptr;
        while (const vpx_codec_cx_pkt_t* pkt = vpx_codec_get_cx_data(&ctx, &it)) {
            if (pkt->kind != VPX_CODEC_CX_FRAME_PKT) continue;
            const auto* p = static_cast<const std::uint8_t*>(pkt->data.frame.buf);
            out.insert(out.end(), p, p + pkt->data.frame.sz);
            if (pkt->data.frame.flags & VPX_FRAME_IS_KEY) gotKey = true;
        }
        return true;
    }
};

Vp9Encoder::Vp9Encoder() = default;
Vp9Encoder::~Vp9Encoder() = default;
bool Vp9Encoder::available() { return true; }
int Vp9Encoder::frames() const { return d_ ? (int)d_->frames.size() : 0; }

bool Vp9Encoder::begin(const Settings& s, std::string& error) {
    if (s.width < 2 || s.height < 2 || s.width > 8192 || s.height > 8192 || !(s.fps > 0)) {
        error = "That size can't be made into a WebM.";
        return false;
    }
    d_ = std::make_unique<Impl>();
    d_->s = s;
    if (!d_->open(d_->colour, s.quality, error)) return false;
    d_->colourOpen = true;
    if (s.alpha) {
        if (!d_->open(d_->alpha, std::max(0, s.quality - 10), error)) return false;
        d_->alphaOpen = true;
    }
    return true;
}

bool Vp9Encoder::add(const std::uint8_t* bgra, int stride, int durationMs, std::string& error) {
    if (!d_ || !d_->colourOpen) {
        error = "The encoder isn't started.";
        return false;
    }
    Impl& m = *d_;
    durationMs = std::max(1, durationMs);
    toI420(bgra, m.s.width, m.s.height, stride, m.s.alpha, m.planes);
    const int cw = (m.s.width + 1) / 2;
    vpx_img_wrap(&m.img, VPX_IMG_FMT_I420, (unsigned)m.s.width, (unsigned)m.s.height, 1, m.planes.y.data());
    m.img.planes[VPX_PLANE_Y] = m.planes.y.data();
    m.img.planes[VPX_PLANE_U] = m.planes.u.data();
    m.img.planes[VPX_PLANE_V] = m.planes.v.data();
    m.img.stride[VPX_PLANE_Y] = m.s.width;
    m.img.stride[VPX_PLANE_U] = m.img.stride[VPX_PLANE_V] = cw;
    m.img.cs = VPX_CS_BT_709;
    m.img.range = VPX_CR_STUDIO_RANGE;

    const bool key = m.lastKeyMs < 0 || m.timeMs - m.lastKeyMs >= m.s.keyEveryMs;
    Frame f;
    f.timeMs = m.timeMs;
    f.durationMs = durationMs;
    bool gotKey = false;
    if (!m.encode(m.colour, &m.img, m.timeMs, durationMs, key, f.data, gotKey, error)) return false;
    f.key = gotKey;
    if (m.s.alpha) {
        if (m.neutral.size() != m.planes.u.size()) m.neutral.assign(m.planes.u.size(), 128);
        vpx_img_wrap(&m.aimg, VPX_IMG_FMT_I420, (unsigned)m.s.width, (unsigned)m.s.height, 1, m.planes.a.data());
        m.aimg.planes[VPX_PLANE_Y] = m.planes.a.data();
        m.aimg.planes[VPX_PLANE_U] = m.aimg.planes[VPX_PLANE_V] = m.neutral.data();
        m.aimg.stride[VPX_PLANE_Y] = m.s.width;
        m.aimg.stride[VPX_PLANE_U] = m.aimg.stride[VPX_PLANE_V] = cw;
        m.aimg.range = VPX_CR_FULL_RANGE;
        bool alphaKey = false;
        if (!m.encode(m.alpha, &m.aimg, m.timeMs, durationMs, key, f.alpha, alphaKey, error)) return false;
        if (alphaKey != gotKey) {
            error = "The picture and its see-through parts got out of step.";
            return false;
        }
    }
    if (f.data.empty() || (m.s.alpha && f.alpha.empty())) {
        error = "The VP9 encoder gave no frame.";
        return false;
    }
    if (f.key) m.lastKeyMs = m.timeMs;
    m.timeMs += durationMs;
    m.frames.push_back(std::move(f));
    return true;
}

bool Vp9Encoder::finish(Bytes& file, const std::string& app, std::string& error) {
    if (!d_ || d_->frames.empty()) {
        error = "No pictures were added.";
        return false;
    }
    Track t;
    t.width = d_->s.width;
    t.height = d_->s.height;
    t.fps = d_->s.fps;
    t.alpha = d_->s.alpha;
    file = mux(t, d_->frames, app);
    if (file.empty()) {
        error = "The WebM file couldn't be put together.";
        return false;
    }
    return true;
}

#else

struct Vp9Encoder::Impl {};
Vp9Encoder::Vp9Encoder() = default;
Vp9Encoder::~Vp9Encoder() = default;
bool Vp9Encoder::available() { return false; }
int Vp9Encoder::frames() const { return 0; }
bool Vp9Encoder::begin(const Settings&, std::string& error) {
    error = "This build of Capture has no VP9 encoder.";
    return false;
}
bool Vp9Encoder::add(const std::uint8_t*, int, int, std::string& error) {
    error = "This build of Capture has no VP9 encoder.";
    return false;
}
bool Vp9Encoder::finish(Bytes&, const std::string&, std::string& error) {
    error = "This build of Capture has no VP9 encoder.";
    return false;
}

#endif

}  // namespace ncap::webm
