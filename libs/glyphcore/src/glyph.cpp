#include "glyph/glyph.hpp"
#include "glyph/tools.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace glyph {

using nlohmann::json;
namespace fs = std::filesystem;

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr std::uint32_t kPuaFirst = 0xE000, kPuaLast = 0xF8FF;

fs::path u8path(const std::string& s) {
#if defined(__cpp_char8_t)
    return fs::path(std::u8string(s.begin(), s.end()));
#else
    return fs::u8path(s);
#endif
}
bool readFile(const fs::path& p, std::string& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}
bool writeFile(const fs::path& p, const std::string& data) {
    const fs::path tmp = p.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(data.data(), (std::streamsize)data.size());
        if (!out) return false;
    }
    std::error_code ec;
    fs::rename(tmp, p, ec);
    if (ec) { fs::remove(tmp, ec); return false; }
    return true;
}
}  // namespace

std::string utf8(std::uint32_t c) {
    std::string s;
    if (c < 0x80) s += (char)c;
    else if (c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { s += (char)(0xE0 | (c >> 12)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
    else { s += (char)(0xF0 | (c >> 18)); s += (char)(0x80 | ((c >> 12) & 0x3F)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
    return s;
}

std::uint32_t nextCode(const Set& s) {
    std::set<std::uint32_t> used;
    for (const Glyph& g : s.glyphs) used.insert(g.code);
    for (std::uint32_t c = kPuaFirst; c <= kPuaLast; ++c) if (!used.count(c)) return c;
    return 0;
}

std::vector<std::string> problems(const Set& s) {
    std::vector<std::string> out;
    std::map<std::uint32_t, std::string> seen;
    for (const Glyph& g : s.glyphs) {
        char hex[16];
        std::snprintf(hex, sizeof hex, "U+%04X", (unsigned)g.code);
        if (g.code == 0 || g.code == 0x20 || g.code > 0x10FFFF || (g.code >= 0xD800 && g.code <= 0xDFFF))
            out.push_back("“" + g.name + "” has no character the font can use (" + hex + ").");
        else if (auto it = seen.find(g.code); it != seen.end())
            out.push_back("“" + g.name + "” and “" + it->second + "” share " + hex + ".");
        else seen[g.code] = g.name;
    }
    return out;
}

// ------------------------------------------------------------------ storage

std::string toJson(const Set& s) {
    json j = {{"format", "nrglyph"}, {"version", 2}, {"name", s.name}, {"unitsPerEm", s.unitsPerEm}, {"ascent", s.ascent},
              {"descent", s.descent}, {"glyphs", json::array()}};
    if (!s.world.empty()) { j["world"] = s.world; j["worldName"] = s.worldName; }
    auto pts = [](const std::vector<Point>& v) {
        json ps = json::array();
        for (const Point& p : v) ps.push_back(json::array({std::round(p.x * 100) / 100, std::round(p.y * 100) / 100, p.on ? 1 : 0}));
        return ps;
    };
    for (const Glyph& g : s.glyphs) {
        json cs = json::array();
        for (const Contour& c : g.contours) cs.push_back(pts(c.points));
        json o = {{"name", g.name}, {"code", g.code}, {"advance", g.advance}, {"contours", cs}};
        if (!g.lines.empty()) {
            json ls = json::array();
            for (const Line& l : g.lines) ls.push_back({{"points", pts(l.points)}, {"width", l.width}, {"round", l.round}});
            o["lines"] = ls;
        }
        if (!g.description.empty()) o["description"] = g.description;
        if (!g.tags.empty()) o["tags"] = g.tags;
        if (g.kind != Kind::Any) o["kind"] = kindKey(g.kind);
        if (g.symmetry.active() || g.kind != Kind::Any)
            o["symmetry"] = {{"mirror", g.symmetry.mirror}, {"radial", g.symmetry.radial}, {"cx", g.symmetry.cx}, {"cy", g.symmetry.cy}};
        if (!g.guide.file.empty())
            o["guide"] = {{"file", g.guide.file}, {"x", g.guide.x}, {"y", g.guide.y}, {"width", g.guide.width}, {"opacity", g.guide.opacity}, {"shown", g.guide.shown}};
        j["glyphs"].push_back(o);
    }
    return j.dump(1);
}

std::optional<Set> fromJson(const std::string& text, std::string* error) {
    const json j = json::parse(text, nullptr, false);
    auto fail = [&](const std::string& why) -> std::optional<Set> { if (error) *error = why; return std::nullopt; };
    if (!j.is_object() || j.value("format", "") != "nrglyph") return fail("It isn't a NorthRay Glyph set.");
    if (j.value("version", 0) > 2) return fail("It was saved by a newer NorthRay Glyph.");
    Set s;
    s.name = j.value("name", std::string("My symbols"));
    s.world = j.value("world", std::string());
    s.worldName = s.world.empty() ? std::string() : j.value("worldName", std::string());
    s.unitsPerEm = std::clamp(j.value("unitsPerEm", 1000), 16, 16384);
    s.ascent = std::clamp(j.value("ascent", 800), 0, 32767);
    s.descent = std::clamp(j.value("descent", 200), 0, 32767);
    if (j.contains("glyphs") && j["glyphs"].is_array())
        for (const json& g : j["glyphs"]) {
            if (!g.is_object()) continue;
            Glyph x;
            x.name = g.value("name", std::string());
            x.code = g.value("code", 0u);
            x.advance = g.value("advance", (double)s.unitsPerEm);
            if (!std::isfinite(x.advance) || x.advance < 0) x.advance = s.unitsPerEm;
            if (g.contains("contours") && g["contours"].is_array())
                for (const json& c : g["contours"]) {
                    if (!c.is_array()) continue;
                    Contour k;
                    for (const json& p : c)
                        if (p.is_array() && p.size() >= 2 && p[0].is_number() && p[1].is_number()) {
                            const double px = p[0].get<double>(), py = p[1].get<double>();
                            if (!std::isfinite(px) || !std::isfinite(py)) continue;
                            k.points.push_back({px, py, p.size() < 3 || p[2] != 0});
                        }
                    if (k.points.size() >= 2) x.contours.push_back(std::move(k));
                }
            auto readPts = [](const json& arr) {
                std::vector<Point> v;
                if (!arr.is_array()) return v;
                for (const json& p : arr)
                    if (p.is_array() && p.size() >= 2 && p[0].is_number() && p[1].is_number()) {
                        const double px = p[0].get<double>(), py = p[1].get<double>();
                        if (std::isfinite(px) && std::isfinite(py)) v.push_back({px, py, p.size() < 3 || p[2] != 0});
                    }
                return v;
            };
            if (g.contains("lines") && g["lines"].is_array())
                for (const json& l : g["lines"]) {
                    if (!l.is_object()) continue;
                    Line ln;
                    ln.points = readPts(l.value("points", json::array()));
                    ln.width = std::clamp(l.value("width", 40.0), 0.5, 4000.0);
                    ln.round = l.value("round", true);
                    if (ln.points.size() >= 2) x.lines.push_back(std::move(ln));
                }
            x.description = g.value("description", std::string());
            if (g.contains("tags") && g["tags"].is_array())
                for (const json& t : g["tags"]) if (t.is_string() && !t.get<std::string>().empty()) x.tags.push_back(t.get<std::string>());
            x.kind = kindFromKey(g.value("kind", std::string("any")));
            if (g.contains("symmetry") && g["symmetry"].is_object()) {
                const json& m = g["symmetry"];
                x.symmetry.mirror = std::clamp(m.value("mirror", 0), 0, 3);
                x.symmetry.radial = std::clamp(m.value("radial", 1), 1, 24);
                x.symmetry.cx = m.value("cx", x.advance / 2);
                x.symmetry.cy = m.value("cy", (s.ascent - s.descent) / 2.0);
                if (!std::isfinite(x.symmetry.cx) || !std::isfinite(x.symmetry.cy)) { x.symmetry.cx = x.advance / 2; x.symmetry.cy = 300; }
            } else {
                x.symmetry.cx = x.advance / 2;
                x.symmetry.cy = (s.ascent - s.descent) / 2.0;
            }
            if (g.contains("guide") && g["guide"].is_object()) {
                const json& m = g["guide"];
                const std::string f = m.value("file", std::string());
                if (!f.empty() && f.find_first_of("/\\:") == std::string::npos && f.find("..") == std::string::npos) {   // a name in guides\ only
                    x.guide.file = f;
                    x.guide.x = m.value("x", 0.0);
                    x.guide.y = m.value("y", (double)s.ascent);
                    x.guide.width = std::max(1.0, m.value("width", (double)s.unitsPerEm));
                    x.guide.opacity = std::clamp(m.value("opacity", 0.35), 0.05, 1.0);
                    x.guide.shown = m.value("shown", true);
                }
            }
            s.glyphs.push_back(std::move(x));
        }
    return s;
}

// ------------------------------------------------------------------ shapes

Contour rect(double x, double y, double w, double h) {
    Contour c;   // clockwise in y-up: up the left, along the top, down the right
    c.points = {{x, y}, {x, y + h}, {x + w, y + h}, {x + w, y}};
    return c;
}

Contour ellipse(double cx, double cy, double rx, double ry) {
    // Eight 45° quadratic arcs: on-curve points on the ellipse, control points at the tangents' meeting.
    Contour c;
    const double k = 1 / std::cos(kPi / 8);
    for (int i = 0; i < 8; ++i) {
        const double a = kPi / 2 - i * kPi / 4;          // from the top, clockwise
        const double m = a - kPi / 8;
        c.points.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a), true});
        c.points.push_back({cx + rx * k * std::cos(m), cy + ry * k * std::sin(m), false});
    }
    return c;
}

Contour polygon(double cx, double cy, double r, int sides, double rotateDeg) {
    Contour c;
    sides = std::clamp(sides, 3, 64);
    for (int i = 0; i < sides; ++i) {
        const double a = kPi / 2 - rotateDeg * kPi / 180 - i * 2 * kPi / sides;
        c.points.push_back({cx + r * std::cos(a), cy + r * std::sin(a), true});
    }
    return c;
}

Contour star(double cx, double cy, double outer, double inner, int points, double rotateDeg) {
    Contour c;
    points = std::clamp(points, 3, 64);
    for (int i = 0; i < points * 2; ++i) {
        const double a = kPi / 2 - rotateDeg * kPi / 180 - i * kPi / points;
        const double r = i % 2 ? inner : outer;
        c.points.push_back({cx + r * std::cos(a), cy + r * std::sin(a), true});
    }
    return c;
}

Contour reverse(const Contour& c) {
    Contour r = c;
    std::reverse(r.points.begin(), r.points.end());
    return r;
}

bool clockwise(const Contour& c) {
    double area = 0;
    const size_t n = c.points.size();
    for (size_t i = 0; i < n; ++i) {
        const Point& a = c.points[i];
        const Point& b = c.points[(i + 1) % n];
        area += (b.x - a.x) * (b.y + a.y);
    }
    return area > 0;
}

void translate(Glyph& g, double dx, double dy) {
    for (Contour& c : g.contours) for (Point& p : c.points) { p.x += dx; p.y += dy; }
    for (Line& l : g.lines) for (Point& p : l.points) { p.x += dx; p.y += dy; }
    g.symmetry.cx += dx;
    g.symmetry.cy += dy;
    g.guide.x += dx;
    g.guide.y += dy;
}

void scale(Glyph& g, double sx, double sy, double cx, double cy) {
    for (Contour& c : g.contours) {
        for (Point& p : c.points) { p.x = cx + (p.x - cx) * sx; p.y = cy + (p.y - cy) * sy; }
        if ((sx < 0) != (sy < 0)) c = reverse(c);   // a flip turns the contour the other way: keep fills filled
    }
    for (Line& l : g.lines) for (Point& p : l.points) { p.x = cx + (p.x - cx) * sx; p.y = cy + (p.y - cy) * sy; }
    g.symmetry.cx = cx + (g.symmetry.cx - cx) * sx;
    g.symmetry.cy = cy + (g.symmetry.cy - cy) * sy;
}

Bounds bounds(const Glyph& g) {
    Bounds b;
    for (const Contour& c : outlines(g))
        for (const Point& p : c.points) {
            if (b.empty) { b = {p.x, p.y, p.x, p.y, false}; continue; }
            b.xMin = std::min(b.xMin, p.x); b.yMin = std::min(b.yMin, p.y);
            b.xMax = std::max(b.xMax, p.x); b.yMax = std::max(b.yMax, p.y);
        }
    return b;
}

// ------------------------------------------------------------------ parts (0.4)

namespace {
void grow(Bounds& b, double x, double y) {
    if (b.empty) { b = {x, y, x, y, false}; return; }
    b.xMin = std::min(b.xMin, x); b.yMin = std::min(b.yMin, y);
    b.xMax = std::max(b.xMax, x); b.yMax = std::max(b.yMax, y);
}
bool inBox(const Poly& p, double x0, double y0, double x1, double y1, bool touching) {
    if (p.empty()) return false;
    bool all = true, any = false;
    for (const auto& q : p) {
        const bool in = q.x >= x0 && q.x <= x1 && q.y >= y0 && q.y <= y1;
        all = all && in;
        any = any || in;
    }
    if (!touching) return all;
    if (any) return true;
    // A curve crossing the box without a point inside it: any edge crossing one of the box's sides.
    auto cross = [](double ax, double ay, double bx, double by, double cx, double cy, double dx, double dy) {
        auto side = [](double px, double py, double qx, double qy, double rx, double ry) { return (qx - px) * (ry - py) - (qy - py) * (rx - px); };
        const double d1 = side(cx, cy, dx, dy, ax, ay), d2 = side(cx, cy, dx, dy, bx, by);
        const double d3 = side(ax, ay, bx, by, cx, cy), d4 = side(ax, ay, bx, by, dx, dy);
        return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0));
    };
    const double bx[5] = {x0, x1, x1, x0, x0}, by[5] = {y0, y0, y1, y1, y0};
    for (std::size_t i = 0; i + 1 < p.size(); ++i)
        for (int k = 0; k < 4; ++k)
            if (cross(p[i].x, p[i].y, p[i + 1].x, p[i + 1].y, bx[k], by[k], bx[k + 1], by[k + 1])) return true;
    return false;
}
}  // namespace

Part partIn(const Glyph& g, double x0, double y0, double x1, double y1, bool touching) {
    if (x0 > x1) std::swap(x0, x1);
    if (y0 > y1) std::swap(y0, y1);
    Part out;
    for (std::size_t c = 0; c < g.contours.size(); ++c) {
        Poly p = flatten(g.contours[c], 1);
        if (touching && !p.empty()) p.push_back(p.front());   // its closing edge
        if (inBox(p, x0, y0, x1, y1, touching)) out.contours.push_back((int)c);
    }
    for (std::size_t l = 0; l < g.lines.size(); ++l)
        if (inBox(flattenOpen(g.lines[l].points, 1), x0, y0, x1, y1, touching)) out.lines.push_back((int)l);
    return out;
}

Bounds boundsOf(const Glyph& g, const Part& part) {
    Bounds b;
    for (int c : part.contours)
        if (c >= 0 && c < (int)g.contours.size())
            for (const auto& q : flatten(g.contours[(std::size_t)c], 1)) grow(b, q.x, q.y);
    for (int l : part.lines)
        if (l >= 0 && l < (int)g.lines.size()) {
            const double h = g.lines[(std::size_t)l].width / 2;
            for (const auto& q : flattenOpen(g.lines[(std::size_t)l].points, 1)) { grow(b, q.x - h, q.y - h); grow(b, q.x + h, q.y + h); }
        }
    return b;
}

void scale(Glyph& g, const Part& part, double sx, double sy, double cx, double cy) {
    for (int c : part.contours) {
        if (c < 0 || c >= (int)g.contours.size()) continue;
        Contour& k = g.contours[(std::size_t)c];
        for (Point& p : k.points) { p.x = cx + (p.x - cx) * sx; p.y = cy + (p.y - cy) * sy; }
        if ((sx < 0) != (sy < 0)) k = reverse(k);
    }
    for (int l : part.lines) {
        if (l < 0 || l >= (int)g.lines.size()) continue;
        Line& ln = g.lines[(std::size_t)l];
        for (Point& p : ln.points) { p.x = cx + (p.x - cx) * sx; p.y = cy + (p.y - cy) * sy; }
        ln.width = std::max(1.0, ln.width * std::sqrt(std::fabs(sx * sy)));
    }
}

Scaling scalingFor(const Bounds& b, int handle, double u, double v, bool keepShape, bool fromCentre) {
    Scaling s;
    if (b.empty) return s;
    const double w = std::max(1e-9, b.xMax - b.xMin), h = std::max(1e-9, b.yMax - b.yMin);
    // Which sides the handle moves: -1 the left or bottom, +1 the right or top, 0 neither.
    static const int hx[8] = {-1, 0, 1, 1, 1, 0, -1, -1}, hy[8] = {1, 1, 1, 0, -1, -1, -1, 0};
    const int ix = hx[std::clamp(handle, 0, 7)], iy = hy[std::clamp(handle, 0, 7)];
    const double midX = (b.xMin + b.xMax) / 2, midY = (b.yMin + b.yMax) / 2;
    s.cx = fromCentre ? midX : ix < 0 ? b.xMax : b.xMin;
    s.cy = fromCentre ? midY : iy < 0 ? b.yMax : b.yMin;
    // The handle's place now, and where it is dragged to, measured from the fixed point.
    auto factor = [](double from, double to, double size) {
        double f = std::fabs(from) < 1e-9 ? 1 : to / from;
        if (std::fabs(f * size) < 1) f = f < 0 ? -1 / size : 1 / size;   // never thinner than a unit
        return f;
    };
    if (ix != 0) s.sx = factor((ix < 0 ? b.xMin : b.xMax) - s.cx, u - s.cx, fromCentre ? w / 2 : w);
    if (iy != 0) s.sy = factor((iy < 0 ? b.yMin : b.yMax) - s.cy, v - s.cy, fromCentre ? h / 2 : h);
    if (keepShape) {
        if (ix != 0 && iy != 0) {
            const double m = std::max(std::fabs(s.sx), std::fabs(s.sy));
            s.sx = s.sx < 0 ? -m : m;
            s.sy = s.sy < 0 ? -m : m;
        } else if (ix != 0) s.sy = std::fabs(s.sx);
        else if (iy != 0) s.sx = std::fabs(s.sy);
    }
    return s;
}

// ------------------------------------------------------------------ SVG

namespace {
std::string num(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.2f", v);
    std::string s = b;
    while (s.find('.') != std::string::npos && (s.back() == '0' || s.back() == '.')) { const bool dot = s.back() == '.'; s.pop_back(); if (dot) break; }
    if (s == "-0") s = "0";
    return s;
}
// A contour's segments: starting on an on-curve point (or between two off-curve ones), lines and quadratic curves.
template <class F>
void walkContour(const Contour& c, F emit) {
    const size_t n = c.points.size();
    if (n < 2) return;
    auto mid = [](const Point& a, const Point& b) { return Point{(a.x + b.x) / 2, (a.y + b.y) / 2, true}; };
    // From its first on-curve point round to it again; a contour of control points only starts between the last two.
    std::vector<Point> seq;
    Point start;
    size_t first = n;
    for (size_t i = 0; i < n; ++i) if (c.points[i].on) { first = i; break; }
    if (first < n) {
        start = c.points[first];
        for (size_t k = 1; k < n; ++k) seq.push_back(c.points[(first + k) % n]);
    } else {
        start = mid(c.points[n - 1], c.points[0]);
        seq = c.points;
    }
    emit('M', start, start);
    Point ctrl;
    bool haveCtrl = false;
    for (const Point& p : seq) {
        if (p.on) {
            if (haveCtrl) emit('Q', ctrl, p);
            else emit('L', p, p);
            haveCtrl = false;
        } else {
            if (haveCtrl) emit('Q', ctrl, mid(ctrl, p));
            ctrl = p;
            haveCtrl = true;
        }
    }
    if (haveCtrl) emit('Q', ctrl, start);
    emit('Z', start, start);
}
}  // namespace

std::string svgPathData(const Glyph& g, const Set& s) {
    std::string d;
    auto Y = [&](double y) { return num(s.ascent - y); };
    for (const Contour& c : outlines(g))
        walkContour(c, [&](char op, const Point& a, const Point& b) {
            if (op == 'M') d += "M" + num(a.x) + " " + Y(a.y);
            else if (op == 'L') d += "L" + num(a.x) + " " + Y(a.y);
            else if (op == 'Q') d += "Q" + num(a.x) + " " + Y(a.y) + " " + num(b.x) + " " + Y(b.y);
            else d += "Z";
        });
    return d;
}

std::string svg(const Glyph& g, const Set& s) {
    const double h = s.ascent + s.descent;
    return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " + num(g.advance) + " " + num(h) + "\" width=\"" + num(g.advance) +
           "\" height=\"" + num(h) + "\"><path fill-rule=\"nonzero\" d=\"" + svgPathData(g, s) + "\"/></svg>\n";
}

// ------------------------------------------------------------------ TrueType

namespace {
struct Bytes {
    std::string b;
    void u8(int v) { b += (char)(std::uint8_t)v; }
    void u16(int v) { u8((v >> 8) & 0xFF); u8(v & 0xFF); }
    void s16(int v) { u16((std::uint16_t)(std::int16_t)v); }
    void u32(std::uint32_t v) { u16((int)(v >> 16)); u16((int)(v & 0xFFFF)); }
    void tag(const char* t) { b.append(t, 4); }
    void pad4() { while (b.size() % 4) b += '\0'; }
};
std::uint32_t checksum(const std::string& t) {
    std::uint32_t sum = 0;
    std::string p = t;
    while (p.size() % 4) p += '\0';
    for (size_t i = 0; i < p.size(); i += 4)
        sum += ((std::uint32_t)(std::uint8_t)p[i] << 24) | ((std::uint32_t)(std::uint8_t)p[i + 1] << 16) | ((std::uint32_t)(std::uint8_t)p[i + 2] << 8) |
               (std::uint8_t)p[i + 3];
    return sum;
}
std::string utf16be(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        std::uint32_t c = (std::uint8_t)s[i];
        int n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : 3;
        if (n) c &= (0x3F >> n);
        for (int k = 1; k <= n && i + k < s.size(); ++k) c = (c << 6) | ((std::uint8_t)s[i + k] & 0x3F);
        i += n + 1;
        auto put = [&](std::uint32_t u) { out += (char)(u >> 8); out += (char)(u & 0xFF); };
        if (c >= 0x10000) { c -= 0x10000; put(0xD800 + (c >> 10)); put(0xDC00 + (c & 0x3FF)); }
        else put(c);
    }
    return out;
}
// One glyph's outline as TrueType points (integers, implied on-curve midpoints kept implied as TrueType allows).
struct TtGlyph {
    std::vector<std::vector<Point>> contours;   // rounded
    int xMin = 0, yMin = 0, xMax = 0, yMax = 0, advance = 0, points = 0;
    bool empty = true;
};
TtGlyph ttGlyph(const Glyph& g) {
    TtGlyph t;
    t.advance = (int)std::lround(std::clamp(g.advance, 0.0, 65535.0));
    for (const Contour& c : outlines(g)) {
        if (c.points.size() < 2) continue;
        std::vector<Point> pts;
        for (const Point& p : c.points) pts.push_back({std::round(std::clamp(p.x, -16000.0, 16000.0)), std::round(std::clamp(p.y, -16000.0, 16000.0)), p.on});
        // Two points in the same place one after the other say nothing: drop the second (TrueType renders them, but they
        // upset hinting-free rasterisers' dropout checks).
        std::vector<Point> clean;
        for (const Point& p : pts) if (clean.empty() || !(clean.back().x == p.x && clean.back().y == p.y)) clean.push_back(p);
        while (clean.size() > 1 && clean.front().x == clean.back().x && clean.front().y == clean.back().y) clean.pop_back();
        if (clean.size() < 2) continue;
        for (const Point& p : clean) {
            const int x = (int)p.x, y = (int)p.y;
            if (t.empty) { t.xMin = t.xMax = x; t.yMin = t.yMax = y; t.empty = false; }
            t.xMin = std::min(t.xMin, x); t.xMax = std::max(t.xMax, x);
            t.yMin = std::min(t.yMin, y); t.yMax = std::max(t.yMax, y);
        }
        t.points += (int)clean.size();
        t.contours.push_back(std::move(clean));
    }
    return t;
}
std::string glyfData(const TtGlyph& t) {
    if (t.empty) return {};
    Bytes b;
    b.s16((int)t.contours.size());
    b.s16(t.xMin); b.s16(t.yMin); b.s16(t.xMax); b.s16(t.yMax);
    int end = -1;
    for (const auto& c : t.contours) { end += (int)c.size(); b.u16(end); }
    b.u16(0);   // no instructions
    for (const auto& c : t.contours) for (const Point& p : c) b.u8(p.on ? 1 : 0);   // flags: on-curve, long coordinates
    int last = 0;
    for (const auto& c : t.contours) for (const Point& p : c) { b.s16((int)p.x - last); last = (int)p.x; }
    last = 0;
    for (const auto& c : t.contours) for (const Point& p : c) { b.s16((int)p.y - last); last = (int)p.y; }
    return b.b;
}
std::string psName(const std::string& family) {
    std::string out;
    for (char c : family) if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') out += c;
    if (out.empty()) out = "NorthRaySymbols";
    if (out.size() > 60) out.resize(60);
    return out + "-Regular";
}
}  // namespace

std::string familyName(const Set& s) {
    std::string f;
    for (char c : s.name) if ((unsigned char)c >= 0x20 && c != '"' && c != '\\') f += c;
    while (!f.empty() && f.back() == ' ') f.pop_back();
    while (!f.empty() && f.front() == ' ') f.erase(0, 1);
    if (f.empty()) f = "NorthRay Symbols";
    if (f.size() > 60) f.resize(60);
    return f;
}

std::string slug(const std::string& name) {
    std::string s;
    for (char c : name) {
        const unsigned char u = (unsigned char)c;
        if (std::isalnum(u)) s += (char)std::tolower(u);
        else if (!s.empty() && s.back() != '-') s += '-';
    }
    while (!s.empty() && s.back() == '-') s.pop_back();
    if (s.empty()) s = "symbols";
    if (s.size() > 48) s.resize(48);
    return s;
}

std::string ttf(const Set& s, std::string* error) {
    if (const auto p = problems(s); !p.empty()) { if (error) *error = p.front(); return {}; }
    const int upm = std::clamp(s.unitsPerEm, 16, 16384);
    // The glyphs: .notdef (an empty box), the space, then the set's, ordered by code (cmap needs sorted codes).
    std::vector<const Glyph*> order;
    for (const Glyph& g : s.glyphs) order.push_back(&g);
    std::stable_sort(order.begin(), order.end(), [](const Glyph* a, const Glyph* b) { return a->code < b->code; });
    std::vector<TtGlyph> gl;
    {
        Glyph notdef;
        notdef.advance = upm / 2;
        const double w = upm * 0.4, h = s.ascent * 0.8, t = upm * 0.05;
        notdef.contours.push_back(rect(upm * 0.05, 0, w, h));
        notdef.contours.push_back(reverse(rect(upm * 0.05 + t, t, w - 2 * t, h - 2 * t)));
        gl.push_back(ttGlyph(notdef));
        Glyph space;
        space.advance = upm / 4;
        gl.push_back(ttGlyph(space));
    }
    for (const Glyph* g : order) gl.push_back(ttGlyph(*g));
    const int numGlyphs = (int)gl.size();
    if (numGlyphs > 65535) { if (error) *error = "A font holds at most 65,533 symbols."; return {}; }

    // glyf and loca
    Bytes glyf, loca;
    for (const TtGlyph& t : gl) {
        loca.u32((std::uint32_t)glyf.b.size());
        glyf.b += glyfData(t);
        glyf.pad4();
    }
    loca.u32((std::uint32_t)glyf.b.size());

    int xMin = 0, yMin = 0, xMax = 0, yMax = 0, maxPoints = 0, maxContours = 0, advMax = 0, minLsb = 0, minRsb = 0, maxExtent = 0;
    bool any = false;
    long long advSum = 0;
    int advCount = 0;
    for (const TtGlyph& t : gl) {
        advMax = std::max(advMax, t.advance);
        if (t.advance > 0) { advSum += t.advance; ++advCount; }
        maxPoints = std::max(maxPoints, t.points);
        maxContours = std::max(maxContours, (int)t.contours.size());
        if (t.empty) continue;
        if (!any) { xMin = t.xMin; yMin = t.yMin; xMax = t.xMax; yMax = t.yMax; minLsb = t.xMin; minRsb = t.advance - t.xMax; maxExtent = t.xMax; any = true; }
        xMin = std::min(xMin, t.xMin); yMin = std::min(yMin, t.yMin); xMax = std::max(xMax, t.xMax); yMax = std::max(yMax, t.yMax);
        minLsb = std::min(minLsb, t.xMin); minRsb = std::min(minRsb, t.advance - t.xMax); maxExtent = std::max(maxExtent, t.xMax);
    }

    // head (checkSumAdjustment filled in at the end)
    Bytes head;
    head.u32(0x00010000); head.u32(0x00010000);
    head.u32(0);                       // checkSumAdjustment
    head.u32(0x5F0F3CF5);
    head.u16(0x000B);                  // baseline at 0, lsb at x = 0, integer ppem scaling
    head.u16(upm);
    {
        const std::int64_t secs = (std::int64_t)std::time(nullptr) + 2082844800LL;   // since 1904
        head.u32((std::uint32_t)(secs >> 32)); head.u32((std::uint32_t)secs);
        head.u32((std::uint32_t)(secs >> 32)); head.u32((std::uint32_t)secs);
    }
    head.s16(xMin); head.s16(yMin); head.s16(xMax); head.s16(yMax);
    head.u16(0); head.u16(8); head.s16(2); head.s16(1); head.s16(0);

    Bytes hhea;
    hhea.u32(0x00010000);
    hhea.s16(s.ascent); hhea.s16(-s.descent); hhea.s16(0);
    hhea.u16(advMax); hhea.s16(minLsb); hhea.s16(minRsb); hhea.s16(maxExtent);
    hhea.s16(1); hhea.s16(0); hhea.s16(0);
    for (int i = 0; i < 4; ++i) hhea.s16(0);
    hhea.s16(0); hhea.u16(numGlyphs);

    Bytes hmtx;
    for (const TtGlyph& t : gl) { hmtx.u16(t.advance); hmtx.s16(t.empty ? 0 : t.xMin); }

    Bytes maxp;
    maxp.u32(0x00010000); maxp.u16(numGlyphs); maxp.u16(maxPoints); maxp.u16(maxContours);
    maxp.u16(0); maxp.u16(0); maxp.u16(2);
    for (int i = 0; i < 8; ++i) maxp.u16(0);

    // cmap: format 4 (the Basic Multilingual Plane, for Windows) and format 12 (everything).
    std::vector<std::pair<std::uint32_t, int>> map{{0x20, 1}};
    for (size_t i = 0; i < order.size(); ++i) map.push_back({order[i]->code, (int)i + 2});
    std::sort(map.begin(), map.end());
    Bytes f4;
    {
        std::vector<std::pair<std::uint32_t, int>> bmp;
        for (auto& m : map) if (m.first < 0xFFFF) bmp.push_back(m);
        const int segs = (int)bmp.size() + 1;
        int searchRange = 1, entrySelector = 0;
        while (searchRange * 2 <= segs) { searchRange *= 2; ++entrySelector; }
        searchRange *= 2;
        Bytes body;
        body.u16(segs * 2); body.u16(searchRange); body.u16(entrySelector); body.u16(segs * 2 - searchRange);
        for (auto& m : bmp) body.u16((int)m.first);
        body.u16(0xFFFF);
        body.u16(0);
        for (auto& m : bmp) body.u16((int)m.first);
        body.u16(0xFFFF);
        for (auto& m : bmp) body.u16((m.second - (int)m.first) & 0xFFFF);
        body.u16(1);
        for (int i = 0; i < segs; ++i) body.u16(0);
        f4.u16(4); f4.u16((int)body.b.size() + 6); f4.u16(0);
        f4.b += body.b;
    }
    Bytes f12;
    f12.u16(12); f12.u16(0); f12.u32((std::uint32_t)(16 + 12 * map.size())); f12.u32(0); f12.u32((std::uint32_t)map.size());
    for (auto& m : map) { f12.u32(m.first); f12.u32(m.first); f12.u32((std::uint32_t)m.second); }
    Bytes cmap;
    cmap.u16(0); cmap.u16(2);
    cmap.u16(3); cmap.u16(1); cmap.u32(4 + 8 * 2);
    cmap.u16(3); cmap.u16(10); cmap.u32((std::uint32_t)(4 + 8 * 2 + f4.b.size()));
    cmap.b += f4.b;
    cmap.b += f12.b;

    // name
    const std::string family = familyName(s);
    const std::vector<std::pair<int, std::string>> names = {
        {1, family}, {2, "Regular"}, {3, family + " (NorthRay Glyph)"}, {4, family}, {5, "Version 1.000"}, {6, psName(family)},
        {10, "Made with NorthRay Glyph"}};
    Bytes name, strings;
    name.u16(0); name.u16((int)names.size()); name.u16(6 + 12 * (int)names.size());
    for (auto& [id, text] : names) {
        const std::string u = utf16be(text);
        name.u16(3); name.u16(1); name.u16(0x409); name.u16(id); name.u16((int)u.size()); name.u16((int)strings.b.size());
        strings.b += u;
    }
    name.b += strings.b;

    // OS/2, version 4
    Bytes os2;
    os2.u16(4);
    os2.s16(advCount ? (int)(advSum / advCount) : upm / 2);
    os2.u16(400); os2.u16(5); os2.u16(0);          // weight, width, fsType 0: installable
    os2.s16(upm * 65 / 100); os2.s16(upm * 60 / 100); os2.s16(0); os2.s16(upm * 7 / 100);     // subscript
    os2.s16(upm * 65 / 100); os2.s16(upm * 60 / 100); os2.s16(0); os2.s16(upm * 48 / 100);    // superscript
    os2.s16(upm * 5 / 100); os2.s16(upm * 26 / 100); os2.s16(0);                              // strikeout, family class
    for (int i = 0; i < 10; ++i) os2.u8(0);                                                    // panose
    bool pua = false, latin = true;
    for (auto& m : map) if (m.first >= kPuaFirst && m.first <= kPuaLast) pua = true;
    os2.u32(latin ? 1 : 0); os2.u32(pua ? (1u << 28) : 0); os2.u32(0); os2.u32(0);            // Basic Latin; Private Use Area
    os2.tag("NRSW");
    os2.u16(0x40);                                                                             // regular
    os2.u16((int)std::min<std::uint32_t>(map.front().first, 0xFFFF));
    os2.u16((int)std::min<std::uint32_t>(map.back().first, 0xFFFF));
    os2.s16(s.ascent); os2.s16(-s.descent); os2.s16(0);
    os2.u16(std::max(s.ascent, yMax)); os2.u16(std::max(s.descent, -yMin));
    os2.u32(1); os2.u32(0);                                                                    // code pages: Latin 1
    os2.s16(upm / 2); os2.s16(upm * 7 / 10); os2.u16(0); os2.u16(0x20); os2.u16(1);

    Bytes post;
    post.u32(0x00030000); post.u32(0); post.s16(-upm / 10); post.s16(upm / 20);
    post.u32(0); post.u32(0); post.u32(0); post.u32(0); post.u32(0);

    // The table directory, by tag.
    std::vector<std::pair<std::string, std::string>> tables = {
        {"OS/2", os2.b}, {"cmap", cmap.b}, {"glyf", glyf.b}, {"head", head.b}, {"hhea", hhea.b}, {"hmtx", hmtx.b},
        {"loca", loca.b}, {"maxp", maxp.b}, {"name", name.b}, {"post", post.b}};
    std::sort(tables.begin(), tables.end());
    const int n = (int)tables.size();
    int searchRange = 1, entrySelector = 0;
    while (searchRange * 2 <= n) { searchRange *= 2; ++entrySelector; }
    searchRange *= 16;
    Bytes out;
    out.u32(0x00010000); out.u16(n); out.u16(searchRange); out.u16(entrySelector); out.u16(n * 16 - searchRange);
    std::uint32_t offset = 12 + 16 * n;
    size_t headOffset = 0;
    for (auto& [tag, data] : tables) {
        out.tag(tag.c_str());
        out.u32(checksum(data)); out.u32(offset); out.u32((std::uint32_t)data.size());
        if (tag == "head") headOffset = offset;
        offset += (std::uint32_t)((data.size() + 3) / 4 * 4);
    }
    for (auto& [tag, data] : tables) { out.b += data; out.pad4(); }
    const std::uint32_t adj = 0xB1B0AFBAu - checksum(out.b);
    for (int i = 0; i < 4; ++i) out.b[headOffset + 8 + i] = (char)((adj >> (24 - 8 * i)) & 0xFF);
    return out.b;
}

// ------------------------------------------------------------------ the shared catalogue

namespace {
json readCatalogue(const fs::path& dir) {
    std::string text;
    if (!readFile(dir / "catalogue.json", text)) return json{{"sets", json::array()}};
    json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("sets") || !j["sets"].is_array()) j = json{{"sets", json::array()}};
    return j;
}
}  // namespace

std::string sharedFolder(const std::string& localAppData) {
    std::string base = localAppData;
    while (!base.empty() && (base.back() == '\\' || base.back() == '/')) base.pop_back();
#ifdef _WIN32
    return base + "\\NorthRay\\Symbols";
#else
    return base + "/NorthRay/Symbols";
#endif
}

std::vector<std::string> fontFiles(const std::string& folder) {
    std::vector<std::string> out;
    for (const Published& p : catalogue(folder)) {
        const fs::path f = u8path(folder) / u8path(p.font);
#if defined(__cpp_char8_t)
        const std::u8string u = f.u8string();
        out.emplace_back(u.begin(), u.end());
#else
        out.push_back(f.u8string());
#endif
    }
    return out;
}

std::string stamp(const std::string& folder) {
    std::string s;
    std::error_code ec;
    const fs::path dir = u8path(folder);
    auto add = [&](const fs::path& p) {
        const auto t = fs::last_write_time(p, ec);
        const auto size = fs::file_size(p, ec);
        if (!ec) s += std::to_string((long long)t.time_since_epoch().count()) + ":" + std::to_string((unsigned long long)size) + ";";
        ec.clear();
    };
    add(dir / "catalogue.json");
    for (const Published& p : catalogue(folder)) add(dir / u8path(p.font));
    return s;
}

bool publish(const Set& s, const std::string& folder, std::string* error) {
    const fs::path dir = u8path(folder);
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::string font = ttf(s, error);
    if (font.empty()) return false;
    const std::string base = slug(s.name);
    if (!writeFile(dir / (base + ".ttf"), font) || !writeFile(dir / (base + ".nrglyph"), toJson(s))) {
        if (error) *error = "The symbols couldn't be written to " + folder + ".";
        return false;
    }
    json cat = readCatalogue(dir);
    json entry = {{"name", s.name}, {"family", familyName(s)}, {"font", base + ".ttf"}, {"source", base + ".nrglyph"}, {"glyphs", json::array()}};
    if (!s.world.empty()) { entry["world"] = s.world; entry["worldName"] = s.worldName; }
    for (const Glyph& g : s.glyphs) {
        json it = {{"name", g.name}, {"code", g.code}};
        if (!g.description.empty()) it["description"] = g.description;   // an ebook's alt text (0.2)
        if (!g.tags.empty()) it["tags"] = g.tags;
        entry["glyphs"].push_back(it);
    }
    json sets = json::array();
    for (const json& e : cat["sets"]) if (e.is_object() && e.value("font", "") != base + ".ttf") sets.push_back(e);
    sets.push_back(entry);
    cat["sets"] = sets;
    cat["format"] = "nrglyph-catalogue";
    cat["version"] = 1;
    if (!writeFile(dir / "catalogue.json", cat.dump(1))) { if (error) *error = "The catalogue couldn't be written."; return false; }
    return true;
}

bool saveDrawing(const Set& s, const std::string& folder, std::string* error) {
    const fs::path dir = u8path(folder);
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (!writeFile(dir / (slug(s.name) + ".nrglyph"), toJson(s))) { if (error) *error = "The drawing couldn't be saved."; return false; }
    return true;
}

std::string fontFileOf(const Set& s) { return slug(s.name) + ".ttf"; }

bool unpublish(const std::string& name, const std::string& folder, std::string* error) {
    const fs::path dir = u8path(folder);
    json cat = readCatalogue(dir);
    json sets = json::array();
    bool found = false;
    for (const json& e : cat["sets"]) {
        if (e.is_object() && e.value("name", "") == name) {
            found = true;
            std::error_code ec;
            for (const char* k : {"font", "source"}) {
                const std::string f = e.value(k, "");
                if (!f.empty() && f.find('/') == std::string::npos && f.find('\\') == std::string::npos) fs::remove(dir / u8path(f), ec);
            }
            continue;
        }
        sets.push_back(e);
    }
    if (!found) return true;
    cat["sets"] = sets;
    if (!writeFile(dir / "catalogue.json", cat.dump(1))) { if (error) *error = "The catalogue couldn't be written."; return false; }
    return true;
}

std::vector<Published> catalogue(const std::string& folder) {
    std::vector<Published> out;
    const fs::path dir = u8path(folder);
    const json cat = readCatalogue(dir);
    for (const json& e : cat["sets"]) {
        if (!e.is_object()) continue;
        Published p;
        p.name = e.value("name", "");
        p.family = e.value("family", "");
        p.font = e.value("font", "");
        p.source = e.value("source", "");
        p.world = e.value("world", "");
        p.worldName = e.value("worldName", "");
        // Only names in the folder: a catalogue never points elsewhere.
        if (p.font.empty() || p.font.find_first_of("/\\") != std::string::npos || p.source.find_first_of("/\\") != std::string::npos) continue;
        std::error_code ec;
        if (!fs::exists(dir / u8path(p.font), ec)) continue;
        if (e.contains("glyphs") && e["glyphs"].is_array())
            for (const json& g : e["glyphs"])
                if (g.is_object()) {
                    Published::Item it{g.value("name", ""), g.value("code", 0u), g.value("description", ""), {}};
                    if (g.contains("tags") && g["tags"].is_array())
                        for (const json& t : g["tags"]) if (t.is_string()) it.tags.push_back(t.get<std::string>());
                    p.glyphs.push_back(std::move(it));
                }
        out.push_back(std::move(p));
    }
    return out;
}

// ------------------------------------------------------------------ Writing Studio and Glyph (0.3)

bool Usage::Book::keeps(const std::string& font) const { return std::find(kept.begin(), kept.end(), font) != kept.end(); }

std::string usageJson(const Usage& u) {
    json j = {{"format", "nrglyph-usage"}, {"version", 1}, {"books", json::array()}, {"worlds", json::array()}};
    for (const auto& b : u.books) {
        json uses = json::array();
        for (const auto& x : b.uses) uses.push_back({{"font", x.font}, {"code", x.code}});
        j["books"].push_back({{"id", b.id}, {"title", b.title}, {"world", b.world}, {"published", b.published}, {"uses", uses}, {"kept", b.kept}});
    }
    for (const auto& w : u.worlds) j["worlds"].push_back({{"id", w.id}, {"name", w.name}});
    return j.dump(1);
}

Usage usageFromJson(const std::string& text) {
    Usage u;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || j.value("format", "") != "nrglyph-usage") return u;
    if (j.contains("books") && j["books"].is_array())
        for (const json& b : j["books"]) {
            if (!b.is_object()) continue;
            Usage::Book book;
            book.id = b.value("id", "");
            book.title = b.value("title", "");
            book.world = b.value("world", "");
            book.published = b.value("published", false);
            if (b.contains("uses") && b["uses"].is_array())
                for (const json& x : b["uses"])
                    if (x.is_object()) book.uses.push_back({x.value("font", ""), x.value("code", 0u)});
            if (b.contains("kept") && b["kept"].is_array())
                for (const json& k : b["kept"]) if (k.is_string()) book.kept.push_back(k.get<std::string>());
            if (!book.id.empty()) u.books.push_back(std::move(book));
        }
    if (j.contains("worlds") && j["worlds"].is_array())
        for (const json& w : j["worlds"])
            if (w.is_object() && !w.value("id", "").empty()) u.worlds.push_back({w.value("id", ""), w.value("name", "")});
    return u;
}

bool writeUsage(const Usage& u, const std::string& folder, std::string* error) {
    const fs::path dir = u8path(folder);
    std::error_code ec;
    fs::create_directories(dir, ec);
    const std::string text = usageJson(u);
    std::string old;
    if (readFile(dir / "usage.json", old) && old == text) return true;
    if (!writeFile(dir / "usage.json", text)) { if (error) *error = "The usage list couldn't be written."; return false; }
    return true;
}

Usage readUsage(const std::string& folder) {
    std::string text;
    if (!readFile(u8path(folder) / "usage.json", text)) return {};
    return usageFromJson(text);
}

std::vector<const Usage::Book*> booksUsing(const Usage& u, const std::string& font, std::uint32_t code) {
    std::vector<const Usage::Book*> out;
    for (const auto& b : u.books)
        for (const auto& x : b.uses)
            if (x.font == font && x.code == code) { out.push_back(&b); break; }
    return out;
}

bool sendRequests(const std::vector<Request>& rs, const std::string& folder, std::string* error) {
    if (rs.empty()) return true;
    const fs::path dir = u8path(folder) / "requests";
    std::error_code ec;
    fs::create_directories(dir, ec);
    static int counter = 0;
    char stamp[48];
    std::snprintf(stamp, sizeof stamp, "%lld-%d", (long long)std::time(nullptr), ++counter);
    json a = json::array();
    for (const auto& r : rs) a.push_back({{"book", r.book}, {"font", r.font}, {"keep", r.keep}});
    // A unique name each time, written whole and then renamed into place (writeFile), so Writing Studio never reads half.
    fs::path p = dir / (std::string(stamp) + ".json");
    for (int k = 2; fs::exists(p, ec); ++k) p = dir / (std::string(stamp) + "-" + std::to_string(k) + ".json");
    if (!writeFile(p, json{{"format", "nrglyph-requests"}, {"requests", a}}.dump())) {
        if (error) *error = "The request couldn't be written.";
        return false;
    }
    return true;
}

std::vector<std::pair<std::string, Request>> pendingRequests(const std::string& folder) {
    std::vector<std::pair<std::string, Request>> out;
    const fs::path dir = u8path(folder) / "requests";
    std::error_code ec;
    std::vector<fs::path> files;
    for (auto& e : fs::directory_iterator(dir, ec))
        if (e.path().extension() == ".json") files.push_back(e.path());
    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        std::error_code e1, e2;
        const auto ta = fs::last_write_time(a, e1), tb = fs::last_write_time(b, e2);
        return ta != tb ? ta < tb : a.filename() < b.filename();
    });
    for (const fs::path& p : files) {
        std::string text;
        if (!readFile(p, text)) continue;
        const json j = json::parse(text, nullptr, false);
        const std::string name = p.u8string().empty() ? std::string() : std::string(reinterpret_cast<const char*>(p.u8string().c_str()));
        if (!j.is_object() || !j.contains("requests") || !j["requests"].is_array()) { out.push_back({name, Request{}}); continue; }
        bool any = false;
        for (const json& r : j["requests"])
            if (r.is_object() && !r.value("book", "").empty() && !r.value("font", "").empty()) {
                out.push_back({name, Request{r.value("book", ""), r.value("font", ""), r.value("keep", true)}});
                any = true;
            }
        if (!any) out.push_back({name, Request{}});   // nothing in it: still to be cleared away
    }
    return out;
}

void doneWith(const std::string& file) {
    std::error_code ec;
    fs::remove(u8path(file), ec);
}

}  // namespace glyph

