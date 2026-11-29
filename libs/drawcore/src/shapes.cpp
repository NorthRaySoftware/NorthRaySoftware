// NorthRay Drawing's vector shapes (lines, boxes, ellipses, strokes, curved labels, compass roses, scale bars) and the
// text they use, read from font files with FreeType.
#include "draw/draw.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>

namespace draw {

namespace {
constexpr float kPi = 3.14159265f;

struct KindKey { Shape::Kind k; const char* key; };
const KindKey kKinds[] = {{Shape::Kind::Line, "line"},       {Shape::Kind::Rect, "rect"},       {Shape::Kind::Ellipse, "ellipse"},
                          {Shape::Kind::Stroke, "stroke"},   {Shape::Kind::Polygon, "polygon"}, {Shape::Kind::Label, "label"},
                          {Shape::Kind::Compass, "compass"}, {Shape::Kind::ScaleBar, "scale-bar"}};

std::vector<Pt> closedPath(const Polygon& p) {
    std::vector<Pt> q = p;
    if (!q.empty()) q.push_back(q.front());
    return q;
}

// ---- fonts

std::mutex g_ftMutex;
FT_Library g_ft = nullptr;
std::map<std::string, FT_Face> g_faces;
std::vector<std::string> g_fallbacks;

FT_Face face(const std::string& file) {
    if (!g_ft && FT_Init_FreeType(&g_ft)) return nullptr;
    if (file.empty()) return nullptr;
    auto it = g_faces.find(file);
    if (it != g_faces.end()) return it->second;
    FT_Face f = nullptr;
    if (FT_New_Face(g_ft, file.c_str(), 0, &f)) f = nullptr;
    g_faces[file] = f;
    return f;
}

std::uint32_t nextCodepoint(const std::string& s, std::size_t& i) {
    const unsigned char c = (unsigned char)s[i++];
    if (c < 0x80) return c;
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    std::uint32_t cp = c & (0x3F >> extra);
    while (extra-- > 0 && i < s.size()) cp = (cp << 6) | ((unsigned char)s[i++] & 0x3F);
    return cp;
}

struct OutlineSink {
    std::vector<Polygon> polys;
    Polygon cur;
    Pt last;
    float scale = 1.0f / 64;
    Pt pt(const FT_Vector* v) const { return {v->x * scale, -v->y * scale, 1}; }   // FreeType's y goes up
    void close() { if (cur.size() >= 3) polys.push_back(cur); cur.clear(); }
};

int moveTo(const FT_Vector* to, void* u) {
    auto* s = static_cast<OutlineSink*>(u);
    s->close();
    s->last = s->pt(to);
    s->cur.push_back(s->last);
    return 0;
}
int lineTo(const FT_Vector* to, void* u) {
    auto* s = static_cast<OutlineSink*>(u);
    s->last = s->pt(to);
    s->cur.push_back(s->last);
    return 0;
}
int conicTo(const FT_Vector* c, const FT_Vector* to, void* u) {
    auto* s = static_cast<OutlineSink*>(u);
    const Pt a = s->last, b = s->pt(c), e = s->pt(to);
    for (int i = 1; i <= 8; ++i) {
        const float t = i / 8.f, m = 1 - t;
        s->cur.push_back({m * m * a.x + 2 * m * t * b.x + t * t * e.x, m * m * a.y + 2 * m * t * b.y + t * t * e.y, 1});
    }
    s->last = e;
    return 0;
}
int cubicTo(const FT_Vector* c1, const FT_Vector* c2, const FT_Vector* to, void* u) {
    auto* s = static_cast<OutlineSink*>(u);
    const Pt a = s->last, b = s->pt(c1), c = s->pt(c2), e = s->pt(to);
    for (int i = 1; i <= 10; ++i) {
        const float t = i / 10.f, m = 1 - t;
        s->cur.push_back({m * m * m * a.x + 3 * m * m * t * b.x + 3 * m * t * t * c.x + t * t * t * e.x,
                          m * m * m * a.y + 3 * m * m * t * b.y + 3 * m * t * t * c.y + t * t * t * e.y, 1});
    }
    s->last = e;
    return 0;
}

// Arc length helpers for a path.
struct PathWalk {
    std::vector<Pt> p;
    std::vector<float> s;   // distance at each point
    explicit PathWalk(std::vector<Pt> path) : p(std::move(path)) {
        s.resize(p.size(), 0);
        for (std::size_t i = 1; i < p.size(); ++i) s[i] = s[i - 1] + std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
    }
    float length() const { return s.empty() ? 0 : s.back(); }
    // The point and direction at distance d (beyond the ends, carrying straight on).
    void at(float d, float& x, float& y, float& ang) const {
        if (p.size() < 2) { x = p.empty() ? 0 : p[0].x; y = p.empty() ? 0 : p[0].y; ang = 0; return; }
        std::size_t i = 1;
        while (i + 1 < p.size() && s[i] < d) ++i;
        // Skip zero-length pieces.
        std::size_t a = i - 1;
        while (a > 0 && s[i] - s[a] < 1e-4f) --a;
        const float seg = std::max(1e-4f, s[i] - s[a]);
        const float t = (d - s[a]) / seg;
        x = p[a].x + (p[i].x - p[a].x) * t;
        y = p[a].y + (p[i].y - p[a].y) * t;
        // A smoother turn: the direction over a little more of the path.
        ang = std::atan2(p[i].y - p[a].y, p[i].x - p[a].x);
    }
};

void paintPolys(Pixels& out, const std::vector<Polygon>& polys, Rgba colour, const IRect& area) {
    if (polys.empty() || colour.a == 0) return;
    paint(out, fill(polys, area), colour, 1, PaintMode::Normal);
}

// The 8 points of a compass rose, with N above.
void drawCompass(const Shape& s, Pixels& out, Rgba paper, const IRect& area) {
    if (s.pts.size() < 2) return;
    const Pt c = s.pts[0];
    const float R = std::max(8.0f, std::hypot(s.pts[1].x - c.x, s.pts[1].y - c.y));
    const float lw = std::max(1.0f, s.width * 0.5f);
    std::vector<Polygon> ink, light;
    for (int i = 0; i < 8; ++i) {
        const float a = -kPi / 2 + i * kPi / 4;
        const float len = (i % 2 == 0) ? R : R * 0.55f, half = R * (i % 2 == 0 ? 0.13f : 0.09f);
        const Pt tip{c.x + std::cos(a) * len, c.y + std::sin(a) * len, 1};
        const Pt l{c.x + std::cos(a - kPi / 2) * half, c.y + std::sin(a - kPi / 2) * half, 1};
        const Pt r{c.x + std::cos(a + kPi / 2) * half, c.y + std::sin(a + kPi / 2) * half, 1};
        // Each point is two halves: one dark, one light, as on old charts.
        ink.push_back({c, l, tip});
        light.push_back({c, tip, r});
    }
    // Diagonals behind, then the main points.
    std::vector<Polygon> outline;
    for (int i = 0; i < 8; ++i) {
        const auto o = strokeOutline(closedPath(light[(std::size_t)i]), lw);
        outline.insert(outline.end(), o.begin(), o.end());
        const auto o2 = strokeOutline(closedPath(ink[(std::size_t)i]), lw);
        outline.insert(outline.end(), o2.begin(), o2.end());
    }
    Rgba lightCol = paper.a ? paper : Rgba{255, 255, 255, 255};
    const auto ring = strokeOutline(closedPath(ellipsePolygon(c.x, c.y, R * 0.62f, R * 0.62f)), lw);
    paintPolys(out, ring, s.stroke, area);
    paintPolys(out, light, lightCol, area);
    paintPolys(out, ink, s.stroke, area);
    paintPolys(out, outline, s.stroke, area);
    // N
    const TextShape t = textShape(s.font, "N", std::max(10.0f, R * 0.32f));
    if (!t.glyphs.empty()) {
        std::vector<Polygon> n;
        const float ox = c.x - t.width / 2, oy = c.y - R - R * 0.1f;
        for (const auto& g : t.glyphs)
            for (const auto& p : g) {
                Polygon q;
                for (const Pt& v : p) q.push_back({v.x + ox, v.y + oy, 1});
                n.push_back(q);
            }
        paintPolys(out, n, s.stroke, area);
    }
}

void drawScaleBar(const Shape& s, Pixels& out, Rgba paper, const IRect& area) {
    if (s.pts.size() < 2) return;
    const Pt a = s.pts[0], b = s.pts[1];
    const float len = std::hypot(b.x - a.x, b.y - a.y);
    if (len < 4) return;
    const float ux = (b.x - a.x) / len, uy = (b.y - a.y) / len, nx = -uy, ny = ux;
    const float h = std::max(5.0f, s.size * 0.35f);
    const int n = std::clamp(s.divisions, 1, 20);
    const Rgba lightCol = paper.a ? paper : Rgba{255, 255, 255, 255};
    std::vector<Polygon> dark, light, edges;
    for (int i = 0; i < n; ++i) {
        const float t0 = len * i / n, t1 = len * (i + 1) / n;
        const Polygon box{{a.x + ux * t0, a.y + uy * t0, 1}, {a.x + ux * t1, a.y + uy * t1, 1},
                          {a.x + ux * t1 - nx * h, a.y + uy * t1 - ny * h, 1}, {a.x + ux * t0 - nx * h, a.y + uy * t0 - ny * h, 1}};
        (i % 2 ? light : dark).push_back(box);
        const auto o = strokeOutline(closedPath(box), std::max(1.0f, s.width * 0.4f));
        edges.insert(edges.end(), o.begin(), o.end());
    }
    paintPolys(out, light, lightCol, area);
    paintPolys(out, dark, s.stroke, area);
    paintPolys(out, edges, s.stroke, area);
    // "0" at the start and the length at the end, above the bar.
    auto label = [&](const std::string& text, float at, bool centred) {
        const TextShape t = textShape(s.font, text, std::max(8.0f, s.size * 0.6f));
        if (t.glyphs.empty()) return;
        const float px = a.x + ux * at - nx * (h + s.size * 0.2f), py = a.y + uy * at - ny * (h + s.size * 0.2f);
        std::vector<Polygon> polys;
        const float ang = std::atan2(uy, ux), ca = std::cos(ang), sa = std::sin(ang);
        const float shift = centred ? -t.width / 2 : 0;
        for (const auto& g : t.glyphs)
            for (const auto& p : g) {
                Polygon q;
                for (const Pt& v : p) {
                    const float x = v.x + shift, y = v.y;
                    q.push_back({px + x * ca - y * sa, py + x * sa + y * ca, 1});
                }
                polys.push_back(q);
            }
        paintPolys(out, polys, s.stroke, area);
    };
    label("0", 0, true);
    label(s.text.empty() ? std::string("100 miles") : s.text, len, true);
}
}  // namespace

void setFallbackFonts(const std::vector<std::string>& files) {
    std::lock_guard<std::mutex> lock(g_ftMutex);
    g_fallbacks = files;
}

TextShape textShape(const std::string& fontFile, const std::string& text, float size) {
    std::lock_guard<std::mutex> lock(g_ftMutex);
    TextShape t;
    FT_Face f = face(fontFile);
    for (std::size_t i = 0; !f && i < g_fallbacks.size(); ++i) f = face(g_fallbacks[i]);
    if (!f || size <= 0) return t;
    if (FT_Set_Char_Size(f, 0, (FT_F26Dot6)std::lround(std::min(size, 2000.0f) * 64), 72, 72)) return t;
    FT_Outline_Funcs funcs{};
    funcs.move_to = moveTo;
    funcs.line_to = lineTo;
    funcs.conic_to = conicTo;
    funcs.cubic_to = cubicTo;
    float x = 0;
    FT_UInt prev = 0;
    for (std::size_t i = 0; i < text.size() && t.glyphs.size() < 400;) {
        const std::uint32_t cp = nextCodepoint(text, i);
        const FT_UInt gi = FT_Get_Char_Index(f, cp);
        if (FT_HAS_KERNING(f) && prev && gi) {
            FT_Vector k;
            if (!FT_Get_Kerning(f, prev, gi, FT_KERNING_UNFITTED, &k)) x += k.x / 64.f;
        }
        prev = gi;
        std::vector<Polygon> polys;
        float adv = size * 0.3f;
        if (!FT_Load_Glyph(f, gi, FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING) && f->glyph->format == FT_GLYPH_FORMAT_OUTLINE) {
            OutlineSink sink;
            FT_Outline_Decompose(&f->glyph->outline, &funcs, &sink);
            sink.close();
            for (auto& p : sink.polys) for (auto& v : p) v.x += x;
            polys = std::move(sink.polys);
            adv = f->glyph->advance.x / 64.f;
        }
        t.glyphs.push_back(std::move(polys));
        t.advances.push_back(adv);
        x += adv;
    }
    t.width = x;
    return t;
}

std::vector<Polygon> textOnPath(const TextShape& t, const std::vector<Pt>& pathIn) {
    std::vector<Polygon> out;
    if (t.glyphs.empty() || pathIn.empty()) return out;
    std::vector<Pt> path = pathIn;
    // Text always reads left to right: a path drawn the other way is turned round.
    if (path.size() >= 2 && path.back().x < path.front().x) std::reverse(path.begin(), path.end());
    if (path.size() == 1) path.push_back({path[0].x + t.width, path[0].y, 1});
    const PathWalk walk(path);
    const float start = (walk.length() - t.width) / 2;
    // Centred on the line: the baseline sits a third of the text's height below it.
    float height = 0;
    for (const auto& g : t.glyphs) for (const auto& p : g) for (const Pt& v : p) height = std::max(height, -v.y);
    const float drop = height * 0.4f;
    float x0 = 0;
    for (std::size_t i = 0; i < t.glyphs.size(); ++i) {
        const float adv = i < t.advances.size() ? t.advances[i] : 0;
        const float mid = x0 + adv / 2;
        float px, py, ang;
        walk.at(start + mid, px, py, ang);
        const float ca = std::cos(ang), sa = std::sin(ang);
        for (const auto& p : t.glyphs[i]) {
            Polygon q;
            q.reserve(p.size());
            for (const Pt& v : p) {
                const float lx = v.x - mid, ly = v.y + drop;
                q.push_back({px + lx * ca - ly * sa, py + lx * sa + ly * ca, 1});
            }
            out.push_back(std::move(q));
        }
        x0 += adv;
    }
    return out;
}

const char* shapeKey(Shape::Kind k) {
    for (const auto& s : kKinds) if (s.k == k) return s.key;
    return "line";
}
Shape::Kind shapeFromKey(const std::string& k) {
    for (const auto& s : kKinds) if (k == s.key) return s.k;
    return Shape::Kind::Line;
}

IRect Shape::bounds() const {
    if (pts.empty()) return {};
    float x0 = pts[0].x, y0 = pts[0].y, x1 = x0, y1 = y0;
    for (const Pt& p : pts) { x0 = std::min(x0, p.x); y0 = std::min(y0, p.y); x1 = std::max(x1, p.x); y1 = std::max(y1, p.y); }
    float grow = width + 2;
    if (kind == Kind::Label) grow += size * 1.2f + (float)text.size() * size * 0.35f;
    if (kind == Kind::ScaleBar) grow += size * 1.6f;
    if (kind == Kind::Compass && pts.size() >= 2) {
        const float R = std::hypot(pts[1].x - pts[0].x, pts[1].y - pts[0].y);
        x0 = pts[0].x - R; x1 = pts[0].x + R; y0 = pts[0].y - R * 1.5f; y1 = pts[0].y + R;
    }
    return {(int)std::floor(x0 - grow), (int)std::floor(y0 - grow), (int)std::ceil(x1 + grow) + 1, (int)std::ceil(y1 + grow) + 1};
}

void renderShapes(const std::vector<Shape>& shapes, Pixels& out, Rgba paper, const IRect& areaIn) {
    const IRect area = areaIn.intersect({0, 0, out.w, out.h});
    if (area.empty()) return;
    for (const Shape& s : shapes) {
        if (s.bounds().intersect(area).empty()) continue;
        switch (s.kind) {
            case Shape::Kind::Line:
                if (s.pts.size() >= 2) paintPolys(out, strokeOutline({s.pts[0], s.pts[1]}, s.width), s.stroke, area);
                break;
            case Shape::Kind::Rect:
            case Shape::Kind::Ellipse: {
                if (s.pts.size() < 2) break;
                const float x0 = std::min(s.pts[0].x, s.pts[1].x), x1 = std::max(s.pts[0].x, s.pts[1].x);
                const float y0 = std::min(s.pts[0].y, s.pts[1].y), y1 = std::max(s.pts[0].y, s.pts[1].y);
                const Polygon p = s.kind == Shape::Kind::Rect ? rectPolygon(x0, y0, x1, y1) : ellipsePolygon((x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2, (y1 - y0) / 2);
                paintPolys(out, {p}, s.fill, area);
                if (s.width > 0) paintPolys(out, strokeOutline(closedPath(p), s.width), s.stroke, area);
                break;
            }
            case Shape::Kind::Stroke:
                paintPolys(out, strokeOutline(s.pts, s.width, true), s.stroke, area);
                break;
            case Shape::Kind::Polygon:
                if (s.pts.size() >= 3) paintPolys(out, {s.pts}, s.fill, area);
                if (s.width > 0 && s.pts.size() >= 2) paintPolys(out, strokeOutline(closedPath(s.pts), s.width), s.stroke, area);
                break;
            case Shape::Kind::Label: {
                const TextShape t = textShape(s.font, s.text, s.size);
                const auto polys = textOnPath(t, s.pts);
                if (polys.empty()) break;
                const Coverage c = fill(polys, area);
                if (s.halo) {
                    const Rgba haloCol = paper.a ? paper : Rgba{255, 255, 255, 255};
                    paint(out, dilate(c, std::max(2, (int)std::lround(s.size * 0.1f)), area), haloCol, 0.85f, PaintMode::Normal);
                }
                paint(out, c, s.stroke, 1, PaintMode::Normal);
                break;
            }
            case Shape::Kind::Compass: drawCompass(s, out, paper, area); break;
            case Shape::Kind::ScaleBar: drawScaleBar(s, out, paper, area); break;
        }
    }
}

static float segDist(float px, float py, const Pt& a, const Pt& b) {
    const float dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
    float t = l2 > 0 ? ((px - a.x) * dx + (py - a.y) * dy) / l2 : 0;
    t = std::clamp(t, 0.0f, 1.0f);
    return std::hypot(px - (a.x + dx * t), py - (a.y + dy * t));
}

int shapeAt(const std::vector<Shape>& shapes, float x, float y, float tol) {
    for (int i = (int)shapes.size() - 1; i >= 0; --i) {
        const Shape& s = shapes[(std::size_t)i];
        const IRect b = s.bounds().grow((int)tol);
        if (x < b.x0 || y < b.y0 || x >= b.x1 || y >= b.y1) continue;
        switch (s.kind) {
            case Shape::Kind::Line:
            case Shape::Kind::Stroke:
            case Shape::Kind::Label:
                for (std::size_t k = 0; k + 1 < s.pts.size(); ++k)
                    if (segDist(x, y, s.pts[k], s.pts[k + 1]) <= tol + s.width / 2 + (s.kind == Shape::Kind::Label ? s.size * 0.6f : 0)) return i;
                if (s.pts.size() == 1 && std::hypot(x - s.pts[0].x, y - s.pts[0].y) <= tol + s.width) return i;
                break;
            default: return i;   // boxes, ellipses, polygons, roses and bars: anywhere in their bounds
        }
    }
    return -1;
}

}  // namespace draw
