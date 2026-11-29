// NorthRay Capture's window: the free music collection (0.25). The catalogue comes from the NorthRay site; the tracks
// are downloaded on a worker thread into the NorthRay media library (Music/NorthRay free music/<mood>), each checked
// against its size and SHA-256, with a credits file beside them. Then a Music source plays them, shuffled, ducking
// under the microphone like any music folder. CC BY tracks carry their credit in their artist, so Now playing shows it.
#include "capture_window.hpp"

#include "log.hpp"

#include "cj/medialib.hpp"
#include "ncap/music_collection.hpp"
#include "ncap/oauth.hpp"

#include "cjui/dialog.hpp"
#include "cjui/http.hpp"

#include <nlohmann/json.hpp>

#include <shlobj.h>

#include <filesystem>
#include <fstream>
#include <thread>

namespace ncap {

using cjui::narrow;
using cjui::widen;
using nlohmann::json;
namespace ml = cj::medialib;
namespace fs = std::filesystem;

namespace {
constexpr UINT WM_APP_MUSIC = WM_APP + 61;   // wParam 1: the catalogue came (or not); 2: a track done; 3: all done

std::wstring libraryFiles() {
    PWSTR p = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) out = std::wstring(p) + L"\\NorthRay\\Library\\files";
    CoTaskMemFree(p);
    return out;
}
std::string hexOf(const std::array<std::uint8_t, 32>& h) {
    static const char* d = "0123456789abcdef";
    std::string s;
    for (auto b : h) { s += d[b >> 4]; s += d[b & 15]; }
    return s;
}
bool fileMatches(const std::wstring& path, const music::Track& t) {
    std::error_code ec;
    if (fs::file_size(fs::path(path), ec) != t.size || ec) return false;
    std::ifstream f(fs::path(path), std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return hexOf(oauth::sha256(bytes.data(), bytes.size())) == t.sha256;
}
}  // namespace

// What a download shares between the worker and the window.
struct MusicJob {
    std::atomic<bool> cancel{false};
    std::atomic<int> done{0}, failed{0};
    std::mutex m;
    music::Collection collection;
    std::string error;
    std::vector<std::string> stored;   // each track's file name in the library (decided on the window's thread)
    std::vector<bool> ok;              // each track downloaded and checked
};

void CaptureWindow::freeMusic() {
    if (musicJob_) {
        flash(L"The free music is still downloading: " + std::to_wstring(musicJob_->done.load()) + L" of " +
                  std::to_wstring(musicJob_->collection.tracks.size()) + L" so far.",
              5);
        return;
    }
    // The list is fetched each time (it's small), so tracks added to the collection later come too.
    auto job = std::make_shared<MusicJob>();
    musicJob_ = job;
    const HWND w = hwnd();
    flash(L"Getting the list of free music…", 4);
    std::thread([job, w] {
        const cjui::HttpResult r = cjui::httpGet(std::string(music::kMusicBase) + music::kCatalogueFile, 20000, 2 * 1024 * 1024);
        std::lock_guard<std::mutex> l(job->m);
        if (!r.ok()) job->error = "The list couldn't be fetched (" + (r.status ? "HTTP " + std::to_string(r.status) : narrow(r.error)) + ").";
        else if (!music::parse(r.body, job->collection, job->error) && job->error.empty()) job->error = "The list couldn't be read.";
        PostMessageW(w, WM_APP_MUSIC, 1, 0);
    }).detach();
}

// The catalogue came: ask, then download what isn't here yet.
void CaptureWindow::musicCatalogue() {
    auto job = musicJob_;
    if (!job) return;
    std::string error;
    {
        std::lock_guard<std::mutex> l(job->m);
        error = job->error;
    }
    if (!error.empty()) {
        musicJob_.reset();
        flash(L"No free music: " + widen(error) + L" Check you're online, then try again.", 8);
        return;
    }
    const auto& c = job->collection;
    // The file names in the library, decided here so the list and the files agree.
    loadLibrary(false);
    std::error_code ec;
    fs::create_directories(fs::path(libraryFiles()), ec);
    job->stored.clear();
    job->ok.assign(c.tracks.size(), false);
    std::set<std::string> taken;
    for (const auto& t : c.tracks) {
        std::string name;
        for (const auto& it : library_.items())   // downloaded before (perhaps half): the same file
            if (it.folder == music::libraryFolder(t) && it.name == t.title) name = it.file;
        if (name.empty()) {
            name = library_.storedName(t.file);
            for (int n = 2; taken.count(name); ++n) name = library_.storedName(t.file.substr(0, t.file.size() - 4) + " (" + std::to_string(n) + ").mp3");
        }
        taken.insert(name);
        job->stored.push_back(name);
    }
    // What's still to come: everything already here and whole goes straight into the scene.
    std::uint64_t missingBytes = 0;
    int missing = 0, cc0 = 0, by = 0;
    for (std::size_t i = 0; i < c.tracks.size(); ++i) {
        (c.tracks[i].needsCredit() ? by : cc0)++;
        std::error_code e2;
        if (fs::file_size(fs::path(libraryFiles() + L"\\" + widen(job->stored[i])), e2) == c.tracks[i].size && !e2) continue;
        ++missing;
        missingBytes += c.tracks[i].size;
    }
    if (!missing) {
        job->ok.assign(c.tracks.size(), true);
        job->done = (int)c.tracks.size();
        musicDownloaded();
        return;
    }
    const bool first = missing == (int)c.tracks.size();
    const std::wstring mb = std::to_wstring((int)(missingBytes / 1e6 + 0.5));
    if (cjui::messageBox(hwnd(),
                         (first ? L"Download " + std::to_wstring(c.tracks.size()) + L" tracks of free music for your streams (about " + mb +
                                      L" MB) into the NorthRay library?"
                                : L"The free music has " + std::to_wstring(missing) + L" tracks you haven't got yet (about " + mb + L" MB). Download them?") +
                             L"\n\n" + std::to_wstring(cc0) + L" are CC0 or public domain: use them however you like. " + std::to_wstring(by) +
                             L" are by Kevin MacLeod under CC BY 4.0: they need their credit shown when they play. Their credit is in the track's "
                             L"artist, so a Now playing overlay shows it, and a credits file comes with the music for your stream's description.",
                         L"Free music for streams", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) {
        musicJob_.reset();
        return;
    }
    const HWND w = hwnd();
    const std::wstring dir = libraryFiles();
    flash(L"Downloading the free music: 0 of " + std::to_wstring(c.tracks.size()) + L"…", 6);
    std::thread([job, w, dir] {
        const auto& tracks = job->collection.tracks;
        const std::string base = music::tracksBase(job->collection);
        for (std::size_t i = 0; i < tracks.size() && !job->cancel; ++i) {
            const std::wstring path = dir + L"\\" + widen(job->stored[i]);
            bool good = fileMatches(path, tracks[i]);
            for (int attempt = 0; !good && attempt < 3 && !job->cancel; ++attempt) {
                const cjui::HttpResult r = cjui::httpRequest("GET", music::fileUrl(tracks[i], base), {}, "", 120000, (size_t)music::kMaxTrackBytes);
                if (r.status != 200 || r.body.size() != tracks[i].size || hexOf(oauth::sha256(r.body.data(), r.body.size())) != tracks[i].sha256) continue;
                const std::wstring tmp = path + L".part";
                {
                    std::ofstream f(fs::path(tmp), std::ios::binary | std::ios::trunc);
                    f.write(r.body.data(), (std::streamsize)r.body.size());
                    if (!f) continue;
                }
                good = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
            }
            {
                std::lock_guard<std::mutex> l(job->m);
                job->ok[i] = good;
            }
            if (good) ++job->done;
            else ++job->failed;
            PostMessageW(w, WM_APP_MUSIC, 2, 0);
        }
        PostMessageW(w, WM_APP_MUSIC, 3, 0);
    }).detach();
}

// All downloaded: listed in the library, the credits beside them, and playing in this scene.
void CaptureWindow::musicDownloaded() {
    auto job = musicJob_;
    musicJob_.reset();
    if (!job) return;
    loadLibrary(false);
    const auto& c = job->collection;
    std::vector<std::string> files;
    sourceutil::GenreMap genres;   // each track's mood (0.27)
    const std::string day = [] {
        SYSTEMTIME st;
        GetLocalTime(&st);
        char b[16];
        std::snprintf(b, sizeof b, "%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
        return std::string(b);
    }();
    for (std::size_t i = 0; i < c.tracks.size(); ++i) {
        if (!job->ok[i]) continue;
        const music::Track& t = c.tracks[i];
        const std::string folder = music::libraryFolder(t);
        bool listed = false;
        for (const auto& it : library_.items()) listed = listed || it.file == job->stored[i];
        if (!listed) {
            const std::string id = library_.add(job->stored[i], t.title, ml::Kind::Music, folder, day);
            if (!id.empty()) {
                std::string mood = t.mood;
                for (auto& ch : mood) ch = (char)std::tolower((unsigned char)ch);
                library_.addTag(id, mood);
                library_.addTag(id, t.needsCredit() ? "cc by (credit)" : "no credit needed");
            }
        }
        files.push_back(narrow(libraryFiles() + L"\\" + widen(job->stored[i])));
        genres[files.back()] = t.mood;
    }
    // The credits, as a file in the library beside the music.
    const std::string creditsName = "NorthRay free music - credits.txt";
    {
        std::ofstream f(fs::path(libraryFiles() + L"\\" + widen(creditsName)), std::ios::binary | std::ios::trunc);
        f << music::creditsText(c);
    }
    bool listed = false;
    for (const auto& it : library_.items()) listed = listed || it.file == creditsName;
    if (!listed) library_.add(creditsName, "Credits for the free music", ml::Kind::Other, "Music/NorthRay free music", day);
    saveLibrary();
    log::info("Free music: " + std::to_string(job->done.load()) + " downloaded, " + std::to_string(job->failed.load()) + " failed");
    if (files.empty()) {
        flash(L"The free music couldn't be downloaded. Check you're online, then try again.", 8);
        return;
    }
    // The free music already added (0.27): brought up to date, with each track's genre, rather than added again.
    const std::string name = "Music: NorthRay free music";
    for (auto& src : scenes_.sources())
        if (src.kind == SourceKind::Media && src.name == name) {
            changeSourceSetting(src.id, "genre", genres);
            changeSourceSetting(src.id, "files", files);
            flash(L"The free music has " + std::to_wstring(files.size()) + L" tracks now. Choose which genres play in its menu (Genres), or add one "
                  L"genre as its own music.", 9);
            if (job->failed) flash(std::to_wstring(job->failed.load()) + L" tracks couldn't be downloaded; the rest are playing. Choose it again to try those.", 8);
            return;
        }
    addMusicFiles(files, name, genres);
    if (job->failed) flash(std::to_wstring(job->failed.load()) + L" tracks couldn't be downloaded; the rest are playing. Choose it again to try those.", 8);
}

bool CaptureWindow::musicMessage(UINT msg, WPARAM wp) {
    if (msg != WM_APP_MUSIC) return false;
    if (wp == 1) musicCatalogue();
    else if (wp == 2 && musicJob_)
        flash(L"Downloading the free music: " + std::to_wstring(musicJob_->done.load()) + L" of " + std::to_wstring(musicJob_->collection.tracks.size()) + L"…", 6);
    else if (wp == 3) musicDownloaded();
    return true;
}

}  // namespace ncap
