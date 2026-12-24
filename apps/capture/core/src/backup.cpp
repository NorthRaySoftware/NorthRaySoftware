#include "ncap/backup.hpp"

#include <nlohmann/json.hpp>
#include "miniz.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace ncap::backup {

namespace {

constexpr int kVersion = 1;
constexpr const char* kApp = "NorthRay Capture";
constexpr int kMostDepth = 8;                                    // folders inside folders, at most
constexpr std::uint64_t kMostFiles = 200000;

std::string u8(const fs::path& p) {
    const auto s = p.generic_u8string();
    return std::string(s.begin(), s.end());
}

fs::path fromU8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool plainName(const std::string& n) {
    if (n.empty() || n == "." || n == ".." || n.size() > 240) return false;
    if (n[0] == '.' || n.back() == ' ' || n.back() == '.') return false;
    for (char c : n)
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' ||
            (unsigned char)c < 32)
            return false;
    return true;
}

// Programs and scripts are never carried in a backup or unpacked from one.
bool isProgram(const std::string& name) {
    const auto dot = name.find_last_of('.');
    if (dot == std::string::npos) return false;
    const std::string ext = lower(name.substr(dot + 1));
    static const char* kinds[] = {"exe", "dll", "com", "bat", "cmd", "ps1", "psm1", "scr", "msi", "msp", "vbs", "vbe",
                                  "jse", "wsf", "wsh", "hta", "cpl", "sys", "lnk", "url", "reg", "pif"};
    for (const char* k : kinds)
        if (ext == k) return true;
    return false;
}

// Capture's own folders that a backup leaves out.
bool skippedCaptureFolder(const std::string& first) {
    const std::string l = lower(first);
    return l == "logs" || l == "plugins" || l == "restore" || l == "backup-work" || l.rfind("before restore", 0) == 0;
}

bool skippedFile(const std::string& name) {
    const std::string l = lower(name);
    auto ends = [&](const char* e) { const std::string s = e; return l.size() >= s.size() && l.compare(l.size() - s.size(), s.size(), s) == 0; };
    return isProgram(name) || ends(".part") || ends(".new") || ends(".tmp") || ends(".lock");
}

std::vector<std::string> segments(const std::string& name) {
    std::vector<std::string> out;
    size_t at = 0;
    while (true) {
        const size_t slash = name.find('/', at);
        out.push_back(name.substr(at, slash == std::string::npos ? std::string::npos : slash - at));
        if (slash == std::string::npos) break;
        at = slash + 1;
    }
    return out;
}

// Every file under `dir` (as names under `prefix`), leaving out what `skip` refuses at the top level.
void walk(const fs::path& dir, const std::string& prefix, std::vector<Entry>& out, bool topLevelSkips) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return;
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (out.size() >= kMostFiles) return;
        const fs::path rel = it->path().lexically_relative(dir);
        const std::string relName = u8(rel);
        const auto parts = segments(relName);
        if (topLevelSkips && !parts.empty() && skippedCaptureFolder(parts[0]) && (parts.size() > 1 || it->is_directory(ec))) {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (it->is_symlink(ec)) { if (it->is_directory(ec)) it.disable_recursion_pending(); continue; }
        if (it->is_directory(ec)) {
            if ((int)parts.size() >= kMostDepth) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        const std::string name = prefix + relName;
        if (skippedFile(parts.back()) || !allowedEntry(name)) continue;
        out.push_back({name, it->path(), (std::uint64_t)it->file_size(ec)});
    }
}

// Streams for miniz.
size_t writeToStream(void* opaque, mz_uint64, const void* buf, size_t n) {
    auto* out = static_cast<std::ofstream*>(opaque);
    out->write(static_cast<const char*>(buf), (std::streamsize)n);
    return out->good() ? n : 0;
}

size_t readFromStream(void* opaque, mz_uint64 ofs, void* buf, size_t n) {
    auto* in = static_cast<std::ifstream*>(opaque);
    in->clear();
    in->seekg((std::streamoff)ofs);
    in->read(static_cast<char*>(buf), (std::streamsize)n);
    return (size_t)in->gcount();
}

bool writeText(const fs::path& p, const std::string& text) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p.c_str(), std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    return !out.fail();
}

bool readText(const fs::path& p, std::string& out, std::uint64_t most) {
    std::ifstream in(p.c_str(), std::ios::binary);
    if (!in) return false;
    in.seekg(0, std::ios::end);
    const auto n = in.tellg();
    if (n < 0 || (std::uint64_t)n > most) return false;
    out.resize((size_t)n);
    in.seekg(0);
    if (n > 0) in.read(out.data(), n);
    return (bool)in;
}

// The places a backup's top-level parts go: name inside the zip -> path on this PC.
struct Unit { std::string name; fs::path target; };

std::vector<Unit> unitsIn(const fs::path& staging, const Places& places) {
    std::vector<Unit> units;
    std::error_code ec;
    if (fs::is_directory(staging / "Capture", ec))
        for (const auto& e : fs::directory_iterator(staging / "Capture", ec))
            units.push_back({"Capture/" + u8(e.path().filename()), places.capture / e.path().filename()});
    if (fs::exists(staging / "Shared" / "brand.json", ec)) units.push_back({"Shared/brand.json", places.northray / "brand.json"});
    if (fs::exists(staging / "Shared" / "profile.json", ec)) units.push_back({"Shared/profile.json", places.northray / "profile.json"});
    if (fs::is_directory(staging / "Shared" / "Brand", ec)) units.push_back({"Shared/Brand", places.northray / "Brand"});
    if (fs::is_directory(staging / "Library", ec)) units.push_back({"Library", places.northray / "Library"});
    return units;
}

}  // namespace

bool allowedEntry(const std::string& name) {
    if (name.empty() || name.size() > 1024 || name.find('\\') != std::string::npos) return false;
    const auto parts = segments(name);
    if ((int)parts.size() > kMostDepth + 1) return false;
    for (const std::string& p : parts)
        if (!plainName(p)) return false;
    if (isProgram(parts.back())) return false;
    if (name == "manifest.json") return true;
    if (parts[0] == "Capture") return parts.size() >= 2 && !(parts.size() > 2 && skippedCaptureFolder(parts[1])) &&
                                       !(parts.size() == 2 && lower(parts[1]) == "restore");
    if (parts[0] == "Shared")
        return (parts.size() == 2 && (parts[1] == "brand.json" || parts[1] == "profile.json")) || (parts.size() >= 3 && parts[1] == "Brand");
    if (parts[0] == "Library") return parts.size() >= 2;
    return false;
}

std::vector<Entry> collect(const Places& places, bool library) {
    std::vector<Entry> out;
    walk(places.capture, "Capture/", out, true);
    std::error_code ec;
    for (const char* f : {"brand.json", "profile.json"}) {
        const fs::path p = places.northray / f;
        if (fs::is_regular_file(p, ec)) out.push_back({std::string("Shared/") + f, p, (std::uint64_t)fs::file_size(p, ec)});
    }
    walk(places.northray / "Brand", "Shared/Brand/", out, false);
    if (library) walk(places.northray / "Library", "Library/", out, false);
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    return out;
}

std::uint64_t librarySize(const Places& places) {
    std::vector<Entry> e;
    walk(places.northray / "Library", "Library/", e, false);
    std::uint64_t n = 0;
    for (const Entry& x : e) n += x.bytes;
    return n;
}

bool make(const Places& places, const fs::path& out, const Options& options, std::string& error, Manifest* madeOut) {
    const std::vector<Entry> items = collect(places, options.library);
    Manifest m;
    m.version = kVersion;
    m.app = kApp;
    m.kind = "backup";
    m.appVersion = options.appVersion;
    m.made = options.made;
    m.fromFolder = places.northray.string();
    {
        const auto s = places.northray.u8string();
        m.fromFolder.assign(s.begin(), s.end());
    }
    m.files = (int)items.size();
    for (const Entry& e : items) {
        m.bytes += e.bytes;
        if (e.name.rfind("Library/", 0) == 0) m.library = true;
    }
    const nlohmann::json j = {{"version", m.version}, {"app", m.app},       {"kind", m.kind},   {"appVersion", m.appVersion},
                              {"made", m.made},       {"from", m.fromFolder}, {"library", m.library}, {"files", m.files},
                              {"bytes", m.bytes}};
    const std::string manifest = j.dump(1);

    std::error_code ec;
    const fs::path tmp = fs::path(out.native() + fs::path(".part").native());
    std::ofstream file(tmp.c_str(), std::ios::binary | std::ios::trunc);
    if (!file) { error = "The file couldn't be saved there."; return false; }
    mz_zip_archive z{};
    z.m_pWrite = writeToStream;
    z.m_pIO_opaque = &file;
    if (!mz_zip_writer_init_v2(&z, 0, 0)) { error = "The backup couldn't be started."; file.close(); fs::remove(tmp, ec); return false; }
    bool ok = mz_zip_writer_add_mem(&z, "manifest.json", manifest.data(), manifest.size(), MZ_BEST_COMPRESSION);
    for (const Entry& it : items) {
        if (!ok) break;
        std::ifstream in(it.file.c_str(), std::ios::binary);
        if (!in) { error = it.name.substr(it.name.find('/') + 1) + " couldn't be read."; ok = false; break; }
        // Pictures, video and sound are compressed already; settings and scenes shrink a lot.
        const std::string l = lower(it.name);
        const bool text = l.size() > 5 && (l.compare(l.size() - 5, 5, ".json") == 0 || l.compare(l.size() - 4, 4, ".txt") == 0);
        if (!mz_zip_writer_add_read_buf_callback(&z, it.name.c_str(), readFromStream, &in, it.bytes, nullptr, nullptr, 0,
                                                 text ? MZ_DEFAULT_COMPRESSION : MZ_NO_COMPRESSION, nullptr, 0, nullptr, 0)) {
            error = it.name.substr(it.name.find('/') + 1) + " couldn't be added (it may have changed while it was copied).";
            ok = false;
        }
    }
    if (ok) ok = mz_zip_writer_finalize_archive(&z);
    mz_zip_writer_end(&z);
    file.close();
    if (ok && file.fail()) ok = false;
    if (!ok) {
        if (error.empty()) error = "The file couldn't be saved there (there may not be enough space).";
        fs::remove(tmp, ec);
        return false;
    }
    fs::rename(tmp, out, ec);
    if (ec) { fs::remove(out, ec); fs::rename(tmp, out, ec); }
    if (ec) { error = "The file couldn't be saved there."; fs::remove(tmp, ec); return false; }
    if (madeOut) *madeOut = m;
    return true;
}

int relocatePaths(std::string& text, const std::string& from, const std::string& to) {
    if (from.empty() || from == to) return 0;
    auto escape = [](const std::string& s) {
        std::string e;
        for (char c : s) {
            if (c == '\\') e += "\\\\";
            else if (c == '"') e += "\\\"";
            else e += c;
        }
        return e;
    };
    auto trimSlash = [](std::string s) { while (!s.empty() && (s.back() == '\\' || s.back() == '/')) s.pop_back(); return s; };
    const std::string f = escape(trimSlash(from)), t = escape(trimSlash(to));
    const std::string lf = lower(f);
    std::string lt = lower(text);
    int n = 0;
    size_t at = 0;
    while ((at = lt.find(lf, at)) != std::string::npos) {
        // Only the whole folder: what follows must end the name or go on into it.
        const size_t after = at + lf.size();
        const bool whole = after >= text.size() || text[after] == '\\' || text[after] == '/' || text[after] == '"';
        if (!whole) { at = after; continue; }
        text.replace(at, f.size(), t);
        lt.replace(at, lf.size(), lower(t));
        at += t.size();
        ++n;
    }
    return n;
}

bool unpack(const fs::path& zipFile, const Places& places, Manifest& m, std::string& error) {
    std::ifstream in(zipFile.c_str(), std::ios::binary);
    if (!in) { error = "The file couldn't be read."; return false; }
    in.seekg(0, std::ios::end);
    const auto size = (std::uint64_t)in.tellg();
    mz_zip_archive z{};
    z.m_pRead = readFromStream;
    z.m_pIO_opaque = &in;
    if (!mz_zip_reader_init(&z, size, 0)) { error = "That isn't a NorthRay Capture backup (it isn't a zip file)."; return false; }
    const fs::path staging = places.capture / "Restore";
    std::error_code ec;
    bool ok = false;
    do {
        size_t n = 0;
        const int mi = mz_zip_reader_locate_file(&z, "manifest.json", nullptr, 0);
        void* p = mi >= 0 ? mz_zip_reader_extract_to_heap(&z, (mz_uint)mi, &n, 0) : nullptr;
        if (!p) { error = "That isn't a NorthRay Capture backup."; break; }
        const nlohmann::json j = nlohmann::json::parse(std::string(static_cast<char*>(p), n), nullptr, false);
        mz_free(p);
        if (j.is_discarded() || !j.is_object() || j.value("app", "") != kApp || j.value("kind", "") != "backup") {
            error = "That isn't a NorthRay Capture backup.";
            break;
        }
        m.version = j.value("version", 0);
        m.app = kApp;
        m.kind = "backup";
        m.appVersion = j.value("appVersion", "");
        m.made = j.value("made", "");
        m.fromFolder = j.value("from", "");
        m.library = j.value("library", false);
        m.files = j.value("files", 0);
        m.bytes = j.value("bytes", (std::uint64_t)0);
        if (m.version < 1 || m.version > kVersion) { error = "That backup was made by a newer NorthRay Capture. Update this one first."; break; }

        fs::remove_all(staging, ec);
        fs::create_directories(staging, ec);
        bool all = true;
        const mz_uint count = mz_zip_reader_get_num_files(&z);
        for (mz_uint i = 0; i < count && all; ++i) {
            mz_zip_archive_file_stat st{};
            if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_is_directory) continue;
            const std::string name = st.m_filename;
            if (name == "manifest.json" || !allowedEntry(name)) continue;   // anything else isn't ours: left out
            const fs::path target = staging / fromU8(name);
            fs::create_directories(target.parent_path(), ec);
            std::ofstream out(target.c_str(), std::ios::binary | std::ios::trunc);
            if (!out || !mz_zip_reader_extract_to_callback(&z, i, writeToStream, &out, 0)) {
                all = false;
                error = "That backup is damaged, or there isn't enough space to unpack it (" + name + ").";
            }
        }
        if (!all) break;
        // Settings and scenes must be readable JSON; and file paths into the old PC's NorthRay folder become this one's.
        std::string here;
        {
            const auto s = places.northray.u8string();
            here.assign(s.begin(), s.end());
        }
        std::vector<Entry> jsons;
        walk(staging / "Capture", "Capture/", jsons, true);
        for (const Entry& e : jsons) {
            const std::string l = lower(e.name);
            if (l.size() < 5 || l.compare(l.size() - 5, 5, ".json") != 0) continue;
            std::string text;
            if (!readText(e.file, text, 256ull * 1024 * 1024)) continue;
            const nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
            if (parsed.is_discarded()) {
                all = false;
                error = "That backup's " + e.name.substr(8) + " is damaged, so it can't be used.";
                break;
            }
            if (relocatePaths(text, m.fromFolder, here) > 0 && !writeText(e.file, text)) {
                all = false;
                error = "The backup couldn't be unpacked (there may not be enough space).";
                break;
            }
        }
        if (!all) break;
        ok = writeText(staging / "ready", j.dump());
        if (!ok) error = "The backup couldn't be unpacked.";
    } while (false);
    mz_zip_reader_end(&z);
    if (!ok) fs::remove_all(staging, ec);
    return ok;
}

bool pending(const Places& places) {
    std::error_code ec;
    return fs::exists(places.capture / "Restore" / "ready", ec);
}

void cancelPending(const Places& places) {
    std::error_code ec;
    fs::remove_all(places.capture / "Restore", ec);
}

bool applyPending(const Places& places, std::string& error, fs::path* keptIn, const std::string& stampIn) {
    if (!pending(places)) return true;
    std::error_code ec;
    const fs::path staging = places.capture / "Restore";
    const std::string stamp = stampIn.empty() ? "earlier" : stampIn;
    fs::path keep = places.capture / ("Before restore " + stamp);
    for (int k = 2; fs::exists(keep, ec) && k < 100; ++k) keep = places.capture / ("Before restore " + stamp + " (" + std::to_string(k) + ")");

    struct Move { fs::path from, to; };
    std::vector<Move> done;
    auto move = [&](const fs::path& from, const fs::path& to) {
        std::error_code e;
        fs::create_directories(to.parent_path(), e);
        fs::rename(from, to, e);
        if (e) return false;
        done.push_back({from, to});
        return true;
    };
    bool ok = true;
    for (const Unit& u : unitsIn(staging, places)) {
        if (u.name == "Capture/ready") continue;
        // The current one steps aside (kept under the same name inside "Before restore")...
        if (fs::exists(u.target, ec) && !move(u.target, keep / fromU8(u.name))) { ok = false; break; }
        // ...and the backup's takes its place.
        if (!move(staging / fromU8(u.name), u.target)) { ok = false; break; }
    }
    if (!ok) {
        for (auto it = done.rbegin(); it != done.rend(); ++it) {
            std::error_code e2;
            fs::rename(it->to, it->from, e2);
        }
        error = "The restore couldn't be finished, so nothing was changed. Close anything using Capture's files and try again.";
        return false;
    }
    fs::remove_all(staging, ec);
    if (keptIn) *keptIn = fs::exists(keep, ec) ? keep : fs::path();
    return true;
}

}  // namespace ncap::backup
