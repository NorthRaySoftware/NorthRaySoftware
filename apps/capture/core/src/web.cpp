#include "ncap/web.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>

namespace ncap::web {

using nlohmann::json;

const char* const kDefaultCss = "html, body { background-color: rgba(0, 0, 0, 0) !important; margin: 0; overflow: hidden; }\n"
                                "::-webkit-scrollbar { display: none; }";

const char* soundKey(Sound s) {
    switch (s) {
        case Sound::Muted: return "muted";
        case Sound::Mixer: return "mixer";
        default: return "speakers";
    }
}

Sound soundFromKey(const std::string& k) {
    if (k == "muted") return Sound::Muted;
    if (k == "mixer") return Sound::Mixer;
    return Sound::Speakers;
}

const char* soundLabel(Sound s) {
    switch (s) {
        case Sound::Muted: return "Muted";
        case Sound::Mixer: return "Its own channel in the mixer";
        default: return "Plays on your speakers";
    }
}

Page parse(const std::string& text) {
    Page p;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return p;
    if (j.contains("url") && j["url"].is_string()) p.url = j["url"].get<std::string>();
    if (j.contains("width") && j["width"].is_number_integer()) p.width = std::clamp(j["width"].get<int>(), kMinSide, kMaxSide);
    if (j.contains("height") && j["height"].is_number_integer()) p.height = std::clamp(j["height"].get<int>(), kMinSide, kMaxSide);
    if (j.contains("fps") && j["fps"].is_number_integer()) p.fps = std::clamp(j["fps"].get<int>(), 10, 60);
    if (j.contains("css") && j["css"].is_string()) p.css = j["css"].get<std::string>();
    if (j.contains("sound") && j["sound"].is_string()) p.sound = soundFromKey(j["sound"].get<std::string>());
    if (j.contains("reloadWhenShown") && j["reloadWhenShown"].is_boolean()) p.reloadWhenShown = j["reloadWhenShown"].get<bool>();
    if (j.contains("pauseWhenHidden") && j["pauseWhenHidden"].is_boolean()) p.pauseWhenHidden = j["pauseWhenHidden"].get<bool>();
    if (j.contains("zoom") && j["zoom"].is_number()) p.zoom = std::clamp(j["zoom"].get<double>(), 0.25, 4.0);
    return p;
}

std::string toJson(const Page& p) {
    return json{{"url", p.url},
                {"width", p.width},
                {"height", p.height},
                {"fps", p.fps},
                {"css", p.css},
                {"sound", soundKey(p.sound)},
                {"reloadWhenShown", p.reloadWhenShown},
                {"pauseWhenHidden", p.pauseWhenHidden},
                {"zoom", p.zoom}}
        .dump();
}

namespace {

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n\"");
    if (a == std::string::npos) return {};
    const auto b = s.find_last_not_of(" \t\r\n\"");
    return s.substr(a, b - a + 1);
}

bool startsWith(const std::string& s, const char* p) { return lower(s.substr(0, std::char_traits<char>::length(p))) == p; }

// A Windows path: "C:\..." or "C:/...", or a share "\\server\...".
bool windowsPath(const std::string& s) {
    if (s.size() >= 3 && std::isalpha((unsigned char)s[0]) && s[1] == ':' && (s[2] == '\\' || s[2] == '/')) return true;
    return s.size() > 2 && s[0] == '\\' && s[1] == '\\';
}

// Spaces in a path are written %20; other characters a URL can't hold raw likewise.
std::string pathToUrl(const std::string& path) {
    std::string out = "file:///";
    std::string p = path;
    if (p.size() > 2 && p[0] == '\\' && p[1] == '\\') {
        out = "file://";
        p = p.substr(2);
    }
    for (char c : p) {
        if (c == '\\') out += '/';
        else if (c == ' ') out += "%20";
        else if (c == '#') out += "%23";
        else if (c == '%') out += "%25";
        else out += c;
    }
    return out;
}

// The host of an http(s) address ("" for anything else), lower case, without a port or "www.".
std::string hostOf(const std::string& url) {
    const auto scheme = url.find("://");
    if (scheme == std::string::npos) return {};
    std::string rest = url.substr(scheme + 3);
    const auto end = rest.find_first_of("/?#");
    if (end != std::string::npos) rest = rest.substr(0, end);
    if (const auto at = rest.rfind('@'); at != std::string::npos) rest = rest.substr(at + 1);
    if (!rest.empty() && rest[0] == '[') {   // [::1]:8080
        const auto close = rest.find(']');
        rest = close == std::string::npos ? rest : rest.substr(0, close + 1);
    } else if (const auto colon = rest.find(':'); colon != std::string::npos) {
        rest = rest.substr(0, colon);
    }
    rest = lower(rest);
    if (rest.rfind("www.", 0) == 0) rest = rest.substr(4);
    return rest;
}

bool hostLooksValid(const std::string& host) {
    if (host.empty() || host.size() > 253) return false;
    if (host[0] == '[') return host.back() == ']';
    for (char c : host)
        if (!(std::isalnum((unsigned char)c) || c == '-' || c == '.' || c == '_')) return false;
    return host.front() != '.' && host.back() != '.';
}

}  // namespace

std::string normaliseUrl(const std::string& typed) {
    const std::string s = trim(typed);
    if (s.empty() || s.size() > 8192) return {};
    if (windowsPath(s)) return pathToUrl(s);
    if (startsWith(s, "file:///")) return s.find_first_of(" \t\r\n") == std::string::npos ? s : std::string();
    for (char c : s)
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || (unsigned char)c < 0x20) return {};
    std::string url = s;
    if (startsWith(s, "https://") || startsWith(s, "http://")) {
        // kept as typed, scheme in lower case
        const auto colon = url.find(':');
        url = lower(url.substr(0, colon)) + url.substr(colon);
    } else {
        // Any other scheme (javascript:, data:, ftp:, about:, ms-settings:...) is refused. "localhost:8080" and
        // "example.com:8443/x" are hosts with a port, not schemes.
        const auto colon = s.find(':');
        const auto slash = s.find('/');
        if (colon != std::string::npos && (slash == std::string::npos || colon < slash)) {
            const std::string after = s.substr(colon + 1);
            const bool port = !after.empty() && std::isdigit((unsigned char)after[0]);
            if (!port) return {};
        }
        // A bare local server ("localhost:8080") is plain http, as browsers do; anything else https.
        const std::string host = lower(s.substr(0, s.find_first_of(":/?#")));
        const bool local = host == "localhost" || host == "127.0.0.1";
        url = (local ? "http://" : "https://") + s;
    }
    const std::string host = hostOf(url);
    if (!hostLooksValid(host)) return {};
    // A host without a dot is only accepted for localhost (a typed word is a search, not a page).
    if (host.find('.') == std::string::npos && host != "localhost" && host[0] != '[') return {};
    return url;
}

bool isLocalFile(const std::string& url) { return startsWith(url, "file://"); }

std::string nameFor(const std::string& url) {
    if (isLocalFile(url)) {
        std::string path = url;
        const auto cut = path.find_first_of("?#");
        if (cut != std::string::npos) path = path.substr(0, cut);
        const auto slash = path.find_last_of('/');
        std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
        // %20 back to spaces for the name shown
        std::string out;
        for (size_t i = 0; i < name.size(); ++i) {
            if (name[i] == '%' && i + 2 < name.size() && std::isxdigit((unsigned char)name[i + 1]) && std::isxdigit((unsigned char)name[i + 2])) {
                out += (char)std::stoi(name.substr(i + 1, 2), nullptr, 16);
                i += 2;
            } else {
                out += name[i];
            }
        }
        return out.empty() ? "Web page" : out;
    }
    const std::string host = hostOf(url);
    return host.empty() ? "Web page" : host;
}

std::string profileKey(const std::string& url) {
    if (isLocalFile(url)) return "files";
    // FNV-1a, 64 bits: a folder name, not a secret.
    std::uint64_t h = 1469598103934665603ull;
    for (char c : hostOf(url)) {
        h ^= (unsigned char)c;
        h *= 1099511628211ull;
    }
    char buf[17];
    std::snprintf(buf, sizeof buf, "%016llx", (unsigned long long)h);
    return buf;
}

std::string cssScript(const std::string& css) {
    // json::dump gives a correctly escaped JavaScript string (quotes, backslashes, line breaks, </script>
    // can't occur in an executed script, and U+2028/2029 are escaped by ensure_ascii).
    const std::string quoted = json(css).dump(-1, ' ', true);
    return "(function(){var s=document.createElement('style');s.id='northray-capture-css';s.textContent=" + quoted +
           ";var o=document.getElementById('northray-capture-css');if(o)o.remove();(document.head||document.documentElement).appendChild(s);})();";
}

std::string describe(const Page& p) {
    std::string s = std::to_string(p.width) + " \u00D7 " + std::to_string(p.height) + " \u00B7 " + std::to_string(p.fps) + " fps \u00B7 ";
    switch (p.sound) {
        case Sound::Muted: s += "muted"; break;
        case Sound::Mixer: s += "sound in the mixer"; break;
        default: s += "sound on the speakers"; break;
    }
    return s;
}

bool parseSize(const std::string& text, int& w, int& h) {
    std::string t;
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = (unsigned char)text[i];
        if (c == 0xC3 && i + 1 < text.size() && (unsigned char)text[i + 1] == 0x97) {   // ×
            t += 'x';
            ++i;
        } else if (c != ' ') {
            t += (char)std::tolower(c);
        }
    }
    const auto x = t.find('x');
    if (x == std::string::npos || x == 0 || x + 1 >= t.size()) return false;
    for (size_t i = 0; i < t.size(); ++i)
        if (i != x && !std::isdigit((unsigned char)t[i])) return false;
    if (x > 5 || t.size() - x - 1 > 5) return false;
    const int a = std::stoi(t.substr(0, x)), b = std::stoi(t.substr(x + 1));
    if (a < kMinSide || b < kMinSide || a > kMaxSide || b > kMaxSide) return false;
    w = a;
    h = b;
    return true;
}

bool requestFromArgs(const std::vector<std::string>& args, Request& out) {
    bool found = false;
    Request r;
    std::string name;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--add-web" && i + 1 < args.size()) {
            found = true;
            r.url = normaliseUrl(args[++i]);
        } else if (args[i] == "--name" && i + 1 < args.size()) {
            name = args[++i];
        } else if (args[i] == "--size" && i + 1 < args.size()) {
            parseSize(args[++i], r.width, r.height);
        }
    }
    if (!found) return false;
    name = trim(name);
    if (name.size() > 80) name = name.substr(0, 80);
    r.name = !name.empty() ? name : r.url.empty() ? std::string() : nameFor(r.url);
    out = r;
    return true;
}

std::string requestToJson(const Request& r) {
    return json{{"addWeb", r.url}, {"name", r.name}, {"width", r.width}, {"height", r.height}}.dump();
}

bool requestFromJson(const std::string& text, Request& out) {
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("addWeb") || !j["addWeb"].is_string()) return false;
    Request r;
    r.url = normaliseUrl(j["addWeb"].get<std::string>());
    if (j.contains("name") && j["name"].is_string()) r.name = trim(j["name"].get<std::string>());
    if (r.name.size() > 80) r.name = r.name.substr(0, 80);
    if (r.name.empty() && !r.url.empty()) r.name = nameFor(r.url);
    if (j.contains("width") && j["width"].is_number_integer()) r.width = std::clamp(j["width"].get<int>(), kMinSide, kMaxSide);
    if (j.contains("height") && j["height"].is_number_integer()) r.height = std::clamp(j["height"].get<int>(), kMinSide, kMaxSide);
    out = r;
    return true;
}

}  // namespace ncap::web
