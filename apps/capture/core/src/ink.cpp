#include "ncap/ink.hpp"

#include <algorithm>
#include <cmath>

namespace ncap::ink {

namespace {
struct ToolInfo {
    Tool t;
    const char* key;
    const char* label;
};
const ToolInfo kInfo[] = {{Tool::Pen, "pen", "Pen"}, {Tool::Highlighter, "highlighter", "Highlighter"}, {Tool::Arrow, "arrow", "Arrow"}, {Tool::Box, "box", "Box"}};
}  // namespace

const char* toolKey(Tool t) { return kInfo[(int)t].key; }
const char* toolLabel(Tool t) { return kInfo[(int)t].label; }
Tool toolFromKey(const std::string& key) {
    for (const auto& i : kInfo)
        if (key == i.key) return i.t;
    return Tool::Pen;
}

const std::vector<NamedColour>& palette() {
    static const std::vector<NamedColour> p = {{"Red", {0xE8, 0x3A, 0x4A, 255}},   {"Yellow", {0xF5, 0xD0, 0x2E, 255}},
                                               {"Green", {0x3C, 0xD0, 0x7A, 255}}, {"Blue", {0x3A, 0x8F, 0xF0, 255}},
                                               {"White", {0xFF, 0xFF, 0xFF, 255}}, {"Black", {0x10, 0x12, 0x18, 255}}};
    return p;
}

void Board::begin(Tool tool, Rgba colour, float width, Pt at) {
    if (drawing_) end(-1);
    Stroke s;
    s.tool = tool;
    s.colour = colour;
    s.width = std::clamp(width, 1.0f, 200.0f);
    s.points.push_back(at);
    strokes_.push_back(std::move(s));
    drawing_ = true;
    ++serial_;
}

void Board::extend(Pt at) {
    if (!drawing_ || strokes_.empty()) return;
    Stroke& s = strokes_.back();
    if (s.tool == Tool::Arrow || s.tool == Tool::Box) {   // only the two ends matter
        if (s.points.size() < 2) s.points.push_back(at);
        else s.points[1] = at;
        ++serial_;
        return;
    }
    const Pt& last = s.points.back();
    const float dx = at.x - last.x, dy = at.y - last.y;
    if (dx * dx + dy * dy < 1.0f) return;   // closer than a pixel: nothing new
    s.points.push_back(at);
    ++serial_;
}

void Board::end(double now) {
    if (!drawing_ || strokes_.empty()) return;
    drawing_ = false;
    strokes_.back().finished = now < 0 ? 0 : now;
    ++serial_;
}

bool Board::undo() {
    if (strokes_.empty()) return false;
    strokes_.pop_back();
    drawing_ = false;
    ++serial_;
    return true;
}

void Board::clear() {
    if (strokes_.empty() && !drawing_) return;
    strokes_.clear();
    drawing_ = false;
    ++serial_;
}

float Board::strength(const Stroke& s, double now) const {
    if (fadeSeconds <= 0 || s.finished < 0) return 1;
    const double t = now - s.finished - fadeSeconds;
    return t <= 0 ? 1.0f : t >= 1 ? 0.0f : (float)(1 - t);
}

bool Board::fading(double now) const {
    if (fadeSeconds <= 0) return false;
    for (const auto& s : strokes_) {
        const float k = strength(s, now);
        if (k > 0 && k < 1) return true;
    }
    return false;
}

bool Board::prune(double now) {
    if (fadeSeconds <= 0) return false;
    const std::size_t before = strokes_.size();
    const bool lastDrawing = drawing_;
    strokes_.erase(std::remove_if(strokes_.begin(), strokes_.end(),
                                  [&](const Stroke& s) { return s.finished >= 0 && strength(s, now) <= 0; }),
                   strokes_.end());
    if (strokes_.empty()) drawing_ = false;
    else drawing_ = lastDrawing;
    if (strokes_.size() == before) return false;
    ++serial_;
    return true;
}

std::vector<std::pair<Pt, Pt>> segments(const Stroke& s) {
    std::vector<std::pair<Pt, Pt>> out;
    if (s.points.empty()) return out;
    const Pt a = s.points.front(), b = s.points.back();
    switch (s.tool) {
        case Tool::Pen:
        case Tool::Highlighter:
            if (s.points.size() == 1) out.push_back({a, a});   // a dot
            for (std::size_t i = 1; i < s.points.size(); ++i) out.push_back({s.points[i - 1], s.points[i]});
            break;
        case Tool::Arrow: {
            out.push_back({a, b});
            const float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
            if (len > 0.5f) {
                // The head: two strokes back from the tip at ±28°, a length in proportion to the line's width.
                const float head = std::min(len * 0.45f, std::max(28.0f, s.width * 5.0f));
                const float ux = dx / len, uy = dy / len, c = std::cos(0.49f), sn = std::sin(0.49f);
                const Pt l{b.x - head * (ux * c - uy * sn), b.y - head * (uy * c + ux * sn)};
                const Pt r{b.x - head * (ux * c + uy * sn), b.y - head * (uy * c - ux * sn)};
                out.push_back({b, l});
                out.push_back({b, r});
            }
            break;
        }
        case Tool::Box: {
            const Pt tr{b.x, a.y}, bl{a.x, b.y};
            out.push_back({a, tr});
            out.push_back({tr, b});
            out.push_back({b, bl});
            out.push_back({bl, a});
            break;
        }
    }
    return out;
}

namespace {

float distToSegment(float px, float py, Pt a, Pt b) {
    const float vx = b.x - a.x, vy = b.y - a.y, wx = px - a.x, wy = py - a.y;
    const float len2 = vx * vx + vy * vy;
    float t = len2 > 0 ? (wx * vx + wy * vy) / len2 : 0;
    t = std::clamp(t, 0.0f, 1.0f);
    const float dx = wx - t * vx, dy = wy - t * vy;
    return std::sqrt(dx * dx + dy * dy);
}

}  // namespace

void render(const Board& b, double now, int w, int h, std::vector<std::uint8_t>& bgra) {
    if (w <= 0 || h <= 0) {
        bgra.clear();
        return;
    }
    bgra.assign((std::size_t)w * (std::size_t)h * 4, 0);
    std::vector<float> cov;
    for (const Stroke& s : b.strokes()) {
        const float k = b.strength(s, now);
        if (k <= 0) continue;
        const auto segs = segments(s);
        if (segs.empty()) continue;
        const float r = std::max(0.5f, s.width / 2);
        // The stroke's area on the picture.
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (auto& sg : segs) {
            x0 = std::min({x0, sg.first.x, sg.second.x});
            y0 = std::min({y0, sg.first.y, sg.second.y});
            x1 = std::max({x1, sg.first.x, sg.second.x});
            y1 = std::max({y1, sg.first.y, sg.second.y});
        }
        const int bx0 = std::max(0, (int)std::floor(x0 - r - 1)), by0 = std::max(0, (int)std::floor(y0 - r - 1));
        const int bx1 = std::min(w - 1, (int)std::ceil(x1 + r + 1)), by1 = std::min(h - 1, (int)std::ceil(y1 + r + 1));
        if (bx0 > bx1 || by0 > by1) continue;
        const int bw = bx1 - bx0 + 1, bh = by1 - by0 + 1;
        cov.assign((std::size_t)bw * (std::size_t)bh, 0.0f);
        // Coverage: the most of any segment (so a stroke never doubles up on itself), with a
        // one-pixel soft edge.
        for (auto& sg : segs) {
            const int sx0 = std::max(bx0, (int)std::floor(std::min(sg.first.x, sg.second.x) - r - 1));
            const int sy0 = std::max(by0, (int)std::floor(std::min(sg.first.y, sg.second.y) - r - 1));
            const int sx1 = std::min(bx1, (int)std::ceil(std::max(sg.first.x, sg.second.x) + r + 1));
            const int sy1 = std::min(by1, (int)std::ceil(std::max(sg.first.y, sg.second.y) + r + 1));
            for (int y = sy0; y <= sy1; ++y)
                for (int x = sx0; x <= sx1; ++x) {
                    const float d = distToSegment((float)x + 0.5f, (float)y + 0.5f, sg.first, sg.second);
                    const float c = std::clamp(r + 0.5f - d, 0.0f, 1.0f);
                    float& slot = cov[(std::size_t)(y - by0) * bw + (x - bx0)];
                    if (c > slot) slot = c;
                }
        }
        const float baseA = (s.colour.a / 255.0f) * (s.tool == Tool::Highlighter ? 0.42f : 1.0f) * k;
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x) {
                const float c = cov[(std::size_t)y * bw + x];
                if (c <= 0) continue;
                const float sa = baseA * c;
                std::uint8_t* d = &bgra[((std::size_t)(y + by0) * w + (x + bx0)) * 4];
                const float da = d[3] / 255.0f;
                const float oa = sa + da * (1 - sa);
                if (oa <= 0) continue;
                auto mix = [&](float sc, std::uint8_t dc) {
                    return (std::uint8_t)std::lround(std::clamp((sc * sa + dc * da * (1 - sa)) / oa, 0.0f, 255.0f));
                };
                d[0] = mix(s.colour.b, d[0]);
                d[1] = mix(s.colour.g, d[1]);
                d[2] = mix(s.colour.r, d[2]);
                d[3] = (std::uint8_t)std::lround(oa * 255.0f);
            }
    }
}

}  // namespace ncap::ink
