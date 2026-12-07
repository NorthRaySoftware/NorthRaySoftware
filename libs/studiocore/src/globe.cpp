#include "studio/globe.hpp"

#include <algorithm>
#include <cmath>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#endif
#include "stb/stb_image.h"
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_STATIC
#include "stb/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace studio::globe {

namespace {
constexpr double kPi = 3.14159265358979323846;
inline double rad(double d) { return d * kPi / 180.0; }

void px(const Image& im, int x, int y, double out[4]) {
    x = std::clamp(x, 0, im.w - 1);
    y = std::clamp(y, 0, im.h - 1);
    const std::uint8_t* p = &im.px[((size_t)y * im.w + x) * 4];
    for (int i = 0; i < 4; ++i) out[i] = p[i];
}
// Bilinear, straight alpha (colours weighted by alpha so clear parts don't bleed grey in), wrapping across.
void bilinear(const Image& im, double u, double v, bool wrapX, double out[4]) {
    const double fx = u * im.w - 0.5, fy = v * im.h - 0.5;
    int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
    const double tx = fx - x0, ty = fy - y0;
    double acc[4] = {0, 0, 0, 0};
    double wsum = 0;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            int xx = x0 + i;
            if (wrapX) xx = ((xx % im.w) + im.w) % im.w;
            double c[4];
            px(im, xx, y0 + j, c);
            const double wgt = (i ? tx : 1 - tx) * (j ? ty : 1 - ty);
            acc[0] += c[0] * c[3] * wgt;
            acc[1] += c[1] * c[3] * wgt;
            acc[2] += c[2] * c[3] * wgt;
            acc[3] += c[3] * wgt;
            wsum += wgt;
        }
    (void)wsum;
    if (acc[3] > 0.0001) { out[0] = acc[0] / acc[3]; out[1] = acc[1] / acc[3]; out[2] = acc[2] / acc[3]; }
    else out[0] = out[1] = out[2] = 0;
    out[3] = acc[3];
}
}  // namespace

Image decode(const std::string& bytes) {
    Image r;
    if (bytes.empty()) return r;
    int n = 0;
    unsigned char* d = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), (int)bytes.size(), &r.w, &r.h, &n, 4);
    if (!d) return {};
    r.px.assign(d, d + (size_t)r.w * r.h * 4);
    stbi_image_free(d);
    return r;
}

bool parseColour(const std::string& hex, std::uint8_t rgb[3]) {
    if (hex.size() != 7 || hex[0] != '#') return false;
    for (int i = 0; i < 3; ++i) {
        try { rgb[i] = (std::uint8_t)std::stoi(hex.substr(1 + (size_t)i * 2, 2), nullptr, 16); } catch (...) { return false; }
    }
    return true;
}

bool isEquirect(const worldmaps::Rect& box, double tol) {
    if (box.empty()) return false;
    return std::fabs(box.w / box.h - 2.0) <= 2.0 * tol;
}

namespace {
// Lays `src` into `dst` over the rectangle (x, y, w, h) in dst's pixels, with an extra `alpha`.
void blit(Image& dst, const Image& src, double x, double y, double w, double h, double alpha) {
    if (src.empty() || w <= 0 || h <= 0) return;
    const int x0 = std::max(0, (int)std::floor(x)), x1 = std::min(dst.w, (int)std::ceil(x + w));
    const int y0 = std::max(0, (int)std::floor(y)), y1 = std::min(dst.h, (int)std::ceil(y + h));
    for (int py = y0; py < y1; ++py)
        for (int pxl = x0; pxl < x1; ++pxl) {
            const double u = (pxl + 0.5 - x) / w, v = (py + 0.5 - y) / h;
            if (u < 0 || u > 1 || v < 0 || v > 1) continue;
            double c[4];
            bilinear(src, u, v, false, c);
            const double a = c[3] / 255.0 * alpha;
            if (a <= 0) continue;
            std::uint8_t* d = &dst.px[((size_t)py * dst.w + pxl) * 4];
            const double da = d[3] / 255.0, oa = a + da * (1 - a);
            for (int i = 0; i < 3; ++i) d[i] = (std::uint8_t)std::lround(oa > 0 ? (c[i] * a + d[i] * da * (1 - a)) / oa : 0);
            d[3] = (std::uint8_t)std::lround(oa * 255);
        }
}
}  // namespace

namespace {
struct Layout { worldmaps::Rect box; double sx = 1, sy = 1, ox = 0, oy = 0; };
// The box of the pictures not placed on the globe one by one, and how it lands on a W x H world picture.
Layout layoutFor(const worldmaps::Map& map, const std::string& view, double W, double H) {
    Layout L;
    bool first = true;
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    for (const worldmaps::Piece* p : worldmaps::shown(map, view)) {
        if (p->globeWidth > 0) continue;
        if (first) { x0 = p->x; y0 = p->y; x1 = p->x + p->w; y1 = p->y + p->h; first = false; }
        x0 = std::min(x0, p->x); y0 = std::min(y0, p->y); x1 = std::max(x1, p->x + p->w); y1 = std::max(y1, p->y + p->h);
    }
    if (first) return L;
    L.box = {x0, y0, x1 - x0, y1 - y0};
    if (map.coverage < 359.999) {
        const double degW = map.coverage, degH = map.coverage * L.box.h / L.box.w;
        const double pw = W * degW / 360.0, ph = H * degH / 180.0;
        L.sx = pw / L.box.w;
        L.sy = ph / L.box.h;
        L.ox = W * (map.centreLon / 360.0 + 0.5) - pw / 2;
        L.oy = H * (0.5 - map.centreLat / 180.0) - ph / 2;
    } else {
        const bool fill = isEquirect(L.box) || map.fit == "stretch";
        L.sx = fill ? W / L.box.w : std::min(W / L.box.w, H / L.box.h);
        L.sy = fill ? H / L.box.h : L.sx;
        L.ox = (W - L.box.w * L.sx) / 2;
        L.oy = (H - L.box.h * L.sy) / 2;
    }
    return L;
}
}  // namespace

Image composeTexture(const std::vector<worldmaps::Map>& maps, const worldmaps::Map& map, const std::string& view, double zoom, int width,
                     const std::function<Image(const std::string&)>& load) {
    Image out;
    out.w = std::max(2, width);
    out.h = out.w / 2;
    out.px.assign((size_t)out.w * out.h * 4, 0);
    if (!map.baseTexture.empty()) blit(out, load(map.baseTexture), 0, 0, out.w, out.h, 1.0);
    const Layout lay = layoutFor(map, view, out.w, out.h);
    const worldmaps::Rect& box = lay.box;
    const double sx = lay.sx, sy = lay.sy, ox = lay.ox, oy = lay.oy;
    for (const worldmaps::DrawItem& it : worldmaps::drawList(maps, map, view, zoom)) {
        const worldmaps::Piece* top = nullptr;
        for (const worldmaps::Piece& p : map.pieces) if (p.id == it.pieceId) top = &p;
        const Image im = load(it.blob);
        if (top && !top->layer && top->globeWidth > 0) {
            // A jigsaw piece: its own patch of the sphere.
            const double pw = out.w * top->globeWidth / 360.0, ph = out.h * (top->globeWidth * it.rect.h / it.rect.w) / 180.0;
            blit(out, im, out.w * (top->globeLon / 360.0 + 0.5) - pw / 2, out.h * (0.5 - top->globeLat / 180.0) - ph / 2, pw, ph, it.alpha);
        } else if (top && top->layer && !top->attach.empty()) {
            // A layer on a picture follows that picture's patch of the globe, at the same place and size on it.
            const worldmaps::Piece* par = nullptr;
            for (const worldmaps::Piece& p : map.pieces) if (p.id == top->attach && !p.layer) par = &p;
            if (par) {
                const Patch pt = patchOf(map, view, *par);
                const double pw = out.w * pt.width / 360.0, ph = out.h * pt.height / 180.0;
                const double px0 = out.w * (pt.lon / 360.0 + 0.5) - pw / 2, py0 = out.h * (0.5 - pt.lat / 180.0) - ph / 2;
                blit(out, im, px0 + (it.rect.x - par->x) / par->w * pw, py0 + (it.rect.y - par->y) / par->h * ph, it.rect.w / par->w * pw, it.rect.h / par->h * ph, it.alpha);
            }
        } else if (!box.empty()) {
            blit(out, im, ox + (it.rect.x - box.x) * sx, oy + (it.rect.y - box.y) * sy, it.rect.w * sx, it.rect.h * sy, it.alpha);
        }
    }
    return out;
}

Image flatten(const std::vector<worldmaps::Map>& maps, const worldmaps::Map& map, const std::string& view, double zoom, int width,
              const std::function<Image(const std::string&)>& load) {
    Image out;
    const worldmaps::Rect bb = worldmaps::bounds(map, view);
    if (bb.empty()) return out;
    out.w = std::max(2, width);
    out.h = std::max(2, (int)std::lround(out.w * bb.h / bb.w));
    out.px.assign((size_t)out.w * out.h * 4, 0);
    const double s = out.w / bb.w;
    for (const worldmaps::DrawItem& it : worldmaps::drawList(maps, map, view, zoom))
        blit(out, load(it.blob), (it.rect.x - bb.x) * s, (it.rect.y - bb.y) * s, it.rect.w * s, it.rect.h * s, it.alpha);
    return out;
}

std::string encodePng(const Image& im) {
    std::string out;
    if (im.empty()) return out;
    stbi_write_png_to_func([](void* ctx, void* data, int n) { static_cast<std::string*>(ctx)->append(static_cast<const char*>(data), (size_t)n); },
                           &out, im.w, im.h, 4, im.px.data(), im.w * 4);
    return out;
}

void drawMarker(Image& im, double cx, double cy, int number, double r) {
    if (im.empty()) return;
    // The digits, 3 wide and 5 tall, as bits (top row first).
    static const char* kDigits[10] = {"111101101101111", "010110010010111", "111001111100111", "111001111001111", "101101111001001",
                                      "111100111001111", "111100111101111", "111001001001001", "111101111101111", "111101111001111"};
    const int x0 = std::max(0, (int)std::floor(cx - r - 2)), x1 = std::min(im.w - 1, (int)std::ceil(cx + r + 2));
    const int y0 = std::max(0, (int)std::floor(cy - r - 2)), y1 = std::min(im.h - 1, (int)std::ceil(cy + r + 2));
    auto put = [&](int x, int y, std::uint8_t cr, std::uint8_t cg, std::uint8_t cb) {
        std::uint8_t* p = &im.px[((size_t)y * im.w + x) * 4];
        p[0] = cr; p[1] = cg; p[2] = cb; p[3] = 255;
    };
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            const double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
            if (d <= r) put(x, y, 28, 36, 52);
            else if (d <= r + 2) put(x, y, 255, 255, 255);
        }
    std::string digits = std::to_string(std::max(0, number));
    if (digits.size() > 2) digits = digits.substr(digits.size() - 2);
    const double cell = std::max(1.0, std::floor(r * 0.28));   // pixels a digit square
    const double total = (double)digits.size() * 3 * cell + (double)(digits.size() - 1) * cell;
    double px = cx - total / 2;
    const double py = cy - 2.5 * cell;
    for (char ch : digits) {
        const char* bits = kDigits[ch - '0'];
        for (int i = 0; i < 15; ++i)
            if (bits[i] == '1')
                for (int dy = 0; dy < (int)cell; ++dy)
                    for (int dx = 0; dx < (int)cell; ++dx) {
                        const int x = (int)std::floor(px + (i % 3) * cell) + dx, y = (int)std::floor(py + (i / 3) * cell) + dy;
                        if (x >= 0 && x < im.w && y >= 0 && y < im.h) put(x, y, 255, 255, 255);
                    }
        px += 4 * cell;
    }
}

Patch patchOf(const worldmaps::Map& map, const std::string& view, const worldmaps::Piece& p) {
    Patch r;
    if (p.globeWidth > 0) {
        r.lon = p.globeLon; r.lat = p.globeLat; r.width = p.globeWidth; r.height = p.globeWidth * p.h / p.w;
        return r;
    }
    const Layout L = layoutFor(map, view, 360.0, 180.0);   // a 360 x 180 picture: pixels are degrees
    r.width = p.w * L.sx;
    r.height = p.h * L.sy;
    r.lon = (L.ox + (p.x - L.box.x) * L.sx + r.width / 2) - 180.0;
    r.lat = 90.0 - (L.oy + (p.y - L.box.y) * L.sy + r.height / 2);
    return r;
}

const worldmaps::Piece* pieceAtLonLat(const worldmaps::Map& map, const std::string& view, double lon, double lat) {
    const auto ps = worldmaps::shown(map, view);
    for (auto it = ps.rbegin(); it != ps.rend(); ++it) {
        const Patch pt = patchOf(map, view, **it);
        double dl = std::fabs(std::fmod(lon - pt.lon + 540.0, 360.0) - 180.0);
        if (dl <= pt.width / 2 && std::fabs(lat - pt.lat) <= pt.height / 2) return *it;
    }
    return nullptr;
}

bool labelLonLat(const worldmaps::Map& map, const std::string& view, const worldmaps::Label& l, double& lon, double& lat) {
    const auto ps = worldmaps::shown(map, view);
    for (auto it = ps.rbegin(); it != ps.rend(); ++it) {
        const worldmaps::Piece& p = **it;
        if (l.x < p.x || l.x > p.x + p.w || l.y < p.y || l.y > p.y + p.h) continue;
        const Patch pt = patchOf(map, view, p);
        const double fx = (l.x - p.x) / p.w - 0.5, fy = (l.y - p.y) / p.h - 0.5;
        lon = pt.lon + fx * pt.width;
        lat = pt.lat - fy * pt.height;
        lon = std::fmod(lon + 540.0, 360.0) - 180.0;
        lat = std::clamp(lat, -90.0, 90.0);
        return true;
    }
    return false;
}

bool spotAtLonLat(const worldmaps::Map& map, const std::string& view, double lon, double lat, double& x, double& y) {
    const worldmaps::Piece* p = pieceAtLonLat(map, view, lon, lat);
    if (!p) return false;
    const Patch pt = patchOf(map, view, *p);
    const double dl = std::fmod(lon - pt.lon + 540.0, 360.0) - 180.0;
    x = p->x + (dl / pt.width + 0.5) * p->w;
    y = p->y + (0.5 - (lat - pt.lat) / pt.height) * p->h;
    return true;
}

bool project(const Look& look, double lon, double lat, double& x, double& y) {
    // The inverse of sample: undo the turn to the middle, lean by the pitch, then roll.
    const double la = rad(lat), dl = rad(lon - look.lon);
    const double X = std::cos(la) * std::sin(dl), Y = std::sin(la), Z = std::cos(la) * std::cos(dl);
    const double phi = rad(look.lat + look.tilt);
    const double yr = Y * std::cos(phi) - Z * std::sin(phi);
    const double zr = Y * std::sin(phi) + Z * std::cos(phi);
    if (zr <= 0) return false;
    const double r = rad(look.north);
    x = X * std::cos(r) + yr * std::sin(r);
    y = -X * std::sin(r) + yr * std::cos(r);
    return true;
}

bool lonLatAt(const Look& look, double x, double y, double& lon, double& lat) {
    double u, v;
    if (!sample(look, x, y, u, v)) return false;
    lon = (u - 0.5) * 360.0;
    lat = (0.5 - v) * 180.0;
    return true;
}

bool sample(const Look& look, double x, double y, double& u, double& v) {
    // Undo the roll (north's direction on the screen).
    const double r = rad(look.north);
    const double xr = x * std::cos(r) - y * std::sin(r), yr = x * std::sin(r) + y * std::cos(r);
    const double d2 = xr * xr + yr * yr;
    if (d2 > 1.0) return false;
    const double z = std::sqrt(1.0 - d2);
    const double phi = rad(look.lat + look.tilt);
    const double y2 = yr * std::cos(phi) + z * std::sin(phi);
    const double z2 = -yr * std::sin(phi) + z * std::cos(phi);
    const double lat = std::asin(std::clamp(y2, -1.0, 1.0)) * 180.0 / kPi;
    double lon = std::atan2(xr, z2) * 180.0 / kPi + look.lon;
    lon = std::fmod(lon + 540.0, 360.0) - 180.0;
    u = lon / 360.0 + 0.5;
    v = 0.5 - lat / 180.0;
    return true;
}

Image render(const Image& tex, const Look& look, int size, double scale) {
    Image out;
    out.w = out.h = std::max(1, size);
    out.px.assign((size_t)out.w * out.h * 4, 0);
    for (int py = 0; py < out.h; ++py)
        for (int pxl = 0; pxl < out.w; ++pxl) {
            const double k = scale > 0.01 ? scale : 1.0;
            const double x = ((pxl + 0.5) / out.w * 2 - 1) / k, y = (1 - (py + 0.5) / out.h * 2) / k;
            double u, v;
            if (!sample(look, x, y, u, v)) continue;
            double c[4] = {0, 0, 0, 0};
            if (!tex.empty()) bilinear(tex, u, v, true, c);
            const double a = c[3] / 255.0;
            double rgb[3];
            for (int i = 0; i < 3; ++i) rgb[i] = c[i] * a + look.base[i] * (1 - a);
            if (look.shade) {
                const double z = std::sqrt(std::max(0.0, 1.0 - (x * x + y * y)));
                const double k = 0.7 + 0.3 * z;
                for (double& ch : rgb) ch *= k;
            }
            std::uint8_t* d = &out.px[((size_t)py * out.w + pxl) * 4];
            for (int i = 0; i < 3; ++i) d[i] = (std::uint8_t)std::clamp((int)std::lround(rgb[i]), 0, 255);
            d[3] = 255;
        }
    return out;
}

}  // namespace studio::globe
