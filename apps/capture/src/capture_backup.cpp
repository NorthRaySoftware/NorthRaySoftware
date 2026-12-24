// NorthRay Capture's window (0.29): backing up everything to one file and restoring it, and bringing scenes across
// from OBS Studio. The rules are in core (ncap/backup, ncap/obs_import); this file asks for files, answers the
// importer's questions only Windows can (which monitor, which camera, how big a picture), and places imported items
// exactly once their sources are running.
#include "capture_window.hpp"
#include "log.hpp"
#include "version.hpp"

#include "ncap/backup.hpp"
#include "ncap/obs_import.hpp"
#include "ncap/profiles.hpp"
#include "video/devices.hpp"

#include "cjui/dialog.hpp"
#include "cjui/format.hpp"

#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace ncap {

using cjui::MenuItem;
using cjui::narrow;
using cjui::widen;
using nlohmann::json;

namespace {

std::wstring knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) out = p;
    CoTaskMemFree(p);
    return out;
}

// A file to open or save, starting in `folder` when it's there.
bool fileDialog(HWND owner, bool save, const wchar_t* title, const wchar_t* typeName, const wchar_t* pattern, const wchar_t* ext,
                const std::wstring& suggested, const std::wstring& folder, std::wstring& path) {
    IFileDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                save ? __uuidof(IFileSaveDialog) : __uuidof(IFileOpenDialog), reinterpret_cast<void**>(&dlg))))
        return false;
    const COMDLG_FILTERSPEC types[] = {{typeName, pattern}, {L"All files", L"*.*"}};
    dlg->SetFileTypes(2, types);
    if (ext) dlg->SetDefaultExtension(ext);
    dlg->SetTitle(title);
    if (save && !suggested.empty()) dlg->SetFileName(suggested.c_str());
    if (!folder.empty() && GetFileAttributesW(folder.c_str()) != INVALID_FILE_ATTRIBUTES) {
        IShellItem* f = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(&f))) && f) {
            dlg->SetFolder(f);
            f->Release();
        }
    }
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | (save ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST));
    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        PWSTR p = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
            path = p;
            ok = true;
            CoTaskMemFree(p);
        }
        if (item) item->Release();
    }
    dlg->Release();
    return ok;
}

std::string stampNow(bool forFileName) {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char buf[40];
    if (forFileName) snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    else snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    return buf;
}

// A monitor's device path ("\\?\DISPLAY#DEL40F4#...", as newer OBS saves it) -> its GDI name ("\\.\DISPLAY1").
std::wstring gdiNameForMonitorPath(const std::string& path) {
    if (path.empty()) return {};
    UINT32 nPaths = 0, nModes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &nPaths, &nModes) != ERROR_SUCCESS) return {};
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(nPaths);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(nModes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &nPaths, paths.data(), &nModes, modes.data(), nullptr) != ERROR_SUCCESS) return {};
    std::wstring want = widen(path);
    std::transform(want.begin(), want.end(), want.begin(), ::towlower);
    for (UINT32 i = 0; i < nPaths; ++i) {
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
        target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
        target.header.size = sizeof target;
        target.header.adapterId = paths[i].targetInfo.adapterId;
        target.header.id = paths[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&target.header) != ERROR_SUCCESS) continue;
        std::wstring dev = target.monitorDevicePath;
        std::transform(dev.begin(), dev.end(), dev.begin(), ::towlower);
        if (dev != want) continue;
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        source.header.size = sizeof source;
        source.header.adapterId = paths[i].sourceInfo.adapterId;
        source.header.id = paths[i].sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&source.header) == ERROR_SUCCESS) return source.viewGdiDeviceName;
    }
    return {};
}

bool pictureSize(const std::wstring& file, float& w, float& h) {
    Microsoft::WRL::ComPtr<IWICImagingFactory> f;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) return false;
    Microsoft::WRL::ComPtr<IWICBitmapDecoder> d;
    if (FAILED(f->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d))) return false;
    Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(d->GetFrame(0, &frame))) return false;
    UINT fw = 0, fh = 0;
    if (FAILED(frame->GetSize(&fw, &fh)) || !fw || !fh) return false;
    w = (float)fw, h = (float)fh;
    return true;
}

json placementJson(const obs::Placement& p) {
    return {{"posX", p.posX},       {"posY", p.posY},       {"scaleX", p.scaleX},       {"scaleY", p.scaleY},           {"rotation", p.rotation},
            {"align", p.align},     {"boundsType", p.boundsType}, {"boundsAlign", p.boundsAlign}, {"boundsX", p.boundsX}, {"boundsY", p.boundsY},
            {"cropLeft", p.cropLeft}, {"cropTop", p.cropTop}, {"cropRight", p.cropRight}, {"cropBottom", p.cropBottom},
            {"canvasScaleX", p.canvasScaleX}, {"canvasScaleY", p.canvasScaleY}};
}

obs::Placement placementFrom(const json& j) {
    obs::Placement p;
    auto f = [&](const char* k, float def) { return j.contains(k) && j[k].is_number() ? j[k].get<float>() : def; };
    p.posX = f("posX", 0), p.posY = f("posY", 0), p.scaleX = f("scaleX", 1), p.scaleY = f("scaleY", 1), p.rotation = f("rotation", 0);
    p.align = (int)f("align", 5), p.boundsType = (int)f("boundsType", 0), p.boundsAlign = (int)f("boundsAlign", 0);
    p.boundsX = f("boundsX", 0), p.boundsY = f("boundsY", 0);
    p.cropLeft = f("cropLeft", 0), p.cropTop = f("cropTop", 0), p.cropRight = f("cropRight", 0), p.cropBottom = f("cropBottom", 0);
    p.canvasScaleX = f("canvasScaleX", 1), p.canvasScaleY = f("canvasScaleY", 1);
    return p;
}

}  // namespace

backup::Places CaptureWindow::backupPlaces() const {
    return {fs::path(stateFolder_), fs::path(stateFolder_).parent_path()};
}

// ---------------------------------------------------------------- back up and restore

void CaptureWindow::backUpToFile() {
    saveScenes();
    settings_.save(settingsPath_);
    const backup::Places places = backupPlaces();
    const std::uint64_t lib = backup::librarySize(places);
    bool library = false;
    if (lib > 0) {
        const int answer = cjui::messageBox(
            hwnd(),
            L"Include your NorthRay media library (" + sizeWords(lib) +
                L" of pictures, videos, music and designs)?\n\nYes puts everything in one file, ready for another PC. No leaves the library out "
                L"and keeps the backup small; your scenes still point at the library's files.",
            L"Back up everything", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (answer == IDCANCEL) return;
        library = answer == IDYES;
    }
    std::wstring path;
    if (!fileDialog(hwnd(), true, L"Back up everything to one file", L"NorthRay Capture backup", L"*.zip", L"zip",
                    L"NorthRay Capture backup " + widen(stampNow(true).substr(0, 10)) + L".zip", knownFolder(FOLDERID_Documents), path))
        return;
    backup::Options o;
    o.library = library;
    o.appVersion = CJ_VERSION_STR;
    o.made = stampNow(false);
    std::string error;
    backup::Manifest m;
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    const bool ok = backup::make(places, fs::path(path), o, error, &m);
    if (!ok) {
        log::warn("Backup failed: " + error);
        cjui::messageBox(hwnd(), L"The backup couldn't be made. " + widen(error), L"Back up everything", MB_OK | MB_ICONWARNING);
        return;
    }
    log::info("Backup made: " + std::to_string(m.files) + " files, " + std::to_string(m.bytes) + " bytes" + (m.library ? ", with the library" : ""));
    flash(L"Backed up " + std::to_wstring(m.files) + L" files (" + sizeWords(m.bytes) + L") to " + fs::path(path).filename().wstring() +
              L". Stream keys aren't in it: paste them again on a new PC.",
          10);
}

void CaptureWindow::restoreFromFile() {
    if (busyForSwitch(L"restore a backup")) return;
    std::wstring path;
    if (!fileDialog(hwnd(), false, L"Restore from a backup", L"NorthRay Capture backup", L"*.zip", L"zip", L"", knownFolder(FOLDERID_Documents), path))
        return;
    const backup::Places places = backupPlaces();
    backup::Manifest m;
    std::string error;
    SetCursor(LoadCursorW(nullptr, IDC_WAIT));
    if (!backup::unpack(fs::path(path), places, m, error)) {
        log::warn("Restore refused: " + error);
        cjui::messageBox(hwnd(), widen(error), L"Restore from a backup", MB_OK | MB_ICONWARNING);
        return;
    }
    const std::wstring what = L"This backup was made " + widen(m.made) + L" by NorthRay Capture " + widen(m.appVersion) + L": " +
                              std::to_wstring(m.files) + L" files" + (m.library ? L", with the media library" : L"") +
                              L".\n\nIt replaces your scenes, profiles, settings, brand kit and details" + (m.library ? L" and library" : L"") +
                              L". What it replaces is kept in a \"Before restore\" folder, so nothing is lost.\n\nCapture needs to restart to "
                              L"finish. Restart now?";
    const int answer = cjui::messageBox(hwnd(), what, L"Restore from a backup", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (answer == IDCANCEL) {
        backup::cancelPending(places);
        flash(L"The restore was cancelled.", 4);
        return;
    }
    log::info("Restore unpacked from a backup made " + m.made + "; " + (answer == IDYES ? "restarting now" : "it finishes at the next start"));
    if (answer == IDNO) {
        flash(L"The restore finishes the next time Capture starts.", 8);
        return;
    }
    // A new Capture waits for this one to close, then finishes the restore before it reads anything.
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --after-restore";
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        restartingForRestore_ = true;
        PostMessageW(hwnd(), WM_CLOSE, 0, 0);
    } else {
        flash(L"Capture couldn't restart itself. Close it and open it again to finish the restore.", 10);
    }
}

// ---------------------------------------------------------------- scenes from OBS

void CaptureWindow::importFromObs() {
    if (busyForSwitch(L"import scenes from OBS")) return;
    const std::wstring obsFolder = knownFolder(FOLDERID_RoamingAppData) + L"\\obs-studio";
    std::wstring path;
    if (!fileDialog(hwnd(), false, L"Choose an OBS scene collection", L"OBS scene collections", L"*.json", L"json", L"",
                    obsFolder + L"\\basic\\scenes", path))
        return;
    std::string text;
    {
        std::ifstream f(fs::path(path), std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        text = ss.str();
    }
    // OBS's canvas: its profiles' base size (the one it last used, or the only one).
    obs::Options o;
    {
        std::wstring profileDir;
        std::ifstream g(fs::path(obsFolder + L"\\global.ini"), std::ios::binary);
        std::string line;
        while (std::getline(g, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("ProfileDir=", 0) == 0) profileDir = widen(line.substr(11));
        }
        std::vector<fs::path> candidates;
        if (!profileDir.empty()) candidates.push_back(fs::path(obsFolder + L"\\basic\\profiles\\" + profileDir + L"\\basic.ini"));
        std::error_code ec;
        for (auto it = fs::directory_iterator(fs::path(obsFolder + L"\\basic\\profiles"), ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            candidates.push_back(it->path() / L"basic.ini");
        for (const fs::path& c : candidates) {
            std::ifstream ini(c, std::ios::binary);
            if (!ini) continue;
            std::stringstream ss;
            ss << ini.rdbuf();
            if (obs::canvasFromProfile(ss.str(), o.obsCanvasW, o.obsCanvasH)) break;
        }
    }
    // The answers only this PC has.
    const auto monitors = video::listMonitors();
    const auto cameras = video::listCameras();
    obs::Resolver r;
    r.monitor = [&](int index, const std::string& obsId, float& w, float& h) -> std::string {
        const std::wstring gdi = gdiNameForMonitorPath(obsId);
        const video::MonitorInfo* pick = nullptr;
        for (auto& m : monitors)
            if (!gdi.empty() && _wcsicmp(m.device.c_str(), gdi.c_str()) == 0) pick = &m;
        if (!pick && obsId.empty() && index >= 0 && index < (int)monitors.size()) pick = &monitors[(size_t)index];
        if (!pick)
            for (auto& m : monitors)
                if (m.primary) pick = &m;
        if (!pick) return {};
        w = (float)(pick->rect.right - pick->rect.left), h = (float)(pick->rect.bottom - pick->rect.top);
        return narrow(pick->device);
    };
    r.camera = [&](const std::string& name, const std::string& devPath) -> std::string {
        for (auto& c : cameras)
            if (_wcsicmp(c.name.c_str(), widen(name).c_str()) == 0) return narrow(c.link);
        // The same device by its hardware id (the part before the interface's GUID).
        std::string want = devPath.substr(0, devPath.find("#{"));
        std::transform(want.begin(), want.end(), want.begin(), ::tolower);
        if (want.size() > 8)
            for (auto& c : cameras) {
                std::string link = narrow(c.link);
                std::transform(link.begin(), link.end(), link.begin(), ::tolower);
                if (link.find(want.substr(want.find('#') == std::string::npos ? 0 : want.find('#'))) != std::string::npos) return narrow(c.link);
            }
        return {};
    };
    r.pictureSize = [](const std::string& file, float& w, float& h) { return pictureSize(widen(file), w, h); };

    // Into a collection of its own, so nothing you have is changed.
    SceneCollection imported;
    if (o.obsCanvasW > 0) imported.canvasWidth = o.obsCanvasW, imported.canvasHeight = o.obsCanvasH;
    else imported.canvasWidth = scenes_.canvasWidth, imported.canvasHeight = scenes_.canvasHeight;
    const Id blank = imported.current();
    obs::Options same = o;
    same.obsCanvasW = imported.canvasWidth, same.obsCanvasH = imported.canvasHeight;   // the new collection keeps OBS's canvas
    obs::Result res;
    std::string error;
    if (!obs::importCollection(text, imported, r, same, res, error)) {
        log::warn("OBS import refused: " + error);
        cjui::messageBox(hwnd(), widen(error), L"Import scenes from OBS", MB_OK | MB_ICONWARNING);
        return;
    }
    imported.removeScene(blank);   // the empty "Scene" every new collection starts with
    if (!res.currentScene.empty()) imported.setCurrent(res.currentScene);
    else if (!res.scenes.empty()) imported.setCurrent(res.scenes.front());
    std::string name = res.collectionName.empty() ? "From OBS" : res.collectionName + " (from OBS)";
    name = profiles::uniqueName(name, collectionNames());
    std::string why;
    if (!profiles::validName(name, collectionNames(), why)) name = profiles::uniqueName("From OBS", collectionNames());
    {
        const std::wstring dir = stateFolder_ + L"\\scenes";
        CreateDirectoryW(dir.c_str(), nullptr);
        std::ofstream f(fs::path(dir + L"\\" + widen(name) + L".json"), std::ios::binary | std::ios::trunc);
        f << imported.toJson();
        if (!f.good()) {
            flash(L"The imported scenes couldn't be saved.", 6);
            return;
        }
    }
    // Items waiting for their sources' sizes, kept beside the collection until they're placed.
    savePendingPlacements(stateFolder_ + L"\\scenes\\" + widen(name) + L".json", res.pending);
    switchCollection(name, false);
    log::info("Imported " + std::to_string(res.scenes.size()) + " scene(s) and " + std::to_string(res.sources) + " source(s) from OBS into \"" + name +
              "\"; " + std::to_string(res.notes.size()) + " note(s)");
    std::wstring msg = L"Brought across " + std::to_wstring(res.scenes.size()) + L" scenes and " + std::to_wstring(res.sources) +
                       L" sources into a new collection, “" + widen(name) + L"”. Your other collections weren't changed.";
    if (!res.notes.empty()) {
        msg += L"\n\nWorth knowing:";
        for (std::size_t i = 0; i < res.notes.size() && i < 12; ++i) msg += L"\n• " + widen(res.notes[i]);
        if (res.notes.size() > 12) msg += L"\n• …and " + std::to_wstring(res.notes.size() - 12) + L" more in the log.";
        for (auto& n : res.notes) log::info("OBS import: " + n);
    }
    msg += L"\n\nStream keys stay in OBS: paste them in Capture's Streaming settings.";
    cjui::messageBox(hwnd(), msg, L"Import scenes from OBS", MB_OK | MB_ICONINFORMATION);
}

// ---------------------------------------------------------------- imported items placed once their size is known

void CaptureWindow::savePendingPlacements(const std::wstring& collectionFile, const std::vector<obs::Pending>& pending) {
    const fs::path file = fs::path(collectionFile + L".place");
    std::error_code ec;
    if (pending.empty()) {
        fs::remove(file, ec);
        return;
    }
    json a = json::array();
    for (auto& p : pending) a.push_back({{"scene", p.scene}, {"item", p.item}, {"place", placementJson(p.placement)}});
    std::ofstream f(file, std::ios::binary | std::ios::trunc);
    f << a.dump();
}

void CaptureWindow::loadPendingPlacements() {
    obsPending_.clear();
    std::ifstream f(fs::path(scenesPath_ + L".place"), std::ios::binary);
    if (!f) return;
    std::stringstream ss;
    ss << f.rdbuf();
    const json a = json::parse(ss.str(), nullptr, false);
    if (!a.is_array()) return;
    for (const json& p : a)
        if (p.is_object() && p.contains("scene") && p["scene"].is_string() && p.contains("item") && p["item"].is_string() && p.contains("place"))
            obsPending_.push_back({p["scene"].get<std::string>(), p["item"].get<std::string>(), placementFrom(p["place"])});
}

void CaptureWindow::placeImportedItems() {
    if (obsPending_.empty()) return;
    bool changed = false;
    for (auto it = obsPending_.begin(); it != obsPending_.end();) {
        const SceneItem* i = scenes_.item(it->scene, it->item);
        if (!i) {   // removed, or its scene was
            it = obsPending_.erase(it);
            changed = true;
            continue;
        }
        const ItemSize sz = sizeOf(i->source);
        if (sz.w <= 0 || sz.h <= 0) {
            ++it;
            continue;
        }
        Transform t = obs::place(it->placement, sz.w, sz.h);
        t.opacity = i->transform.opacity;
        scenes_.setTransform(it->scene, it->item, t);
        it = obsPending_.erase(it);
        changed = true;
    }
    if (changed) {
        savePendingPlacements(scenesPath_, obsPending_);
        scenesChanged();
    }
}

}  // namespace ncap
