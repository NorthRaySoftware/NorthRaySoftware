#include "ncap/music_collection.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>

namespace ncap::music {

using nlohmann::json;

bool Track::needsCredit() const { return licence.rfind("CC BY", 0) == 0; }

namespace {
std::string str(const json& j, const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>().substr(0, 600) : std::string(); }
bool safeName(const std::string& f) {
    if (f.size() < 5 || f.size() > 120 || f.front() == '.' || f.front() == ' ' || f.back() == ' ') return false;
    if (f.compare(f.size() - 4, 4, ".mp3") != 0) return false;
    for (unsigned char c : f)
        if (!(std::isalnum(c) || c == ' ' || c == '.' || c == '-' || c == '_' || c == '(' || c == ')' || c == '\'' || c == ',' || c == '&')) return false;
    return f.find("..") == std::string::npos;
}
bool hex64(const std::string& s) {
    if (s.size() != 64) return false;
    for (char c : s) if (!std::isxdigit((unsigned char)c) || std::isupper((unsigned char)c)) return false;
    return true;
}
}  // namespace

bool parse(const std::string& text, Collection& out, std::string& error) {
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object() || j.value("format", "") != "northray-music" || !j.contains("tracks") || !j["tracks"].is_array()) {
        error = "That isn't NorthRay's music catalogue.";
        return false;
    }
    Collection c;
    c.name = str(j, "name");
    c.version = j.value("version", 0);
    c.base = str(j, "base");
    if (!c.base.empty() && (c.base.rfind("https://", 0) != 0 || c.base.back() != '/' || c.base.size() > 300 ||
                            c.base.find_first_of(" \"'<>\\") != std::string::npos)) {
        error = "The catalogue's address for its tracks isn't a safe one.";
        return false;
    }
    for (const auto& t : j["tracks"]) {
        if (!t.is_object()) continue;
        Track x;
        x.file = str(t, "file");
        x.title = str(t, "title");
        x.artist = str(t, "artist");
        x.mood = str(t, "mood");
        x.licence = str(t, "licence");
        x.licenceUrl = str(t, "licenceUrl");
        x.author = str(t, "author");
        x.source = str(t, "source");
        x.sourceUrl = str(t, "sourceUrl");
        x.credit = str(t, "credit");
        x.size = t.value("size", (std::uint64_t)0);
        x.sha256 = str(t, "sha256");
        x.seconds = t.value("seconds", 0);
        if (!safeName(x.file) || !hex64(x.sha256) || x.size == 0 || x.size > kMaxTrackBytes || x.title.empty()) {
            error = "A track in the catalogue isn't safe to download (" + x.file.substr(0, 60) + ").";
            return false;
        }
        if (x.licence != "CC0" && x.licence != "Public domain" && x.licence != "CC BY 4.0") {
            error = "A track in the catalogue has a licence Capture doesn't take: " + x.licence.substr(0, 40) + ".";
            return false;
        }
        if (x.needsCredit() && x.credit.empty()) {
            error = "A CC BY track in the catalogue has no credit: " + x.file.substr(0, 60) + ".";
            return false;
        }
        for (auto& y : c.tracks)
            if (y.file == x.file) { error = "The catalogue lists " + x.file + " twice."; return false; }
        c.tracks.push_back(std::move(x));
        if (c.tracks.size() > 400) { error = "The catalogue is too long."; return false; }
    }
    if (c.tracks.empty()) { error = "The catalogue has no tracks."; return false; }
    out = std::move(c);
    return true;
}

std::string toJson(const Collection& c) {
    json tracks = json::array();
    for (const auto& t : c.tracks)
        tracks.push_back({{"file", t.file}, {"title", t.title}, {"artist", t.artist}, {"mood", t.mood}, {"licence", t.licence},
                          {"licenceUrl", t.licenceUrl}, {"author", t.author}, {"source", t.source}, {"sourceUrl", t.sourceUrl},
                          {"credit", t.credit}, {"size", t.size}, {"sha256", t.sha256}, {"seconds", t.seconds}});
    return [&] {
        json j{{"format", "northray-music"}, {"version", c.version}, {"name", c.name}, {"tracks", tracks}};
        if (!c.base.empty()) j["base"] = c.base;
        return j.dump(1);
    }();
}

std::string libraryFolder(const Track& t) { return "Music/NorthRay free music" + (t.mood.empty() ? std::string() : "/" + t.mood); }

std::string tracksBase(const Collection& c) { return c.base.empty() ? std::string(kMusicBase) : c.base; }

std::string fileUrl(const Track& t, const std::string& base) {
    static const char* hex = "0123456789ABCDEF";
    std::string out = base;
    for (unsigned char c : t.file) {
        if (std::isalnum(c) || c == '.' || c == '-' || c == '_') out += (char)c;
        else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

std::string creditsText(const Collection& c) {
    std::string out = (c.name.empty() ? std::string("NorthRay free music") : c.name) +
                      "\r\n\r\nMusic used on this stream. Tracks under CC BY 4.0 must be credited wherever they're used: their credit is below "
                      "(and in the track's artist, so a Now playing overlay shows it).\r\n";
    auto section = [&](bool credit) {
        for (const auto& t : c.tracks) {
            if (t.needsCredit() != credit) continue;
            out += "\r\n";
            if (credit) out += t.credit + "\r\n";
            else out += "\"" + t.title + "\" by " + t.author + " (" + t.licence + ")\r\n";
            out += "  From " + t.source + (t.sourceUrl.empty() ? "" : ": " + t.sourceUrl) + "\r\n";
        }
    };
    out += "\r\nCC BY 4.0 (credit required)\r\n--------------------------\r\n";
    section(true);
    out += "\r\n\r\nCC0 and public domain (no credit required; listed with thanks)\r\n--------------------------------------------------------------\r\n";
    section(false);
    return out;
}

std::uint64_t totalBytes(const Collection& c) {
    std::uint64_t n = 0;
    for (const auto& t : c.tracks) n += t.size;
    return n;
}

}  // namespace ncap::music
