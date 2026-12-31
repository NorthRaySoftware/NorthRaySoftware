#include "studio_app.hpp"
#include "studio/authors.hpp"
#include "studio/goals.hpp"
#include "studio/planning.hpp"
#include "cjui/dialog.hpp"
#include "cjui/northray.hpp"
#include "cjui/menu.hpp"

#include "cjui/packages.hpp"
#include "resource.h"
#include "version.hpp"

#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <commctrl.h>
#include <mmsystem.h>

#include <algorithm>
#include <map>
#include <filesystem>
#include <cstring>
#include <dwmapi.h>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <nlohmann/json.hpp>
#include "cj/json_safe.hpp"
#include <sstream>

namespace nrs {

using nlohmann::json;
using namespace studio;

static const UINT_PTR kSaveTimer = 1;
static const UINT_PTR kTickTimer = 2;
static const UINT_PTR kCloseTimer = 3;   // waiting for the editor's last save
static const UINT_PTR kTypesetTimer = 4; // a pause after a design change: set the pages again
static const UINT_PTR kBackupTimer = 5;  // every 30 minutes: a backup if anything changed
static const UINT_PTR kNameTimer = 6;    // "Add to the bible" chosen in the text's right-click menu
static const UINT_PTR kSyncTimer = 7;    // every minute: worlds kept in GitHub that are due a sync (0.61)
static const UINT_PTR kHeaderTimer = 12; // "Choose header picture…" chosen in the text's right-click menu (0.92)


enum Cmd {
    CmdNewWorld = 100, CmdNewSeries, CmdNewBook, CmdOpenLibrary, CmdShowFolder, CmdExport, CmdBackup, CmdExit,
    CmdRename, CmdTrash, CmdUndoTrash, CmdEmptyTrash,
    CmdGallery, CmdList, CmdPanel, CmdSide, CmdThemeSystem, CmdThemeLight, CmdThemeDark,
    CmdAbout, CmdFormatDoc, CmdImport, CmdImportInto, CmdWriting, CmdSettings, CmdJump, CmdShortcuts,
    CmdTab0 = 900,                // + the workspace's place on the rail (Ctrl+1 to Ctrl+8)
    // Popup menus
    CmdMoveWorldBase = 1000,      // + index into liveWorlds, or CmdMoveIndependent
    CmdMoveIndependent = 1999,
    CmdAddSeriesBase = 2000,      // + index into all live series
    CmdRemoveFromSeries = 2999,
    CmdMakeStandalone = 3000,
    CmdOpenBook, CmdNewBookHere, CmdNewSeriesHere, CmdRestore, CmdSeriesWorldBase = 3100,
    CmdStatusBase = 4000, CmdKindBase = 4100, CmdSortBase = 4200, CmdFilterStatusBase = 4300, CmdFilterAll = 4399,
    CmdFilterTagBase = 4400,
};

// ------------------------------------------------------------------ helpers

static std::wstring w(const std::string& s) { return widen(s); }

static LRESULT CALLBACK wheelScroll(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (msg == WM_MOUSEWHEEL) {
        // The box's own text first; when it can't move that way (it all fits, or it's at its end), the page or
        // card around it scrolls instead (0.77).
        const int lines = -GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA * 3;
        const LRESULT before = SendMessageW(h, EM_GETFIRSTVISIBLELINE, 0, 0);
        SendMessageW(h, EM_LINESCROLL, 0, lines);
        if (SendMessageW(h, EM_GETFIRSTVISIBLELINE, 0, 0) == before)
            if (HWND parent = GetParent(h)) SendMessageW(parent, WM_MOUSEWHEEL, wp, lp);
        return 0;
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(h, wheelScroll, 1);
    return DefSubclassProc(h, msg, wp, lp);
}

// ---------------------------------------------------- text boxes: word delete and key sounds (0.181)

// Word boundaries as Word draws them: a run of spaces, a word (with its apostrophes), or a run of punctuation.
static int charClass(wchar_t c) {
    if (iswspace(c)) return 0;
    if (iswalnum(c) || c == L'_' || c == L'\'' || c == 0x2019) return 1;
    return 2;
}

static LRESULT CALLBACK keyAssist(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    StudioApp* app = reinterpret_cast<StudioApp*>(ref);
    const bool pass = (GetWindowLongW(h, GWL_STYLE) & ES_PASSWORD) != 0;
    if (msg == WM_KEYDOWN) {
        const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0, alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        const bool repeat = (lp & (1 << 30)) != 0;
        const bool readOnly = (GetWindowLongW(h, GWL_STYLE) & ES_READONLY) != 0;
        if (ctrl && !alt && (wp == VK_BACK || wp == VK_DELETE) && !readOnly) {
            // The same in every text box: Ctrl+Backspace to the start of the word, Ctrl+Delete to the start of the next.
            DWORD a = 0, b = 0;
            SendMessageW(h, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
            if (a == b) {
                const int n = GetWindowTextLengthW(h);
                std::wstring t((size_t)n + 1, L'\0');
                GetWindowTextW(h, t.data(), n + 1);
                t.resize((size_t)n);
                size_t j = a;
                if (wp == VK_BACK) {
                    if (j > 0 && t[j - 1] == L'\n') j -= (j >= 2 && t[j - 2] == L'\r') ? 2 : 1;   // at a line's start: just the break
                    else {
                        while (j > 0 && charClass(t[j - 1]) == 0 && t[j - 1] != L'\n') --j;
                        if (j > 0 && t[j - 1] != L'\n') { const int c = charClass(t[j - 1]); while (j > 0 && charClass(t[j - 1]) == c) --j; }
                    }
                    a = (DWORD)j;
                } else {
                    if (j < t.size() && t[j] == L'\r') j += (j + 1 < t.size() && t[j + 1] == L'\n') ? 2 : 1;
                    else {
                        if (j < t.size() && charClass(t[j]) != 0) { const int c = charClass(t[j]); while (j < t.size() && charClass(t[j]) == c) ++j; }
                        while (j < t.size() && charClass(t[j]) == 0 && t[j] != L'\r' && t[j] != L'\n') ++j;
                    }
                    b = (DWORD)j;
                }
                SendMessageW(h, EM_SETSEL, a, b);
            }
            if (a != b) SendMessageW(h, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L""));
            if (!repeat && !pass && app) app->keySound(3);
            return 0;
        }
        if (!repeat && !pass && app && !alt) {
            if (wp == VK_BACK || wp == VK_DELETE) app->keySound(3);
            else if (ctrl && (wp == 'Z' || wp == 'Y' || wp == 'X')) app->keySound(3);
            else if (ctrl && wp == 'V') app->keySound(1);
            else if (ctrl && wp == 'C') app->keySound(0);
        }
    } else if (msg == WM_CHAR) {
        if (wp == 0x7F) return 0;   // what Ctrl+Backspace would otherwise type
        const bool repeat = (lp & (1 << 30)) != 0;
        if (!repeat && !pass && app && !(GetKeyState(VK_CONTROL) & 0x8000)) {
            if (wp == L' ') app->keySound(1);
            else if (wp == L'\r') app->keySound(2);
            else if (wp >= 32) app->keySound(0);
        }
    } else if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(h, keyAssist, 2);
    }
    return DefSubclassProc(h, msg, wp, lp);
}

// One key sound from the recordings beside the program (web/sounds/<set>/<kind>-NN.wav), at the volume chosen in
// Settings, only while the Studio is the front window.
void StudioApp::keySound(int kind) {
    {   // only while this program is the one in front (its window, or a box it opened)
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (!lib_ || pid != GetCurrentProcessId()) return;
    }
    Id world;
    if (ws_ == Workspace::Worldbuilding) world = wb_.world;
    else if (view_ == View::World) world = viewId_;
    if (world.empty())
        if (const Book* b = lib_->book(ws_ == Workspace::Writing ? writingBook_ : (view_ == View::Book ? viewId_ : Id{}))) world = b->worldId;
    if (!world.empty() && lib_->setting("keysounds:" + world) == "0") return;
    using json = nlohmann::json;
    const json view = json::parse(settings_.writingView, nullptr, false);
    std::string set = view.is_object() ? view.value("sound", std::string("off")) : std::string("off");
    if (set == "keyboard") set = "mechanical"; else if (set == "laptop" || set == "pencil") set = "soft";
    if (set != "soft" && set != "mechanical" && set != "typewriter") return;
    const double vol = std::clamp(view.is_object() ? view.value("soundVolume", 0.6) : 0.6, 0.0, 1.0);
    if (vol <= 0.01) return;
    static const char* kinds[] = {"letter", "space", "enter", "backspace"};
    static std::map<std::string, std::vector<std::wstring>> files;
    const std::string key = set + "/" + kinds[kind];
    auto it = files.find(key);
    if (it == files.end()) {
        std::vector<std::wstring> found;
        WIN32_FIND_DATAW fd;
        const std::wstring dir = exeDir() + L"\\web\\sounds\\" + w(set) + L"\\";
        if (HANDLE hf = FindFirstFileW((dir + w(kinds[kind]) + L"-*.wav").c_str(), &fd); hf != INVALID_HANDLE_VALUE) {
            do found.push_back(dir + fd.cFileName); while (FindNextFileW(hf, &fd));
            FindClose(hf);
        }
        it = files.emplace(key, std::move(found)).first;
    }
    if (it->second.empty()) return;
    static unsigned seed = (unsigned)GetTickCount64();
    seed = seed * 1664525u + 1013904223u;
    std::ifstream f(std::filesystem::path(it->second[(seed >> 8) % it->second.size()]), std::ios::binary);
    std::vector<char> raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (raw.size() < 44) return;
    // 16-bit PCM: scale the samples by the volume.
    for (size_t p = 12; p + 8 < raw.size();) {
        const std::uint32_t len = *reinterpret_cast<const std::uint32_t*>(&raw[p + 4]);
        if (std::memcmp(&raw[p], "data", 4) == 0) {
            auto* smp = reinterpret_cast<std::int16_t*>(&raw[p + 8]);
            const size_t cnt = std::min<size_t>(len, raw.size() - p - 8) / 2;
            for (size_t i = 0; i < cnt; ++i) smp[i] = (std::int16_t)(smp[i] * vol);
            break;
        }
        p += 8 + len + (len & 1);
    }
    static std::vector<char> bufs[2];
    static int cur = 0;
    cur ^= 1;
    bufs[cur] = std::move(raw);
    PlaySoundW(reinterpret_cast<LPCWSTR>(bufs[cur].data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

static std::wstring knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) out = p;
    CoTaskMemFree(p);
    return out;
}

static bool readText(const std::wstring& path, std::string& out) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

// ---------------------------------------------------------------- lifecycle

std::wstring StudioApp::stateDir() const {
    return knownFolder(FOLDERID_LocalAppData) + L"\\NorthRay\\Writing Studio";
}

std::string StudioApp::defaultLibraryFolder() const {
    // The user profile root isn't synced by OneDrive (Documents and Desktop often are).
    return narrow(knownFolder(FOLDERID_Profile) + L"\\Writing Studio Library");
}

void StudioApp::loadSettings() {
    std::string text;
    if (!readText(stateDir() + L"\\settings.json", text)) return;
    json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return;
    settings_.libraryFolder = cj::valueOr(j, "libraryFolder", "");
    settings_.gallery = cj::valueOr(j, "gallery", true);
    settings_.showPanel = cj::valueOr(j, "showPanel", true);
    settings_.showSide = cj::valueOr(j, "showSide", true);
    settings_.sort = std::clamp(cj::valueOr(j, "sort", 0), 0, 4);
    settings_.theme = std::clamp(cj::valueOr(j, "theme", 0), 0, 2);
    if (j.contains("collapsedWorlds") && j["collapsedWorlds"].is_array())
        for (auto& x : j["collapsedWorlds"]) if (x.is_string()) settings_.collapsedWorlds.push_back(x.get<std::string>());
    settings_.units = cj::valueOr(j, "units", "in");
    settings_.ebookDevice = cj::valueOr(j, "ebookDevice", "ereader");
    settings_.ebookTheme = cj::valueOr(j, "ebookTheme", "white");
    settings_.ebookFont = cj::valueOr(j, "ebookFont", "book");
    settings_.ebookScale = std::clamp(cj::valueOr(j, "ebookScale", 1.0), 0.7, 2.0);
    settings_.lastBook = cj::valueOr(j, "lastBook", "");
    settings_.lastNode = cj::valueOr(j, "lastNode", "");
    if (j.contains("lastPlace") && j["lastPlace"].is_object()) settings_.lastPlace = j["lastPlace"].dump();
    if (j.contains("window") && j["window"].is_object()) {
        const json& wj = j["window"];
        settings_.winX = cj::valueOr(wj, "x", 0); settings_.winY = cj::valueOr(wj, "y", 0);
        settings_.winW = cj::valueOr(wj, "w", 0); settings_.winH = cj::valueOr(wj, "h", 0);
        settings_.winMax = cj::valueOr(wj, "maximized", false);
    }
    settings_.lastInWriting = cj::valueOr(j, "lastInWriting", false);
    settings_.entryList = cj::valueOr(j, "entryList", false);
    settings_.labels = cj::valueOr(j, "labels", std::string("both"));
    cjui::setLabelStyle(settings_.labels == "icons" ? cjui::LabelStyle::IconsOnly : settings_.labels == "words" ? cjui::LabelStyle::WordsOnly
                                                                                                              : cjui::LabelStyle::Both);
    settings_.writingDetails = cj::valueOr(j, "writingDetails", false);
    settings_.writingPanel = cj::valueOr(j, "writingPanel", true);
    settings_.outlineScenes = cj::valueOr(j, "outlineScenes", true);
    settings_.contact = cj::valueOr(j, "contact", std::string());
    settings_.typesetDesign = cj::valueOr(j, "typesetDesign", true);
    settings_.previewChoices = cj::valueOr(j, "previewChoices", true);
    if (j.contains("recentBooks") && j["recentBooks"].is_array())
        for (auto& r : j["recentBooks"])
            if (r.is_object() && settings_.recentBooks.size() < 8)
                settings_.recentBooks.push_back({cj::valueOr(r, "book", std::string()), cj::valueOr(r, "chapter", std::string())});
    if (j.contains("writingView") && j["writingView"].is_object()) settings_.writingView = j["writingView"].dump();
    settings_.backupFolder = cj::valueOr(j, "backupFolder", "");
    settings_.dialogueQuotes = cj::valueOr(j, "dialogueQuotes", std::string("double")) == "single" ? "single" : "double";
    settings_.noteOpen = cj::valueOr(j, "noteOpen", std::string("[")).substr(0, 8);
    settings_.noteClose = cj::valueOr(j, "noteClose", std::string("]")).substr(0, 8);
    if (settings_.noteOpen.empty() || settings_.noteClose.empty()) { settings_.noteOpen = "["; settings_.noteClose = "]"; }
    settings_.toolsAsMenus = cj::valueOr(j, "toolsAsMenus", false);
    settings_.iconSize = std::clamp(cj::valueOr(j, "iconSize", 1), 0, 2);
    if (j.contains("toolBars") && j["toolBars"].is_object())
        for (auto it = j["toolBars"].begin(); it != j["toolBars"].end(); ++it)
            if (it.value().is_object() && it.key().size() < 40) settings_.toolBars[it.key()] = studio::toolbar::Custom::fromJson(it.value().dump());
}

void StudioApp::saveSettings() {
    json j;
    j["libraryFolder"] = settings_.libraryFolder;
    j["gallery"] = settings_.gallery;
    j["showPanel"] = settings_.showPanel;
    j["showSide"] = settings_.showSide;
    j["sort"] = settings_.sort;
    j["theme"] = settings_.theme;
    j["collapsedWorlds"] = settings_.collapsedWorlds;
    j["units"] = settings_.units;
    j["ebookDevice"] = settings_.ebookDevice;
    j["ebookTheme"] = settings_.ebookTheme;
    j["ebookFont"] = settings_.ebookFont;
    j["ebookScale"] = settings_.ebookScale;
    j["lastBook"] = settings_.lastBook;
    j["lastNode"] = settings_.lastNode;
    {
        json lp = json::parse(settings_.lastPlace, nullptr, false);
        j["lastPlace"] = lp.is_object() ? lp : json::object();
    }
    if (settings_.winW > 0 && settings_.winH > 0)
        j["window"] = {{"x", settings_.winX}, {"y", settings_.winY}, {"w", settings_.winW}, {"h", settings_.winH}, {"maximized", settings_.winMax}};
    else if (settings_.winMax) j["window"] = {{"maximized", true}};
    j["lastInWriting"] = settings_.lastInWriting;
    j["toolsAsMenus"] = settings_.toolsAsMenus;
    j["iconSize"] = settings_.iconSize;
    {
        json bars = json::object();
        for (const auto& [k, c] : settings_.toolBars)
            if (!c.empty()) bars[k] = json::parse(c.toJson(), nullptr, false);
        j["toolBars"] = bars;
    }
    j["entryList"] = settings_.entryList;
    j["labels"] = settings_.labels;
    j["writingDetails"] = settings_.writingDetails;
    j["writingPanel"] = settings_.writingPanel;
    j["outlineScenes"] = settings_.outlineScenes;
    if (!settings_.contact.empty()) j["contact"] = settings_.contact;
    j["typesetDesign"] = settings_.typesetDesign;
    j["previewChoices"] = settings_.previewChoices;
    {
        json rb = json::array();
        for (auto& [b, c] : settings_.recentBooks) rb.push_back({{"book", b}, {"chapter", c}});
        j["recentBooks"] = rb;
    }
    {
        json v = json::parse(settings_.writingView, nullptr, false);
        j["writingView"] = v.is_object() ? v : json::object();
    }
    j["backupFolder"] = settings_.backupFolder;
    j["dialogueQuotes"] = settings_.dialogueQuotes;
    j["noteOpen"] = settings_.noteOpen;
    j["noteClose"] = settings_.noteClose;
    std::string err;
    atomicWrite(narrow(stateDir() + L"\\settings.json"), j.dump(2), err);
}

bool StudioApp::create(HINSTANCE inst, int show) {
    loadSettings();
    WindowSpec spec;
    spec.instance = inst;
    spec.className = L"NorthRayWritingStudio";
    spec.title = L"NorthRay Writing Studio";
    spec.iconId = IDI_APP;
    spec.width = 1280;
    spec.height = 800;
    spec.minWidth = 1160;
    spec.minHeight = 600;
    spec.show = show;
    spec.customFrame = true;   // minimise, maximise and close are in the row of tabs
    spec.captionHeight = kTopH;
    if (!createWindow(spec)) return false;
    // Text fields are child windows: keep the page's drawing off them.
    SetWindowLongPtrW(hwnd(), GWL_STYLE, GetWindowLongPtrW(hwnd(), GWL_STYLE) | WS_CLIPCHILDREN);
    applyTheme();
    buildMenu();
    createFields();
    const std::string folder = settings_.libraryFolder.empty() ? defaultLibraryFolder() : settings_.libraryFolder;
    if (openLibrary(folder, false)) restorePlace();
    else if (folder != defaultLibraryFolder()) openLibrary(defaultLibraryFolder(), false);
    // Where the window was, and maximised or not (0.129), if that's still on a screen.
    if (settings_.winW >= 400 && settings_.winH >= 300) {
        RECT rc{settings_.winX, settings_.winY, settings_.winX + settings_.winW, settings_.winY + settings_.winH};
        if (MonitorFromRect(&rc, MONITOR_DEFAULTTONULL)) {
            WINDOWPLACEMENT wp{sizeof wp};
            GetWindowPlacement(hwnd(), &wp);
            wp.rcNormalPosition = rc;
            wp.showCmd = SW_HIDE;
            SetWindowPlacement(hwnd(), &wp);
        }
    }
    if (settings_.winMax && (show == SW_SHOWNORMAL || show == SW_SHOWDEFAULT || show == SW_SHOW)) show = SW_SHOWMAXIMIZED;
    ShowWindow(hwnd(), show);
    UpdateWindow(hwnd());
    SetTimer(hwnd(), kTickTimer, 2000, nullptr);   // the summary for Launcher and Capture (written only when it changes)
    writeSummary();
    SetTimer(hwnd(), kBackupTimer, 30 * 60 * 1000, nullptr);
    SetTimer(hwnd(), kSyncTimer, 60 * 1000, nullptr);
    return true;
}

void StudioApp::handleCommandLine() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return;
    std::wstring file;
    std::string book, chapter, library;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--import") continue;
        // NorthRay Launcher's Jump back in (0.58): --open-book <id> [--chapter <id>] [--library <folder>].
        if ((a == L"--open-book" || a == L"--chapter" || a == L"--library") && i + 1 < argc) {
            const std::string v = narrow(argv[++i]);
            (a == L"--open-book" ? book : a == L"--chapter" ? chapter : library) = v;
            continue;
        }
        if (!a.empty() && a[0] != L'-') file = a;
    }
    LocalFree(argv);
    if (!book.empty()) openFromOutside(book, chapter, library);
    else if (!file.empty() && lib_) importPath(file, {});
}

void StudioApp::openFromOutside(const std::string& book, const std::string& chapter, const std::string& library) {
    if (!lib_) return;
    if (!library.empty() && _stricmp(library.c_str(), settings_.libraryFolder.c_str()) != 0) {
        flash(L"That book is in another library (" + w(library) + L"). Open that library from the Library tab first.", 8);
        return;
    }
    const Book* b = lib_->book(book);
    if (!b || b->deleted) { flash(L"That book isn't in this library any more.", 6); return; }
    const ManuscriptNode* n = chapter.empty() ? nullptr : lib_->node(chapter);
    if (n && !n->deleted && n->bookId == b->id) {
        if (writingBook_ != b->id) currentNode_ = n->id;
        openWriting(b->id);
        if (currentNode_ != n->id) selectNode(n->id);
    } else {
        openWriting(b->id);
    }
    flash(L"Back to " + w(b->title) + L".", 3);
    invalidate();
}

// The book and chapter in the editor go to the front of the recent books (kept to eight).
void StudioApp::noteRecentBook() {
    if (ws_ != Workspace::Writing || writingBook_.empty() || !lib_ || !lib_->book(writingBook_)) return;
    auto& rb = settings_.recentBooks;
    if (!rb.empty() && rb.front().first == writingBook_ && rb.front().second == currentNode_) return;
    rb.erase(std::remove_if(rb.begin(), rb.end(), [&](auto& x) { return x.first == writingBook_; }), rb.end());
    rb.insert(rb.begin(), {writingBook_, currentNode_});
    // Books gone from the library drop off.
    rb.erase(std::remove_if(rb.begin(), rb.end(), [&](auto& x) { const Book* bk = lib_->book(x.first); return !bk || bk->deleted; }), rb.end());
    if (rb.size() > 8) rb.resize(8);
    saveSettings();
}

void StudioApp::onDestroy() {
    syncCancel_ = true;
    if (syncThread_.joinable()) syncThread_.join();   // finishClosing waited for it; a crash-close mustn't leave it running
    commitFields();
    editor_.destroy();
    preview_.destroy();
    rememberPlace();
    {
        WINDOWPLACEMENT wp{sizeof wp};
        if (GetWindowPlacement(hwnd(), &wp)) {
            const RECT& n = wp.rcNormalPosition;
            settings_.winX = n.left; settings_.winY = n.top; settings_.winW = n.right - n.left; settings_.winH = n.bottom - n.top;
            settings_.winMax = wp.showCmd == SW_SHOWMAXIMIZED || IsZoomed(hwnd());
        }
    }
    saveSettings();
    backupTick();   // what changed since the last backup isn't left without one
    lib_.reset();  // closes the database cleanly (checkpoints the journal)
    if (fieldFont_) DeleteObject(fieldFont_);
    if (titleFont_) DeleteObject(titleFont_);
    if (fieldBrush_) DeleteObject(fieldBrush_);
    if (accel_) DestroyAcceleratorTable(accel_);
}

void StudioApp::applyTheme() {
    const bool dark = settings_.theme == 2 || (settings_.theme == 0 && systemPrefersDark());
    // The NorthRay look, like the Launcher, Browser and Files: cool neutrals and aurora green.
    Palette p = cjui::northray::palette(dark);
    // The second redesign (0.68): warm paper and cards, like a writing desk; the night-sky bar and the accent stay.
    if (!dark) {
        p.paper = cjui::hexColor("#F4F1EA"); p.surface = cjui::hexColor("#FFFDF8"); p.sunken = cjui::hexColor("#EBE6DA");
        p.rule = cjui::hexColor("#DDD6C6"); p.ink = cjui::hexColor("#1E2433"); p.inkMuted = cjui::hexColor("#4E5A70");
        p.inkFaint = cjui::hexColor("#5F687B");   // 4.9:1 on the paper
        gold_ = cjui::hexColor("#7F6129");        // 5:1 on the paper
    } else {
        p.paper = cjui::hexColor("#12141B"); p.surface = cjui::hexColor("#1B1E28"); p.sunken = cjui::hexColor("#0E1016");
        p.rule = cjui::hexColor("#2A2E3B");
        gold_ = cjui::hexColor("#D6B677");
    }
    // (The UI pass's contrast, 0.64, is in the shared palette now: every app has it.)
    setCalmControls(true);
    setWholeWindowLabel(L"Also scale the top bar, rail, menus and messages");   // Interface size (0.108)
    applyPalette(p);
    if (fieldBrush_) DeleteObject(fieldBrush_);
    const Color s = pal_.surface;
    fieldBrush_ = CreateSolidBrush(RGB((int)(s.r * 255), (int)(s.g * 255), (int)(s.b * 255)));
    for (HWND h : fields_) if (h) InvalidateRect(h, nullptr, TRUE);
    if (editor_.ready()) editor_.send(json{{"type", "theme"}, {"dark", dark}}.dump());
    BOOL darkTitle = dark;
    DwmSetWindowAttribute(hwnd(), 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &darkTitle, sizeof darkTitle);
    invalidate();
}

// ------------------------------------------------------------------ library

bool StudioApp::openLibrary(const std::string& folder, bool interactive) {
    commitFields();
    OpenResult r;
    auto lib = Library::open(folder, r);
    if (!r.ok) {
        if (interactive)
            cjui::messageBox(hwnd(), (L"That library couldn't be opened.\n\n" + w(r.error)).c_str(), L"NorthRay Writing Studio",
                        MB_OK | MB_ICONWARNING);
        libraryNote_ = w(r.error);
        return false;
    }
    lib_ = std::move(lib);
    changesAtBackup_ = 0;
    mirrorBackups();   // the backup made as it opened, copied to the backup folder too
    if (settings_.libraryFolder != folder) { settings_.lastBook.clear(); settings_.lastNode.clear(); settings_.lastInWriting = false; settings_.recentBooks.clear(); settings_.lastPlace = "{}"; }
    settings_.libraryFolder = folder;
    saveSettings();
    libraryNote_.clear();
    for (auto& n : r.notes)
        if (n.find("cloud-sync") != std::string::npos) libraryNote_ = w(n);
    view_ = View::Worlds;
    viewId_.clear();
    focus_ = {};
    ws_ = Workspace::Library;
    writingBook_.clear();
    currentNode_.clear();
    importPlan_.reset();
    editor_.setObjectsFolder(w(lib_->folder()) + L"\\objects");
    preview_.setObjectsFolder(w(lib_->folder()) + L"\\objects");
    pv_ = {};
    pb_ = {};
    wb_ = {};
    pl_ = {};
    rv_ = {};
    if (ws_ == Workspace::Preview || ws_ == Workspace::Typesetting || ws_ == Workspace::Publishing || ws_ == Workspace::Worldbuilding ||
        ws_ == Workspace::Planning || ws_ == Workspace::Review)
        ws_ = Workspace::Library;
    loadedFocus_ = {Focus::None, "-", ""};
    resetScroll();
    flash(r.created ? L"Created a new, empty library." : L"Library opened. A backup copy was made.", 5);
    tidyBibles();
    syncQueue_.clear();
    syncNote_.clear();
    syncConflicts_.clear();
    syncSkipped_.clear();
    syncFailed_.clear();
    syncChangesAt_.clear();
    syncTriedAt_.clear();
    syncAllSoon();   // worlds kept in GitHub: the other computers' changes
    invalidate();
    return true;
}

void StudioApp::chooseLibraryFolder() {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dlg->SetTitle(L"Choose a library folder (an existing library, or an empty folder for a new one)");
    std::string chosen;
    if (SUCCEEDED(dlg->Show(hwnd()))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { chosen = narrow(p); CoTaskMemFree(p); }
            item->Release();
        }
    }
    dlg->Release();
    if (chosen.empty()) return;
    const std::wstring wc = w(chosen);
    const bool hasLibrary = GetFileAttributesW((wc + L"\\library.db").c_str()) != INVALID_FILE_ATTRIBUTES;
    if (!hasLibrary) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((wc + L"\\*").c_str(), &fd);
        int entries = 0;
        if (h != INVALID_HANDLE_VALUE) {
            do { if (wcscmp(fd.cFileName, L".") && wcscmp(fd.cFileName, L"..")) ++entries; } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        if (entries > 0) {
            const std::wstring q = L"There's no library in that folder, and it already has other files in it.\n\n"
                                   L"Create a new library there anyway? It'll add library.db, objects and backups next to them.";
            if (cjui::messageBox(hwnd(), q.c_str(), L"New library", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
        }
    }
    openLibrary(chosen, true);
}

void StudioApp::exportLibrary() {
    if (!lib_) return;
    commitFields();
    IFileSaveDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    COMDLG_FILTERSPEC spec[] = {{L"Library export (JSON)", L"*.json"}};
    dlg->SetFileTypes(1, spec);
    dlg->SetDefaultExtension(L"json");
    dlg->SetFileName(L"Writing Studio library.json");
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
    std::string err;
    if (lib_->exportJson(path, err)) flash(L"Exported the library structure and book details.", 6);
    else cjui::messageBox(hwnd(), w("The export couldn't be written.\n\n" + err).c_str(), L"Export library", MB_OK | MB_ICONWARNING);
}

void StudioApp::backupNow() {
    if (!lib_) return;
    commitFields();
    std::string err;
    if (lib_->backup(err)) {
        changesAtBackup_ = lib_->changesMade();
        mirrorBackups();
        flash(settings_.backupFolder.empty() ? L"Backup made in the library's backups folder."
                                             : L"Backup made in the library's backups folder and copied to your backup folder.", 5);
    }
    else cjui::messageBox(hwnd(), w("The backup couldn't be made.\n\n" + err).c_str(), L"Back up", MB_OK | MB_ICONWARNING);
}

// Every 30 minutes, a backup if anything has changed since the last one (kept: the newest 20).
void StudioApp::backupTick() {
    if (!lib_) return;
    const long long now = lib_->changesMade();
    if (now == changesAtBackup_) return;
    commitFields();
    std::string err;
    if (lib_->backup(err, 20)) {
        changesAtBackup_ = now;
        mirrorBackups();
    }
}

// Copies backups the backup folder doesn't have yet into <folder>\<library name> backups, keeping the newest 20 there.
void StudioApp::mirrorBackups() {
    if (!lib_ || settings_.backupFolder.empty()) return;
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path from = fs::path(w(lib_->folder())) / L"backups";
    std::wstring name = fs::path(w(lib_->folder())).filename().wstring();
    if (name.empty()) name = L"Library";
    const fs::path to = fs::path(w(settings_.backupFolder)) / (name + L" backups");
    if (!fs::is_directory(fs::path(w(settings_.backupFolder)), ec)) {
        flash(L"Your backup folder isn't available (is the drive connected?), so this backup is only in the library folder.", 8);
        return;
    }
    fs::create_directories(to, ec);
    for (auto& e : fs::directory_iterator(from, ec)) {
        if (e.path().extension() != L".db") continue;
        const fs::path target = to / e.path().filename();
        if (fs::exists(target, ec)) continue;
        // Copied under a temporary name first, so a half-copied file never looks like a backup.
        const fs::path tmp = target.wstring() + L".part";
        if (fs::copy_file(e.path(), tmp, fs::copy_options::overwrite_existing, ec)) fs::rename(tmp, target, ec);
        else fs::remove(tmp, ec);
    }
    std::vector<fs::path> all;
    for (auto& e : fs::directory_iterator(to, ec))
        if (e.path().extension() == L".db" && e.path().filename().wstring().rfind(L"library-", 0) == 0) all.push_back(e.path());
    std::sort(all.begin(), all.end());
    while (all.size() > 20) { fs::remove(all.front(), ec); all.erase(all.begin()); }
}

void StudioApp::chooseBackupFolder() {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(L"Choose a folder to keep copies of your backups in");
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
    if (lib_ && w(path).rfind(w(lib_->folder()), 0) == 0) {
        flash(L"Choose a folder outside the library, so the copies are safe if the library folder is lost.", 8);
        return;
    }
    settings_.backupFolder = path;
    saveSettings();
    mirrorBackups();
    flash(L"Backups will also be copied to that folder.", 5);
}

// ------------------------------------------------------------------- menus

// Keyboard shortcuts. There's no menu bar: every command has a place in the
// window itself, and the Settings page lists these shortcuts.
void StudioApp::buildMenu() {
    ACCEL acc[] = {
        {FCONTROL | FVIRTKEY, 'N', CmdNewBook},
        {FCONTROL | FSHIFT | FVIRTKEY, 'N', CmdNewSeries},
        {FCONTROL | FSHIFT | FVIRTKEY, 'W', CmdNewWorld},
        {FCONTROL | FVIRTKEY, 'O', CmdOpenLibrary},
        {FCONTROL | FVIRTKEY, 'E', CmdExport},
        {FCONTROL | FSHIFT | FVIRTKEY, 'I', CmdImport},
        {FCONTROL | FVIRTKEY, 'W', CmdWriting},
        {FVIRTKEY, VK_F4, CmdPanel},
        {FVIRTKEY, VK_F3, CmdSide},
        {FCONTROL | FSHIFT | FVIRTKEY, '1', CmdGallery},
        {FCONTROL | FSHIFT | FVIRTKEY, '2', CmdList},
        {FCONTROL | FVIRTKEY, '1', CmdTab0}, {FCONTROL | FVIRTKEY, '2', CmdTab0 + 1}, {FCONTROL | FVIRTKEY, '3', CmdTab0 + 2},
        {FCONTROL | FVIRTKEY, '4', CmdTab0 + 3}, {FCONTROL | FVIRTKEY, '5', CmdTab0 + 4}, {FCONTROL | FVIRTKEY, '6', CmdTab0 + 5},
        {FCONTROL | FVIRTKEY, '7', CmdTab0 + 6}, {FCONTROL | FVIRTKEY, '8', CmdTab0 + 7},
        {FCONTROL | FVIRTKEY, VK_UP, WPrev},
        {FCONTROL | FVIRTKEY, VK_DOWN, WNext},
        {FCONTROL | FVIRTKEY, VK_OEM_COMMA, CmdSettings},
        {FCONTROL | FVIRTKEY, 'K', CmdJump},            // 0.35: go to any chapter, scene or bible entry
        {FCONTROL | FVIRTKEY, VK_OEM_2, CmdShortcuts},  // Ctrl+/: the keyboard shortcuts
    };
    accel_ = CreateAcceleratorTableW(acc, (int)std::size(acc));
}

static std::wstring groupedNumber(std::int64_t n) {
    std::wstring s = std::to_wstring(n < 0 ? -n : n), out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i && (s.size() - i) % 3 == 0) out += L',';
        out += s[i];
    }
    return (n < 0 ? L"-" : L"") + out;
}

// Ctrl+K (0.35): every chapter and scene of the book you're in, its bible's entries and the other books, in one
// searchable list; type a few letters of a name and press Enter.
void StudioApp::quickJump() {
    if (!lib_) return;
    using cjui::MenuItem;
    Id bookId = ws_ == Workspace::Writing && lib_->book(writingBook_) ? writingBook_ : focus_.kind == Focus::Book ? focus_.id
              : view_ == View::Book ? viewId_ : settings_.lastBook;
    const Book* book = lib_->book(bookId);
    if (book && book->deleted) book = nullptr;
    std::vector<MenuItem> items;
    struct Target { int kind; Id id; };   // 0 chapter or scene, 1 entry, 2 book
    std::vector<Target> targets;
    auto add = [&](const std::wstring& label, const std::wstring& right, int kind, const Id& id) {
        targets.push_back({kind, id});
        items.push_back(MenuItem::item(label, (UINT)targets.size(), right));
    };
    if (book) {
        items.push_back(MenuItem::heading(L"IN \u201C" + w(book->title) + L"\u201D"));
        for (const ManuscriptNode* n : lib_->manuscriptOf(book->id)) {
            int d = 0;
            for (const ManuscriptNode* p = n->parentId.empty() ? nullptr : lib_->node(n->parentId); p && d < 4;
                 p = p->parentId.empty() ? nullptr : lib_->node(p->parentId)) ++d;
            const std::int64_t words = n->kind == NodeKind::Scene ? n->wordCount : nodeTotalWords(n->id);
            add(std::wstring((size_t)d * 3, L' ') + nodeLabel(*n), words ? groupedNumber(words) + L" words" : L"", 0, n->id);
        }
        const auto entries = lib_->entriesOf(book->worldId, book->worldId.empty() ? book->id : Id{});
        if (!entries.empty()) {
            items.push_back(MenuItem::heading(L"THE BIBLE"));
            for (const Entry* e : entries) {
                std::wstring kind = w(e->kind);
                if (!kind.empty()) kind[0] = (wchar_t)towupper(kind[0]);
                add(w(e->name), kind, 1, e->id);
            }
        }
    }
    bool booksHeading = false;
    for (const Book* b : lib_->liveBooks()) {
        if (book && b->id == book->id) continue;
        if (!booksHeading) { items.push_back(MenuItem::heading(L"OTHER BOOKS")); booksHeading = true; }
        add(w(b->title), L"Open in Writing", 2, b->id);
    }
    if (targets.empty()) { flash(L"There's nothing to go to yet: add a book in the Library.", 5); return; }
    RECT rc;
    GetClientRect(hwnd(), &rc);
    const float s = gfx_.dpiScale();
    POINT pt{rc.right / 2 - (LONG)(220 * s), (LONG)(kTopH * s) + (LONG)(40 * s)};
    ClientToScreen(hwnd(), &pt);
    const UINT ch = cjui::showMenu(hwnd(), items, pt, pal_);
    if (ch < 1 || ch > targets.size()) return;
    const Target t = targets[ch - 1];
    if (t.kind == 0) {
        const ManuscriptNode* n = lib_->node(t.id);
        if (!n) return;
        if (ws_ != Workspace::Writing || writingBook_ != n->bookId) {
            currentNode_ = n->id;
            writingBook_ = n->bookId;
            openWriting(n->bookId);
        }
        selectNode(n->id, true);
    } else if (t.kind == 1) {
        if (const Entry* e = lib_->entry(t.id); e && !e->deleted) {
            const Id id = e->id;
            openWorldbuilding(e->worldId, e->worldId.empty() ? e->bookId : Id{});
            openEntry(id);
        }
    } else {
        openWriting(t.id);
    }
    invalidate();
}

// Ctrl+/ (0.35): the keyboard shortcuts on one sheet (the same list as Settings), in a window of its own so it
// shows over the text. Esc, a click or switching away closes it.
namespace {
struct SheetData {
    std::vector<ShortcutGroup> groups;
    COLORREF paper, ink, muted, rule, accent;
    float scale = 1;
};
COLORREF toRef(const cjui::Color& c) {
    auto b = [](float v) { return (BYTE)std::clamp((int)std::lround(v * 255), 0, 255); };
    return RGB(b(c.r), b(c.g), b(c.b));
}
LRESULT CALLBACK sheetProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    auto* d = reinterpret_cast<SheetData*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    switch (msg) {
        case WM_KEYDOWN:
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN: DestroyWindow(h); return 0;
        case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) DestroyWindow(h); return 0;
        case WM_NCDESTROY: delete d; SetWindowLongPtrW(h, GWLP_USERDATA, 0); break;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT rc;
            GetClientRect(h, &rc);
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
            HGDIOBJ oldBmp = SelectObject(mem, bmp);
            if (d) {
                const float s = d->scale;
                auto px = [&](float v) { return (int)std::lround(v * s); };
                HBRUSH bg = CreateSolidBrush(d->paper);
                FillRect(mem, &rc, bg);
                DeleteObject(bg);
                HBRUSH edge = CreateSolidBrush(d->rule);
                FrameRect(mem, &rc, edge);
                DeleteObject(edge);
                auto font = [&](int size, int weight) {
                    return CreateFontW(-px((float)size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
                };
                HFONT title = font(20, FW_SEMIBOLD), head = font(13, FW_SEMIBOLD), body = font(12, FW_NORMAL), keyf = font(12, FW_SEMIBOLD);
                SetBkMode(mem, TRANSPARENT);
                HGDIOBJ oldFont = SelectObject(mem, title);
                SetTextColor(mem, d->ink);
                RECT tr{px(28), px(20), rc.right - px(28), px(52)};
                DrawTextW(mem, L"Keyboard shortcuts", -1, &tr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
                SelectObject(mem, body);
                SetTextColor(mem, d->muted);
                RECT hint{px(28), px(22), rc.right - px(28), px(50)};
                DrawTextW(mem, L"Esc or a click closes this", -1, &hint, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
                // Three columns, groups flowing down them.
                const int cols = 3, gap = px(28);
                const int colW = (rc.right - px(56) - gap * (cols - 1)) / cols;
                int col = 0, y = px(66);
                const int bottom = rc.bottom - px(20), line = px(21);
                for (const auto& [name, keys] : d->groups) {
                    const int need = px(26) + (int)keys.size() * line;
                    if (y + need > bottom && y > px(66) && col < cols - 1) { ++col; y = px(66); }
                    const int x = px(28) + col * (colW + gap);
                    SelectObject(mem, head);
                    SetTextColor(mem, d->accent);
                    RECT gr{x, y, x + colW, y + px(20)};
                    DrawTextW(mem, name.c_str(), -1, &gr, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
                    y += px(26);
                    for (const auto& [k, what] : keys) {
                        SelectObject(mem, keyf);
                        SetTextColor(mem, d->ink);
                        const int kw = (int)(colW * 0.42f);
                        RECT kr{x, y, x + kw - px(8), y + line};
                        DrawTextW(mem, k.c_str(), -1, &kr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                        SelectObject(mem, body);
                        SetTextColor(mem, d->muted);
                        RECT wr{x + kw, y, x + colW, y + line};
                        DrawTextW(mem, what.c_str(), -1, &wr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                        y += line;
                    }
                    y += px(14);
                }
                SelectObject(mem, oldFont);
                for (HFONT f : {title, head, body, keyf}) DeleteObject(f);
            }
            BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, oldBmp);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(h, &ps);
            return 0;
        }
        default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
}  // namespace

void StudioApp::showShortcuts() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = sheetProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"NorthRayStudioShortcuts";
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        RegisterClassW(&wc);
        registered = true;
    }
    auto* d = new SheetData;
    d->groups = shortcutGroups();
    d->paper = toRef(pal_.surface);
    d->ink = toRef(pal_.ink);
    d->muted = toRef(pal_.inkMuted);
    d->rule = toRef(pal_.rule);
    d->accent = toRef(pal_.ribbon);
    d->scale = gfx_.dpiScale();
    RECT wr;
    GetWindowRect(hwnd(), &wr);
    const int w = std::min((int)std::lround(980 * d->scale), (int)(wr.right - wr.left) - 40);
    const int h = std::min((int)std::lround(560 * d->scale), (int)(wr.bottom - wr.top) - 40);
    HWND sheet = CreateWindowExW(WS_EX_TOOLWINDOW, L"NorthRayStudioShortcuts", L"Keyboard shortcuts", WS_POPUP,
                                 wr.left + (wr.right - wr.left - w) / 2, wr.top + (wr.bottom - wr.top - h) / 2, w, h, hwnd(), nullptr,
                                 GetModuleHandleW(nullptr), nullptr);
    if (!sheet) { delete d; return; }
    SetWindowLongPtrW(sheet, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(d));
    HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, h + 1, (int)(18 * d->scale), (int)(18 * d->scale));
    SetWindowRgn(sheet, rgn, TRUE);
    ShowWindow(sheet, SW_SHOW);
    SetForegroundWindow(sheet);
    SetFocus(sheet);
}

// Writing with no book chosen (0.48.5): back into the book last written in, else the book changed most recently.
void StudioApp::openLastWriting() {
    Id b;
    if (const Book* lb = lib_ ? lib_->book(settings_.lastBook) : nullptr; lb && !lb->deleted) b = lb->id;
    else if (lib_) {
        Time newest = 0;
        for (const Book* x : lib_->liveBooks()) if (x->modified >= newest) { newest = x->modified; b = x->id; }
    }
    if (b.empty()) flash(L"Make a book in the Library first, then open Writing.", 5);
    else openWriting(b);
}

void StudioApp::command(int id) {
    if (!lib_ && id != CmdOpenLibrary && id != CmdExit && id != CmdAbout && id != CmdShortcuts) return;
    if (id >= CmdTab0 && id < CmdTab0 + 8) {
        commitFields();
        openTab(id - CmdTab0);
        invalidate();
        return;
    }
    if (id >= 5000 && id < 6000) {
        // From the menu while the Library is showing: Ctrl+Up / Ctrl+Down mean nothing there.
        if ((id == WPrev || id == WNext) && ws_ != Workspace::Writing) return;
        writingCommand(id);
        return;
    }
    auto currentBook = [&]() -> Id {
        if (ws_ == Workspace::Writing && lib_->book(writingBook_)) return writingBook_;
        if (focus_.kind == Focus::Book) return focus_.id;
        if (view_ == View::Book) return viewId_;
        return {};
    };
    switch (id) {
        case CmdImport: startImport({}); break;
        case CmdImportInto: {
            const Id b = currentBook();
            if (b.empty()) flash(L"Select a book first, or use Import a book to make a new one.", 6);
            else startImport(b);
            break;
        }
        case CmdWriting: {
            const Id b = currentBook();
            if (b.empty()) openLastWriting(); else openWriting(b);
            break;
        }
        case CmdNewWorld: newWorld(); break;
        case CmdNewSeries:
            newSeries(view_ == View::World ? viewId_ : view_ == View::Series && lib_->seriesById(viewId_) ? lib_->seriesById(viewId_)->worldId : Id{});
            break;
        case CmdNewBook:
            if (view_ == View::Series) newBook({}, viewId_);
            else newBook(view_ == View::World ? viewId_ : Id{}, {});
            break;
        case CmdOpenLibrary: chooseLibraryFolder(); break;
        case CmdShowFolder: ShellExecuteW(hwnd(), L"open", w(lib_->folder()).c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
        case CmdExport: exportLibrary(); break;
        case CmdBackup: backupNow(); break;
        case CmdExit: PostMessageW(hwnd(), WM_CLOSE, 0, 0); break;
        case CmdRename: renameFocused(); break;
        case CmdTrash: trashFocused(); break;
        case CmdUndoTrash: undoTrash(); break;
        case CmdEmptyTrash: emptyTrash(); break;
        case CmdGallery: settings_.gallery = true; saveSettings(); break;
        case CmdList: settings_.gallery = false; saveSettings(); break;
        case CmdPanel:   // in Writing, the chapter's details (0.70)
            if (ws_ == Workspace::Writing) settings_.writingDetails = !settings_.writingDetails;
            else settings_.showPanel = !settings_.showPanel;
            saveSettings();
            break;
        case CmdSide: toggleOutline(); break;
        case CmdThemeSystem: settings_.theme = 0; saveSettings(); applyTheme(); break;
        case CmdThemeLight: settings_.theme = 1; saveSettings(); applyTheme(); break;
        case CmdThemeDark: settings_.theme = 2; saveSettings(); applyTheme(); break;
        case CmdAbout: showAbout(); break;
        case CmdSettings: openSettings(); break;
        case CmdJump: focusTopSearch(); return;   // the search box in the top bar (0.64)
        case CmdShortcuts: showShortcuts(); break;
        case CmdFormatDoc: {
            const std::wstring t = L"Your library is a folder:\n\n" + (lib_ ? w(lib_->folder()) : std::wstring(L"(none open)")) +
                L"\n\n- library.db holds your worlds, series and books (SQLite; every change is saved at once and can't be half-written).\n"
                L"- objects holds covers and images, each stored once.\n"
                L"- backups holds a full copy made every time the library opens (the newest 10).\n\n"
                L"Keep the folder out of OneDrive or Dropbox while the Studio is open. Use Export on the Settings page for a portable copy.";
            cjui::messageBox(hwnd(), t.c_str(), L"Where my work is stored", MB_OK | MB_ICONINFORMATION);
            break;
        }
    }
    invalidate();
}

void StudioApp::openSettings() {
    commitFields();
    if (ws_ == Workspace::Import) cancelImport();
    ws_ = Workspace::Library;
    goTo(View::Settings);
}

void StudioApp::showAbout() {
    const std::wstring t = L"NorthRay Writing Studio " CJ_VERSION_WSTR L"\n"
                           L"Developed by the " CJ_DEVELOPER_WSTR L" project.\n\n"
                           L"For writing and publishing books: the Author Library (worlds, series and books), the manuscript editor "
                           L"with saved versions and comments, planning, worldbuilding, review, typesetting, print and ebook previews, "
                           L"and print-ready PDF and EPUB files. Imports EPUB, Word, OpenDocument, web pages, Markdown and text "
                           L"(PDF importing is experimental).\n\n"
                           L"No account or subscription is needed; your work stays on this PC.\n\n"
                           L"Uses SQLite (public domain), ProseMirror (MIT), miniz (MIT), PDFium (BSD/Apache), HarfBuzz (MIT), FreeType "
                           L"(FreeType Licence), stb_image and stb_image_write (public domain), hyph-utf8 hyphenation patterns, the Crimson "
                           L"Text and Gentium Book fonts (SIL Open Font License) and Microsoft Edge WebView2. Licences are in the licenses "
                           L"folder next to the program.";
    cjui::messageBox(hwnd(), t.c_str(), L"About NorthRay Writing Studio", MB_OK | MB_ICONINFORMATION);
}

// ------------------------------------------------------------- navigation

void StudioApp::goTo(View v, const Id& id) {
    commitFields();
    view_ = v;
    viewId_ = id;
    resetScroll();
    panelScroll_ = 0;
    switch (v) {
        case View::World: setFocus({Focus::World, id, {}}); break;
        case View::Series: setFocus({Focus::Series, id, {}}); break;
        case View::Book: setFocus({Focus::Book, id, {}}); break;
        default: setFocus({}); break;
    }
    invalidate();
}

void StudioApp::setFocus(const Focus& f) {
    if (f == focus_) return;
    commitFields();
    focus_ = f;
    panelScroll_ = 0;
    invalidate();
}

// ---------------------------------------------------------------- creating

void StudioApp::newWorld() {
    const Id id = lib_->createWorld("New world");
    if (id.empty()) { flash(w("Couldn't create the world: " + lib_->lastError()), 8); return; }
    goTo(View::World, id);
    renameFocused();
}

void StudioApp::newSeries(const Id& worldId) {
    const Id id = lib_->createSeries("New series", worldId);
    if (id.empty()) { flash(w("Couldn't create the series: " + lib_->lastError()), 8); return; }
    goTo(View::Series, id);
    renameFocused();
}

void StudioApp::newBook(const Id& worldId, const Id& seriesId) {
    const Id id = lib_->createBook("Untitled book", worldId, seriesId);
    if (id.empty()) { flash(w("Couldn't create the book: " + lib_->lastError()), 8); return; }
    {   // (0.190) a world one author writes: the new book is theirs
        Id world = worldId;
        if (world.empty() && !seriesId.empty()) if (const Series* s = lib_->seriesById(seriesId)) world = s->worldId;
        const std::string sole = studio::authors::soleAuthorOf(studio::authors::profiles(*lib_), world);
        if (!sole.empty()) studio::authors::setProfile(*lib_, id, sole);
    }
    setFocus({Focus::Book, id, seriesId});
    renameFocused();
}

void StudioApp::renameFocused() {
    if (focus_.kind == Focus::None) return;
    settings_.showPanel = true;
    loadFields();
    invalidate();
    UpdateWindow(hwnd());  // lays the field out before focusing it
    SetFocus(fields_[FName]);
    SendMessageW(fields_[FName], EM_SETSEL, 0, -1);
}

void StudioApp::trashFocused() {
    if (focus_.kind == Focus::None) return;
    if (focus_.kind == Focus::Node) { writingCommand(5006 /* WTrash */); return; }
    if (focus_.kind == Focus::Comment) { deleteComment(focus_.id); return; }
    if (focus_.kind == Focus::Picture) {
        if (pic_.pos >= 0 && editor_.ready()) editor_.send(json{{"type", "removePicture"}, {"pos", pic_.pos}}.dump());
        return;
    }
    if (focus_.kind == Focus::Artwork) {
        const Artwork* a = lib_->artwork(focus_.id);
        if (!a) return;
        commitFields();   // at once, with Undo (0.64): chapters using it keep showing it
        const std::wstring name = w(a->name);
        if (!lib_->trashArtwork(focus_.id)) { flash(L"Couldn't move that to the Trash.", 6); return; }
        recentlyTrashed_.push_back(focus_.id);
        setFocus({});
        flashUndo(L"Moved “" + name + L"” to the Trash.", [this] { undoTrash(); });
        return;
    }
    commitFields();
    bool ok = false;
    std::wstring what;
    if (focus_.kind == Focus::Book) {
        if (const Book* b = lib_->book(focus_.id)) what = w(b->title);
        ok = lib_->trashBook(focus_.id);
    } else if (focus_.kind == Focus::Series) {
        if (const Series* s = lib_->seriesById(focus_.id)) what = w(s->name);
        ok = lib_->trashSeries(focus_.id);
    } else if (focus_.kind == Focus::World) {
        if (const World* x = lib_->world(focus_.id)) what = w(x->name);
        ok = lib_->trashWorld(focus_.id);
    }
    if (!ok) { flash(L"Couldn't move that to the Trash.", 6); return; }
    recentlyTrashed_.push_back(focus_.id);
    if ((view_ == View::World || view_ == View::Series || view_ == View::Book) && viewId_ == focus_.id) goTo(View::Worlds);
    else setFocus({});
    flashUndo(L"Moved “" + what + L"” to the Trash.", [this] { undoTrash(); });
}

void StudioApp::undoTrash() {
    if (recentlyTrashed_.empty()) return;
    const Id id = recentlyTrashed_.back();
    recentlyTrashed_.pop_back();
    std::wstring what;
    if (const Book* b = lib_->book(id)) what = w(b->title);
    else if (const Series* x = lib_->seriesById(id)) what = w(x->name);
    else if (const World* x = lib_->world(id)) what = w(x->name);
    else if (const Artwork* x = lib_->artwork(id)) what = w(x->name);
    lib_->restore(id);   // it's back where it was: no note needed
}

void StudioApp::emptyTrash() {
    const auto c = lib_->trashCounts();
    int pictures = 0;
    for (auto& a : lib_->artworks()) if (a.deleted) ++pictures;
    if (!c.worlds && !c.series && !c.books && !pictures) { flash(L"The Trash is already empty.", 4); return; }
    int booksGone = c.books;
    for (auto& b : lib_->books())
        if (!b.deleted && !b.worldId.empty()) {
            const World* x = lib_->world(b.worldId);
            if (x && x->deleted) ++booksGone;
        }
    const std::wstring q = L"Permanently delete everything in the Trash?\n\n" + std::to_wstring(c.worlds) + L" world(s), " +
                           std::to_wstring(c.series) + L" series and " + std::to_wstring(booksGone) +
                           L" book(s), including books inside deleted worlds" +
                           (pictures ? L", and " + std::to_wstring(pictures) + L" picture(s) from the artwork library" : std::wstring()) +
                           L".\n\nThis can't be undone. "
                           L"(The library's backups folder still has copies from earlier sessions.)";
    if (cjui::messageBox(hwnd(), q.c_str(), L"Empty Trash", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
    commitFields();
    if (lib_->emptyTrash()) { recentlyTrashed_.clear(); setFocus({}); flash(L"The Trash was emptied.", 5); }
    else flash(w("Couldn't empty the Trash: " + lib_->lastError()), 8);
}

// ------------------------------------------------------------------ images

void StudioApp::chooseImage(Focus::Kind kind, const Id& id, int which) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    COMDLG_FILTERSPEC spec[] = {{L"Images", L"*.png;*.jpg;*.jpeg;*.gif;*.bmp;*.tif;*.tiff;*.webp"}};
    dlg->SetFileTypes(1, spec);
    std::wstring path;
    if (SUCCEEDED(dlg->Show(hwnd()))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { path = p; CoTaskMemFree(p); }
            item->Release();
        }
    }
    dlg->Release();
    if (path.empty()) return;
    std::string bytes;
    if (!readText(path, bytes) || bytes.empty()) { flash(L"That image couldn't be read.", 6); return; }
    if (bytes.size() > 200u * 1024 * 1024) { flash(L"That image is over 200 MB, which is too large.", 8); return; }
    // The original file stays where it is; the library keeps its own copy.
    const std::string hash = lib_->storeBlob(bytes);
    if (hash.empty()) { flash(w("Couldn't store the image: " + lib_->lastError()), 8); return; }
    if (gfx_.imageSize(w(lib_->blobPath(hash))).first == 0) {
        flash(L"Windows couldn't read that file as an image.", 8);
        return;
    }
    commitFields();
    if (kind == Focus::Book) {
        if (const Book* b = lib_->book(id)) { Book x = *b; x.coverBlob = hash; lib_->updateBook(x); }
    } else if (kind == Focus::Series) {
        if (const Series* s = lib_->seriesById(id)) { Series x = *s; (which ? x.logoBlob : x.coverBlob) = hash; lib_->updateSeries(x); }
    } else if (kind == Focus::World) {
        if (const World* s = lib_->world(id)) { World x = *s; (which ? x.logoBlob : x.bannerBlob) = hash; lib_->updateWorld(x); }
    } else if (kind == Focus::Entry) {
        if (const Entry* s = lib_->entry(id)) { Entry x = *s; x.imageBlob = hash; lib_->updateEntry(x); }
    } else if (kind == Focus::Author) {   // (0.190) the author's photo
        auto list = studio::authors::profiles(*lib_);
        for (auto& p : list) if (p.id == id) p.photoBlob = hash;
        studio::authors::saveProfiles(*lib_, list);
    }
    const auto [pw, ph] = gfx_.imageSize(w(lib_->blobPath(hash)));
    flash(L"Image added (" + std::to_wstring(pw) + L" × " + std::to_wstring(ph) + L" px).", 5);
    invalidate();
}

// -------------------------------------------------------------- moving

void StudioApp::moveBookTo(const Id& bookId, const Id& worldId) {
    const Book* b = lib_->book(bookId);
    if (!b || b->worldId == worldId) return;
    const auto lost = lib_->seriesLostByMove(bookId, worldId);
    if (!lost.empty()) {
        std::wstring names;
        for (auto* s : lost) names += L"\n  • " + w(s->name);
        const std::wstring q = L"“" + w(b->title) + L"” will leave these series, which belong to its current world:" + names +
                               L"\n\nThe book itself and everything in it are kept. Move it?";
        if (cjui::messageBox(hwnd(), q.c_str(), L"Move book", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    }
    commitFields();
    if (lib_->moveBookToWorld(bookId, worldId)) {
        const World* x = lib_->world(worldId);
        (void)x;   // it's shown where it went: no note (0.64)
    } else {
        flash(w("Couldn't move it: " + lib_->lastError()), 8);
    }
}

void StudioApp::addToSeries(const Id& bookId, const Id& seriesId) {
    const Book* b = lib_->book(bookId);
    const Series* s = lib_->seriesById(seriesId);
    if (!b || !s) return;
    if (!s->worldId.empty() && s->worldId != b->worldId) {
        const auto lost = lib_->seriesLostByMove(bookId, s->worldId);
        if (!lost.empty()) {
            const World* x = lib_->world(s->worldId);
            std::wstring names;
            for (auto* l : lost) names += L"\n  • " + w(l->name);
            const std::wstring q = L"Adding it to “" + w(s->name) + L"” moves the book into " + (x ? w(x->name) : L"") +
                                   L", so it leaves:" + names + L"\n\nContinue?";
            if (cjui::messageBox(hwnd(), q.c_str(), L"Add to series", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
        }
    }
    commitFields();
    if (lib_->addBookToSeries(bookId, seriesId)) {}
    else flash(w("Couldn't add it: " + lib_->lastError()), 8);
}

void StudioApp::moveSeriesTo(const Id& seriesId, const Id& worldId) {
    const Series* s = lib_->seriesById(seriesId);
    if (!s || s->worldId == worldId) return;
    int books = 0;
    for (auto* b : lib_->booksInSeries(seriesId)) if (b->worldId == s->worldId) ++books;
    const World* x = lib_->world(worldId);
    const std::wstring q = L"Move “" + w(s->name) + L"” to " + (x ? w(x->name) : std::wstring(L"no world")) + L"?\n\n" +
                           std::to_wstring(books) + L" book(s) in it move too. Books that are also in other series of the old world leave those series.";
    if (cjui::messageBox(hwnd(), q.c_str(), L"Move series", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    commitFields();
    if (lib_->moveSeriesToWorld(seriesId, worldId)) {}
    else flash(w("Couldn't move it: " + lib_->lastError()), 8);
}

// ------------------------------------------------------------ context menus

void StudioApp::contextMenuFor(const std::string& hitId, float x, float y) {
    if (!lib_) return;
    if (hitId.rfind("tbar:", 0) == 0) {   // a toolbar's tool (0.100): pin, hide, move, group; the bar itself
        const size_t c = hitId.find(':', 5);
        if (c == std::string::npos) return;
        const std::string bar = hitId.substr(5, c - 5), tool = hitId.substr(c + 1);
        showTools(toolBarMenu(bar, tool.rfind('#', 0) == 0 ? std::string() : tool), x, y);
        return;
    }
    if (hitId.rfind("node:", 0) == 0) { nodeContextMenu(hitId.substr(5)); return; }
    if (hitId.rfind("scene:", 0) == 0) {   // an outline scene row (0.109): name it
        const std::string rest = hitId.substr(6);
        const size_t colon = rest.rfind(':');
        if (colon != std::string::npos) {
            const Id chapter = rest.substr(0, colon);
            const int number = std::atoi(rest.c_str() + colon + 1);
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, MF_STRING, 1, L"Name this scene\u2026");
            AppendMenuW(m, MF_STRING, 2, L"Go to it");
            POINT pt;
            GetCursorPos(&pt);
            const int cmd = (int)cjui::trackMenu(m, pt, hwnd());
            DestroyMenu(m);
            if (cmd == 1) nameSceneUi(chapter, number);
            else if (cmd == 2) {
                if (chapter != currentNode_) { selectNode(chapter); pendingScene_ = number; }
                else if (editor_.ready()) editor_.send(json{{"type", "goToScene"}, {"scene", number}}.dump());
            }
        }
        return;
    }
    if (hitId.rfind("wb:card:", 0) == 0) { entryKindMenu(hitId.substr(8)); return; }
    if (hitId.rfind("wb:sw:", 0) == 0) { paletteSwatchMenu(wb_.entry, (size_t)std::atoi(hitId.c_str() + 6)); return; }   // a palette colour (0.149)
    if (hitId.rfind("wb:tree:", 0) == 0) { entryKindMenu(hitId.substr(8)); return; }
    // A corkboard card: whichever of its page and its details a click doesn't open (0.90).
    if (hitId.rfind("pl:card:", 0) == 0) {
        const std::string id = hitId.substr(8, hitId.find('|') == std::string::npos ? std::string::npos : hitId.find('|') - 8);
        cardOtherClick(id);
        return;
    }
    // Someone on a chapter's page: take them out of who's there.
    if (hitId.rfind("plp:cast:", 0) == 0) {
        const std::string eid = hitId.substr(9);
        const Entry* e = lib_->entry(eid);
        std::vector<cjui::MenuItem> items{cjui::MenuItem::item(L"Open their page", 1),
                                          cjui::MenuItem::item(L"Take " + widen(e ? e->name : std::string("them")) + L" out of this chapter", 2)};
        POINT pt;
        GetCursorPos(&pt);
        const UINT c = cjui::showMenu(hwnd(), items, pt, pal_);
        if (c == 1 && e) { commitFields(); openWorldbuilding(e->worldId, e->bookId); openEntry(eid); }
        else if (c == 2) {
            auto all = studio::plan::nodeCast(*lib_, pl_.book);
            auto v = all[pl_.page];
            v.erase(std::remove(v.begin(), v.end(), eid), v.end());
            commitFields();
            studio::plan::setNodeCast(*lib_, pl_.book, pl_.page, v);
            invalidate();
        }
        return;
    }
    auto idAfter = [&](const std::string& prefix) -> std::string {
        if (hitId.rfind(prefix, 0) != 0) return {};
        std::string rest = hitId.substr(prefix.size());
        return rest.substr(0, rest.find_first_of("|@"));
    };
    auto contextSeries = [&]() -> std::string {
        const size_t bar = hitId.find('|');
        if (bar == std::string::npos) return std::string{};
        const size_t at = hitId.find('@', bar);
        return hitId.substr(bar + 1, at == std::string::npos ? std::string::npos : at - bar - 1);
    };
    const auto worlds = lib_->liveWorlds();
    std::vector<const Series*> allSeries;
    for (auto& s : lib_->series()) if (lib_->seriesVisible(s)) allSeries.push_back(&s);

    HMENU m = CreatePopupMenu();
    Id bookId = idAfter("book:"), seriesId = idAfter("series:"), worldId = idAfter("world:");
    if (bookId.empty()) bookId = idAfter("side:book:");
    if (seriesId.empty()) seriesId = idAfter("side:series:");
    if (worldId.empty()) worldId = idAfter("side:world:");
    const std::string inSeries = contextSeries();

    if (!bookId.empty() && lib_->book(bookId)) {
        setFocus({Focus::Book, bookId, inSeries});
        const Book* b = lib_->book(bookId);
        AppendMenuW(m, MF_STRING, CmdOpenBook, L"&Open book page");
        AppendMenuW(m, MF_STRING, CmdRename, L"&Rename\tF2");
        HMENU addS = CreatePopupMenu();
        for (size_t i = 0; i < allSeries.size(); ++i) {
            const World* x = allSeries[i]->worldId.empty() ? nullptr : lib_->world(allSeries[i]->worldId);
            const bool already = lib_->membership(allSeries[i]->id, bookId) != nullptr;
            AppendMenuW(addS, MF_STRING | (already ? MF_CHECKED | MF_GRAYED : 0), CmdAddSeriesBase + (UINT)i,
                        (w(allSeries[i]->name) + (x ? L"  (" + w(x->name) + L")" : L"")).c_str());
        }
        if (allSeries.empty()) AppendMenuW(addS, MF_STRING | MF_GRAYED, 0, L"No series yet");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)addS, L"&Add to series");
        if (!inSeries.empty()) AppendMenuW(m, MF_STRING, CmdRemoveFromSeries, L"Remove from &this series");
        if (!lib_->seriesOfBook(bookId).empty()) AppendMenuW(m, MF_STRING, CmdMakeStandalone, L"Make &standalone (leave every series)");
        HMENU mv = CreatePopupMenu();
        for (size_t i = 0; i < worlds.size(); ++i)
            AppendMenuW(mv, MF_STRING | (worlds[i]->id == b->worldId ? MF_CHECKED | MF_GRAYED : 0), CmdMoveWorldBase + (UINT)i,
                        w(worlds[i]->name).c_str());
        AppendMenuW(mv, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(mv, MF_STRING | (b->worldId.empty() ? MF_CHECKED | MF_GRAYED : 0), CmdMoveIndependent, L"Independent books (no world)");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)mv, L"Move to &world");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, CmdTrash, L"Move to &Trash\tDel");
    } else if (!seriesId.empty() && lib_->seriesById(seriesId)) {
        setFocus({Focus::Series, seriesId, {}});
        const Series* s = lib_->seriesById(seriesId);
        AppendMenuW(m, MF_STRING, CmdNewBookHere, L"New &book in this series");
        AppendMenuW(m, MF_STRING, CmdRename, L"&Rename\tF2");
        HMENU mv = CreatePopupMenu();
        for (size_t i = 0; i < worlds.size(); ++i)
            AppendMenuW(mv, MF_STRING | (worlds[i]->id == s->worldId ? MF_CHECKED | MF_GRAYED : 0), CmdSeriesWorldBase + (UINT)i,
                        w(worlds[i]->name).c_str());
        AppendMenuW(mv, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(mv, MF_STRING | (s->worldId.empty() ? MF_CHECKED | MF_GRAYED : 0), CmdSeriesWorldBase + 99, L"No world");
        AppendMenuW(m, MF_POPUP, (UINT_PTR)mv, L"Move to &world");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, CmdTrash, L"Move to &Trash (its books are kept)\tDel");
    } else if (!worldId.empty() && lib_->world(worldId)) {
        setFocus({Focus::World, worldId, {}});
        AppendMenuW(m, MF_STRING, CmdNewSeriesHere, L"New &series in this world");
        AppendMenuW(m, MF_STRING, CmdNewBookHere, L"New &book in this world");
        AppendMenuW(m, MF_STRING, CmdRename, L"&Rename\tF2");
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, CmdTrash, L"Move to &Trash\tDel");
    } else if (const std::string r = idAfter("trash:restore:"); !r.empty()) {
        AppendMenuW(m, MF_STRING, CmdRestore, L"&Restore");
    } else {
        DestroyMenu(m);
        return;
    }
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, hwnd());
    DestroyMenu(m);
    if (!cmd) return;
    if (cmd == CmdOpenBook) goTo(View::Book, bookId);
    else if (cmd == CmdRename) renameFocused();
    else if (cmd == CmdTrash) trashFocused();
    else if (cmd == CmdRemoveFromSeries) { commitFields(); lib_->removeBookFromSeries(bookId, inSeries); setFocus({Focus::Book, bookId, {}}); }
    else if (cmd == CmdMakeStandalone) { commitFields(); lib_->makeStandalone(bookId); flash(L"It's now a standalone book.", 4); }
    else if (cmd >= CmdAddSeriesBase && cmd < CmdAddSeriesBase + (int)allSeries.size()) addToSeries(bookId, allSeries[cmd - CmdAddSeriesBase]->id);
    else if (cmd == CmdMoveIndependent) moveBookTo(bookId, {});
    else if (cmd >= CmdMoveWorldBase && cmd < CmdMoveWorldBase + (int)worlds.size()) moveBookTo(bookId, worlds[cmd - CmdMoveWorldBase]->id);
    else if (cmd == CmdSeriesWorldBase + 99) moveSeriesTo(seriesId, {});
    else if (cmd >= CmdSeriesWorldBase && cmd < CmdSeriesWorldBase + (int)worlds.size()) moveSeriesTo(seriesId, worlds[cmd - CmdSeriesWorldBase]->id);
    else if (cmd == CmdNewBookHere) { if (!seriesId.empty()) newBook({}, seriesId); else newBook(worldId, {}); }
    else if (cmd == CmdNewSeriesHere) newSeries(worldId);
    else if (cmd == CmdRestore) { lib_->restore(idAfter("trash:restore:")); }
    invalidate();
}

void StudioApp::popupStatusMenu() {
    if (focus_.kind != Focus::Book && focus_.kind != Focus::Series) return;
    HMENU m = CreatePopupMenu();
    if (focus_.kind == Focus::Book) {
        const Book* b = lib_->book(focus_.id);
        for (int i = 0; i <= (int)BookStatus::OnHold; ++i)
            AppendMenuW(m, MF_STRING | (b && (int)b->status == i ? MF_CHECKED : 0), CmdStatusBase + i, w(label((BookStatus)i)).c_str());
    } else {
        const Series* s = lib_->seriesById(focus_.id);
        for (int i = 0; i <= (int)SeriesStatus::OnHold; ++i)
            AppendMenuW(m, MF_STRING | (s && (int)s->status == i ? MF_CHECKED : 0), CmdStatusBase + i, w(label((SeriesStatus)i)).c_str());
    }
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, hwnd());
    DestroyMenu(m);
    if (cmd < CmdStatusBase) return;
    commitFields();
    if (focus_.kind == Focus::Book) {
        if (const Book* b = lib_->book(focus_.id)) { Book x = *b; x.status = (BookStatus)(cmd - CmdStatusBase); lib_->updateBook(x); }
    } else if (const Series* s = lib_->seriesById(focus_.id)) {
        Series x = *s;
        x.status = (SeriesStatus)(cmd - CmdStatusBase);
        lib_->updateSeries(x);
    }
    invalidate();
}

void StudioApp::popupSortMenu(float, float) {
    static const wchar_t* names[] = {L"Title", L"Series order", L"Author or pen name", L"Status", L"Recently changed"};
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < 5; ++i) AppendMenuW(m, MF_STRING | (settings_.sort == i ? MF_CHECKED : 0), CmdSortBase + i, names[i]);
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, hwnd());
    DestroyMenu(m);
    if (cmd >= CmdSortBase && cmd < CmdSortBase + 5) { settings_.sort = cmd - CmdSortBase; saveSettings(); }
    invalidate();
}

void StudioApp::popupFilterMenu(float, float) {
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (statusFilter_ < 0 && tagFilter_.empty() ? MF_CHECKED : 0), CmdFilterAll, L"Everything");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    for (int i = 0; i <= (int)BookStatus::OnHold; ++i)
        AppendMenuW(m, MF_STRING | (statusFilter_ == i ? MF_CHECKED : 0), CmdFilterStatusBase + i, w(label((BookStatus)i)).c_str());
    std::vector<std::string> tags;
    for (auto* b : lib_->liveBooks())
        for (auto& t : b->tags) if (std::find(tags.begin(), tags.end(), t) == tags.end()) tags.push_back(t);
    std::sort(tags.begin(), tags.end());
    if (!tags.empty()) {
        HMENU tm = CreatePopupMenu();
        for (size_t i = 0; i < tags.size() && i < 90; ++i)
            AppendMenuW(tm, MF_STRING | (tagFilter_ == tags[i] ? MF_CHECKED : 0), CmdFilterTagBase + (UINT)i, w(tags[i]).c_str());
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)tm, L"Tag");
    }
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, hwnd());
    DestroyMenu(m);
    if (cmd == CmdFilterAll) { statusFilter_ = -1; tagFilter_.clear(); }
    else if (cmd >= CmdFilterStatusBase && cmd <= CmdFilterStatusBase + (int)BookStatus::OnHold) statusFilter_ = cmd - CmdFilterStatusBase;
    else if (cmd >= CmdFilterTagBase && cmd < CmdFilterTagBase + (int)tags.size()) tagFilter_ = tags[cmd - CmdFilterTagBase];
    invalidate();
}

// ----------------------------------------------------------------- input

bool StudioApp::onKeyDown(WPARAM vk, bool ctrl, bool shift) {
    if (!lib_) return false;
    if (cp_.open && !picker_.open) {   // books as one PDF (0.189): Esc closes it, and keys don't reach the page under it
        if (vk == VK_ESCAPE && !cp_.busy) { cp_.open = false; invalidate(); }
        return vk == VK_ESCAPE;
    }
    if (wmKey(vk, ctrl, shift)) return true;   // world maps (0.169)
    if (ws_ == Workspace::Review && !ctrl && vk == VK_ESCAPE) { ws_ = Workspace::Library; goTo(View::Book, rv_.book); return true; }
    if (ws_ == Workspace::Planning && !ctrl && vk == VK_ESCAPE) {
        if (!pl_.page.empty()) { closePlanPage(); return true; }   // a chapter's page: back to the board (0.90)
        if (!pl_.node.empty() || pl_.targetOpen || focus_.kind == Focus::Thread || focus_.kind == Focus::Beat || focus_.kind == Focus::Structure) {
            pl_.targetOpen = false;   // the details put away (0.69)
            selectCard({});
        } else { ws_ = Workspace::Library; goTo(View::Book, pl_.book); }
        return true;
    }
    if (ws_ == Workspace::Worldbuilding && !wb_.familyRoot.empty() && GetFocus() == hwnd()) {
        // Looking around a family tree (0.38.3).
        const float maxX = std::max(0.0f, wb_.treeW - pageRect_.w + 60);
        if (vk == VK_LEFT || vk == VK_RIGHT) { wb_.treeX = std::clamp(wb_.treeX + (vk == VK_LEFT ? -90.0f : 90.0f), 0.0f, maxX); invalidate(); return true; }
        if (vk == VK_UP || vk == VK_DOWN) { wb_.scroll = std::clamp(wb_.scroll + (vk == VK_UP ? -70.0f : 70.0f), 0.0f, std::max(0.0f, wb_.content - pageRect_.h)); invalidate(); return true; }
        if (vk == VK_OEM_PLUS || vk == VK_ADD) { zoomFamilyTree(1.25f); return true; }
        if (vk == VK_OEM_MINUS || vk == VK_SUBTRACT) { zoomFamilyTree(1 / 1.25f); return true; }
        if (vk == '0' && !ctrl) { zoomFamilyTree(0); return true; }
        if (vk == VK_ESCAPE && !ctrl) { const Id back = wb_.familyRoot; openEntry(back); return true; }
    }
    if (ws_ == Workspace::Worldbuilding && !ctrl) {
        if (vk == VK_ESCAPE) {
            if (!wb_.entry.empty()) openEntry({});
            else { ws_ = Workspace::Library; if (!wb_.world.empty()) goTo(View::World, wb_.world); else goTo(View::Book, wb_.book); }
            return true;
        }
    }
    if (ws_ == Workspace::Publishing) {
        if (vk == VK_ESCAPE || vk == VK_BACK) { ws_ = Workspace::Library; goTo(View::Book, pb_.book); return true; }
        if (vk == VK_NEXT || vk == VK_PRIOR || vk == VK_HOME || vk == VK_END) {
            const float page = pageRect_.h - 60;
            pb_.scroll = vk == VK_HOME ? 0 : vk == VK_END ? pb_.content : pb_.scroll + (vk == VK_NEXT ? page : -page);
            pb_.scroll = std::clamp(pb_.scroll, 0.0f, std::max(0.0f, pb_.content - pageRect_.h));
            invalidate();
            return true;
        }
    }
    if (ws_ == Workspace::Typesetting) {
        if (vk == VK_RIGHT || vk == VK_NEXT || vk == VK_SPACE) { turnPages(1); return true; }
        if (vk == VK_LEFT || vk == VK_PRIOR) { turnPages(-1); return true; }
        if (vk == VK_HOME) { showPage(0); return true; }
        if (vk == VK_END) { showPage(ts_.result ? (int)ts_.result->pages.size() - 1 : 0); return true; }
        if (vk == 'G' && !ctrl) { ts_.guides = !ts_.guides; invalidate(); return true; }
        if (vk == VK_OEM_PLUS || vk == VK_ADD) { ts_.zoom = std::min(2, ts_.zoom + 1); invalidate(); return true; }
        if (vk == VK_OEM_MINUS || vk == VK_SUBTRACT) { ts_.zoom = std::max(0, ts_.zoom - 1); invalidate(); return true; }
        if (vk == VK_ESCAPE || vk == VK_BACK) { ws_ = Workspace::Library; goTo(View::Book, ts_.book); return true; }
        return false;
    }
    if (ws_ == Workspace::Writing && focus_.kind == Focus::Node) {
        if (vk == VK_F2) { renameFocused(); return true; }
        if (vk == VK_DELETE) { writingCommand(5006); return true; }
        if ((vk == VK_UP || vk == VK_DOWN) && (GetKeyState(VK_MENU) & 0x8000)) { moveNodeBy(focus_.id, vk == VK_UP ? -1 : 1); return true; }
        // Up / Down walk the outline and keep the keyboard here; Ctrl+Up / Ctrl+Down (also in the text) go by chapter.
        if (vk == VK_UP || vk == VK_DOWN) { stepNode(vk == VK_UP ? -1 : 1, ctrl, false); return true; }
        if (vk == VK_RETURN) { editor_.focus(); editor_.send(R"({"type":"focus"})"); return true; }
        if (vk == VK_ESCAPE) return true;
    }
    if (ws_ == Workspace::Import && vk == VK_ESCAPE && !importBusy_) { cancelImport(); return true; }
    if (vk == VK_F2) { renameFocused(); return true; }
    if (vk == VK_DELETE) { trashFocused(); return true; }
    if (ws_ == Workspace::Worldbuilding && ctrl && vk == 'V' && pasteFromClipboard()) return true;
    if (ws_ == Workspace::Worldbuilding && ctrl && vk == 'Z' && undoEntryPaste()) return true;
    if (ws_ == Workspace::Worldbuilding && ctrl && vk == 'Z' && undoBibleReset()) return true;
    if (ws_ == Workspace::Worldbuilding && ctrl && vk == 'Z' && undoPagesImport()) return true;
    if (ctrl && vk == 'Z') { undoTrash(); return true; }
    if (vk == VK_ESCAPE && drag_.active) { drag_ = {}; return true; }
    if (vk == VK_BACK || (vk == VK_LEFT && (GetKeyState(VK_MENU) & 0x8000))) {
        if (view_ == View::Book) {
            const Book* b = lib_->book(viewId_);
            if (b && !lib_->seriesOfBook(b->id).empty()) goTo(View::Series, lib_->seriesOfBook(b->id)[0]->id);
            else if (b && !b->worldId.empty()) goTo(View::World, b->worldId);
            else goTo(View::Worlds);
            return true;
        }
    }
    // Alt+Up / Alt+Down: move the selected book within the series being shown.
    if ((vk == VK_UP || vk == VK_DOWN) && (GetKeyState(VK_MENU) & 0x8000) && view_ == View::Series && focus_.kind == Focus::Book) {
        auto books = lib_->booksInSeries(viewId_, chrono_);
        std::vector<Id> ids;
        for (auto* b : books) ids.push_back(b->id);
        auto it = std::find(ids.begin(), ids.end(), focus_.id);
        if (it == ids.end()) return true;
        const long i = it - ids.begin();
        const long j = vk == VK_UP ? i - 1 : i + 1;
        if (j < 0 || j >= (long)ids.size()) return true;
        std::swap(ids[i], ids[j]);
        lib_->reorderSeriesBooks(viewId_, ids, chrono_);
        return true;
    }
    if (vk == VK_RETURN && focus_.kind == Focus::Book && view_ != View::Book && hoverId().empty()) {
        goTo(View::Book, focus_.id);
        return true;
    }
    return false;
}

void StudioApp::onTimer(UINT_PTR id) {
    {   // what the read-aloud thread has to say, now it's done
        std::wstring note;
        { std::lock_guard<std::mutex> lk(readNoteLock_); note.swap(readNote_); }
        if (!note.empty()) flash(note, 8);
    }
    if (id == kCloseTimer) {
        KillTimer(hwnd(), kCloseTimer);
        closePending_ = false;
        finishClosing();
        return;
    }
    if (id == kTypesetTimer) { startTypeset(); return; }
    if (id == kNameTimer) {
        KillTimer(hwnd(), kNameTimer);
        const std::string nm = pendingBibleName_;
        pendingBibleName_.clear();
        if (!nm.empty()) addNameToBible(writingBook_, nm);
        return;
    }
    if (id == kHeaderTimer) {
        KillTimer(hwnd(), kHeaderTimer);
        const Id node = pendingHeaderNode_;
        pendingHeaderNode_.clear();
        if (!node.empty()) showTools(headerTools(node), (float)mouseX(), (float)mouseY());
        return;
    }
    if (id == kSceneAskTimer) { KillTimer(hwnd(), kSceneAskTimer); askSceneDates(); return; }
    if (id == kMapsSettleTimer) { KillTimer(hwnd(), kMapsSettleTimer); wm_.renderKey.clear(); invalidate(); return; }
    if (id == kPlantTimer) { KillTimer(hwnd(), kPlantTimer); finishPlant(); return; }
    if (id == kQuoteTimer) { KillTimer(hwnd(), kQuoteTimer); chooseQuoteFor(pendingQuote_); return; }
    if (id == kBreakPovTimer) { KillTimer(hwnd(), kBreakPovTimer); chooseBreakViewpoint(pendingBreakPov_); return; }
    if (id == kBreakNameTimer) {
        KillTimer(hwnd(), kBreakNameTimer);
        const BreakAt b = pendingBreakName_;
        if (!currentNode_.empty()) nameSceneUi(currentNode_, std::max(2, b.scene), b.sid, b.name);
        return;
    }
    if (id == kBackupTimer) { backupTick(); return; }
    if (id == kSyncTimer) { syncTick(); return; }
    if (id == kTickTimer) {   // the summary for NorthRay Launcher and Capture (every 2 s, written only when it changed)
        writeSummary();
        refreshSymbols();   // NorthRay Glyph saved new symbols (0.109)
        // NorthRay Drawing (or Conlang) wrote to the library: read it again, after saving what's being typed (0.115).
        if (lib_ && lib_->changedElsewhere()) {
            commitFields();
            lib_->reload();
            invalidate();
        }
        refreshConlangs();  // NorthRay Conlang changed a language (0.114)
        textFolderTick();   // worlds kept as text files (0.183)
        pageCountTick();    // page targets (0.185)
        static int ticks = 0;
        if (++ticks % 15) return;   // the page itself as before, every 30 s
        // Where you are, kept every 30 s too (0.129), so a crash or a shutdown still reopens there.
        if (lib_) {
            const std::string before = settings_.lastPlace + settings_.lastBook;
            rememberPlace();
            if (settings_.lastPlace + settings_.lastBook != before) saveSettings();
        }
    }
    if (id == kSaveTimer) {
        KillTimer(hwnd(), kSaveTimer);
        commitFields();
    }
    invalidate();
}

LRESULT StudioApp::onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) {
    handled = true;
    // A second launch from NorthRay Launcher passes its book on (0.58): {"book", "chapter", "library"} as JSON.
    if (msg == WM_COPYDATA) {
        const auto* cd = reinterpret_cast<const COPYDATASTRUCT*>(lp);
        if (cd && cd->dwData == kOpenBookMessage && cd->cbData > 0 && cd->cbData < 65536) {
            const json j = json::parse(std::string(static_cast<const char*>(cd->lpData), cd->cbData), nullptr, false);
            if (j.is_object())
                openFromOutside(cj::valueOr(j, "book", std::string()), cj::valueOr(j, "chapter", std::string()),
                                cj::valueOr(j, "library", std::string()));
            return TRUE;
        }
        handled = false;
        return 0;
    }
    switch (msg) {
        case WM_COMMAND: {
            const int code = HIWORD(wp);
            const HWND ctl = reinterpret_cast<HWND>(lp);
            if (ctl) {
                for (int f = 0; f < FieldCount; ++f) {
                    if (fields_[f] != ctl) continue;
                    if (code == EN_CHANGE && !suppressChange_) {
                        if (f == FSearch) { search_ = fieldText(FSearch); invalidate(); }
                        else if (f == FFind) { find_ = fieldText(FFind); wb_.scroll = 0; invalidate(); }
                        else if (f == FTopSearch) { topSel_ = 0; invalidate(); }
                        else if (f == FPicker) { picker_.sel = 0; invalidate(); }
                        else {
                            dirty_ = true;
                            SetTimer(hwnd(), kSaveTimer, 700, nullptr);
                            if (ie_.field == f) invalidate();   // an edit in place grows with its text
                        }
                    } else if (code == EN_KILLFOCUS && f == FTopSearch) {
                        invalidate();
                    } else if (code == EN_KILLFOCUS && f != FSearch && f != FFind && f != FPicker) {
                        commitFields();
                    }
                    return 0;
                }
                handled = false;
                return 0;
            }
            command(LOWORD(wp));
            return 0;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            HDC dc = reinterpret_cast<HDC>(wp);
            const Color t = pal_.ink, s = pal_.surface;
            SetTextColor(dc, RGB((int)(t.r * 255), (int)(t.g * 255), (int)(t.b * 255)));
            SetBkColor(dc, RGB((int)(s.r * 255), (int)(s.g * 255), (int)(s.b * 255)));
            return reinterpret_cast<LRESULT>(fieldBrush_);
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && ws_ == Workspace::Worldbuilding && wm_.open) {   // the maps page: move, resize, hand, cross
                POINT pt;
                GetCursorPos(&pt);
                ScreenToClient(hwnd(), &pt);
                const float s = gfx_.dpiScale();
                wmMouseMove(pt.x / s, pt.y / s, false);
                if (LPCWSTR c = wmCursorName()) { SetCursor(LoadCursorW(nullptr, c)); return TRUE; }
            }
            handled = false;
            return 0;
        case WM_SYSCOMMAND:
            // Alt on its own: no menu bar to go to, so don't enter menu mode.
            if ((wp & 0xFFF0) == SC_KEYMENU && lp == 0) return 0;
            handled = false;
            return 0;
        case WM_DPICHANGED:
            layoutFont();
            handled = false;
            return 0;
        case WM_CLOSE:
            // Closing again while it waits (for the editor's last words, or for GitHub) means "now": it never traps the window.
            if (closing_) { syncCancel_ = true; return 0; }
            if (closePending_) { KillTimer(hwnd(), kCloseTimer); closePending_ = false; finishClosing(); return 0; }
            commitFields();
            // Let the editor hand over its last few keystrokes before closing.
            if (editor_.ready() && !closePending_) {
                closePending_ = true;
                editor_.send(R"({"type":"flush"})");
                SetTimer(hwnd(), kCloseTimer, 1500, nullptr);
                return 0;
            }
            if (!closePending_) finishClosing();   // worlds kept in GitHub send their last changes first
            return 0;
        default:
            if (msg == WM_APP_EDITION) {
                editionTypesetFinished((int)wp, reinterpret_cast<studio::typeset::Book*>(lp));
                return 0;
            }
            if (msg == WM_APP_TYPESET) {
                typesetFinished((int)wp, reinterpret_cast<studio::typeset::Book*>(lp));
                return 0;
            }
            if (msg == WM_APP_CALL) {   // (0.119) work finished on another thread
                std::unique_ptr<std::function<void()>> fn(reinterpret_cast<std::function<void()>*>(lp));
                if (fn && *fn) (*fn)();
                return 0;
            }
            if (msg == WM_APP_SYNC_CALL) {
                (*reinterpret_cast<const std::function<void()>*>(lp))();
                return 0;
            }
            if (msg == WM_APP_SYNC_DONE) {
                syncFinished(reinterpret_cast<SyncResult*>(lp));
                return 0;
            }
            if (msg == WM_APP_IMPORT) {
                importFinished(reinterpret_cast<studio::import::Plan*>(lp));
                return 0;
            }
            break;
    }
    handled = false;
    return 0;
}

// ------------------------------------------------------------- drag & drop

bool StudioApp::onMouseDown(float x, float y) {
    // A result of the top bar's search (its box has just lost the keyboard to this click).
    if (hoverId().rfind("search:", 0) == 0) {
        const size_t i = (size_t)std::atoi(hoverId().c_str() + 7);
        if (i < lastSearchHits_.size()) {
            const SearchHit h = lastSearchHits_[i];
            runSearchHit(h);
            return true;
        }
    }
    drag_ = {};
    if (planMouseDown(x, y)) return true;   // a card on the timeline
    if (boardMouseDown(x, y)) return true;  // a picture's resize handle on an image board
    // Cropping a picture in the details panel: a corner resizes, inside moves.
    if (focus_.kind == Focus::Picture && cropBox_.w > 0 && cropBox_.inset(-8).contains(x, y)) {
        const Rect& b = cropBox_;
        const Placement& p = pic_.place;
        const float l = b.x + b.w * (float)p.cropX, t = b.y + b.h * (float)p.cropY;
        const float rr = l + b.w * (float)p.cropW, bt = t + b.h * (float)p.cropH;
        auto closeTo = [&](float cx, float cy) { return std::abs(x - cx) <= 10 && std::abs(y - cy) <= 10; };
        int mode = 0;
        if (closeTo(l, t)) mode = 2;
        else if (closeTo(rr, t)) mode = 3;
        else if (closeTo(l, bt)) mode = 4;
        else if (closeTo(rr, bt)) mode = 5;
        else if (x >= l && x <= rr && y >= t && y <= bt) mode = 1;
        if (mode) {
            crop_ = {mode, x, y, pic_.place};
            return true;
        }
    }
    if (wmMouseDown(x, y)) return true;   // world maps (0.166)
    if (mapMouseDown(x, y)) return true;   // the map viewer: move the map, drag pins (0.48)
    const std::string id = hitAt(x, y);
    // A card on the family tree (0.184): held, and moved once the pointer goes a few pixels (else it's a click).
    if (ws_ == Workspace::Worldbuilding && !wb_.familyRoot.empty() && id.rfind("wb:famcard:", 0) == 0) {
        wb_.treeDragId = id.substr(11);
        wb_.treeDragging = false;
        wb_.treeDragX0 = x, wb_.treeDragY0 = y, wb_.treeDragDX = 0, wb_.treeDragDY = 0;
    }
    // The family tree's background: drag to move the tree about (0.35).
    if (ws_ == Workspace::Worldbuilding && !wb_.familyRoot.empty() && pageRect_.contains(x, y) && id.empty()) {
        wb_.treePan = true;
        wb_.panX = x, wb_.panY = y, wb_.panTreeX = wb_.treeX, wb_.panScroll = wb_.scroll;
        SetCapture(hwnd());
        return true;
    }
    auto take = [&](const char* prefix, DragState::Kind k) {
        if (id.rfind(prefix, 0) != 0) return false;
        std::string rest = id.substr(std::strlen(prefix));
        drag_.id = rest.substr(0, rest.find_first_of("|@"));
        drag_.kind = k;
        drag_.armed = true;
        drag_.sx = x;
        drag_.sy = y;
        return true;
    };
    take("node:", DragState::Node) || take("pl:card:", DragState::Node) || take("book:", DragState::Book) || take("side:book:", DragState::Book) || take("series:", DragState::Series) ||
        take("side:series:", DragState::Series) || take("side:world:", DragState::World) || take("wb:tree:", DragState::Entry) ||
        take("wb:gal:", DragState::Picture);
    if (drag_.armed && lib_) {
        if (drag_.kind == DragState::Node) {
            const ManuscriptNode* n = lib_->node(drag_.id);
            if (n && !n->deleted) drag_.label = n->title.empty() ? w(label(n->kind)) : w(n->title);
            else drag_ = {};
        } else if (drag_.kind == DragState::Book) { if (auto* b = lib_->book(drag_.id)) drag_.label = w(b->title); }
        else if (drag_.kind == DragState::Series) { if (auto* s = lib_->seriesById(drag_.id)) drag_.label = w(s->name); }
        else if (drag_.kind == DragState::Entry) { if (auto* en = lib_->entry(drag_.id)) drag_.label = w(en->name); else drag_ = {}; }
        else if (drag_.kind == DragState::Picture) {
            const Entry* en = lib_->entry(wb_.entry);
            const size_t i = (size_t)std::atoi(drag_.id.c_str());
            if (en && i < en->gallery.size()) drag_.label = en->gallery[i].caption.empty() ? L"Picture" : w(en->gallery[i].caption);
            else drag_ = {};
        }
        else if (auto* wd = lib_->world(drag_.id)) drag_.label = w(wd->name);
    }
    return false;  // the normal click handling still runs
}

void StudioApp::onMouseMove(float x, float y, bool leftDown) {
    if (wmMouseMove(x, y, leftDown)) return;
    if (mapMouseMove(x, y, leftDown)) return;
    if (!wb_.treeDragId.empty()) {
        if (!leftDown) { wb_.treeDragId.clear(); wb_.treeDragging = false; invalidate(); }
        else {
            wb_.treeDragDX = x - wb_.treeDragX0;
            wb_.treeDragDY = y - wb_.treeDragY0;
            if (!wb_.treeDragging && std::hypot(wb_.treeDragDX, wb_.treeDragDY) > 5) wb_.treeDragging = true;
            if (wb_.treeDragging) { invalidate(); return; }
        }
    }
    if (wb_.treePan) {
        if (!leftDown) { wb_.treePan = false; ReleaseCapture(); return; }
        wb_.treeX = std::clamp(wb_.panTreeX - (x - wb_.panX), 0.0f, std::max(0.0f, wb_.treeW - pageRect_.w + 60));
        wb_.scroll = std::clamp(wb_.panScroll - (y - wb_.panY), 0.0f, std::max(0.0f, wb_.content - pageRect_.h));
        invalidate();
        return;
    }
    if (planMouseMove(x, y, leftDown)) return;
    if (boardMouseMove(x, y, leftDown)) return;
    if (crop_.mode && leftDown && cropBox_.w > 0) {
        const double dx = (x - crop_.sx) / cropBox_.w, dy = (y - crop_.sy) / cropBox_.h;
        Placement p = crop_.start;
        const double x0 = p.cropX, y0 = p.cropY, x1 = p.cropX + p.cropW, y1 = p.cropY + p.cropH;
        double nx0 = x0, ny0 = y0, nx1 = x1, ny1 = y1;
        switch (crop_.mode) {
            case 1: {
                const double mx = std::clamp(dx, -x0, 1 - x1), my = std::clamp(dy, -y0, 1 - y1);
                nx0 += mx; nx1 += mx; ny0 += my; ny1 += my;
                break;
            }
            case 2: nx0 = std::clamp(x0 + dx, 0.0, x1 - 0.05); ny0 = std::clamp(y0 + dy, 0.0, y1 - 0.05); break;
            case 3: nx1 = std::clamp(x1 + dx, x0 + 0.05, 1.0); ny0 = std::clamp(y0 + dy, 0.0, y1 - 0.05); break;
            case 4: nx0 = std::clamp(x0 + dx, 0.0, x1 - 0.05); ny1 = std::clamp(y1 + dy, y0 + 0.05, 1.0); break;
            case 5: nx1 = std::clamp(x1 + dx, x0 + 0.05, 1.0); ny1 = std::clamp(y1 + dy, y0 + 0.05, 1.0); break;
        }
        p.cropX = nx0; p.cropY = ny0; p.cropW = nx1 - nx0; p.cropH = ny1 - ny0;
        pic_.place = clampPlacement(p);
        invalidate();
        return;
    }
    if (!drag_.armed || !leftDown) return;
    if (!drag_.active && std::hypot(x - drag_.sx, y - drag_.sy) > 6) {
        drag_.active = true;
        cancelPress();
    }
    if (drag_.active) invalidate();
}

const StudioApp::Drop* StudioApp::dropAt(float x, float y) const {
    const Drop* found = nullptr;
    for (auto& d : lastDrops_) {
        if (!d.rect.contains(x, y)) continue;
        const bool fits = (drag_.kind == DragState::Book &&
                           (d.kind == Drop::ToWorld || d.kind == Drop::ToIndependent || d.kind == Drop::ToSeries ||
                            d.kind == Drop::ReorderSeriesBooks || d.kind == Drop::ReorderStandalone || d.kind == Drop::ToArc)) ||
                          (drag_.kind == DragState::Series && (d.kind == Drop::ReorderSeriesList || d.kind == Drop::ToWorld)) ||
                          (drag_.kind == DragState::World && d.kind == Drop::ReorderWorlds) ||
                          (drag_.kind == DragState::Node && d.kind == Drop::NodeRow && d.id != drag_.id) ||
                          (drag_.kind == DragState::Entry && d.kind == Drop::KindOf && d.id != drag_.id) ||
                          (drag_.kind == DragState::Picture && (d.kind == Drop::MainPicture || d.kind == Drop::PictureToBoard));
        if (fits) found = &d;
    }
    return found;
}

bool StudioApp::onMouseUp(float x, float y) {
    if (wmMouseUp(x, y)) return true;
    if (mapMouseUp(x, y)) return true;
    if (!wb_.treeDragId.empty()) {   // a card put down where it was dragged to, in quarter steps (0.184)
        const Id id = wb_.treeDragId;
        const bool moved = wb_.treeDragging;
        wb_.treeDragId.clear();
        wb_.treeDragging = false;
        if (moved && wb_.treeCells.count(id) && lib_) {
            auto places = lib_->treePlaces(wb_.familyRoot, wb_.treeBloodline);
            const auto before = places;
            const auto [cx, cy] = wb_.treeCells[id];
            auto q = [](float v) { return std::round(v * 4) / 4; };
            places[id] = {q(cx + (x - wb_.treeDragX0) / std::max(1.0f, wb_.treeStepX)), q(cy + (y - wb_.treeDragY0) / std::max(1.0f, wb_.treeRowH))};
            const Id root = wb_.familyRoot;
            const bool bl = wb_.treeBloodline;
            lib_->setTreePlaces(root, bl, places);
            if (before.empty()) flashUndo(L"Moved. Tidy puts every card back in the tree's own order.", [this, root, bl, before] { lib_->setTreePlaces(root, bl, before); invalidate(); });
            invalidate();
            return true;
        }
    }
    if (wb_.treePan) {
        wb_.treePan = false;
        ReleaseCapture();
        return true;
    }
    if (planMouseUp(x, y)) return true;
    if (boardMouseUp(x, y)) return true;
    if (crop_.mode) {
        crop_.mode = 0;
        sendPicture();   // the text shows the new crop
        return true;
    }
    const bool wasDrag = drag_.active;
    if (wasDrag) {
        if (const Drop* d = dropAt(x, y)) applyDrop(*d, x, y);
    } else if (drag_.armed) {
        // A click on a book: select it, or open it on a double-click.
        const std::string id = hitAt(x, y);
        const DWORD t = GetTickCount();
        if (id == lastClickId_ && t - lastClickTime_ <= GetDoubleClickTime() && drag_.kind == DragState::Book) {
            const Id book = drag_.id;
            drag_ = {};
            lastClickId_.clear();
            openWriting(book);
            return true;
        }
        lastClickId_ = id;
        lastClickTime_ = t;
    }
    drag_ = {};
    return wasDrag;
}

void StudioApp::applyDrop(const Drop& d, float x, float y) {
    commitFields();
    const Id moving = drag_.id;
    auto reordered = [&](std::vector<Id> list) {
        list.erase(std::remove(list.begin(), list.end(), moving), list.end());
        auto it = std::find(list.begin(), list.end(), d.id);
        const bool after = d.horizontal ? x > d.rect.x + d.rect.w / 2 : y > d.rect.y + d.rect.h / 2;
        if (it == list.end()) list.push_back(moving);
        else list.insert(after ? it + 1 : it, moving);
        return list;
    };
    switch (d.kind) {
        case Drop::ToWorld:
            if (drag_.kind == DragState::Book) moveBookTo(moving, d.id);
            else moveSeriesTo(moving, d.id);
            break;
        case Drop::ToIndependent: moveBookTo(moving, {}); break;
        case Drop::ToSeries: addToSeries(moving, d.id); break;
        case Drop::ReorderSeriesBooks:
            if (const Membership* mm = lib_->membership(d.listOwner, moving)) {
                // Dropped among another arc's books (0.185): it joins that arc, then takes its place.
                const Series* sr = lib_->seriesById(d.listOwner);
                if (!d.chrono && sr && !sr->arcs.empty() && !seriesAnchored(mm->role) && !d.id.empty() && d.id != moving) {
                    const SeriesArc* there = lib_->arcOf(d.listOwner, d.id);
                    const Id want = there ? there->id : Id();
                    if (want != mm->arcId) lib_->setBookArc(d.listOwner, moving, want);
                }
                lib_->reorderSeriesBooks(d.listOwner, reordered(d.list), d.chrono);
            } else {
                addToSeries(moving, d.listOwner);
            }
            break;
        case Drop::ToArc:
            if (!lib_->membership(d.listOwner, moving)) addToSeries(moving, d.listOwner);
            if (lib_->membership(d.listOwner, moving) && !lib_->setBookArc(d.listOwner, moving, d.id)) flash(w(lib_->lastError()));
            break;
        case Drop::ReorderStandalone: {
            const Book* b = lib_->book(moving);
            if (b && b->worldId == d.listOwner && lib_->seriesOfBook(moving).empty()) lib_->reorderStandaloneBooks(reordered(d.list));
            else if (b && b->worldId != d.listOwner) moveBookTo(moving, d.listOwner);
            break;
        }
        case Drop::ReorderSeriesList: {
            const Series* s = lib_->seriesById(moving);
            if (s && s->worldId == d.listOwner) lib_->reorderSeries(reordered(d.list));
            break;
        }
        case Drop::ReorderWorlds: lib_->reorderWorlds(reordered(d.list)); break;
        case Drop::KindOf: setKindOf(moving, d.id); break;
        case Drop::MainPicture: makeMainPicture((size_t)std::atoi(moving.c_str())); break;
        case Drop::PictureToBoard: addPictureToBoard((size_t)std::atoi(moving.c_str()), d.id); break;
        case Drop::NodeRow: {
            // Middle of a part or chapter: move inside it. Top or bottom half: before or after it.
            const ManuscriptNode* target = lib_->node(d.id);
            const ManuscriptNode* moving2 = lib_->node(moving);
            if (!target || !moving2) break;
            // Rows of cards (the corkboard) are read left to right; the outline top to bottom.
            const float third = (d.horizontal ? d.rect.w : d.rect.h) / 3;
            const bool middle = d.into || (d.horizontal ? (x > d.rect.x + third && x < d.rect.right() - third)
                                                        : (y > d.rect.y + third && y < d.rect.bottom() - third));
            bool ok = false;
            if (middle && Library::canContain(target->kind, moving2->kind)) ok = lib_->moveNode(moving, target->id, -1);
            else {
                auto sibs = lib_->childrenOf(target->bookId, target->parentId);
                int idx = 0;
                for (int i = 0, k = 0; i < (int)sibs.size(); ++i) {
                    if (sibs[i]->id == moving) continue;
                    if (sibs[i]->id == target->id) idx = k;
                    ++k;
                }
                if (d.horizontal ? x > d.rect.x + d.rect.w / 2 : y > d.rect.y + d.rect.h / 2) ++idx;
                ok = lib_->moveNode(moving, target->parentId, idx);
            }
            if (!ok) flash(w(lib_->lastError()), 6);
            break;
        }
    }
    invalidate();
}

bool StudioApp::onRightClick(float x, float y) {
    const std::string id = hitAt(x, y);
    if (id.empty()) return false;
    contextMenuFor(id, x, y);
    return true;
}

bool StudioApp::onWheel(float x, float y, float lines) {
    if (picker_.open) {   // the card window scrolls (0.189); nothing under it does
        if (pickerList_.contains(x, y)) picker_.scroll = std::clamp(picker_.scroll + lines * 30, 0.0f, std::max(0.0f, pickerContent_ - pickerList_.h));
        invalidate();
        return true;
    }
    if (toolsShown_ && panelRect_.contains(x, y)) {   // the side panel's tools (0.131)
        toolsScroll_ = std::clamp(toolsScroll_ + lines * 20, 0.0f, std::max(0.0f, toolsContent_ - panelRect_.h + 20));
        invalidate();
        return true;
    }
    if (ws_ == Workspace::Preview) {
        if (sideRect_.contains(x, y)) pv_.sideScroll = std::clamp(pv_.sideScroll + lines * 20, 0.0f, std::max(0.0f, pv_.sideContent - sideRect_.h));
        // The reader's settings drawn as a card at the right (0.71) scroll there (0.85).
        else if (sideRect_.w <= 0 && panelRect_.contains(x, y))
            pv_.sideScroll = std::clamp(pv_.sideScroll + lines * 20, 0.0f, std::max(0.0f, pv_.sideContent - panelRect_.h));
        invalidate();
        return true;
    }
    if (ws_ == Workspace::Review) {
        if (sideRect_.contains(x, y)) rv_.sideScroll = std::clamp(rv_.sideScroll + lines * 20, 0.0f, std::max(0.0f, rv_.sideContent - sideRect_.h));
        else if (pageRect_.contains(x, y)) rv_.scroll = std::clamp(rv_.scroll + lines * 30, 0.0f, std::max(0.0f, rv_.content - pageRect_.h));
        invalidate();
        return true;
    }
    if (ws_ == Workspace::Planning && !pl_.page.empty() && pageRect_.contains(x, y)) {
        pl_.pageScroll = std::clamp(pl_.pageScroll + lines * 30, 0.0f, std::max(0.0f, pl_.pageContent - pageRect_.h));
        invalidate();
        return true;
    }
    if (ws_ == Workspace::Planning) {
        if (panelRect_.contains(x, y)) pl_.panelScroll = std::clamp(pl_.panelScroll + lines * 20, 0.0f, std::max(0.0f, pl_.panelContent - panelRect_.h));
        else if (sideRect_.contains(x, y)) pl_.sideScroll = std::clamp(pl_.sideScroll + lines * 20, 0.0f, std::max(0.0f, pl_.sideContent - sideRect_.h));
        else if (pageRect_.contains(x, y) && pl_.view == 1 && (GetKeyState(VK_CONTROL) & 0x8000))
            zoomTimeline(lines < 0 ? 1.25f : 0.8f, x);   // Ctrl and the wheel zoom about the pointer (0.52)
        else if (pageRect_.contains(x, y) && pl_.view == 1 && (GetKeyState(VK_SHIFT) & 0x8000))
            pl_.tlScrollX = std::clamp(pl_.tlScrollX + lines * 40, 0.0f, std::max(0.0f, pl_.tlContentW - pl_.tlArea.w));   // along the timeline
        else if (pageRect_.contains(x, y) && pl_.view == 0 && (GetKeyState(VK_SHIFT) & 0x8000))
            pl_.boardX = std::clamp(pl_.boardX + lines * 40, 0.0f, std::max(0.0f, pl_.boardW - (pageRect_.w - (pageRect_.w > 900 ? 72 : 48))));   // along the columns
        else if (pageRect_.contains(x, y) && pl_.view == 0 && (GetKeyState(VK_CONTROL) & 0x8000)) {
            // Ctrl and the wheel: bigger or smaller cards (0.51).
            static const char* sizes[] = {"small", "medium", "large"};
            const std::string cur = planPref(pl_.book, "cardSize", "medium");
            int i = cur == "small" ? 0 : cur == "large" ? 2 : 1;
            i = std::clamp(i + (lines < 0 ? 1 : -1), 0, 2);
            setPlanPref(pl_.book, "cardSize", sizes[i]);
        }
        else if (pageRect_.contains(x, y)) pl_.scroll = std::clamp(pl_.scroll + lines * 30, 0.0f, std::max(0.0f, pl_.content - pageRect_.h));
        invalidate();
        return true;
    }
    if (ws_ == Workspace::Worldbuilding) {
        if (wmWheel(x, y, lines)) return true;
        if (mapWheel(x, y, lines)) return true;
        if (panelRect_.contains(x, y)) wb_.panelScroll = std::clamp(wb_.panelScroll + lines * 20, 0.0f, std::max(0.0f, wb_.panelContent - panelRect_.h));
        else if (sideRect_.contains(x, y)) wb_.sideScroll = std::clamp(wb_.sideScroll + lines * 20, 0.0f, std::max(0.0f, wb_.sideContent - sideRect_.h));
        else if (pageRect_.contains(x, y) && !wb_.familyRoot.empty() && (GetKeyState(VK_CONTROL) & 0x8000)) {
            // Zoom the family tree about the pointer (0.35).
            const float avail = pageRect_.w - 64;
            const float before = wb_.treeZoom > 0 ? wb_.treeZoom : std::clamp(wb_.treeW > 0 ? std::min(1.0f, avail / std::max(1.0f, wb_.treeW)) : 1.0f, 0.66f, 1.0f);
            const float after = std::clamp(before * (lines > 0 ? 1 / 1.12f : 1.12f), 0.45f, 1.8f);
            const float px = x - pageRect_.x + wb_.treeX;
            wb_.treeX = std::max(0.0f, px * after / before - (x - pageRect_.x));
            wb_.treeZoom = after;
        }
        else if (pageRect_.contains(x, y) && !wb_.familyRoot.empty() && (GetKeyState(VK_SHIFT) & 0x8000))
            wb_.treeX = std::clamp(wb_.treeX + lines * 40, 0.0f, std::max(0.0f, wb_.treeW - pageRect_.w + 60));   // a wide tree, across
        else if (pageRect_.contains(x, y)) wb_.scroll = std::clamp(wb_.scroll + lines * 30, 0.0f, std::max(0.0f, wb_.content - pageRect_.h));
        invalidate();
        return true;
    }
    if (ws_ == Workspace::Publishing) {
        if (panelRect_.contains(x, y)) pb_.panelScroll = std::clamp(pb_.panelScroll + lines * 20, 0.0f, std::max(0.0f, pb_.panelContent - panelRect_.h));
        else if (sideRect_.contains(x, y)) pb_.sideScroll = std::clamp(pb_.sideScroll + lines * 20, 0.0f, std::max(0.0f, pb_.sideContent - sideRect_.h));
        else if (pageRect_.contains(x, y)) pb_.scroll = std::clamp(pb_.scroll + lines * 30, 0.0f, std::max(0.0f, pb_.content - pageRect_.h));
        invalidate();
        return true;
    }
    if (ws_ == Workspace::Typesetting) {
        if (sideRect_.contains(x, y)) ts_.sideScroll = std::clamp(ts_.sideScroll + lines * 20, 0.0f, std::max(0.0f, ts_.sideContent - sideRect_.h));
        // The design drawn as a card at the right (0.71) scrolls there (0.85: it couldn't, so the switches and margins
        // below the window's foot were out of reach).
        else if (sideRect_.w <= 0 && panelRect_.contains(x, y))
            ts_.sideScroll = std::clamp(ts_.sideScroll + lines * 20, 0.0f, std::max(0.0f, ts_.sideContent - panelRect_.h));
        else if (panelRect_.contains(x, y)) ts_.panelScroll = std::clamp(ts_.panelScroll + lines * 20, 0.0f, std::max(0.0f, ts_.panelContent - panelRect_.h));
        else if (pageRect_.contains(x, y)) {
            if (ts_.zoom > 0) {
                // Zoomed in: the wheel scrolls (Shift: sideways).
                if (GetKeyState(VK_SHIFT) & 0x8000) ts_.panX += lines * 40;
                else ts_.panY += lines * 40;
            } else {
                // The wheel turns the pages, one spread per notch.
                static float acc = 0;
                acc += lines;
                if (acc >= 3) { turnPages(1); acc = 0; }
                else if (acc <= -3) { turnPages(-1); acc = 0; }
            }
        }
        invalidate();
        return true;
    }
    if (sideRect_.contains(x, y)) {
        if (ws_ == Workspace::Writing)
            binderScroll_ = std::clamp(binderScroll_ + lines * 20, 0.0f, std::max(0.0f, binderContent_ - sideRect_.h));
        else
            sideScroll_ = std::clamp(sideScroll_ + lines * 20, 0.0f, std::max(0.0f, sideContent_ - sideRect_.h));
        return true;
    }
    if (settings_.showPanel && panelRect_.contains(x, y)) {
        panelScroll_ = std::clamp(panelScroll_ + lines * 20, 0.0f, std::max(0.0f, panelContent_ - panelRect_.h));
        return true;
    }
    return false;
}

// ------------------------------------------------- timing (0.72, NORTHRAY_TIMING)

static const std::wstring& timingLog() {
    static const std::wstring path = [] {
        wchar_t buf[MAX_PATH] = {};
        const DWORD n = GetEnvironmentVariableW(L"NORTHRAY_TIMING", buf, MAX_PATH);
        return n > 0 && n < MAX_PATH ? std::wstring(buf) : std::wstring();
    }();
    return path;
}

StudioTimer::StudioTimer(const char* w) : what(w), start(0) {
    if (timingLog().empty()) return;
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    start = c.QuadPart;
}

StudioTimer::~StudioTimer() {
    if (!start) return;
    LARGE_INTEGER c, f;
    QueryPerformanceCounter(&c);
    QueryPerformanceFrequency(&f);
    const double ms = double(c.QuadPart - start) * 1000.0 / double(f.QuadPart);
    if (ms < 2) return;
    if (FILE* fl = _wfopen(timingLog().c_str(), L"a")) { std::fprintf(fl, "%s %.1f\n", what, ms); std::fclose(fl); }
}

// ------------------------------------------------- editing in place (0.68)

void StudioApp::endInline(bool keep) {
    if (ie_.field < 0) return;
    const int f = ie_.field;
    auto revert = std::move(ie_.revert);
    const bool big = ie_.big;
    ie_ = {};
    if (keep) commitFields();
    else {
        KillTimer(hwnd(), kSaveTimer);
        dirty_ = false;
        if (revert) revert();
        loadedFocus_ = {Focus::None, "-", ""};
    }
    if (big && fieldFont_) SendMessageW(fields_[f], WM_SETFONT, reinterpret_cast<WPARAM>(fieldFont_), TRUE);
    if (GetFocus() == fields_[f]) SetFocus(hwnd());
    invalidate();
}

void StudioApp::settleInline() {
    if (ie_.field < 0) return;
    if (!ie_.placed) { endInline(true); return; }
    ie_.placed = false;
    HWND f = fields_[ie_.field];
    if (!ie_.focused) {
        SetFocus(f);
        if (isMultiField(ie_.field)) SendMessageW(f, EM_SETSEL, (WPARAM)-1, -1);
        else SendMessageW(f, EM_SETSEL, 0, -1);
        ie_.focused = true;
    } else if (GetFocus() != f && !ie_.hold) {
        endInline(true);
    }
}

// ----------------------------------------------------------- native fields

bool StudioApp::preTranslate(const MSG& msg) {
    if (msg.message != WM_KEYDOWN) return false;
    int current = -1;
    for (int f = 0; f < FieldCount; ++f) if (fields_[f] == msg.hwnd) current = f;
    if (current < 0) return false;
    if (current == FPicker && (msg.wParam == VK_UP || msg.wParam == VK_DOWN || msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE))
        return pickerKey(msg.wParam);
    // Left and Right move between cards while nothing is typed (0.189); with words typed they move in the words.
    if (current == FPicker && (msg.wParam == VK_LEFT || msg.wParam == VK_RIGHT) && fieldText(FPicker).empty()) return pickerKey(msg.wParam);
    if (current == FTopSearch && (msg.wParam == VK_UP || msg.wParam == VK_DOWN || msg.wParam == VK_RETURN || msg.wParam == VK_ESCAPE))
        return searchKey(msg.wParam);
    const bool multi = isMultiField(current);
    if (msg.wParam == VK_TAB) {
        // Visible fields in reading order: top to bottom, then left to right.
        std::vector<int> order;
        for (int f = 0; f < FieldCount; ++f) if (IsWindowVisible(fields_[f])) order.push_back(f);
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            if (std::abs(fieldRects_[a].top - fieldRects_[b].top) > 4) return fieldRects_[a].top < fieldRects_[b].top;
            return fieldRects_[a].left < fieldRects_[b].left;
        });
        auto it = std::find(order.begin(), order.end(), current);
        if (it == order.end() || order.empty()) return true;
        const bool back = GetKeyState(VK_SHIFT) & 0x8000;
        long i = (it - order.begin()) + (back ? -1 : 1);
        if (i < 0 || i >= (long)order.size()) { commitFields(); SetFocus(hwnd()); invalidate(); return true; }
        SetFocus(fields_[order[i]]);
        SendMessageW(fields_[order[i]], EM_SETSEL, 0, -1);
        invalidate();
        return true;
    }
    if (msg.wParam == VK_RETURN && current == FName && focus_.kind == Focus::Node && ws_ == Workspace::Writing && editor_.ready()) {
        // Naming a chapter, then straight on to writing it.
        commitFields();
        editor_.focus();
        editor_.send(R"({"type":"focus"})");
        invalidate();
        return true;
    }
    const bool ctrlDown = GetKeyState(VK_CONTROL) & 0x8000;
    if (ie_.field == current && (msg.wParam == VK_ESCAPE || (msg.wParam == VK_RETURN && (!multi || ctrlDown)))) {
        endInline(msg.wParam == VK_RETURN);   // Enter (Ctrl+Enter in longer text) keeps it, Esc puts it back
        return true;
    }
    if (msg.wParam == VK_ESCAPE || (msg.wParam == VK_RETURN && !multi)) {
        commitFields();
        if (current == FSearch && msg.wParam == VK_ESCAPE) { setFieldText(FSearch, ""); search_.clear(); }
        if (current == FFind && msg.wParam == VK_ESCAPE) { setFieldText(FFind, ""); find_.clear(); invalidate(); }
        SetFocus(hwnd());
        invalidate();
        return true;
    }
    return false;
}

void StudioApp::createFields() {
    for (int f = 0; f < FieldCount; ++f) {
        const bool multi = isMultiField(f);
        DWORD style = WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL | (f == FTarget || f == FTargetPages ? ES_NUMBER : 0) | (f == FToken ? ES_PASSWORD : 0);
        if (multi) style = WS_CHILD | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN;
        fields_[f] = CreateWindowExW(0, L"EDIT", L"", style, 0, 0, 10, 10, hwnd(), nullptr, GetModuleHandleW(nullptr), nullptr);
        // No scroll bar on the longer fields; the wheel still scrolls them.
        if (multi) SetWindowSubclass(fields_[f], wheelScroll, 1, 0);
        SetWindowSubclass(fields_[f], keyAssist, 2, reinterpret_cast<DWORD_PTR>(this));
        SendMessageW(fields_[f], EM_SETLIMITTEXT, multi ? 200000 : 2000, 0);
    }
    watchFieldPastes();
    cjui::editHook() = [this](HWND e) { SetWindowSubclass(e, keyAssist, 2, reinterpret_cast<DWORD_PTR>(this)); };   // boxes of dialogs (rename, ask)
    SendMessageW(fields_[FSearch], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Search titles, authors, tags"));
    SendMessageW(fields_[FPicker], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Type to search"));
    SendMessageW(fields_[FFind], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Find in the bible: a name, a word"));
    SendMessageW(fields_[FTopSearch], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Search chapters, the bible, books, commands"));
    SendMessageW(fields_[FTags], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"fantasy, dragons"));
    SendMessageW(fields_[FAccent], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"#2D4A6E"));
    SendMessageW(fields_[FNumber], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Unnumbered"));
    SendMessageW(fields_[FRepo], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"https://github.com/you/your-world"));
    SendMessageW(fields_[FToken], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"github_pat_…"));
    layoutFont();
}

// Ctrl and the wheel keep their own meaning over Planning's corkboard (card size) and timeline, a family tree and a
// map; anywhere else they change the interface's size (suite 0.172).
bool StudioApp::ownZoomAt(float x, float y) {
    if (ws_ == Workspace::Planning && pl_.page.empty() && pageRect_.contains(x, y) && (pl_.view == 0 || pl_.view == 1)) return true;
    if (ws_ == Workspace::Worldbuilding && !wb_.mapView.empty() && wb_.mapBoard.contains(x, y)) return true;
    if (ws_ == Workspace::Worldbuilding && wm_.open && wm_.board.contains(x, y)) return true;
    if (ws_ == Workspace::Worldbuilding && !wb_.familyRoot.empty() && pageRect_.contains(x, y)) return true;
    return false;
}

void StudioApp::onInterfaceZoomChanged() {
    layoutFont();
    editor_.setZoom(interfaceZoom());
    loadedFocus_ = {Focus::None, "-", ""};   // the fields are placed again at the new size
}

void StudioApp::layoutFont() {
    if (fieldFont_) DeleteObject(fieldFont_);
    // The display's DPI times the interface zoom (0.172): the fields in the zoomed area grow with it.
    const UINT dpi = (UINT)std::lround((GetDpiForWindow(hwnd()) ? GetDpiForWindow(hwnd()) : 96) * interfaceZoom());
    fieldFont_ = CreateFontW(-MulDiv(14, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    for (HWND h : fields_) if (h) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(fieldFont_), TRUE);
    {
        const UINT bdpi = GetDpiForWindow(hwnd()) ? GetDpiForWindow(hwnd()) : 96;
        if (barFont_) DeleteObject(barFont_);
        barFont_ = CreateFontW(-MulDiv(14, bdpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                               CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        if (fields_[FTopSearch]) SendMessageW(fields_[FTopSearch], WM_SETFONT, reinterpret_cast<WPARAM>(barFont_), TRUE);
    }
    if (titleFont_) DeleteObject(titleFont_);
    titleFont_ = CreateFontW(-MulDiv(28, dpi, 96), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Georgia");
    if (ie_.big && ie_.field >= 0) SendMessageW(fields_[ie_.field], WM_SETFONT, reinterpret_cast<WPARAM>(titleFont_), TRUE);
}

void StudioApp::placeField(Field f, const Rect& rIn, bool raw) {
    const Rect r = raw ? rIn : toWindow(rIn);   // in the zoomed area, or the top bar's search box as it is (0.98)
    const float s = gfx_.dpiScale();
    const bool multi = isMultiField(f);
    // The text sits inside a drawn frame; the control itself is borderless.
    const RECT rc{(LONG)std::lround((r.x + 8) * s), (LONG)std::lround((r.y + (multi ? 6 : (r.h - 20) / 2)) * s),
                  (LONG)std::lround((r.right() - 6) * s), (LONG)std::lround((r.bottom() - (multi ? 6 : (r.h - 20) / 2)) * s)};
    placed_[f] = true;
    if (memcmp(&rc, &fieldRects_[f], sizeof rc) != 0 || !IsWindowVisible(fields_[f])) {
        fieldRects_[f] = rc;
        SetWindowPos(fields_[f], nullptr, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        RedrawWindow(fields_[f], nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);   // drawn afresh where it now is (0.189)
    }
}

void StudioApp::hideUnplacedFields() {
    // A field asked to be focused (a new relationship's name, say): once it's on screen. Pages that edit in place
    // took theirs while drawing (0.68).
    // Placed before the focus below, so the picker's search box takes the keys from its first frame (0.189).
    if (picker_.open) {   // nothing shows through the picker's card but its own search box
        for (int f = 0; f < FieldCount; ++f) placed_[f] = false;
        placeField(FPicker, pickerFieldRect(), true);
    } else if (cp_.open) {   // nor through the books-as-one-PDF window (0.189)
        for (int f = 0; f < FieldCount; ++f) placed_[f] = false;
    }
    if (focusFieldSoon_ >= 0 && focusFieldSoon_ < FieldCount) {
        if (placed_[focusFieldSoon_]) {
            SetFocus(fields_[focusFieldSoon_]);
            if (focusFieldSoon_ == FName) SendMessageW(fields_[focusFieldSoon_], EM_SETSEL, 0, -1);
            else SendMessageW(fields_[focusFieldSoon_], EM_SETSEL, (WPARAM)-1, -1);
        }
        focusFieldSoon_ = -1;
    }
    settleInline();   // an edit in place: focused once placed, ended once left
    for (int f = 0; f < FieldCount; ++f) {
        if (!placed_[f] && IsWindowVisible(fields_[f])) {
            if (GetFocus() == fields_[f]) SetFocus(hwnd());
            ShowWindow(fields_[f], SW_HIDE);
        }
        placed_[f] = false;
    }
}

void StudioApp::setFieldText(Field f, const std::string& utf8) {
    suppressChange_ = true;
    SetWindowTextW(fields_[f], w(utf8).c_str());
    suppressChange_ = false;
}

std::string StudioApp::fieldText(Field f) const {
    const int n = GetWindowTextLengthW(fields_[f]);
    std::wstring s(n, L'\0');
    if (n) GetWindowTextW(fields_[f], s.data(), n + 1);
    std::string out = narrow(s);
    // Multi-line edit controls use CRLF; store plain LF.
    out.erase(std::remove(out.begin(), out.end(), '\r'), out.end());
    return out;
}

static std::string withCrLf(const std::string& s) {
    std::string out;
    for (char c : s) { if (c == '\n') out += '\r'; out += c; }
    return out;
}

void StudioApp::loadFields() {
    loadedFocus_ = focus_;
    dirty_ = false;
    if (!lib_) return;
    for (int f = 0; f < FieldCount; ++f) if (f != FSearch && f != FFind && f != FTopSearch && f != FPicker) setFieldText((Field)f, "");
    // The tags field doubles as an entry's other names.
    SendMessageW(fields_[FTags], EM_SETCUEBANNER, TRUE,
                 reinterpret_cast<LPARAM>(focus_.kind == Focus::Entry ? L"the Captain, Mara" : L"fantasy, dragons"));
    if (focus_.kind == Focus::World) {
        if (const World* x = lib_->world(focus_.id)) {
            setFieldText(FName, x->name);
            setFieldText(FDescription, withCrLf(x->description));
            setFieldText(FNotes, withCrLf(x->notes));
            setFieldText(FAccent, x->accent);
        }
    } else if (focus_.kind == Focus::Series) {
        if (const Series* x = lib_->seriesById(focus_.id)) {
            setFieldText(FName, x->name);
            setFieldText(FDescription, withCrLf(x->description));
            setFieldText(FNotes, withCrLf(x->notes));
        }
    } else if (focus_.kind == Focus::Node && breakFocused()) {
        loadBreakFields();   // a scene's own date at its break (0.108)
    } else if (focus_.kind == Focus::Node) {
        if (const ManuscriptNode* n = lib_->node(focus_.id)) {
            setFieldText(FName, n->title);
            setFieldText(FSynopsis, withCrLf(n->synopsis));
            setFieldText(FTarget, n->targetWords > 0 ? std::to_string(n->targetWords) : std::string());
            setFieldText(FTargetPages, n->targetPages > 0 ? std::to_string(n->targetPages) : std::string());
            const auto times = storyTimes(n->bookId);
            const auto it = times.find(n->id);
            std::string day;
            if (it != times.end() && it->second.placed) {
                if (timelineInCalendar(n->bookId)) day = narrow(storyDayText(n->bookId, it->second.day));
                else {
                    char buf[32];
                    std::snprintf(buf, sizeof buf, "%g", it->second.day);
                    day = buf;
                }
            }
            setFieldText(FStoryDay, day);
            {
                std::string tm;
                if (it != times.end() && (it->second.minutes >= 0 || !it->second.part.empty())) {
                    const studio::cal::Calendar cc = studio::cal::calendarOfBook(*lib_, n->bookId);
                    tm = studio::cal::timeOfDayText(cc.empty() ? studio::cal::gregorian() : cc, {it->second.minutes, it->second.part});
                }
                setFieldText(FTimeOfDay, tm);
            }
            setFieldText(FWhen, it != times.end() ? it->second.when : std::string());
            setFieldText(FNotes, withCrLf(studio::plan::nodeNote(*lib_, n->bookId, n->id)));   // its notes (0.90)
        }
    } else if (focus_.kind == Focus::Comment) {
        if (const Comment* c = lib_->comment(focus_.id)) setFieldText(FDescription, withCrLf(c->body));
    } else if (focus_.kind == Focus::Picture) {
        setFieldText(FCaption, pic_.caption);
        setFieldText(FAlt, pic_.alt);
    } else if (focus_.kind == Focus::Snapshot) {
        for (const Snapshot& s : lib_->snapshotsOf(rv_.book)) if (s.id == focus_.id) setFieldText(FName, s.name);
    } else if (focus_.kind == Focus::Goal) {
        const std::int64_t g = dailyGoal();
        setFieldText(FTarget, g > 0 ? std::to_string(g) : std::string());
        // The book's length and the day to finish it by (0.116).
        const std::int64_t t = bookTarget(rv_.book);
        setFieldText(FNumber, t > 0 ? std::to_string(t) : std::string());
        const std::string by = planPref(rv_.book, "deadline", "");
        setFieldText(FWhen, by.empty() ? std::string() : studio::goals::dayWords(by));
    } else if (focus_.kind == Focus::Plan) {
        const std::int64_t t = bookTarget(focus_.id);
        setFieldText(FTarget, t > 0 ? std::to_string(t) : std::string());
        const std::int64_t tp = studio::pagetargets::bookTargetPages(*lib_, focus_.id);
        setFieldText(FTargetPages, tp > 0 ? std::to_string(tp) : std::string());
    } else if (focus_.kind == Focus::Board || focus_.kind == Focus::BoardItem) {
        const json bj = boardsData();
        for (auto& bd : bj["boards"]) {
            if (focus_.kind == Focus::Board && bd.value("id", "") == focus_.id) setFieldText(FName, bd.value("name", ""));
            if (focus_.kind == Focus::BoardItem && bd.value("id", "") == focus_.contextSeries)
                for (auto& it : bd["items"]) if (it.value("id", "") == focus_.id) setFieldText(FCaption, it.value("caption", ""));
        }
    } else if (focus_.kind == Focus::Language) {
        loadLanguageFields();
    } else if (focus_.kind == Focus::Share) {
        loadShareFields();
    } else if (focus_.kind == Focus::Relation) {
        loadRelationFields();
    } else if (focus_.kind == Focus::Font) {
        loadFontFields();
    } else if (focus_.kind == Focus::BookType) {
        loadBookTypeFields();
    } else if (focus_.kind == Focus::Calendar) {
        loadCalendarFields();
    } else if (focus_.kind == Focus::Thread || focus_.kind == Focus::Beat || focus_.kind == Focus::Structure) {
        loadPlanFields();
    } else if (focus_.kind == Focus::Entry) {
        if (const Entry* e = lib_->entry(focus_.id)) {
            setFieldText(FName, e->name);
            std::string al;
            for (auto& a : e->aliases) al += (al.empty() ? "" : ", ") + a;
            setFieldText(FTags, al);
            setFieldText(FDescription, withCrLf(e->summary));
            setFieldText(FSynopsis, withCrLf(e->details));
            setFieldText(FNotes, withCrLf(e->notes));
            setFieldText(FSection, withCrLf(e->section(wb_.section)));
            setFieldText(FAlt, e->pronunciation);
            setFieldText(FCaption, wb_.picture >= 0 && wb_.picture < (int)e->gallery.size() ? e->gallery[(size_t)wb_.picture].caption : std::string());
            setFieldText(FBookNote, withCrLf(e->bookNote(noteBookFor(*e))));
            setFieldText(FVersion, wb_.version >= 0 && wb_.version < (int)e->versions.size() ? withCrLf(e->versions[(size_t)wb_.version].text) : std::string());
            setFieldText(FTemplate, withCrLf(entryTemplateText(lib_->entryTemplate(e->worldId, e->kind))));
        }
    } else if (focus_.kind == Focus::Edition) {
        if (const Edition* e = lib_->edition(focus_.id)) {
            setFieldText(FName, e->name);
            setFieldText(FIsbn, e->isbn);
        }
    } else if (focus_.kind == Focus::Cover) {
        setFieldText(FName, cv_.spec.title);
        setFieldText(FSubtitle, cv_.spec.subtitle);
        setFieldText(FAuthor, cv_.spec.author);
        setFieldText(FDescription, cv_.spec.series);
        setFieldText(FSynopsis, withCrLf(cv_.spec.backText));
    } else if (focus_.kind == Focus::Author) {   // (0.190)
        const auto list = studio::authors::profiles(*lib_);
        if (const auto* p = studio::authors::find(list, focus_.id)) {
            setFieldText(FName, p->name);
            setFieldText(FAuthor, p->legalName);
            setFieldText(FSubtitle, p->website);
            setFieldText(FSynopsis, withCrLf(p->bio));
        }
    } else if (focus_.kind == Focus::Artwork) {
        if (const Artwork* a = lib_->artwork(focus_.id)) {
            setFieldText(FName, a->name);
            setFieldText(FNotes, withCrLf(a->notes));
        }
    } else if (focus_.kind == Focus::Book) {
        if (const Book* b = lib_->book(focus_.id)) {
            setFieldText(FName, b->title);
            setFieldText(FSubtitle, b->subtitle);
            setFieldText(FAuthor, b->author);
            setFieldText(FPenName, b->penName);
            setFieldText(FGenre, b->genre);
            setFieldText(FLanguage, b->language);
            setFieldText(FIsbn, b->isbn);
            setFieldText(FEdition, b->edition);
            std::string tags;
            for (auto& t : b->tags) tags += (tags.empty() ? "" : ", ") + t;
            setFieldText(FTags, tags);
            setFieldText(FSynopsis, withCrLf(b->synopsis));
            if (const Membership* m = lib_->membership(focus_.contextSeries, b->id)) setFieldText(FNumber, m->number);
        }
    }
}

void StudioApp::commitFields() {
    KillTimer(hwnd(), kSaveTimer);
    if (!dirty_ || !lib_) return;
    dirty_ = false;
    const Focus f = loadedFocus_;
    bool ok = true;
    if (f.kind == Focus::World) {
        if (const World* x = lib_->world(f.id)) {
            World n = *x;
            n.name = fieldText(FName);
            n.description = fieldText(FDescription);
            n.notes = fieldText(FNotes);
            const std::string a = fieldText(FAccent);
            if (a.empty() || (a.size() == 7 && a[0] == '#' && a.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos))
                n.accent = a;
            ok = lib_->updateWorld(n);
        }
    } else if (f.kind == Focus::Series) {
        if (const Series* x = lib_->seriesById(f.id)) {
            Series n = *x;
            n.name = fieldText(FName);
            n.description = fieldText(FDescription);
            n.notes = fieldText(FNotes);
            ok = lib_->updateSeries(n);
        }
    } else if (f.kind == Focus::Comment) {
        if (lib_->comment(f.id)) ok = lib_->updateComment(f.id, fieldText(FDescription));
    } else if (f.kind == Focus::Picture) {
        pic_.caption = fieldText(FCaption);
        pic_.alt = fieldText(FAlt);
        sendPicture();
    } else if (f.kind == Focus::Snapshot) {
        const std::string nm = fieldText(FName);
        if (!nm.empty()) ok = lib_->renameSnapshot(f.id, nm);
    } else if (f.kind == Focus::Goal) {
        const std::string t = fieldText(FTarget);
        const std::int64_t g = t.empty() ? 0 : std::strtoll(t.c_str(), nullptr, 10);
        lib_->setSetting("goal:daily", g > 0 ? std::to_string(g) : std::string());
        if (lib_->book(rv_.book)) {   // the book's length and deadline (0.116)
            std::string len = fieldText(FNumber);
            len.erase(std::remove_if(len.begin(), len.end(), [](char c) { return c == ',' || c == ' ' || c == '.'; }), len.end());
            setBookTarget(rv_.book, len.empty() ? 0 : std::strtoll(len.c_str(), nullptr, 10));
            const std::string by = fieldText(FWhen);
            std::string day;
            rv_.dateError = false;
            if (by.empty()) setPlanPref(rv_.book, "deadline", "");
            else if (studio::goals::parseDay(by, Library::localDay(now()), day)) setPlanPref(rv_.book, "deadline", day);
            else rv_.dateError = true;
        }
    } else if (f.kind == Focus::Plan) {
        if (lib_->book(f.id)) {
            const std::string t = fieldText(FTarget);
            setBookTarget(f.id, t.empty() ? 0 : std::strtoll(t.c_str(), nullptr, 10));
            const std::string tp = fieldText(FTargetPages);
            const std::int64_t pages = tp.empty() ? 0 : std::strtoll(tp.c_str(), nullptr, 10);
            if (pages != studio::pagetargets::bookTargetPages(*lib_, f.id)) studio::pagetargets::setBookTargetPages(*lib_, f.id, pages);
        }
    } else if (f.kind == Focus::Board || f.kind == Focus::BoardItem) {
        json bj = boardsData();
        bool changed = false;
        for (auto& bd : bj["boards"]) {
            if (f.kind == Focus::Board && bd.value("id", "") == f.id) {
                std::string nm = fieldText(FName);
                if (!nm.empty() && nm != bd.value("name", "")) { bd["name"] = nm; changed = true; }
            }
            if (f.kind == Focus::BoardItem && bd.value("id", "") == f.contextSeries)
                for (auto& it : bd["items"])
                    if (it.value("id", "") == f.id && it.value("caption", "") != fieldText(FCaption)) { it["caption"] = fieldText(FCaption); changed = true; }
        }
        if (changed) saveBoards(bj);
    } else if (f.kind == Focus::Language) {
        commitLanguageFields(f);
    } else if (f.kind == Focus::Share) {
        commitShareFields();
    } else if (f.kind == Focus::Relation) {
        commitRelationFields(f);
    } else if (f.kind == Focus::Font) {
        commitFontFields(f);
    } else if (f.kind == Focus::BookType) {
        ok = commitBookTypeFields(f.id);
    } else if (f.kind == Focus::Calendar) {
        commitCalendarFields(f);
    } else if (f.kind == Focus::Thread || f.kind == Focus::Beat || f.kind == Focus::Structure) {
        commitPlanFields(f);
    } else if (f.kind == Focus::Entry) {
        if (const Entry* x = lib_->entry(f.id)) {
            Entry n = *x;
            n.name = fieldText(FName);
            if (n.name.empty()) n.name = x->name;   // never nameless
            n.aliases.clear();
            const std::string al = fieldText(FTags);
            size_t at = 0;
            while (at <= al.size()) {
                size_t c = al.find(',', at);
                if (c == std::string::npos) c = al.size();
                n.aliases.push_back(al.substr(at, c - at));
                at = c + 1;
            }
            n.summary = fieldText(FDescription);
            n.details = fieldText(FSynopsis);
            n.notes = fieldText(FNotes);
            if (!wb_.section.empty()) n.setSection(wb_.section, fieldText(FSection));
            n.pronunciation = fieldText(FAlt);
            if (wb_.picture >= 0 && wb_.picture < (int)n.gallery.size()) n.gallery[(size_t)wb_.picture].caption = fieldText(FCaption);
            if (const Id nb = noteBookFor(*x); !nb.empty()) n.setBookNote(nb, fieldText(FBookNote));
            if (wb_.version >= 0 && wb_.version < (int)n.versions.size()) n.versions[(size_t)wb_.version].text = fieldText(FVersion);
            if (wb_.editTemplate) {
                const auto t = parseEntryTemplate(fieldText(FTemplate));
                if (t != lib_->entryTemplate(x->worldId, x->kind)) lib_->setEntryTemplate(x->worldId, x->kind, t);
            }
            ok = lib_->updateEntry(n);
        }
    } else if (f.kind == Focus::Edition) {
        if (const Edition* x = lib_->edition(f.id)) {
            Edition n = *x;
            n.name = fieldText(FName);
            n.isbn = fieldText(FIsbn);
            const bool changed = n.name != x->name || n.isbn != x->isbn;
            ok = lib_->updateEdition(n);
            if (ok && changed && ws_ == Workspace::Publishing) editionChanged();
        }
    } else if (f.kind == Focus::Author) {   // (0.190): the profile, then every book that uses it
        auto list = studio::authors::profiles(*lib_);
        for (auto& p : list)
            if (p.id == f.id) {
                p.name = fieldText(FName);
                p.legalName = fieldText(FAuthor);
                p.website = fieldText(FSubtitle);
                p.bio = fieldText(FSynopsis);
                ok = studio::authors::saveProfiles(*lib_, list);
                if (ok) studio::authors::applyProfile(*lib_, p);
            }
    } else if (f.kind == Focus::Artwork) {
        if (const Artwork* x = lib_->artwork(f.id)) {
            Artwork n = *x;
            n.name = fieldText(FName);
            n.notes = fieldText(FNotes);
            ok = lib_->updateArtwork(n);
        }
    } else if (f.kind == Focus::Node && f.contextSeries.rfind("break:", 0) == 0) {
        commitBreakFields();   // a scene's own date at its break (0.108)
    } else if (f.kind == Focus::Node) {
        if (const ManuscriptNode* x = lib_->node(f.id)) {
            ManuscriptNode n = *x;
            n.title = fieldText(FName);
            n.synopsis = fieldText(FSynopsis);
            if (studio::plan::nodeNote(*lib_, n.bookId, n.id) != fieldText(FNotes)) studio::plan::setNodeNote(*lib_, n.bookId, n.id, fieldText(FNotes));
            {
                const std::string t = fieldText(FTarget);
                n.targetWords = t.empty() ? 0 : std::strtoll(t.c_str(), nullptr, 10);
                if (n.kind == NodeKind::Chapter) {   // only a chapter shows the page target (0.185)
                    const std::string tp = fieldText(FTargetPages);
                    n.targetPages = tp.empty() ? 0 : std::clamp<std::int64_t>(std::strtoll(tp.c_str(), nullptr, 10), 0, 99999);
                }
            }
            ok = lib_->updateNode(n);
            {
                // When it happens in the story (the timeline).
                StoryTime t;
                const std::string d = fieldText(FStoryDay);
                const auto times = storyTimes(n.bookId);
                const auto it = times.find(n.id);
                const StoryTime old = it != times.end() ? it->second : StoryTime{};
                char* end = nullptr;
                const double v = d.empty() ? 0 : std::strtod(d.c_str(), &end);
                t.placed = !d.empty() && end && *end == 0 && std::isfinite(v);
                t.day = t.placed ? v : 0;
                t.minutes = old.minutes;
                t.part = old.part;
                if (timelineInCalendar(n.bookId)) {
                    // A date in the world's calendar (0.75); a plain number is still a story day.
                    const studio::cal::Calendar c = studio::cal::calendarOfBook(*lib_, n.bookId);
                    if (!t.placed && !d.empty()) {
                        if (const auto dt = studio::cal::parseDate(c, d)) {
                            t.placed = true;
                            t.day = (double)(studio::cal::toDay(c, *dt) - studio::cal::storySpan(*lib_, n.bookId).start);
                        } else {
                            t = old;   // not a date: keep what it was
                            if (d != narrow(old.placed ? storyDayText(n.bookId, old.day) : std::wstring()))
                                flash(L"That isn't a date in the world's calendar (try 3 Saltfrost 1204).", 5);
                        }
                    }
                    const std::string tm = fieldText(FTimeOfDay);
                    if (tm.empty()) { t.minutes = -1; t.part.clear(); }
                    else if (const auto tt = studio::cal::parseTimeOfDay(c, tm)) { t.minutes = tt->minutes; t.part = tt->part; }
                    else if (tm != studio::cal::timeOfDayText(c, {old.minutes, old.part}))
                        flash(L"That isn't a time of day: try 14:30, 2:30 pm, or one of the calendar's times (dawn, evening…).", 5);
                }
                t.when = fieldText(FWhen);
                if (old.placed != t.placed || old.day != t.day || old.when != t.when || old.minutes != t.minutes || old.part != t.part) setStoryTime(n.bookId, n.id, t);
            }
            if (ok && n.id == currentNode_ && editor_.ready())
                editor_.send(json{{"type", "title"}, {"title", n.title}}.dump());
        }
    } else if (f.kind == Focus::Cover) {
        if (cv_.open) {
            cv_.spec.title = fieldText(FName);
            cv_.spec.subtitle = fieldText(FSubtitle);
            cv_.spec.author = fieldText(FAuthor);
            cv_.spec.series = fieldText(FDescription);
            if (cv_.print) cv_.spec.backText = fieldText(FSynopsis);
            renderCoverPreview();
        }
    } else if (f.kind == Focus::Book) {
        if (const Book* b = lib_->book(f.id)) {
            Book n = *b;
            n.title = fieldText(FName);
            n.subtitle = fieldText(FSubtitle);
            n.author = fieldText(FAuthor);
            n.penName = fieldText(FPenName);
            n.genre = fieldText(FGenre);
            n.language = fieldText(FLanguage);
            n.isbn = fieldText(FIsbn);
            n.edition = fieldText(FEdition);
            n.synopsis = fieldText(FSynopsis);
            n.tags.clear();
            std::stringstream ss(fieldText(FTags));
            std::string t;
            while (std::getline(ss, t, ',')) n.tags.push_back(t);
            ok = lib_->updateBook(n);
            if (ok && !f.contextSeries.empty())
                if (const Membership* m = lib_->membership(f.contextSeries, f.id)) {
                    Membership x = *m;
                    x.number = fieldText(FNumber);
                    ok = lib_->updateMembership(x);
                }
        }
    }
    saveFailed_ = !ok;  // the status bar shows Saved (or that it wasn't)
    if (!ok) flash(w("Couldn't save: " + lib_->lastError()), 10);
    invalidate();
}

}  // namespace nrs
