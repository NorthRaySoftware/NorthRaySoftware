// NorthRay Glyph 0.2: flattening and fitting curves, joining, cutting and overlapping shapes (Clipper2), outlining lines,
// symmetry, and the templates' frames.
#include "glyph/tools.hpp"

#include <clipper2/clipper.h>

#include <algorithm>
#include <cmath>
#include <functional>

namespace glyph {

namespace {
constexpr double kPi = 3.14159265358979323846;

XY operator+(XY a, XY b) { return {a.x + b.x, a.y + b.y}; }
XY operator-(XY a, XY b) { return {a.x - b.x, a.y - b.y}; }
XY operator*(XY a, double k) { return {a.x * k, a.y * k}; }
double dot(XY a, XY b) { return a.x * b.x + a.y * b.y; }
double len(XY a) { return std::sqrt(dot(a, a)); }
XY unit(XY a) { const double l = len(a); return l > 1e-12 ? a * (1 / l) : XY{0, 0}; }
XY xy(const Point& p) { return {p.x, p.y}; }

// A contour's segments, each as a line (c unused) or a quadratic curve, starting on an on-curve point.
struct Seg { XY a, c, b; bool curve = false; };
std::vector<Seg> segments(const std::vector<Point>& pts, bool closed) {
    std::vector<Seg> out;
    const size_t n = pts.size();
    if (n < 2) return out;
    auto mid = [](const Point& a, const Point& b) { return Point{(a.x + b.x) / 2, (a.y + b.y) / 2, true}; };
    std::vector<Point> seq;
    Point start;
    if (closed) {
        size_t first = n;
        for (size_t i = 0; i < n; ++i) if (pts[i].on) { first = i; break; }
        if (first < n) {
            start = pts[first];
            for (size_t k = 1; k <= n; ++k) seq.push_back(pts[(first + k) % n]);   // back round to the start
        } else {
            start = mid(pts[n - 1], pts[0]);
            seq = pts;
            seq.push_back(start);
        }
    } else {
        start = pts[0];
        start.on = true;
        seq.assign(pts.begin() + 1, pts.end());
        if (!seq.empty()) seq.back().on = true;   // an open line ends on its last point
    }
    Point cur = start, ctrl;
    bool haveCtrl = false;
    for (const Point& p : seq) {
        if (p.on) {
            if (haveCtrl) out.push_back({xy(cur), xy(ctrl), xy(p), true});
            else out.push_back({xy(cur), {}, xy(p), false});
            cur = p;
            haveCtrl = false;
        } else {
            if (haveCtrl) {
                const Point m = mid(ctrl, p);
                out.push_back({xy(cur), xy(ctrl), xy(m), true});
                cur = m;
            }
            ctrl = p;
            haveCtrl = true;
        }
    }
    return out;
}

void flattenSegs(const std::vector<Seg>& segs, double tol, Poly& out) {
    for (const Seg& s : segs) {
        if (out.empty()) out.push_back(s.a);
        if (!s.curve) { out.push_back(s.b); continue; }
        const XY dev = (s.a - s.c * 2 + s.b) * 0.25;   // the curve's furthest from its chord
        const int steps = std::clamp((int)std::ceil(std::sqrt(len(dev) / std::max(0.01, tol))), 1, 64);
        for (int i = 1; i <= steps; ++i) {
            const double t = (double)i / steps, u = 1 - t;
            out.push_back(s.a * (u * u) + s.c * (2 * u * t) + s.b * (t * t));
        }
    }
}

// ---- curve fitting (Schneider, "An algorithm for automatically fitting digitized curves", Graphics Gems 1990), cubics
// then split into quadratics for TrueType.
struct Cubic { XY p0, p1, p2, p3; };
XY bez(const Cubic& c, double t) {
    const double u = 1 - t;
    return c.p0 * (u * u * u) + c.p1 * (3 * u * u * t) + c.p2 * (3 * u * t * t) + c.p3 * (t * t * t);
}
XY bez1(const Cubic& c, double t) {   // first derivative
    const double u = 1 - t;
    return (c.p1 - c.p0) * (3 * u * u) + (c.p2 - c.p1) * (6 * u * t) + (c.p3 - c.p2) * (3 * t * t);
}
XY bez2(const Cubic& c, double t) {
    const double u = 1 - t;
    return (c.p2 - c.p1 * 2 + c.p0) * (6 * u) + (c.p3 - c.p2 * 2 + c.p1) * (6 * t);
}

Cubic generate(const Poly& d, int first, int last, const std::vector<double>& u, XY t1, XY t2) {
    const int n = last - first + 1;
    double C[2][2] = {{0, 0}, {0, 0}}, X[2] = {0, 0};
    for (int i = 0; i < n; ++i) {
        const double s = u[i], r = 1 - s;
        const XY a1 = t1 * (3 * s * r * r), a2 = t2 * (3 * s * s * r);
        C[0][0] += dot(a1, a1); C[0][1] += dot(a1, a2); C[1][1] += dot(a2, a2);
        const XY tmp = d[first + i] - (d[first] * (r * r * r + 3 * s * r * r) + d[last] * (3 * s * s * r + s * s * s));
        X[0] += dot(a1, tmp); X[1] += dot(a2, tmp);
    }
    C[1][0] = C[0][1];
    const double det = C[0][0] * C[1][1] - C[1][0] * C[0][1];
    double al = 0, ar = 0;
    if (std::fabs(det) > 1e-12) {
        al = (X[0] * C[1][1] - X[1] * C[0][1]) / det;
        ar = (C[0][0] * X[1] - C[1][0] * X[0]) / det;
    }
    const double segLen = len(d[last] - d[first]), eps = 1e-6 * segLen;
    if (al < eps || ar < eps) al = ar = segLen / 3;   // the heuristic fallback
    return {d[first], d[first] + t1 * al, d[last] + t2 * ar, d[last]};
}

double maxError(const Poly& d, int first, int last, const Cubic& c, const std::vector<double>& u, int& split) {
    double mx = 0;
    split = (first + last) / 2;
    for (int i = first + 1; i < last; ++i) {
        const double e = dot(bez(c, u[i - first]) - d[i], bez(c, u[i - first]) - d[i]);
        if (e >= mx) { mx = e; split = i; }
    }
    return mx;
}

void reparameterize(const Poly& d, int first, const Cubic& c, std::vector<double>& u) {
    for (size_t i = 0; i < u.size(); ++i) {
        const XY q = bez(c, u[i]) - d[first + (int)i], q1 = bez1(c, u[i]), q2 = bez2(c, u[i]);
        const double num = dot(q, q1), den = dot(q1, q1) + dot(q, q2);
        if (std::fabs(den) > 1e-12) u[i] = std::clamp(u[i] - num / den, 0.0, 1.0);
    }
}

void fitCubic(const Poly& d, int first, int last, XY t1, XY t2, double err2, std::vector<Cubic>& out, int depth = 0) {
    const int n = last - first + 1;
    if (n == 2 || depth > 40) {
        const double dist = len(d[last] - d[first]) / 3;
        out.push_back({d[first], d[first] + t1 * dist, d[last] + t2 * dist, d[last]});
        return;
    }
    std::vector<double> u(n);
    u[0] = 0;
    for (int i = 1; i < n; ++i) u[i] = u[i - 1] + len(d[first + i] - d[first + i - 1]);
    const double total = u[n - 1];
    if (total <= 1e-9) return;
    for (double& v : u) v /= total;
    Cubic c = generate(d, first, last, u, t1, t2);
    int split = 0;
    double e = maxError(d, first, last, c, u, split);
    if (e < err2) { out.push_back(c); return; }
    if (e < err2 * 16) {
        for (int it = 0; it < 6; ++it) {
            reparameterize(d, first, c, u);
            c = generate(d, first, last, u, t1, t2);
            e = maxError(d, first, last, c, u, split);
            if (e < err2) { out.push_back(c); return; }
        }
    }
    split = std::clamp(split, first + 1, last - 1);
    XY tc = unit(d[split - 1] - d[split + 1]);
    if (len(tc) == 0) tc = unit(XY{-(d[split] - d[split - 1]).y, (d[split] - d[split - 1]).x});
    fitCubic(d, first, split, t1, tc, err2, out, depth + 1);
    fitCubic(d, split, last, tc * -1, t2, err2, out, depth + 1);
}

// A cubic's piece from t0 to t1, by blossoming.
Cubic piece(const Cubic& c, double a, double b) {
    auto blossom = [&](double t1, double t2, double t3) {
        auto lerp = [](XY p, XY q, double t) { return p * (1 - t) + q * t; };
        const XY a1 = lerp(c.p0, c.p1, t1), b1 = lerp(c.p1, c.p2, t1), c1 = lerp(c.p2, c.p3, t1);
        const XY a2 = lerp(a1, b1, t2), b2 = lerp(b1, c1, t2);
        return lerp(a2, b2, t3);
    };
    return {blossom(a, a, a), blossom(a, a, b), blossom(a, b, b), blossom(b, b, b)};
}

// Appends the cubic as quadratics (control, end) to `out`, within `tol`.
void cubicToQuads(const Cubic& c, double tol, std::vector<Point>& out) {
    const XY d3 = c.p3 - c.p2 * 3 + c.p1 * 3 - c.p0;
    const double e1 = std::sqrt(3.0) / 36 * len(d3);
    const int n = std::clamp((int)std::ceil(std::cbrt(e1 / std::max(0.05, tol))), 1, 16);
    for (int i = 0; i < n; ++i) {
        const Cubic p = piece(c, (double)i / n, (double)(i + 1) / n);
        const XY q = (p.p1 * 3 - p.p0 + p.p2 * 3 - p.p3) * 0.25;
        out.push_back({q.x, q.y, false});
        out.push_back({p.p3.x, p.p3.y, true});
    }
}

bool straight(const Poly& d, int first, int last, double tol) {
    const XY a = d[first], b = d[last], ab = b - a;
    const double l = len(ab);
    for (int i = first + 1; i < last; ++i) {
        const XY ap = d[i] - a;
        const double dist = l > 1e-9 ? std::fabs(ab.x * ap.y - ab.y * ap.x) / l : len(ap);
        if (dist > tol) return false;
    }
    return true;
}

// Drops on-curve points sitting half-way between two control points (implied, as TrueType has them).
void dropImplied(Contour& c) {
    const size_t n = c.points.size();
    if (n < 4) return;
    std::vector<Point> out;
    for (size_t i = 0; i < n; ++i) {
        const Point& p = c.points[i];
        const Point& a = c.points[(i + n - 1) % n];
        const Point& b = c.points[(i + 1) % n];
        if (p.on && !a.on && !b.on && std::fabs((a.x + b.x) / 2 - p.x) < 0.6 && std::fabs((a.y + b.y) / 2 - p.y) < 0.6) continue;
        out.push_back(p);
    }
    bool anyOn = false;
    for (const Point& p : out) anyOn = anyOn || p.on;
    if (anyOn && out.size() >= 3) c.points = out;
}

// ---- Clipper2
Clipper2Lib::PathD toPath(const Poly& p) {
    Clipper2Lib::PathD out;
    out.reserve(p.size());
    for (const XY& q : p) out.push_back({q.x, q.y});
    return out;
}
Poly fromPath(const Clipper2Lib::PathD& p) {
    Poly out;
    out.reserve(p.size());
    for (const auto& q : p) out.push_back({q.x, q.y});
    return out;
}
double polyArea(const Poly& p) {   // positive anticlockwise (y up)
    double a = 0;
    for (size_t i = 0; i < p.size(); ++i) { const XY& u = p[i]; const XY& v = p[(i + 1) % p.size()]; a += u.x * v.y - v.x * u.y; }
    return a / 2;
}
// The tree's outlines fitted, outer ones clockwise (filled, as TrueType wants) and holes the other way.
void collect(const Clipper2Lib::PolyPathD& node, std::vector<Contour>& out, double tol) {
    for (const auto& child : node) {
        Poly p = fromPath(child->Polygon());
        if (p.size() >= 3 && std::fabs(polyArea(p)) > 0.5) {
            const bool hole = child->IsHole();
            const bool anticlockwise = polyArea(p) > 0;
            if (hole != anticlockwise) std::reverse(p.begin(), p.end());   // outer: clockwise; hole: anticlockwise
            out.push_back(fitCurves(p, tol));
        }
        collect(*child, out, tol);
    }
}

struct Box { double x0, y0, x1, y1; };
Box boxOf(const Poly& p) {
    Box b{1e300, 1e300, -1e300, -1e300};
    for (const XY& q : p) { b.x0 = std::min(b.x0, q.x); b.y0 = std::min(b.y0, q.y); b.x1 = std::max(b.x1, q.x); b.y1 = std::max(b.y1, q.y); }
    return b;
}
bool meets(const Box& a, const Box& b) { return a.x0 <= b.x1 && b.x0 <= a.x1 && a.y0 <= b.y1 && b.y0 <= a.y1; }

constexpr double kFlat = 0.35, kFit = 1.2;
}  // namespace

// ------------------------------------------------------------------ curves

Poly flatten(const Contour& c, double tolerance) {
    Poly out;
    flattenSegs(segments(c.points, true), tolerance, out);
    if (out.size() > 1 && len(out.front() - out.back()) < 1e-9) out.pop_back();
    return out;
}

Poly flattenOpen(const std::vector<Point>& pts, double tolerance) {
    Poly out;
    flattenSegs(segments(pts, false), tolerance, out);
    return out;
}

Contour fitCurves(const Poly& in, double tol, double cornerDeg) {
    Contour out;
    Poly d;
    for (const XY& p : in) if (d.empty() || len(p - d.back()) > 0.01) d.push_back(p);
    while (d.size() > 1 && len(d.front() - d.back()) <= 0.01) d.pop_back();
    const int n = (int)d.size();
    if (n < 3) { for (const XY& p : d) out.points.push_back({p.x, p.y, true}); return out; }
    // Corners: where the edge turns more than `cornerDeg`, judged over a short span (noise and flattening chords don't
    // count) and kept only where it turns most.
    double perim = 0;
    for (int i = 0; i < n; ++i) perim += len(d[(i + 1) % n] - d[i]);
    const double span = std::clamp(tol * 2.5, 0.5, perim / 12);
    std::vector<double> turn(n, 0);
    auto along = [&](int i, int dir) {   // a point at least `span` away along the edge
        double acc = 0;
        int j = i;
        for (int k = 0; k < n - 1; ++k) {
            const int nj = (j + dir + n) % n;
            acc += len(d[nj] - d[j]);
            j = nj;
            if (acc >= span) break;
        }
        return d[j];
    };
    for (int i = 0; i < n; ++i) {
        const XY a = unit(d[i] - along(i, -1)), b = unit(along(i, 1) - d[i]);
        turn[i] = std::acos(std::clamp(dot(a, b), -1.0, 1.0)) * 180 / kPi;
    }
    // A sharp turn at one point (as joined shapes and polygons have) always counts.
    std::vector<int> corners;
    for (int i = 0; i < n; ++i) {
        const XY a = unit(d[i] - d[(i + n - 1) % n]), b = unit(d[(i + 1) % n] - d[i]);
        const double local = std::acos(std::clamp(dot(a, b), -1.0, 1.0)) * 180 / kPi;
        bool isCorner = local > cornerDeg + 15;
        if (!isCorner && turn[i] > cornerDeg) {
            isCorner = true;
            for (int k = 1; k <= 3 && isCorner; ++k)
                if (turn[(i + k) % n] > turn[i] || turn[(i + n - k) % n] >= turn[i]) isCorner = false;
        }
        if (isCorner) corners.push_back(i);
    }
    const double err2 = tol * tol;
    std::vector<Point>& pts = out.points;
    auto runFit = [&](const Poly& run, bool startCorner, bool endCorner, XY t1, XY t2) {
        const int m = (int)run.size();
        if (m < 2) return;
        if (straight(run, 0, m - 1, tol * 0.6)) { pts.push_back({run[m - 1].x, run[m - 1].y, true}); return; }
        // End tangents: from a little way along the run, so a slightly noisy edge doesn't tip them.
        auto tangentFrom = [&](int i, int dir) {
            double acc = 0;
            int j = i;
            while (j + dir >= 0 && j + dir < m && acc < span) { acc += len(run[j + dir] - run[j]); j += dir; }
            return unit(run[j] - run[i]);
        };
        if (startCorner || len(t1) == 0) t1 = tangentFrom(0, 1);
        if (endCorner || len(t2) == 0) t2 = tangentFrom(m - 1, -1);
        std::vector<Cubic> cubics;
        fitCubic(run, 0, m - 1, t1, t2, err2, cubics);
        for (const Cubic& c : cubics) {
            if (len(c.p1 - c.p0) < 1e-6 && len(c.p2 - c.p3) < 1e-6) pts.push_back({c.p3.x, c.p3.y, true});
            else cubicToQuads(c, tol * 0.5, pts);
        }
    };
    if (corners.empty()) {
        // A smooth closed edge: start at its first point, the tangent there shared by both ends.
        Poly run = d;
        run.push_back(d[0]);
        const XY t = unit(d[1] - d[n - 1]);
        pts.push_back({d[0].x, d[0].y, true});
        runFit(run, false, false, t, t * -1);
        if (pts.size() > 1 && pts.back().on && std::fabs(pts.back().x - pts.front().x) < 1e-6 && std::fabs(pts.back().y - pts.front().y) < 1e-6) pts.pop_back();
    } else {
        pts.push_back({d[corners[0]].x, d[corners[0]].y, true});
        for (size_t k = 0; k < corners.size(); ++k) {
            const int a = corners[k], b = corners[(k + 1) % corners.size()];
            Poly run;
            int i = a;
            run.push_back(d[i]);
            do { i = (i + 1) % n; run.push_back(d[i]); } while (i != b);
            runFit(run, true, true, {}, {});
        }
        if (pts.size() > 1 && pts.back().on && std::fabs(pts.back().x - pts.front().x) < 1e-6 && std::fabs(pts.back().y - pts.front().y) < 1e-6) pts.pop_back();
    }
    for (Point& p : pts) { p.x = std::round(p.x * 100) / 100; p.y = std::round(p.y * 100) / 100; }
    dropImplied(out);
    return out;
}

// ------------------------------------------------------------------ combining

std::vector<Contour> combine(const std::vector<Contour>& a, const std::vector<Contour>& b, Combine op) {
    std::vector<Poly> pa, pb;
    std::vector<Box> ba, bb;
    for (const Contour& c : a) { pa.push_back(flatten(c, kFlat)); ba.push_back(boxOf(pa.back())); }
    for (const Contour& c : b) { pb.push_back(flatten(c, kFlat)); bb.push_back(boxOf(pb.back())); }
    auto touches = [](const Box& x, const std::vector<Box>& others) {
        for (const Box& o : others) if (meets(x, o)) return true;
        return false;
    };
    // Contours that meet nothing on the other side are kept as drawn (Join, Cut out) or dropped (Overlap, and Cut out's
    // cutters); only the rest go through the clipper and come back refitted.
    std::vector<Contour> out;
    Clipper2Lib::PathsD subj, clip;
    for (size_t i = 0; i < a.size(); ++i) {
        if (pa[i].size() < 3) continue;
        if (touches(ba[i], bb)) subj.push_back(toPath(pa[i]));
        else if (op != Combine::Overlap) out.push_back(a[i]);
    }
    for (size_t i = 0; i < b.size(); ++i) {
        if (pb[i].size() < 3) continue;
        if (touches(bb[i], ba)) clip.push_back(toPath(pb[i]));
        else if (op == Combine::Join) out.push_back(b[i]);
    }
    if (subj.empty() && clip.empty()) return out;
    Clipper2Lib::PolyTreeD tree;
    if (op == Combine::Join) {
        for (auto& p : clip) subj.push_back(p);
        Clipper2Lib::BooleanOp(Clipper2Lib::ClipType::Union, Clipper2Lib::FillRule::NonZero, subj, {}, tree, 2);
    } else {
        Clipper2Lib::BooleanOp(op == Combine::CutOut ? Clipper2Lib::ClipType::Difference : Clipper2Lib::ClipType::Intersection,
                               Clipper2Lib::FillRule::NonZero, subj, clip, tree, 2);
    }
    collect(tree, out, kFit);
    return out;
}

std::vector<Contour> merged(const std::vector<Contour>& cs) {
    // Groups of contours that meet go through the clipper; one meeting nothing stays as drawn.
    std::vector<Poly> ps;
    std::vector<Box> bs;
    for (const Contour& c : cs) { ps.push_back(flatten(c, kFlat)); bs.push_back(boxOf(ps.back())); }
    std::vector<Contour> out;
    Clipper2Lib::PathsD subj;
    for (size_t i = 0; i < cs.size(); ++i) {
        if (ps[i].size() < 3) continue;
        bool alone = true;
        for (size_t j = 0; j < cs.size() && alone; ++j) if (j != i && ps[j].size() >= 3 && meets(bs[i], bs[j])) alone = false;
        if (alone) out.push_back(cs[i]);
        else subj.push_back(toPath(ps[i]));
    }
    if (!subj.empty()) {
        Clipper2Lib::PolyTreeD tree;
        Clipper2Lib::BooleanOp(Clipper2Lib::ClipType::Union, Clipper2Lib::FillRule::NonZero, subj, {}, tree, 2);
        collect(tree, out, kFit);
    }
    return out;
}

// ------------------------------------------------------------------ lines and symmetry

std::vector<Contour> outlineLine(const Line& l) {
    std::vector<Contour> out;
    Poly p = flattenOpen(l.points, kFlat);
    if (p.size() < 2 || l.width <= 0) return out;
    Clipper2Lib::PathsD paths{toPath(p)};
    const bool closed = p.size() > 2 && len(p.front() - p.back()) < 0.5;
    const auto ends = closed ? Clipper2Lib::EndType::Joined : l.round ? Clipper2Lib::EndType::Round : Clipper2Lib::EndType::Butt;
    const Clipper2Lib::PathsD fat = Clipper2Lib::InflatePaths(paths, l.width / 2, l.round ? Clipper2Lib::JoinType::Round : Clipper2Lib::JoinType::Miter,
                                                             ends, 3.0, 2, 0.25);
    Clipper2Lib::PolyTreeD tree;
    Clipper2Lib::BooleanOp(Clipper2Lib::ClipType::Union, Clipper2Lib::FillRule::NonZero, fat, {}, tree, 2);
    collect(tree, out, kFit);
    return out;
}

std::vector<Contour> symmetryCopies(const Contour& c, const Symmetry& s) {
    std::vector<Contour> base{c}, out;
    auto mirrored = [&](const Contour& k, bool across, bool updown) {
        Contour m = k;
        for (Point& p : m.points) {
            if (across) p.x = 2 * s.cx - p.x;
            if (updown) p.y = 2 * s.cy - p.y;
        }
        if (across != updown) m = reverse(m);   // one flip turns the outline the other way: keep fills filled
        return m;
    };
    if (s.mirror == 1 || s.mirror == 3) { base.push_back(mirrored(c, true, false)); out.push_back(base.back()); }
    if (s.mirror == 2 || s.mirror == 3) { base.push_back(mirrored(c, false, true)); out.push_back(base.back()); }
    if (s.mirror == 3) { base.push_back(mirrored(c, true, true)); out.push_back(base.back()); }
    const int n = std::clamp(s.radial, 1, 24);
    for (int k = 1; k < n; ++k) {
        const double a = -2 * kPi * k / n, ca = std::cos(a), sa = std::sin(a);   // clockwise turns
        for (const Contour& b : base) {
            Contour r = b;
            for (Point& p : r.points) {
                const double dx = p.x - s.cx, dy = p.y - s.cy;
                p.x = s.cx + dx * ca - dy * sa;
                p.y = s.cy + dx * sa + dy * ca;
            }
            out.push_back(std::move(r));
        }
    }
    return out;
}

std::vector<Contour> outlines(const Glyph& g) {
    if (g.lines.empty() && !g.symmetry.active()) return g.contours;
    std::vector<Contour> drawn = g.contours;
    for (const Line& l : g.lines) for (Contour& c : outlineLine(l)) drawn.push_back(std::move(c));
    if (!g.symmetry.active()) return drawn;
    // The copies overlap the drawing where they meet: filled the same way (non-zero), so the font needs no joining.
    std::vector<Contour> all = drawn;
    for (const Contour& c : drawn) for (Contour& k : symmetryCopies(c, g.symmetry)) all.push_back(std::move(k));
    return all;
}

void bake(Glyph& g) {
    if (g.lines.empty() && !g.symmetry.active()) return;
    g.contours = merged(outlines(g));
    g.lines.clear();
    g.symmetry.mirror = 0;
    g.symmetry.radial = 1;
}

// ------------------------------------------------------------------ templates

const char* kindKey(Kind k) {
    switch (k) {
        case Kind::Break: return "break";
        case Kind::Inline: return "inline";
        case Kind::Icon: return "icon";
        case Kind::Ornament: return "ornament";
        default: return "any";
    }
}
Kind kindFromKey(const std::string& k) {
    if (k == "break") return Kind::Break;
    if (k == "inline") return Kind::Inline;
    if (k == "icon") return Kind::Icon;
    if (k == "ornament") return Kind::Ornament;
    return Kind::Any;
}
const char* kindLabel(Kind k) {
    switch (k) {
        case Kind::Break: return "Scene-break mark";
        case Kind::Inline: return "Symbol in a line of text";
        case Kind::Icon: return "Character icon";
        case Kind::Ornament: return "Chapter ornament";
        default: return "Blank symbol";
    }
}

Frame frameOf(Kind k, int ascent, int descent) {
    const double em = ascent + descent;
    switch (k) {
        // Set at the text's size, wider than a letter and sitting about the middle of the line.
        case Kind::Break: return {100, ascent * 0.1, em * 2 - 200, ascent * 0.7, em * 2};
        // Like a capital letter: on the baseline, up to about cap height.
        case Kind::Inline: return {60, 0, em * 0.8 - 120, ascent * 0.875, em * 0.8};
        // A square the full height of the em.
        case Kind::Icon: return {0, -(double)descent, em, em, em};
        // A wide piece over a chapter's title, set larger than the text.
        case Kind::Ornament: return {0, -(double)descent, em * 3, em, em * 3};
        default: return {0, -(double)descent, em, em, em};
    }
}

Glyph fromTemplate(Kind k, int ascent, int descent) {
    Glyph g;
    g.kind = k;
    const Frame f = frameOf(k, ascent, descent);
    g.advance = f.advance;
    g.name = k == Kind::Any ? "Symbol" : kindLabel(k);
    g.symmetry.cx = f.x + f.w / 2;
    g.symmetry.cy = f.y + f.h / 2;
    if (k == Kind::Break || k == Kind::Ornament) g.symmetry.mirror = 1;   // most dividers and fleurons are mirrored
    return g;
}

double printSizeOf(Kind k) {
    switch (k) {
        case Kind::Icon: return 8;
        case Kind::Ornament: return 18;
        default: return 10;
    }
}

}  // namespace glyph
