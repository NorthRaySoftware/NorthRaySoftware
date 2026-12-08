// NorthRay Drawing's files: PNG in and out, pictures as layers, the .nrdraw file, the timelapse and its GIF.
#include "draw/draw.hpp"

#include <nlohmann/json.hpp>

#include "miniz.h"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_ONLY_TGA
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include "stb/stb_image.h"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <cmath>
#include <cstring>

using nlohmann::json;

namespace draw {

namespace {
void appendBytes(void* ctx, void* data, int size) { static_cast<std::string*>(ctx)->append(static_cast<const char*>(data), (std::size_t)size); }

std::string pngOf(int w, int h, int comp, const std::uint8_t* px) {
    std::string out;
    stbi_write_png_to_func(appendBytes, &out, w, h, comp, px, w * comp);
    return out;
}

// Box-filtered downscale of straight RGBA (alpha-weighted, so edges don't darken).
std::vector<std::uint8_t> shrink(const std::vector<std::uint8_t>& src, int w, int h, int nw, int nh) {
    std::vector<std::uint8_t> out((std::size_t)nw * nh * 4, 0);
    for (int y = 0; y < nh; ++y)
        for (int x = 0; x < nw; ++x) {
            const int sx0 = x * w / nw, sx1 = std::max(sx0 + 1, (x + 1) * w / nw);
            const int sy0 = y * h / nh, sy1 = std::max(sy0 + 1, (y + 1) * h / nh);
            double acc[4] = {0, 0, 0, 0};
            int n = 0;
            for (int sy = sy0; sy < sy1; ++sy)
                for (int sx = sx0; sx < sx1; ++sx) {
                    const std::uint8_t* p = &src[((std::size_t)sy * w + sx) * 4];
                    const double a = p[3] / 255.0;
                    for (int i = 0; i < 3; ++i) acc[i] += p[i] * a;
                    acc[3] += a;
                    ++n;
                }
            std::uint8_t* o = &out[((std::size_t)y * nw + x) * 4];
            if (acc[3] > 0) for (int i = 0; i < 3; ++i) o[i] = (std::uint8_t)std::lround(acc[i] / acc[3]);
            o[3] = (std::uint8_t)std::lround(acc[3] / n * 255);
        }
    return out;
}

// Bilinear scale of straight RGBA (for pictures brought in larger or smaller than wanted).
std::vector<std::uint8_t> scaleTo(const std::vector<std::uint8_t>& src, int w, int h, int nw, int nh) {
    if (nw < w && nh < h) return shrink(src, w, h, nw, nh);
    std::vector<std::uint8_t> out((std::size_t)nw * nh * 4, 0);
    for (int y = 0; y < nh; ++y)
        for (int x = 0; x < nw; ++x) {
            const float fx = std::clamp((x + 0.5f) * w / nw - 0.5f, 0.0f, (float)w - 1), fy = std::clamp((y + 0.5f) * h / nh - 0.5f, 0.0f, (float)h - 1);
            const int x0 = (int)fx, y0 = (int)fy, x1 = std::min(w - 1, x0 + 1), y1 = std::min(h - 1, y0 + 1);
            const float tx = fx - x0, ty = fy - y0;
            for (int i = 0; i < 4; ++i) {
                auto g = [&](int xx, int yy) { return (float)src[((std::size_t)yy * w + xx) * 4 + i]; };
                const float v = (g(x0, y0) * (1 - tx) + g(x1, y0) * tx) * (1 - ty) + (g(x0, y1) * (1 - tx) + g(x1, y1) * tx) * ty;
                out[((std::size_t)y * nw + x) * 4 + i] = (std::uint8_t)std::lround(v);
            }
        }
    return out;
}

// Straight RGBA into a layer's premultiplied pixels at (ox, oy).
void putStraight(Pixels& px, int ox, int oy, int w, int h, const std::vector<std::uint8_t>& rgba) {
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const std::uint8_t* s = &rgba[((std::size_t)y * w + x) * 4];
            if (!s[3]) continue;
            std::uint8_t* o = px.editPixel(ox + x, oy + y);
            if (!o) continue;
            for (int i = 0; i < 3; ++i) o[i] = (std::uint8_t)((s[i] * s[3] + 127) / 255);
            o[3] = s[3];
        }
}

// A layer's premultiplied pixels as straight RGBA.
std::vector<std::uint8_t> straightOf(const Pixels& px) {
    std::vector<std::uint8_t> buf;
    px.read({0, 0, px.w, px.h}, buf);
    for (std::size_t i = 0; i < buf.size(); i += 4) {
        const unsigned a = buf[i + 3];
        if (!a) { buf[i] = buf[i + 1] = buf[i + 2] = 0; continue; }
        for (int k = 0; k < 3; ++k) buf[i + k] = (std::uint8_t)std::min(255u, (buf[i + k] * 255u + a / 2) / a);
    }
    return buf;
}

bool unzip(mz_zip_archive& z, const char* name, std::string& out, std::size_t limit) {
    const int i = mz_zip_reader_locate_file(&z, name, nullptr, 0);
    if (i < 0) return false;
    mz_zip_archive_file_stat st;
    if (!mz_zip_reader_file_stat(&z, (mz_uint)i, &st) || st.m_uncomp_size > limit) return false;
    out.resize((std::size_t)st.m_uncomp_size);
    return mz_zip_reader_extract_to_mem(&z, (mz_uint)i, out.data(), out.size(), 0);
}

json shapeJson(const Shape& s) {
    json pts = json::array();
    for (const Pt& p : s.pts) {
        if (p.pressure < 0.999f) pts.push_back({std::round(p.x * 10) / 10, std::round(p.y * 10) / 10, std::round(p.pressure * 1000) / 1000});
        else pts.push_back({std::round(p.x * 10) / 10, std::round(p.y * 10) / 10});
    }
    json j{{"kind", shapeKey(s.kind)}, {"pts", pts}, {"stroke", hex(s.stroke)}, {"width", s.width}};
    if (s.fill.a) j["fill"] = hex(s.fill);
    if (!s.text.empty()) j["text"] = s.text;
    if (!s.font.empty()) j["font"] = s.font;
    if (s.kind == Shape::Kind::Label || s.kind == Shape::Kind::ScaleBar || s.kind == Shape::Kind::Compass) j["size"] = s.size;
    if (s.kind == Shape::Kind::Label) j["halo"] = s.halo;
    if (s.kind == Shape::Kind::ScaleBar) j["divisions"] = s.divisions;
    return j;
}

Shape shapeFrom(const json& j) {
    Shape s;
    s.kind = shapeFromKey(j.value("kind", "line"));
    if (j.contains("pts") && j["pts"].is_array())
        for (const auto& p : j["pts"])
            if (p.is_array() && p.size() >= 2 && p[0].is_number() && p[1].is_number())
                s.pts.push_back({p[0].get<float>(), p[1].get<float>(), p.size() >= 3 && p[2].is_number() ? p[2].get<float>() : 1.0f});
    s.stroke = hex(j.value("stroke", std::string("#181818")));
    s.fill = j.contains("fill") ? hex(j.value("fill", std::string())) : Rgba{0, 0, 0, 0};
    s.width = std::clamp(j.value("width", 4.0f), 0.0f, 2000.0f);
    s.text = j.value("text", std::string());
    s.font = j.value("font", std::string());
    s.size = std::clamp(j.value("size", 32.0f), 1.0f, 2000.0f);
    s.halo = j.value("halo", true);
    s.divisions = std::clamp(j.value("divisions", 4), 1, 20);
    return s;
}
}  // namespace

// ---------------------------------------------------------------- pictures

std::string encodePng(int w, int h, const std::uint8_t* rgba) { return pngOf(w, h, 4, rgba); }

std::string flattenPng(const Document& d, int maxSide) {
    std::vector<std::uint8_t> px;
    composite(d, {0, 0, d.w, d.h}, px);
    int w = d.w, h = d.h;
    if (maxSide > 0 && std::max(w, h) > maxSide) {
        const double k = (double)maxSide / std::max(w, h);
        const int nw = std::max(1, (int)std::lround(w * k)), nh = std::max(1, (int)std::lround(h * k));
        px = shrink(px, w, h, nw, nh);
        w = nw;
        h = nh;
    }
    return encodePng(w, h, px.data());
}

bool decodeImage(const std::string& bytes, int& w, int& h, std::vector<std::uint8_t>& rgba) {
    int comp = 0;
    stbi_uc* p = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), (int)bytes.size(), &w, &h, &comp, 4);
    if (!p) return false;
    if (w <= 0 || h <= 0 || w > kMaxSide * 2 || h > kMaxSide * 2) { stbi_image_free(p); return false; }
    rgba.assign(p, p + (std::size_t)w * h * 4);
    stbi_image_free(p);
    return true;
}

Layer& addPictureLayer(Document& d, const std::string& name, int w, int h, const std::vector<std::uint8_t>& rgba, bool fit) {
    Layer& l = addLayer(d, Layer::Kind::Raster, name);
    int nw = w, nh = h;
    if (fit && (w > d.w || h > d.h)) {
        const double k = std::min((double)d.w / w, (double)d.h / h);
        nw = std::max(1, (int)std::lround(w * k));
        nh = std::max(1, (int)std::lround(h * k));
    }
    const std::vector<std::uint8_t> px = nw == w && nh == h ? rgba : scaleTo(rgba, w, h, nw, nh);
    putStraight(l.pixels, (d.w - nw) / 2, (d.h - nh) / 2, nw, nh, px);
    return l;
}

Document documentFromPicture(int w, int h, const std::vector<std::uint8_t>& rgba, const std::string& title) {
    Document d = newDocument(w, h, {255, 255, 255, 255});
    d.title = title;
    d.layers[0].name = "Picture";
    putStraight(d.layers[0].pixels, 0, 0, d.w, d.h, rgba);
    return d;
}

// ---------------------------------------------------------------- .nrdraw

std::string saveFile(const Document& d, const Timelapse* t) {
    mz_zip_archive z{};
    if (!mz_zip_writer_init_heap(&z, 0, 1 << 20)) return {};
    json layers = json::array();
    auto addFile = [&](const std::string& name, const std::string& bytes, bool compress) {
        return mz_zip_writer_add_mem(&z, name.c_str(), bytes.data(), bytes.size(), compress ? MZ_DEFAULT_COMPRESSION : MZ_NO_COMPRESSION);
    };
    bool ok = true;
    for (const Layer& l : d.layers) {
        json j{{"id", l.id}, {"name", l.name}, {"kind", l.kind == Layer::Kind::Vector ? "vector" : "raster"}, {"blend", blendKey(l.blend)},
               {"opacity", std::round(l.opacity * 1000) / 1000}, {"visible", l.visible}, {"locked", l.locked}, {"alphaLock", l.alphaLock}};
        if (l.kind == Layer::Kind::Raster) {
            bool any = false;
            for (const auto& tile : l.pixels.tiles) if (tile) { any = true; break; }
            if (any) {
                const std::string file = "layers/" + std::to_string(l.id) + ".png";
                const auto px = straightOf(l.pixels);
                ok = ok && addFile(file, pngOf(l.pixels.w, l.pixels.h, 4, px.data()), false);   // PNG is already compressed
                j["pixels"] = file;
            }
        } else {
            json shapes = json::array();
            for (const Shape& s : l.shapes) shapes.push_back(shapeJson(s));
            j["shapes"] = shapes;
        }
        if (l.hasMask) {
            const std::string file = "masks/" + std::to_string(l.id) + ".png";
            std::vector<std::uint8_t> m;
            l.mask.read({0, 0, l.mask.w, l.mask.h}, m);
            ok = ok && addFile(file, pngOf(l.mask.w, l.mask.h, 1, m.data()), false);
            j["mask"] = file;
            j["maskOn"] = l.maskOn;
        }
        layers.push_back(j);
    }
    json doc{{"format", "northray-drawing"}, {"version", 1}, {"width", d.w}, {"height", d.h}, {"paper", hex(d.paper)},
             {"nextId", d.nextId}, {"map", d.map}, {"layers", layers}};
    if (!d.title.empty()) doc["title"] = d.title;
    if (!d.artworkId.empty()) doc["artwork"] = d.artworkId;
    if (!d.mapEntryId.empty()) doc["mapEntry"] = d.mapEntryId;
    if (!d.pieceKey.empty()) doc["pieceKey"] = d.pieceKey;
    if (!d.pageIds.empty()) doc["pages"] = d.pageIds;
    if (t && !t->frames.empty()) {
        doc["timelapse"] = (int)t->frames.size();
        char name[40];
        for (std::size_t i = 0; i < t->frames.size(); ++i) {
            std::snprintf(name, sizeof name, "timelapse/%05zu.png", i);
            ok = ok && addFile(name, t->frames[i], false);
        }
    }
    ok = ok && addFile("preview.png", flattenPng(d, 512), false);
    const std::string manifest = doc.dump(1);
    ok = ok && addFile("drawing.json", manifest, true);
    void* buf = nullptr;
    std::size_t size = 0;
    if (!ok || !mz_zip_writer_finalize_heap_archive(&z, &buf, &size)) {
        mz_zip_writer_end(&z);
        return {};
    }
    std::string out(static_cast<const char*>(buf), size);
    mz_free(buf);
    mz_zip_writer_end(&z);
    return out;
}

bool loadFile(const std::string& bytes, Document& out, Timelapse* t, std::string& error) {
    mz_zip_archive z{};
    if (bytes.size() > kMaxFileBytes || !mz_zip_reader_init_mem(&z, bytes.data(), bytes.size(), 0)) {
        error = "That isn't a NorthRay drawing.";
        return false;
    }
    std::string manifest;
    if (!unzip(z, "drawing.json", manifest, 64u * 1024u * 1024u)) {
        mz_zip_reader_end(&z);
        error = "That isn't a NorthRay drawing (there's no drawing.json).";
        return false;
    }
    const json j = json::parse(manifest, nullptr, false);
    if (!j.is_object() || j.value("format", "") != "northray-drawing") {
        mz_zip_reader_end(&z);
        error = "That isn't a NorthRay drawing.";
        return false;
    }
    if (j.value("version", 1) > 1) {
        mz_zip_reader_end(&z);
        error = "This drawing was made by a newer NorthRay Drawing. Update it from NorthRay Launcher to open it.";
        return false;
    }
    const int w = j.value("width", 0), h = j.value("height", 0);
    if (w < 1 || h < 1 || w > kMaxSide || h > kMaxSide) {
        mz_zip_reader_end(&z);
        error = "The drawing's size can't be read.";
        return false;
    }
    Document d;
    d.w = w;
    d.h = h;
    d.paper = hex(j.value("paper", std::string("#FFFFFF")));
    d.map = j.value("map", false);
    d.title = j.value("title", std::string());
    d.artworkId = j.value("artwork", std::string());
    d.mapEntryId = j.value("mapEntry", std::string());
    d.pieceKey = j.value("pieceKey", std::string());
    if (j.contains("pages") && j["pages"].is_array())
        for (const auto& p : j["pages"])
            if (p.is_string() && !p.get<std::string>().empty() && d.pageIds.size() < 12) d.pageIds.push_back(p.get<std::string>());
    d.selection.resize(w, h, 0);
    std::uint32_t maxId = 0;
    if (j.contains("layers") && j["layers"].is_array())
        for (const auto& lj : j["layers"]) {
            if (!lj.is_object()) continue;
            Layer l;
            l.id = lj.value("id", 0u);
            if (!l.id) l.id = maxId + 1;
            maxId = std::max(maxId, l.id);
            l.name = lj.value("name", std::string("Layer"));
            l.kind = lj.value("kind", "raster") == "vector" ? Layer::Kind::Vector : Layer::Kind::Raster;
            l.blend = blendFromKey(lj.value("blend", "normal"));
            l.opacity = std::clamp(lj.value("opacity", 1.0f), 0.0f, 1.0f);
            l.visible = lj.value("visible", true);
            l.locked = lj.value("locked", false);
            l.alphaLock = lj.value("alphaLock", false);
            l.pixels.resize(w, h, 0);
            l.mask.resize(w, h, 255);
            const std::string file = lj.value("pixels", std::string());
            std::string png;
            if (!file.empty() && unzip(z, file.c_str(), png, kMaxFileBytes)) {
                int pw = 0, ph = 0;
                std::vector<std::uint8_t> rgba;
                if (decodeImage(png, pw, ph, rgba)) putStraight(l.pixels, 0, 0, std::min(pw, w), std::min(ph, h), pw == w ? rgba : scaleTo(rgba, pw, ph, w, h));
            }
            if (lj.contains("shapes") && lj["shapes"].is_array())
                for (const auto& sj : lj["shapes"]) if (sj.is_object()) l.shapes.push_back(shapeFrom(sj));
            const std::string maskFile = lj.value("mask", std::string());
            if (!maskFile.empty() && unzip(z, maskFile.c_str(), png, kMaxFileBytes)) {
                int mw = 0, mh = 0, comp = 0;
                stbi_uc* p = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(png.data()), (int)png.size(), &mw, &mh, &comp, 1);
                if (p && mw == w && mh == h) {
                    l.mask.write({0, 0, w, h}, p);
                    l.hasMask = true;
                    l.maskOn = lj.value("maskOn", true);
                }
                if (p) stbi_image_free(p);
            }
            d.layers.push_back(std::move(l));
        }
    d.nextId = std::max(j.value("nextId", 1u), maxId + 1);
    if (d.layers.empty()) addLayer(d, Layer::Kind::Raster, "Layer 1");
    if (t) {
        t->frames.clear();
        const int n = std::clamp(j.value("timelapse", 0), 0, 200000);
        char name[40];
        for (int i = 0; i < n; ++i) {
            std::snprintf(name, sizeof name, "timelapse/%05d.png", i);
            std::string f;
            if (unzip(z, name, f, 64u * 1024u * 1024u)) t->frames.push_back(std::move(f));
        }
    }
    mz_zip_reader_end(&z);
    out = std::move(d);
    return true;
}

// ---------------------------------------------------------------- timelapse

void Timelapse::capture(const Document& d, std::int64_t nowMs, bool force) {
    if (!on || (!force && nowMs - lastMs < 1000)) return;
    lastMs = nowMs;
    frames.push_back(flattenPng(d, maxSide));
}

namespace {
// GIF's LZW, codes up to 12 bits, written least-significant bit first in sub-blocks.
struct BitOut {
    std::string& out;
    std::string block;
    std::uint32_t acc = 0;
    int bits = 0;
    explicit BitOut(std::string& o) : out(o) {}
    void put(int code, int size) {
        acc |= (std::uint32_t)code << bits;
        bits += size;
        while (bits >= 8) { byte((std::uint8_t)(acc & 0xFF)); acc >>= 8; bits -= 8; }
    }
    void byte(std::uint8_t b) {
        block.push_back((char)b);
        if (block.size() == 255) flush();
    }
    void flush() {
        if (block.empty()) return;
        out.push_back((char)block.size());
        out += block;
        block.clear();
    }
    void end() {
        if (bits > 0) byte((std::uint8_t)(acc & 0xFF));
        flush();
        out.push_back(0);
    }
};

void lzw(std::string& out, const std::vector<std::uint8_t>& idx) {
    const int minSize = 8, clear = 1 << minSize, eoi = clear + 1;
    out.push_back((char)minSize);
    BitOut bo(out);
    std::vector<std::int16_t> dict(4096 * 256, -1);
    int next = eoi + 1, size = minSize + 1;
    bo.put(clear, size);
    if (idx.empty()) { bo.put(eoi, size); bo.end(); return; }
    int cur = idx[0];
    for (std::size_t i = 1; i < idx.size(); ++i) {
        const int k = idx[i];
        const int e = dict[(std::size_t)cur * 256 + k];
        if (e >= 0) { cur = e; continue; }
        bo.put(cur, size);
        if (next < 4096) {
            dict[(std::size_t)cur * 256 + k] = (std::int16_t)next++;
            if (next > (1 << size) && size < 12) ++size;
        } else {
            bo.put(clear, size);
            std::fill(dict.begin(), dict.end(), -1);
            next = eoi + 1;
            size = minSize + 1;
        }
        cur = k;
    }
    bo.put(cur, size);
    bo.put(eoi, size);
    bo.end();
}

void u16(std::string& s, int v) { s.push_back((char)(v & 0xFF)); s.push_back((char)((v >> 8) & 0xFF)); }
}  // namespace

std::string timelapseGif(const Timelapse& t, int delayMs) {
    if (t.frames.empty()) return {};
    int W = 0, H = 0;
    std::string gif = "GIF89a";
    std::vector<std::uint8_t> rgba;
    for (std::size_t f = 0; f < t.frames.size(); ++f) {
        int w = 0, h = 0;
        if (!decodeImage(t.frames[f], w, h, rgba)) continue;
        if (!W) {
            W = w;
            H = h;
            u16(gif, W);
            u16(gif, H);
            gif.push_back((char)0x00);   // no global colour table
            gif.push_back(0);
            gif.push_back(0);
            gif += std::string("\x21\xFF\x0BNETSCAPE2.0\x03\x01\x00\x00\x00", 19);   // loop for ever
        }
        if (w != W || h != H) { rgba = scaleTo(rgba, w, h, W, H); }
        // The frame's palette: its 256 commonest colours at 5 bits a channel, on white where transparent.
        std::vector<std::uint32_t> count(32768, 0);
        std::vector<std::uint16_t> key((std::size_t)W * H);
        for (std::size_t i = 0; i < key.size(); ++i) {
            const std::uint8_t* p = &rgba[i * 4];
            const unsigned a = p[3];
            const unsigned r = (p[0] * a + 255 * (255 - a)) / 255, g = (p[1] * a + 255 * (255 - a)) / 255, b = (p[2] * a + 255 * (255 - a)) / 255;
            key[i] = (std::uint16_t)(((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3));
            ++count[key[i]];
        }
        std::vector<std::uint16_t> used;
        for (std::uint32_t k = 0; k < 32768; ++k) if (count[k]) used.push_back((std::uint16_t)k);
        std::sort(used.begin(), used.end(), [&](std::uint16_t a, std::uint16_t b) { return count[a] > count[b]; });
        if (used.size() > 256) used.resize(256);
        std::vector<std::uint8_t> map(32768, 0);
        for (std::uint32_t k = 0; k < 32768; ++k) {
            if (!count[k]) continue;
            int best = 0, bestD = 1 << 30;
            for (std::size_t c = 0; c < used.size(); ++c) {
                const int dr = (int)((k >> 10) & 31) - (int)((used[c] >> 10) & 31), dg = (int)((k >> 5) & 31) - (int)((used[c] >> 5) & 31),
                          db = (int)(k & 31) - (int)(used[c] & 31);
                const int dd = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                if (dd < bestD) { bestD = dd; best = (int)c; }
                if (!dd) break;
            }
            map[k] = (std::uint8_t)best;
        }
        std::vector<std::uint8_t> idx(key.size());
        for (std::size_t i = 0; i < key.size(); ++i) idx[i] = map[key[i]];
        const bool last = f + 1 == t.frames.size();
        gif += "\x21\xF9\x04";
        gif.push_back(0);
        u16(gif, std::max(2, (last ? std::max(delayMs, 2500) : delayMs) / 10));
        gif.push_back(0);
        gif.push_back(0);
        gif.push_back(',');
        u16(gif, 0);
        u16(gif, 0);
        u16(gif, W);
        u16(gif, H);
        gif.push_back((char)0x87);   // a local table of 256
        for (std::size_t c = 0; c < 256; ++c) {
            const std::uint16_t k = c < used.size() ? used[c] : 0;
            gif.push_back((char)((((k >> 10) & 31) << 3) | 4));
            gif.push_back((char)((((k >> 5) & 31) << 3) | 4));
            gif.push_back((char)(((k & 31) << 3) | 4));
        }
        lzw(gif, idx);
    }
    if (!W) return {};
    gif.push_back(';');
    return gif;
}

}  // namespace draw
