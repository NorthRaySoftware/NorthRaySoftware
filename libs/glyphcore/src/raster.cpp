// NorthRay Glyph 0.2: pictures in and out. Loading a scan and tracing it into outlines, drawing outlines into pixels (the
// PNG export and the print check), and the print check itself.
#include "glyph/tools.hpp"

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
#include <stb/stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

namespace glyph {

namespace {
double polyArea(const Poly& p) {
    double a = 0;
    for (size_t i = 0; i < p.size(); ++i) { const XY& u = p[i]; const XY& v = p[(i + 1) % p.size()]; a += u.x * v.y - v.x * u.y; }
    return a / 2;
}
bool inside(const Poly& p, double x, double y) {
    bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in;
    return in;
}

bool grayFrom(stbi_uc* data, int w, int h, Gray& out, int maxSide) {
    if (!data || w <= 0 || h <= 0) return false;
    // On white: a transparent picture's clear parts are paper, not ink.
    std::vector<double> g((size_t)w * h);
    for (size_t i = 0; i < g.size(); ++i) {
        const stbi_uc* p = data + i * 4;
        const double lum = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2], a = p[3] / 255.0;
        g[i] = lum * a + 255 * (1 - a);
    }
    stbi_image_free(data);
    const int side = std::max(w, h);
    const int f = side > maxSide ? (int)std::ceil((double)side / maxSide) : 1;   // shrink by whole pixels: a box filter
    out.w = w / f;
    out.h = h / f;
    if (out.w <= 0 || out.h <= 0) return false;
    out.px.assign((size_t)out.w * out.h, 255);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) {
            double s = 0;
            for (int dy = 0; dy < f; ++dy)
                for (int dx = 0; dx < f; ++dx) s += g[(size_t)(y * f + dy) * w + (x * f + dx)];
            out.px[(size_t)y * out.w + x] = (std::uint8_t)std::lround(s / (f * f));
        }
    return true;
}

// Exact Euclidean distance transform (Felzenszwalb and Huttenlocher), squared distances in pixels. `f`: 0 at the
// pixels measured from, a large number elsewhere.
void edt1(const double* f, double* d, int n, std::vector<int>& v, std::vector<double>& z) {
    int k = 0;
    v[0] = 0;
    z[0] = -1e30;
    z[1] = 1e30;
    for (int q = 1; q < n; ++q) {
        double s = ((f[q] + (double)q * q) - (f[v[k]] + (double)v[k] * v[k])) / (2.0 * q - 2.0 * v[k]);
        while (s <= z[k]) {
            --k;
            s = ((f[q] + (double)q * q) - (f[v[k]] + (double)v[k] * v[k])) / (2.0 * q - 2.0 * v[k]);
        }
        ++k;
        v[k] = q;
        z[k] = s;
        z[k + 1] = 1e30;
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[k + 1] < q) ++k;
        d[q] = ((double)q - v[k]) * ((double)q - v[k]) + f[v[k]];
    }
}
std::vector<double> edt(const std::vector<std::uint8_t>& from, int w, int h) {
    const double inf = 1e20;
    std::vector<double> g((size_t)w * h);
    for (size_t i = 0; i < g.size(); ++i) g[i] = from[i] ? 0 : inf;
    const int n = std::max(w, h);
    std::vector<double> f(n), d(n), z(n + 1);
    std::vector<int> v(n);
    for (int x = 0; x < w; ++x) {
        for (int y = 0; y < h; ++y) f[y] = g[(size_t)y * w + x];
        edt1(f.data(), d.data(), h, v, z);
        for (int y = 0; y < h; ++y) g[(size_t)y * w + x] = d[y];
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) f[x] = g[(size_t)y * w + x];
        edt1(f.data(), d.data(), w, v, z);
        for (int x = 0; x < w; ++x) g[(size_t)y * w + x] = d[x];
    }
    return g;
}

// Connected groups of set pixels (8 neighbours): each pixel's group number, -1 for none.
int label(const std::vector<std::uint8_t>& set, int w, int h, std::vector<int>& lab) {
    lab.assign(set.size(), -1);
    int n = 0;
    std::vector<int> stack;
    for (int i = 0; i < w * h; ++i) {
        if (!set[i] || lab[i] >= 0) continue;
        lab[i] = n;
        stack.push_back(i);
        while (!stack.empty()) {
            const int p = stack.back();
            stack.pop_back();
            const int px = p % w, py = p / w;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int qx = px + dx, qy = py + dy;
                    if (qx < 0 || qy < 0 || qx >= w || qy >= h) continue;
                    const int q = qy * w + qx;
                    if (set[q] && lab[q] < 0) { lab[q] = n; stack.push_back(q); }
                }
        }
        ++n;
    }
    return n;
}

std::string fmtPt(double v) {   // 0.25, 0.1, 10
    char b[32];
    std::snprintf(b, sizeof b, "%.2f", v);
    std::string s = b;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s;
}
}  // namespace

// ------------------------------------------------------------------ loading and tracing

bool loadGray(const std::string& path, Gray& out, int maxSide, std::string* error) {
    std::ifstream in(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
    if (!in) { if (error) *error = "The picture couldn't be opened."; return false; }
    std::ostringstream ss;
    ss << in.rdbuf();
    return loadGrayFromMemory(ss.str(), out, maxSide, error);
}

bool loadGrayFromMemory(const std::string& bytes, Gray& out, int maxSide, std::string* error) {
    int w = 0, h = 0, n = 0;
    stbi_uc* data = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), (int)bytes.size(), &w, &h, &n, 4);
    if (!data) { if (error) *error = "It isn't a picture Glyph can read (PNG, JPEG, BMP, GIF or TGA)."; return false; }
    if ((long long)w * h > 80'000'000LL) { stbi_image_free(data); if (error) *error = "The picture is too large."; return false; }
    if (!grayFrom(data, w, h, out, std::clamp(maxSide, 16, 8000))) { if (error) *error = "The picture is empty."; return false; }
    return true;
}

int autoThreshold(const Gray& g) {
    if (g.px.empty()) return 128;
    double hist[256] = {0};
    for (std::uint8_t v : g.px) hist[v] += 1;
    const double total = (double)g.px.size();
    double sum = 0;
    for (int i = 0; i < 256; ++i) sum += i * hist[i];
    double sumB = 0, wB = 0, best = -1;
    int t = 128;
    for (int i = 0; i < 256; ++i) {
        wB += hist[i];
        if (wB == 0) continue;
        const double wF = total - wB;
        if (wF == 0) break;
        sumB += i * hist[i];
        const double mB = sumB / wB, mF = (sum - sumB) / wF;
        const double between = wB * wF * (mB - mF) * (mB - mF);
        if (between > best) { best = between; t = i; }
    }
    return std::clamp(t + 1, 1, 255);   // darker than this is ink
}

std::vector<Contour> trace(const Gray& g, const TraceOptions& o) {
    std::vector<Contour> out;
    if (g.w <= 0 || g.h <= 0 || (int)g.px.size() != g.w * g.h) return out;
    // A field with a border of paper round it, so every edge closes: positive is ink.
    const int W = g.w + 2, H = g.h + 2;
    std::vector<double> f((size_t)W * H, -1);
    for (int y = 0; y < g.h; ++y)
        for (int x = 0; x < g.w; ++x) {
            const double v = g.px[(size_t)y * g.w + x];
            double s = o.invert ? v - o.threshold : o.threshold - v;
            if (s == 0) s = -0.001;
            f[(size_t)(y + 1) * W + (x + 1)] = s;
        }
    auto at = [&](int x, int y) { return f[(size_t)y * W + x]; };
    // Marching squares: each cell's crossing edges joined; an edge's crossing is where the field passes zero along it.
    auto hId = [&](int x, int y) { return ((long long)y * W + x) * 2; };       // from (x,y) to (x+1,y)
    auto vId = [&](int x, int y) { return ((long long)y * W + x) * 2 + 1; };   // from (x,y) to (x,y+1)
    std::unordered_map<long long, std::array<long long, 2>> link;
    std::unordered_map<long long, XY> where;
    auto cross = [&](long long id) {
        if (where.count(id)) return;
        const int cell = (int)(id / 2), x = cell % W, y = cell / W;
        const bool horiz = id % 2 == 0;
        const double a = at(x, y), b = horiz ? at(x + 1, y) : at(x, y + 1);
        const double t = std::clamp(a / (a - b), 0.0, 1.0);
        where[id] = horiz ? XY{x + t, (double)y} : XY{(double)x, y + t};
    };
    auto join = [&](long long a, long long b) {
        cross(a);
        cross(b);
        auto add = [&](long long p, long long q) {
            auto it = link.find(p);
            if (it == link.end()) link[p] = {q, -1};
            else it->second[1] = q;
        };
        add(a, b);
        add(b, a);
    };
    for (int y = 0; y < H - 1; ++y)
        for (int x = 0; x < W - 1; ++x) {
            const bool tl = at(x, y) > 0, tr = at(x + 1, y) > 0, br = at(x + 1, y + 1) > 0, bl = at(x, y + 1) > 0;
            const int c = (tl ? 1 : 0) | (tr ? 2 : 0) | (br ? 4 : 0) | (bl ? 8 : 0);
            if (c == 0 || c == 15) continue;
            const long long T = hId(x, y), R = vId(x + 1, y), B = hId(x, y + 1), L = vId(x, y);
            if (c == 5 || c == 10) {
                const bool centre = (at(x, y) + at(x + 1, y) + at(x + 1, y + 1) + at(x, y + 1)) > 0;
                if ((c == 5) == centre) { join(T, R); join(B, L); }
                else { join(L, T); join(R, B); }
                continue;
            }
            std::vector<long long> e;
            if (tl != tr) e.push_back(T);
            if (tr != br) e.push_back(R);
            if (bl != br) e.push_back(B);
            if (tl != bl) e.push_back(L);
            if (e.size() == 2) join(e[0], e[1]);
        }
    // Walk the loops.
    std::set<long long> done;
    std::vector<Poly> loops;
    for (const auto& [start, nb] : link) {
        if (done.count(start)) continue;
        Poly p;
        long long prev = -1, cur = start;
        while (cur >= 0 && !done.count(cur)) {
            done.insert(cur);
            p.push_back(where[cur]);
            const auto& n = link[cur];
            const long long next = n[0] != prev ? n[0] : n[1];
            prev = cur;
            cur = next;
        }
        if (p.size() >= 3) loops.push_back(std::move(p));
    }
    // Into font units: the picture's left at o.x, its top at o.y, o.width wide (the border pixel is outside it).
    const double s = o.width / g.w;
    std::vector<Poly> kept;
    for (Poly& p : loops) {
        double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
        for (const XY& q : p) { x0 = std::min(x0, q.x); y0 = std::min(y0, q.y); x1 = std::max(x1, q.x); y1 = std::max(y1, q.y); }
        if (std::max(x1 - x0, y1 - y0) < o.speck) continue;   // dirt
        // The pixel steps smoothed away (a few passes, each point towards its neighbours), so curves fit with few points;
        // a real corner rounds by about a pixel.
        for (int pass = 0; pass < 3 && p.size() > 8; ++pass) {
            Poly q(p.size());
            for (size_t i = 0; i < p.size(); ++i) {
                const XY& a = p[(i + p.size() - 1) % p.size()];
                const XY& c = p[(i + 1) % p.size()];
                q[i] = {(a.x + 2 * p[i].x + c.x) / 4, (a.y + 2 * p[i].y + c.y) / 4};
            }
            p.swap(q);
        }
        for (XY& q : p) q = {o.x + (q.x - 1) * s, o.y - (q.y - 1) * s};
        kept.push_back(std::move(p));
    }
    // Outer edges clockwise, holes the other way, by how deep each sits inside the others.
    for (size_t i = 0; i < kept.size(); ++i) {
        int depth = 0;
        const XY probe = kept[i][0];
        for (size_t j = 0; j < kept.size(); ++j)
            if (j != i && inside(kept[j], probe.x, probe.y)) ++depth;
        const bool hole = depth % 2 == 1;
        const bool anticlockwise = polyArea(kept[i]) > 0;
        if (hole != anticlockwise) std::reverse(kept[i].begin(), kept[i].end());
        out.push_back(fitCurves(kept[i], std::max(0.3, o.smooth)));
    }
    return out;
}

// ------------------------------------------------------------------ rendering

Coverage render(const std::vector<Contour>& cs, int w, int h, double x0, double y0top, double unitsPerPx) {
    Coverage c;
    if (w <= 0 || h <= 0 || unitsPerPx <= 0 || (long long)w * h > 64'000'000LL) return c;
    c.w = w;
    c.h = h;
    struct Edge { double x0, y0, x1, y1; int dir; };
    std::vector<Edge> edges;
    for (const Contour& k : cs) {
        const Poly p = flatten(k, unitsPerPx * 0.2);
        for (size_t i = 0; i < p.size(); ++i) {
            const XY a = p[i], b = p[(i + 1) % p.size()];
            const double ax = (a.x - x0) / unitsPerPx, ay = (y0top - a.y) / unitsPerPx, bx = (b.x - x0) / unitsPerPx, by = (y0top - b.y) / unitsPerPx;
            if (ay == by) continue;
            if (ay < by) edges.push_back({ax, ay, bx, by, 1});
            else edges.push_back({bx, by, ax, ay, -1});
        }
    }
    std::vector<double> acc((size_t)w * h, 0);
    constexpr int kSub = 4;
    std::vector<std::pair<double, int>> xs;
    for (int row = 0; row < h; ++row) {
        for (int k = 0; k < kSub; ++k) {
            const double y = row + (k + 0.5) / kSub;
            xs.clear();
            for (const Edge& e : edges)
                if (y >= e.y0 && y < e.y1) xs.push_back({e.x0 + (y - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0), e.dir});
            if (xs.size() < 2) continue;
            std::sort(xs.begin(), xs.end());
            int wind = 0;
            for (size_t i = 0; i + 1 < xs.size(); ++i) {
                wind += xs[i].second;
                if (wind == 0) continue;
                double a = std::clamp(xs[i].first, 0.0, (double)w), b = std::clamp(xs[i + 1].first, 0.0, (double)w);
                if (b <= a) continue;
                double* r = &acc[(size_t)row * w];
                const int ia = (int)a, ib = (int)b;
                if (ia == ib) { r[std::min(ia, w - 1)] += (b - a) / kSub; continue; }
                r[ia] += (ia + 1 - a) / kSub;
                for (int x = ia + 1; x < ib && x < w; ++x) r[x] += 1.0 / kSub;
                if (ib < w) r[ib] += (b - ib) / kSub;
            }
        }
    }
    c.a.resize(acc.size());
    for (size_t i = 0; i < acc.size(); ++i) c.a[i] = (std::uint8_t)std::lround(std::clamp(acc[i], 0.0, 1.0) * 255);
    return c;
}

std::string png(const Glyph& g, const Set& s, int px, std::uint32_t rgb) {
    const std::vector<Contour> cs = outlines(g);
    const double em = s.ascent + s.descent;
    if (px <= 0 || em <= 0) return {};
    const double u = em / px;
    double left = 0, right = std::max(1.0, g.advance), top = s.ascent, bottom = -(double)s.descent;
    for (const Contour& c : cs)
        for (const Point& p : c.points) { left = std::min(left, p.x); right = std::max(right, p.x); top = std::max(top, p.y); bottom = std::min(bottom, p.y); }
    const int w = std::max(1, (int)std::ceil((right - left) / u)), h = std::max(1, (int)std::ceil((top - bottom) / u));
    const Coverage cov = render(cs, w, h, left, top, u);
    if (cov.w == 0) return {};
    std::vector<std::uint8_t> rgba((size_t)w * h * 4);
    for (size_t i = 0; i < cov.a.size(); ++i) {
        rgba[i * 4] = (rgb >> 16) & 255;
        rgba[i * 4 + 1] = (rgb >> 8) & 255;
        rgba[i * 4 + 2] = rgb & 255;
        rgba[i * 4 + 3] = cov.a[i];
    }
    std::string out;
    stbi_write_png_to_func([](void* ctx, void* data, int size) { static_cast<std::string*>(ctx)->append(static_cast<char*>(data), (size_t)size); },
                           &out, w, h, 4, rgba.data(), w * 4);
    return out;
}

// ------------------------------------------------------------------ the print check

std::vector<PrintIssue> checkPrint(const Glyph& g, const Set& s, double sizePt, double minLinePt) {
    std::vector<PrintIssue> issues;
    const double em = s.ascent + s.descent;
    if (em <= 0 || sizePt <= 0) return issues;
    // Outlines that can't be shapes.
    int bad = 0;
    for (const Contour& c : g.contours) {
        const Poly p = flatten(c, 1);
        if (p.size() < 3 || std::fabs(polyArea(p)) < 1) ++bad;
    }
    if (bad)
        issues.push_back({PrintIssue::Unclosed, bad == 1 ? "An outline has too few points or no area to be a shape: delete it or add points."
                                                         : std::to_string(bad) + " outlines have too few points or no area to be shapes: delete them or add points.", 0, 0, 0, 0});
    const std::vector<Contour> cs = outlines(g);
    if (cs.empty()) return issues;
    const double T = minLinePt / sizePt * em;                // the thinnest line that prints, in font units
    const double u = std::clamp(T / 6, em / 700, em / 120);     // font units per pixel (at most 700 pixels an em: quick)
    const double rPx = T / 2 / u - 0.75;                         // a disc this wide fits in anything thick enough
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for (const Contour& c : cs) for (const Point& p : c.points) { x0 = std::min(x0, p.x); y0 = std::min(y0, p.y); x1 = std::max(x1, p.x); y1 = std::max(y1, p.y); }
    const double margin = 2 * T + 4 * u;
    x0 -= margin; y0 -= margin; x1 += margin; y1 += margin;
    const int w = (int)std::ceil((x1 - x0) / u), h = (int)std::ceil((y1 - y0) / u);
    if (w <= 2 || h <= 2) return issues;
    const Coverage cov = render(cs, w, h, x0, y1, u);
    if (cov.w == 0) return issues;
    std::vector<std::uint8_t> ink(cov.a.size()), paper(cov.a.size());
    for (size_t i = 0; i < cov.a.size(); ++i) { ink[i] = cov.a[i] >= 128; paper[i] = !ink[i]; }
    auto toUnits = [&](int px, int py) { return XY{x0 + (px + 0.5) * u, y1 - (py + 0.5) * u}; };
    auto ptOf = [&](double units) { return units / em * sizePt; };
    // Dots too small to print: whole pieces of ink less than twice the thinnest line across.
    std::vector<int> lab;
    const int pieces = label(ink, w, h, lab);
    std::vector<std::array<int, 5>> pb(pieces, {w, h, -1, -1, 0});   // x0 y0 x1 y1 count
    for (int i = 0; i < w * h; ++i)
        if (lab[i] >= 0) {
            auto& b = pb[lab[i]];
            const int px = i % w, py = i / w;
            b[0] = std::min(b[0], px); b[1] = std::min(b[1], py); b[2] = std::max(b[2], px); b[3] = std::max(b[3], py); ++b[4];
        }
    std::vector<std::uint8_t> tiny(pieces, 0);
    for (int k = 0; k < pieces; ++k) {
        const auto& b = pb[k];
        const double across = std::max(b[2] - b[0] + 1, b[3] - b[1] + 1) * u;
        if (across < 2 * T) {
            tiny[k] = 1;
            const XY a = toUnits(b[0], b[3]), c = toUnits(b[2], b[1]);
            issues.push_back({PrintIssue::TinyDot, "A dot about " + fmtPt(ptOf(across)) + " pt across at " + fmtPt(sizePt) + " pt: too small to print reliably.",
                              a.x - u, a.y - u, c.x + u, c.y + u});
        }
    }
    // Thin parts: ink (or paper) a disc of the thinnest line can't reach, opened away. Pieces about the size of a sharp
    // corner are let go: a point is meant to be sharp.
    auto thinParts = [&](const std::vector<std::uint8_t>& set, bool isInk) {
        if (rPx < 0.75) return;
        std::vector<std::uint8_t> other(set.size());
        for (size_t i = 0; i < set.size(); ++i) other[i] = !set[i];
        const std::vector<double> dIn = edt(other, w, h);          // squared distance to the nearest pixel outside
        std::vector<std::uint8_t> core(set.size());
        for (size_t i = 0; i < set.size(); ++i) core[i] = set[i] && dIn[i] > rPx * rPx;
        const std::vector<double> dCore = edt(core, w, h);
        std::vector<std::uint8_t> lost(set.size());
        for (size_t i = 0; i < set.size(); ++i) {
            lost[i] = set[i] && dCore[i] > (rPx + 0.5) * (rPx + 0.5);
            if (lost[i] && isInk && lab[i] >= 0 && tiny[lab[i]]) lost[i] = 0;   // already a dot
        }
        std::vector<int> ll;
        const int n = label(lost, w, h, ll);
        std::vector<std::array<double, 6>> bx(n, {1e9, 1e9, -1, -1, 0, 0});   // x0 y0 x1 y1 count maxDepth
        for (int i = 0; i < w * h; ++i)
            if (ll[i] >= 0) {
                auto& b = bx[ll[i]];
                const int px = i % w, py = i / w;
                b[0] = std::min(b[0], (double)px); b[1] = std::min(b[1], (double)py); b[2] = std::max(b[2], (double)px); b[3] = std::max(b[3], (double)py);
                b[4] += 1;
                b[5] = std::max(b[5], std::sqrt(dIn[i]));
            }
        std::vector<std::array<double, 6>> found;
        for (const auto& b : bx) {
            const double longest = std::max(b[2] - b[0] + 1, b[3] - b[1] + 1);
            if (b[4] < 3.2 * rPx * rPx || longest < 3 * rPx) continue;   // a corner's sliver
            found.push_back(b);
        }
        if (found.empty()) return;
        double thick = 0, bx0 = 1e9, by0 = 1e9, bx1 = -1, by1 = -1;
        for (const auto& b : found) { thick = std::max(thick, std::max(1.0, b[5] * 2 - 0.5) * u); bx0 = std::min(bx0, b[0]); by0 = std::min(by0, b[1]); bx1 = std::max(bx1, b[2]); by1 = std::max(by1, b[3]); }
        const XY a = toUnits((int)bx0, (int)by1), c = toUnits((int)bx1, (int)by0);
        const std::string size = fmtPt(std::max(0.01, ptOf(thick)));
        if (isInk)
            issues.push_back({PrintIssue::ThinLine, (found.size() == 1 ? "A line about " + size + " pt thick" : std::to_string(found.size()) + " places with lines about " + size + " pt thick") +
                                                        " at " + fmtPt(sizePt) + " pt: lines under " + fmtPt(minLinePt) + " pt may not print.", a.x - u, a.y - u, c.x + u, c.y + u});
        else
            issues.push_back({PrintIssue::Gap, (found.size() == 1 ? "A gap about " + size + " pt wide" : std::to_string(found.size()) + " gaps about " + size + " pt wide") +
                                                   " at " + fmtPt(sizePt) + " pt: ink spreads, so it may fill in.", a.x - u, a.y - u, c.x + u, c.y + u});
    };
    thinParts(ink, true);
    thinParts(paper, false);
    // Symbols set in a line of text, or as a break, shouldn't reach far beyond the line.
    if (g.kind == Kind::Inline || g.kind == Kind::Break) {
        double top = -1e300, bottom = 1e300;
        for (const Contour& c : cs) for (const Point& p : c.points) { top = std::max(top, p.y); bottom = std::min(bottom, p.y); }
        if (top > s.ascent + 1)
            issues.push_back({PrintIssue::Outside, "It reaches above the top of the line, so it may touch the line above.", 0, (double)s.ascent, g.advance, top});
        if (bottom < -(double)s.descent - 1)
            issues.push_back({PrintIssue::Outside, "It reaches below the bottom of the line, so it may touch the line below.", 0, bottom, g.advance, -(double)s.descent});
    }
    return issues;
}

std::vector<std::string> fileNames(const Set& s, const std::string& extension) {
    std::vector<std::string> out;
    std::set<std::string> used;
    for (size_t i = 0; i < s.glyphs.size(); ++i) {
        std::string base = slug(s.glyphs[i].name.empty() ? "symbol" : s.glyphs[i].name);
        if (base.empty()) base = "symbol";
        std::string name = base;
        for (int k = 2; used.count(name); ++k) name = base + "-" + std::to_string(k);
        used.insert(name);
        out.push_back(name + "." + extension);
    }
    return out;
}

}  // namespace glyph
