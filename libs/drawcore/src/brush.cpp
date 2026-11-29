// NorthRay Drawing's brushes: dabs with pressure, one stroke at a time, and the map brushes' shapes.
#include "draw/draw.hpp"

#include <algorithm>
#include <cmath>

namespace draw {

namespace {
constexpr float kPi = 3.14159265f;

struct BrushInfo { Brush::Kind kind; const char* key; const char* name; };
const BrushInfo kBrushes[] = {
    {Brush::Kind::Pen, "pen", "Pen"},
    {Brush::Kind::Pencil, "pencil", "Pencil"},
    {Brush::Kind::Soft, "soft", "Soft brush"},
    {Brush::Kind::Airbrush, "airbrush", "Airbrush"},
    {Brush::Kind::Marker, "marker", "Marker"},
    {Brush::Kind::Coast, "coast", "Coastline"},
    {Brush::Kind::River, "river", "River"},
    {Brush::Kind::Mountains, "mountains", "Mountains"},
    {Brush::Kind::Hills, "hills", "Hills"},
    {Brush::Kind::Forest, "forest", "Forest"},
    {Brush::Kind::Road, "road", "Road"},
};

// A small, repeatable random number generator (the same stroke always draws the same mountains).
struct Rng {
    std::uint32_t s;
    explicit Rng(std::uint32_t seed) : s(seed * 2654435761u + 12345u) {}
    float next() {   // 0..1
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (s & 0xFFFFFF) / float(0x1000000);
    }
    float range(float a, float b) { return a + (b - a) * next(); }
};

// Smooth 1D noise along a line: -1..1.
float noise1(float t, std::uint32_t seed) {
    auto h = [&](int i) {
        std::uint32_t x = (std::uint32_t)i * 374761393u + seed * 668265263u;
        x = (x ^ (x >> 13)) * 1274126177u;
        return ((x ^ (x >> 16)) & 0xFFFF) / 32767.5f - 1.0f;
    };
    const int i = (int)std::floor(t);
    const float f = t - i, u = f * f * (3 - 2 * f);
    return h(i) * (1 - u) + h(i + 1) * u;
}

// The path again with a point every `step` pixels (pressure carried along).
std::vector<Pt> resample(const std::vector<Pt>& path, float step) {
    std::vector<Pt> out;
    if (path.empty()) return out;
    out.push_back(path[0]);
    float carry = 0;
    for (std::size_t i = 1; i < path.size(); ++i) {
        const Pt a = path[i - 1], b = path[i];
        const float len = std::hypot(b.x - a.x, b.y - a.y);
        if (len <= 0) continue;
        float t = step - carry;
        while (t <= len) {
            const float k = t / len;
            out.push_back({a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.pressure + (b.pressure - a.pressure) * k});
            t += step;
        }
        carry = len - (t - step);
    }
    if (out.size() == 1 || std::hypot(out.back().x - path.back().x, out.back().y - path.back().y) > step * 0.3f) out.push_back(path.back());
    return out;
}

// The normal (unit, pointing left of the way drawn) at each point.
std::vector<Pt> normals(const std::vector<Pt>& p) {
    std::vector<Pt> n(p.size());
    for (std::size_t i = 0; i < p.size(); ++i) {
        const Pt a = p[i == 0 ? 0 : i - 1], b = p[std::min(i + 1, p.size() - 1)];
        float dx = b.x - a.x, dy = b.y - a.y;
        const float l = std::hypot(dx, dy);
        if (l < 1e-5f) { n[i] = i ? n[i - 1] : Pt{0, -1, 1}; continue; }
        n[i] = {dy / l, -dx / l, 1};
    }
    return n;
}

// The path shaken sideways by noise: amplitude `amp`, wavelength `wave` (pixels), with a finer second shake.
std::vector<Pt> wobble(const std::vector<Pt>& p, float amp, float wave, std::uint32_t seed) {
    const auto n = normals(p);
    std::vector<Pt> out(p.size());
    float s = 0;
    for (std::size_t i = 0; i < p.size(); ++i) {
        if (i) s += std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
        float d = amp * (0.7f * noise1(s / wave, seed) + 0.3f * noise1(s / (wave * 0.3f), seed + 7));
        // The ends stay where they were drawn, so coastlines join up.
        const float edge = std::min(1.0f, std::min(s, 1e9f) / (wave * 0.5f));
        d *= edge;
        out[i] = {p[i].x + n[i].x * d, p[i].y + n[i].y * d, p[i].pressure};
    }
    if (out.size() > 1) out.back() = p.back();
    return out;
}

void add(std::vector<MapPart>& parts, std::vector<Polygon> polys, bool paper = false, float opacity = 1) {
    if (!polys.empty()) parts.push_back({std::move(polys), paper, opacity});
}

std::vector<Pt> closed(Polygon p) { if (!p.empty()) p.push_back(p.front()); return p; }
}  // namespace

const char* brushKey(Brush::Kind k) {
    for (const auto& b : kBrushes) if (b.kind == k) return b.key;
    return "pen";
}
Brush::Kind brushFromKey(const std::string& k) {
    for (const auto& b : kBrushes) if (k == b.key) return b.kind;
    return Brush::Kind::Pen;
}
const char* brushName(Brush::Kind k) {
    for (const auto& b : kBrushes) if (b.kind == k) return b.name;
    return "Pen";
}
bool isMapBrush(Brush::Kind k) { return k >= Brush::Kind::Coast; }

Brush presetFor(Brush::Kind k) {
    Brush b;
    b.kind = k;
    switch (k) {
        case Brush::Kind::Pen: b.size = 10; b.hardness = 0.92f; b.smoothing = 0.35f; break;
        case Brush::Kind::Pencil: b.size = 3; b.hardness = 1; b.smoothing = 0.1f; b.opacity = 0.9f; b.pressureOpacity = true; break;
        case Brush::Kind::Soft: b.size = 48; b.hardness = 0; b.smoothing = 0.2f; b.opacity = 0.6f; b.pressureSize = false; b.pressureOpacity = true; break;
        case Brush::Kind::Airbrush: b.size = 80; b.hardness = 0; b.opacity = 0.12f; b.spacing = 0.06f; b.pressureSize = false; b.pressureOpacity = true; break;
        case Brush::Kind::Marker: b.size = 24; b.hardness = 0.8f; b.opacity = 0.5f; b.pressureSize = false; break;
        case Brush::Kind::Coast: b.size = 40; b.smoothing = 0.4f; break;
        case Brush::Kind::River: b.size = 24; b.smoothing = 0.5f; break;
        case Brush::Kind::Mountains: b.size = 44; b.smoothing = 0.3f; break;
        case Brush::Kind::Hills: b.size = 30; b.smoothing = 0.3f; break;
        case Brush::Kind::Forest: b.size = 60; b.smoothing = 0.3f; break;
        case Brush::Kind::Road: b.size = 16; b.smoothing = 0.5f; break;
    }
    return b;
}

// ---------------------------------------------------------------- one stroke

Stroke::Stroke(const Brush& b, Rgba colour, const Pixels& before, const Mask* selection, bool alphaLock)
    : brush_(b), colour_(colour), before_(before), selection_(selection), alphaLock_(alphaLock) {
    strength_.resize(before.w, before.h, 0);
}

Stroke::Stroke(const Brush& b, std::uint8_t maskValue, const Mask& maskBefore, const Mask* selection)
    : brush_(b), maskValue_(maskValue), onMask_(true), maskBefore_(maskBefore), selection_(selection) {
    strength_.resize(maskBefore.w, maskBefore.h, 0);
}

// One round dab into the stroke's strength.
IRect Stroke::dab(float x, float y, float pressure) {
    const float p = std::clamp(pressure, 0.0f, 1.0f);
    const float sizeK = brush_.pressureSize ? 0.12f + 0.88f * p : 1.0f;
    const float r = std::max(0.5f, brush_.size * sizeK / 2);
    const float alpha = brush_.pressureOpacity ? std::max(0.05f, p) : 1.0f;
    const IRect box = IRect{(int)std::floor(x - r - 1), (int)std::floor(y - r - 1), (int)std::ceil(x + r + 1), (int)std::ceil(y + r + 1)}
                          .intersect({0, 0, strength_.w, strength_.h});
    const float hard = std::clamp(brush_.hardness, 0.0f, 1.0f);
    const bool build = brush_.kind == Brush::Kind::Airbrush;
    for (int py = box.y0; py < box.y1; ++py)
        for (int px = box.x0; px < box.x1; ++px) {
            const float d = std::hypot(px + 0.5f - x, py + 0.5f - y);
            if (d >= r + 0.5f) continue;
            // A hard edge one pixel soft; a soft brush falls away from the hardness radius.
            float a = std::clamp(r + 0.5f - d, 0.0f, 1.0f);
            const float t = d / r;
            if (t > hard && hard < 1) {
                float f = std::clamp(1 - (t - hard) / (1 - hard), 0.0f, 1.0f);
                a = std::min(a, f * f * (3 - 2 * f));
            }
            a *= alpha;
            if (a <= 0.002f) continue;
            const std::uint8_t* cur = strength_.at(px, py);
            const float old = cur ? *cur / 255.f : 0;
            const float nv = build ? old + a * (1 - old) * 0.35f : std::max(old, a);
            if (nv <= old + 0.001f) continue;
            *strength_.editPixel(px, py) = (std::uint8_t)std::lround(std::min(1.0f, nv) * 255);
        }
    return box;
}

// The layer (or mask) in `r` again: as it was, with the stroke's colour laid over by its strength.
IRect Stroke::apply(const IRect& r, Pixels* px, Mask* mask) {
    IRect changed;
    const PaintMode mode = brush_.erase ? PaintMode::Erase : PaintMode::Normal;
    for (int y = r.y0; y < r.y1; ++y)
        for (int x = r.x0; x < r.x1; ++x) {
            const std::uint8_t* st = strength_.at(x, y);
            if (!st || !*st) continue;
            float s = *st / 255.f * brush_.opacity;
            if (selection_) { const std::uint8_t* m = selection_->at(x, y); s *= m ? *m / 255.f : 0.f; }
            if (onMask_ && mask) {
                const std::uint8_t* b = maskBefore_.at(x, y);
                const float before = (b ? *b : maskBefore_.blank) / 255.f;
                const float target = brush_.erase ? 1.0f : maskValue_ / 255.f;   // erasing a mask shows the layer again
                *mask->editPixel(x, y) = (std::uint8_t)std::lround(std::clamp(before + (target - before) * s, 0.0f, 1.0f) * 255);
            } else if (px) {
                const std::uint8_t* b = before_.at(x, y);
                if (!b && (mode == PaintMode::Erase || alphaLock_)) continue;
                std::uint8_t* o = px->editPixel(x, y);
                if (b) std::copy(b, b + 4, o);
                else std::fill(o, o + 4, 0);
                if (s <= 0.002f) continue;
                // Same sums as paint(), on the pixel as it was before the stroke.
                float d[4] = {o[0] / 255.f, o[1] / 255.f, o[2] / 255.f, o[3] / 255.f};
                const float ca = colour_.a / 255.f * s, c[3] = {colour_.r / 255.f, colour_.g / 255.f, colour_.b / 255.f};
                if (mode == PaintMode::Erase) for (float& v : d) v *= 1 - s;
                else if (alphaLock_) for (int i = 0; i < 3; ++i) d[i] = d[i] * (1 - ca) + c[i] * d[3] * ca;
                else {
                    for (int i = 0; i < 3; ++i) d[i] = c[i] * ca + d[i] * (1 - ca);
                    d[3] = ca + d[3] * (1 - ca);
                }
                for (int i = 0; i < 4; ++i) o[i] = (std::uint8_t)std::lround(std::clamp(d[i], 0.0f, 1.0f) * 255);
            }
            changed = changed.unite({x, y, x + 1, y + 1});
        }
    return changed;
}

IRect Stroke::add(Pt p, Pixels* px, Mask* mask) {
    raw_.push_back(p);
    // Smoothing: the line follows the pointer at a distance (a lazy brush).
    Pt s = p;
    if (!smoothed_.empty()) {
        const float k = 1 - std::clamp(brush_.smoothing, 0.0f, 1.0f) * 0.85f;
        const Pt& prev = smoothed_.back();
        s = {prev.x + (p.x - prev.x) * k, prev.y + (p.y - prev.y) * k, prev.pressure + (p.pressure - prev.pressure) * k};
    }
    if (isMap()) {
        const IRect r{(int)std::floor(std::min(s.x, smoothed_.empty() ? s.x : smoothed_.back().x)) - 2,
                      (int)std::floor(std::min(s.y, smoothed_.empty() ? s.y : smoothed_.back().y)) - 2,
                      (int)std::ceil(std::max(s.x, smoothed_.empty() ? s.x : smoothed_.back().x)) + 3,
                      (int)std::ceil(std::max(s.y, smoothed_.empty() ? s.y : smoothed_.back().y)) + 3};
        smoothed_.push_back(s);
        return r;
    }
    IRect area;
    if (!started_) {
        smoothed_.push_back(s);
        area = dab(s.x, s.y, s.pressure);
        started_ = true;
        carry_ = 0;
    } else {
        const Pt a = smoothed_.back();
        smoothed_.push_back(s);
        const float len = std::hypot(s.x - a.x, s.y - a.y);
        const float sizeK = brush_.pressureSize ? 0.12f + 0.88f * std::clamp(s.pressure, 0.0f, 1.0f) : 1.0f;
        const float step = std::max(0.4f, brush_.size * sizeK * std::max(0.02f, brush_.spacing));
        float t = step - carry_;
        bool any = false;
        while (t <= len) {
            const float k = t / len;
            area = area.unite(dab(a.x + (s.x - a.x) * k, a.y + (s.y - a.y) * k, a.pressure + (s.pressure - a.pressure) * k));
            t += step;
            any = true;
        }
        carry_ = len - (t - step);
        // The airbrush keeps spraying while held still (the app sends the same point again on a timer).
        if (!any && brush_.kind == Brush::Kind::Airbrush) area = dab(s.x, s.y, s.pressure);
    }
    if (area.empty()) return {};
    apply(area, px, mask);
    return area;
}

IRect Stroke::finish(Pixels* px, Mask* mask) {
    if (raw_.empty()) return {};
    if (isMap()) {
        // The smoothed line catches up with the pointer, then the brush's shapes are painted in one go.
        std::vector<Pt> path = smoothed_;
        if (!raw_.empty()) path.push_back(raw_.back());
        IRect changed;
        const IRect all{0, 0, px ? px->w : (mask ? mask->w : 0), px ? px->h : (mask ? mask->h : 0)};
        for (const auto& part : mapBrushParts(brush_, path)) {
            const Coverage c = fill(part.polys, all);
            if (px)
                changed = changed.unite(paint(*px, c, part.paperFill ? paper : colour_, brush_.opacity * part.opacity,
                                              brush_.erase ? PaintMode::Erase : PaintMode::Normal, selection_, alphaLock_));
            else if (mask)
                changed = changed.unite(paintMask(*mask, c, part.paperFill ? 255 : maskValue_, brush_.opacity * part.opacity, selection_));
        }
        return changed;
    }
    // Catch up with where the pointer stopped.
    IRect area;
    const Pt last = raw_.back();
    for (int i = 0; i < 6 && !smoothed_.empty() && std::hypot(smoothed_.back().x - last.x, smoothed_.back().y - last.y) > 0.5f; ++i) {
        const float keep = brush_.smoothing;
        brush_.smoothing = 0.4f;
        area = area.unite(add(last, px, mask));
        raw_.pop_back();
        brush_.smoothing = keep;
    }
    if (px) px->compact();
    return area;
}

// ---------------------------------------------------------------- map brushes

std::vector<MapPart> mapBrushParts(const Brush& b, const std::vector<Pt>& pathIn) {
    std::vector<MapPart> parts;
    if (pathIn.empty()) return parts;
    const float size = std::max(4.0f, b.size);
    Rng rng(b.seed);
    switch (b.kind) {
        case Brush::Kind::Coast: {
            const auto p = wobble(resample(pathIn, std::max(1.5f, size * 0.08f)), size * 0.35f, size * 1.6f, b.seed);
            const float w = std::max(1.5f, size * 0.07f);
            add(parts, strokeOutline(p, w));
            if (b.ripples) {
                // Water lines beside the coast: two thinner, fainter copies a little out to sea.
                const auto n = normals(p);
                for (int k = 1; k <= 2; ++k) {
                    std::vector<Pt> q(p.size());
                    const float off = size * (0.28f * k) * (float)b.ripples;
                    for (std::size_t i = 0; i < p.size(); ++i) q[i] = {p[i].x + n[i].x * off, p[i].y + n[i].y * off, 1};
                    add(parts, strokeOutline(q, w * 0.55f), false, k == 1 ? 0.55f : 0.3f);
                }
            }
            break;
        }
        case Brush::Kind::River: {
            auto p = wobble(resample(pathIn, std::max(1.5f, size * 0.08f)), size * 0.2f, size * 2.2f, b.seed);
            // From a trickle where it starts to its full width where it ends.
            for (std::size_t i = 0; i < p.size(); ++i) p[i].pressure = 0.18f + 0.82f * (p.size() > 1 ? (float)i / (p.size() - 1) : 1.0f);
            add(parts, strokeOutline(p, std::max(2.0f, size * 0.3f), true));
            break;
        }
        case Brush::Kind::Road: {
            const auto p = resample(pathIn, 1.5f);
            const float dash = size * 0.7f, gap = size * 0.45f, w = std::max(1.5f, size * 0.14f);
            float s = 0;
            std::vector<Pt> run;
            for (std::size_t i = 0; i < p.size(); ++i) {
                if (i) s += std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
                const bool on = std::fmod(s, dash + gap) < dash;
                if (on) run.push_back(p[i]);
                else if (!run.empty()) { add(parts, strokeOutline(run, w)); run.clear(); }
            }
            if (!run.empty()) add(parts, strokeOutline(run, w));
            break;
        }
        case Brush::Kind::Mountains:
        case Brush::Kind::Hills: {
            const bool hills = b.kind == Brush::Kind::Hills;
            struct Stamp { float x, y, h; };
            std::vector<Stamp> st;
            for (const Pt& q : resample(pathIn, size * (hills ? 0.7f : 0.62f)))
                st.push_back({q.x + rng.range(-0.12f, 0.12f) * size, q.y + rng.range(-0.15f, 0.15f) * size,
                              size * rng.range(0.75f, 1.15f) * (hills ? 0.45f : 1.0f) * (0.5f + 0.5f * q.pressure)});
            // Back to front: those higher up the page first, so nearer ones overlap them.
            std::sort(st.begin(), st.end(), [](const Stamp& a, const Stamp& c) { return a.y < c.y; });
            const float lw = std::max(1.2f, size * 0.045f);
            for (const Stamp& m : st) {
                if (hills) {
                    const float rw = m.h * 1.5f;
                    Polygon arc;
                    for (int i = 0; i <= 16; ++i) {
                        const float a = kPi + kPi * i / 16;
                        arc.push_back({m.x + rw * std::cos(a), m.y + m.h * std::sin(a), 1});
                    }
                    add(parts, {arc}, true);
                    add(parts, strokeOutline(arc, lw));
                    // A short shading stroke on the far side.
                    add(parts, strokeOutline({{m.x + rw * 0.35f, m.y - m.h * 0.55f, 1}, {m.x + rw * 0.6f, m.y - m.h * 0.2f, 1}}, lw * 0.8f), false, 0.7f);
                    continue;
                }
                const float bw = m.h * 1.15f, lean = rng.range(-0.12f, 0.12f) * m.h;
                const Pt left{m.x - bw / 2, m.y, 1}, peak{m.x + lean, m.y - m.h, 1}, right{m.x + bw / 2, m.y, 1};
                add(parts, {{left, peak, right}}, true);   // its face hides what's behind
                // The shaded side.
                add(parts, {{peak, right, {m.x + lean * 0.4f + bw * 0.08f, m.y, 1}}}, false, 0.3f);
                add(parts, strokeOutline({left, peak, right}, lw));
                // A ridge line down the shaded side.
                add(parts, strokeOutline({peak, {m.x + lean * 0.5f + bw * 0.1f, m.y - m.h * 0.35f, 1}}, lw * 0.7f), false, 0.8f);
            }
            break;
        }
        case Brush::Kind::Forest: {
            struct Tree { float x, y, r; bool pine; };
            std::vector<Tree> trees;
            const auto n0 = resample(pathIn, size * 0.28f);
            const auto nn = normals(n0);
            for (std::size_t i = 0; i < n0.size(); ++i)
                for (int k = 0; k < 2; ++k) {
                    const float side = rng.range(-0.5f, 0.5f) * size * (0.5f + 0.5f * n0[i].pressure);
                    trees.push_back({n0[i].x + nn[i].x * side + rng.range(-0.08f, 0.08f) * size, n0[i].y + nn[i].y * side + rng.range(-0.08f, 0.08f) * size,
                                     size * rng.range(0.11f, 0.16f), rng.next() < 0.35f});
                }
            std::sort(trees.begin(), trees.end(), [](const Tree& a, const Tree& c) { return a.y < c.y; });
            const float lw = std::max(1.0f, size * 0.025f);
            for (const Tree& t : trees) {
                add(parts, strokeOutline({{t.x, t.y + t.r * 0.2f, 1}, {t.x, t.y + t.r * 1.4f, 1}}, lw * 1.2f));   // trunk
                if (t.pine) {
                    const Polygon tri{{t.x - t.r * 0.8f, t.y + t.r * 0.6f, 1}, {t.x, t.y - t.r * 1.5f, 1}, {t.x + t.r * 0.8f, t.y + t.r * 0.6f, 1}};
                    add(parts, {tri}, true);
                    add(parts, strokeOutline(closed(tri), lw));
                } else {
                    const Polygon crown = ellipsePolygon(t.x, t.y - t.r * 0.2f, t.r, t.r * 0.9f, 18);
                    add(parts, {crown}, true);
                    add(parts, strokeOutline(closed(crown), lw));
                    add(parts, {ellipsePolygon(t.x + t.r * 0.35f, t.y + t.r * 0.05f, t.r * 0.45f, t.r * 0.4f, 12)}, false, 0.25f);
                }
            }
            break;
        }
        default: break;
    }
    return parts;
}

}  // namespace draw
