// A world kept as a folder of text files (0.183). The work is in studiocore (studio/textfolder.hpp); this is choosing the
// folder, and when the two are brought together: a few seconds after nothing is changing, here or in the files.
#include "studio_app.hpp"

#include "studio/textfolder.hpp"

#include <shobjidl.h>

#include <algorithm>
#include <filesystem>

namespace nrs {

using namespace studio;
namespace fs = std::filesystem;

static std::wstring w(const std::string& s) { return widen(s); }

static std::string pathKey(const Id& world) { return "textfolder-path:" + world; }

void StudioApp::chooseTextFolder(const Id& world) {
    if (!lib_ || !lib_->world(world)) return;
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(L"Choose a folder for this world's text files");
    std::string path;
    if (SUCCEEDED(dlg->Show(hwnd()))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { path = narrow(p); CoTaskMemFree(p); }
            item->Release();
        }
    }
    dlg->Release();
    if (path.empty()) return;
    std::error_code ec;
    const fs::path chosen = fs::weakly_canonical(fs::path(w(path)), ec);
    if (!ec && chosen.has_root_path() && chosen == chosen.root_path()) {
        flash(L"Choose a folder, not a whole drive.", 6);
        return;
    }
    if (w(path).rfind(w(lib_->folder()), 0) == 0) {
        flash(L"Choose a folder outside the library's own folder.", 6);
        return;
    }
    // another world already using that folder would mix the two
    for (const World* o : lib_->liveWorlds())
        if (o->id != world && lib_->setting(pathKey(o->id)) == path) {
            flash(L"Another world already keeps its files in that folder.", 6);
            return;
        }
    lib_->setSetting(pathKey(world), path);
    textFolders_[world] = {};
    syncTextFolder(world, false);
    invalidate();
}

void StudioApp::stopTextFolder(const Id& world) {
    if (!lib_) return;
    lib_->setSetting(pathKey(world), "");
    lib_->setSetting("textfolder:" + world, "");   // forgets what was last written; the files stay where they are
    textFolders_.erase(world);
    flash(L"Stopped. The files in that folder are left as they are.", 6);
    invalidate();
}

void StudioApp::syncTextFolder(const Id& world, bool quiet) {
    if (!lib_) return;
    const std::string folder = lib_->setting(pathKey(world));
    if (folder.empty()) return;
    commitFields();   // what's being typed goes in first
    const textfolder::Result r = textfolder::sync(*lib_, world, folder);
    if (!r.error.empty()) {
        if (!quiet) flash(w(r.error), 8);
        return;
    }
    if (!r.conflicts.empty())
        flash(L"A file was changed in the folder and in the Studio at the same time. The Studio's text was kept, and the file saved beside it as \"(changed outside)\".", 12);
    else if (!quiet && r.any())
        flash(L"The text files are up to date.", 4);
    else if (!r.notes.empty() && !quiet)
        flash(w(r.notes.front()), 10);
    if (r.read || r.created) {
        // text read from the files: what's open is read again
        const bool open = ws_ == Workspace::Writing && !currentNode_.empty() &&
                          std::find(r.nodesRead.begin(), r.nodesRead.end(), currentNode_) != r.nodesRead.end();
        if (open) sendLoad();
        invalidate();
    }
}

// The files' size and time, to tell cheaply that one was changed outside.
static std::string diskSignature(const Library& lib, const Id& world, const std::string& folder) {
    std::string sig;
    for (const std::string& rel : textfolder::knownPaths(lib, world)) {
        std::error_code ec;
        const fs::path p = fs::path(w(folder)) / fs::path(w(rel));
        const auto t = fs::last_write_time(p, ec);
        const auto n = ec ? std::uintmax_t(0) : fs::file_size(p, ec);
        sig += ec ? std::string("-") : std::to_string(t.time_since_epoch().count()) + ":" + std::to_string(n);
        sig += ';';
    }
    // files added to a book's folder: the number of entries in each folder of a known file
    std::vector<std::string> dirs;
    for (const std::string& rel : textfolder::knownPaths(lib, world)) {
        const std::string d = fs::path(w(rel)).parent_path().generic_string();
        if (std::find(dirs.begin(), dirs.end(), d) == dirs.end()) dirs.push_back(d);
    }
    for (const std::string& d : dirs) {
        std::error_code ec;
        size_t n = 0;
        for (const auto& e : fs::directory_iterator(fs::path(w(folder)) / fs::path(w(d)), ec)) { (void)e; ++n; }
        sig += std::to_string(n) + ',';
    }
    return sig;
}

void StudioApp::textFolderTick() {
    if (!lib_) return;
    static int ticks = 0;
    ++ticks;
    const std::int64_t count = lib_->changeCount();
    for (const World* wd : lib_->liveWorlds()) {
        const std::string folder = lib_->setting(pathKey(wd->id));
        if (folder.empty()) { textFolders_.erase(wd->id); continue; }
        TextFolderWatch& t = textFolders_[wd->id];
        if (t.count != count) {   // something was saved
            if (t.count >= 0) t.dirty = true;
            t.count = count;
            t.quiet = 0;
            continue;
        }
        if (ticks % 2 == 0 && !t.dirty) {   // a file changed outside, every few seconds
            const std::string sig = diskSignature(*lib_, wd->id, folder);
            if (t.diskSig.empty()) t.diskSig = sig;
            else if (sig != t.diskSig) t.dirty = true;
        }
        if (!t.dirty) continue;
        if (++t.quiet < 2) continue;   // nothing changing for a few seconds
        t.dirty = false;
        t.quiet = 0;
        syncTextFolder(wd->id, true);
        t.count = lib_->changeCount();   // its own writes aren't something to sync again
        t.diskSig = diskSignature(*lib_, wd->id, folder);
    }
}

}  // namespace nrs
