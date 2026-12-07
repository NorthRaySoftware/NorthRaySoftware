#include "studio/world_zip.hpp"

#include "studio/document.hpp"
#include "studio/sync.hpp"

#include "internal.hpp"
#include "miniz.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>

namespace studio::worldzip {
namespace {

using json = nlohmann::json;
namespace fs = std::filesystem;

constexpr const char* kManifest = "northray-world.json";
constexpr std::uint64_t kMaxEntry = 1024ull * 1024 * 1024;       // one file
constexpr std::uint64_t kMaxTotal = 16ull * 1024 * 1024 * 1024;  // everything in it
constexpr int kMaxFiles = 400000;

std::FILE* openFile(const std::string& path, const char* mode) {
#ifdef _WIN32
    const fs::path p = detail::u8path(path);
    const std::wstring m(mode, mode + std::strlen(mode));
    return _wfopen(p.c_str(), m.c_str());
#else
    return std::fopen(path.c_str(), mode);
#endif
}

// miniz without its own file code (MINIZ_NO_STDIO) reads and writes through these.
std::uint64_t seekTo(std::FILE* f, std::uint64_t at) {
#ifdef _WIN32
    return _fseeki64(f, (long long)at, SEEK_SET) == 0 ? at : (std::uint64_t)-1;
#else
    return fseeko(f, (off_t)at, SEEK_SET) == 0 ? at : (std::uint64_t)-1;
#endif
}
size_t fileRead(void* opaque, mz_uint64 at, void* buf, size_t n) {
    std::FILE* f = static_cast<std::FILE*>(opaque);
    if (seekTo(f, at) == (std::uint64_t)-1) return 0;
    return std::fread(buf, 1, n, f);
}
size_t fileWrite(void* opaque, mz_uint64 at, const void* buf, size_t n) {
    std::FILE* f = static_cast<std::FILE*>(opaque);
    if (seekTo(f, at) == (std::uint64_t)-1) return 0;
    return std::fwrite(buf, 1, n, f);
}

std::string readDisk(const std::string& path) {
    std::ifstream in(detail::u8path(path), std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string idOf(const json& j, const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : std::string{}; }

// All the entries of a ZIP, read when asked.
struct Reader {
    mz_zip_archive z{};
    std::FILE* f = nullptr;
    bool open = false;
    std::map<std::string, mz_uint> names;
    ~Reader() {
        if (open) mz_zip_reader_end(&z);
        if (f) std::fclose(f);
    }
    bool init(const std::string& path, std::string& error) {
        f = openFile(path, "rb");
        if (!f) { error = "That file couldn't be opened."; return false; }
        mz_zip_zero_struct(&z);
        std::fseek(f, 0, SEEK_END);
#ifdef _WIN32
        const long long size = _ftelli64(f);
#else
        const long long size = ftello(f);
#endif
        z.m_pRead = fileRead;
        z.m_pIO_opaque = f;
        if (size <= 0 || !mz_zip_reader_init(&z, (mz_uint64)size, 0)) { error = "That isn't a readable ZIP file."; return false; }
        open = true;
        const mz_uint n = mz_zip_reader_get_num_files(&z);
        if ((int)n > kMaxFiles) { error = "That ZIP has far too many files to be a world."; return false; }
        std::uint64_t total = 0;
        for (mz_uint i = 0; i < n; ++i) {
            mz_zip_archive_file_stat st;
            if (!mz_zip_reader_file_stat(&z, i, &st) || st.m_is_directory) continue;
            if (st.m_is_encrypted) { error = "That ZIP is encrypted."; return false; }
            if (st.m_uncomp_size > kMaxEntry) { error = std::string(st.m_filename) + " is too large."; return false; }
            total += st.m_uncomp_size;
            if (total > kMaxTotal) { error = "That ZIP unpacks to more than the size limit."; return false; }
            names[st.m_filename] = i;
        }
        return true;
    }
    bool read(const std::string& name, std::string& out) {
        auto it = names.find(name);
        if (it == names.end()) return false;
        size_t size = 0;
        void* p = mz_zip_reader_extract_to_heap(&z, it->second, &size, 0);
        if (!p) return false;
        out.assign(static_cast<const char*>(p), size);
        mz_free(p);
        return true;
    }
};

}  // namespace

bool exportWorld(const Library& lib, const Id& world, const std::string& path, std::string& error, const std::string& appVersion) {
    const World* w = lib.world(world);
    if (!w) { error = "There's no such world."; return false; }
    const auto files = lib.worldFiles(world);
    if (files.empty()) { error = "The world has nothing to write."; return false; }
    const std::string tmp = path + ".part";
    std::FILE* f = openFile(tmp, "wb");
    if (!f) { error = "The file couldn't be created there."; return false; }
    mz_zip_archive z;
    mz_zip_zero_struct(&z);
    z.m_pWrite = fileWrite;
    z.m_pIO_opaque = f;
    if (!mz_zip_writer_init(&z, 0)) { std::fclose(f); error = "The ZIP couldn't be started."; return false; }
    bool ok = true;
    int books = 0, chapters = 0, entries = 0, pictures = 0, fonts = 0;
    auto add = [&](const std::string& name, const std::string& data, int level) {
        if (!ok) return;
        if (!mz_zip_writer_add_mem(&z, name.c_str(), data.data(), data.size(), (mz_uint)level)) { ok = false; error = "The ZIP couldn't be written (is the disk full?)."; }
    };
    for (const auto& [name, file] : files) {
        const bool picture = name.rfind("objects/", 0) == 0;
        if (name.size() > 11 && name.compare(name.size() - 9, 9, "book.json") == 0) ++books;
        else if (name.rfind("entries/", 0) == 0) ++entries;
        else if (name.find("/nodes/") != std::string::npos) ++chapters;
        else if (picture) ++pictures;
        else if (name.rfind("fonts/", 0) == 0) ++fonts;
        if (!file.diskPath.empty()) {
            std::string data = readDisk(file.diskPath);
            add(name, data, picture || name.rfind("fonts/", 0) == 0 ? 1 : 6);   // pictures and fonts are packed already
        } else {
            add(name, file.bytes, 6);
        }
        if (!ok) break;
    }
    json m;
    m["format"] = "northray-world";
    m["formatVersion"] = 1;
    m["app"] = "NorthRay Writing Studio";
    m["appVersion"] = appVersion;
    m["world"] = {{"id", w->id}, {"name", w->name}};
    m["counts"] = {{"books", books}, {"chapters", chapters}, {"entries", entries}, {"pictures", pictures}, {"fonts", fonts}};
    add(kManifest, m.dump(2), 6);
    if (ok && !mz_zip_writer_finalize_archive(&z)) { ok = false; error = "The ZIP couldn't be finished."; }
    mz_zip_writer_end(&z);
    std::fclose(f);
    std::error_code ec;
    if (ok) {
        fs::remove(detail::u8path(path), ec);
        fs::rename(detail::u8path(tmp), detail::u8path(path), ec);
        if (ec) { ok = false; error = "The ZIP couldn't be put in place: " + ec.message(); }
    }
    if (!ok) fs::remove(detail::u8path(tmp), ec);
    return ok;
}

Info inspect(const std::string& path, const Library* lib) {
    Info out;
    Reader r;
    if (!r.init(path, out.error)) return out;
    std::string text;
    if (!r.read("world.json", text)) { out.error = "That ZIP isn't a NorthRay world (it has no world.json)."; return out; }
    const json w = json::parse(text, nullptr, false);
    if (w.is_discarded() || idOf(w, "id").empty()) { out.error = "The world in that ZIP can't be read."; return out; }
    out.worldId = idOf(w, "id");
    out.name = idOf(w, "name");
    for (const auto& [name, i] : r.names) {
        (void)i;
        if (!sync::validPath(name)) continue;
        if (name.size() > 9 && name.compare(name.size() - 9, 9, "book.json") == 0) ++out.books;
        else if (name.rfind("entries/", 0) == 0) ++out.entries;
        else if (name.find("/nodes/") != std::string::npos) ++out.chapters;
        else if (name.rfind("objects/", 0) == 0) ++out.pictures;
        else if (name.rfind("fonts/", 0) == 0) ++out.fonts;
    }
    if (r.read(kManifest, text)) {
        const json m = json::parse(text, nullptr, false);
        if (m.is_object()) out.exportedBy = idOf(m, "appVersion");
    }
    if (lib) out.existsHere = lib->world(out.worldId) != nullptr;
    out.ok = true;
    return out;
}

Id importWorld(Library& lib, const std::string& path, bool asCopy, std::string& error) {
    Reader r;
    if (!r.init(path, error)) return {};
    std::string text;
    if (!r.read("world.json", text)) { error = "That ZIP isn't a NorthRay world (it has no world.json)."; return {}; }
    json w = json::parse(text, nullptr, false);
    if (w.is_discarded() || idOf(w, "id").empty()) { error = "The world in that ZIP can't be read."; return {}; }
    Id world = idOf(w, "id");

    // What comes in: every valid path. Files that aren't database rows (pictures, fonts) go in first, in batches.
    std::vector<std::string> pictureNames, rowNames;
    for (const auto& [name, i] : r.names) {
        (void)i;
        if (!sync::validPath(name)) continue;
        (name.rfind("objects/", 0) == 0 || name.rfind("fonts/", 0) == 0 ? pictureNames : rowNames).push_back(name);
    }
    // Rows are read whole; a copy's ids are swapped for new ones everywhere they appear, in names and in text.
    std::map<std::string, std::string> rows;
    for (const std::string& n : rowNames) {
        std::string b;
        if (!r.read(n, b)) { error = "Couldn't unpack " + n + "."; return {}; }
        rows[n] = std::move(b);
    }
    std::map<std::string, std::string> swap;   // old id -> new id
    if (asCopy) {
        auto note = [&](const std::string& id) { if (!id.empty() && !swap.count(id)) swap[id] = newId(); };
        for (const auto& [n, b] : rows) {
            const json j = json::parse(b, nullptr, false);
            if (!j.is_object()) continue;
            const bool owner = n == "world.json" || n.rfind("series/", 0) == 0 || n.rfind("entries/", 0) == 0 ||
                               (n.rfind("books/", 0) == 0 && (n.find("/book.json") != std::string::npos || n.find("/nodes/") != std::string::npos ||
                                                              n.find("/editions/") != std::string::npos || n.find("/snapshots/") != std::string::npos ||
                                                              n.find("/comments/") != std::string::npos));
            if (owner) note(idOf(j, "id"));
        }
        auto replaceAll = [&](std::string& s) {
            for (const auto& [from, to] : swap) {
                size_t at = 0;
                while ((at = s.find(from, at)) != std::string::npos) { s.replace(at, from.size(), to); at += to.size(); }
            }
        };
        std::map<std::string, std::string> moved;
        for (auto& [n, b] : rows) {
            std::string name = n, body = b;
            replaceAll(name);
            replaceAll(body);
            moved[name] = std::move(body);
        }
        rows = std::move(moved);
        world = swap[world];
        // The name says it's a copy when the original is here.
        if (lib.world(idOf(w, "id"))) {
            json nw = json::parse(rows["world.json"], nullptr, false);
            if (nw.is_object()) { nw["name"] = idOf(nw, "name") + " (copy)"; rows["world.json"] = nw.dump(); }
        }
    }

    // Pictures and fonts, a batch at a time so a big world doesn't sit in memory whole.
    {
        std::map<std::string, std::optional<std::string>> batch;
        std::uint64_t held = 0;
        auto flush = [&]() {
            if (batch.empty()) return true;
            const bool ok = lib.applyWorldFiles(world, batch, {}, error);
            batch.clear();
            held = 0;
            return ok;
        };
        // The world row has to be there before fonts (which sit under its folder) go in.
        std::map<std::string, std::optional<std::string>> first;
        first["world.json"] = rows["world.json"];
        if (!lib.applyWorldFiles(world, first, {}, error)) return {};
        for (const std::string& n : pictureNames) {
            std::string b;
            if (!r.read(n, b)) { error = "Couldn't unpack " + n + "."; return {}; }
            held += b.size();
            batch[n] = std::move(b);
            if (held > (96u << 20) && !flush()) return {};
        }
        if (!flush()) return {};
    }

    // The rows. In an update, a chapter whose text changes keeps its old text as a saved version.
    std::map<std::string, std::optional<std::string>> changes;
    std::vector<std::pair<Id, std::string>> keep;
    for (auto& [n, b] : rows) {
        changes[n] = b;
        if (!asCopy && n.find("/nodes/") != std::string::npos) {
            const json j = json::parse(b, nullptr, false);
            const std::string id = idOf(j, "id");
            if (!id.empty() && lib.node(id)) {
                const std::string old = lib.nodeContent(id);
                if (!old.empty() && old != idOf(j, "content")) keep.push_back({id, old});
            }
        }
    }
    if (!lib.applyWorldFiles(world, changes, keep, error)) return {};
    return world;
}

}  // namespace studio::worldzip
