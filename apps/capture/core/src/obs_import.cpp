#include "ncap/obs_import.hpp"

#include "ncap/dsp.hpp"
#include "ncap/keying.hpp"
#include "ncap/routing.hpp"
#include "ncap/grade.hpp"
#include "ncap/web.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

namespace ncap::obs {

using nlohmann::json;

namespace {

constexpr float kPi = 3.14159265358979f;

float num(const json& j, const char* key, float def) {
    if (!j.is_object() || !j.contains(key)) return def;
    const json& v = j[key];
    if (v.is_number()) {
        const float f = v.get<float>();
        return std::isfinite(f) ? f : def;
    }
    if (v.is_boolean()) return v.get<bool>() ? 1.0f : 0.0f;
    return def;
}

int integer(const json& j, const char* key, int def) {
    if (!j.is_object() || !j.contains(key) || !j[key].is_number()) return def;
    const double d = j[key].get<double>();
    return std::isfinite(d) ? (int)d : def;
}

std::string str(const json& j, const char* key, const std::string& def = "") {
    if (!j.is_object() || !j.contains(key) || !j[key].is_string()) return def;
    return j[key].get<std::string>();
}

bool flag(const json& j, const char* key, bool def) {
    if (!j.is_object() || !j.contains(key)) return def;
    if (j[key].is_boolean()) return j[key].get<bool>();
    if (j[key].is_number()) return j[key].get<double>() != 0;
    return def;
}

const json& obj(const json& j, const char* key) {
    static const json empty = json::object();
    return j.is_object() && j.contains(key) && j[key].is_object() ? j[key] : empty;
}

// The offset of OBS's alignment point within a box of this size.
void alignOffset(int align, float w, float h, float& ox, float& oy) {
    ox = (align & 2) ? w : (align & 1) ? 0 : w * 0.5f;
    oy = (align & 8) ? h : (align & 4) ? 0 : h * 0.5f;
}

std::string lowerAscii(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string unescapeObs(const std::string& s) {
    // OBS writes ':' in window names as "#3A" and '#' as "#22".
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s.compare(i, 3, "#3A") == 0) { out += ':'; i += 2; }
        else if (s.compare(i, 3, "#22") == 0) { out += '#'; i += 2; }
        else out += s[i];
    }
    return out;
}

std::string folderOf(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

std::string windowsPath(std::string p) {
    // OBS writes forward slashes; Capture keeps Windows' own.
    for (char& c : p) if (c == '/') c = '\\';
    return p;
}

bool isFolderLike(const std::string& p) {
    // A slideshow entry without an extension is a folder.
    const size_t slash = p.find_last_of("\\/");
    const size_t dot = p.find_last_of('.');
    return dot == std::string::npos || (slash != std::string::npos && dot < slash);
}

// Volume as OBS keeps it (a multiplier) -> Capture's (the same, clamped to what the fader goes to).
float volumeFrom(const json& src) {
    const float v = num(src, "volume", 1.0f);
    return std::clamp(v, 0.0f, 2.0f);
}

}  // namespace

bool needsSourceSize(const Placement& p) { return p.boundsType != 1 || p.boundsX <= 0 || p.boundsY <= 0; }

Transform place(const Placement& p, float sw, float sh) {
    Transform t;
    const float cx = std::max(1.0f, sw - p.cropLeft - p.cropRight), cy = std::max(1.0f, sh - p.cropTop - p.cropBottom);
    float sx = p.scaleX, sy = p.scaleY;
    float ox = 0, oy = 0;
    if (p.boundsType != 0 && p.boundsX > 0 && p.boundsY > 0) {
        // OBS's calculate_bounds_data, step by step.
        const float w = cx * std::fabs(sx), h = cy * std::fabs(sy);
        const float itemAspect = h > 0 ? w / h : 1, boundsAspect = p.boundsX / p.boundsY;
        int type = p.boundsType;
        if (type == 6 && (w > p.boundsX || h > p.boundsY)) type = 2;
        if (type == 2 || type == 3) {
            bool useWidth = boundsAspect < itemAspect;
            if (type == 3) useWidth = !useWidth;
            const float mul = useWidth ? p.boundsX / std::max(w, 1e-4f) : p.boundsY / std::max(h, 1e-4f);
            sx *= mul, sy *= mul;
        } else if (type == 4) {
            const float mul = p.boundsX / std::max(w, 1e-4f);
            sx *= mul, sy *= mul;
        } else if (type == 5) {
            const float mul = p.boundsY / std::max(h, 1e-4f);
            sx *= mul, sy *= mul;
        } else if (type == 1) {
            sx = std::copysign(p.boundsX / cx, sx);
            sy = std::copysign(p.boundsY / cy, sy);
        }
        const float cw = cx * sx, ch = cy * sy;
        // The content inside the box, by the box's own alignment (OBS adds it with negative differences).
        float bx = 0, by = 0;
        alignOffset(p.boundsAlign, -(p.boundsX - cw), -(p.boundsY - ch), bx, by);
        float ax = 0, ay = 0;
        alignOffset(p.align, p.boundsX, p.boundsY, ax, ay);
        ox = bx + ax, oy = by + ay;
    } else {
        alignOffset(p.align, cx * std::fabs(sx), cy * std::fabs(sy), ox, oy);
    }
    // The content's rectangle in the item's own space (before rotation): p * scale - origin.
    const float x0 = std::min(0.0f, cx * sx) - ox, x1 = std::max(0.0f, cx * sx) - ox;
    const float y0 = std::min(0.0f, cy * sy) - oy, y1 = std::max(0.0f, cy * sy) - oy;
    const float lcx = (x0 + x1) * 0.5f, lcy = (y0 + y1) * 0.5f;
    const float r = p.rotation * kPi / 180.0f;
    const float ccx = p.posX + lcx * std::cos(r) - lcy * std::sin(r);
    const float ccy = p.posY + lcx * std::sin(r) + lcy * std::cos(r);
    const float W = (x1 - x0) * p.canvasScaleX, H = (y1 - y0) * p.canvasScaleY;
    t.width = std::max(1.0f, W);
    t.height = std::max(1.0f, H);
    t.x = ccx * p.canvasScaleX - t.width * 0.5f;
    t.y = ccy * p.canvasScaleY - t.height * 0.5f;
    float rot = std::fmod(p.rotation, 360.0f);
    if (rot < 0) rot += 360.0f;
    t.rotation = rot;
    t.cropLeft = p.cropLeft, t.cropTop = p.cropTop, t.cropRight = p.cropRight, t.cropBottom = p.cropBottom;
    t.flipH = sx < 0;
    t.flipV = sy < 0;
    return t;
}

WindowRef parseWindow(const std::string& w) {
    WindowRef r;
    // Split on the first two ':' (the parts themselves have theirs escaped).
    const size_t a = w.find(':');
    if (a == std::string::npos) { r.title = unescapeObs(w); return r; }
    const size_t b = w.find(':', a + 1);
    r.title = unescapeObs(w.substr(0, a));
    if (b == std::string::npos) { r.windowClass = unescapeObs(w.substr(a + 1)); return r; }
    r.windowClass = unescapeObs(w.substr(a + 1, b - a - 1));
    r.exe = unescapeObs(w.substr(b + 1));
    return r;
}

std::string colourFromObs(std::uint32_t abgr) {
    const unsigned r = abgr & 0xFF, g = (abgr >> 8) & 0xFF, b = (abgr >> 16) & 0xFF, a = (abgr >> 24) & 0xFF;
    char buf[16];
    if (a == 255) std::snprintf(buf, sizeof buf, "#%02X%02X%02X", r, g, b);
    else std::snprintf(buf, sizeof buf, "#%02X%02X%02X%02X", r, g, b, a);
    return buf;
}

bool canvasFromProfile(const std::string& ini, int& w, int& h) {
    bool inVideo = false;
    int cw = 0, ch = 0;
    size_t at = 0;
    while (at <= ini.size()) {
        size_t end = ini.find('\n', at);
        if (end == std::string::npos) end = ini.size();
        std::string line = ini.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        size_t s = 0;
        while (s < line.size() && (line[s] == ' ' || line[s] == '\t' || (unsigned char)line[s] == 0xEF || (unsigned char)line[s] == 0xBB ||
                                   (unsigned char)line[s] == 0xBF))
            ++s;
        line = line.substr(s);
        if (line.empty()) continue;
        if (line[0] == '[') { inVideo = line == "[Video]"; continue; }
        if (!inVideo) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "BaseCX") cw = std::atoi(v.c_str());
        else if (k == "BaseCY") ch = std::atoi(v.c_str());
        if (at > ini.size()) break;
    }
    if (cw < 16 || ch < 16 || cw > 16384 || ch > 16384) return false;
    w = cw, h = ch;
    return true;
}

namespace {

struct Importer {
    const json& root;
    SceneCollection& into;
    const Resolver& resolver;
    const Options& options;
    Result& result;
    float csx = 1, csy = 1;

    Importer(const json& r, SceneCollection& c, const Resolver& res, const Options& o, Result& out)
        : root(r), into(c), resolver(res), options(o), result(out) {}

    std::map<std::string, const json*> byName, byUuid;   // OBS sources (scenes and groups included)
    std::map<std::string, Id> made;                        // OBS source name -> Capture source
    std::map<std::string, Id> sceneIds;                    // OBS scene name -> Capture scene
    std::set<std::string> noted;

    void note(const std::string& text) {
        if (noted.insert(text).second) result.notes.push_back(text);
    }

    const json* find(const json& item) {
        const std::string uuid = str(item, "source_uuid");
        if (!uuid.empty()) {
            auto it = byUuid.find(uuid);
            if (it != byUuid.end()) return it->second;
        }
        auto it = byName.find(str(item, "name"));
        return it == byName.end() ? nullptr : it->second;
    }

    static std::string kindOf(const json& src) {
        std::string id = str(src, "id");
        // Versioned ids ("color_source_v3", "text_gdiplus_v3"): the plain name.
        for (const char* base : {"color_source", "text_gdiplus", "chroma_key_filter", "color_key_filter", "color_filter", "noise_suppress_filter",
                                 "browser_source", "ffmpeg_source", "image_source", "noise_gate_filter", "gain_filter", "compressor_filter",
                                 "limiter_filter", "expander_filter", "crop_filter", "text_ft2_source"})
            if (id.rfind(base, 0) == 0) return base;
        return id;
    }

    // ---- sound
    void soundSettings(const json& src, json& s) {
        s["volume"] = volumeFrom(src);
        s["muted"] = flag(src, "muted", false);
        if (src.contains("mixers") && src["mixers"].is_number()) {
            const int mixers = integer(src, "mixers", 0);
            unsigned buses = 0;
            // OBS streams track 1 unless told otherwise; recordings take the tracks the source is on.
            if (mixers & 1) buses |= routing::Stream;
            const unsigned tracks[6] = {routing::Track1, routing::Track2, routing::Track3, routing::Track4, routing::Track5, routing::Track6};
            for (int i = 0; i < 6; ++i)
                if (mixers & (1 << i)) buses |= tracks[i];
            s["buses"] = buses;
            s["monitorChosen"] = false;
        }
        const dsp::Chain chain = audioFilters(src);
        if (!chain.empty()) s["filters"] = json::parse(dsp::toJson(chain), nullptr, false);
    }

    dsp::Chain audioFilters(const json& src) {
        dsp::Chain c;
        if (!src.contains("filters") || !src["filters"].is_array()) return c;
        for (const json& f : src["filters"]) {
            if (c.size() >= 16) break;
            const std::string k = kindOf(f);
            const json& s = obj(f, "settings");
            const bool on = flag(f, "enabled", true);
            auto add = [&](dsp::Type t, std::map<std::string, float> v) {
                dsp::Filter x = dsp::Filter::make(t);
                for (auto& [key, val] : v) x.values[key] = val;
                x.enabled = on;
                c.push_back(x);
            };
            if (k == "gain_filter") add(dsp::Type::Gain, {{"gain", num(s, "db", 0)}});
            else if (k == "noise_gate_filter")
                add(dsp::Type::NoiseGate, {{"open", num(s, "open_threshold", -26)}, {"close", num(s, "close_threshold", -32)},
                                            {"attack", num(s, "attack_time", 25)}, {"hold", num(s, "hold_time", 200)}, {"release", num(s, "release_time", 150)}});
            else if (k == "noise_suppress_filter") add(dsp::Type::NoiseSuppression, {{"strength", std::clamp(-num(s, "suppress_level", -30), 3.0f, 40.0f)}});
            else if (k == "compressor_filter")
                add(dsp::Type::Compressor, {{"threshold", num(s, "threshold", -18)}, {"ratio", num(s, "ratio", 10)}, {"attack", num(s, "attack_time", 6)},
                                             {"release", num(s, "release_time", 60)}, {"makeup", num(s, "output_gain", 0)}});
            else if (k == "limiter_filter") add(dsp::Type::Limiter, {{"ceiling", num(s, "threshold", -6)}, {"release", num(s, "release_time", 60)}});
            else if (k == "expander_filter")
                add(dsp::Type::Expander, {{"threshold", num(s, "threshold", -40)}, {"ratio", num(s, "ratio", 2)}, {"attack", num(s, "attack_time", 10)},
                                           {"release", num(s, "release_time", 50)}});
            else if (k.find("filter") != std::string::npos && k != "chroma_key_filter" && k != "color_key_filter" && k != "color_filter" &&
                     k != "crop_filter" && k != "color_correction_filter" && k != "color_grade_filter")
                note("The OBS filter \"" + str(f, "name", k) + "\" has no equal in Capture, so it was left out.");
        }
        // Clamp to Capture's ranges.
        return dsp::fromJson(dsp::toJson(c));
    }

    // ---- video filters: a key, colour correction, a crop
    void videoFilters(const json& src, keying::Key& key, grade::Grade& g, float crop[4]) {
        if (!src.contains("filters") || !src["filters"].is_array()) return;
        for (const json& f : src["filters"]) {
            const std::string k = kindOf(f);
            const json& s = obj(f, "settings");
            const bool on = flag(f, "enabled", true);
            if (k == "chroma_key_filter" || k == "color_key_filter") {
                key.on = on;
                const std::string type = str(s, "key_color_type", "green");
                if (type == "blue") key.colour = keying::kBlue;
                else if (type == "magenta") key.colour = {255, 0, 255, 255};
                else if (type == "custom" || type == "red") {
                    const std::string c = colourFromObs((std::uint32_t)integer(s, "key_color", 0xFF00FF00));
                    sourceutil::parseColour(c, key.colour);
                    key.colour.a = 255;
                } else key.colour = keying::kGreen;
                // OBS: similarity 1-1000 (400 default), smoothness 1-1000 (80), spill 1-1000 (100).
                key.similarity = std::clamp(num(s, "similarity", 400) / 10.0f, 0.0f, 100.0f);
                key.smoothness = std::clamp(num(s, "smoothness", 80) / 10.0f, 0.0f, 100.0f);
                key.spill = std::clamp(num(s, "spill", 100) / 10.0f, 0.0f, 100.0f);
            } else if (k == "color_filter" || k == "color_correction_filter") {
                g.on = on;
                // OBS: brightness -1..1, contrast -4..4 (applied as (c-0.5)*(1+contrast)... roughly), saturation -1..5,
                // gamma -3..3, hue shift -180..180. Capture's sliders are -100..100.
                g.brightness = std::clamp(num(s, "brightness", 0) * 100.0f, -100.0f, 100.0f);
                g.contrast = std::clamp(num(s, "contrast", 0) * 50.0f, -100.0f, 100.0f);
                const float sat = num(s, "saturation", 0);
                g.saturation = std::clamp(sat < 0 ? sat * 100.0f : sat * 50.0f, -100.0f, 100.0f);
                g.gamma = std::clamp(-num(s, "gamma", 0) * 33.0f, -100.0f, 100.0f);
                if (std::fabs(num(s, "hue_shift", 0)) > 1) note("OBS's hue shift isn't in Capture's colour correction, so it was left out.");
            } else if (k == "crop_filter") {
                if (!on) continue;
                if (flag(s, "relative", true)) {
                    crop[0] += std::max(0.0f, num(s, "left", 0));
                    crop[1] += std::max(0.0f, num(s, "top", 0));
                    crop[2] += std::max(0.0f, num(s, "right", 0));
                    crop[3] += std::max(0.0f, num(s, "bottom", 0));
                } else {
                    note("A crop filter set by size rather than edges was left out (\"" + str(src, "name") + "\").");
                }
            }
        }
    }

    // ---- a source, made once and shared by every scene that shows it
    Id sourceFor(const json& src, std::string& kindOut, float& knownW, float& knownH) {
        const std::string name = str(src, "name");
        const std::string kind = kindOf(src);
        kindOut = kind;
        knownW = knownH = 0;
        const json& s = obj(src, "settings");
        json out = json::object();
        std::optional<SourceKind> k;
        if (kind == "monitor_capture" || kind == "screen_capture") {
            k = SourceKind::Display;
            float w = 0, h = 0;
            std::string mon;
            if (resolver.monitor) mon = resolver.monitor(integer(s, "monitor", 0), str(s, "monitor_id"), w, h);
            out = {{"monitor", mon}, {"method", "auto"}, {"cursor", flag(s, "capture_cursor", true)}};
            knownW = w, knownH = h;
        } else if (kind == "window_capture" || (kind == "game_capture" && str(s, "capture_mode", "any_fullscreen") == "window" && !str(s, "window").empty())) {
            k = SourceKind::Window;
            const WindowRef w = parseWindow(str(s, "window"));
            out = {{"title", w.title}, {"class", w.windowClass}, {"exe", w.exe}, {"method", "auto"}, {"cursor", flag(s, "cursor", true)}};
            if (kind == "game_capture")
                note("Game captures came across as window captures. Capture records the game's window without hooking into it.");
        } else if (kind == "game_capture") {
            k = SourceKind::Display;
            float w = 0, h = 0;
            std::string mon;
            if (resolver.monitor) mon = resolver.monitor(0, "", w, h);
            out = {{"monitor", mon}, {"method", "auto"}, {"cursor", false}};
            knownW = w, knownH = h;
            note("A game capture set to any full-screen game came across as a capture of your main display. Capture never hooks into games.");
        } else if (kind == "dshow_input" || kind == "av_capture_input" || kind == "v4l2_input") {
            k = SourceKind::Camera;
            const std::string dev = str(s, "video_device_id");
            const size_t colon = dev.find(':');
            const std::string camName = colon == std::string::npos ? dev : dev.substr(0, colon);
            const std::string path = colon == std::string::npos ? std::string() : dev.substr(colon + 1);
            std::string link = resolver.camera ? resolver.camera(camName, path) : std::string();
            if (link.empty()) {
                link = path;
                note("The camera \"" + camName + "\" isn't connected now. Its source is kept; choose the camera in its settings if it doesn't appear.");
            }
            out = {{"device", link}, {"name", camName}};
            const std::string res = str(s, "resolution");
            int rw = 0, rh = 0;
            if (integer(s, "res_type", 0) == 1 && std::sscanf(res.c_str(), "%dx%d", &rw, &rh) == 2 && rw > 0 && rh > 0) knownW = (float)rw, knownH = (float)rh;
        } else if (kind == "image_source") {
            k = SourceKind::Image;
            const std::string file = windowsPath(str(s, "file"));
            out = {{"file", file}};
            float w = 0, h = 0;
            if (resolver.pictureSize && !file.empty() && resolver.pictureSize(file, w, h)) knownW = w, knownH = h;
        } else if (kind == "slideshow" || kind == "slideshow_v2") {
            k = SourceKind::Slideshow;
            std::string folder;
            if (s.contains("files") && s["files"].is_array())
                for (const json& f : s["files"]) {
                    const std::string v = windowsPath(f.is_object() ? str(f, "value") : f.is_string() ? f.get<std::string>() : "");
                    if (v.empty()) continue;
                    const std::string fo = isFolderLike(v) ? v : folderOf(v);
                    if (folder.empty()) folder = fo;
                    else if (lowerAscii(fo) != lowerAscii(folder)) {
                        note("The slideshow \"" + name + "\" had pictures from several folders. Capture shows one folder, so it uses the first.");
                        break;
                    }
                }
            int w = 1920, h = 1080;
            const std::string size = str(s, "use_custom_size");
            if (std::sscanf(size.c_str(), "%dx%d", &w, &h) != 2 || w <= 0 || h <= 0) w = into.canvasWidth, h = into.canvasHeight;
            out = {{"folder", folder}, {"seconds", std::clamp(num(s, "slide_time", 8000) / 1000.0f, 1.0f, 3600.0f)},
                   {"shuffle", flag(s, "randomize", false)}, {"width", w}, {"height", h}};
            knownW = (float)w, knownH = (float)h;
        } else if (kind == "ffmpeg_source") {
            if (!flag(s, "is_local_file", true)) {
                note("The media source \"" + name + "\" played a network stream, which Capture can't open yet, so it was left out.");
                return {};
            }
            k = SourceKind::Media;
            out = {{"files", json::array({windowsPath(str(s, "local_file"))})}, {"loop", flag(s, "looping", false)}, {"shuffle", false}};
            soundSettings(src, out);
        } else if (kind == "vlc_source") {
            k = SourceKind::Media;
            json files = json::array();
            if (s.contains("playlist") && s["playlist"].is_array())
                for (const json& f : s["playlist"]) {
                    const std::string v = windowsPath(f.is_object() ? str(f, "value") : "");
                    if (!v.empty() && !isFolderLike(v)) files.push_back(v);
                }
            out = {{"files", files}, {"loop", flag(s, "loop", true)}, {"shuffle", flag(s, "shuffle", false)}};
            soundSettings(src, out);
        } else if (kind == "text_gdiplus" || kind == "text_ft2_source") {
            k = SourceKind::Text;
            const json& font = obj(s, "font");
            const int flags = integer(font, "flags", 0);
            std::uint32_t colour = (std::uint32_t)integer(s, kind == "text_ft2_source" ? "color1" : "color", (int)0xFFFFFFFFu);
            if (s.contains(kind == "text_ft2_source" ? "color1" : "color") && s[kind == "text_ft2_source" ? "color1" : "color"].is_number_unsigned())
                colour = s[kind == "text_ft2_source" ? "color1" : "color"].get<std::uint32_t>();
            out = {{"text", str(s, "text")}, {"font", str(font, "face", "Segoe UI")}, {"size", std::clamp(integer(font, "size", 64), 6, 1000)},
                   {"colour", colourFromObs(colour | 0xFF000000u)}, {"bold", (flags & 1) != 0}, {"italic", (flags & 2) != 0}};
            if (flag(s, "outline", false)) {
                std::uint32_t oc = 0xFF000000u;
                if (s.contains("outline_color") && s["outline_color"].is_number_unsigned()) oc = s["outline_color"].get<std::uint32_t>();
                out["outline"] = std::clamp(integer(s, "outline_size", 2), 0, 40);
                out["outlineColour"] = colourFromObs(oc | 0xFF000000u);
            } else {
                out["outline"] = 0;
            }
            if (flag(s, "read_from_file", false)) note("The text \"" + name + "\" was read from a file in OBS; Capture has its last words but won't follow the file.");
        } else if (kind == "color_source") {
            k = SourceKind::Colour;
            std::uint32_t c = 0xFFD1D1D1u;
            if (s.contains("color") && s["color"].is_number_unsigned()) c = s["color"].get<std::uint32_t>();
            const int w = std::clamp(integer(s, "width", into.canvasWidth), 1, 16384), h = std::clamp(integer(s, "height", into.canvasHeight), 1, 16384);
            out = {{"colour", colourFromObs(c)}, {"width", w}, {"height", h}};
            knownW = (float)w, knownH = (float)h;
        } else if (kind == "browser_source") {   // a web page source of Capture's own (0.31)
            k = SourceKind::Browser;
            web::Page p;
            p.width = std::clamp(integer(s, "width", 800), web::kMinSide, web::kMaxSide);
            p.height = std::clamp(integer(s, "height", 600), web::kMinSide, web::kMaxSide);
            const std::string typed = flag(s, "is_local_file", false) ? str(s, "local_file") : str(s, "url");
            p.url = web::normaliseUrl(typed);
            if (!str(s, "css").empty()) p.css = str(s, "css");
            if (flag(s, "fps_custom", false)) p.fps = std::clamp(integer(s, "fps", 30), 10, 60);
            if (flag(s, "reroute_audio", false)) p.sound = web::Sound::Mixer;
            p.reloadWhenShown = flag(s, "restart_when_active", false);
            p.pauseWhenHidden = flag(s, "shutdown", false);
            out = nlohmann::json::parse(web::toJson(p));
            knownW = (float)p.width, knownH = (float)p.height;
            if (p.url.empty() && !typed.empty())
                note("The web page \"" + name + "\" has an address Capture won't open (" + typed.substr(0, 60) + "); give it another from its menu.");
            if (str(s, "url").find("obsproject") != std::string::npos || !str(s, "js").empty())
                note("The web page \"" + name + "\" may rely on OBS's own page features, which Capture doesn't offer.");
        } else if (kind == "wasapi_input_capture") {
            k = SourceKind::InputAudio;
            out = {{"device", str(s, "device_id", "default")}};
            soundSettings(src, out);
        } else if (kind == "wasapi_output_capture") {
            k = SourceKind::DesktopAudio;
            out = {{"device", str(s, "device_id", "default")}};
            soundSettings(src, out);
        } else if (kind == "wasapi_process_output_capture") {
            k = SourceKind::ApplicationAudio;
            out = {{"exe", parseWindow(str(s, "window")).exe}};
            soundSettings(src, out);
        } else {
            note("\"" + name + "\" is an OBS " + kind + " source, which Capture doesn't have, so it was left out.");
            return {};
        }
        if (isAudioOnly(*k) && !options.soundSources) return {};
        auto it = made.find(name);
        if (it != made.end()) return it->second;
        // A name Capture already uses gets a number.
        std::string unique = name.empty() ? "Source" : name;
        for (int n = 2; n < 1000; ++n) {
            bool taken = false;
            for (const Source& x : into.sources()) taken = taken || lowerAscii(x.name) == lowerAscii(unique);
            if (!taken) break;
            unique = name + " " + std::to_string(n);
        }
        // Video sources keep their colour correction in their own settings (the camera looks the same in every scene).
        if (!isAudioOnly(*k)) {
            keying::Key unusedKey;
            grade::Grade g;
            float crop[4] = {0, 0, 0, 0};
            videoFilters(src, unusedKey, g, crop);
            if (g.on) out["grade"] = json::parse(grade::toJson(g), nullptr, false);
        }
        const Id id = into.addSource(*k, unique, out.dump());
        made[name] = id;
        ++result.sources;
        return id;
    }

    Placement placementOf(const json& item) {
        Placement p;
        const json& pos = obj(item, "pos");
        const json& scale = obj(item, "scale");
        const json& bounds = obj(item, "bounds");
        p.posX = num(pos, "x", 0), p.posY = num(pos, "y", 0);
        p.scaleX = num(scale, "x", 1), p.scaleY = num(scale, "y", 1);
        if (std::fabs(p.scaleX) < 1e-4f) p.scaleX = 1e-4f;
        if (std::fabs(p.scaleY) < 1e-4f) p.scaleY = 1e-4f;
        p.rotation = num(item, "rot", 0);
        p.align = integer(item, "align", 5);
        p.boundsType = std::clamp(integer(item, "bounds_type", 0), 0, 6);
        p.boundsAlign = integer(item, "bounds_align", 0);
        p.boundsX = num(bounds, "x", 0), p.boundsY = num(bounds, "y", 0);
        p.cropLeft = std::max(0.0f, num(item, "crop_left", 0));
        p.cropTop = std::max(0.0f, num(item, "crop_top", 0));
        p.cropRight = std::max(0.0f, num(item, "crop_right", 0));
        p.cropBottom = std::max(0.0f, num(item, "crop_bottom", 0));
        p.canvasScaleX = csx, p.canvasScaleY = csy;
        return p;
    }

    // Adds one OBS item to `scene`. `outer` composes a group's own placement over its children's.
    void addItem(const Id& scene, const json& item, const Placement* outer, int depth) {
        const json* src = find(item);
        if (!src) {
            note("An item in a scene pointed at a source the file doesn't have, so it was left out.");
            return;
        }
        const std::string kind = kindOf(*src);
        Placement p = placementOf(item);
        if (outer) {
            // A group's children are placed in the group's space: the group's scale and turn apply to them.
            const float r = outer->rotation * kPi / 180.0f;
            const float x = p.posX * outer->scaleX, y = p.posY * outer->scaleY;
            p.posX = outer->posX + x * std::cos(r) - y * std::sin(r);
            p.posY = outer->posY + x * std::sin(r) + y * std::cos(r);
            p.scaleX *= outer->scaleX, p.scaleY *= outer->scaleY;
            p.boundsX *= std::fabs(outer->scaleX), p.boundsY *= std::fabs(outer->scaleY);
            p.rotation += outer->rotation;
            if (outer->align != 5 || outer->boundsType != 0) note("A group placed by something other than its top-left corner may sit a little differently.");
        }
        Id itemId;
        if (kind == "scene") {
            auto it = sceneIds.find(str(*src, "name"));
            if (it == sceneIds.end()) return;
            if (into.wouldLoop(scene, it->second)) {
                note("A scene that showed itself (through another scene) was left out of itself.");
                return;
            }
            const Id ss = into.sceneSource(it->second);
            itemId = into.addItem(scene, ss, place(p, (float)into.canvasWidth / csx, (float)into.canvasHeight / csy));
        } else if (kind == "group") {
            if (depth > 3) return;
            // The children go into a group of their own (a scene in the Groups folder), as Capture keeps groups.
            const Placement groupPlace = p;
            const Id inner = into.addScene(str(*src, "name", "Group"));
            into.setSceneFolder(inner, "Groups");
            const json& gs = obj(*src, "settings");
            if (gs.contains("items") && gs["items"].is_array())
                for (const json& child : gs["items"]) addItem(inner, child, &groupPlace, depth + 1);
            itemId = into.addItem(scene, into.sceneSource(inner));
        } else {
            std::string k;
            float w = 0, h = 0;
            const Id source = sourceFor(*src, k, w, h);
            if (source.empty()) return;
            const Source* s = into.source(source);
            if (!s || isAudioOnly(s->kind)) {
                note("Sound sources in OBS scenes came across once each: in Capture they're heard in every scene, in the mixer.");
                return;
            }
            // Crop filters add to the item's crop.
            keying::Key key;
            grade::Grade g;
            float crop[4] = {0, 0, 0, 0};
            videoFilters(*src, key, g, crop);
            p.cropLeft += crop[0], p.cropTop += crop[1], p.cropRight += crop[2], p.cropBottom += crop[3];
            Transform t;
            const bool known = w > 0 && h > 0;
            if (known || !needsSourceSize(p)) t = place(p, known ? w : p.boundsX, known ? h : p.boundsY);
            else {
                // Placed for now as if it were the canvas's size; the window places it exactly once it runs.
                t = place(p, (float)into.canvasWidth / csx, (float)into.canvasHeight / csy);
            }
            itemId = into.addItem(scene, source, t);
            if (!itemId.empty() && !known && needsSourceSize(p)) result.pending.push_back({scene, itemId, p});
            if (!itemId.empty() && key.on) into.setItemKey(scene, itemId, key);
        }
        if (itemId.empty()) return;
        if (!flag(item, "visible", true)) into.setItemVisible(scene, itemId, false);
        if (flag(item, "locked", false)) into.setItemLocked(scene, itemId, true);
    }

    bool run(std::string& error) {
        if (!root.is_object() || !root.contains("sources") || !root["sources"].is_array()) {
            error = "That isn't an OBS scene collection (it has no sources).";
            return false;
        }
        auto indexOne = [&](const json& s) {
            if (!s.is_object()) return;
            byName[str(s, "name")] = &s;
            const std::string u = str(s, "uuid");
            if (!u.empty()) byUuid[u] = &s;
        };
        auto index = [&](const json& arr) {
            if (arr.is_array())
                for (const json& s : arr) indexOne(s);
        };
        // OBS's global sound devices (Settings › Audio) can be shown in scenes too, by name.
        for (const char* key : {"DesktopAudioDevice1", "DesktopAudioDevice2", "AuxAudioDevice1", "AuxAudioDevice2", "AuxAudioDevice3", "AuxAudioDevice4"})
            if (root.contains(key)) indexOne(root[key]);
        index(root["sources"]);
        if (root.contains("groups")) index(root["groups"]);
        // Scenes, in OBS's order (then any it didn't list).
        std::vector<const json*> scenes;
        std::set<std::string> listed;
        if (root.contains("scene_order") && root["scene_order"].is_array())
            for (const json& o : root["scene_order"]) {
                auto it = byName.find(str(o, "name"));
                if (it != byName.end() && kindOf(*it->second) == "scene" && listed.insert(it->first).second) scenes.push_back(it->second);
            }
        for (const json& s : root["sources"])
            if (s.is_object() && kindOf(s) == "scene" && listed.insert(str(s, "name")).second) scenes.push_back(&s);
        if (scenes.empty()) {
            error = "That OBS scene collection has no scenes.";
            return false;
        }
        result.collectionName = str(root, "name");
        for (const json* s : scenes) {
            const Id id = into.addScene(str(*s, "name", "Scene"));
            sceneIds[str(*s, "name")] = id;
            result.scenes.push_back(id);
        }
        for (const json* s : scenes) {
            const Id id = sceneIds[str(*s, "name")];
            const json& set = obj(*s, "settings");
            if (set.contains("items") && set["items"].is_array())
                for (const json& item : set["items"]) addItem(id, item, nullptr, 0);
        }
        // OBS's global sound sources (Settings › Audio): desktop audio and microphones.
        if (options.soundSources)
            for (const char* key : {"DesktopAudioDevice1", "DesktopAudioDevice2", "AuxAudioDevice1", "AuxAudioDevice2", "AuxAudioDevice3",
                                    "AuxAudioDevice4"})
                if (root.contains(key) && root[key].is_object()) {
                    std::string k;
                    float w, h;
                    sourceFor(root[key], k, w, h);
                }
        // Sound sources used by no scene item (OBS lists them among the sources) come too.
        if (options.soundSources)
            for (const json& s : root["sources"]) {
                const std::string k = kindOf(s);
                if (k == "wasapi_input_capture" || k == "wasapi_output_capture" || k == "wasapi_process_output_capture") {
                    std::string kk;
                    float w, h;
                    sourceFor(s, kk, w, h);
                }
            }
        auto cur = sceneIds.find(str(root, "current_program_scene", str(root, "current_scene")));
        if (cur != sceneIds.end()) result.currentScene = cur->second;
        if (root.contains("transitions") && root["transitions"].is_array() && !root["transitions"].empty())
            note("OBS's transitions weren't brought across; choose one in Capture's Transitions.");
        return true;
    }
};

}  // namespace

bool importCollection(const std::string& text, SceneCollection& into, const Resolver& resolver, const Options& options, Result& result,
                      std::string& error) {
    const json root = json::parse(text, nullptr, false);
    if (root.is_discarded()) {
        error = "That isn't an OBS scene collection (it isn't a JSON file).";
        return false;
    }
    SceneCollection before = into;
    Result r;
    Importer im(root, into, resolver, options, r);
    if (options.obsCanvasW > 0 && options.obsCanvasH > 0) {
        im.csx = (float)into.canvasWidth / (float)options.obsCanvasW;
        im.csy = (float)into.canvasHeight / (float)options.obsCanvasH;
    }
    if (!im.run(error)) {
        into = before;
        return false;
    }
    if (std::fabs(im.csx - 1) > 1e-3f || std::fabs(im.csy - 1) > 1e-3f)
        r.notes.insert(r.notes.begin(), "OBS's canvas was " + std::to_string(options.obsCanvasW) + "×" + std::to_string(options.obsCanvasH) +
                                            ", so everything was scaled to fit Capture's " + std::to_string(into.canvasWidth) + "×" +
                                            std::to_string(into.canvasHeight) + ".");
    result = std::move(r);
    return true;
}

}  // namespace ncap::obs
