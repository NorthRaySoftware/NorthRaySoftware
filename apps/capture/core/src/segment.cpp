#include "ncap/segment.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ncap::segment {

namespace {

enum OpType { Conv = 1, Depthwise, Relu, HardSwish, Logistic, Add, Mul, Mean, Resize, TransposeConv };

float halfToFloat(std::uint16_t h) {
    const std::uint32_t sign = (std::uint32_t)(h & 0x8000) << 16;
    std::uint32_t exp = (h >> 10) & 0x1F, man = h & 0x3FF, bits;
    if (exp == 0) {
        if (man == 0) {
            bits = sign;
        } else {   // subnormal: normalise it
            exp = 127 - 15 + 1;
            while (!(man & 0x400)) { man <<= 1; --exp; }
            man &= 0x3FF;
            bits = sign | (exp << 23) | (man << 13);
        }
    } else if (exp == 31) {
        bits = sign | 0x7F800000u | (man << 13);
    } else {
        bits = sign | ((exp + 127 - 15) << 23) | (man << 13);
    }
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

struct Reader {
    const std::uint8_t* p;
    std::size_t left;
    bool ok = true;
    std::uint32_t u32() {
        if (left < 4) { ok = false; return 0; }
        std::uint32_t v;
        std::memcpy(&v, p, 4);
        p += 4;
        left -= 4;
        return v;
    }
    std::int32_t i32() { return (std::int32_t)u32(); }
    bool bytes(void* out, std::size_t n) {
        if (left < n) { ok = false; return false; }
        std::memcpy(out, p, n);
        p += n;
        left -= n;
        return true;
    }
};

inline float activate(float v, int act) {
    if (act == 1) return v > 0 ? v : 0;
    if (act == 3) return std::clamp(v, 0.0f, 6.0f);
    return v;
}

}  // namespace

bool Network::load(const std::uint8_t* data, std::size_t size, std::string& error) {
    ops_.clear();
    t_.clear();
    if (!data || size < 36 || std::memcmp(data, "NRSEG\0\1\0", 8) != 0) {
        error = "not a Capture person model";
        return false;
    }
    Reader r{data + 8, size - 8};
    inH_ = (int)r.u32();
    inW_ = (int)r.u32();
    inC_ = (int)r.u32();
    const std::uint32_t tensors = r.u32();
    r.u32();
    output_ = (int)r.u32();
    const std::uint32_t count = r.u32();
    if (!r.ok || inC_ != 3 || inW_ <= 0 || inH_ <= 0 || inW_ > 2048 || inH_ > 2048 || tensors == 0 || tensors > 4096 || count == 0 ||
        count > 4096 || output_ < 0 || output_ >= (int)tensors) {
        error = "the model's header is damaged";
        return false;
    }
    t_.resize(tensors);
    t_[0] = {inH_, inW_, 3, std::vector<float>((std::size_t)inH_ * inW_ * 3)};
    std::vector<bool> made(tensors, false);
    made[0] = true;
    std::vector<Op> ops;
    for (std::uint32_t i = 0; i < count; ++i) {
        Op op;
        op.type = (int)r.u32();
        const std::uint32_t nIn = r.u32();
        if (!r.ok || nIn < 1 || nIn > 2 || op.type < Conv || op.type > TransposeConv) {
            error = "the model uses something Capture doesn't know (operation " + std::to_string(i) + ")";
            return false;
        }
        for (std::uint32_t k = 0; k < nIn; ++k) op.in[k] = (int)r.u32();
        op.out = (int)r.u32();
        op.h = (int)r.u32();
        op.w = (int)r.u32();
        op.c = (int)r.u32();
        op.stride = r.i32();
        op.pad = r.i32();
        op.act = r.i32();
        op.alignCorners = r.i32();
        op.halfPixel = r.i32();
        op.kO = (int)r.u32();
        op.kH = (int)r.u32();
        op.kW = (int)r.u32();
        op.kI = (int)r.u32();
        const std::uint32_t nb = r.u32();
        if (!r.ok) break;
        auto bad = [&](int t) { return t < 0 || t >= (int)tensors || !made[(std::size_t)t]; };
        if (bad(op.in[0]) || (nIn == 2 && bad(op.in[1])) || op.out <= 0 || op.out >= (int)tensors || op.h <= 0 || op.w <= 0 || op.c <= 0 ||
            op.h > 4096 || op.w > 4096 || op.c > 4096 || op.stride < 1 || op.stride > 4) {
            error = "the model's operation " + std::to_string(i) + " is damaged";
            return false;
        }
        const std::size_t nw = (std::size_t)op.kO * op.kH * op.kW * op.kI;
        if (nw > 4'000'000 || nb > 4096) {
            error = "the model's weights are damaged";
            return false;
        }
        if (nw) {
            std::vector<std::uint16_t> half(nw);
            if (!r.bytes(half.data(), nw * 2)) break;
            op.bias.resize(nb);
            if (!r.bytes(op.bias.data(), (std::size_t)nb * 4)) break;
            // Laid out for the loops below: a convolution's as [kh][kw][in][out], so the inner loop runs along the
            // outputs; depthwise as [kh][kw][channel]; the transposed convolution's as [kh][kw][in][out] too.
            const Tensor& in = t_[(std::size_t)op.in[0]];
            if (op.type == Conv || op.type == TransposeConv) {
                if (op.kI != in.c || op.kO != op.c || (int)nb != op.c) { error = "the model's convolution sizes don't match"; return false; }
                op.weights.resize(nw);
                for (int o = 0; o < op.kO; ++o)
                    for (int y = 0; y < op.kH; ++y)
                        for (int x = 0; x < op.kW; ++x)
                            for (int c = 0; c < op.kI; ++c)
                                op.weights[(((std::size_t)y * op.kW + x) * op.kI + c) * op.kO + o] =
                                    halfToFloat(half[(((std::size_t)o * op.kH + y) * op.kW + x) * op.kI + c]);
            } else if (op.type == Depthwise) {
                if (op.kO != 1 || op.kI != in.c || op.c != in.c || (int)nb != op.c) { error = "the model's depthwise sizes don't match"; return false; }
                op.weights.resize(nw);
                for (std::size_t k = 0; k < nw; ++k) op.weights[k] = halfToFloat(half[k]);
            } else {
                error = "the model has weights where none belong";
                return false;
            }
        } else if (op.type == Conv || op.type == Depthwise || op.type == TransposeConv) {
            error = "the model's convolution has no weights";
            return false;
        }
        Tensor& out = t_[(std::size_t)op.out];
        out.h = op.h;
        out.w = op.w;
        out.c = op.c;
        out.v.assign((std::size_t)op.h * op.w * op.c, 0.0f);
        made[(std::size_t)op.out] = true;
        ops.push_back(std::move(op));
    }
    if (!r.ok) {
        error = "the model file is cut short";
        t_.clear();
        return false;
    }
    if (!made[(std::size_t)output_] || t_[(std::size_t)output_].c != 1 || t_[(std::size_t)output_].h != inH_ || t_[(std::size_t)output_].w != inW_) {
        error = "the model's result isn't a mask the size of its input";
        t_.clear();
        return false;
    }
    ops_ = std::move(ops);
    return true;
}

void Network::run(const float* rgb, float* mask) {
    if (ops_.empty()) return;
    std::memcpy(t_[0].v.data(), rgb, t_[0].v.size() * sizeof(float));
    for (const Op& op : ops_) {
        const Tensor& a = t_[(std::size_t)op.in[0]];
        Tensor& o = t_[(std::size_t)op.out];
        float* y = o.v.data();
        const float* x = a.v.data();
        const int H = a.h, W = a.w, C = a.c;
        switch (op.type) {
            case Conv:
            case Depthwise: {
                const int s = op.stride, kh = op.kH, kw = op.kW;
                int top = 0, left = 0;
                if (op.pad == 0) {   // SAME, as TensorFlow Lite pads (the extra on the bottom and right)
                    top = std::max((o.h - 1) * s + kh - H, 0) / 2;
                    left = std::max((o.w - 1) * s + kw - W, 0) / 2;
                }
                const int O = o.c;
                for (int oy = 0; oy < o.h; ++oy)
                    for (int ox = 0; ox < o.w; ++ox) {
                        float* yo = y + ((std::size_t)oy * o.w + ox) * O;
                        std::memcpy(yo, op.bias.data(), (std::size_t)O * sizeof(float));
                        for (int dy = 0; dy < kh; ++dy) {
                            const int iy = oy * s + dy - top;
                            if (iy < 0 || iy >= H) continue;
                            for (int dx = 0; dx < kw; ++dx) {
                                const int ix = ox * s + dx - left;
                                if (ix < 0 || ix >= W) continue;
                                const float* xi = x + ((std::size_t)iy * W + ix) * C;
                                if (op.type == Conv) {
                                    const float* wk = op.weights.data() + ((std::size_t)dy * kw + dx) * C * O;
                                    for (int c = 0; c < C; ++c) {
                                        const float v = xi[c];
                                        if (v == 0.0f) continue;   // after a ReLU, often
                                        const float* wr = wk + (std::size_t)c * O;
                                        for (int k = 0; k < O; ++k) yo[k] += v * wr[k];
                                    }
                                } else {
                                    const float* wk = op.weights.data() + ((std::size_t)dy * kw + dx) * C;
                                    for (int c = 0; c < C; ++c) yo[c] += xi[c] * wk[c];
                                }
                            }
                        }
                        if (op.act)
                            for (int k = 0; k < O; ++k) yo[k] = activate(yo[k], op.act);
                    }
                break;
            }
            case TransposeConv: {
                const int s = op.stride, O = o.c;
                for (std::size_t k = 0; k < o.v.size(); k += (std::size_t)O) std::memcpy(y + k, op.bias.data(), (std::size_t)O * sizeof(float));
                for (int iy = 0; iy < H; ++iy)
                    for (int ix = 0; ix < W; ++ix) {
                        const float* xi = x + ((std::size_t)iy * W + ix) * C;
                        for (int dy = 0; dy < op.kH; ++dy) {
                            const int oy = iy * s + dy;
                            if (oy >= o.h) continue;
                            for (int dx = 0; dx < op.kW; ++dx) {
                                const int ox = ix * s + dx;
                                if (ox >= o.w) continue;
                                float* yo = y + ((std::size_t)oy * o.w + ox) * O;
                                const float* wk = op.weights.data() + ((std::size_t)dy * op.kW + dx) * C * O;
                                for (int c = 0; c < C; ++c)
                                    for (int k = 0; k < O; ++k) yo[k] += xi[c] * wk[(std::size_t)c * O + k];
                            }
                        }
                    }
                break;
            }
            case Relu:
                for (std::size_t k = 0; k < o.v.size(); ++k) y[k] = x[k] > 0 ? x[k] : 0;
                break;
            case HardSwish:
                for (std::size_t k = 0; k < o.v.size(); ++k) y[k] = x[k] * std::clamp(x[k] + 3.0f, 0.0f, 6.0f) / 6.0f;
                break;
            case Logistic:
                for (std::size_t k = 0; k < o.v.size(); ++k) y[k] = 1.0f / (1.0f + std::exp(-x[k]));
                break;
            case Add:
            case Mul: {
                const Tensor& b = t_[(std::size_t)op.in[1]];
                const float* z = b.v.data();
                const bool same = b.v.size() == a.v.size();
                const bool perChannel = !same && b.h == 1 && b.w == 1 && b.c == C;
                const bool scalar = !same && !perChannel && b.v.size() == 1;
                for (std::size_t k = 0; k < o.v.size(); ++k) {
                    const float bv = same ? z[k] : perChannel ? z[k % (std::size_t)C] : scalar ? z[0] : 0.0f;
                    y[k] = activate(op.type == Add ? x[k] + bv : x[k] * bv, op.act);
                }
                break;
            }
            case Mean: {
                std::vector<double> sum((std::size_t)C, 0.0);
                for (std::size_t k = 0; k < a.v.size(); ++k) sum[k % (std::size_t)C] += x[k];
                for (int c = 0; c < C; ++c) y[c] = (float)(sum[(std::size_t)c] / ((double)H * W));
                break;
            }
            case Resize: {
                auto src = [&](int out, int in, int outSize) {
                    if (op.alignCorners && outSize > 1) return (float)out * (in - 1) / (outSize - 1);
                    if (op.halfPixel) return std::max(((float)out + 0.5f) * in / outSize - 0.5f, 0.0f);
                    return (float)out * in / outSize;
                };
                for (int oy = 0; oy < o.h; ++oy) {
                    const float sy = src(oy, H, o.h);
                    const int y0 = (int)std::floor(sy), y1 = std::min(y0 + 1, H - 1);
                    const float fy = sy - (float)y0;
                    for (int ox = 0; ox < o.w; ++ox) {
                        const float sx = src(ox, W, o.w);
                        const int x0 = (int)std::floor(sx), x1 = std::min(x0 + 1, W - 1);
                        const float fx = sx - (float)x0;
                        const float* p00 = x + ((std::size_t)y0 * W + x0) * C;
                        const float* p01 = x + ((std::size_t)y0 * W + x1) * C;
                        const float* p10 = x + ((std::size_t)y1 * W + x0) * C;
                        const float* p11 = x + ((std::size_t)y1 * W + x1) * C;
                        float* yo = y + ((std::size_t)oy * o.w + ox) * C;
                        for (int c = 0; c < C; ++c)
                            yo[c] = (p00[c] * (1 - fx) + p01[c] * fx) * (1 - fy) + (p10[c] * (1 - fx) + p11[c] * fx) * fy;
                    }
                }
                break;
            }
        }
    }
    const Tensor& out = t_[(std::size_t)output_];
    std::memcpy(mask, out.v.data(), out.v.size() * sizeof(float));
}

void inputFromBgra(const std::uint8_t* bgra, int w, int h, int stride, int inW, int inH, std::vector<float>& out) {
    out.assign((std::size_t)inW * inH * 3, 0.0f);
    if (!bgra || w <= 0 || h <= 0 || inW <= 0 || inH <= 0) return;
    for (int oy = 0; oy < inH; ++oy) {
        const int y0 = (int)((long long)oy * h / inH), y1 = std::max(y0 + 1, (int)((long long)(oy + 1) * h / inH));
        for (int ox = 0; ox < inW; ++ox) {
            const int x0 = (int)((long long)ox * w / inW), x1 = std::max(x0 + 1, (int)((long long)(ox + 1) * w / inW));
            // At most 4×4 samples from the area: plenty for a 256-wide input, and quick on a 1080p picture.
            const int sy = std::max(1, (y1 - y0) / 4), sx = std::max(1, (x1 - x0) / 4);
            unsigned r = 0, g = 0, b = 0, n = 0;
            for (int y = y0; y < y1 && y < h; y += sy)
                for (int x = x0; x < x1 && x < w; x += sx) {
                    const std::uint8_t* p = bgra + (std::size_t)y * stride + (std::size_t)x * 4;
                    b += p[0];
                    g += p[1];
                    r += p[2];
                    ++n;
                }
            float* o = out.data() + ((std::size_t)oy * inW + ox) * 3;
            const float k = n ? 1.0f / (255.0f * (float)n) : 0.0f;
            o[0] = (float)r * k;
            o[1] = (float)g * k;
            o[2] = (float)b * k;
        }
    }
}

void toBytes(const std::vector<float>& mask, std::vector<std::uint8_t>& prev, float keep) {
    keep = std::clamp(keep, 0.0f, 0.95f);
    const bool blend = prev.size() == mask.size() && keep > 0;
    prev.resize(mask.size());
    for (std::size_t i = 0; i < mask.size(); ++i) {
        float v = std::clamp(mask[i], 0.0f, 1.0f) * 255.0f;
        if (blend) v = v * (1 - keep) + (float)prev[i] * keep;
        prev[i] = (std::uint8_t)std::lround(std::clamp(v, 0.0f, 255.0f));
    }
}

// ------------------------------------------------------------------ settings

const char* backgroundKey(Background b) {
    switch (b) {
        case Background::Blur: return "blur";
        case Background::Remove: return "remove";
        default: return "keep";
    }
}

Background backgroundFromKey(const std::string& k) {
    if (k == "blur") return Background::Blur;
    if (k == "remove") return Background::Remove;
    return Background::Keep;
}

std::string toJson(const Effect& e) {
    return nlohmann::json{{"background", backgroundKey(e.background)}, {"blur", e.blur}, {"edge", e.edge}, {"framing", e.framing}, {"zoom", e.zoom}}
        .dump();
}

Effect fromJson(const std::string& text) {
    Effect e;
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) return e;
    auto level = [&](const char* k, int def) {
        const auto it = j.find(k);
        return it != j.end() && it->is_number() ? std::clamp((int)std::lround(it->get<double>()), 1, 3) : def;
    };
    if (auto it = j.find("background"); it != j.end() && it->is_string()) e.background = backgroundFromKey(it->get<std::string>());
    e.blur = level("blur", 2);
    e.edge = level("edge", 2);
    if (auto it = j.find("framing"); it != j.end() && it->is_boolean()) e.framing = it->get<bool>();
    e.zoom = level("zoom", 2);
    return e;
}

float blurRadius(int level) {
    switch (std::clamp(level, 1, 3)) {
        case 1: return 2.0f;
        case 3: return 7.0f;
        default: return 4.0f;
    }
}

void edgeRange(int level, float& lo, float& hi) {
    switch (std::clamp(level, 1, 3)) {
        case 1: lo = 0.42f; hi = 0.58f; break;
        case 3: lo = 0.2f; hi = 0.8f; break;
        default: lo = 0.32f; hi = 0.68f; break;
    }
}

// ------------------------------------------------------------------ auto-framing

bool personBox(const std::vector<float>& mask, int w, int h, Box& out) {
    if (w <= 0 || h <= 0 || mask.size() < (std::size_t)w * h) return false;
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    std::size_t n = 0;
    // Rows and columns need a few person pixels to count, so a stray speck doesn't stretch the box.
    const int need = std::max(2, w / 100);
    for (int y = 0; y < h; ++y) {
        int inRow = 0;
        for (int x = 0; x < w; ++x)
            if (mask[(std::size_t)y * w + x] > 0.5f) ++inRow;
        n += (std::size_t)inRow;
        if (inRow >= need) { y0 = std::min(y0, y); y1 = std::max(y1, y); }
    }
    const int needCol = std::max(2, h / 100);
    for (int x = 0; x < w; ++x) {
        int inCol = 0;
        for (int y = 0; y < h; ++y)
            if (mask[(std::size_t)y * w + x] > 0.5f) ++inCol;
        if (inCol >= needCol) { x0 = std::min(x0, x); x1 = std::max(x1, x); }
    }
    if (x1 < x0 || y1 < y0 || n < (std::size_t)w * h / 100) return false;   // under 1% of the picture: nobody
    // The head and shoulders: the upper part of them, whose width says how near they are. (The whole box would
    // reach the bottom whenever their body does, and arms or a desk would widen it.)
    const int uy1 = y0 + std::max(1, (y1 - y0 + 1) * 45 / 100);
    int ux0 = w, ux1 = -1;
    for (int x = 0; x < w; ++x) {
        int inCol = 0;
        for (int y = y0; y < uy1; ++y)
            if (mask[(std::size_t)y * w + x] > 0.5f) ++inCol;
        if (inCol >= std::max(1, needCol / 2)) { ux0 = std::min(ux0, x); ux1 = std::max(ux1, x); }
    }
    if (ux1 < ux0) ux0 = x0, ux1 = x1;
    out = {(float)ux0 / w, (float)y0 / h, (float)(ux1 - ux0 + 1) / w, (float)(uy1 - y0) / h};
    return true;
}

Box frameFor(const Box& person, int zoom, float aspect) {
    aspect = aspect > 0 ? aspect : 16.0f / 9.0f;
    // The view's height, as a share of the picture's, from how wide their head and shoulders are (in the same
    // units): more room round them at 1, less at 3.
    const float room = zoom <= 1 ? 1.6f : zoom >= 3 ? 0.95f : 1.25f;
    const float h = std::clamp(person.w * aspect * room, 0.35f, 1.0f);
    const float w = h;   // the picture's own shape: w and h are shares of its own width and height
    const float cx = person.x + person.w / 2;
    const float x = std::clamp(cx - w / 2, 0.0f, 1.0f - w);
    const float y = std::clamp(person.y - h * 0.12f, 0.0f, 1.0f - h);   // a little room over the head
    return {x, y, w, h};
}

Box Framer::step(const Box& wanted, bool found, float dt) {
    dt = std::clamp(dt, 0.0f, 0.5f);
    if (found) {
        lost_ = 0;
        // Small moves are ignored, so the view holds still while someone shifts in their seat.
        const float moved = std::fabs(wanted.x - target_.x) + std::fabs(wanted.y - target_.y) + std::fabs(wanted.w - target_.w);
        if (moved > 0.06f || target_.w >= 0.999f) target_ = wanted;
    } else if ((lost_ += dt) > 2.0f) {
        target_ = {};   // nobody for two seconds: back out to the whole picture
    }
    const float k = 1.0f - std::exp(-dt * 2.5f);   // about 1.2 s to get most of the way
    cur_.x += (target_.x - cur_.x) * k;
    cur_.y += (target_.y - cur_.y) * k;
    cur_.w += (target_.w - cur_.w) * k;
    cur_.h += (target_.h - cur_.h) * k;
    return cur_;
}

}  // namespace ncap::segment
