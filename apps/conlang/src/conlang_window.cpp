#include "conlang_window.hpp"

#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"
#include "cjui/northray.hpp"
#include "resource.h"
#include "version.hpp"

#include <nlohmann/json.hpp>

#include <mmsystem.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace nrc {

namespace nr = cjui::northray;
using cjui::Align;
using cjui::Color;
using cjui::Font;
using cjui::Rect;
using studio::conlang::Language;
using studio::conlang::Word;
namespace ph = studio::phono;

namespace {
constexpr UINT_PTR kReloadTimer = 1;
constexpr UINT_PTR kPlayTimer = 2;
constexpr float kTopH = 56, kSideW = 240, kDetailsW = 330;
const wchar_t* kClassName = L"NorthRayConlang";

std::wstring widen(const std::string& s) { return cjui::widen(s); }
std::string narrow(const std::wstring& w) { return cjui::narrow(w); }

std::wstring knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) out = p;
    if (p) CoTaskMemFree(p);
    return out;
}
std::string readAll(const std::wstring& path) {
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
bool openFile(HWND owner, const wchar_t* title, const COMDLG_FILTERSPEC* types, UINT n, std::wstring& out, bool folders = false) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IFileOpenDialog), reinterpret_cast<void**>(&dlg)))) return false;
    if (!folders && n) dlg->SetFileTypes(n, types);
    dlg->SetTitle(title);
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | (folders ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        PWSTR p = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out = p; ok = true; CoTaskMemFree(p); }
        if (item) item->Release();
    }
    dlg->Release();
    return ok;
}
std::wstring tempDir() {
    wchar_t b[MAX_PATH];
    GetTempPathW(MAX_PATH, b);
    std::wstring d = std::wstring(b) + L"NorthRay Conlang";
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}
std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
}  // namespace

bool ConlangWindow::create(HINSTANCE inst, int show, const std::wstring& command) {
    cjui::WindowSpec spec;
    spec.instance = inst;
    spec.className = kClassName;
    spec.title = L"NorthRay Conlang";
    spec.iconId = IDI_APP;
    spec.width = 1320;
    spec.height = 840;
    spec.minWidth = 980;
    spec.minHeight = 600;
    spec.show = show;
    spec.customFrame = true;
    spec.captionHeight = kTopH;
    setCalmControls(true);
    applyTheme();
    if (!createWindow(spec)) return false;
    openLibrary(studioLibraryFolder());
    openFromCommand(command);
    SetTimer(hwnd(), kReloadTimer, 2000, nullptr);
    ShowWindow(hwnd(), show);   // cjui leaves showing it to the app
    UpdateWindow(hwnd());
    return true;
}

// --library "<folder>" --open <scope key> <language id>: Writing Studio opening one of its languages here.
void ConlangWindow::openFromCommand(const std::wstring& command) {
    if (command.empty()) return;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(command.c_str(), &argc);
    if (!argv) return;
    std::string folder, key, id;
    for (int i = 0; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (a == L"--library" && i + 1 < argc) folder = narrow(argv[++i]);
        else if (a == L"--open" && i + 2 < argc) { key = narrow(argv[i + 1]); id = narrow(argv[i + 2]); i += 2; }
    }
    LocalFree(argv);
    if (!folder.empty() && (!lib_ || folder != libFolder_)) openLibrary(folder);
    if (lib_ && key.rfind("conlangs:", 0) == 0) {
        scopeKey_ = key;
        cachedRaw_ = "\x01";
        langId_ = id;
        if (!lang()) langId_ = langs().empty() ? std::string() : langs()[0].id;
        selWord_ = -1;
        selSound_.clear();
        generated_.clear();
        scroll_ = 0;
    }
    if (IsIconic(hwnd())) ShowWindow(hwnd(), SW_RESTORE);
    SetForegroundWindow(hwnd());
    invalidate();
}

void ConlangWindow::applyTheme() { applyPalette(nr::palette(cjui::systemPrefersDark())); }
void ConlangWindow::onSystemThemeChanged() { applyTheme(); invalidate(); }

void ConlangWindow::onDestroy() {
    if (recording_) mic_.stop();
    mciSendStringW(L"close nrplay", nullptr, 0, nullptr);
}

// ------------------------------------------------------------------ the library

// The library Writing Studio uses: its settings' libraryFolder, else its default (the profile's "Writing Studio Library").
std::string ConlangWindow::studioLibraryFolder() const {
    const std::string text = readAll(knownFolder(FOLDERID_LocalAppData) + L"\\NorthRay\\Writing Studio\\settings.json");
    const auto j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_object()) {
        const std::string f = j.value("libraryFolder", std::string());
        if (!f.empty()) return f;
    }
    return narrow(knownFolder(FOLDERID_Profile) + L"\\Writing Studio Library");
}

void ConlangWindow::openLibrary(const std::string& folder) {
    lib_.reset();
    libFolder_ = folder;
    libError_.clear();
    std::error_code ec;
    if (!std::filesystem::exists(std::filesystem::path(widen(folder)) / L"library.db", ec)) {
        libError_ = "There's no Writing Studio library at " + folder + ". Open Writing Studio once to make one, or choose another.";
        invalidate();
        return;
    }
    studio::OpenResult r;
    lib_ = studio::Library::open(folder, r, false);   // no backup: Writing Studio keeps those
    if (!lib_) libError_ = "The library couldn't be opened: " + r.error;
    // The first world (or book) with languages, else the first world.
    scopeKey_.clear();
    langId_.clear();
    if (lib_) {
        const auto sc = scopes();
        for (const auto& s : sc)
            if (!lib_->setting(keyOf(s)).empty()) { scopeKey_ = keyOf(s); break; }
        if (scopeKey_.empty() && !sc.empty()) scopeKey_ = keyOf(sc[0]);
        if (!langs().empty()) langId_ = langs()[0].id;
    }
    invalidate();
}

void ConlangWindow::chooseLibrary() {
    std::wstring dir;
    if (!openFile(hwnd(), L"Writing Studio's library folder", nullptr, 0, dir, true)) return;
    openLibrary(narrow(dir));
}

std::vector<ConlangWindow::Scope> ConlangWindow::scopes() const {
    std::vector<Scope> out;
    if (!lib_) return out;
    for (const auto& w : lib_->worlds()) if (!w.deleted) out.push_back({w.id, {}, w.name.empty() ? "Untitled world" : w.name});
    for (const auto& b : lib_->books())
        if (!b.deleted && b.worldId.empty()) out.push_back({{}, b.id, b.title.empty() ? "Untitled book" : b.title});
    return out;
}

std::string ConlangWindow::keyOf(const Scope& s) const {
    if (!s.world.empty()) return "conlangs:world:" + s.world;
    return "conlangs:book:" + s.book;
}

const std::vector<Language>& ConlangWindow::langs() {
    static const std::vector<Language> none;
    if (!lib_ || scopeKey_.empty()) return none;
    std::string raw = lib_->setting(scopeKey_);
    if (raw != cachedRaw_) {
        cached_ = studio::conlang::fromJson(raw);
        cachedRaw_ = std::move(raw);
    }
    return cached_;
}

const Language* ConlangWindow::lang() {
    for (const auto& l : langs()) if (l.id == langId_) return &l;
    return nullptr;
}

void ConlangWindow::editAll(const std::function<void(std::vector<Language>&)>& change, const std::wstring& what) {
    if (!lib_ || scopeKey_.empty()) return;
    const std::string before = lib_->setting(scopeKey_);   // fresh: Writing Studio may have changed it
    auto all = studio::conlang::fromJson(before);
    change(all);
    const std::string after = studio::conlang::toJson(all);
    if (after == before) { invalidate(); return; }
    if (!lib_->setSetting(scopeKey_, after)) { flash(widen("Not saved: " + lib_->lastError()), 8); return; }
    undo_.push_back({scopeKey_, before});
    if (undo_.size() > 100) undo_.erase(undo_.begin());
    if (!what.empty()) flashUndo(what, [this] { undo(); });
    invalidate();
}

void ConlangWindow::edit(const std::function<void(Language&)>& change, const std::wstring& what) {
    const std::string id = langId_;
    editAll([&](std::vector<Language>& all) {
        for (auto& l : all) if (l.id == id) change(l);
    }, what);
}

void ConlangWindow::editChecked(const std::function<void(Language&)>& change, const std::wstring& what) {
    const Language* cur = lang();
    if (!cur) return;
    Language after = *cur;
    change(after);
    const auto was = ph::brokenWords(*cur), now = ph::brokenWords(after);
    std::vector<std::string> newly;
    for (std::size_t i : now)
        if (std::find(was.begin(), was.end(), i) == was.end() && i < after.words.size()) newly.push_back(after.words[i].word);
    if (!newly.empty()) {
        std::wstring list;
        for (std::size_t i = 0; i < newly.size() && i < 12; ++i) list += (i ? L", " : L"") + widen(newly[i]);
        if (newly.size() > 12) list += L" and " + std::to_wstring(newly.size() - 12) + L" more";
        if (cjui::messageBox(hwnd(), L"This change makes " + std::to_wstring(newly.size()) + (newly.size() == 1 ? L" word" : L" words") +
                                         L" break the language's rules: " + list + L".\n\nThey'll be marked with a red dot on Words. Make the change anyway?",
                             L"Words that would break", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
            return;
    }
    edit(change, what);
}

void ConlangWindow::fillPronunciations() {
    const Language* l = lang();
    if (!l) return;
    if (l->consonants.empty() && l->vowels.empty()) {
        flash(L"Give the language its sounds first (on Sounds, or Suggest sounds from the words), with how each is spelt.", 8);
        return;
    }
    int can = 0;
    std::vector<std::string> cannot;
    for (const auto& w : l->words) {
        if (!w.pronunciation.empty()) continue;
        const auto u = ph::unspell(*l, w.word);
        if (u.unread.empty()) ++can;
        else cannot.push_back(w.word + " (" + u.unread + ")");
    }
    if (!can && cannot.empty()) { flash(L"Every word already has a pronunciation.", 5); return; }
    std::wstring msg = std::to_wstring(can) + (can == 1 ? L" word gets" : L" words get") + L" a pronunciation read from its spelling.";
    if (!cannot.empty()) {
        msg += L"\n\n" + std::to_wstring(cannot.size()) + L" can't be read, as no sound is spelt with these letters: ";
        for (std::size_t i = 0; i < cannot.size() && i < 12; ++i) msg += (i ? L", " : L"") + widen(cannot[i]);
        if (cannot.size() > 12) msg += L" and " + std::to_wstring(cannot.size() - 12) + L" more";
        msg += L". They're left as they are.";
    }
    if (!can) { cjui::messageBox(hwnd(), msg, L"Pronunciations from spellings", MB_OK | MB_ICONINFORMATION); return; }
    if (cjui::messageBox(hwnd(), msg + L"\n\nFill them in?", L"Pronunciations from spellings", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    edit([](Language& x) {
        for (auto& w : x.words)
            if (w.pronunciation.empty()) {
                const auto u = ph::unspell(x, w.word);
                if (u.unread.empty()) w.pronunciation = u.ipa;
            }
    }, L"Filled in " + std::to_wstring(can) + L" pronunciations.");
}

void ConlangWindow::suggestSoundsFromWords() {
    const Language* l = lang();
    if (!l) return;
    const auto sug = ph::suggestSounds(*l);
    if (sug.empty()) {
        flash(l->words.empty() ? L"There are no words to suggest sounds from." : L"Its words use no letters that aren't already its sounds.", 6);
        return;
    }
    std::wstring list;
    for (std::size_t i = 0; i < sug.size(); ++i)
        list += L"\n  " + widen(sug[i].spelling) + L"  →  [" + widen(sug[i].ipa) + L"]  " + (sug[i].vowel ? L"vowel, " : L"") +
                std::to_wstring(sug[i].count) + (sug[i].count == 1 ? L" word" : L" words");
    if (cjui::messageBox(hwnd(), L"These letters in its words usually stand for these sounds:" + list +
                                     L"\n\nAdd them as its sounds, each spelt as in the words? It's a starting point: change any on the chart "
                                     L"afterwards, then Fill in pronunciations on Words.",
                         L"Sounds from the words", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
        return;
    edit([&](Language& x) {
        for (const auto& s : sug) {
            bool have = false;
            for (auto* all : {&x.consonants, &x.vowels})
                for (auto& p : *all) have = have || p.ipa == s.ipa;
            if (have) continue;   // two spellings for one sound: the commoner stays
            studio::conlang::Phoneme p;
            p.ipa = s.ipa;
            if (s.spelling != s.ipa) p.spellings = {s.spelling};
            (s.vowel ? x.vowels : x.consonants).push_back(p);
        }
    }, L"Added the sounds.");
}

void ConlangWindow::tryChange(int rule) {
    const Language* l = lang();
    if (!l) return;
    std::wstring v = tryWord_;
    if (!cjui::askText(hwnd(), rule < 0 ? L"Try a word through every change" : L"Try this change on a word",
                       L"A pronunciation in the IPA, or a word of the older language as it's spelt.", v, L"Try it") || v.empty())
        return;
    tryWord_ = v;
    const Language* parent = nullptr;
    for (const auto& x : langs()) if (x.id == l->parent) parent = &x;
    std::string ipa = narrow(v);
    if (parent)
        for (const auto& w : parent->words) if (w.word == ipa && !w.pronunciation.empty()) ipa = w.pronunciation;
    Language classes = parent ? *parent : *l;
    for (auto& [k, cl] : l->classes) classes.classes.emplace(k, cl);
    std::vector<std::string> rules;
    if (rule < 0) rules = l->changes;
    else if (rule < (int)l->changes.size()) rules = {l->changes[(size_t)rule]};
    const auto r = ph::applyChanges(classes, rules, ipa);
    std::wstring msg = L"/" + widen(ipa) + L"/";
    if (r.steps.empty()) msg += L" doesn't change.";
    for (const auto& [ruleText, form] : r.steps) msg += L"\n→ /" + widen(form) + L"/   by " + widen(ruleText);
    if (!r.steps.empty()) msg += L"\n\nIt would be written " + widen(ph::spell(*l, r.ipa)) + L".";
    cjui::messageBox(hwnd(), msg, L"Trying the change", MB_OK | MB_ICONINFORMATION);
}

void ConlangWindow::undo() {
    if (undo_.empty() || !lib_) return;
    const auto [key, text] = undo_.back();
    undo_.pop_back();
    lib_->setSetting(key, text);
    invalidate();
}

void ConlangWindow::newLanguage() {
    if (!lib_ || scopeKey_.empty()) return;
    std::wstring name = L"New language";
    if (!cjui::askText(hwnd(), L"A new language", L"Its name, as your books and Writing Studio call it.", name, L"Make it") || name.empty()) return;
    std::string id;
    editAll([&](std::vector<Language>& all) {
        Language l;
        l.id = studio::conlang::newId(all);
        l.name = narrow(name);
        l.shapes = {"(C)V(C)"};
        l.systems = {"Standard"};
        id = l.id;
        all.push_back(l);
    });
    langId_ = id;
    page_ = Page::Sounds;
    flash(L"Click sounds on the chart to give it its sounds, then make or add words.", 7);
}

void ConlangWindow::renameLanguage() {
    const Language* l = lang();
    if (!l) return;
    std::wstring name = widen(l->name);
    if (!cjui::askText(hwnd(), L"Rename the language", L"Its name.", name, L"Rename") || name.empty()) return;
    edit([&](Language& x) { x.name = narrow(name); });
}

void ConlangWindow::deleteLanguage() {
    const Language* l = lang();
    if (!l) return;
    if (cjui::messageBox(hwnd(), L"Delete “" + widen(l->name) + L"” and its " + std::to_wstring(l->words.size()) +
                                     L" words? Writing Studio's spell checker stops knowing them. Ctrl+Z puts it back.",
                         L"Delete the language", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
        return;
    const std::string id = langId_;
    editAll([&](std::vector<Language>& all) { all.erase(std::remove_if(all.begin(), all.end(), [&](const Language& x) { return x.id == id; }), all.end()); },
            L"Deleted the language.");
    langId_ = langs().empty() ? std::string() : langs()[0].id;
}

void ConlangWindow::onTimer(UINT_PTR id) {
    if (id == kPlayTimer) {   // the next word once the last has finished
        wchar_t mode[64] = L"";
        const bool open = mciSendStringW(L"status nrplay mode", mode, 64, nullptr) == 0;
        if (open && std::wstring(mode) == L"playing") return;
        while (!playQueue_.empty()) {
            const int i = playQueue_.front();
            playQueue_.erase(playQueue_.begin());
            const Language* l = lang();
            if (!l || i < 0 || i >= (int)l->words.size() || l->words[(size_t)i].recording.empty()) continue;
            selWord_ = i;
            playSound("#" + std::to_string(i));
            invalidate();
            return;
        }
        stopPlayAll();
        return;
    }
    if (id != kReloadTimer || !lib_) return;
    // Writing Studio's changes: the languages are read again when their text changes (each frame asks); worlds and books
    // added there, now and then.
    static int n = 0;
    if (++n % 15 == 0) lib_->reload();
    invalidate();
}

// ------------------------------------------------------------------ sounds

void ConlangWindow::toggleSound(const std::string& ipa) {
    const ph::Sound* s = ph::find(ipa);
    if (!s) return;
    editChecked([&](Language& l) {
        auto& list = s->kind == ph::Kind::Vowel ? l.vowels : l.consonants;
        auto it = std::find_if(list.begin(), list.end(), [&](const studio::conlang::Phoneme& p) { return p.ipa == ipa; });
        if (it != list.end()) list.erase(it);
        else { studio::conlang::Phoneme p; p.ipa = ipa; list.push_back(p); }
    });
    selSound_ = ipa;
}

// Opens a sound for MCI: the device is chosen by the file's type (WAV, MP3, M4A…), else DirectShow's is tried. On a
// failure `err` says what Windows said.
static bool mciOpenSound(const std::wstring& alias, const std::wstring& file, std::wstring& err) {
    mciSendStringW((L"close " + alias).c_str(), nullptr, 0, nullptr);
    MCIERROR e = mciSendStringW((L"open \"" + file + L"\" alias " + alias).c_str(), nullptr, 0, nullptr);
    if (e != 0) {
        mciSendStringW((L"close " + alias).c_str(), nullptr, 0, nullptr);
        e = mciSendStringW((L"open \"" + file + L"\" type mpegvideo alias " + alias).c_str(), nullptr, 0, nullptr);
    }
    if (e != 0) {
        wchar_t buf[256] = L"";
        mciGetErrorStringW(e, buf, 256);
        err = buf;
        return false;
    }
    return true;
}

// A recording is kept for a sound (its IPA) or, with a key like "#12", for the word at that place in the list (0.158).
static const std::string* recordingOf(const Language& l, const std::string& key) {
    if (!key.empty() && key[0] == '#') {
        const size_t i = (size_t)std::atoi(key.c_str() + 1);
        return i < l.words.size() && !l.words[i].recording.empty() ? &l.words[i].recording : nullptr;
    }
    auto it = l.recordings.find(key);
    return it == l.recordings.end() ? nullptr : &it->second;
}
static void setRecordingOf(Language& l, const std::string& key, const std::string& value) {
    if (!key.empty() && key[0] == '#') {
        const size_t i = (size_t)std::atoi(key.c_str() + 1);
        if (i < l.words.size()) l.words[i].recording = value;
    } else if (value.empty()) l.recordings.erase(key);
    else l.recordings[key] = value;
}

// Plays the sound: the writer's own recording, else the one shipped in sounds\ beside the app, else nothing to play.
void ConlangWindow::playSound(const std::string& ipa) {
    const Language* l = lang();
    std::wstring file;
    mciSendStringW(L"close nrplay", nullptr, 0, nullptr);   // before its file is copied over
    if (l && lib_) {
        if (const std::string* rec = recordingOf(*l, ipa)) {
            const std::string blob = rec->substr(0, 64), ext = rec->size() > 65 ? rec->substr(65) : "wav";
            const std::string src = lib_->blobPath(blob);
            std::error_code ec;
            if (!src.empty() && std::filesystem::exists(std::filesystem::u8path(src), ec)) {
                const std::wstring f = tempDir() + L"\\northray-" + widen(blob.substr(0, 16)) + L"." + widen(ext);   // one file per recording
                if (CopyFileW(std::filesystem::u8path(src).wstring().c_str(), f.c_str(), FALSE)) file = f;
            }
        }
    }
    if (file.empty() && !ipa.empty() && ipa[0] != '#') {
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const std::wstring dir = std::filesystem::path(exe).parent_path().wstring() + L"\\sounds\\";
        const ph::Sound* s = ph::find(ipa);
        if (s) {
            std::wstring name = widen(s->name);
            for (auto& c : name) if (c == L' ') c = L'_';
            for (const wchar_t* ext : {L".mp3", L".wav"})
                if (GetFileAttributesW((dir + name + ext).c_str()) != INVALID_FILE_ATTRIBUTES) { file = dir + name + ext; break; }
        }
    }
    if (file.empty() && l && recordingOf(*l, ipa)) {
        flash(L"That recording isn't in the library any more, or couldn't be copied to play it. Record or choose it again.", 8);
        return;
    }
    if (file.empty()) {
        flash(!ipa.empty() && ipa[0] == '#' ? L"No recording of this word yet. Use your own: Choose a recording… or Record."
                                            : L"No recording of this sound yet. Use your own: Choose a recording… or Record.", 6);
        return;
    }
    std::wstring err;
    if (!mciOpenSound(L"nrplay", file, err)) {
        flash(L"That recording couldn't be played: " + err, 8);
        return;
    }
    if (mciSendStringW(L"play nrplay from 0", nullptr, 0, nullptr) != 0) flash(L"That recording couldn't be played.", 6);
}

void ConlangWindow::playAllWords() {
    const Language* l = lang();
    if (!l) return;
    playQueue_.clear();
    for (size_t i = 0; i < l->words.size(); ++i)
        if (!l->words[i].recording.empty() && matches(l->words[i])) playQueue_.push_back((int)i);
    if (playQueue_.empty()) { flash(L"No word here has a recording yet.", 5); return; }
    mciSendStringW(L"close nrplay", nullptr, 0, nullptr);
    SetTimer(hwnd(), kPlayTimer, 150, nullptr);
    invalidate();
}

void ConlangWindow::stopPlayAll() {
    playQueue_.clear();
    KillTimer(hwnd(), kPlayTimer);
    invalidate();
}

// The next word (after the chosen one, round to the start) with no recording yet, chosen and scrolled to.
void ConlangWindow::nextWithoutRecording() {
    const Language* l = lang();
    if (!l || l->words.empty()) return;
    const size_t n = l->words.size();
    for (size_t k = 1; k <= n; ++k) {
        const size_t i = ((size_t)(selWord_ < 0 ? -1 : selWord_) + k) % n;
        if (!l->words[i].recording.empty() || !matches(l->words[i])) continue;
        int pos = 0;
        for (size_t j = 0; j < i; ++j) pos += matches(l->words[j]) ? 1 : 0;
        selWord_ = (int)i;
        detailsScroll_ = 0;
        scroll_ = std::max(0.0f, pos * 30.0f - 90.0f);
        invalidate();
        return;
    }
    flash(L"Every word here has a recording.", 5);
}

void ConlangWindow::chooseRecording(const std::string& ipa) {
    const COMDLG_FILTERSPEC types[] = {{L"Sound recordings", L"*.wav;*.mp3;*.m4a;*.wma"}};
    std::wstring path;
    if (!lib_ || !openFile(hwnd(), L"Your own recording", types, 1, path)) return;
    const std::string bytes = readAll(path);
    if (bytes.empty() || bytes.size() > 8 * 1024 * 1024) { flash(L"That file is empty or too large for a sound (8 MB at most).", 6); return; }
    std::string ext = lower(narrow(std::filesystem::path(path).extension().wstring()));
    if (!ext.empty() && ext[0] == '.') ext.erase(0, 1);
    const std::string blob = lib_->storeBlob(bytes);
    if (blob.empty()) { flash(L"It couldn't be kept in the library.", 6); return; }
    edit([&](Language& l) { setRecordingOf(l, ipa, blob + "." + ext); }, ipa[0] == '#' ? L"Your recording is used for this word." : L"Your recording is used for this sound.");
}

// Record from the microphone: click to start, again to stop and keep it. A bar shows what the microphone hears; a
// recording with nothing in it isn't kept.
void ConlangWindow::toggleRecording(const std::string& ipa) {
    if (!recording_) {
        std::wstring err;
        if (!mic_.start(err, hwnd())) { flash(L"Recording couldn't start. " + err, 10); return; }
        recording_ = true;
        recordingFor_ = ipa;
        invalidate();
        return;
    }
    recording_ = false;
    float peak = 0;
    const std::string bytes = mic_.stop(&peak);
    invalidate();
    if (bytes.size() < 2000 || !lib_) { flash(L"Nothing was recorded.", 5); return; }
    if (peak < 0.01f) {
        flash(L"The microphone didn't hear anything. Check it isn't muted, that it's the Windows default, and that Windows lets apps use it (Settings > Privacy & security > Microphone).", 12);
        return;
    }
    const std::string blob = lib_->storeBlob(bytes);
    if (blob.empty()) { flash(L"It couldn't be kept in the library.", 6); return; }
    const std::string forIpa = recordingFor_;
    edit([&](Language& l) { setRecordingOf(l, forIpa, blob + ".wav"); }, forIpa[0] == '#' ? L"Your recording is used for this word." : L"Your recording is used for this sound.");
}

// What the microphone hears while recording: its time and a level bar. Returns the height used.
float ConlangWindow::drawMicMeter(float x, float y, float w) {
    wchar_t t[32];
    swprintf(t, 32, L"Recording… %.1f s", mic_.seconds());
    gfx_.text(t, {x, y, w, 20}, Font::Small, pal_.live);
    const Rect bar{x, y + 24, w, 8};
    gfx_.fillRounded(bar, 4, pal_.surface);
    gfx_.fillRounded({bar.x, bar.y, std::max(4.0f, bar.w * std::min(1.0f, std::sqrt(mic_.level()))), bar.h}, 4, mic_.level() < 0.01f ? pal_.inkFaint : pal_.ribbon);
    return 40;
}

// ------------------------------------------------------------------ words

bool ConlangWindow::matches(const Word& w) const {
    if (search_.empty()) return true;
    auto low = [](std::wstring t) { for (auto& c : t) c = (wchar_t)towlower(c); return t; };
    const std::wstring q = low(search_);
    return low(widen(w.word)).find(q) != std::wstring::npos || low(widen(w.meaning)).find(q) != std::wstring::npos ||
           low(widen(w.pronunciation)).find(q) != std::wstring::npos || low(widen(w.part)).find(q) == 0;
}

void ConlangWindow::newWord() {
    const Language* l = lang();
    if (!l) return;
    const bool bySound = !l->consonants.empty() || !l->vowels.empty();
    std::wstring first;
    if (!cjui::askText(hwnd(), L"A new word",
                       bySound ? L"Its pronunciation, in the IPA (kaˈlari: ˈ before the stressed syllable). Its spelling is made from it." : L"The word, as it's written.",
                       first, L"Next") || first.empty())
        return;
    std::wstring meaning;
    if (!cjui::askText(hwnd(), L"What it means", L"Its meaning in English (a word or two: “house”, “to sing”).", meaning, L"Add it")) return;
    Word w;
    if (bySound) {
        w.pronunciation = narrow(first);
        w.word = ph::spell(*l, w.pronunciation);
    } else w.word = narrow(first);
    w.meaning = narrow(meaning);
    edit([&](Language& x) { x.words.push_back(w); });
    const auto& words = lang()->words;
    for (size_t i = 0; i < words.size(); ++i) if (words[i].word == w.word && words[i].meaning == w.meaning) selWord_ = (int)i;
    if (bySound) {
        const auto pr = ph::check(*lang(), w.pronunciation);
        if (!pr.empty()) flash(widen(pr[0].text), 7);
    }
}

void ConlangWindow::editWordField(int index, int fieldNo) {
    const Language* l = lang();
    if (!l || index < 0 || index >= (int)l->words.size()) return;
    const Word& w = l->words[(size_t)index];
    static const wchar_t* names[] = {L"The word", L"Its pronunciation", L"What it means", L"Part of speech", L"Notes"};
    static const wchar_t* help[] = {L"How it's written.", L"In the IPA: kaˈlari (ˈ before the stressed syllable).", L"Its meaning in English.",
                                    L"noun, verb, adjective...: its tables follow this.", L"Anything to remember about it."};
    const std::string* cur[] = {&w.word, &w.pronunciation, &w.meaning, &w.part, &w.notes};
    std::wstring v = widen(*cur[fieldNo]);
    if (!cjui::askText(hwnd(), names[fieldNo], help[fieldNo], v, L"Save")) return;
    const std::string key = w.word, meaning = w.meaning;
    const bool respell = fieldNo == 1 && (!l->consonants.empty() || !l->vowels.empty()) && (w.word.empty() || w.word == ph::spell(*l, w.pronunciation));
    edit([&](Language& x) {
        for (auto& y : x.words) {
            if (y.word != key || y.meaning != meaning) continue;
            std::string* f[] = {&y.word, &y.pronunciation, &y.meaning, &y.part, &y.notes};
            *f[fieldNo] = narrow(v);
            if (respell) y.word = ph::spell(x, y.pronunciation);   // spelt from its sounds: kept in step
            break;
        }
    });
}

void ConlangWindow::deleteWord(int index) {
    const Language* l = lang();
    if (!l || index < 0 || index >= (int)l->words.size()) return;
    const std::string key = l->words[(size_t)index].word, meaning = l->words[(size_t)index].meaning;
    edit([&](Language& x) {
        for (auto it = x.words.begin(); it != x.words.end(); ++it)
            if (it->word == key && it->meaning == meaning) { x.words.erase(it); break; }
    }, L"Deleted “" + widen(key) + L"”.");
    selWord_ = -1;
}

// ------------------------------------------------------------------ generator, grammar, history

void ConlangWindow::runGenerator() {
    const Language* l = lang();
    if (!l) return;
    ph::GenOptions o;
    o.minSyllables = genMin_;
    o.maxSyllables = genMax_;
    o.startsWith = genStart_;
    o.endsWith = genEnd_;
    o.count = 24;
    o.seed = genSeed_++;
    o.avoidSimilar = genSimilar_;
    generated_ = ph::generate(*l, o);
    if (generated_.empty())
        flash(l->consonants.empty() || l->vowels.empty() ? L"Give the language some consonants and vowels on Sounds first." :
              L"Its syllable shapes and these choices allow no new words. Try other choices or more sounds.", 7);
    invalidate();
}

void ConlangWindow::newParadigm() {
    if (!lang()) return;
    std::wstring name = L"Noun cases";
    if (!cjui::askText(hwnd(), L"A new table", L"Its name: “Noun cases”, “Present tense”.", name, L"Next") || name.empty()) return;
    std::wstring part = L"noun";
    if (!cjui::askText(hwnd(), L"Which words", L"The part of speech it's for (noun, verb...), as on the words.", part, L"Next")) return;
    std::wstring rows = L"nominative, accusative, genitive";
    if (!cjui::askText(hwnd(), L"Its rows", L"The rows, with commas: cases, persons...", rows, L"Next")) return;
    std::wstring cols = L"singular, plural";
    if (!cjui::askText(hwnd(), L"Its columns", L"The columns, with commas: numbers, tenses... (or leave it empty for one).", cols, L"Make it")) return;
    auto split = [](const std::wstring& s) {
        std::vector<std::string> v;
        std::wstringstream ss(s);
        std::wstring item;
        while (std::getline(ss, item, L',')) {
            while (!item.empty() && iswspace(item.front())) item.erase(item.begin());
            while (!item.empty() && iswspace(item.back())) item.pop_back();
            if (!item.empty()) v.push_back(narrow(item));
        }
        return v;
    };
    std::string id;
    edit([&](Language& l) {
        studio::conlang::Paradigm p;
        for (int n = 1;; ++n) {
            id = "t" + std::to_string(n);
            if (std::none_of(l.paradigms.begin(), l.paradigms.end(), [&](const auto& x) { return x.id == id; })) break;
        }
        p.id = id;
        p.name = narrow(name);
        p.part = narrow(part);
        p.rows = split(rows);
        p.cols = split(cols);
        l.paradigms.push_back(p);
    });
    selParadigm_ = id;
}

// Making the words again keeps any the writer has changed since (0.1.1): the question lists what's added, changed, kept
// and removed before anything happens.
void ConlangWindow::makeDescendantWords() {
    const Language* l = lang();
    if (!l || l->parent.empty()) return;
    const Language* parent = nullptr;
    for (const auto& x : langs()) if (x.id == l->parent) parent = &x;
    if (!parent) return;
    const auto plan = ph::planDerive(*parent, *l);
    auto list = [](const std::vector<std::string>& v) {
        std::wstring t;
        for (std::size_t i = 0; i < v.size() && i < 10; ++i) t += (i ? L", " : L"") + widen(v[i]);
        if (v.size() > 10) t += L" and " + std::to_wstring(v.size() - 10) + L" more";
        return t;
    };
    if (plan.added.empty() && plan.changed.empty() && plan.removed.empty()) {
        flash(plan.kept.empty() ? L"Its words are already up to date with these changes."
                                : L"Its words are up to date; " + std::to_wstring(plan.kept.size()) + L" you've changed are kept as they are.", 6);
        return;
    }
    std::wstring msg = L"Make the words from “" + widen(parent->name) + L"” again?\n";
    if (!plan.added.empty()) msg += L"\nNew (" + std::to_wstring(plan.added.size()) + L"): " + list(plan.added);
    if (!plan.changed.empty()) msg += L"\nChanged (" + std::to_wstring(plan.changed.size()) + L"): " + list(plan.changed);
    if (!plan.removed.empty()) msg += L"\nRemoved, as the older word has gone (" + std::to_wstring(plan.removed.size()) + L"): " + list(plan.removed);
    if (!plan.kept.empty()) msg += L"\nKept as they are, because you've changed them (" + std::to_wstring(plan.kept.size()) + L"): " + list(plan.kept);
    msg += L"\n\nWords of its own stay. Ctrl+Z undoes it.";
    if (cjui::messageBox(hwnd(), msg, L"Make the words", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    const auto words = plan.words;
    edit([&](Language& x) { x.words = words; }, L"Made the words again.");
}

// ------------------------------------------------------------------ input

bool ConlangWindow::onWheel(float x, float y, float deltaLines) {
    auto scrollIn = [&](float& s, float content) { s = std::clamp(s - deltaLines * 40, 0.0f, std::max(0.0f, content)); invalidate(); return true; };
    if (details_.contains(x, y)) return scrollIn(detailsScroll_, detailsContent_);
    if (side_.contains(x, y)) return scrollIn(sideScroll_, sideContent_);
    if (main_.contains(x, y)) return scrollIn(scroll_, content_);
    return false;
}

LRESULT ConlangWindow::onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) {
    if (msg == WM_COPYDATA) {
        const auto* cd = reinterpret_cast<const COPYDATASTRUCT*>(lp);
        if (cd && cd->dwData == kOpenMessage && cd->cbData >= sizeof(wchar_t) && cd->cbData < 65536) {
            handled = true;
            openFromCommand(std::wstring(static_cast<const wchar_t*>(cd->lpData), cd->cbData / sizeof(wchar_t) - 1));
            return TRUE;
        }
        return 0;
    }
    if (msg == WM_CHAR && searchFocused_) {
        handled = true;
        if (wp == VK_BACK) { if (!search_.empty()) search_.pop_back(); }
        else if (wp == VK_ESCAPE) { search_.clear(); searchFocused_ = false; }
        else if (wp == VK_RETURN) searchFocused_ = false;
        else if (wp >= 32 && search_.size() < 60) search_ += (wchar_t)wp;
        scroll_ = 0;
        invalidate();
        return 0;
    }
    if (msg == WM_LBUTTONDOWN && searchFocused_) searchFocused_ = false;   // a click elsewhere (the box's own click sets it again)
    if (msg == WM_ACTIVATE && LOWORD(wp) != WA_INACTIVE && lib_) { lib_->reload(); invalidate(); }
    return 0;
}

bool ConlangWindow::onKeyDown(WPARAM vk, bool ctrl, bool) {
    if (searchFocused_ && !ctrl) return vk != VK_TAB;
    if (ctrl && vk == 'Z') { undo(); return true; }
    if (ctrl && vk == 'F') { page_ = Page::Words; searchFocused_ = true; invalidate(); return true; }
    if (ctrl && vk == 'N') { if (page_ == Page::Words) newWord(); else newLanguage(); return true; }
    if (ctrl && vk == 'G') { page_ = Page::Generator; runGenerator(); return true; }
    if (ctrl && vk >= '1' && vk <= '5') { page_ = (Page)(vk - '1'); scroll_ = 0; invalidate(); return true; }
    return false;
}

// ------------------------------------------------------------------ drawing

float ConlangWindow::chip(const std::string& id, float x, float y, const std::wstring& label, bool on, std::function<void()> act, const std::wstring& tip) {
    const float w = gfx_.measureWidth(label, Font::Small) + 20;
    const Rect b{x, y, w, 26};
    addHit(id, b, std::move(act));
    if (!tip.empty()) tooltip(id, tip);
    gfx_.fillRounded(b, 7, on ? pal_.ribbon.withAlpha(0.18f) : pal_.surface.withAlpha(0.5f + 0.5f * hoverAmount(id)));
    gfx_.strokeRounded(b, 7, on ? pal_.ribbon : pal_.rule);
    gfx_.text(label, b, Font::Small, pal_.ink, {Align::Center, false, false, true});
    if (focused(id)) focusRing(b);
    return w + 6;
}

// A labelled value with Edit…: returns the height used.
float ConlangWindow::field(float x, float y, float w, const std::wstring& label, const std::wstring& value, const std::string& id, std::function<void()> editIt) {
    gfx_.text(label, {x, y, w, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
    const float vh = std::max(22.0f, gfx_.measureHeight(value.empty() ? L"—" : value, w - 70, Font::Body));
    gfx_.text(value.empty() ? L"—" : value, {x, y + 17, w - 70, vh}, Font::Body, value.empty() ? pal_.inkFaint : pal_.ink);
    linkButton(id, x + w - 62, y + 14, L"Edit…", std::move(editIt));
    return 17 + vh + 10;
}

void ConlangWindow::drawFrame(float W, float H) {
    drawTop({0, 0, W, kTopH});
    const Rect inner = beginZoomArea({0, kTopH, W, H - kTopH});
    side_ = {inner.x, inner.y, kSideW, inner.h};
    drawSide(side_);
    const bool withDetails = page_ == Page::Sounds || page_ == Page::Words;
    const float dw = withDetails ? std::min(kDetailsW, std::max(260.0f, inner.w * 0.27f)) : 0;
    const Rect centre{inner.x + kSideW, inner.y, inner.w - kSideW - dw, inner.h};
    gfx_.fill(centre, pal_.paper);
    if (!lib_) {
        gfx_.text(widen(libError_.empty() ? std::string("Opening the library…") : libError_), centre.inset(40), Font::Body, pal_.inkMuted, {Align::Center, true, false, true});
        linkButton("lib:choose", centre.x + centre.w / 2 - 90, centre.y + centre.h / 2 + 60, L"Choose the library folder…", [this] { chooseLibrary(); });
    } else if (!lang()) {
        gfx_.text(L"Choose a language on the left, or make one with + New language.", centre.inset(40), Font::Body, pal_.inkMuted, {Align::Center, true, false, true});
    } else {
        drawTabs({centre.x, centre.y, centre.w, 48});
        main_ = {centre.x, centre.y + 48, centre.w, centre.h - 48};
        gfx_.pushClip(main_);
        setHitClip(main_);
        switch (page_) {
            case Page::Sounds: drawSounds(main_); break;
            case Page::Words: drawWords(main_); break;
            case Page::Generator: drawGenerator(main_); break;
            case Page::Grammar: drawGrammar(main_); break;
            case Page::History: drawHistory(main_); break;
        }
        clearHitClip();
        gfx_.popClip();
        if (withDetails) {
            details_ = {inner.right() - dw, inner.y, dw, inner.h};
            gfx_.fill(details_, pal_.sunken);
            gfx_.line(details_.x + 0.5f, details_.y, details_.x + 0.5f, details_.bottom(), pal_.rule);
            gfx_.pushClip(details_);
            setHitClip(details_);
            if (page_ == Page::Sounds) drawSoundDetails(details_);
            else drawWordDetails(details_);
            clearHitClip();
            gfx_.popClip();
        } else details_ = {};
    }
    drawToast(inner);
    endZoomArea();
}

void ConlangWindow::drawTop(const Rect& r) {
    nr::nightSky(gfx_, r, 0, 0.9f, 31);
    nr::auroraBand(gfx_, {r.x, r.y, r.w, 3}, pal_.dark);
    gfx_.text(L"NorthRay Conlang", {r.x + 18, r.y, 230, r.h}, Font::Wordmark, nr::kNightInk, {Align::Left, false, false, true});
    const float right = r.right() - drawCaptionButtons(r, true) - 12;
    std::wstring note = lib_ ? L"Writing Studio's library: " + widen(libFolder_) + L". Changes are saved there at once." : std::wstring();
    gfx_.text(note, {r.x + 260, r.y, std::max(0.0f, right - r.x - 260), r.h}, Font::Small, nr::kNightMuted, {Align::Right, false, true, true});
}

void ConlangWindow::drawSide(const Rect& r) {
    gfx_.fill(r, pal_.sunken);
    gfx_.line(r.right() - 0.5f, r.y, r.right() - 0.5f, r.bottom(), pal_.rule);
    gfx_.pushClip(r);
    setHitClip(r);
    const float x = r.x + 14, w = r.w - 28;
    float y = r.y + 16 - sideScroll_;
    if (lib_) {
        for (const Scope& s : scopes()) {
            const std::string key = keyOf(s);
            const bool on = key == scopeKey_;
            const std::string id = "scope:" + key;
            const Rect rr{x - 6, y, w + 12, 28};
            addHit(id, rr, [this, key] {
                if (key == scopeKey_) return;
                scopeKey_ = key;
                cachedRaw_ = "\x01";
                langId_ = langs().empty() ? std::string() : langs()[0].id;
                selWord_ = -1;
                generated_.clear();
                invalidate();
            });
            if (on || hoverAmount(id) > 0.01f) gfx_.fillRounded(rr, 8, on ? pal_.ribbon.withAlpha(0.12f) : pal_.surface.withAlpha(hoverAmount(id)));
            gfx_.text(widen(s.label), {rr.x + 10, rr.y, rr.w - 20, rr.h}, on ? Font::BodyStrong : Font::Body, pal_.ink, {Align::Left, false, true, true});
            if (focused(id)) focusRing(rr);
            y += 30;
            if (on) {
                for (const auto& l : langs()) {
                    const std::string lid = "lang:" + l.id;
                    const Rect lr{x + 10, y, w - 10, 26};
                    addHit(lid, lr, [this, id2 = l.id] { langId_ = id2; selWord_ = -1; selSound_.clear(); generated_.clear(); scroll_ = 0; invalidate(); });
                    const bool sel = l.id == langId_;
                    if (sel || hoverAmount(lid) > 0.01f) gfx_.fillRounded(lr, 7, sel ? pal_.ribbon.withAlpha(0.2f) : pal_.surface.withAlpha(hoverAmount(lid)));
                    gfx_.text(widen(l.name), {lr.x + 10, lr.y, lr.w - 60, lr.h}, Font::Small, pal_.ink, {Align::Left, false, true, true});
                    gfx_.text(std::to_wstring(l.words.size()), {lr.right() - 48, lr.y, 40, lr.h}, Font::Small, pal_.inkFaint, {Align::Right, false, false, true});
                    if (focused(lid)) focusRing(lr);
                    y += 28;
                }
                linkButton("side:newlang", x + 10, y + 2, L"+ New language", [this] { newLanguage(); });
                y += 36;
                if (lang()) {
                    float bx = x + 10;
                    bx += linkButton("side:rename", bx, y, L"Rename…", [this] { renameLanguage(); });
                    linkButton("side:delete", bx, y, L"Delete…", [this] { deleteLanguage(); });
                    y += 38;
                }
            }
        }
        if (scopes().empty()) y += gfx_.text(L"The library has no worlds or books yet. Make one in Writing Studio; its languages are kept with it.", {x, y, w, 80}, Font::Small, pal_.inkMuted) + 8;
        y += 10;
        linkButton("side:library", x, y, L"Another library…", [this] { chooseLibrary(); });
        y += 40;
    }
    sideContent_ = std::max(0.0f, y + sideScroll_ - r.bottom());
    clearHitClip();
    gfx_.popClip();
}

void ConlangWindow::drawTabs(const Rect& r) {
    gfx_.line(r.x, r.bottom() - 0.5f, r.right(), r.bottom() - 0.5f, pal_.rule);
    static const wchar_t* names[] = {L"Sounds", L"Words", L"Generator", L"Grammar", L"History"};
    float x = r.x + 16;
    for (int i = 0; i < 5; ++i) {
        const std::string id = "tab:" + std::to_string(i);
        const float w = gfx_.measureWidth(names[i], Font::BodyStrong) + 28;
        const Rect t{x, r.y + 8, w, r.h - 8};
        addHit(id, t, [this, i] { page_ = (Page)i; scroll_ = 0; invalidate(); });
        tooltip(id, std::wstring(names[i]) + L"   Ctrl+" + std::to_wstring(i + 1));
        const bool on = (int)page_ == i;
        gfx_.text(names[i], t, on ? Font::BodyStrong : Font::Body, on ? pal_.ink : pal_.inkMuted.mix(pal_.ink, hoverAmount(id)), {Align::Center, false, false, true});
        if (on) gfx_.fill({t.x + 8, r.bottom() - 3, t.w - 16, 3}, pal_.ribbon);
        if (focused(id)) focusRing(t);
        x += w + 4;
    }
}

void ConlangWindow::drawSearch(const Rect& r) {
    addHit("words:search", r, [this] { searchFocused_ = true; invalidate(); });
    gfx_.fillRounded(r, 8, pal_.surface);
    gfx_.strokeRounded(r, 8, searchFocused_ ? pal_.focus : pal_.rule, searchFocused_ ? 1.5f : 1.0f);
    const float cx = r.x + 15, cy = r.y + r.h / 2 - 1;
    gfx_.circle(cx, cy, 5, pal_.inkMuted, false, 1.4f);
    gfx_.line(cx + 3.6f, cy + 3.6f, cx + 7, cy + 7, pal_.inkMuted, 1.6f);
    const Rect tr{r.x + 28, r.y, r.w - 56, r.h};
    if (search_.empty()) gfx_.text(searchFocused_ ? L"" : L"Find a word or a meaning (Ctrl+F)", tr, Font::Small, pal_.inkFaint, {Align::Left, false, true, true});
    else gfx_.text(search_, tr, Font::Small, pal_.ink, {Align::Left, false, true, true});
    if (searchFocused_) {
        const float tw = search_.empty() ? 0 : std::min(tr.w, gfx_.measureWidth(search_, Font::Small));
        gfx_.line(tr.x + tw + 1, r.y + 8, tr.x + tw + 1, r.bottom() - 8, pal_.ink, 1.2f);
    }
    if (!search_.empty()) {
        const Rect xr{r.right() - 26, r.y + 4, 22, r.h - 8};
        addHit("words:clear", xr, [this] { search_.clear(); searchFocused_ = false; invalidate(); });
        gfx_.text(L"×", xr, Font::Body, pal_.inkMuted, {Align::Center, false, false, true});
    }
}

// ---- Sounds: the chart, then the language's syllable shapes, classes, stress and spelling systems

void ConlangWindow::drawSounds(const Rect& r) {
    const Language& L = *lang();
    const float x = r.x + 20, w = r.w - 40;
    float y = r.y + 16 - scroll_;
    std::set<std::string> have;
    for (auto& p : L.consonants) have.insert(p.ipa);
    for (auto& p : L.vowels) have.insert(p.ipa);
    y += gfx_.text(L"Click a sound to give the language it, or take it away. Point at one for what it sounds like; its details are on the right.",
                   {x, y, w, 40}, Font::Small, pal_.inkMuted) + 6;
    if (!L.words.empty()) {
        linkButton("snd:suggest", x, y, L"Suggest sounds from the words…", [this] { suggestSoundsFromWords(); });
        tooltip("snd:suggest", L"For a word list with no sounds yet: the sounds its letters usually stand for, each spelt as in the words");
        y += 38;
    }
    // Consonants: places across, manners down; a cell holds the voiceless then the voiced.
    y += sectionLabel(x, y, w, L"CONSONANTS");
    const auto& places = ph::places();
    const auto& manners = ph::manners();
    const float labelW = 118, cellW = std::max(36.0f, (w - labelW) / (float)places.size()), cellH = 30;
    for (size_t c = 0; c < places.size(); ++c) {
        std::wstring p = widen(places[c]);
        if (p.size() > 6 && cellW < 70) p = p.substr(0, 5) + L".";
        gfx_.text(p, {x + labelW + c * cellW, y, cellW, 16}, Font::Label, pal_.inkFaint, {Align::Center, false, true});
    }
    y += 20;
    auto soundChip = [&](const ph::Sound& s, const Rect& b) {
        const std::string id = std::string("snd:") + s.ipa;
        const bool on = have.count(s.ipa) > 0, sel = selSound_ == s.ipa;
        addHit(id, b, [this, ipa = std::string(s.ipa)] { toggleSound(ipa); });
        tooltip(id, widen(std::string(s.name) + ": " + s.example) + (on ? L"   (click to take it away)" : L"   (click to add it)"));
        gfx_.fillRounded(b, 6, on ? pal_.ribbon.withAlpha(0.22f) : pal_.surface.withAlpha(0.4f + 0.6f * hoverAmount(id)));
        gfx_.strokeRounded(b, 6, sel ? pal_.focus : on ? pal_.ribbon : pal_.rule, sel ? 2.0f : 1.0f);
        gfx_.text(widen(s.ipa), b, Font::Body, on ? pal_.ink : pal_.inkMuted, {Align::Center, false, false, true});
        if (hoverAmount(id) > 0.6f && !sel) selSound_ = s.ipa;   // pointing shows its details
        if (focused(id)) focusRing(b);
    };
    for (const std::string& m : manners) {
        bool any = false;
        for (const auto& s : ph::chart()) if (s.kind == ph::Kind::Consonant && s.manner == m) any = true;
        if (!any) continue;
        gfx_.text(widen(m), {x, y, labelW - 6, cellH}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
        for (size_t c = 0; c < places.size(); ++c) {
            int k = 0;
            for (const auto& s : ph::chart()) {
                if (s.kind != ph::Kind::Consonant || s.manner != m || s.place != places[c]) continue;
                const float half = (cellW - 6) / 2;
                const float bx = x + labelW + c * cellW + 2 + (s.voiced ? half + 2 : 0);
                soundChip(s, {bx, y + 2, half, cellH - 4});
                ++k;
            }
        }
        y += cellH;
    }
    y += 14;
    // Vowels: front, central, back across; close to open down; unrounded then rounded.
    y += sectionLabel(x, y, w, L"VOWELS");
    const auto& backs = ph::vowelBacks();
    const float vCell = std::min(150.0f, (w - labelW) / 3);
    for (size_t c = 0; c < backs.size(); ++c) gfx_.text(widen(backs[c]), {x + labelW + c * vCell, y, vCell, 16}, Font::Label, pal_.inkFaint, {Align::Center, false});
    y += 20;
    for (const std::string& h : ph::vowelHeights()) {
        gfx_.text(widen(h), {x, y, labelW - 6, cellH}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
        for (size_t c = 0; c < backs.size(); ++c)
            for (const auto& s : ph::chart()) {
                if (s.kind != ph::Kind::Vowel || s.manner != h || s.place != backs[c]) continue;
                const float half = std::min(44.0f, (vCell - 10) / 2);
                const float bx = x + labelW + c * vCell + (vCell - 2 * half - 4) / 2 + (s.voiced ? half + 4 : 0);
                soundChip(s, {bx, y + 2, half, cellH - 4});
            }
        y += cellH;
    }
    y += 10;
    // Sounds not on the chart (typed in a word or a class): shown so they can be added too.
    {
        std::vector<std::string> extra;
        for (auto& p : L.consonants) if (!ph::find(p.ipa)) extra.push_back(p.ipa);
        for (auto& p : L.vowels) if (!ph::find(p.ipa)) extra.push_back(p.ipa);
        float cx = x;
        for (auto& e : extra) {
            const float bw = gfx_.measureWidth(widen(e), Font::Body) + 24;
            const std::string id = "snd:" + e;
            addHit(id, {cx, y, bw, 26}, [this, e] { selSound_ = e; invalidate(); });
            gfx_.fillRounded({cx, y, bw, 26}, 6, pal_.ribbon.withAlpha(0.22f));
            gfx_.text(widen(e), {cx, y, bw, 26}, Font::Body, pal_.ink, {Align::Center, false, false, true});
            cx += bw + 6;
        }
        if (!extra.empty()) y += 32;
        linkButton("snd:add", x, y, L"Add a sound not on the chart…", [this] {
            std::wstring v;
            if (!cjui::askText(hwnd(), L"Another sound", L"Its IPA, with any marks (tʰ, aː, ŋʷ). Then say whether it's a vowel.", v, L"Next") || v.empty()) return;
            const int vowel = cjui::choiceBox(hwnd(), L"Is [" + v + L"] a vowel or a consonant?", L"Another sound", {L"Consonant", L"Vowel"}, 0);
            if (vowel < 0) return;
            const std::string ipa = narrow(v);
            edit([&](Language& l) {
                auto& list = vowel == 1 ? l.vowels : l.consonants;
                if (std::none_of(list.begin(), list.end(), [&](const auto& p) { return p.ipa == ipa; })) { studio::conlang::Phoneme p; p.ipa = ipa; list.push_back(p); }
            });
            selSound_ = ipa;
        });
        y += 44;
    }
    // Syllable shapes.
    y += sectionLabel(x, y, w, L"SYLLABLES");
    y += gfx_.text(L"The shapes a syllable can take: C a consonant, V a vowel, other capitals your own classes, brackets for parts that can be "
                   L"left out. (C)V(C) allows V, CV, VC and CVC. Words are checked against them and the generator follows them; *3 after a shape "
                   L"makes it three times as common in new words (CV*3).",
                   {x, y, w, 60}, Font::Small, pal_.inkMuted) + 8;
    {
        float cx = x;
        for (size_t i = 0; i < L.shapes.size(); ++i) {
            const std::wstring s = widen(L.shapes[i]);
            const float bw = gfx_.measureWidth(s, Font::Body) + 40;
            if (cx + bw > x + w) { cx = x; y += 32; }
            const Rect b{cx, y, bw, 26};
            gfx_.fillRounded(b, 7, pal_.surface);
            gfx_.strokeRounded(b, 7, pal_.rule);
            gfx_.text(s, {b.x + 10, b.y, bw - 30, 26}, Font::Body, pal_.ink, {Align::Left, false, false, true});
            const std::string id = "shape:x" + std::to_string(i);
            addHit(id, {b.right() - 24, b.y, 22, 26}, [this, i] { editChecked([i](Language& l) { if (i < l.shapes.size()) l.shapes.erase(l.shapes.begin() + i); }); });
            tooltip(id, L"Take this shape away");
            gfx_.text(L"×", {b.right() - 24, b.y, 20, 26}, Font::Body, pal_.inkMuted.mix(pal_.ink, hoverAmount(id)), {Align::Center, false, false, true});
            cx += bw + 6;
        }
        linkButton("shape:add", cx, y, L"+ Shape…", [this] {
            std::wstring v = L"CVC";
            if (!cjui::askText(hwnd(), L"A syllable shape", L"Capitals for classes (C, V and your own), brackets for parts that can be left out: CV, CVC, (C)V(N).", v, L"Add it") || v.empty()) return;
            edit([&](Language& l) { l.shapes.push_back(narrow(v)); });
        });
        y += 40;
    }
    // Classes of its own.
    y += sectionLabel(x, y, w, L"CLASSES");
    y += gfx_.text(L"Groups of sounds for the shapes and sound changes, named by a capital letter: N = m n for nasals, L = l r. C and V are its consonants and vowels.",
                   {x, y, w, 50}, Font::Small, pal_.inkMuted) + 8;
    for (const auto& [k, v] : L.classes) {
        y += gfx_.text(widen(k + " = " + v), {x, y, w - 160, 24}, Font::Body, pal_.ink, {Align::Left, false, true, true});
        float bx = x + w - 150;
        bx += linkButton("cls:e" + k, bx, y - 22, L"Edit…", [this, k = k, v = v] {
            std::wstring t = widen(v);
            if (!cjui::askText(hwnd(), L"Class " + widen(k), L"Its sounds, with spaces between: m n ŋ.", t, L"Save")) return;
            editChecked([&](Language& l) { l.classes[k] = narrow(t); });
        });
        linkButton("cls:d" + k, bx, y - 22, L"Remove", [this, k = k] { editChecked([&](Language& l) { l.classes.erase(k); }); });
        y += 8;
    }
    linkButton("cls:add", x, y, L"+ Class…", [this] {
        std::wstring v = L"N = m n";
        if (!cjui::askText(hwnd(), L"A class of sounds", L"A capital letter, =, then its sounds: N = m n ŋ.", v, L"Add it")) return;
        const std::string t = narrow(v);
        const size_t eq = t.find('=');
        std::string k = eq == std::string::npos ? std::string() : t.substr(0, eq);
        k.erase(std::remove(k.begin(), k.end(), ' '), k.end());
        if (k.size() != 1 || !std::isupper((unsigned char)k[0]) || k == "C" || k == "V") { flash(L"Start it with one capital letter other than C and V, then =.", 6); return; }
        std::string sounds = t.substr(eq + 1);
        while (!sounds.empty() && sounds.front() == ' ') sounds.erase(sounds.begin());
        edit([&](Language& l) { l.classes[k] = sounds; });
    });
    y += 44;
    // Stress.
    y += sectionLabel(x, y, w, L"STRESS");
    {
        float cx = x;
        const std::pair<const char*, const wchar_t*> st[] = {{"", L"Not marked"},          {"first", L"First syllable"},     {"second", L"Second"},
                                                             {"penult", L"Second to last"}, {"antepenult", L"Third to last"}, {"last", L"Last syllable"},
                                                             {"weight", L"By weight"}};
        for (auto& [key, label] : st) {
            const float bw = gfx_.measureWidth(label, Font::Small) + 26;
            if (cx + bw > x + w) { cx = x; y += 32; }
            cx += chip(std::string("stress:") + key, cx, y, label, L.stress == key, [this, k = std::string(key)] { edit([&](Language& l) { l.stress = k; }); },
                       std::string(key) == "weight" ? L"The second to last syllable when it's heavy (ends in a consonant, or has a long vowel or two vowels), "
                                                                         L"else the third to last, as in Latin"
                                                       : L"Where words are stressed unless a pronunciation marks it with ˈ");
        }
        y += 40;
    }
    // Spelling systems.
    y += sectionLabel(x, y, w, L"SPELLING");
    y += gfx_.text(L"How its sounds are written in the Latin alphabet. The first system is how its words are spelt; add others, such as a reader-friendly one, "
                   L"and set each sound's spelling on the right.",
                   {x, y, w, 50}, Font::Small, pal_.inkMuted) + 8;
    {
        const std::vector<std::string> sys = L.systems.empty() ? std::vector<std::string>{"Standard"} : L.systems;
        for (size_t i = 0; i < sys.size(); ++i) {
            gfx_.text(widen(sys[i]) + (i == 0 ? L"  (how words are spelt)" : L""), {x, y, w - 170, 24}, Font::Body, pal_.ink, {Align::Left, false, true, true});
            float bx = x + w - 160;
            bx += linkButton("sys:r" + std::to_string(i), bx, y, L"Rename…", [this, i, n = sys[i]] {
                std::wstring v = widen(n);
                if (!cjui::askText(hwnd(), L"Rename the spelling system", L"Its name.", v, L"Rename") || v.empty()) return;
                edit([&](Language& l) { if (l.systems.empty()) l.systems = {"Standard"}; if (i < l.systems.size()) l.systems[i] = narrow(v); });
            });
            if (i > 0) linkButton("sys:d" + std::to_string(i), bx, y, L"Remove", [this, i] {
                edit([&](Language& l) {
                    if (i < l.systems.size()) l.systems.erase(l.systems.begin() + i);
                    for (auto* list : {&l.consonants, &l.vowels})
                        for (auto& p : *list) if (i < p.spellings.size()) p.spellings.erase(p.spellings.begin() + i);
                });
            });
            y += 34;
        }
        linkButton("sys:add", x, y, L"+ Spelling system…", [this] {
            std::wstring v = L"Reader-friendly";
            if (!cjui::askText(hwnd(), L"Another spelling system", L"Its name.", v, L"Add it") || v.empty()) return;
            edit([&](Language& l) { if (l.systems.empty()) l.systems = {"Standard"}; l.systems.push_back(narrow(v)); });
        });
        y += 44;
    }
    // Pronunciation-guide styles.
    y += sectionLabel(x, y, w, L"PRONUNCIATION GUIDES");
    y += gfx_.text(L"How the guides spell sounds for readers (“kah-LAH-ree”). A style of your own changes any sound's guide spelling, on the right: "
                   L"readers who don't sound an r after a vowel, for example, may need “ar” written differently. The chosen style is used everywhere.",
                   {x, y, w, 60}, Font::Small, pal_.inkMuted) + 8;
    {
        const std::vector<std::string> st = L.guides.empty() ? std::vector<std::string>{"Standard"} : L.guides;
        float cx = x;
        for (std::size_t i = 0; i < st.size(); ++i) {
            const float bw = gfx_.measureWidth(widen(st[i]), Font::Small) + 26;
            if (cx + bw > x + w) { cx = x; y += 32; }
            cx += chip("gs:" + std::to_string(i), cx, y, widen(st[i]), (std::size_t)L.guide == i, [this, i] { edit([i](Language& l) { l.guide = (int)i; }); },
                       L"Show the guides in this style");
        }
        cx += linkButton("gs:add", cx, y, L"+ Style…", [this] {
            std::wstring v = L"Non-rhotic";
            if (!cjui::askText(hwnd(), L"Another guide style", L"Its name. Then choose a sound and set how this style spells it.", v, L"Add it") || v.empty()) return;
            edit([&](Language& l) {
                if (l.guides.empty()) l.guides = {"Standard"};
                l.guides.push_back(narrow(v));
                l.guide = (int)l.guides.size() - 1;
            });
        });
        if (L.guide > 0)
            linkButton("gs:del", cx, y, L"Remove this style", [this] {
                edit([](Language& l) {
                    const std::size_t g = (std::size_t)l.guide;
                    if (g == 0 || g >= l.guides.size()) return;
                    l.guides.erase(l.guides.begin() + g);
                    for (auto* list : {&l.consonants, &l.vowels})
                        for (auto& p : *list) if (g < p.guides.size()) p.guides.erase(p.guides.begin() + g);
                    l.guide = 0;
                });
            });
        y += 44;
    }
    // Sequences it doesn't allow.
    y += sectionLabel(x, y, w, L"NOT ALLOWED");
    y += gfx_.text(L"Runs of sounds its words never have, such as VV (two vowels together) or ŋk. Words with one get a red dot, and the generator avoids them.",
                   {x, y, w, 50}, Font::Small, pal_.inkMuted) + 8;
    {
        float cx = x;
        for (std::size_t i = 0; i < L.banned.size(); ++i) {
            const std::wstring s = widen(L.banned[i]);
            const float bw = gfx_.measureWidth(s, Font::Body) + 40;
            if (cx + bw > x + w) { cx = x; y += 32; }
            const Rect b{cx, y, bw, 26};
            gfx_.fillRounded(b, 7, pal_.surface);
            gfx_.strokeRounded(b, 7, pal_.rule);
            gfx_.text(s, {b.x + 10, b.y, bw - 30, 26}, Font::Body, pal_.ink, {Align::Left, false, false, true});
            const std::string id = "ban:x" + std::to_string(i);
            addHit(id, {b.right() - 24, b.y, 22, 26}, [this, i] { edit([i](Language& l) { if (i < l.banned.size()) l.banned.erase(l.banned.begin() + i); }); });
            tooltip(id, L"Allow it again");
            gfx_.text(L"×", {b.right() - 24, b.y, 20, 26}, Font::Body, pal_.inkMuted.mix(pal_.ink, hoverAmount(id)), {Align::Center, false, false, true});
            cx += bw + 6;
        }
        linkButton("ban:add", cx, y, L"+ Not allowed…", [this] {
            std::wstring v = L"VV";
            if (!cjui::askText(hwnd(), L"A run of sounds it doesn't allow", L"Sounds and class letters: VV, CCC, ŋk, sʃ.", v, L"Add it") || v.empty()) return;
            editChecked([&](Language& l) { l.banned.push_back(narrow(v)); });
        });
        y += 44;
    }
    content_ = std::max(0.0f, y + scroll_ - r.bottom() + 20);
}

void ConlangWindow::drawSoundDetails(const Rect& r) {
    const Language& L = *lang();
    const float x = r.x + 16, w = r.w - 32;
    float y = r.y + 16 - detailsScroll_;
    if (selSound_.empty()) {
        gfx_.text(L"Point at a sound for what it sounds like, how it's written and its recording.", {x, y, w, 80}, Font::Small, pal_.inkMuted);
        detailsContent_ = 0;
        return;
    }
    const ph::Sound* s = ph::find(selSound_);
    bool have = false;
    const studio::conlang::Phoneme* ph0 = nullptr;
    for (auto* list : {&L.consonants, &L.vowels})
        for (auto& p : *list) if (p.ipa == selSound_) { have = true; ph0 = &p; }
    gfx_.text(widen(selSound_), {x, y, w, 54}, Font::Title, pal_.ink, {Align::Left, false});
    y += 58;
    if (s) {
        y += gfx_.text(widen(s->name), {x, y, w, 40}, Font::BodyStrong, pal_.ink) + 4;
        y += gfx_.text(L"Like " + widen(s->example) + L".", {x, y, w, 60}, Font::Body, pal_.inkMuted) + 4;
        y += gfx_.text(L"In a pronunciation guide: “" + widen(s->respell) + L"”", {x, y, w, 30}, Font::Small, pal_.inkFaint) + 10;
    }
    linkButton("sd:play", x, y, L"▶ Listen", [this] { playSound(selSound_); });
    y += 38;
    y += gfx_.text(have ? L"The language has this sound." : L"The language doesn't have this sound.", {x, y, w, 24}, Font::Small, have ? pal_.ink : pal_.inkMuted) + 6;
    linkButton("sd:toggle", x, y, have ? L"Take it away" : L"Add it", [this] {
        if (ph::find(selSound_)) toggleSound(selSound_);
        else edit([&](Language& l) {
            for (auto* list : {&l.consonants, &l.vowels}) list->erase(std::remove_if(list->begin(), list->end(), [&](const auto& p) { return p.ipa == selSound_; }), list->end());
        });
    });
    y += 44;
    // Its spellings.
    if (have && ph0) {
        y += sectionLabel(x, y, w, L"WRITTEN AS");
        const std::vector<std::string> sys = L.systems.empty() ? std::vector<std::string>{"Standard"} : L.systems;
        for (size_t i = 0; i < sys.size(); ++i) {
            const std::string sp = i < ph0->spellings.size() && !ph0->spellings[i].empty() ? ph0->spellings[i] : std::string();
            y += field(x, y, w, widen(sys[i]), widen(sp.empty() ? selSound_ + "  (as it is)" : sp), "sd:sp" + std::to_string(i), [this, i, sp] {
                std::wstring v = widen(sp);
                if (!cjui::askText(hwnd(), L"How it's written", L"The letters for [" + widen(selSound_) + L"] in this system (empty: as it is).", v, L"Save")) return;
                const std::string ipa = selSound_;
                edit([&](Language& l) {
                    for (auto* list : {&l.consonants, &l.vowels})
                        for (auto& p : *list)
                            if (p.ipa == ipa) {
                                if (p.spellings.size() <= i) p.spellings.resize(i + 1);
                                p.spellings[i] = narrow(v);
                            }
                });
            });
        }
        y += 6;
    }
    // How common it is, for the generator, and its guide spelling in the chosen style.
    if (have && ph0) {
        y += sectionLabel(x, y, w, L"HOW COMMON");
        y += gfx_.text(L"In new words from the Generator. Auto makes the sounds earlier in its list a little commoner.", {x, y, w, 40}, Font::Small, pal_.inkMuted) + 6;
        float cx = x;
        for (int wv = 0; wv <= 9; wv += (wv == 0 ? 1 : wv < 3 ? 2 : 3)) {
            const std::wstring label = wv == 0 ? L"Auto" : wv == 1 ? L"Rare" : wv == 3 ? L"Less" : wv == 6 ? L"More" : L"Very";
            const float bw = gfx_.measureWidth(label, Font::Small) + 26;
            if (cx + bw > x + w) { cx = x; y += 32; }
            cx += chip("sd:w" + std::to_string(wv), cx, y, label, ph0->weight == wv, [this, wv] {
                const std::string ipa = selSound_;
                edit([&](Language& l) { for (auto* list : {&l.consonants, &l.vowels}) for (auto& p : *list) if (p.ipa == ipa) p.weight = wv; });
            });
        }
        y += 40;
        const std::size_t gi = (std::size_t)std::max(0, L.guide);
        const std::string gname = gi < L.guides.size() ? L.guides[gi] : std::string("Standard");
        const std::string cur = gi < ph0->guides.size() ? ph0->guides[gi] : std::string();
        y += field(x, y, w, L"IN THE GUIDES (" + widen(gname) + L")", widen(ph::guideSpelling(L, selSound_)) + (cur.empty() ? L"  (the chart's)" : L""),
                   "sd:guide", [this, gi, cur] {
                       std::wstring v = widen(cur);
                       if (!cjui::askText(hwnd(), L"In the pronunciation guides", L"How this style spells [" + widen(selSound_) + L"] for readers (empty: the chart's).", v, L"Save")) return;
                       const std::string ipa = selSound_;
                       edit([&](Language& l) {
                           for (auto* list : {&l.consonants, &l.vowels})
                               for (auto& p : *list)
                                   if (p.ipa == ipa) {
                                       if (p.guides.size() <= gi) p.guides.resize(gi + 1);
                                       p.guides[gi] = narrow(v);
                                   }
                       });
                   });
        y += 6;
    }
    // Its recording.
    y += sectionLabel(x, y, w, L"RECORDING");
    const bool own = L.recordings.count(selSound_) > 0;
    y += gfx_.text(own ? L"Your own recording is used for this sound." :
                         L"No recording of your own. Record one with your microphone or choose a file; NorthRay Conlang doesn't come with recordings yet.",
                   {x, y, w, 60}, Font::Small, pal_.inkMuted) + 8;
    float bx = x;
    bx += linkButton("sd:rec", bx, y, recording_ && recordingFor_ == selSound_ ? L"■ Stop and keep it" : L"● Record", [this] { toggleRecording(selSound_); });
    tooltip("sd:rec", L"Record it with your microphone: click to start, again to stop");
    linkButton("sd:file", bx, y, L"Choose a recording…", [this] { chooseRecording(selSound_); });
    y += 38;
    if (recording_ && recordingFor_ == selSound_) y += drawMicMeter(x, y, w);
    if (own) {
        linkButton("sd:norec", x, y, L"Remove your recording", [this] { const std::string ipa = selSound_; edit([&](Language& l) { l.recordings.erase(ipa); }); });
        y += 38;
    }
    detailsContent_ = std::max(0.0f, y + detailsScroll_ - r.bottom() + 16);
}

// ---- Words

void ConlangWindow::drawWords(const Rect& r) {
    const Language& L = *lang();
    const float x = r.x + 20, w = r.w - 40;
    float y = r.y + 14;
    drawSearch({x, y, std::min(420.0f, w - 150), 32});
    {
        float bx = x + std::min(420.0f, w - 150) + 12;
        bx += linkButton("words:new", bx, y + 2, L"+ New word", [this] { newWord(); });
        tooltip("words:new", L"A word, by its pronunciation or spelling   Ctrl+N");
        bool anyVoice = false, anyBare = false;
        for (const auto& wd : L.words) { anyVoice = anyVoice || !wd.recording.empty(); anyBare = anyBare || wd.recording.empty(); }
        if (anyVoice || !playQueue_.empty()) {
            bx += linkButton("words:playall", bx, y + 2, playQueue_.empty() ? L"▶ Play all" : L"■ Stop", [this] { if (playQueue_.empty()) playAllWords(); else stopPlayAll(); });
            tooltip("words:playall", L"Hear every word that has a recording, one after another (the search narrows them)");
        }
        if (anyVoice && anyBare) {
            bx += linkButton("words:nextrec", bx, y + 2, L"Next without a recording", [this] { nextWithoutRecording(); });
            tooltip("words:nextrec", L"Jump to the next word you haven't recorded yet");
        }
        bool missing = false;
        for (const auto& wd : L.words) missing = missing || wd.pronunciation.empty();
        if (missing && (!L.consonants.empty() || !L.vowels.empty())) {
            linkButton("words:fill", bx, y + 2, L"Fill in pronunciations…", [this] { fillPronunciations(); });
            tooltip("words:fill", L"Words with only a spelling get a pronunciation read from it by the first spelling system");
        }
    }
    y += 46;
    // Column heads.
    const float c1 = x, c2 = x + w * 0.22f, c3 = x + w * 0.42f, c4 = x + w * 0.62f, c5 = x + w * 0.86f;
    gfx_.text(L"WORD", {c1, y, 200, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
    gfx_.text(L"PRONUNCIATION", {c2, y, 200, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
    gfx_.text(L"SAY IT", {c3, y, 200, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
    gfx_.text(L"MEANING", {c4, y, 200, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
    gfx_.text(L"PART", {c5, y, 120, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
    y += 22;
    const Rect list{r.x, y, r.w, r.bottom() - y};
    gfx_.pushClip(list);
    float ry = y - scroll_;
    int shown = 0;
    for (size_t i = 0; i < L.words.size(); ++i) {
        const Word& wd = L.words[i];
        if (!matches(wd)) continue;
        ++shown;
        if (ry > list.bottom()) { ry += 30; continue; }
        if (ry + 30 >= list.y) {
            const std::string id = "word:" + std::to_string(i);
            const Rect row{x - 8, ry, w + 16, 28};
            addHit(id, row, [this, i] { selWord_ = (int)i; detailsScroll_ = 0; invalidate(); });
            const bool sel = (int)i == selWord_;
            if (sel || hoverAmount(id) > 0.01f) gfx_.fillRounded(row, 6, sel ? pal_.ribbon.withAlpha(0.14f) : pal_.surface.withAlpha(hoverAmount(id)));
            const bool problem = !wd.pronunciation.empty() && !ph::check(L, wd.pronunciation).empty();
            if (problem) gfx_.circle(x - 3, ry + 14, 3, pal_.live, true);
            gfx_.text(widen(wd.word), {c1 + 4, ry, c2 - c1 - 8, 28}, Font::BodyStrong, pal_.ink, {Align::Left, false, true, true});
            gfx_.text(wd.pronunciation.empty() ? L"" : L"/" + widen(wd.pronunciation) + L"/", {c2, ry, c3 - c2 - 8, 28}, Font::Body, pal_.inkMuted, {Align::Left, false, true, true});
            gfx_.text(wd.pronunciation.empty() ? L"" : widen(ph::respell(L, wd.pronunciation)), {c3, ry, c4 - c3 - 8, 28}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
            gfx_.text(widen(wd.meaning), {c4, ry, c5 - c4 - 8, 28}, Font::Body, pal_.ink, {Align::Left, false, true, true});
            gfx_.text(widen(wd.part), {c5, ry, x + w - c5 - 18, 28}, Font::Small, pal_.inkFaint, {Align::Left, false, true, true});
            if (!wd.recording.empty()) gfx_.text(L"♪", {x + w - 14, ry, 16, 28}, Font::Small, pal_.ribbon, {Align::Left, false, true});
        }
        ry += 30;
    }
    if (!shown)
        gfx_.text(L.words.empty() ? L"No words yet. + New word adds one; the Generator makes some to choose from." : L"No word or meaning has “" + search_ + L"”.",
                  {x, ry + 10, w, 40}, Font::Small, pal_.inkMuted);
    gfx_.popClip();
    content_ = std::max(0.0f, shown * 30.0f - list.h + 40);
}

void ConlangWindow::drawWordDetails(const Rect& r) {
    const Language& L = *lang();
    const float x = r.x + 16, w = r.w - 32;
    float y = r.y + 16 - detailsScroll_;
    if (selWord_ < 0 || selWord_ >= (int)L.words.size()) {
        y += gfx_.text(std::to_wstring(L.words.size()) + L" words in " + widen(L.name) + L".", {x, y, w, 30}, Font::BodyStrong, pal_.ink) + 6;
        gfx_.text(L"Choose a word for its guide, its spellings, its tables and anything that breaks the language's rules.", {x, y, w, 80}, Font::Small, pal_.inkMuted);
        detailsContent_ = 0;
        return;
    }
    const Word& wd = L.words[(size_t)selWord_];
    const int i = selWord_;
    gfx_.text(widen(wd.word), {x, y, w, 40}, Font::Heading, pal_.ink, {Align::Left, false, true});
    y += 34;
    if (!wd.pronunciation.empty()) {
        y += gfx_.text(L"Say it: " + widen(ph::respell(L, wd.pronunciation)), {x, y, w, 24}, Font::Body, pal_.inkMuted) + 4;
        for (const auto& p : ph::check(L, wd.pronunciation)) {
            gfx_.circle(x + 4, y + 8, 3.5f, pal_.live, true);
            y += gfx_.text(widen(p.text), {x + 14, y, w - 14, 60}, Font::Small, pal_.ink) + 4;
        }
        y += 6;
    }
    y += field(x, y, w, L"WORD", widen(wd.word), "wd:0", [this, i] { editWordField(i, 0); });
    y += field(x, y, w, L"PRONUNCIATION (IPA)", widen(wd.pronunciation), "wd:1", [this, i] { editWordField(i, 1); });
    y += field(x, y, w, L"MEANING", widen(wd.meaning), "wd:2", [this, i] { editWordField(i, 2); });
    y += field(x, y, w, L"PART OF SPEECH", widen(wd.part), "wd:3", [this, i] { editWordField(i, 3); });
    y += field(x, y, w, L"NOTES", widen(wd.notes), "wd:4", [this, i] { editWordField(i, 4); });
    // Its recording (0.158): the writer's own voice for this word.
    {
        const std::string key = "#" + std::to_string(i);
        y += sectionLabel(x, y, w, L"RECORDING");
        y += gfx_.text(wd.recording.empty() ? L"No recording of this word yet. Record it with your microphone or choose a file."
                                            : L"Your own recording of this word.", {x, y, w, 40}, Font::Small, pal_.inkMuted) + 4;
        float bx = x;
        if (!wd.recording.empty()) bx += linkButton("wd:play", bx, y, L"▶ Play", [this, key] { playSound(key); });
        bx += linkButton("wd:rec", bx, y, recording_ && recordingFor_ == key ? L"■ Stop and keep it" : L"● Record", [this, key] { toggleRecording(key); });
        linkButton("wd:file", bx, y, L"Choose a recording…", [this, key] { chooseRecording(key); });
        y += 38;
        if (recording_ && recordingFor_ == key) y += drawMicMeter(x, y, w);
        if (!wd.recording.empty()) {
            linkButton("wd:norec", x, y, L"Remove this recording", [this, key] { edit([&](Language& l) { setRecordingOf(l, key, std::string()); }); });
            y += 38;
        }
    }
    // Its other spellings.
    if (!wd.pronunciation.empty() && L.systems.size() > 1) {
        y += sectionLabel(x, y, w, L"OTHER SPELLINGS");
        for (size_t s = 1; s < L.systems.size(); ++s)
            y += gfx_.text(widen(L.systems[s]) + L": " + widen(ph::spell(L, wd.pronunciation, s)), {x, y, w, 24}, Font::Body, pal_.ink) + 4;
        y += 8;
    }
    // Its tables.
    for (const auto& p : L.paradigms) {
        if (!p.part.empty() && lower(p.part) != lower(wd.part)) continue;
        y += sectionLabel(x, y, w, widen(p.name));
        const auto t = ph::table(L, p, wd);
        const float lw = w * 0.4f, cw = (w - lw) / std::max<size_t>(1, p.cols.size());
        for (size_t c = 0; c < p.cols.size(); ++c) gfx_.text(widen(p.cols[c]), {x + lw + c * cw, y, cw, 16}, Font::Label, pal_.inkFaint, {Align::Left, false, true});
        if (!p.cols.empty()) y += 18;
        for (size_t rr = 0; rr < t.size(); ++rr) {
            gfx_.text(rr < p.rows.size() ? widen(p.rows[rr]) : L"", {x, y, lw - 4, 22}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
            for (size_t c = 0; c < t[rr].size(); ++c) {
                const std::string cell = p.id + "|" + (rr < p.rows.size() ? p.rows[rr] : "") + "|" + (c < p.cols.size() ? p.cols[c] : "");
                const bool own = wd.forms.count(cell) > 0;
                const std::string id = "form:" + cell;
                const Rect b{x + lw + c * cw, y, cw - 4, 22};
                addHit(id, b, [this, cell, cur = t[rr][c]] {
                    const Language* l = lang();
                    if (!l || selWord_ < 0) return;
                    std::wstring v = widen(l->words[(size_t)selWord_].forms.count(cell) ? cur : std::string());
                    if (!cjui::askText(hwnd(), L"This form", L"An irregular form for this word, used instead of the table's rule (empty: the rule's).", v, L"Save")) return;
                    const std::string key = l->words[(size_t)selWord_].word, meaning = l->words[(size_t)selWord_].meaning;
                    edit([&](Language& x2) {
                        for (auto& y2 : x2.words)
                            if (y2.word == key && y2.meaning == meaning) {
                                if (v.empty()) y2.forms.erase(cell);
                                else y2.forms[cell] = narrow(v);
                            }
                    });
                });
                tooltip(id, own ? L"Set by hand for this word (click to change)" : L"By the table's rule (click to give it an irregular form)");
                gfx_.text(widen(t[rr][c]) + (own ? L" *" : L""), b, Font::Body, own ? pal_.ribbon : pal_.ink.mix(pal_.ribbon, hoverAmount(id)), {Align::Left, false, true, true});
            }
            y += 24;
        }
        y += 10;
    }
    // Where it came from.
    if (!wd.from.empty()) {
        y += sectionLabel(x, y, w, L"HISTORY");
        std::wstring h = L"From " + widen(wd.from);
        for (const auto& s : wd.history) h += L" → " + widen(s);
        y += gfx_.text(h, {x, y, w, 80}, Font::Body, pal_.ink) + 10;
    }
    linkButton("wd:delete", x, y, L"Delete the word", [this, i] { deleteWord(i); });
    y += 44;
    detailsContent_ = std::max(0.0f, y + detailsScroll_ - r.bottom() + 16);
}

// ---- Generator

void ConlangWindow::drawGenerator(const Rect& r) {
    const Language& L = *lang();
    const float x = r.x + 20, w = r.w - 40;
    float y = r.y + 16 - scroll_;
    y += gfx_.text(L"Words, or names for people and places, made from " + widen(L.name) + L"'s sounds and syllable shapes. Add the ones you like to the dictionary.",
                   {x, y, w, 40}, Font::Small, pal_.inkMuted) + 10;
    auto row = [&](const wchar_t* label) { gfx_.text(label, {x, y, 130, 26}, Font::Small, pal_.inkMuted, {Align::Left, false, false, true}); };
    row(L"Syllables");
    {
        float cx = x + 130;
        const std::pair<int, int> opts[] = {{1, 1}, {2, 2}, {3, 3}, {1, 2}, {2, 3}, {1, 3}, {3, 4}};
        for (auto [a, b] : opts) {
            const std::wstring label = a == b ? std::to_wstring(a) : std::to_wstring(a) + L"–" + std::to_wstring(b);
            cx += chip("gen:s" + std::to_string(a) + std::to_string(b), cx, y, label, genMin_ == a && genMax_ == b, [this, a, b] { genMin_ = a; genMax_ = b; runGenerator(); });
        }
    }
    y += 34;
    auto edges = [&](const wchar_t* label, std::string& v, const std::string& id) {
        row(label);
        float cx = x + 130;
        for (auto [key, name] : {std::pair<const char*, const wchar_t*>{"", L"Anything"}, {"vowel", L"A vowel"}, {"consonant", L"A consonant"}})
            cx += chip(id + key, cx, y, name, v == key, [this, &v, k = std::string(key)] { v = k; runGenerator(); });
        y += 34;
    };
    edges(L"Starts with", genStart_, "gen:st");
    edges(L"Ends with", genEnd_, "gen:en");
    row(L"As");
    {
        float cx = x + 130;
        cx += chip("gen:words", cx, y, L"Words", !genNames_, [this] { genNames_ = false; invalidate(); });
        chip("gen:names", cx, y, L"Names (capitalised)", genNames_, [this] { genNames_ = true; invalidate(); });
    }
    y += 34;
    row(L"Not like");
    chip("gen:similar", x + 130, y, L"Not one sound away from a word it has", genSimilar_, [this] { genSimilar_ = !genSimilar_; runGenerator(); },
         L"Leave out words that differ from one already in the dictionary by a single sound (kala when there's kara)");
    y += 40;
    linkButton("gen:go", x, y, generated_.empty() ? L"Make some (Ctrl+G)" : L"Make more (Ctrl+G)", [this] { runGenerator(); });
    y += 46;
    for (size_t i = 0; i < generated_.size(); ++i) {
        const auto& g = generated_[i];
        std::wstring shown = widen(g.spelling);
        if (genNames_ && !shown.empty()) shown[0] = (wchar_t)towupper(shown[0]);
        gfx_.text(shown, {x, y, w * 0.25f, 28}, Font::BodyStrong, pal_.ink, {Align::Left, false, true, true});
        gfx_.text(L"/" + widen(g.ipa) + L"/", {x + w * 0.25f, y, w * 0.25f, 28}, Font::Body, pal_.inkMuted, {Align::Left, false, true, true});
        gfx_.text(widen(g.respelling), {x + w * 0.5f, y, w * 0.22f, 28}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
        float bx = x + w * 0.74f;
        bx += linkButton("gen:add" + std::to_string(i), bx, y, L"Add…", [this, g, shown] {
            std::wstring meaning;
            if (!cjui::askText(hwnd(), L"Add “" + shown + L"”", L"What it means (for a name: who or where it's for).", meaning, L"Add it")) return;
            Word w2;
            w2.word = genNames_ ? narrow(shown) : g.spelling;
            w2.pronunciation = g.ipa;
            w2.meaning = narrow(meaning);
            if (genNames_) w2.part = "name";
            edit([&](Language& l) { l.words.push_back(w2); }, L"Added “" + shown + L"”.");
        });
        linkButton("gen:copy" + std::to_string(i), bx, y, L"Copy", [this, shown] {
            if (!OpenClipboard(hwnd())) return;
            EmptyClipboard();
            if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (shown.size() + 1) * sizeof(wchar_t))) {
                memcpy(GlobalLock(h), shown.c_str(), (shown.size() + 1) * sizeof(wchar_t));
                GlobalUnlock(h);
                SetClipboardData(CF_UNICODETEXT, h);
            }
            CloseClipboard();
            flash(L"Copied.", 2);
        });
        y += 32;
    }
    content_ = std::max(0.0f, y + scroll_ - r.bottom() + 20);
}

// ---- Grammar

void ConlangWindow::drawGrammar(const Rect& r) {
    const Language& L = *lang();
    const float x = r.x + 20, w = r.w - 40;
    float y = r.y + 16 - scroll_;
    y += gfx_.text(L"Inflection tables: set each form once as a pattern and see every word's forms. Patterns: ~ar adds an ending, ve~ a beginning, "
                   L"a>~e takes a final a off first, V: ~n | ~en chooses by whether the word ends in a vowel, and a word with no ~ is a form of its own. "
                   L"{i>a}~ changes the word's last i to a (sing, sang), <um>~ puts um inside before the first vowel (<um>@2~ after two letters), "
                   L"@~ doubles the first syllable and ~~ the whole word, and a harmony letter such as A in ~lAr follows the word's vowels (below). "
                   L"A word's irregular forms are set on Words.",
                   {x, y, w, 110}, Font::Small, pal_.inkMuted) + 10;
    // Vowel harmony.
    {
        y += sectionLabel(x, y, w, L"VOWEL HARMONY");
        std::wstring groups;
        for (std::size_t i = 0; i < L.harmony.size(); ++i) groups += (i ? L"  /  " : L"") + widen(L.harmony[i]);
        std::wstring letters;
        for (auto& [k, v] : L.harmonyLetters) letters += (letters.empty() ? L"" : L";  ") + widen(k) + L" = " + widen(v);
        y += field(x, y, w, L"GROUPS OF VOWELS (AS WRITTEN)", groups.empty() ? L"" : groups, "hv:groups", [this, groups] {
            std::wstring v = groups.empty() ? L"a o u / e i y" : groups;
            if (!cjui::askText(hwnd(), L"Vowel harmony", L"The groups of vowels, as written, with / between groups: a o u / e i y. Empty: no harmony.", v, L"Save")) return;
            std::vector<std::string> out;
            std::wstringstream ss(v);
            std::wstring item;
            while (std::getline(ss, item, L'/')) {
                while (!item.empty() && iswspace(item.front())) item.erase(item.begin());
                while (!item.empty() && iswspace(item.back())) item.pop_back();
                if (!item.empty()) out.push_back(narrow(item));
            }
            edit([&](Language& l) { l.harmony = out; });
        });
        y += field(x, y, w, L"HARMONY LETTERS", letters, "hv:letters", [this, letters] {
            std::wstring v = letters.empty() ? L"A = a e" : letters;
            if (!cjui::askText(hwnd(), L"Harmony letters", L"A capital for an ending's vowel, = its vowel in each group in order, ; between: A = a e;  I = ı i.", v, L"Save")) return;
            std::map<std::string, std::string> out;
            std::wstringstream ss(v);
            std::wstring item;
            while (std::getline(ss, item, L';')) {
                const std::string t = narrow(item);
                const std::size_t eq = t.find('=');
                if (eq == std::string::npos) continue;
                std::string k = t.substr(0, eq), val = t.substr(eq + 1);
                k.erase(std::remove(k.begin(), k.end(), ' '), k.end());
                while (!val.empty() && val.front() == ' ') val.erase(val.begin());
                while (!val.empty() && val.back() == ' ') val.pop_back();
                if (k.size() == 1 && std::isupper((unsigned char)k[0]) && !val.empty()) out[k] = val;
            }
            edit([&](Language& l) { l.harmonyLetters = out; });
        });
        y += 6;
    }
    {
        float cx = x;
        for (const auto& p : L.paradigms) {
            const float bw = gfx_.measureWidth(widen(p.name), Font::Small) + 26;
            if (cx + bw > x + w) { cx = x; y += 32; }
            cx += chip("par:" + p.id, cx, y, widen(p.name), p.id == selParadigm_, [this, id = p.id] { selParadigm_ = id; invalidate(); });
        }
        linkButton("par:new", cx, y, L"+ New table…", [this] { newParadigm(); });
        y += 44;
    }
    const studio::conlang::Paradigm* p = nullptr;
    for (const auto& q : L.paradigms) if (q.id == selParadigm_) p = &q;
    if (!p && !L.paradigms.empty()) { selParadigm_ = L.paradigms[0].id; p = &L.paradigms[0]; }
    if (!p) { content_ = 0; return; }
    const std::string pid = p->id;
    auto editP = [this, pid](const std::function<void(studio::conlang::Paradigm&)>& f) {
        edit([&](Language& l) { for (auto& q : l.paradigms) if (q.id == pid) f(q); });
    };
    gfx_.text(widen(p->name) + L"  ·  for " + (p->part.empty() ? std::wstring(L"every word") : widen(p->part) + L"s"), {x, y, w - 300, 28}, Font::Heading, pal_.ink, {Align::Left, false, true, true});
    {
        float bx = x + w - 290;
        bx += linkButton("par:rename", bx, y, L"Rename…", [this, editP, n = p->name] {
            std::wstring v = widen(n);
            if (!cjui::askText(hwnd(), L"Rename the table", L"Its name.", v, L"Rename") || v.empty()) return;
            editP([&](auto& q) { q.name = narrow(v); });
        });
        bx += linkButton("par:part", bx, y, L"Words…", [this, editP, n = p->part] {
            std::wstring v = widen(n);
            if (!cjui::askText(hwnd(), L"Which words", L"The part of speech it's for (empty: every word).", v, L"Save")) return;
            editP([&](auto& q) { q.part = narrow(v); });
        });
        linkButton("par:del", bx, y, L"Delete", [this, pid] {
            edit([&](Language& l) { l.paradigms.erase(std::remove_if(l.paradigms.begin(), l.paradigms.end(), [&](const auto& q) { return q.id == pid; }), l.paradigms.end()); },
                 L"Deleted the table.");
        });
    }
    y += 40;
    // The sample word: the one chosen, else its first word of the part.
    const Word* sample = nullptr;
    for (const auto& wd : L.words) if (wd.word == sampleWord_) sample = &wd;
    if (!sample) for (const auto& wd : L.words) if (p->part.empty() || lower(wd.part) == lower(p->part)) { sample = &wd; break; }
    Word fake;
    fake.word = sampleWord_.empty() ? "kala" : sampleWord_;
    if (!sample) sample = &fake;
    gfx_.text(L"Showing the forms of “" + widen(sample->word) + L"”.", {x, y, w - 160, 26}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
    linkButton("par:sample", x + w - 150, y, L"Another word…", [this] {
        std::wstring v = widen(sampleWord_);
        if (!cjui::askText(hwnd(), L"Try it on a word", L"A word (from the dictionary or not) to see this table's forms of.", v, L"Show it")) return;
        sampleWord_ = narrow(v);
        invalidate();
    });
    y += 36;
    // The grid: each cell its pattern (click to change) and the sample's form.
    const auto t = ph::table(L, *p, *sample);
    const std::vector<std::string> cols = p->cols.empty() ? std::vector<std::string>{""} : p->cols;
    const std::vector<std::string> rows = p->rows.empty() ? std::vector<std::string>{""} : p->rows;
    const float lw = std::min(180.0f, w * 0.25f), cw = (w - lw) / cols.size();
    for (size_t c = 0; c < cols.size(); ++c) gfx_.text(widen(cols[c]), {x + lw + c * cw, y, cw, 18}, Font::Label, pal_.inkFaint, {Align::Left, false, true});
    y += 22;
    for (size_t rr = 0; rr < rows.size(); ++rr) {
        gfx_.text(widen(rows[rr]), {x, y, lw - 6, 48}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
        for (size_t c = 0; c < cols.size(); ++c) {
            const std::string key = rows[rr] + "|" + cols[c];
            const auto cell = p->cells.find(key);
            const std::string pat = cell == p->cells.end() ? std::string() : cell->second;
            const std::string id = "cell:" + key;
            const Rect b{x + lw + c * cw, y, cw - 6, 44};
            addHit(id, b, [this, editP, key, pat] {
                std::wstring v = widen(pat);
                if (!cjui::askText(hwnd(), L"This form's pattern", L"~ar, ve~, a>~e, V: ~n | ~en, or a whole word (empty: the word as it is).", v, L"Save")) return;
                editP([&](auto& q) { if (v.empty()) q.cells.erase(key); else q.cells[key] = narrow(v); });
            });
            gfx_.fillRounded(b, 6, pal_.surface.withAlpha(0.5f + 0.5f * hoverAmount(id)));
            gfx_.strokeRounded(b, 6, pal_.rule);
            gfx_.text(widen(rr < t.size() && c < t[rr].size() ? t[rr][c] : std::string()), {b.x + 8, b.y + 2, b.w - 12, 22}, Font::BodyStrong, pal_.ink, {Align::Left, false, true});
            gfx_.text(pat.empty() ? L"(as it is)" : widen(pat), {b.x + 8, b.y + 22, b.w - 12, 20}, Font::Small, pal_.inkFaint, {Align::Left, false, true});
            if (focused(id)) focusRing(b);
        }
        y += 50;
    }
    y += 10;
    float bx = x;
    bx += linkButton("par:rows", bx, y, L"Rows…", [this, editP, rows = p->rows] {
        std::wstring v;
        for (size_t i = 0; i < rows.size(); ++i) v += (i ? L", " : L"") + widen(rows[i]);
        if (!cjui::askText(hwnd(), L"Its rows", L"With commas.", v, L"Save")) return;
        std::vector<std::string> out;
        std::wstringstream ss(v);
        std::wstring item;
        while (std::getline(ss, item, L',')) { while (!item.empty() && iswspace(item.front())) item.erase(item.begin()); while (!item.empty() && iswspace(item.back())) item.pop_back(); if (!item.empty()) out.push_back(narrow(item)); }
        editP([&](auto& q) { q.rows = out; });
    });
    linkButton("par:cols", bx, y, L"Columns…", [this, editP, cols = p->cols] {
        std::wstring v;
        for (size_t i = 0; i < cols.size(); ++i) v += (i ? L", " : L"") + widen(cols[i]);
        if (!cjui::askText(hwnd(), L"Its columns", L"With commas (empty: one).", v, L"Save")) return;
        std::vector<std::string> out;
        std::wstringstream ss(v);
        std::wstring item;
        while (std::getline(ss, item, L',')) { while (!item.empty() && iswspace(item.front())) item.erase(item.begin()); while (!item.empty() && iswspace(item.back())) item.pop_back(); if (!item.empty()) out.push_back(narrow(item)); }
        editP([&](auto& q) { q.cols = out; });
    });
    y += 44;
    content_ = std::max(0.0f, y + scroll_ - r.bottom() + 20);
}

// ---- History

void ConlangWindow::drawHistory(const Rect& r) {
    const Language& L = *lang();
    const float x = r.x + 20, w = r.w - 40;
    float y = r.y + 16 - scroll_;
    y += gfx_.text(L"Sound changes over time: choose the older language this one comes from, write how its sounds changed, and its words become this language's, "
                   L"each with its history. Rules, in order: p > f / V_V (p becomes f between vowels), p t k > b d g / V_V, e > Ø / _# (a final e is lost), "
                   L"s > h / #_ (at the start). C, V and your classes stand for sounds; # is a word's edge. Add stressed or unstressed at the end for "
                   L"a change only in (or out of) the stressed syllable (V > Ø / _# unstressed), and use letters to swap sounds round (VC > CV).",
                   {x, y, w, 110}, Font::Small, pal_.inkMuted) + 10;
    y += sectionLabel(x, y, w, L"COMES FROM");
    {
        float cx = x;
        cx += chip("his:none", cx, y, L"No older language", L.parent.empty(), [this] { edit([](Language& l) { l.parent.clear(); }); });
        for (const auto& o : langs()) {
            if (o.id == L.id) continue;
            const float bw = gfx_.measureWidth(widen(o.name), Font::Small) + 26;
            if (cx + bw > x + w) { cx = x; y += 32; }
            cx += chip("his:p" + o.id, cx, y, widen(o.name), L.parent == o.id, [this, id = o.id] { edit([&](Language& l) { l.parent = id; }); });
        }
        y += 44;
    }
    const Language* parent = nullptr;
    for (const auto& o : langs()) if (o.id == L.parent) parent = &o;
    y += sectionLabel(x, y, w, L"CHANGES");
    Language classes = parent ? *parent : L;
    for (auto& [k, v] : L.classes) classes.classes.emplace(k, v);
    for (size_t i = 0; i < L.changes.size(); ++i) {
        const auto rule = ph::parseRule(classes, L.changes[i]);
        gfx_.text(std::to_wstring(i + 1) + L".", {x, y, 28, 26}, Font::Small, pal_.inkFaint, {Align::Left, false, false, true});
        gfx_.text(widen(L.changes[i]), {x + 30, y, w - 400, 26}, Font::Body, rule.valid ? pal_.ink : pal_.live, {Align::Left, false, true, true});
        float bx = x + w - 360;
        bx += linkButton("ch:t" + std::to_string(i), bx, y, L"Try…", [this, i] { tryChange((int)i); });
        tooltip("ch:t" + std::to_string(i), L"This change alone on a word you type");
        bx += linkButton("ch:e" + std::to_string(i), bx, y, L"Edit…", [this, i, t = L.changes[i]] {
            std::wstring v = widen(t);
            if (!cjui::askText(hwnd(), L"A sound change", L"p > f / V_V; Ø for nothing, # for a word's edge.", v, L"Save")) return;
            edit([&](Language& l) { if (i < l.changes.size()) { if (v.empty()) l.changes.erase(l.changes.begin() + i); else l.changes[i] = narrow(v); } });
        });
        if (i > 0) bx += linkButton("ch:u" + std::to_string(i), bx, y, L"↑", [this, i] { edit([i](Language& l) { if (i < l.changes.size()) std::swap(l.changes[i], l.changes[i - 1]); }); });
        bx += linkButton("ch:d" + std::to_string(i), bx, y, L"Remove", [this, i] { edit([i](Language& l) { if (i < l.changes.size()) l.changes.erase(l.changes.begin() + i); }); });
        y += 30;
        if (!rule.valid) y += gfx_.text(widen(rule.error), {x + 30, y, w - 30, 40}, Font::Small, pal_.live) + 4;
    }
    if (!L.changes.empty()) {
        linkButton("ch:tryall", x + 130, y, L"Try a word through them all…", [this] { tryChange(-1); });
    }
    linkButton("ch:add", x, y, L"+ Change…", [this] {
        std::wstring v = L"p > f / V_V";
        if (!cjui::askText(hwnd(), L"A sound change", L"What becomes what, and where: p > f / V_V. Ø for nothing, # for a word's edge.", v, L"Add it") || v.empty()) return;
        edit([&](Language& l) { l.changes.push_back(narrow(v)); });
    });
    y += 46;
    if (!parent) {
        gfx_.text(L"Choose the older language above to see its words change.", {x, y, w, 30}, Font::Small, pal_.inkMuted);
        content_ = std::max(0.0f, y + scroll_ - r.bottom() + 60);
        return;
    }
    y += sectionLabel(x, y, w, L"ITS WORDS, CHANGED");
    linkButton("ch:make", x, y, L"Make this language's words from them…", [this] { makeDescendantWords(); });
    y += 44;
    const auto made = ph::derive(*parent, L);
    for (size_t i = 0; i < made.size() && i < 200; ++i) {
        const auto& d = made[i];
        gfx_.text(widen(d.from), {x, y, w * 0.2f, 26}, Font::Body, pal_.inkMuted, {Align::Left, false, true, true});
        gfx_.text(L"→", {x + w * 0.2f, y, 24, 26}, Font::Body, pal_.inkFaint, {Align::Left, false, false, true});
        gfx_.text(widen(d.word), {x + w * 0.2f + 26, y, w * 0.2f, 26}, Font::BodyStrong, pal_.ink, {Align::Left, false, true, true});
        std::wstring steps;
        for (size_t k = 0; k < d.history.size(); ++k) steps += (k ? L" → " : L"/") + widen(d.history[k]) + (k + 1 == d.history.size() ? L"/" : L"");
        gfx_.text(steps, {x + w * 0.42f, y, w * 0.38f, 26}, Font::Small, pal_.inkMuted, {Align::Left, false, true, true});
        gfx_.text(widen(d.meaning), {x + w * 0.82f, y, w * 0.18f, 26}, Font::Small, pal_.inkFaint, {Align::Left, false, true, true});
        y += 28;
    }
    if (made.empty()) y += gfx_.text(L"“" + widen(parent->name) + L"” has no words yet.", {x, y, w, 30}, Font::Small, pal_.inkMuted) + 8;
    content_ = std::max(0.0f, y + scroll_ - r.bottom() + 20);
}

}  // namespace nrc
