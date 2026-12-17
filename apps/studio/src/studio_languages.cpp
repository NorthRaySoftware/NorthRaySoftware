// Worldbuilding › Languages (0.36): a world's (or an independent book's) constructed languages.
//
// Each language is a list of words with their meanings, kept in the library's settings (studio/conlang). Words of
// these languages aren't marked as misspellings in Writing, and a near miss of one is marked with the right word as the
// suggestion. Languages come in from files made elsewhere (CSV or TSV spreadsheets, SFM lexicons from Toolbox or Lexique
// Pro, plain word lists, NorthRay's .nrlang) and go out as .nrlang or CSV. The page lists the words; the panel edits the
// language or the word picked.
#include "studio_app.hpp"
#include <filesystem>
#include "cjui/packages.hpp"
#include "cjui/dialog.hpp"
#include "studio/importmerge.hpp"
#include "studio/document.hpp"
#include "studio/readaloud.hpp"
#include "cjui/menu.hpp"

#include <shobjidl.h>
#include <mmsystem.h>
#include <oleauto.h>

#include <algorithm>
#include <ctime>
#include <fstream>
#include <cmath>
#include <cwctype>
#include <map>
#include <set>

namespace nrs {

using nlohmann::json;
using namespace studio;

static std::wstring w(const std::string& s) { return widen(s); }

static int popupAt(HWND owner, const std::vector<std::wstring>& items, int checked = -1) {
    HMENU m = CreatePopupMenu();
    for (size_t i = 0; i < items.size(); ++i)
        AppendMenuW(m, MF_STRING | ((int)i == checked ? MF_CHECKED : 0), 1 + (UINT)i, items[i].c_str());
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, owner);
    DestroyMenu(m);
    return cmd - 1;
}

static std::string lowerAscii(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string StudioApp::conlangKey(const Id& world, const Id& book) const {
    if (!world.empty()) return "conlangs:world:" + world;
    if (!book.empty()) return "conlangs:book:" + book;
    return {};
}

const std::vector<conlang::Language>& StudioApp::conlangs(const Id& world, const Id& book) const {
    static const std::vector<conlang::Language> none;
    const std::string key = conlangKey(world, book);
    if (key.empty() || !lib_) return none;
    // Read again only when what's stored has changed (a language can hold thousands of words; this is asked each frame).
    std::string raw = lib_->setting(key);
    auto& c = conlangCache_[key];
    if (c.first != raw) {
        c.second = conlang::fromJson(raw);
        c.first = std::move(raw);
    }
    return c.second;
}

void StudioApp::saveConlangs(std::vector<conlang::Language> langs) {
    const std::string key = conlangKey(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    if (key.empty()) return;
    for (auto& l : langs)   // kept in alphabetical order, so the page and exports read like a dictionary
        std::stable_sort(l.words.begin(), l.words.end(), [](const conlang::Word& a, const conlang::Word& b) { return lowerAscii(a.word) < lowerAscii(b.word); });
    // When each changed (0.132), for an import's "edited since this file was made".
    {
        const auto before = conlang::fromJson(lib_->setting(key));
        const std::int64_t now = (std::int64_t)std::time(nullptr);
        for (auto& l : langs) {
            auto it = std::find_if(before.begin(), before.end(), [&](const conlang::Language& b) { return b.id == l.id; });
            conlang::Language a = l;
            if (it != before.end()) {
                conlang::Language b = *it;
                a.modified = b.modified = 0;
                if (a == b) { l.modified = it->modified; continue; }
            }
            l.modified = now;
        }
    }
    if (!lib_->setSetting(key, conlang::toJson(langs))) flash(w("Couldn't save the languages: " + lib_->lastError()), 8);
    sendView();   // the spell checker in Writing knows the words at once
    invalidate();
}

void StudioApp::openLanguages() {
    openEntry({});
    wb_.languages = true;
    wb_.scroll = 0;
    const auto& langs = conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    if (std::none_of(langs.begin(), langs.end(), [&](const conlang::Language& l) { return l.id == wb_.language; }))
        wb_.language = langs.empty() ? std::string() : langs[0].id;
    setFocus(wb_.language.empty() ? Focus{} : Focus{Focus::Language, wb_.language, {}});
    invalidate();
}

void StudioApp::newLanguage() {
    commitFields();
    auto langs = conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    if (langs.size() >= conlang::kMaxLanguages) {
        flash(L"There are already 50 languages here.", 5);
        return;
    }
    conlang::Language l;
    l.id = conlang::newId(langs);
    l.name = "New language";
    langs.push_back(l);
    saveConlangs(langs);
    wb_.language = l.id;
    setFocus({Focus::Language, l.id, {}});
    renameFocused();
}

void StudioApp::addLanguageWord() {
    commitFields();
    auto langs = conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    for (auto& l : langs)
        if (l.id == wb_.language) {
            if (std::any_of(l.words.begin(), l.words.end(), [](const conlang::Word& x) { return x.word == "new word"; })) {
                setFocus({Focus::Language, l.id, "w:new word"});   // one waiting already: that one
                renameFocused();
                return;
            }
            l.words.insert(l.words.begin(), conlang::Word{"new word"});
            // Kept unsorted until saved with its real spelling: it's found by its place at the top.
            const std::string key = conlangKey(wb_.world, wb_.world.empty() ? wb_.book : Id{});
            lib_->setSetting(key, conlang::toJson(langs));
            setFocus({Focus::Language, l.id, "w:new word"});
            renameFocused();
            return;
        }
}

void StudioApp::importLanguages() {
    commitFields();
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    COMDLG_FILTERSPEC types[] = {{L"Languages and word lists (.nrlang, Markdown, CSV, TSV, SFM, text)", L"*.nrlang;*.md;*.csv;*.tsv;*.txt;*.sfm;*.db;*.mdf;*.lex;*.json"},
                                 {L"All files", L"*.*"}};
    dlg->SetFileTypes(2, types);
    dlg->SetTitle(L"Import languages (choose one or several files)");
    { DWORD o = 0; dlg->GetOptions(&o); dlg->SetOptions(o | FOS_ALLOWMULTISELECT); }   // 0.164: several files at once
    std::vector<std::wstring> paths;
    if (SUCCEEDED(dlg->Show(hwnd()))) {
        IShellItemArray* arr = nullptr;
        if (SUCCEEDED(dlg->GetResults(&arr)) && arr) {
            DWORD n = 0;
            arr->GetCount(&n);
            for (DWORD i = 0; i < n; ++i) {
                IShellItem* item = nullptr;
                if (FAILED(arr->GetItemAt(i, &item)) || !item) continue;
                PWSTR p = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { paths.push_back(p); CoTaskMemFree(p); }
                item->Release();
            }
            arr->Release();
        }
    }
    dlg->Release();
    if (paths.empty()) return;
    // Every file read; what can't be read is listed at the end and the rest still comes in.
    std::vector<conlang::Language> got;
    std::string bytes;   // kept for the older code below
    std::int64_t exportedOldest = -1;
    std::wstring problems;
    for (const std::wstring& path : paths) {
        const std::wstring fname = std::filesystem::path(path).filename().wstring();
        std::ifstream f(path.c_str(), std::ios::binary);
        std::string fb;
        if (f) {
            f.seekg(0, std::ios::end);
            const auto size = (std::size_t)std::max<std::streamoff>(0, f.tellg());
            if (size > conlang::kMaxFileBytes) { problems += L"\n\u2022 " + fname + L": over 32 MB, so not a word list."; continue; }
            f.seekg(0);
            fb.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        std::vector<conlang::Language> one;
        std::string err;
        if (!conlang::importFile(narrow(path), fb, one, err)) { problems += L"\n\u2022 " + fname + L": " + w(err); continue; }
        const std::int64_t at = conlang::exportedAt(fb);
        exportedOldest = exportedOldest < 0 ? at : (at == 0 || exportedOldest == 0 ? 0 : std::min(exportedOldest, at));
        if (bytes.empty()) bytes = fb;
        for (auto& l : one) {
            bool dup = false;   // the same language in two files: the first one is used
            for (auto& g : got) dup = dup || merge::nameKey(g.name) == merge::nameKey(l.name);
            if (dup) { problems += L"\n\u2022 " + fname + L": \u201C" + w(l.name) + L"\u201D is in an earlier file too, so this copy was left out."; continue; }
            got.push_back(std::move(l));
        }
    }
    if (got.empty()) {
        cjui::messageBox(hwnd(), (L"Nothing could be imported." + problems).c_str(), L"Import languages", MB_OK | MB_ICONWARNING);
        return;
    }
    if (!problems.empty()) cjui::messageBox(hwnd(), (L"Some files were left out:" + problems).c_str(), L"Import languages", MB_OK | MB_ICONINFORMATION);
    auto langs = conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    const std::string undoKey = conlangKey(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    const std::string undoRaw = lib_->setting(undoKey);
    // 0.124: recordings in the file go into this library; the parent is found by name (ids are this library's own).
    for (auto& g : got) {
        for (auto& [ipa, file] : g.recordingData) {
            const std::string blob = lib_->storeBlob(file.second);
            if (!blob.empty()) g.recordings[ipa] = blob + "." + file.first;
        }
        g.recordingData.clear();
        for (auto& wd : g.words) {   // 0.158: a word's own recording
            if (!wd.recordingData.second.empty()) {
                const std::string blob = lib_->storeBlob(wd.recordingData.second);
                wd.recording = blob.empty() ? std::string() : blob + "." + wd.recordingData.first;
                wd.recordingData = {};
            }
            if (wd.recording.size() >= 64) {
                std::error_code ec;
                if (!std::filesystem::exists(std::filesystem::u8path(lib_->blobPath(wd.recording.substr(0, 64))), ec)) wd.recording.clear();
            } else wd.recording.clear();
        }
        // A recording that names a file this library doesn't have is dropped.
        for (auto it = g.recordings.begin(); it != g.recordings.end();) {
            const std::string hash = it->second.substr(0, it->second.find('.'));
            std::error_code ec;
            it = std::filesystem::exists(std::filesystem::u8path(lib_->blobPath(hash)), ec) ? std::next(it) : g.recordings.erase(it);
        }
    }
    auto linkParents = [&](std::vector<conlang::Language>& all) {
        for (auto& g : all) {
            if (g.parentName.empty()) {
                bool known = g.parent.empty();
                for (auto& o : all) known = known || (o.id == g.parent && o.id != g.id);
                if (!known) g.parent.clear();
                continue;
            }
            g.parent.clear();
            for (auto& o : all) if (&o != &g && lowerAscii(o.name) == lowerAscii(g.parentName)) g.parent = o.id;
            g.parentName.clear();
        }
    };
    // 0.132: the one import. Each language in the file is new, or replaces the one of its name: the parts the file has
    // (sounds, spellings, tables, changes...) and the words of the same spelling are replaced, new words added, and
    // nothing taken away. A language with another name but mostly the same words is offered as a rename. A preview
    // with ticks comes first; Advanced… keeps the older choices.
    {
        const std::int64_t exported = std::max<std::int64_t>(0, exportedOldest);
        struct Plan { size_t got; int into = -1; bool rename = false; double like = 0; };
        std::vector<Plan> plans;
        std::set<int> taken;
        for (size_t i = 0; i < got.size(); ++i) {
            Plan p{i};
            for (size_t j = 0; j < langs.size(); ++j)
                if (!taken.count((int)j) && merge::nameKey(langs[j].name) == merge::nameKey(got[i].name)) { p.into = (int)j; break; }
            if (p.into >= 0) taken.insert(p.into);
            plans.push_back(p);
        }
        for (auto& p : plans) {
            if (p.into >= 0) continue;
            for (size_t j = 0; j < langs.size(); ++j) {
                if (taken.count((int)j)) continue;
                const double like = conlang::wordLikeness(langs[j], got[p.got]);
                if (like >= 0.5 && like > p.like) { p.like = like; p.into = (int)j; }
            }
            if (p.into >= 0) { p.rename = true; taken.insert(p.into); }
        }
        std::vector<cjui::ReviewRow> rows;
        int fresh = 0, replaced = 0, renames = 0;
        for (const auto& p : plans) {
            const conlang::Language& g = got[p.got];
            cjui::ReviewRow row;
            row.label = w(g.name);
            if (p.into < 0) {
                ++fresh;
                row.tag = L"New";
                row.detail = std::to_wstring(g.words.size()) + (g.words.size() == 1 ? L" word." : L" words.");
                row.tickedMeans = L"Add it";
                row.untickedMeans = L"Leave it out";
            } else {
                const conlang::Language& had = langs[(size_t)p.into];
                size_t added = 0, changed = 0;
                {
                    std::map<std::string, const conlang::Word*> at;
                    for (auto& x : had.words) at.emplace(lowerAscii(x.word), &x);
                    for (auto& x : g.words) {
                        auto it = at.find(lowerAscii(x.word));
                        if (it == at.end()) ++added;
                        else if (!(*it->second == x)) ++changed;
                    }
                }
                std::wstring what = std::to_wstring(added) + (added == 1 ? L" new word, " : L" new words, ") + std::to_wstring(changed) + L" changed";
                // Its other parts that change (sounds, tables...), the first of them.
                for (const auto& d : conlang::differences(had, conlang::replaceParts(had, g)))
                    if (d.rfind("Words", 0) != 0) { what += L"; " + w(d); break; }
                if (p.rename) {
                    ++renames;
                    row.tag = L"Renamed?";
                    row.detail = std::to_wstring((int)(p.like * 100 + 0.5)) + L"% of its words are " + w(had.name) + L"’s. " + what + L".";
                    row.tickedMeans = L"Rename " + w(had.name) + L" to " + w(g.name);
                    row.untickedMeans = L"Add " + w(g.name) + L" as a new language";
                } else {
                    ++replaced;
                    row.tag = L"Replaces";
                    row.label = w(had.name);
                    row.detail = what + L". Words not in the file stay.";
                    row.tickedMeans = L"Replace it";
                    row.untickedMeans = L"Leave it as it is";
                }
                if (exported == 0 || had.modified > exported + 60) {
                    row.warn = true;
                    row.detail += exported ? L" Edited in the Studio since this file was made." : L" The file has no date: it may be older.";
                }
            }
            rows.push_back(row);
        }
        std::wstring sum = std::to_wstring(fresh) + L" new, " + std::to_wstring(replaced) + L" replaced";
        if (renames) sum += L", " + std::to_wstring(renames) + L" renamed";
        sum += L", 0 removed.\n";
        sum += exported ? L"Exported " + w(merge::stamp(exported)) + L". Languages edited since then are marked."
                        : std::wstring(fresh == (int)plans.size() ? L"This file has no export date." : L"This file has no export date, so every language that replaces one is marked.");
        sum += L"\nUntick anything to leave it alone. Ctrl+Z takes the whole import back.";
        const int ch = cjui::reviewBox(hwnd(), L"Import languages", sum, rows, {L"Import", L"Advanced…"}, 0);
        if (ch < 0) return;
        if (ch == 0) {
            std::string firstNew;
            int done = 0;
            for (size_t k = 0; k < plans.size(); ++k) {
                const Plan& p = plans[k];
                conlang::Language& g = got[p.got];
                const bool ticked = rows[k].ticked;
                if (p.into >= 0 && (ticked || !p.rename)) {
                    if (!ticked) continue;
                    conlang::Language& had = langs[(size_t)p.into];
                    conlang::Language next = conlang::replaceParts(had, g);
                    if (p.rename) next.name = g.name;
                    had = std::move(next);
                    ++done;
                    continue;
                }
                if (p.into < 0 && !ticked) continue;
                if (langs.size() >= conlang::kMaxLanguages) break;
                g.id = conlang::newId(langs);
                if (firstNew.empty()) firstNew = g.id;
                langs.push_back(g);
                ++done;
            }
            if (!done) { flash(L"Nothing was ticked, so nothing was imported."); return; }
            linkParents(langs);
            saveConlangs(langs);
            if (!firstNew.empty()) wb_.language = firstNew;
            loadedFocus_ = {Focus::None, "-", ""};   // the panel's fields read again (a renamed language)
            setFocus({Focus::Language, wb_.language, {}});
            flashUndo(L"Imported " + std::to_wstring(done) + (done == 1 ? L" language." : L" languages.") + L" Writing's spell checker knows the words now.",
                      [this, undoKey, undoRaw] {
                          lib_->setSetting(undoKey, undoRaw);
                          sendView();
                          invalidate();
                      },
                      12);
            return;
        }
    }
    // One language in the file and one picked here: add to it, replace it, or keep it as a language of its own.
    const conlang::Language* picked = nullptr;
    for (auto& l : langs) if (l.id == wb_.language) picked = &l;
    std::size_t words = 0;
    for (auto& g : got) words += g.words.size();
    bool into = false;
    if (got.size() == 1 && picked) {
        const int c = popupAt(hwnd(), {L"A new language: " + w(got[0].name) + L" (" + std::to_wstring(words) + L" words)",
                                       L"Add the words to " + w(picked->name),
                                       L"Replace " + w(picked->name) + L" with it (sounds, tables, changes and words)"});
        if (c < 0) return;
        if (c == 2) {
            const auto diffs = conlang::differences(*picked, got[0]);
            if (diffs.empty()) { flash(w(picked->name) + L" is already the same as that file.", 5); return; }
            std::wstring q = L"Replace " + w(picked->name) + L" with the language in the file?\n\nWhat changes:";
            for (size_t i = 0; i < diffs.size() && i < 20; ++i) q += L"\n   \u2022 " + w(diffs[i]);
            q += L"\n\nWords in it now that the file doesn't have are left out. Undo afterwards puts the language back as it was.";
            if (cjui::messageBox(hwnd(), q, L"Import languages", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
            for (auto& l : langs)
                if (l.id == wb_.language) {
                    conlang::Language next = got[0];
                    next.id = l.id;
                    l = std::move(next);
                }
            linkParents(langs);
            saveConlangs(langs);
            flashUndo(L"Replaced the language.", [this, undoKey, undoRaw] {
                lib_->setSetting(undoKey, undoRaw);
                sendView();
                invalidate();
            }, 12);
            return;
        }
        into = c == 1;
    }
    std::string firstNew;
    if (into) {
        for (auto& l : langs)
            if (l.id == wb_.language) {
                const std::size_t added = conlang::merge(l, got[0]);
                flash(L"Added " + std::to_wstring(added) + L" new words to " + w(l.name) +
                          (added < got[0].words.size() ? L" (the others were there already; any missing meanings were filled in)." : L"."),
                      7);
            }
    } else {
        for (auto& g : got) {
            if (langs.size() >= conlang::kMaxLanguages) break;
            g.id = conlang::newId(langs);
            if (firstNew.empty()) firstNew = g.id;
            langs.push_back(std::move(g));
        }
        flash(L"Imported " + std::to_wstring(got.size()) + (got.size() == 1 ? L" language" : L" languages") + L" with " + std::to_wstring(words) +
                  L" words. Writing's spell checker knows them now.",
              7);
    }
    linkParents(langs);
    saveConlangs(langs);
    if (!firstNew.empty()) wb_.language = firstNew;
    setFocus({Focus::Language, wb_.language, {}});
}

void StudioApp::exportLanguage(const std::string& id) {
    commitFields();
    const auto langs = conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    const conlang::Language* l = nullptr;
    for (auto& x : langs) if (x.id == id) l = &x;
    if (!l) return;
    IFileSaveDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    COMDLG_FILTERSPEC types[] = {{L"NorthRay language (.nrlang, with recordings)", L"*.nrlang"}, {L"Spreadsheet (CSV, words only)", L"*.csv"},
                                 {L"Markdown (.md, readable)", L"*.md"}};
    dlg->SetFileTypes(3, types);
    dlg->SetDefaultExtension(L"nrlang");
    std::wstring name = w(l->name);
    for (auto& c : name)
        if (wcschr(L"\\/:*?\"<>|", c)) c = L'-';
    dlg->SetFileName(name.c_str());
    dlg->SetTitle(L"Export the language");
    std::wstring path;
    UINT type = 1;
    if (SUCCEEDED(dlg->Show(hwnd()))) {
        dlg->GetFileTypeIndex(&type);
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { path = p; CoTaskMemFree(p); }
            item->Release();
        }
    }
    dlg->Release();
    if (path.empty()) return;
    std::wstring lowPath = path;
    for (auto& c : lowPath) c = (wchar_t)towlower(c);
    // "words.csv" typed while the .nrlang type was picked: some dialogs add .nrlang after it; it's a CSV.
    if (lowPath.size() > 11 && lowPath.substr(lowPath.size() - 11) == L".csv.nrlang") {
        path.resize(path.size() - 7);
        lowPath.resize(lowPath.size() - 7);
    }
    const bool csv = type == 2 || (lowPath.size() > 4 && lowPath.substr(lowPath.size() - 4) == L".csv");
    const bool md = !csv && (type == 3 || (lowPath.size() > 3 && lowPath.substr(lowPath.size() - 3) == L".md"));
    // 0.124: its parent by name, and (in .nrlang) its recordings' files, so it moves to another library whole.
    conlang::Language full = *l;
    for (auto& x : langs) if (!full.parent.empty() && x.id == full.parent) full.parentName = x.name;
    if (!csv && !md)
        for (const auto& [ipa, ref] : full.recordings) {
            const size_t dot = ref.find('.');
            std::ifstream rf(std::filesystem::u8path(lib_->blobPath(ref.substr(0, dot))), std::ios::binary);
            std::string bytes((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
            if (!bytes.empty()) full.recordingData[ipa] = {dot == std::string::npos ? std::string("wav") : ref.substr(dot + 1), bytes};
        }
    if (!csv && !md)
        for (auto& wd : full.words) {   // 0.158: and each word's own
            if (wd.recording.size() < 64) continue;
            const size_t dot = wd.recording.find('.');
            std::ifstream rf(std::filesystem::u8path(lib_->blobPath(wd.recording.substr(0, 64))), std::ios::binary);
            std::string bytes((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
            if (!bytes.empty()) wd.recordingData = {dot == std::string::npos ? std::string("wav") : wd.recording.substr(dot + 1), bytes};
        }
    const std::string data = csv ? conlang::exportCsv(full) : md ? conlang::exportMarkdown(full) : conlang::exportJson(full);
    std::ofstream f(path.c_str(), std::ios::binary | std::ios::trunc);
    f << data;
    f.close();
    if (!f) {
        cjui::messageBox(hwnd(), L"The file couldn't be written.", L"Export the language", MB_OK | MB_ICONWARNING);
        return;
    }
    flash(L"Exported " + w(l->name) + L" (" + std::to_wstring(l->words.size()) + L" words).", 5);
}

void StudioApp::removeLanguage(const std::string& id) {
    commitFields();
    auto langs = conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    auto it = std::find_if(langs.begin(), langs.end(), [&](const conlang::Language& l) { return l.id == id; });
    if (it == langs.end()) return;
    // At once, with Undo in the note (0.65).
    const auto before = langs;
    const std::wstring name = w(it->name);
    langs.erase(it);
    loadedFocus_ = focus_ = Focus{};   // what the panel showed is gone (nothing to save)
    saveConlangs(langs);
    wb_.language = langs.empty() ? std::string() : langs[0].id;
    if (!wb_.language.empty()) setFocus({Focus::Language, wb_.language, {}});
    flashUndo(L"Removed " + name + L".", [this, before, id] {
        saveConlangs(before);
        wb_.language = id;
        setFocus({Focus::Language, id, {}});
        invalidate();
    });
}

// --- the panel's fields ---

void StudioApp::loadLanguageFields() {
    for (const auto& l : conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{})) {
        if (l.id != focus_.id) continue;
        if (focus_.contextSeries.rfind("w:", 0) == 0) {
            const std::string word = focus_.contextSeries.substr(2);
            for (auto& wd : l.words)
                if (wd.word == word) {
                    setFieldText(FName, wd.word);
                    setFieldText(FDescription, wd.meaning);
                    setFieldText(FGenre, wd.part);
                    setFieldText(FAlt, wd.pronunciation);
                    setFieldText(FNotes, wd.notes);
                    return;
                }
            return;
        }
        setFieldText(FName, l.name);
        setFieldText(FNotes, l.notes);
        return;
    }
}

void StudioApp::commitLanguageFields(const Focus& f) {
    auto langs = conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    for (auto& l : langs) {
        if (l.id != f.id) continue;
        if (f.contextSeries.rfind("w:", 0) == 0) {
            const std::string word = f.contextSeries.substr(2);
            for (auto& wd : l.words)
                if (wd.word == word) {
                    const std::string nw = fieldText(FName);
                    if (!nw.empty()) wd.word = nw;   // never an empty word
                    wd.meaning = fieldText(FDescription);
                    wd.part = fieldText(FGenre);
                    wd.pronunciation = fieldText(FAlt);
                    wd.notes = fieldText(FNotes);
                    // Its new spelling is what the panel now edits.
                    if (focus_ == f) focus_.contextSeries = loadedFocus_.contextSeries = "w:" + wd.word;
                    break;
                }
        } else {
            const std::string nm = fieldText(FName);
            if (!nm.empty()) l.name = nm;
            l.notes = fieldText(FNotes);
        }
        saveConlangs(langs);
        return;
    }
}

// --- the page ---

void StudioApp::drawLanguages(const Rect& r) {
    const auto& langs = conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    gfx_.pushClip(r);
    setHitClip(r);
    const float pad = r.w > 900 ? 40 : 28;
    const float cw = std::min(r.w - pad * 2, 900.0f);
    const Rect m{r.x + pad, r.y + 26 - wb_.scroll, cw, 0};
    float y = m.y;
    y += pageHeader(m, L"WORLDBUILDING", L"Languages",
                    L"Your world's own languages: Writing knows their words, and suggests them for near misses.");
    float bx = m.x, bw = 0;
    smallButton("lang:import", bx, y, L"Import languages…", [this] { importLanguages(); }, &bw);
    bx += bw + 10;
    smallButton("lang:new", bx, y, L"New language", [this] { newLanguage(); }, &bw);
    y += 46;
    if (langs.empty()) {
        y += emptyState({m.x, y, cw, 260}, cjui::Icon::Comment, L"No languages yet.", L"+ New language", [this] { newLanguage(); });
    } else {
        // The languages, as a row of tabs (wrapping).
        float tx = m.x;
        for (auto& l : langs) {
            const std::wstring label = w(l.name) + L"  " + std::to_wstring(l.words.size());
            const float tw = std::min(cw, gfx_.measureWidth(label, Font::BodyStrong) + 28);
            if (tx + tw > m.right() && tx > m.x) {
                tx = m.x;
                y += 40;
            }
            const Rect tr{tx, y, tw, 32};
            const std::string id = "lang:tab:" + l.id;
            addHit(id, tr, [this, lid = l.id] {
                commitFields();
                wb_.language = lid;
                wb_.scroll = 0;
                setFocus({Focus::Language, lid, {}});
            });
            const bool sel = wb_.language == l.id;
            const float hv = hoverAmount(id);
            if (sel) gfx_.fillRounded(tr, 3, pal_.surface);
            else if (hv > 0.01f) gfx_.fillRounded(tr, 3, pal_.surface.withAlpha(0.6f * hv));
            if (sel) gfx_.fill({tr.x, tr.bottom() - 3, tr.w, 3}, pal_.ribbon);
            gfx_.text(w(l.name), {tr.x + 14, tr.y, tw - 28, tr.h}, sel ? Font::BodyStrong : Font::Body, pal_.ink, {Align::Left, false, true, true});
            const float nw = gfx_.measureWidth(w(l.name), sel ? Font::BodyStrong : Font::Body);
            gfx_.text(std::to_wstring(l.words.size()), {tr.x + 14 + nw + 8, tr.y, tw, tr.h}, Font::Small, pal_.inkFaint, {Align::Left, false, false, true});
            if (focused(id)) focusRing(tr);
            tx += tw + 8;
        }
        y += 50;
        const conlang::Language* l = nullptr;
        for (auto& x : langs) if (x.id == wb_.language) l = &x;
        if (l) {
            bx = m.x;
            smallButton("lang:addword", bx, y, L"Add a word", [this] { addLanguageWord(); }, &bw);
            bx += bw + 10;
            smallButton("lang:export", bx, y, L"Export…", [this, id = l->id] { exportLanguage(id); }, &bw);
            bx += bw + 10;
            {
                bool anyVoice = false, anyBare = false;
                for (auto& x : l->words) { anyVoice = anyVoice || !x.recording.empty(); anyBare = anyBare || x.recording.empty(); }
                if (anyVoice) {
                    smallButton("lang:playall", bx, y, playingAllWords_ ? L"Stop" : L"Play all",
                                [this, id = l->id] { if (playingAllWords_) stopAllWordRecordings(); else playAllWordRecordings(id); }, &bw);
                    bx += bw + 10;
                }
                if (anyVoice && anyBare) {
                    smallButton("lang:nextrec", bx, y, L"Next without a recording", [this, id = l->id] { nextWordWithoutRecording(id); }, &bw);
                    bx += bw + 10;
                }
            }
            smallButton("lang:edit", bx, y, L"Name and notes", [this, id = l->id] { commitFields(); setFocus({Focus::Language, id, {}}); }, &bw);
            linkText("lang:remove", m.right() - gfx_.measureWidth(L"Remove this language", Font::Small), y + 8, L"Remove this language",
                     [this, id = l->id] { removeLanguage(id); });
            y += 50;
            if (l->words.empty()) {
                y += emptyState({m.x, y, cw, 180}, cjui::Icon::Speech, L"No words yet: add some, or import a word list into it.", L"", {});
            } else {
                // The words, like a dictionary: only the rows on screen are drawn (a language can have thousands).
                const float rowH = 30;
                const float wordW = std::min(220.0f, cw * 0.3f), partW = 90;
                gfx_.text(L"WORD", {m.x, y, wordW, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
                gfx_.text(L"MEANING", {m.x + wordW + partW + 16, y, cw - wordW - partW - 16, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
                y += 22;
                gfx_.line(m.x, y - 3.5f, m.right(), y - 3.5f, pal_.rule);
                std::string affixNote;
                for (std::size_t i = 0; i < l->words.size(); ++i, y += rowH) {
                    if (!scrollToWord_.empty() && l->words[i].word == scrollToWord_) {   // brought into view, once
                        scrollToWord_.clear();
                        wb_.scroll = std::max(0.0f, wb_.scroll + (y - r.y) - 120.0f);
                        invalidate();
                    }
                    if (y + rowH < r.y || y > r.bottom()) continue;
                    const conlang::Word& wd = l->words[i];
                    const Rect row{m.x - 8, y, cw + 16, rowH};
                    const std::string id = "lang:w:" + std::to_string(i);
                    const bool sel = focus_.kind == Focus::Language && focus_.id == l->id && focus_.contextSeries == "w:" + wd.word;
                    addHit(id, row, [this, lid = l->id, word = wd.word] {
                        commitFields();
                        setFocus({Focus::Language, lid, "w:" + word});
                    });
                    const float hv = hoverAmount(id);
                    if (sel) gfx_.fillRounded(row, 3, pal_.surface);
                    else if (hv > 0.01f) gfx_.fillRounded(row, 3, pal_.surface.withAlpha(0.6f * hv));
                    const bool affix = wd.word.size() > 1 && (wd.word[0] == '-' || wd.word.back() == '-');
                    gfx_.text(w(wd.word), {m.x, y, wordW - 8, rowH}, Font::BodyStrong, affix ? pal_.ribbon : pal_.ink, {Align::Left, false, true, true});
                    gfx_.text(w(wd.part), {m.x + wordW, y, partW, rowH}, Font::Small, pal_.inkFaint, {Align::Left, false, true, true});
                    gfx_.text(w(wd.meaning), {m.x + wordW + partW + 16, y, cw - wordW - partW - 16 - 20, rowH}, Font::Body, pal_.inkMuted,
                              {Align::Left, false, true, true});
                    if (!wd.recording.empty()) gfx_.text(L"\u266A", {m.right() - 16, y, 16, rowH}, Font::Small, pal_.ribbon, {Align::Left, false, true});
                    if (focused(id)) focusRing(row);
                }
                y += 14;
                y += gfx_.text(L"Words that start or end with a hyphen are parts of words: \u201C-in\u201D is an ending and \u201Cve-\u201D a "
                               L"beginning. A word of the language with its parts on counts as spelt right.",
                               {m.x, y, cw, 40}, Font::Small, pal_.inkFaint) +
                     20;
            }
        }
    }
    wb_.content = y + wb_.scroll - r.y + 40;
    wb_.scroll = std::clamp(wb_.scroll, 0.0f, std::max(0.0f, wb_.content - r.h));
    clearHitClip();
    gfx_.popClip();
}

void StudioApp::drawLanguagePanel(const Rect& r) {
    if (!(focus_ == loadedFocus_)) loadFields();
    gfx_.pushClip(r);
    setHitClip(r);
    const Rect c{r.x + 20, r.y, r.w - 40, 0};
    float y = r.y + 18 - wb_.panelScroll;
    if (focus_.kind == Focus::Language && focus_.contextSeries.rfind("w:", 0) == 0) {
        panelHeading(c, y, L"WORD", true);
        y = panelField(c, y, L"Word", FName);
        y = panelField(c, y, L"Meaning", FDescription, 80);
        y = panelField(c, y, L"Part of speech (noun, verb…)", FGenre);
        y = panelField(c, y, L"How it's said", FAlt);
        y = panelField(c, y, L"Notes", FNotes, 110);
        {
            const std::string lid = focus_.id, word = focus_.contextSeries.substr(2);
            std::string rec;
            for (auto& l : conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{}))
                if (l.id == lid) for (auto& x : l.words) if (x.word == word) rec = x.recording;
            y += 6;
            y += gfx_.text(L"RECORDING", {c.x, y, c.w, 16}, Font::Label, pal_.inkFaint, {Align::Left, false}) + 4;
            y += gfx_.text(rec.empty() ? L"No recording of this word yet. Record it with your microphone or choose a file."
                                       : L"Your own recording of this word.", {c.x, y, c.w, 40}, Font::Small, pal_.inkMuted) + 6;
            float bx = c.x, bw = 0;
            if (!rec.empty()) { smallButton("lang:wplay", bx, y, L"Play", [this, lid, word] { playWordRecording(lid, word); }, &bw); bx += bw + 8; }
            smallButton("lang:wrec", bx, y, wordRecording_ && wordRecordingWord_ == word && wordRecordingLang_ == lid ? L"Stop and keep it" : L"Record", [this, lid, word] { recordWord(lid, word); }, &bw);
            bx += bw + 8;
            smallButton("lang:wfile", bx, y, L"Choose a file…", [this, lid, word] { chooseWordRecording(lid, word); }, &bw);
            y += 40;
            if (wordRecording_ && wordRecordingWord_ == word && wordRecordingLang_ == lid) {
                wchar_t t[32];
                swprintf(t, 32, L"Recording\u2026 %.1f s", mic_.seconds());
                gfx_.text(t, {c.x, y, c.w, 20}, Font::Small, pal_.live);
                const Rect bar{c.x, y + 24, c.w, 8};
                gfx_.fillRounded(bar, 4, pal_.surface);
                gfx_.fillRounded({bar.x, bar.y, std::max(4.0f, bar.w * std::min(1.0f, std::sqrt(mic_.level()))), bar.h}, 4, mic_.level() < 0.01f ? pal_.inkFaint : pal_.ribbon);
                y += 44;
            }
            if (!rec.empty()) {
                linkText("lang:wnorec", c.x, y, L"Remove this recording", [this, lid, word] { setWordRecording(lid, word, std::string()); });
                y += 28;
            }
        }
        linkText("lang:delword", c.x, y, L"Remove this word", [this] {
            const Focus f = focus_;
            loadedFocus_ = focus_ = Focus{};   // nothing to save from the panel
            auto langs = conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{});
            for (auto& l : langs)
                if (l.id == f.id) {
                    const std::string word = f.contextSeries.substr(2);
                    l.words.erase(std::remove_if(l.words.begin(), l.words.end(), [&](const conlang::Word& x) { return x.word == word; }), l.words.end());
                }
            saveConlangs(langs);
            setFocus({Focus::Language, f.id, {}});
        });
        y += 30;
    } else if (focus_.kind == Focus::Language) {
        panelHeading(c, y, L"LANGUAGE", true);
        y = panelField(c, y, L"Name", FName);
        y = panelField(c, y, L"Notes (grammar, sounds, where it's spoken)", FNotes, 220);
        panelChoice("lang:voice", c, y, L"Voice when read aloud", readVoiceLabel("readvoice:" + focus_.id), [this, k = "readvoice:" + focus_.id] { chooseReadVoice(k); });
        y += 4;
        linkText("lang:conlang", c.x, y, L"Open in NorthRay Conlang", [this, id = focus_.id] { openInConlang(id); });
        y += 24;
        y += helpText("languages660", L"Its sounds, pronunciation guides, word generator, tables and sound changes. Changes there arrive here as they're made.", {c.x, y, c.w, 60}) + 12;
    } else {
        panelHeading(c, y, L"LANGUAGES", true);
        y += gfx_.text(L"Pick a language or a word to edit it here. Changes save as you type.", {c.x, y, c.w, 60}, Font::Small, pal_.inkMuted) + 12;
    }
    wb_.panelContent = y + wb_.panelScroll - r.y + 20;
    clearHitClip();
    gfx_.popClip();
}

// ---------------------------------------------------------------- word recordings (0.158)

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


void StudioApp::setWordRecording(const std::string& langId, const std::string& word, const std::string& recording) {
    auto langs = conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    for (auto& l : langs)
        if (l.id == langId)
            for (auto& x : l.words)
                if (x.word == word) x.recording = recording;
    saveConlangs(langs);
    invalidate();
}

void StudioApp::playWordRecording(const std::string& langId, const std::string& word) {
    std::string rec;
    for (auto& l : conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{}))
        if (l.id == langId) for (auto& x : l.words) if (x.word == word) rec = x.recording;
    const std::string src = rec.size() >= 64 ? lib_->blobPath(rec.substr(0, 64)) : std::string();
    std::error_code ec;
    if (src.empty() || !std::filesystem::exists(std::filesystem::u8path(src), ec)) { flash(L"There's no recording of this word in the library.", 5); return; }
    const std::string ext = rec.size() > 65 ? rec.substr(65) : "wav";
    mciSendStringW(L"close nrplay", nullptr, 0, nullptr);   // before its file is copied over
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring file = std::wstring(tmp) + L"northray-" + w(rec.substr(0, 16)) + L"." + w(ext);   // one file per recording
    if (!CopyFileW(std::filesystem::u8path(src).wstring().c_str(), file.c_str(), FALSE)) { flash(L"The recording couldn't be copied to play it.", 5); return; }
    std::wstring err;
    if (!mciOpenSound(L"nrplay", file, err)) { flash(L"That recording couldn't be played: " + err, 8); return; }
    if (mciSendStringW(L"play nrplay from 0", nullptr, 0, nullptr) != 0) flash(L"That recording couldn't be played.", 6);
}

// Record from the microphone: click to start, again to stop and keep it. A bar shows what the microphone hears, and a
// recording with nothing in it isn't kept.
void StudioApp::recordWord(const std::string& langId, const std::string& word) {
    if (!wordRecording_) {
        std::wstring err;
        if (!mic_.start(err, hwnd())) { flash(L"Recording couldn't start. " + err, 10); return; }
        wordRecording_ = true;
        wordRecordingLang_ = langId;
        wordRecordingWord_ = word;
        invalidate();
        return;
    }
    wordRecording_ = false;
    float peak = 0;
    const std::string bytes = mic_.stop(&peak);
    invalidate();
    if (bytes.size() < 2000) { flash(L"Nothing was recorded.", 5); return; }
    if (peak < 0.01f) {
        flash(L"The microphone didn't hear anything. Check it isn't muted, that it's the Windows default, and that Windows lets apps use it (Settings > Privacy & security > Microphone).", 12);
        return;
    }
    const std::string blob = lib_->storeBlob(bytes);
    if (blob.empty()) { flash(L"It couldn't be kept in the library.", 6); return; }
    setWordRecording(wordRecordingLang_, wordRecordingWord_, blob + ".wav");
    flash(L"Your recording is used for this word.", 4);
}

void StudioApp::chooseWordRecording(const std::string& langId, const std::string& word) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    COMDLG_FILTERSPEC types[] = {{L"Sound recordings", L"*.wav;*.mp3;*.m4a;*.wma"}};
    dlg->SetFileTypes(1, types);
    dlg->SetTitle(L"Your own recording of this word");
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
    std::ifstream f(std::filesystem::path(path), std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (bytes.empty() || bytes.size() > 8 * 1024 * 1024) { flash(L"That file is empty or too large for a sound (8 MB at most).", 6); return; }
    std::string ext = narrow(std::filesystem::path(path).extension().wstring());
    for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
    if (!ext.empty() && ext[0] == '.') ext.erase(0, 1);
    if (ext.empty() || ext.size() > 5) ext = "wav";
    const std::string blob = lib_->storeBlob(bytes);
    if (blob.empty()) { flash(L"It couldn't be kept in the library.", 6); return; }
    setWordRecording(langId, word, blob + "." + ext);
    flash(L"Your recording is used for this word.", 4);
}

// Plays every word that has a recording, one after another, on a thread of its own (Stop ends it).
void StudioApp::playAllWordRecordings(const std::string& langId) {
    std::vector<std::wstring> files;
    for (auto& l : conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{}))
        if (l.id == langId)
            for (auto& x : l.words) {
                if (x.recording.size() < 64) continue;
                const std::string src = lib_->blobPath(x.recording.substr(0, 64));
                if (src.empty()) continue;
                wchar_t tmp[MAX_PATH];
                GetTempPathW(MAX_PATH, tmp);
                const std::wstring file = std::wstring(tmp) + L"northray-" + w(x.recording.substr(0, 16)) + L"." + w(x.recording.size() > 65 ? x.recording.substr(65) : std::string("wav"));
                if (CopyFileW(w(src).c_str(), file.c_str(), FALSE)) files.push_back(file);
            }
    if (files.empty()) { flash(L"No word here has a recording yet.", 5); return; }
    mciSendStringW(L"close nrplay", nullptr, 0, nullptr);
    if (playingAllWords_) return;
    stopAllWords_ = false;
    playingAllWords_ = true;
    std::thread([this, files] {
        for (const auto& f : files) {
            if (stopAllWords_) break;
            std::wstring err;
            if (!mciOpenSound(L"nrall", f, err)) continue;
            mciSendStringW(L"play nrall wait", nullptr, 0, nullptr);   // returns when it ends, or when Stop closes it
            mciSendStringW(L"close nrall", nullptr, 0, nullptr);
        }
        playingAllWords_ = false;
        if (hwnd()) InvalidateRect(hwnd(), nullptr, FALSE);
    }).detach();
    invalidate();
}

void StudioApp::stopAllWordRecordings() {
    stopAllWords_ = true;
    mciSendStringW(L"stop nrall", nullptr, 0, nullptr);
    invalidate();
}

// The next word (after the chosen one, round to the start) with no recording, chosen and scrolled to.
void StudioApp::nextWordWithoutRecording(const std::string& langId) {
    for (auto& l : conlangs(wb_.world, wb_.world.empty() ? wb_.book : Id{})) {
        if (l.id != langId || l.words.empty()) continue;
        size_t at = l.words.size() - 1;
        if (focus_.kind == Focus::Language && focus_.id == langId && focus_.contextSeries.rfind("w:", 0) == 0)
            for (size_t i = 0; i < l.words.size(); ++i) if (l.words[i].word == focus_.contextSeries.substr(2)) at = i;
        for (size_t k = 1; k <= l.words.size(); ++k) {
            const size_t i = (at + k) % l.words.size();
            if (!l.words[i].recording.empty()) continue;
            commitFields();
            setFocus({Focus::Language, langId, "w:" + l.words[i].word});
            scrollToWord_ = l.words[i].word;
            invalidate();
            return;
        }
        flash(L"Every word here has a recording.", 5);
    }
}

// ---------------------------------------------------------------- read aloud (0.160)

namespace {
// One stretch to speak: Windows' voice reads `text`, or a recording of a word of one of the book's languages plays.
struct Reading {
    bool voice = true;
    std::wstring text, file, ipa, voiceName;
    int block = -1, from16 = 0, to16 = 0;   // the sentence it's part of, for the moving highlight (0.184)
};

}  // namespace

namespace {
// Windows' speech voice, driven through its automation interface (SAPI.SpVoice): it needs no header layout and no import
// library, and says why when it can't start.
class Voice {
public:
    bool open(std::wstring& err) {
        CLSID clsid;
        if (FAILED(CLSIDFromProgID(L"SAPI.SpVoice", &clsid))) { err = L"This PC has no speech voice installed (SAPI)."; return false; }
        if (FAILED(CoCreateInstance(clsid, nullptr, CLSCTX_ALL, IID_IDispatch, reinterpret_cast<void**>(&d_))) || !d_) { err = L"The speech voice couldn't be started."; return false; }
        const wchar_t* names[] = {L"Speak", L"WaitUntilDone"};
        for (int i = 0; i < 2; ++i)
            if (FAILED(d_->GetIDsOfNames(IID_NULL, const_cast<LPOLESTR*>(&names[i]), 1, LOCALE_USER_DEFAULT, &id_[i]))) { err = L"The speech voice is missing a part."; return false; }
        {
            VARIANT r;
            VariantInit(&r);
            if (SUCCEEDED(dcall(d_, L"Voice", DISPATCH_PROPERTYGET, {}, &r)) && r.vt == VT_DISPATCH && r.pdispVal) { def_ = r.pdispVal; def_->AddRef(); }
            VariantClear(&r);
        }
        return true;
    }
    ~Voice() { if (def_) def_->Release(); if (d_) d_->Release(); }
    // Every voice installed on this PC, by the name Windows gives it.
    std::vector<std::wstring> voices() {
        std::vector<std::wstring> out;
        IDispatch* toks = nullptr;
        if (!tokens(toks)) return out;
        VARIANT cnt;
        VariantInit(&cnt);
        if (SUCCEEDED(dcall(toks, L"Count", DISPATCH_PROPERTYGET, {}, &cnt)) && cnt.vt == VT_I4)
            for (long i = 0; i < cnt.lVal && i < 200; ++i) {
                IDispatch* t = token(toks, i);
                if (!t) continue;
                const std::wstring n = describe(t);
                if (!n.empty()) out.push_back(n);
                t->Release();
            }
        toks->Release();
        return out;
    }
    // Chooses the voice named `name` (the default voice when empty or not found). Returns whether it found it.
    bool select(const std::wstring& name) {
        if (!d_) return false;
        if (name.empty()) { setVoice(def_); return true; }
        IDispatch* toks = nullptr;
        if (!tokens(toks)) return false;
        bool found = false;
        VARIANT cnt;
        VariantInit(&cnt);
        if (SUCCEEDED(dcall(toks, L"Count", DISPATCH_PROPERTYGET, {}, &cnt)) && cnt.vt == VT_I4)
            for (long i = 0; i < cnt.lVal && !found; ++i) {
                IDispatch* t = token(toks, i);
                if (!t) continue;
                if (describe(t) == name) { setVoice(t); found = true; }
                t->Release();
            }
        toks->Release();
        return found;
    }
    // A word said from sounds: `phones` in the US English voice's phoneme codes, `word` as the fallback text.
    bool speakPhones(const std::wstring& word, const std::wstring& phones) {
        std::wstring esc;
        for (wchar_t c : word) { if (c == L'<') esc += L"&lt;"; else if (c == L'>') esc += L"&gt;"; else if (c == L'&') esc += L"&amp;"; else if (c == L'"') esc += L"&quot;"; else esc += c; }
        return call(0, (L"<pron sym=\"" + phones + L"\">" + esc + L"</pron>").c_str(), 1 | 8);   // SVSFlagsAsync | SVSFIsXML
    }
    // Starts speaking (async). false if Windows refused.
    bool speak(const std::wstring& text) { return call(0, text.c_str(), 1 | 16); }   // SVSFlagsAsync | SVSFIsNotXML
    void purge() { call(0, L"", 2 | 16); }                                          // SVSFPurgeBeforeSpeak
    // True when it has finished (waits up to `ms`).
    bool done(int ms) {
        VARIANT arg;
        VariantInit(&arg);
        arg.vt = VT_I4;
        arg.lVal = ms;
        DISPPARAMS dp{&arg, nullptr, 1, 0};
        VARIANT res;
        VariantInit(&res);
        if (FAILED(d_->Invoke(id_[1], IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &dp, &res, nullptr, nullptr))) return true;
        const bool ok = res.vt == VT_BOOL ? res.boolVal != VARIANT_FALSE : true;
        VariantClear(&res);
        return ok;
    }

private:
    static HRESULT dcall(IDispatch* d, const wchar_t* name, WORD flags, std::vector<VARIANT> args, VARIANT* res) {
        DISPID id;
        LPOLESTR n = const_cast<LPOLESTR>(name);
        HRESULT hr = d->GetIDsOfNames(IID_NULL, &n, 1, LOCALE_USER_DEFAULT, &id);
        if (FAILED(hr)) return hr;
        std::reverse(args.begin(), args.end());   // arguments go last to first
        DISPPARAMS dp{args.empty() ? nullptr : args.data(), nullptr, (UINT)args.size(), 0};
        DISPID put = DISPID_PROPERTYPUT;
        if (flags & (DISPATCH_PROPERTYPUT | DISPATCH_PROPERTYPUTREF)) { dp.rgdispidNamedArgs = &put; dp.cNamedArgs = 1; }
        return d->Invoke(id, IID_NULL, LOCALE_USER_DEFAULT, flags, &dp, res, nullptr, nullptr);
    }
    bool tokens(IDispatch*& toks) {
        VARIANT r;
        VariantInit(&r);
        if (!d_ || FAILED(dcall(d_, L"GetVoices", DISPATCH_METHOD, {}, &r)) || r.vt != VT_DISPATCH || !r.pdispVal) { VariantClear(&r); return false; }
        toks = r.pdispVal;
        toks->AddRef();
        VariantClear(&r);
        return true;
    }
    static IDispatch* token(IDispatch* toks, long i) {
        VARIANT a, r;
        VariantInit(&a);
        VariantInit(&r);
        a.vt = VT_I4;
        a.lVal = i;
        IDispatch* out = nullptr;
        if (SUCCEEDED(dcall(toks, L"Item", DISPATCH_METHOD | DISPATCH_PROPERTYGET, {a}, &r)) && r.vt == VT_DISPATCH && r.pdispVal) { out = r.pdispVal; out->AddRef(); }
        VariantClear(&r);
        return out;
    }
    static std::wstring describe(IDispatch* t) {
        VARIANT a, r;
        VariantInit(&a);
        VariantInit(&r);
        a.vt = VT_I4;
        a.lVal = 0;
        std::wstring out;
        if (SUCCEEDED(dcall(t, L"GetDescription", DISPATCH_METHOD, {a}, &r)) && r.vt == VT_BSTR && r.bstrVal) out = r.bstrVal;
        VariantClear(&r);
        return out;
    }
    void setVoice(IDispatch* t) {
        if (!t) return;
        VARIANT a;
        VariantInit(&a);
        a.vt = VT_DISPATCH;
        a.pdispVal = t;
        dcall(d_, L"Voice", DISPATCH_PROPERTYPUTREF, {a}, nullptr);
    }
    bool call(int which, const wchar_t* text, long flags) {
        VARIANT args[2];
        VariantInit(&args[0]);
        VariantInit(&args[1]);
        args[1].vt = VT_BSTR;   // arguments go last to first
        args[1].bstrVal = SysAllocString(text);
        args[0].vt = VT_I4;
        args[0].lVal = flags;
        DISPPARAMS dp{args, nullptr, 2, 0};
        VARIANT res;
        VariantInit(&res);
        const HRESULT hr = d_->Invoke(id_[which], IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &dp, &res, nullptr, nullptr);
        SysFreeString(args[1].bstrVal);
        VariantClear(&res);
        return SUCCEEDED(hr);
    }
    IDispatch* d_ = nullptr;
    IDispatch* def_ = nullptr;   // the voice it started with
    DISPID id_[2]{};
};
}  // namespace

// The chapter from its start. Text is spoken by the standard Windows voice (SAPI); a word that belongs to one of the
// book's (or its world's) languages is played from its recording, and skipped when it has none.
void StudioApp::readAloud() {
    if (readingAloud_) { stopReadAloud(); return; }
    const ManuscriptNode* n = lib_->node(currentNode_);
    if (!n) return;
    if (editor_.ready()) editor_.send(R"({"type":"flush"})");
    const std::wstring text = w(doc::plainText(lib_->nodeContent(currentNode_)));
    if (text.find_first_not_of(L" \t\r\n") == std::wstring::npos) { flash(L"There's nothing to read in this chapter yet.", 5); return; }
    // The languages' words, lowercased: the key of its recording (a copy somewhere playable), or none.
    std::map<std::string, std::string> heard;
    std::map<std::string, std::wstring> files;
    std::map<std::string, std::wstring> phones, voiceOf;   // by word: how it's said, and which voice says it
    std::map<std::string, std::string> noSound;            // words with neither a recording nor a pronunciation
    std::vector<studio::conlang::Language> langs;
    if (const Book* b = lib_->book(n->bookId)) {
        if (!b->worldId.empty()) for (auto& l : conlangs(b->worldId, Id{})) langs.push_back(l);
        for (auto& l : conlangs(Id{}, n->bookId)) langs.push_back(l);
    }
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    int made = 0;
    for (auto& l : langs) {
        const std::wstring lv = w(lib_->setting("readvoice:" + l.id));
        for (auto& x : l.words) {
            if (x.word.empty() || x.word.front() == '-' || x.word.back() == '-' || x.word.find(' ') != std::string::npos) continue;
            const std::string key = studio::readaloud::key(x.word);
            if (heard.count(key) && !heard[key].empty()) continue;   // an earlier language's word of the same spelling wins
            if (x.recording.size() >= 64) {
                const std::string src = lib_->blobPath(x.recording.substr(0, 64));
                const std::wstring f = std::wstring(tmp) + L"northray-" + w(x.recording.substr(0, 16)) + L"." + w(x.recording.size() > 65 ? x.recording.substr(65) : std::string("wav"));
                if (!src.empty() && CopyFileW(w(src).c_str(), f.c_str(), FALSE)) { files[key] = f; heard[key] = key; ++made; continue; }
            }
            // No recording: said from its pronunciation, or from its letters through the language's sounds (0.181).
            const std::string ipa = studio::readaloud::wordIpa(l, x);
            const std::string codes = ipa.empty() ? std::string() : studio::readaloud::sapiPhonemes(ipa);
            if (!codes.empty()) { heard[key] = "~" + key; phones[key] = w(codes); voiceOf[key] = lv; noSound.erase(key); continue; }
            if (!heard.count(key)) { heard[key] = std::string(); noSound[key] = key; }   // nothing to say it with: left out
        }
    }
    // 0.184: the chapter by sentences, each quoted line in its speaker's voice (set on their bible page), with the sentence
    // being read lit in the text.
    std::vector<studio::readaloud::Person> people;
    std::map<std::string, std::wstring> personVoice;
    if (const Book* b = lib_->book(n->bookId)) {
        for (const Entry* e : b->worldId.empty() ? lib_->entriesOf({}, b->id) : lib_->entriesOf(b->worldId)) {
            if (e->kind != "character" && e->kind != "creature") continue;
            studio::readaloud::Person p{e->id, studio::searchNames(*e), studio::readaloud::pronounFromDetails(e->details)};
            people.push_back(std::move(p));
            const std::string v = lib_->setting("readvoice:entry:" + e->id);
            if (!v.empty()) personVoice[e->id] = w(v);
        }
    }
    const auto blocks = studio::readaloud::blocks(lib_->nodeContent(currentNode_));
    std::vector<Reading> parts;
    for (const auto& st : studio::readaloud::stretches(blocks, people)) {
        const auto pv = st.quoted && !st.speaker.empty() ? personVoice.find(st.speaker) : personVoice.end();
        const std::wstring sv = pv == personVoice.end() ? std::wstring() : pv->second;
        for (const auto& p : studio::readaloud::split(st.text, heard)) {
            Reading r;
            r.block = st.block;
            r.from16 = st.from16;
            r.to16 = st.to16;
            if (p.voice) { r.text = w(p.text); r.voiceName = sv; }
            else if (!p.recording.empty() && p.recording[0] == '~') {
                const std::string k = p.recording.substr(1);
                r.text = w(k);
                r.ipa = phones[k];
                r.voiceName = voiceOf[k].empty() ? sv : voiceOf[k];
            } else { r.voice = false; r.file = files[p.recording]; }
            parts.push_back(std::move(r));
        }
    }
    // The words left out, each once, listed and underlined in the text (0.184).
    std::vector<std::string> skipped;
    for (const auto& p : studio::readaloud::split(narrow(text), noSound))
        if (!p.voice && std::find(skipped.begin(), skipped.end(), p.recording) == skipped.end()) skipped.push_back(p.recording);
    readSkipped_.clear();
    for (const std::string& k : skipped) {   // as the language spells it
        std::string shown = k;
        for (auto& l : langs) for (auto& x : l.words) if (studio::readaloud::key(x.word) == k) { shown = x.word; break; }
        readSkipped_.push_back(shown);
    }
    if (editor_.ready()) editor_.send(json{{"type", "readSkipped"}, {"words", readSkipped_}}.dump());
    if (parts.empty()) { flash(L"There's nothing to read in this chapter yet.", 5); return; }
    {   // can this PC speak? Said now, not from the thread.
        std::wstring err;
        Voice test;
        if (!test.open(err)) { flash(err, 8); return; }
    }
    stopReading_ = false;
    readingAloud_ = true;
    HWND h = hwnd();
    const std::wstring baseVoice = w(lib_->setting("readvoice"));
    const Id node = currentNode_;
    // The sentence being read, lit in the editor (on the window's thread); block -1 takes the light away.
    auto light = [this, h, node](int block, int from16, int to16) {
        auto* fn = new std::function<void()>([this, node, block, from16, to16] {
            if (currentNode_ != node || !editor_.ready()) return;
            editor_.send(json{{"type", "readHighlight"}, {"block", block}, {"from", from16}, {"to", to16}}.dump());
        });
        if (!h || !PostMessageW(h, WM_APP_CALL, 0, reinterpret_cast<LPARAM>(fn))) delete fn;
    };
    std::thread([this, parts, h, baseVoice, light] {
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
        std::wstring err, note;
        Voice voice;
        const bool haveVoice = com && voice.open(err);
        if (!haveVoice) note = err.empty() ? L"Read aloud couldn't start the speech voice." : err;
        std::wstring current = L"?";
        int litBlock = -1, litFrom = -1;
        for (const Reading& p : parts) {
            if (stopReading_) break;
            if (p.block != litBlock || p.from16 != litFrom) {
                litBlock = p.block;
                litFrom = p.from16;
                light(p.block, p.from16, p.to16);
            }
            if (p.voice) {
                if (!haveVoice) continue;
                const std::wstring want = p.voiceName.empty() ? baseVoice : p.voiceName;
                if (want != current) { voice.select(want); current = want; }
                if (!p.ipa.empty()) {
                    if (!voice.speakPhones(p.text, p.ipa) && !voice.speak(p.text)) { note = L"Windows' voice wouldn't read the text."; break; }
                } else if (!voice.speak(p.text)) { note = L"Windows' voice wouldn't read the text."; break; }
                while (!voice.done(80)) {
                    if (stopReading_) { voice.purge(); break; }
                }
            } else {
                std::wstring merr;
                if (!mciOpenSound(L"nrread", p.file, merr)) continue;
                mciSendStringW(L"play nrread from 0", nullptr, 0, nullptr);
                for (;;) {
                    wchar_t mode[64] = L"";
                    if (mciSendStringW(L"status nrread mode", mode, 64, nullptr) != 0 || std::wstring(mode) != L"playing" || stopReading_) break;
                    Sleep(40);
                }
                mciSendStringW(L"close nrread", nullptr, 0, nullptr);
            }
        }
        if (com) CoUninitialize();
        light(-1, 0, 0);
        if (!note.empty()) { std::lock_guard<std::mutex> lk(readNoteLock_); readNote_ = note; }
        readingAloud_ = false;
        if (h) InvalidateRect(h, nullptr, FALSE);
    }).detach();
    if (skipped.empty()) flash(L"Reading this chapter aloud. Use Stop reading to end it.", 5);
    else {
        std::wstring list;
        for (size_t i = 0; i < readSkipped_.size() && i < 4; ++i) list += (i ? L", " : L"") + w(readSkipped_[i]);
        if (readSkipped_.size() > 4) list += L"…";
        flash(L"Reading aloud. Left out, with no recording or sounds to say them (underlined in the text): " + list + L".", 9);
    }
    invalidate();
}

// The voice for read aloud (0.181): `key` is "readvoice" (the narrator and fallback) or "readvoice:<language id>". Only voices
// installed in Windows are listed; picking one says a line in it so it can be judged.
std::wstring StudioApp::readVoiceLabel(const std::string& key) const {
    const std::wstring v = w(lib_ ? lib_->setting(key) : std::string());
    if (!v.empty()) return v;
    return key == "readvoice" ? L"Windows' default voice" : L"Same as the narrator";
}

void StudioApp::chooseReadVoice(const std::string& key) {
    std::vector<std::wstring> names;
    {
        std::wstring err;
        Voice v;
        if (!v.open(err)) { flash(err, 8); return; }
        names = v.voices();
    }
    std::vector<PickItem> items;
    const std::wstring cur = w(lib_->setting(key));
    items.push_back({key == "readvoice" ? L"Windows' default voice" : L"Same as the narrator", L"", cur.empty(), [this, key] {
        lib_->setSetting(key, ""); closePicker(); invalidate();
    }});
    for (const std::wstring& n : names)
        items.push_back({n, L"", n == cur, [this, key, n] {
            lib_->setSetting(key, narrow(n));
            closePicker();
            invalidate();
            std::thread([n] {   // a line in that voice
                if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return;
                {
                    std::wstring err;
                    Voice v;
                    if (v.open(err) && v.select(n) && v.speak(L"This is how I sound when I read your book aloud.")) while (!v.done(100)) {}
                }
                CoUninitialize();
            }).detach();
        }});
    if (names.empty()) { flash(L"No other voices are installed in Windows. More can be added in Windows' Settings, under Time & language, Speech.", 8); }
    openPicker(key == "readvoice" ? L"Read-aloud voice" : key.rfind("readvoice:entry:", 0) == 0 ? L"Voice for their lines" : L"Voice for this language", std::move(items));
}

// The words read aloud left out of this chapter (0.184): each opens its language's page on it, to give it a recording or
// sounds.
void StudioApp::showReadSkipped() {
    if (readSkipped_.empty()) { flash(L"Read aloud didn't leave any words out of this chapter.", 5); return; }
    const ManuscriptNode* n = lib_->node(currentNode_);
    const Book* b = n ? lib_->book(n->bookId) : nullptr;
    if (!b) return;
    std::vector<PickItem> items;
    for (const std::string& word : readSkipped_) {
        std::wstring where;
        Id world = b->worldId, book = b->worldId.empty() ? b->id : Id{};
        std::string langId;
        for (int pass = 0; pass < 2 && langId.empty(); ++pass) {
            const Id wid = pass == 0 ? b->worldId : Id{}, bid = pass == 0 ? Id{} : b->id;
            if (pass == 0 && wid.empty()) continue;
            for (auto& l : conlangs(wid, bid))
                for (auto& x : l.words)
                    if (studio::readaloud::key(x.word) == studio::readaloud::key(word)) { langId = l.id; where = w(l.name); world = wid; book = bid; break; }
        }
        items.push_back({w(word), where.empty() ? L"No recording or sounds" : where + L" \u00B7 no recording or sounds", false,
                         [this, world, book, langId, word] {
                             closePicker();
                             openWorldbuilding(world, world.empty() ? book : Id{});
                             wb_.language = langId;
                             openLanguages();
                             if (!langId.empty()) { setFocus({Focus::Language, langId, "w:" + word}); scrollToWord_ = word; }
                             invalidate();
                         }});
    }
    openPicker(L"Words read aloud left out", std::move(items));
}

void StudioApp::stopReadAloud() {
    stopReading_ = true;
    invalidate();
}

// Opens NorthRay Conlang on one of this world's (or book's) languages, in this library.
void StudioApp::openInConlang(const std::string& languageId) {
    const cjui::InstalledInfo inst = cjui::findInstalledApp("conlang", "NorthRayConlang.exe");
    if (!inst.found || inst.exe.empty()) {
        flash(L"NorthRay Conlang isn't installed. Get it from NorthRay Launcher, then try again.", 7);
        return;
    }
    const std::string key = conlangKey(wb_.world, wb_.world.empty() ? wb_.book : Id{});
    std::wstring folder = w(lib_->folder());
    while (!folder.empty() && (folder.back() == L'\\' || folder.back() == L'/')) folder.pop_back();   // a closing \" would be read as a quote
    std::wstring line = L"\"" + inst.exe + L"\" --library \"" + folder + L"\" --open " + w(key) + L" " + w(languageId);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, inst.dir.c_str(), &si, &pi)) {
        flash(L"NorthRay Conlang couldn't be started.", 6);
        return;
    }
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    flash(L"Opening NorthRay Conlang.", 4);
}

// NorthRay Conlang edits the same library setting while Writing Studio is open (0.114): when the writing book's languages
// change underneath, the editor's spell checker is sent them again (and the Languages page is drawn again).
void StudioApp::refreshConlangs() {
    if (!lib_) return;
    const Book* b = lib_->book(writingBook_);
    std::string raw = b ? lib_->setting(conlangKey(b->worldId, b->worldId.empty() ? b->id : Id{})) : std::string();
    if (raw == sentConlangs_) return;
    const bool first = sentConlangs_.empty() && raw.empty();
    sentConlangs_ = std::move(raw);
    if (first) return;
    if (ws_ == Workspace::Writing && b) sendView();
    invalidate();
}

}  // namespace nrs
