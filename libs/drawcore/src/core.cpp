// NorthRay Drawing's core: tiles, coverage, painting, the document, selections, the composite and undo.
#include "draw/draw.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <set>

namespace draw {

constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------- basics

static int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

Rgba hex(const std::string& s) {
    std::string t = s;
    if (!t.empty() && t[0] == '#') t.erase(0, 1);
    if (t.size() != 6 && t.size() != 8) return {0, 0, 0, 255};
    std::uint8_t v[4] = {0, 0, 0, 255};
    for (std::size_t i = 0; i < t.size() / 2; ++i) {
        const int a = hexDigit(t[i * 2]), b = hexDigit(t[i * 2 + 1]);
        if (a < 0 || b < 0) return {0, 0, 0, 255};
        v[i] = (std::uint8_t)(a * 16 + b);
    }
    return {v[0], v[1], v[2], v[3]};
}

std::string hex(const Rgba& c) {
    char b[12];
    if (c.a == 255) std::snprintf(b, sizeof b, "#%02X%02X%02X", c.r, c.g, c.b);
    else std::snprintf(b, sizeof b, "#%02X%02X%02X%02X", c.r, c.g, c.b, c.a);
    return b;
}

IRect IRect::unite(const IRect& o) const {
    if (empty()) return o;
    if (o.empty()) return *this;
    return {std::min(x0, o.x0), std::min(y0, o.y0), std::max(x1, o.x1), std::max(y1, o.y1)};
}

IRect IRect::intersect(const IRect& o) const {
    IRect r{std::max(x0, o.x0), std::max(y0, o.y0), std::min(x1, o.x1), std::min(y1, o.y1)};
    if (r.empty()) return {};
    return r;
}

// ---------------------------------------------------------------- tiles

template <int C>
void Tiled<C>::resize(int width, int height, std::uint8_t blankValue) {
    w = std::max(0, width);
    h = std::max(0, height);
    tw = (w + kTile - 1) / kTile;
    th = (h + kTile - 1) / kTile;
    blank = blankValue;
    tiles.assign((std::size_t)tw * th, nullptr);
}

template <int C>
const std::uint8_t* Tiled<C>::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= w || y >= h) return nullptr;
    const Tile* t = tileAt(x / kTile, y / kTile);
    if (!t) return nullptr;
    return t->data() + ((std::size_t)(y % kTile) * kTile + (x % kTile)) * C;
}

template <int C>
typename Tiled<C>::Tile& Tiled<C>::edit(int tx, int ty) {
    auto& p = tiles[(std::size_t)ty * tw + tx];
    if (!p) {
        auto t = std::make_shared<Tile>();
        t->fill(blank);
        p = t;
    } else if (p.use_count() > 1) {
        p = std::make_shared<Tile>(*p);   // shared with the history: copy before changing
    }
    return const_cast<Tile&>(*p);
}

template <int C>
std::uint8_t* Tiled<C>::editPixel(int x, int y) {
    if (x < 0 || y < 0 || x >= w || y >= h) return nullptr;
    return edit(x / kTile, y / kTile).data() + ((std::size_t)(y % kTile) * kTile + (x % kTile)) * C;
}

template <int C>
void Tiled<C>::compact() {
    for (auto& p : tiles) {
        if (!p) continue;
        bool all = true;
        for (std::uint8_t v : *p) if (v != blank) { all = false; break; }
        if (all) p.reset();
    }
}

template <int C>
void Tiled<C>::read(const IRect& r, std::vector<std::uint8_t>& out) const {
    out.assign((std::size_t)std::max(0, r.w()) * std::max(0, r.h()) * C, blank);
    for (int y = r.y0; y < r.y1; ++y) {
        if (y < 0 || y >= h) continue;
        for (int x = std::max(0, r.x0); x < std::min(w, r.x1);) {
            const int tx = x / kTile, xe = std::min({w, r.x1, (tx + 1) * kTile});
            const Tile* t = tileAt(tx, y / kTile);
            if (t) std::memcpy(&out[((std::size_t)(y - r.y0) * r.w() + (x - r.x0)) * C], t->data() + ((std::size_t)(y % kTile) * kTile + x % kTile) * C,
                               (std::size_t)(xe - x) * C);
            x = xe;
        }
    }
}

template <int C>
void Tiled<C>::write(const IRect& r, const std::uint8_t* in) {
    for (int y = std::max(0, r.y0); y < std::min(h, r.y1); ++y)
        for (int x = std::max(0, r.x0); x < std::min(w, r.x1);) {
            const int tx = x / kTile, xe = std::min({w, r.x1, (tx + 1) * kTile});
            const std::uint8_t* src = in + ((std::size_t)(y - r.y0) * r.w() + (x - r.x0)) * C;
            const Tile* t = tileAt(tx, y / kTile);
            bool needed = t != nullptr;
            if (!needed)
                for (int i = 0; i < (xe - x) * C; ++i) if (src[i] != blank) { needed = true; break; }
            if (needed) std::memcpy(edit(tx, y / kTile).data() + ((std::size_t)(y % kTile) * kTile + x % kTile) * C, src, (std::size_t)(xe - x) * C);
            x = xe;
        }
}

template struct Tiled<4>;
template struct Tiled<1>;

// ---------------------------------------------------------------- coverage

std::uint8_t Coverage::at(int x, int y) const {
    if (x < box.x0 || y < box.y0 || x >= box.x1 || y >= box.y1) return 0;
    return a[(std::size_t)(y - box.y0) * box.w() + (x - box.x0)];
}

float signedArea(const Polygon& p) {
    double s = 0;
    for (std::size_t i = 0, n = p.size(); i < n; ++i) {
        const Pt& a = p[i];
        const Pt& b = p[(i + 1) % n];
        s += (double)a.x * b.y - (double)b.x * a.y;
    }
    return (float)(s / 2);
}

Polygon reversed(Polygon p) {
    std::reverse(p.begin(), p.end());
    return p;
}

Polygon ellipsePolygon(float cx, float cy, float rx, float ry, int segments) {
    if (segments <= 0) segments = std::clamp((int)(std::max(rx, ry) * 0.9f) + 12, 12, 256);
    Polygon p;
    p.reserve((std::size_t)segments);
    for (int i = 0; i < segments; ++i) {
        const double a = 2 * kPi * i / segments;
        p.push_back({cx + rx * (float)std::cos(a), cy + ry * (float)std::sin(a), 1});
    }
    return p;
}

Polygon rectPolygon(float x0, float y0, float x1, float y1) { return {{x0, y0, 1}, {x1, y0, 1}, {x1, y1, 1}, {x0, y1, 1}}; }

namespace {
struct Edge { float x0, y0, x1, y1; int dir; };
constexpr int kSub = 5;   // samples down each pixel
}

// Scanline fill with kSub rows per pixel and exact coverage across each span.
Coverage fill(const std::vector<Polygon>& polys, const IRect& clip) {
    Coverage c;
    std::vector<Edge> edges;
    float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
    for (const auto& p : polys) {
        const std::size_t n = p.size();
        if (n < 3) continue;
        for (std::size_t i = 0; i < n; ++i) {
            const Pt& a = p[i];
            const Pt& b = p[(i + 1) % n];
            if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(b.x) || !std::isfinite(b.y)) continue;
            minX = std::min({minX, a.x, b.x});
            maxX = std::max({maxX, a.x, b.x});
            minY = std::min({minY, a.y, b.y});
            maxY = std::max({maxY, a.y, b.y});
            if (a.y == b.y) continue;
            if (a.y < b.y) edges.push_back({a.x, a.y, b.x, b.y, 1});
            else edges.push_back({b.x, b.y, a.x, a.y, -1});
        }
    }
    if (edges.empty()) return c;
    IRect box{(int)std::floor(minX), (int)std::floor(minY), (int)std::ceil(maxX) + 1, (int)std::ceil(maxY) + 1};
    box = box.intersect(clip);
    if (box.empty()) return c;
    c.box = box;
    const int W = box.w();
    c.a.assign((std::size_t)W * box.h(), 0);
    std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.y0 < b.y0; });
    std::vector<float> acc((std::size_t)W + 2);
    std::vector<std::pair<float, int>> xs;
    std::vector<const Edge*> active;
    std::size_t next = 0;
    for (int y = box.y0; y < box.y1; ++y) {
        // Edges reaching this row.
        while (next < edges.size() && edges[next].y0 < y + 1) active.push_back(&edges[next++]);
        active.erase(std::remove_if(active.begin(), active.end(), [&](const Edge* e) { return e->y1 <= y; }), active.end());
        if (active.empty()) continue;
        std::fill(acc.begin(), acc.end(), 0.0f);
        bool any = false;
        for (int s = 0; s < kSub; ++s) {
            const float sy = y + (s + 0.5f) / kSub;
            xs.clear();
            for (const Edge* e : active)
                if (sy >= e->y0 && sy < e->y1) xs.push_back({e->x0 + (sy - e->y0) * (e->x1 - e->x0) / (e->y1 - e->y0), e->dir});
            if (xs.size() < 2) continue;
            std::sort(xs.begin(), xs.end());
            int wind = 0;
            for (std::size_t i = 0; i + 1 < xs.size(); ++i) {
                wind += xs[i].second;
                if (!wind) continue;
                float xa = std::max(xs[i].first, (float)box.x0), xb = std::min(xs[i + 1].first, (float)box.x1);
                if (xb <= xa) continue;
                any = true;
                xa -= box.x0;
                xb -= box.x0;
                const int ia = (int)xa, ib = (int)xb;
                const float w = 1.0f / kSub;
                if (ia == ib) { acc[(std::size_t)ia] += (xb - xa) * w; continue; }
                acc[(std::size_t)ia] += (ia + 1 - xa) * w;
                for (int k = ia + 1; k < ib; ++k) acc[(std::size_t)k] += w;
                if (ib < W) acc[(std::size_t)ib] += (xb - ib) * w;
            }
        }
        if (!any) continue;
        std::uint8_t* row = &c.a[(std::size_t)(y - box.y0) * W];
        for (int x = 0; x < W; ++x) row[x] = (std::uint8_t)std::lround(std::clamp(acc[(std::size_t)x], 0.0f, 1.0f) * 255);
    }
    return c;
}

std::vector<Polygon> strokeOutline(const std::vector<Pt>& pts, float width, bool usePressure) {
    std::vector<Polygon> out;
    auto radius = [&](const Pt& p) { return std::max(0.3f, width * (usePressure ? std::clamp(p.pressure, 0.0f, 1.0f) : 1.0f) / 2); };
    auto ccw = [](Polygon p) { if (signedArea(p) < 0) std::reverse(p.begin(), p.end()); return p; };
    for (std::size_t i = 0; i < pts.size(); ++i) {
        const Pt& p = pts[i];
        const float r = radius(p);
        out.push_back(ccw(ellipsePolygon(p.x, p.y, r, r, std::clamp((int)(r * 1.2f) + 8, 8, 64))));
        if (i + 1 == pts.size()) break;
        const Pt& q = pts[i + 1];
        const float dx = q.x - p.x, dy = q.y - p.y, len = std::hypot(dx, dy);
        if (len < 1e-4f) continue;
        const float nx = -dy / len, ny = dx / len, rq = radius(q);
        out.push_back(ccw({{p.x + nx * r, p.y + ny * r, 1}, {q.x + nx * rq, q.y + ny * rq, 1}, {q.x - nx * rq, q.y - ny * rq, 1}, {p.x - nx * r, p.y - ny * r, 1}}));
    }
    return out;
}

Coverage dilate(const Coverage& c, int radius, const IRect& clip) {
    if (c.empty() || radius <= 0) return c;
    Coverage o;
    o.box = c.box.grow(radius).intersect(clip);
    if (o.box.empty()) return o;
    const int W = o.box.w(), H = o.box.h();
    // Separable max: across, then down (a square halo, softened by the coverage's own edges).
    std::vector<std::uint8_t> tmp((std::size_t)W * H, 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            std::uint8_t m = 0;
            for (int k = -radius; k <= radius && m < 255; ++k) m = std::max(m, c.at(o.box.x0 + x + k, o.box.y0 + y));
            tmp[(std::size_t)y * W + x] = m;
        }
    o.a.assign((std::size_t)W * H, 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            std::uint8_t m = 0;
            for (int k = -radius; k <= radius && m < 255; ++k) {
                const int yy = y + k;
                if (yy >= 0 && yy < H) m = std::max(m, tmp[(std::size_t)yy * W + x]);
            }
            o.a[(std::size_t)y * W + x] = m;
        }
    return o;
}

void combine(Coverage& into, const Coverage& add) {
    if (add.empty()) return;
    if (into.empty()) { into = add; return; }
    Coverage o;
    o.box = into.box.unite(add.box);
    o.a.assign((std::size_t)o.box.w() * o.box.h(), 0);
    for (int y = o.box.y0; y < o.box.y1; ++y)
        for (int x = o.box.x0; x < o.box.x1; ++x) o.a[(std::size_t)(y - o.box.y0) * o.box.w() + (x - o.box.x0)] = std::max(into.at(x, y), add.at(x, y));
    into = std::move(o);
}

// ---------------------------------------------------------------- blend modes

const std::vector<std::pair<Blend, const char*>>& blendModes() {
    static const std::vector<std::pair<Blend, const char*>> m = {
        {Blend::Normal, "Normal"}, {Blend::Multiply, "Multiply"}, {Blend::Screen, "Screen"}, {Blend::Overlay, "Overlay"},
        {Blend::Darken, "Darken"}, {Blend::Lighten, "Lighten"}, {Blend::Add, "Add (glow)"}, {Blend::Difference, "Difference"},
        {Blend::SoftLight, "Soft light"}};
    return m;
}

const char* blendKey(Blend b) {
    switch (b) {
        case Blend::Normal: return "normal";
        case Blend::Multiply: return "multiply";
        case Blend::Screen: return "screen";
        case Blend::Overlay: return "overlay";
        case Blend::Darken: return "darken";
        case Blend::Lighten: return "lighten";
        case Blend::Add: return "add";
        case Blend::Difference: return "difference";
        case Blend::SoftLight: return "soft-light";
    }
    return "normal";
}

Blend blendFromKey(const std::string& k) {
    for (auto& [b, n] : blendModes()) { (void)n; if (k == blendKey(b)) return b; }
    return Blend::Normal;
}

static float blendChannel(Blend m, float cb, float cs) {
    switch (m) {
        case Blend::Normal: return cs;
        case Blend::Multiply: return cb * cs;
        case Blend::Screen: return cb + cs - cb * cs;
        case Blend::Overlay: return cb <= 0.5f ? 2 * cb * cs : 1 - 2 * (1 - cb) * (1 - cs);
        case Blend::Darken: return std::min(cb, cs);
        case Blend::Lighten: return std::max(cb, cs);
        case Blend::Add: return std::min(1.0f, cb + cs);
        case Blend::Difference: return std::fabs(cb - cs);
        case Blend::SoftLight: {
            if (cs <= 0.5f) return cb - (1 - 2 * cs) * cb * (1 - cb);
            const float d = cb <= 0.25f ? ((16 * cb - 12) * cb + 4) * cb : std::sqrt(cb);
            return cb + (2 * cs - 1) * (d - cb);
        }
    }
    return cs;
}

// dst and src premultiplied, 0..1; src already scaled by the layer's opacity and mask.
static inline void blendInto(float* d, const float* s, Blend m) {
    const float sa = s[3], da = d[3];
    if (sa <= 0) return;
    if (m == Blend::Normal || da <= 0) {
        for (int i = 0; i < 4; ++i) d[i] = s[i] + d[i] * (1 - sa);
        return;
    }
    for (int i = 0; i < 3; ++i) {
        const float cb = d[i] / da, cs = s[i] / sa;
        d[i] = (1 - sa) * d[i] + (1 - da) * s[i] + sa * da * std::clamp(blendChannel(m, cb, cs), 0.0f, 1.0f);
    }
    d[3] = sa + da - sa * da;
}

// ---------------------------------------------------------------- painting

static inline std::uint8_t to8(float v) { return (std::uint8_t)std::lround(std::clamp(v, 0.0f, 1.0f) * 255); }

static inline void paintPixel(std::uint8_t* px, Rgba col, float s, PaintMode mode, bool alphaLock) {
    float d[4] = {px[0] / 255.f, px[1] / 255.f, px[2] / 255.f, px[3] / 255.f};
    const float ca = col.a / 255.f * s;
    const float c[3] = {col.r / 255.f, col.g / 255.f, col.b / 255.f};
    if (mode == PaintMode::Erase) {
        for (float& v : d) v *= 1 - s;
    } else if (alphaLock) {
        // Recolour what's there, keeping its alpha.
        for (int i = 0; i < 3; ++i) d[i] = d[i] * (1 - ca) + c[i] * d[3] * ca;
    } else if (mode == PaintMode::Behind) {
        for (int i = 0; i < 3; ++i) d[i] += c[i] * ca * (1 - d[3]);
        d[3] += ca * (1 - d[3]);
    } else {
        for (int i = 0; i < 3; ++i) d[i] = c[i] * ca + d[i] * (1 - ca);
        d[3] = ca + d[3] * (1 - ca);
    }
    for (int i = 0; i < 4; ++i) px[i] = to8(d[i]);
}

IRect paint(Pixels& px, const Coverage& cov, Rgba colour, float opacity, PaintMode mode, const Mask* selection, bool alphaLock) {
    const IRect r = cov.box.intersect({0, 0, px.w, px.h});
    if (r.empty()) return {};
    IRect changed;
    for (int y = r.y0; y < r.y1; ++y)
        for (int x = r.x0; x < r.x1; ++x) {
            float s = cov.at(x, y) / 255.f * opacity;
            if (selection) { const std::uint8_t* m = selection->at(x, y); s *= m ? *m / 255.f : 0.f; }
            if (s <= 0.002f) continue;
            if ((mode == PaintMode::Erase || alphaLock) && !px.at(x, y)) continue;   // nothing there to erase or recolour
            paintPixel(px.editPixel(x, y), colour, s, mode, alphaLock);
            changed = changed.unite({x, y, x + 1, y + 1});
        }
    return changed;
}

IRect paintMask(Mask& m, const Coverage& cov, std::uint8_t value, float opacity, const Mask* selection) {
    const IRect r = cov.box.intersect({0, 0, m.w, m.h});
    if (r.empty()) return {};
    IRect changed;
    for (int y = r.y0; y < r.y1; ++y)
        for (int x = r.x0; x < r.x1; ++x) {
            float s = cov.at(x, y) / 255.f * opacity;
            if (selection) { const std::uint8_t* sm = selection->at(x, y); s *= sm ? *sm / 255.f : 0.f; }
            if (s <= 0.002f) continue;
            const std::uint8_t* cur = m.at(x, y);
            const float before = (cur ? *cur : m.blank) / 255.f;
            const std::uint8_t v = to8(before + (value / 255.f - before) * s);
            if (!cur && v == m.blank) continue;
            *m.editPixel(x, y) = v;
            changed = changed.unite({x, y, x + 1, y + 1});
        }
    return changed;
}

// ---------------------------------------------------------------- the document

Document newDocument(int w, int h, Rgba paper, bool map) {
    Document d;
    d.w = std::clamp(w, 1, kMaxSide);
    d.h = std::clamp(h, 1, kMaxSide);
    d.paper = paper;
    d.map = map;
    d.selection.resize(d.w, d.h, 0);
    addLayer(d, Layer::Kind::Raster, map ? "Land" : "Layer 1");
    return d;
}

Layer& addLayer(Document& d, Layer::Kind kind, const std::string& name, int at) {
    Layer l;
    l.id = d.nextId++;
    l.kind = kind;
    l.name = name.empty() ? (kind == Layer::Kind::Vector ? "Shapes " : "Layer ") + std::to_string(l.id) : name;
    l.pixels.resize(d.w, d.h, 0);
    l.mask.resize(d.w, d.h, 255);
    if (at < 0 || at > (int)d.layers.size()) at = (int)d.layers.size();
    d.layers.insert(d.layers.begin() + at, std::move(l));
    return d.layers[(std::size_t)at];
}

int layerIndex(const Document& d, std::uint32_t id) {
    for (std::size_t i = 0; i < d.layers.size(); ++i) if (d.layers[i].id == id) return (int)i;
    return -1;
}

Layer* layerById(Document& d, std::uint32_t id) {
    const int i = layerIndex(d, id);
    return i < 0 ? nullptr : &d.layers[(std::size_t)i];
}

Layer& duplicateLayer(Document& d, int index) {
    Layer copy = d.layers[(std::size_t)index];
    copy.id = d.nextId++;
    copy.name += " copy";
    d.layers.insert(d.layers.begin() + index + 1, std::move(copy));
    return d.layers[(std::size_t)index + 1];
}

void flattenVector(Layer& l, int w, int h) {
    if (l.kind != Layer::Kind::Vector) return;
    l.pixels.resize(w, h, 0);
    renderShapes(l.shapes, l.pixels, {255, 255, 255, 255}, {0, 0, w, h});
    l.shapes.clear();
    l.kind = Layer::Kind::Raster;
}

// The layer's own pixel (premultiplied, 0..1) with its opacity and mask applied.
static inline bool layerPixel(const Layer& l, const Pixels& px, int x, int y, float* s) {
    const std::uint8_t* p = px.at(x, y);
    if (!p || !p[3]) return false;
    float k = l.opacity;
    if (l.hasMask && l.maskOn) { const std::uint8_t* m = l.mask.at(x, y); k *= (m ? *m : 255) / 255.f; }
    if (k <= 0) return false;
    for (int i = 0; i < 4; ++i) s[i] = p[i] / 255.f * k;
    return true;
}

bool mergeDown(Document& d, int index) {
    if (index <= 0 || index >= (int)d.layers.size()) return false;
    Layer top = d.layers[(std::size_t)index];
    Layer& below = d.layers[(std::size_t)index - 1];
    if (top.kind == Layer::Kind::Vector) flattenVector(top, d.w, d.h);
    if (below.kind == Layer::Kind::Vector) flattenVector(below, d.w, d.h);
    // The layer below takes its own mask into its pixels first, so the merged result shows as it did.
    if (below.hasMask) {
        for (int y = 0; y < d.h; ++y)
            for (int x = 0; x < d.w; ++x) {
                const std::uint8_t* m = below.mask.at(x, y);
                if (!below.maskOn || !m || *m == 255 || !below.pixels.at(x, y)) continue;
                std::uint8_t* p = below.pixels.editPixel(x, y);
                for (int i = 0; i < 4; ++i) p[i] = (std::uint8_t)(p[i] * *m / 255);
            }
        below.hasMask = false;
        below.mask.clear();
    }
    if (top.visible)
        for (int ty = 0; ty < top.pixels.th; ++ty)
            for (int tx = 0; tx < top.pixels.tw; ++tx) {
                if (!top.pixels.tileAt(tx, ty)) continue;
                for (int y = ty * kTile; y < std::min(d.h, (ty + 1) * kTile); ++y)
                    for (int x = tx * kTile; x < std::min(d.w, (tx + 1) * kTile); ++x) {
                        float s[4];
                        if (!layerPixel(top, top.pixels, x, y, s)) continue;
                        const std::uint8_t* b = below.pixels.at(x, y);
                        float dd[4] = {0, 0, 0, 0};
                        if (b) for (int i = 0; i < 4; ++i) dd[i] = b[i] / 255.f;
                        blendInto(dd, s, top.blend);
                        std::uint8_t* o = below.pixels.editPixel(x, y);
                        for (int i = 0; i < 4; ++i) o[i] = to8(dd[i]);
                    }
            }
    d.layers.erase(d.layers.begin() + index);
    return true;
}

void resizeCanvas(Document& d, int w, int h, int ox, int oy) {
    w = std::clamp(w, 1, kMaxSide);
    h = std::clamp(h, 1, kMaxSide);
    const IRect src{std::max(0, -ox), std::max(0, -oy), std::min(d.w, w - ox), std::min(d.h, h - oy)};
    std::vector<std::uint8_t> buf;
    for (auto& l : d.layers) {
        Pixels np;
        np.resize(w, h, 0);
        Mask nm;
        nm.resize(w, h, 255);
        if (!src.empty()) {
            l.pixels.read(src, buf);
            np.write({src.x0 + ox, src.y0 + oy, src.x1 + ox, src.y1 + oy}, buf.data());
            if (l.hasMask) {
                l.mask.read(src, buf);
                nm.write({src.x0 + ox, src.y0 + oy, src.x1 + ox, src.y1 + oy}, buf.data());
            }
        }
        l.pixels = std::move(np);
        l.mask = std::move(nm);
        for (auto& s : l.shapes) for (auto& p : s.pts) { p.x += ox; p.y += oy; }
    }
    d.w = w;
    d.h = h;
    d.selection.resize(w, h, 0);
    d.hasSelection = false;
}

// ---------------------------------------------------------------- selections

void select(Document& d, const Coverage& cov, SelectOp op) {
    if (!d.selection.sized() || d.selection.w != d.w || d.selection.h != d.h) d.selection.resize(d.w, d.h, 0);
    if (op == SelectOp::Replace || !d.hasSelection) {
        if (op == SelectOp::Subtract) return;
        d.selection.clear();
        op = SelectOp::Add;
    }
    const IRect r = cov.box.intersect({0, 0, d.w, d.h});
    for (int y = r.y0; y < r.y1; ++y)
        for (int x = r.x0; x < r.x1; ++x) {
            const std::uint8_t c = cov.at(x, y);
            if (!c) continue;
            const std::uint8_t* cur = d.selection.at(x, y);
            const int v = cur ? *cur : 0;
            const int nv = op == SelectOp::Add ? std::max(v, (int)c) : v * (255 - c) / 255;
            if (nv == v) continue;
            *d.selection.editPixel(x, y) = (std::uint8_t)nv;
        }
    d.selection.compact();
    d.hasSelection = !selectionBounds(d).empty();
}

void selectAll(Document& d) {
    d.selection.resize(d.w, d.h, 0);
    for (int ty = 0; ty < d.selection.th; ++ty)
        for (int tx = 0; tx < d.selection.tw; ++tx) d.selection.edit(tx, ty).fill(255);
    d.hasSelection = true;
}

void selectNone(Document& d) {
    d.selection.resize(d.w, d.h, 0);
    d.hasSelection = false;
}

void invertSelection(Document& d) {
    if (!d.hasSelection) { selectAll(d); return; }
    for (int ty = 0; ty < d.selection.th; ++ty)
        for (int tx = 0; tx < d.selection.tw; ++tx) {
            auto& t = d.selection.edit(tx, ty);
            for (auto& v : t) v = (std::uint8_t)(255 - v);
        }
    d.selection.compact();
    d.hasSelection = !selectionBounds(d).empty();
}

IRect selectionBounds(const Document& d) {
    IRect r;
    if (!d.selection.sized()) return r;
    for (int ty = 0; ty < d.selection.th; ++ty)
        for (int tx = 0; tx < d.selection.tw; ++tx) {
            const auto* t = d.selection.tileAt(tx, ty);
            if (!t) continue;
            for (int y = 0; y < kTile; ++y)
                for (int x = 0; x < kTile; ++x)
                    if ((*t)[(std::size_t)y * kTile + x]) {
                        const int gx = tx * kTile + x, gy = ty * kTile + y;
                        if (gx < d.w && gy < d.h) r = r.unite({gx, gy, gx + 1, gy + 1});
                    }
        }
    return r;
}

Coverage floodArea(const Document& d, int layer, int x0, int y0, int tolerance, bool sampleAll) {
    Coverage c;
    if (x0 < 0 || y0 < 0 || x0 >= d.w || y0 >= d.h) return c;
    // The colours to compare (straight RGBA).
    std::vector<std::uint8_t> src;
    if (sampleAll || layer < 0 || layer >= (int)d.layers.size()) composite(d, {0, 0, d.w, d.h}, src);
    else {
        const Layer& l = d.layers[(std::size_t)layer];
        if (l.kind == Layer::Kind::Vector) {
            Pixels p;
            p.resize(d.w, d.h, 0);
            renderShapes(l.shapes, p, d.paper, {0, 0, d.w, d.h});
            p.read({0, 0, d.w, d.h}, src);
        } else l.pixels.read({0, 0, d.w, d.h}, src);
    }
    auto px = [&](int x, int y) { return &src[((std::size_t)y * d.w + x) * 4]; };
    const std::uint8_t* seed = px(x0, y0);
    const std::uint8_t sr = seed[0], sg = seed[1], sb = seed[2], sa = seed[3];
    auto similar = [&](int x, int y) {
        const std::uint8_t* p = px(x, y);
        return std::abs(p[0] - sr) <= tolerance && std::abs(p[1] - sg) <= tolerance && std::abs(p[2] - sb) <= tolerance && std::abs(p[3] - sa) <= tolerance;
    };
    std::vector<std::uint8_t> in((std::size_t)d.w * d.h, 0);
    std::deque<std::pair<int, int>> q;
    q.push_back({x0, y0});
    in[(std::size_t)y0 * d.w + x0] = 1;
    int minX = x0, maxX = x0, minY = y0, maxY = y0;
    while (!q.empty()) {
        auto [x, y] = q.front();
        q.pop_front();
        minX = std::min(minX, x); maxX = std::max(maxX, x); minY = std::min(minY, y); maxY = std::max(maxY, y);
        const int nb[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
        for (auto& n : nb) {
            if (n[0] < 0 || n[1] < 0 || n[0] >= d.w || n[1] >= d.h) continue;
            std::uint8_t& v = in[(std::size_t)n[1] * d.w + n[0]];
            if (v || !similar(n[0], n[1])) continue;
            v = 1;
            q.push_back({n[0], n[1]});
        }
    }
    c.box = {minX, minY, maxX + 1, maxY + 1};
    c.a.assign((std::size_t)c.box.w() * c.box.h(), 0);
    for (int y = minY; y <= maxY; ++y)
        for (int x = minX; x <= maxX; ++x)
            if (in[(std::size_t)y * d.w + x]) c.a[(std::size_t)(y - minY) * c.box.w() + (x - minX)] = 255;
    // One pixel more, so the fill tucks under anti-aliased line edges instead of leaving a light fringe.
    return dilate(c, 1, {0, 0, d.w, d.h});
}

IRect moveSelection(Document& d, int li, int dx, int dy) {
    if (li < 0 || li >= (int)d.layers.size() || (!dx && !dy)) return {};
    Layer& l = d.layers[(std::size_t)li];
    if (l.kind == Layer::Kind::Vector) {
        IRect r;
        for (auto& s : l.shapes) {
            r = r.unite(s.bounds());
            for (auto& p : s.pts) { p.x += dx; p.y += dy; }
            r = r.unite(s.bounds());
        }
        return r.intersect({0, 0, d.w, d.h});
    }
    const IRect all{0, 0, d.w, d.h};
    const IRect from = d.hasSelection ? selectionBounds(d) : all;
    if (from.empty()) return {};
    std::vector<std::uint8_t> buf;
    l.pixels.read(from, buf);
    std::vector<std::uint8_t> sel;
    if (d.hasSelection) d.selection.read(from, sel);
    // Cut: what's selected leaves.
    std::vector<std::uint8_t> keep = buf;
    for (std::size_t i = 0, n = (std::size_t)from.w() * from.h(); i < n; ++i) {
        const float s = d.hasSelection ? sel[i] / 255.f : 1.f;
        for (int k = 0; k < 4; ++k) {
            keep[i * 4 + k] = (std::uint8_t)std::lround(buf[i * 4 + k] * (1 - s));
            buf[i * 4 + k] = (std::uint8_t)std::lround(buf[i * 4 + k] * s);
        }
    }
    l.pixels.write(from, keep.data());
    // Paste it at its new place, over what's there.
    const IRect to{from.x0 + dx, from.y0 + dy, from.x1 + dx, from.y1 + dy};
    for (int y = std::max(0, to.y0); y < std::min(d.h, to.y1); ++y)
        for (int x = std::max(0, to.x0); x < std::min(d.w, to.x1); ++x) {
            const std::uint8_t* s = &buf[((std::size_t)(y - to.y0) * from.w() + (x - to.x0)) * 4];
            if (!s[3]) continue;
            std::uint8_t* p = l.pixels.editPixel(x, y);
            const float sa = s[3] / 255.f;
            for (int k = 0; k < 4; ++k) p[k] = to8(s[k] / 255.f + p[k] / 255.f * (1 - sa));
        }
    l.pixels.compact();
    if (d.hasSelection) {
        Mask moved;
        moved.resize(d.w, d.h, 0);
        moved.write(to, sel.data());
        d.selection = std::move(moved);
        d.hasSelection = !selectionBounds(d).empty();
    }
    return from.unite(to).intersect(all);
}

IRect clearSelection(Document& d, int li) {
    if (li < 0 || li >= (int)d.layers.size()) return {};
    Layer& l = d.layers[(std::size_t)li];
    if (l.kind != Layer::Kind::Raster) return {};
    if (!d.hasSelection) {
        l.pixels.clear();
        return {0, 0, d.w, d.h};
    }
    Coverage all;
    all.box = {0, 0, d.w, d.h};
    all.a.assign((std::size_t)d.w * d.h, 255);
    const IRect r = paint(l.pixels, all, {0, 0, 0, 255}, 1, PaintMode::Erase, &d.selection);
    l.pixels.compact();
    return r;
}

IRect fillSelection(Document& d, int li, Rgba colour) {
    if (li < 0 || li >= (int)d.layers.size()) return {};
    Layer& l = d.layers[(std::size_t)li];
    if (l.kind != Layer::Kind::Raster) return {};
    Coverage all;
    all.box = d.hasSelection ? selectionBounds(d) : IRect{0, 0, d.w, d.h};
    all.a.assign((std::size_t)all.box.w() * all.box.h(), 255);
    return paint(l.pixels, all, colour, 1, PaintMode::Normal, d.hasSelection ? &d.selection : nullptr, l.alphaLock);
}

// ---------------------------------------------------------------- the composite

std::size_t shapesVersion(const std::vector<Shape>& shapes) {
    // A hash of everything that changes how they look.
    std::size_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, std::size_t n) {
        const auto* b = static_cast<const std::uint8_t*>(p);
        for (std::size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
    };
    for (const auto& s : shapes) {
        mix(&s.kind, sizeof s.kind);
        for (const auto& p : s.pts) { mix(&p.x, 4); mix(&p.y, 4); mix(&p.pressure, 4); }
        mix(&s.stroke, 4);
        mix(&s.fill, 4);
        mix(&s.width, 4);
        mix(s.text.data(), s.text.size());
        mix(s.font.data(), s.font.size());
        mix(&s.size, 4);
        mix(&s.halo, 1);
        mix(&s.divisions, 4);
        h ^= 0x9e37;
    }
    return h ^ shapes.size();
}

void updateCaches(const Document& d, std::vector<VectorCache>& caches) {
    std::vector<VectorCache> out;
    for (const auto& l : d.layers) {
        if (l.kind != Layer::Kind::Vector) continue;
        const std::size_t v = shapesVersion(l.shapes) ^ ((std::size_t)d.w << 20) ^ (std::size_t)d.h ^ (std::size_t)d.paper.r << 8;
        auto it = std::find_if(caches.begin(), caches.end(), [&](const VectorCache& c) { return c.layer == l.id; });
        if (it != caches.end() && it->version == v && it->pixels.w == d.w && it->pixels.h == d.h) { out.push_back(std::move(*it)); continue; }
        VectorCache c;
        c.layer = l.id;
        c.version = v;
        c.pixels.resize(d.w, d.h, 0);
        renderShapes(l.shapes, c.pixels, d.paper, {0, 0, d.w, d.h});
        out.push_back(std::move(c));
    }
    caches = std::move(out);
}

void composite(const Document& d, const IRect& rIn, std::vector<std::uint8_t>& rgba, const std::vector<VectorCache>* caches) {
    const IRect r = rIn.intersect({0, 0, d.w, d.h});
    rgba.assign((std::size_t)std::max(0, rIn.w()) * std::max(0, rIn.h()) * 4, 0);
    if (r.empty()) return;
    const int W = r.w(), H = r.h();
    std::vector<float> acc((std::size_t)W * H * 4, 0.f);
    if (d.paper.a) {
        const float pa = d.paper.a / 255.f;
        const float pc[4] = {d.paper.r / 255.f * pa, d.paper.g / 255.f * pa, d.paper.b / 255.f * pa, pa};
        for (std::size_t i = 0; i < (std::size_t)W * H; ++i) std::memcpy(&acc[i * 4], pc, sizeof pc);
    }
    for (const auto& l : d.layers) {
        if (!l.visible || l.opacity <= 0) continue;
        const Pixels* px = &l.pixels;
        Pixels drawn;
        if (l.kind == Layer::Kind::Vector) {
            const VectorCache* c = nullptr;
            if (caches)
                for (const auto& vc : *caches) if (vc.layer == l.id && vc.pixels.w == d.w) c = &vc;
            if (c) px = &c->pixels;
            else {
                drawn.resize(d.w, d.h, 0);
                renderShapes(l.shapes, drawn, d.paper, r);
                px = &drawn;
            }
        }
        for (int y = r.y0; y < r.y1; ++y) {
            if (!px->tiles.empty()) {
                // Skip whole tile rows quickly when the layer is empty there.
                bool any = false;
                for (int tx = r.x0 / kTile; tx <= (r.x1 - 1) / kTile && !any; ++tx) any = px->tileAt(tx, y / kTile) != nullptr;
                if (!any) continue;
            }
            for (int x = r.x0; x < r.x1; ++x) {
                float s[4];
                if (!layerPixel(l, *px, x, y, s)) continue;
                blendInto(&acc[((std::size_t)(y - r.y0) * W + (x - r.x0)) * 4], s, l.blend);
            }
        }
    }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const float* a = &acc[((std::size_t)y * W + x) * 4];
            std::uint8_t* o = &rgba[((std::size_t)(y + r.y0 - rIn.y0) * rIn.w() + (x + r.x0 - rIn.x0)) * 4];
            if (a[3] <= 0) continue;
            for (int i = 0; i < 3; ++i) o[i] = to8(a[i] / a[3]);
            o[3] = to8(a[3]);
        }
}

Rgba sample(const Document& d, int x, int y, const std::vector<VectorCache>* caches) {
    std::vector<std::uint8_t> px;
    composite(d, {x, y, x + 1, y + 1}, px, caches);
    if (px.size() < 4) return {};
    return {px[0], px[1], px[2], px[3]};
}

// ---------------------------------------------------------------- undo

void History::push(const Document& before, const std::string& what) {
    undo_.push_back({before, what});
    redo_.clear();
}

bool History::undo(Document& d) {
    if (undo_.empty()) return false;
    redo_.push_back({d, undo_.back().what});
    d = std::move(undo_.back().doc);
    undo_.pop_back();
    return true;
}

bool History::redo(Document& d) {
    if (redo_.empty()) return false;
    undo_.push_back({d, redo_.back().what});
    d = std::move(redo_.back().doc);
    redo_.pop_back();
    return true;
}

std::size_t History::bytes(const Document& d) const {
    std::set<const void*> live, held;
    for (const auto& l : d.layers) {
        for (const auto& t : l.pixels.tiles) if (t) live.insert(t.get());
        for (const auto& t : l.mask.tiles) if (t) live.insert(t.get());
    }
    std::size_t n = 0;
    auto count = [&](const Document& s) {
        for (const auto& l : s.layers) {
            for (const auto& t : l.pixels.tiles) if (t && !live.count(t.get()) && held.insert(t.get()).second) n += sizeof(Pixels::Tile);
            for (const auto& t : l.mask.tiles) if (t && !live.count(t.get()) && held.insert(t.get()).second) n += sizeof(Mask::Tile);
        }
    };
    for (const auto& s : undo_) count(s.doc);
    for (const auto& s : redo_) count(s.doc);
    return n;
}

}  // namespace draw
