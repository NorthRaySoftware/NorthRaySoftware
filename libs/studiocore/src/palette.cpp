#include "studio/palette.hpp"

#include "internal.hpp"
#include <cstring>
#include "stb/stb_image.h"   // implemented in typeset_output.cpp

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

namespace studio::palette {

namespace {

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    const size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

bool isHexDigits(const std::string& h) { return !h.empty() && h.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos; }

std::string hexOf(int r, int g, int b) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "#%02X%02X%02X", std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
    return buf;
}

// UTF-8 to UTF-16 code units, and back (enough for names).
std::vector<char16_t> utf16(const std::string& s) {
    std::vector<char16_t> out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        char32_t cp = 0;
        int n = 0;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c >> 5) == 6) { cp = c & 0x1F; n = 2; }
        else if ((c >> 4) == 14) { cp = c & 0x0F; n = 3; }
        else if ((c >> 3) == 30) { cp = c & 0x07; n = 4; }
        else { ++i; continue; }
        if (i + n > s.size()) break;
        for (int k = 1; k < n; ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        i += n;
        if (cp >= 0x10000) { cp -= 0x10000; out.push_back((char16_t)(0xD800 + (cp >> 10))); out.push_back((char16_t)(0xDC00 + (cp & 0x3FF))); }
        else out.push_back((char16_t)cp);
    }
    return out;
}

std::string utf8(const std::vector<char16_t>& u) {
    std::string out;
    for (size_t i = 0; i < u.size(); ++i) {
        char32_t cp = u[i];
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < u.size() && u[i + 1] >= 0xDC00 && u[i + 1] < 0xE000) cp = 0x10000 + ((cp - 0xD800) << 10) + (u[++i] - 0xDC00);
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
        else { out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    }
    return out;
}

void put16(std::string& o, unsigned v) { o += (char)((v >> 8) & 255); o += (char)(v & 255); }
void put32(std::string& o, std::uint32_t v) { put16(o, v >> 16); put16(o, v & 0xFFFF); }
void putFloat(std::string& o, float f) { std::uint32_t v; static_assert(sizeof v == sizeof f); std::memcpy(&v, &f, 4); put32(o, v); }
std::string aseName(const std::string& name) {
    std::string o;
    const auto u = utf16(name);
    put16(o, (unsigned)u.size() + 1);
    for (char16_t c : u) put16(o, c);
    put16(o, 0);
    return o;
}

struct Reader {
    const std::string& b;
    size_t at = 0;
    bool ok = true;
    unsigned u16() { if (at + 2 > b.size()) { ok = false; return 0; } const unsigned v = ((unsigned char)b[at] << 8) | (unsigned char)b[at + 1]; at += 2; return v; }
    std::uint32_t u32() { const std::uint32_t hi = u16(); return (hi << 16) | u16(); }
    float f32() { const std::uint32_t v = u32(); float f; std::memcpy(&f, &v, 4); return f; }
};

}  // namespace

std::string normHex(const std::string& s0) {
    std::string s = trim(s0);
    if (!s.empty() && s[0] == '#') s.erase(0, 1);
    if (!isHexDigits(s)) return {};
    if (s.size() == 3) s = std::string{s[0], s[0], s[1], s[1], s[2], s[2]};
    if (s.size() != 6) return {};
    for (char& c : s) c = (char)std::toupper((unsigned char)c);
    return "#" + s;
}

std::string lineOf(const Swatch& s) { return s.name.empty() ? s.hex : s.name + " | " + s.hex; }

bool parseLine(const std::string& value, Swatch& out) {
    const std::string v = trim(value);
    if (v.empty()) return false;
    // The hex is the word starting with # (or a bare six hex digits at either end).
    size_t h = v.find('#');
    std::string hex, rest;
    if (h != std::string::npos) {
        size_t e = h + 1;
        while (e < v.size() && std::isxdigit((unsigned char)v[e])) ++e;
        hex = normHex(v.substr(h, e - h));
        rest = v.substr(0, h) + v.substr(e);
    } else {
        const size_t sp = v.find_last_of(" \t|:");
        const std::string last = sp == std::string::npos ? v : v.substr(sp + 1);
        if (last.size() == 6 && isHexDigits(last)) { hex = normHex(last); rest = sp == std::string::npos ? std::string() : v.substr(0, sp + 1); }
    }
    if (hex.empty()) return false;
    rest = trim(rest);
    while (!rest.empty() && (rest.back() == '|' || rest.back() == ':' || rest.back() == '-' || rest.back() == '=')) rest = trim(rest.substr(0, rest.size() - 1));
    while (!rest.empty() && (rest.front() == '|' || rest.front() == ':' || rest.front() == '-' || rest.front() == '=')) rest = trim(rest.substr(1));
    if (rest.size() >= 2 && rest.front() == '(' && rest.back() == ')') rest = trim(rest.substr(1, rest.size() - 2));
    out = {rest, hex};
    return true;
}

std::vector<Swatch> parseList(const std::string& value) {
    std::vector<Swatch> out;
    std::string cur;
    auto take = [&] { Swatch s; if (parseLine(cur, s)) out.push_back(s); cur.clear(); };
    for (char c : value) { if (c == ';' || c == ',') take(); else cur += c; }
    take();
    return out;
}

bool rgbOf(const std::string& hex, int& r, int& g, int& b) {
    const std::string h = normHex(hex);
    if (h.empty()) return false;
    const unsigned v = (unsigned)std::stoul(h.substr(1), nullptr, 16);
    r = (int)(v >> 16 & 255); g = (int)(v >> 8 & 255); b = (int)(v & 255);
    return true;
}

std::string rgbWords(const std::string& hex) {
    int r, g, b;
    if (!rgbOf(hex, r, g, b)) return {};
    return "R " + std::to_string(r) + "  G " + std::to_string(g) + "  B " + std::to_string(b);
}

std::string cmykWords(const std::string& hex) {
    int r, g, b;
    if (!rgbOf(hex, r, g, b)) return {};
    const double R = r / 255.0, G = g / 255.0, B = b / 255.0, K = 1 - std::max({R, G, B});
    auto part = [&](double x) { return K >= 1 ? 0 : (int)std::lround(100 * (1 - x - K) / (1 - K)); };
    return "C " + std::to_string(part(R)) + "  M " + std::to_string(part(G)) + "  Y " + std::to_string(part(B)) + "  K " + std::to_string((int)std::lround(100 * K));
}

std::string toGpl(const std::string& title, const std::vector<Swatch>& sw) {
    std::string o = "GIMP Palette\nName: " + (title.empty() ? std::string("Palette") : title) + "\nColumns: " +
                    std::to_string(std::clamp((int)sw.size(), 1, 8)) + "\n#\n";
    for (const Swatch& s : sw) {
        int r, g, b;
        if (!rgbOf(s.hex, r, g, b)) continue;
        char buf[24];
        std::snprintf(buf, sizeof buf, "%3d %3d %3d\t", r, g, b);
        o += buf + (s.name.empty() ? s.hex : s.name) + "\n";
    }
    return o;
}

std::vector<Swatch> fromGpl(const std::string& text) {
    std::vector<Swatch> out;
    std::istringstream in(text);
    std::string l;
    bool first = true;
    while (std::getline(in, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (first) { first = false; if (trim(l) == "GIMP Palette") continue; }
        const std::string t = trim(l);
        if (t.empty() || t[0] == '#' || t.rfind("Name:", 0) == 0 || t.rfind("Columns:", 0) == 0) continue;
        std::istringstream ls(t);
        int r, g, b;
        if (!(ls >> r >> g >> b)) continue;
        std::string name;
        std::getline(ls, name);
        name = trim(name);
        const std::string hex = hexOf(r, g, b);
        if (name == hex || name == "Untitled") name.clear();
        out.push_back({name, hex});
    }
    return out;
}

std::string toAse(const std::string& title, const std::vector<Swatch>& sw) {
    std::vector<std::string> blocks;
    auto block = [&](unsigned type, const std::string& body) { std::string o; put16(o, type); put32(o, (std::uint32_t)body.size()); blocks.push_back(o + body); };
    block(0xC001, aseName(title.empty() ? "Palette" : title));
    for (const Swatch& s : sw) {
        int r, g, b;
        if (!rgbOf(s.hex, r, g, b)) continue;
        std::string body = aseName(s.name.empty() ? s.hex : s.name) + "RGB ";
        putFloat(body, r / 255.0f); putFloat(body, g / 255.0f); putFloat(body, b / 255.0f);
        put16(body, 0);   // global
        block(0x0001, body);
    }
    block(0xC002, "");
    std::string o = "ASEF";
    put16(o, 1); put16(o, 0);
    put32(o, (std::uint32_t)blocks.size());
    for (auto& b : blocks) o += b;
    return o;
}

std::vector<Swatch> fromAse(const std::string& bytes) {
    std::vector<Swatch> out;
    if (bytes.size() < 12 || bytes.compare(0, 4, "ASEF") != 0) return out;
    Reader rd{bytes, 4};
    rd.u16(); rd.u16();
    const std::uint32_t n = rd.u32();
    for (std::uint32_t i = 0; i < n && rd.ok; ++i) {
        const unsigned type = rd.u16();
        const std::uint32_t len = rd.u32();
        const size_t end = rd.at + len;
        if (!rd.ok || end > bytes.size()) break;
        if (type == 0x0001) {
            const unsigned nameLen = rd.u16();
            std::vector<char16_t> u;
            for (unsigned k = 0; k < nameLen && rd.ok; ++k) { const unsigned c = rd.u16(); if (c) u.push_back((char16_t)c); }
            if (rd.at + 4 > bytes.size()) break;
            const std::string model = bytes.substr(rd.at, 4);
            rd.at += 4;
            int r = -1, g = 0, b = 0;
            if (model == "RGB ") { r = (int)std::lround(rd.f32() * 255); g = (int)std::lround(rd.f32() * 255); b = (int)std::lround(rd.f32() * 255); }
            else if (model == "CMYK") {
                const float c = rd.f32(), m = rd.f32(), y = rd.f32(), k = rd.f32();
                r = (int)std::lround(255 * (1 - c) * (1 - k)); g = (int)std::lround(255 * (1 - m) * (1 - k)); b = (int)std::lround(255 * (1 - y) * (1 - k));
            } else if (model == "Gray") { r = g = b = (int)std::lround(rd.f32() * 255); }
            if (r >= 0 && rd.ok) {
                std::string name = utf8(u);
                const std::string hex = hexOf(r, g, b);
                if (name == hex) name.clear();
                out.push_back({name, hex});
            }
        }
        rd.at = end;
    }
    return out;
}

std::vector<Swatch> fromFile(const std::string& bytes) {
    if (bytes.compare(0, 4, "ASEF") == 0) return fromAse(bytes);
    return fromGpl(bytes);
}

Pixels loadPicture(const std::string& path) {
    Pixels px;
    std::ifstream in(studio::detail::u8path(path), std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string bytes = ss.str();
    int w = 0, h = 0, n = 0;
    unsigned char* d = bytes.empty() ? nullptr : stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), (int)bytes.size(), &w, &h, &n, 3);
    if (!d) return px;
    px.w = w; px.h = h;
    px.rgb.assign(d, d + (size_t)w * h * 3);
    stbi_image_free(d);
    return px;
}

std::string colourAt(const Pixels& px, double fx, double fy, int radius) {
    if (px.w <= 0 || px.h <= 0) return {};
    const int cx = std::clamp((int)(fx * px.w), 0, px.w - 1), cy = std::clamp((int)(fy * px.h), 0, px.h - 1);
    long sum[3] = {0, 0, 0};
    int n = 0;
    for (int y = std::max(0, cy - radius); y <= std::min(px.h - 1, cy + radius); ++y)
        for (int x = std::max(0, cx - radius); x <= std::min(px.w - 1, cx + radius); ++x) {
            const std::uint8_t* p = &px.rgb[((size_t)y * px.w + x) * 3];
            sum[0] += p[0]; sum[1] += p[1]; sum[2] += p[2]; ++n;
        }
    return hexOf((int)std::lround((double)sum[0] / n), (int)std::lround((double)sum[1] / n), (int)std::lround((double)sum[2] / n));
}

std::vector<std::string> mainColours(const Pixels& px, int n) {
    std::vector<std::string> out;
    if (px.w <= 0 || px.h <= 0 || n <= 0) return out;
    // Every pixel of a picture no larger than about 250 across, counted in buckets of 4 bits a channel.
    struct Bucket { double r = 0, g = 0, b = 0; long n = 0; };
    std::map<int, Bucket> buckets;
    const int step = std::max(1, std::max(px.w, px.h) / 250);
    for (int y = 0; y < px.h; y += step)
        for (int x = 0; x < px.w; x += step) {
            const std::uint8_t* p = &px.rgb[((size_t)y * px.w + x) * 3];
            Bucket& b = buckets[(p[0] >> 4) << 8 | (p[1] >> 4) << 4 | (p[2] >> 4)];
            b.r += p[0]; b.g += p[1]; b.b += p[2]; ++b.n;
        }
    std::vector<Bucket> list;
    for (auto& [k, b] : buckets) list.push_back({b.r / b.n, b.g / b.n, b.b / b.n, b.n});
    std::sort(list.begin(), list.end(), [](const Bucket& a, const Bucket& b) { return a.n > b.n; });
    // Merge shades closer than about a tenth of the way across the colour cube into the bigger one.
    std::vector<Bucket> kept;
    for (const Bucket& b : list) {
        bool merged = false;
        for (Bucket& k : kept)
            if (std::hypot(k.r - b.r, std::hypot(k.g - b.g, k.b - b.b)) < 44) {
                const double t = (double)b.n / (k.n + b.n);
                k.r += (b.r - k.r) * t; k.g += (b.g - k.g) * t; k.b += (b.b - k.b) * t; k.n += b.n;
                merged = true;
                break;
            }
        if (!merged) kept.push_back(b);
    }
    std::sort(kept.begin(), kept.end(), [](const Bucket& a, const Bucket& b) { return a.n > b.n; });
    for (const Bucket& k : kept) {
        if ((int)out.size() >= n) break;
        out.push_back(hexOf((int)std::lround(k.r), (int)std::lround(k.g), (int)std::lround(k.b)));
    }
    return out;
}

void mergeInto(std::vector<Swatch>& have, const std::vector<Swatch>& add) {
    auto low = [](std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; };
    for (const Swatch& s : add) {
        const bool dup = std::any_of(have.begin(), have.end(), [&](const Swatch& h) {
            return s.name.empty() ? h.hex == s.hex : low(h.name) == low(s.name);
        });
        if (!dup) have.push_back(s);
    }
}

}  // namespace studio::palette
