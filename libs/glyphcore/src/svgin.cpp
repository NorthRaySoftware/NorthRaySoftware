// NorthRay Glyph 0.2: SVG files into outlines. Paths (every command, arcs included), rectangles (rounded too), circles,
// ellipses, polygons, polylines and lines; groups with their transforms; fills (non-zero or even-odd), strokes outlined
// at their width, and white shapes cutting out what's under them, as an icon drawn white-on-black means. Pictures, text,
// gradients' colours and <use> copies are left out and named.
#include "glyph/tools.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>

namespace glyph {

namespace {
constexpr double kPi = 3.14159265358979323846;

struct M { double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0; };   // x' = a x + c y + e, y' = b x + d y + f
M mul(const M& p, const M& q) {   // p after q
    return {p.a * q.a + p.c * q.b, p.b * q.a + p.d * q.b, p.a * q.c + p.c * q.d, p.b * q.c + p.d * q.d,
            p.a * q.e + p.c * q.f + p.e, p.b * q.e + p.d * q.f + p.f};
}
XY apply(const M& m, XY p) { return {m.a * p.x + m.c * p.y + m.e, m.b * p.x + m.d * p.y + m.f}; }

// Numbers in path data and lists: "1e-5", "-.5.5" (two numbers), "10-5".
struct Nums {
    const char* p;
    const char* end;
    void skip() { while (p < end && (std::isspace((unsigned char)*p) || *p == ',')) ++p; }
    bool more() { skip(); return p < end && (std::isdigit((unsigned char)*p) || *p == '-' || *p == '+' || *p == '.'); }
    bool num(double& v) {
        skip();
        if (p >= end) return false;
        const char* s = p;
        if (*p == '+' || *p == '-') ++p;
        bool digits = false, dot = false;
        while (p < end && (std::isdigit((unsigned char)*p) || (*p == '.' && !dot))) { if (*p == '.') dot = true; else digits = true; ++p; }
        if (!digits) { p = s; return false; }
        if (p < end && (*p == 'e' || *p == 'E')) {
            const char* e = p++;
            if (p < end && (*p == '+' || *p == '-')) ++p;
            if (p < end && std::isdigit((unsigned char)*p)) { while (p < end && std::isdigit((unsigned char)*p)) ++p; }
            else p = e;
        }
        v = std::strtod(std::string(s, p).c_str(), nullptr);
        return std::isfinite(v);
    }
    bool flag(bool& v) {   // an arc's flag: one digit, maybe with nothing after it
        skip();
        if (p < end && (*p == '0' || *p == '1')) { v = *p == '1'; ++p; return true; }
        return false;
    }
};

double number(const std::string& s, double dflt = 0) {
    Nums n{s.c_str(), s.c_str() + s.size()};
    double v = dflt;
    return n.num(v) ? v : dflt;
}

M parseTransform(const std::string& t) {
    M m;
    size_t i = 0;
    while (i < t.size()) {
        while (i < t.size() && !std::isalpha((unsigned char)t[i])) ++i;
        size_t j = i;
        while (j < t.size() && std::isalpha((unsigned char)t[j])) ++j;
        const std::string name = t.substr(i, j - i);
        const size_t open = t.find('(', j), close = t.find(')', j);
        if (name.empty() || open == std::string::npos || close == std::string::npos || close < open) break;
        const std::string args = t.substr(open + 1, close - open - 1);
        Nums n{args.c_str(), args.c_str() + args.size()};
        std::vector<double> v;
        double x;
        while (n.num(x)) v.push_back(x);
        M k;
        if (name == "matrix" && v.size() >= 6) k = {v[0], v[1], v[2], v[3], v[4], v[5]};
        else if (name == "translate" && !v.empty()) k.e = v[0], k.f = v.size() > 1 ? v[1] : 0;
        else if (name == "scale" && !v.empty()) k.a = v[0], k.d = v.size() > 1 ? v[1] : v[0];
        else if (name == "rotate" && !v.empty()) {
            const double r = v[0] * kPi / 180, c = std::cos(r), s = std::sin(r);
            k = {c, s, -s, c, 0, 0};
            if (v.size() >= 3) k = mul(mul(M{1, 0, 0, 1, v[1], v[2]}, k), M{1, 0, 0, 1, -v[1], -v[2]});
        } else if (name == "skewX" && !v.empty()) k.c = std::tan(v[0] * kPi / 180);
        else if (name == "skewY" && !v.empty()) k.b = std::tan(v[0] * kPi / 180);
        m = mul(m, k);
        i = close + 1;
    }
    return m;
}

// ---- a tiny XML reader: elements with attributes, in order, with their depth
struct Tag { std::string name; std::map<std::string, std::string> attrs; bool close = false, selfClose = false; };
std::vector<Tag> readTags(const std::string& x) {
    std::vector<Tag> out;
    size_t i = 0;
    while ((i = x.find('<', i)) != std::string::npos) {
        if (x.compare(i, 4, "<!--") == 0) { const size_t e = x.find("-->", i); if (e == std::string::npos) break; i = e + 3; continue; }
        if (x.compare(i, 9, "<![CDATA[") == 0) { const size_t e = x.find("]]>", i); if (e == std::string::npos) break; i = e + 3; continue; }
        if (x.compare(i, 2, "<?") == 0 || x.compare(i, 2, "<!") == 0) { const size_t e = x.find('>', i); if (e == std::string::npos) break; i = e + 1; continue; }
        Tag t;
        size_t j = i + 1;
        if (j < x.size() && x[j] == '/') { t.close = true; ++j; }
        size_t k = j;
        while (k < x.size() && !std::isspace((unsigned char)x[k]) && x[k] != '>' && x[k] != '/') ++k;
        t.name = x.substr(j, k - j);
        if (const size_t colon = t.name.find(':'); colon != std::string::npos) t.name = t.name.substr(colon + 1);   // svg:path
        // Attributes.
        while (k < x.size() && x[k] != '>') {
            while (k < x.size() && std::isspace((unsigned char)x[k])) ++k;
            if (k < x.size() && x[k] == '/') { t.selfClose = true; ++k; continue; }
            if (k >= x.size() || x[k] == '>') break;
            size_t n0 = k;
            while (k < x.size() && x[k] != '=' && !std::isspace((unsigned char)x[k]) && x[k] != '>' && x[k] != '/') ++k;
            std::string name = x.substr(n0, k - n0);
            while (k < x.size() && std::isspace((unsigned char)x[k])) ++k;
            if (k < x.size() && x[k] == '=') {
                ++k;
                while (k < x.size() && std::isspace((unsigned char)x[k])) ++k;
                if (k < x.size() && (x[k] == '"' || x[k] == '\'')) {
                    const char q = x[k];
                    const size_t e = x.find(q, k + 1);
                    if (e == std::string::npos) { k = x.size(); break; }
                    t.attrs[name] = x.substr(k + 1, e - k - 1);
                    k = e + 1;
                }
            } else if (name.empty()) ++k;
        }
        out.push_back(std::move(t));
        i = k + 1;
    }
    return out;
}

std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }
std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

struct Style {
    std::string fill = "black", stroke = "none", fillRule = "nonzero";
    double strokeWidth = 1;
    bool hidden = false;
    M m;
};
void applyStyle(Style& s, const std::map<std::string, std::string>& a) {
    auto set = [&](const std::string& k, const std::string& v0) {
        const std::string v = lower(trim(v0));
        if (k == "fill") s.fill = v;
        else if (k == "stroke") s.stroke = v;
        else if (k == "fill-rule") s.fillRule = v;
        else if (k == "stroke-width") s.strokeWidth = number(v, s.strokeWidth);
        else if ((k == "display" && v == "none") || (k == "visibility" && v == "hidden")) s.hidden = true;
        else if (k == "opacity" || k == "fill-opacity") { if (number(v, 1) <= 0.01 && k == "opacity") s.hidden = true; }
    };
    for (const auto& [k, v] : a) set(k, v);
    if (auto it = a.find("style"); it != a.end()) {
        std::string st = it->second;
        size_t i = 0;
        while (i < st.size()) {
            const size_t semi = std::min(st.find(';', i), st.size());
            const std::string part = st.substr(i, semi - i);
            if (const size_t colon = part.find(':'); colon != std::string::npos) set(trim(part.substr(0, colon)), part.substr(colon + 1));
            i = semi + 1;
        }
    }
}
bool isNone(const std::string& c) { return c.empty() || c == "none" || c == "transparent"; }
bool isWhite(const std::string& c) {
    return c == "white" || c == "#fff" || c == "#ffffff" || c == "#fefefe" || c == "rgb(255,255,255)" || c == "rgb(255, 255, 255)";
}

// ---- a subpath, in the file's units, as on-curve points and control points (quadratics), after the transform.
struct Sub { std::vector<Point> pts; bool closed = false; };

void cubicTo(std::vector<Point>& pts, XY p0, XY p1, XY p2, XY p3, double tol) {
    auto lerp = [](XY a, XY b, double t) { return XY{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; };
    auto blossom = [&](double t1, double t2, double t3) {
        const XY a1 = lerp(p0, p1, t1), b1 = lerp(p1, p2, t1), c1 = lerp(p2, p3, t1);
        return lerp(lerp(a1, b1, t2), lerp(b1, c1, t2), t3);
    };
    const XY d3{p3.x - 3 * p2.x + 3 * p1.x - p0.x, p3.y - 3 * p2.y + 3 * p1.y - p0.y};
    const double e1 = std::sqrt(3.0) / 36 * std::hypot(d3.x, d3.y);
    const int n = std::clamp((int)std::ceil(std::cbrt(e1 / std::max(0.01, tol))), 1, 24);
    for (int i = 0; i < n; ++i) {
        const double a = (double)i / n, b = (double)(i + 1) / n;
        const XY q0 = blossom(a, a, a), q1 = blossom(a, a, b), q2 = blossom(a, b, b), q3 = blossom(b, b, b);
        pts.push_back({(3 * (q1.x + q2.x) - q0.x - q3.x) / 4, (3 * (q1.y + q2.y) - q0.y - q3.y) / 4, false});
        pts.push_back({q3.x, q3.y, true});
    }
}

void arcTo(std::vector<Point>& pts, XY p0, double rx, double ry, double phiDeg, bool large, bool sweep, XY p, double tol) {
    if (rx == 0 || ry == 0) { pts.push_back({p.x, p.y, true}); return; }
    rx = std::fabs(rx);
    ry = std::fabs(ry);
    const double phi = phiDeg * kPi / 180, cs = std::cos(phi), sn = std::sin(phi);
    const double dx = (p0.x - p.x) / 2, dy = (p0.y - p.y) / 2;
    const double x1 = cs * dx + sn * dy, y1 = -sn * dx + cs * dy;
    const double lam = x1 * x1 / (rx * rx) + y1 * y1 / (ry * ry);
    if (lam > 1) { rx *= std::sqrt(lam); ry *= std::sqrt(lam); }
    double num = rx * rx * ry * ry - rx * rx * y1 * y1 - ry * ry * x1 * x1;
    const double den = rx * rx * y1 * y1 + ry * ry * x1 * x1;
    double k = den > 0 ? std::sqrt(std::max(0.0, num / den)) : 0;
    if (large == sweep) k = -k;
    const double cx1 = k * rx * y1 / ry, cy1 = -k * ry * x1 / rx;
    const double cx = cs * cx1 - sn * cy1 + (p0.x + p.x) / 2, cy = sn * cx1 + cs * cy1 + (p0.y + p.y) / 2;
    auto ang = [](double ux, double uy, double vx, double vy) {
        const double a = std::atan2(ux * vy - uy * vx, ux * vx + uy * vy);
        return a;
    };
    const double t1 = ang(1, 0, (x1 - cx1) / rx, (y1 - cy1) / ry);
    double dt = ang((x1 - cx1) / rx, (y1 - cy1) / ry, (-x1 - cx1) / rx, (-y1 - cy1) / ry);
    if (!sweep && dt > 0) dt -= 2 * kPi;
    if (sweep && dt < 0) dt += 2 * kPi;
    const int segs = std::max(1, (int)std::ceil(std::fabs(dt) / (kPi / 2)));
    const double step = dt / segs, kappa = 4.0 / 3 * std::tan(step / 4);
    auto at = [&](double t) { return XY{cx + rx * std::cos(t) * cs - ry * std::sin(t) * sn, cy + rx * std::cos(t) * sn + ry * std::sin(t) * cs}; };
    auto dAt = [&](double t) { return XY{-rx * std::sin(t) * cs - ry * std::cos(t) * sn, -rx * std::sin(t) * sn + ry * std::cos(t) * cs}; };
    double t = t1;
    XY a = p0;
    for (int i = 0; i < segs; ++i) {
        const double tn = t + step;
        const XY b = i == segs - 1 ? p : at(tn), da = dAt(t), db = dAt(tn);
        cubicTo(pts, a, {a.x + kappa * da.x, a.y + kappa * da.y}, {b.x - kappa * db.x, b.y - kappa * db.y}, b, tol);
        a = b;
        t = tn;
    }
}

std::vector<Sub> parsePath(const std::string& d, const M& m, double tol) {
    std::vector<Sub> out;
    Nums n{d.c_str(), d.c_str() + d.size()};
    XY cur{0, 0}, start{0, 0}, lastCtrl{0, 0};
    char lastCmd = 0;
    Sub sub;
    auto flush = [&] { if (sub.pts.size() >= 2) out.push_back(sub); sub = {}; };
    auto put = [&](XY p) { sub.pts.push_back({p.x, p.y, true}); };
    auto putCtrl = [&](XY p) { sub.pts.push_back({p.x, p.y, false}); };
    char cmd = 0;
    while (true) {
        n.skip();
        if (n.p >= n.end) break;
        if (std::isalpha((unsigned char)*n.p)) cmd = *n.p++;
        else if (!cmd) break;
        const bool rel = std::islower((unsigned char)cmd) != 0;
        const char C = (char)std::toupper((unsigned char)cmd);
        double v[7];
        auto rd = [&](int k) { for (int i = 0; i < k; ++i) if (!n.num(v[i])) return false; return true; };
        XY base = rel ? cur : XY{0, 0};
        if (C == 'Z') {
            sub.closed = true;
            flush();
            cur = start;
            lastCmd = 'Z';
            cmd = 0;
            continue;
        }
        if (C == 'M') {
            if (!rd(2)) break;
            flush();
            cur = {base.x + v[0], base.y + v[1]};
            start = cur;
            put(cur);
            cmd = rel ? 'l' : 'L';   // more pairs after a move are lines
            lastCmd = 'M';
            continue;
        }
        if (sub.pts.empty()) put(cur);
        if (C == 'L') { if (!rd(2)) break; cur = {base.x + v[0], base.y + v[1]}; put(cur); }
        else if (C == 'H') { if (!rd(1)) break; cur.x = (rel ? cur.x : 0) + v[0]; put(cur); }
        else if (C == 'V') { if (!rd(1)) break; cur.y = (rel ? cur.y : 0) + v[0]; put(cur); }
        else if (C == 'Q') {
            if (!rd(4)) break;
            const XY c1{base.x + v[0], base.y + v[1]}, p{base.x + v[2], base.y + v[3]};
            putCtrl(c1); put(p); lastCtrl = c1; cur = p;
        } else if (C == 'T') {
            if (!rd(2)) break;
            const XY c1 = (lastCmd == 'Q' || lastCmd == 'T') ? XY{2 * cur.x - lastCtrl.x, 2 * cur.y - lastCtrl.y} : cur;
            const XY p{base.x + v[0], base.y + v[1]};
            putCtrl(c1); put(p); lastCtrl = c1; cur = p;
        } else if (C == 'C') {
            if (!rd(6)) break;
            const XY c1{base.x + v[0], base.y + v[1]}, c2{base.x + v[2], base.y + v[3]}, p{base.x + v[4], base.y + v[5]};
            cubicTo(sub.pts, cur, c1, c2, p, tol); lastCtrl = c2; cur = p;
        } else if (C == 'S') {
            if (!rd(4)) break;
            const XY c1 = (lastCmd == 'C' || lastCmd == 'S') ? XY{2 * cur.x - lastCtrl.x, 2 * cur.y - lastCtrl.y} : cur;
            const XY c2{base.x + v[0], base.y + v[1]}, p{base.x + v[2], base.y + v[3]};
            cubicTo(sub.pts, cur, c1, c2, p, tol); lastCtrl = c2; cur = p;
        } else if (C == 'A') {
            bool la = false, sw = false;
            if (!n.num(v[0]) || !n.num(v[1]) || !n.num(v[2]) || !n.flag(la) || !n.flag(sw) || !n.num(v[3]) || !n.num(v[4])) break;
            const XY p{base.x + v[3], base.y + v[4]};
            arcTo(sub.pts, cur, v[0], v[1], v[2], la, sw, p, tol);
            cur = p;
        } else break;
        lastCmd = C;
    }
    flush();
    // The transform: affine, so quadratics stay quadratics.
    for (Sub& s : out) {
        for (Point& p : s.pts) { const XY q = apply(m, {p.x, p.y}); p.x = q.x; p.y = q.y; }
        // A closed subpath ending where it began: drop the repeat.
        if (s.closed && s.pts.size() > 2 && s.pts.back().on && std::fabs(s.pts.back().x - s.pts.front().x) < 1e-9 && std::fabs(s.pts.back().y - s.pts.front().y) < 1e-9)
            s.pts.pop_back();
    }
    return out;
}

std::string fmt(double v) { char b[40]; std::snprintf(b, sizeof b, "%.6g", v); return b; }

std::string shapePath(const Tag& t) {
    auto at = [&](const char* k, double d = 0) { auto it = t.attrs.find(k); return it == t.attrs.end() ? d : number(it->second, d); };
    if (t.name == "path") { auto it = t.attrs.find("d"); return it == t.attrs.end() ? std::string() : it->second; }
    if (t.name == "rect") {
        const double x = at("x"), y = at("y"), w = at("width"), h = at("height");
        if (w <= 0 || h <= 0) return {};
        double rx = at("rx", -1), ry = at("ry", -1);
        if (rx < 0) rx = ry;
        if (ry < 0) ry = rx;
        rx = std::clamp(rx, 0.0, w / 2);
        ry = std::clamp(ry, 0.0, h / 2);
        if (rx <= 0) return "M" + fmt(x) + " " + fmt(y) + "H" + fmt(x + w) + "V" + fmt(y + h) + "H" + fmt(x) + "Z";
        return "M" + fmt(x + rx) + " " + fmt(y) + "H" + fmt(x + w - rx) + "A" + fmt(rx) + " " + fmt(ry) + " 0 0 1 " + fmt(x + w) + " " + fmt(y + ry) +
               "V" + fmt(y + h - ry) + "A" + fmt(rx) + " " + fmt(ry) + " 0 0 1 " + fmt(x + w - rx) + " " + fmt(y + h) + "H" + fmt(x + rx) + "A" + fmt(rx) +
               " " + fmt(ry) + " 0 0 1 " + fmt(x) + " " + fmt(y + h - ry) + "V" + fmt(y + ry) + "A" + fmt(rx) + " " + fmt(ry) + " 0 0 1 " + fmt(x + rx) + " " + fmt(y) + "Z";
    }
    if (t.name == "circle" || t.name == "ellipse") {
        const double cx = at("cx"), cy = at("cy");
        const double rx = t.name == "circle" ? at("r") : at("rx"), ry = t.name == "circle" ? at("r") : at("ry");
        if (rx <= 0 || ry <= 0) return {};
        return "M" + fmt(cx - rx) + " " + fmt(cy) + "A" + fmt(rx) + " " + fmt(ry) + " 0 1 1 " + fmt(cx + rx) + " " + fmt(cy) + "A" + fmt(rx) + " " + fmt(ry) +
               " 0 1 1 " + fmt(cx - rx) + " " + fmt(cy) + "Z";
    }
    if (t.name == "line") return "M" + fmt(at("x1")) + " " + fmt(at("y1")) + "L" + fmt(at("x2")) + " " + fmt(at("y2"));
    if (t.name == "polygon" || t.name == "polyline") {
        auto it = t.attrs.find("points");
        if (it == t.attrs.end()) return {};
        Nums n{it->second.c_str(), it->second.c_str() + it->second.size()};
        std::string d;
        double x, y;
        bool first = true;
        while (n.num(x) && n.num(y)) { d += (first ? "M" : "L") + fmt(x) + " " + fmt(y); first = false; }
        if (!d.empty() && t.name == "polygon") d += "Z";
        return d;
    }
    return {};
}

double polyArea(const Poly& p) {
    double a = 0;
    for (size_t i = 0; i < p.size(); ++i) { const XY& u = p[i]; const XY& v = p[(i + 1) % p.size()]; a += u.x * v.y - v.x * u.y; }
    return a / 2;
}
bool insidePoly(const Poly& p, double x, double y) {
    bool in = false;
    for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++)
        if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in;
    return in;
}
}  // namespace

SvgImport importSvg(const std::string& text, const Set& set) {
    SvgImport r;
    const std::vector<Tag> tags = readTags(text);
    const Tag* root = nullptr;
    for (const Tag& t : tags) if (!t.close && t.name == "svg") { root = &t; break; }
    if (!root) { r.error = "It isn't an SVG file."; return r; }
    // The file's box: its viewBox, else its width and height.
    double vx = 0, vy = 0, vw = 0, vh = 0;
    if (auto it = root->attrs.find("viewBox"); it != root->attrs.end()) {
        Nums n{it->second.c_str(), it->second.c_str() + it->second.size()};
        n.num(vx); n.num(vy); n.num(vw); n.num(vh);
    }
    if (vw <= 0 || vh <= 0) {
        vw = root->attrs.count("width") ? number(root->attrs.at("width")) : 0;
        vh = root->attrs.count("height") ? number(root->attrs.at("height")) : 0;
        vx = vy = 0;
    }
    const double em = set.ascent + set.descent;
    // Font units from the file's: its box's height is the em, its top the em's top (as Glyph's own SVGs are made).
    const double k = vh > 0 ? em / vh : 1;
    const M toFont{k, 0, 0, -k, -vx * k, set.ascent + vy * k};
    const double tol = 0.4 / std::max(1e-9, k);   // curve accuracy in the file's units: under half a font unit
    std::vector<Style> stack{Style{}};
    stack[0].m = toFont;
    int skipDepth = 0, pictures = 0, texts = 0, uses = 0, depth = 0;
    std::vector<Contour> shapes;
    for (const Tag& t : tags) {
        if (t.close) {
            if (skipDepth && depth == skipDepth) skipDepth = 0;
            if (depth > 0) { --depth; if (stack.size() > 1) stack.pop_back(); }
            continue;
        }
        if (t.name == "svg" && &t == root) {
            // The root's own style, but not its box (already used).
            Style s = stack.back();
            applyStyle(s, t.attrs);
            stack.back() = s;
            if (!t.selfClose) { ++depth; stack.push_back(stack.back()); }
            continue;
        }
        Style s = stack.back();
        applyStyle(s, t.attrs);
        if (auto it = t.attrs.find("transform"); it != t.attrs.end()) s.m = mul(s.m, parseTransform(it->second));
        const bool container = !t.selfClose;
        if (container) { ++depth; stack.push_back(s); }
        if (skipDepth) continue;
        static const char* kSkip[] = {"defs", "clipPath", "mask", "symbol", "pattern", "marker", "linearGradient", "radialGradient", "style", "title", "desc", "metadata", "filter"};
        bool skipThis = false;
        for (const char* n : kSkip) if (t.name == n) skipThis = true;
        if (skipThis) { if (container) skipDepth = depth; continue; }
        if (t.name == "image") { ++pictures; continue; }
        if (t.name == "text") { ++texts; if (container) skipDepth = depth; continue; }
        if (t.name == "use") { ++uses; continue; }
        if (s.hidden) { if (container) skipDepth = depth; continue; }
        const std::string d = shapePath(t);
        if (d.empty()) continue;
        const std::vector<Sub> subs = parsePath(d, s.m, tol);
        if (subs.empty()) continue;
        std::vector<Contour> mine;
        const bool fills = !isNone(s.fill) && t.name != "line" && t.name != "polyline";
        const bool polylineFill = t.name == "polyline" && !isNone(s.fill);
        if (fills || polylineFill) {
            for (const Sub& sb : subs) if (sb.pts.size() >= 3) mine.push_back(Contour{sb.pts});
            // Which way round: even-odd by how deep each sits; non-zero keeps the drawing's own turns, the outermost
            // clockwise.
            std::vector<Poly> ps;
            for (const Contour& c : mine) ps.push_back(flatten(c, 1));
            if (s.fillRule == "evenodd") {
                for (size_t i = 0; i < mine.size(); ++i) {
                    if (ps[i].empty()) continue;
                    int depthIn = 0;
                    for (size_t j = 0; j < mine.size(); ++j) if (j != i && ps[j].size() >= 3 && insidePoly(ps[j], ps[i][0].x, ps[i][0].y)) ++depthIn;
                    const bool hole = depthIn % 2 == 1, anticlockwise = polyArea(ps[i]) > 0;
                    if (hole != anticlockwise) mine[i] = reverse(mine[i]);
                }
            } else {
                double biggest = 0;
                bool flip = false;
                for (size_t i = 0; i < ps.size(); ++i)
                    if (std::fabs(polyArea(ps[i])) > biggest) { biggest = std::fabs(polyArea(ps[i])); flip = polyArea(ps[i]) > 0; }
                if (flip) for (Contour& c : mine) c = reverse(c);
            }
        }
        if (!isNone(s.stroke) && !isWhite(s.stroke) && s.strokeWidth > 0) {
            const double scale = std::sqrt(std::fabs(s.m.a * s.m.d - s.m.b * s.m.c));
            for (const Sub& sb : subs) {
                Line l;
                l.points = sb.pts;
                if (sb.closed && !l.points.empty()) l.points.push_back(l.points.front());
                l.width = s.strokeWidth * scale;
                l.round = true;
                for (Contour& c : outlineLine(l)) mine.push_back(std::move(c));
            }
        }
        if (mine.empty()) continue;
        if (fills && isWhite(s.fill)) shapes = combine(shapes, mine, Combine::CutOut);   // white on top cuts out
        else for (Contour& c : mine) shapes.push_back(std::move(c));
    }
    for (Contour& c : shapes) for (Point& p : c.points) { p.x = std::round(p.x * 100) / 100; p.y = std::round(p.y * 100) / 100; }
    r.contours = std::move(shapes);
    r.width = vw > 0 ? vw * k : em;
    if (pictures) r.notes.push_back(std::to_string(pictures) + (pictures == 1 ? " picture" : " pictures") + " in the file (not shapes) left out.");
    if (texts) r.notes.push_back(std::to_string(texts) + (texts == 1 ? " piece" : " pieces") + " of text left out: turn text into outlines in the program that made the file.");
    if (uses) r.notes.push_back(std::to_string(uses) + (uses == 1 ? " copy (<use>)" : " copies (<use>)") + " left out.");
    r.ok = !r.contours.empty();
    if (!r.ok && r.error.empty()) r.error = "There are no shapes in it that Glyph can use.";
    return r;
}

}  // namespace glyph
