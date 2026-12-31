// The Writing workspace (manuscript outline, editor, details) and the import preview.
#include "studio_app.hpp"
#include "studio/asof.hpp"
#include "studio/calendar.hpp"
#include "studio/chapter_dates.hpp"
#include <ctime>
#include "cjui/dialog.hpp"
#include "cjui/menu.hpp"

#include "cjui/format.hpp"
#include "cjui/http.hpp"
#include "studio/document.hpp"
#include "studio/innertext.hpp"
#include "studio/quotes.hpp"

#include <shobjidl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <functional>
#include <set>
#include <nlohmann/json.hpp>
#include <sstream>
#include <thread>
#include <cstdio>
#include <filesystem>

namespace nrs {
std::vector<Id> booksInReadingOrder(const studio::Library& lib, const Id& world, const Id& book);   // studio_world.cpp

// Base64 (from the editor's pasted pictures); "" if it isn't base64.
static std::string decodeBase64(const std::string& in) {
    static const auto table = [] {
        std::array<int, 256> t{};
        t.fill(-1);
        const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) t[(unsigned char)a[i]] = i;
        return t;
    }();
    std::string out;
    out.reserve(in.size() * 3 / 4);
    unsigned buf = 0;
    int bits = 0;
    for (char c : in) {
        if (c == '=') break;
        if (c == '\n' || c == '\r' || c == ' ') continue;
        const int v = table[(unsigned char)c];
        if (v < 0) return {};
        buf = (buf << 6) | (unsigned)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += (char)((buf >> bits) & 0xFF);
        }
    }
    return out;
}

using nlohmann::json;
using namespace studio;


const UINT_PTR kCloseTimer = 3;



static std::wstring w(const std::string& s) { return widen(s); }

static std::wstring thousands(std::int64_t n) {
    std::wstring s = std::to_wstring(n < 0 ? -n : n), out;
    int c = 0;
    for (auto it = s.rbegin(); it != s.rend(); ++it) {
        if (c && c % 3 == 0) out.insert(out.begin(), L',');
        out.insert(out.begin(), *it);
        ++c;
    }
    return (n < 0 ? L"-" : L"") + out;
}
static std::wstring wordsLabel(std::int64_t n) { return thousands(n) + (n == 1 ? L" word" : L" words"); }

std::wstring StudioApp::exeDir() const {
    wchar_t buf[MAX_PATH * 2];
    const DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)std::size(buf));
    std::wstring d(buf, n);
    return d.substr(0, d.find_last_of(L"\\/"));
}

std::wstring StudioApp::nodeLabel(const ManuscriptNode& n) const {
    return n.title.empty() ? w(label(n.kind)) : w(n.title);
}

std::int64_t StudioApp::nodeTotalWords(const Id& id) const {
    const ManuscriptNode* n = lib_->node(id);
    if (!n) return 0;
    std::int64_t t = n->wordCount;
    for (auto* c : lib_->childrenOf(n->bookId, id)) t += nodeTotalWords(c->id);
    return t;
}

// ------------------------------------------------------------------- editor

void StudioApp::ensureEditor() {
    if (editorStarted_ || !lib_) return;
    editorStarted_ = true;
    editorNote_.clear();
    CreateDirectoryW((stateDir() + L"\\WebView2").c_str(), nullptr);
    const std::wstring objects = w(lib_->folder()) + L"\\objects";
    CreateDirectoryW(objects.c_str(), nullptr);
    if (!editor_.create(hwnd(), exeDir(), stateDir() + L"\\WebView2", objects, L"editor.html",
                        [this](const std::string& m) { editorMessage(m); })) {
        editorNote_ = editor_.error();
        return;
    }
    editor_.setZoom(interfaceZoom());   // the interface's size (suite 0.172)
    // Right-click a name: "Add “Maren” to the bible…", or "Open “Maren” in the bible" when it's there.
    editor_.setContextItems([this](const std::wstring& selection) {
        std::vector<std::pair<std::wstring, std::function<void()>>> items;
        std::string name = selection.empty() ? contextWord_ : narrow(selection);
        while (!name.empty() && (name.back() == ' ' || name.back() == '\n' || name.back() == '\r')) name.pop_back();
        while (!name.empty() && name.front() == ' ') name.erase(0, 1);
        // A symbol from NorthRay Glyph (0.113), at the cursor.
        items.push_back({L"Insert a symbol from NorthRay Glyph\u2026", [this] { insertGlyphSymbol(); }});
        // Paste as plain text (0.110, also Ctrl+Shift+V): the words without the source's bold, italics or layout, tidied like
        // any paste (curly quotes, dashes, ellipses).
        if (IsClipboardFormatAvailable(CF_UNICODETEXT))
            items.push_back({L"Paste as plain text (Ctrl+Shift+V)", [this] {
                std::wstring text;
                if (OpenClipboard(hwnd())) {
                    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
                        if (const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(h))) { text = p; GlobalUnlock(h); }
                    }
                    CloseClipboard();
                }
                if (!text.empty() && editor_.ready()) editor_.send(json{{"type", "pastePlain"}, {"text", narrow(text)}}.dump());
            }});
        // Words chosen as a note to yourself (0.94): never printed or exported. Again on a note takes it off.
        if (!selection.empty())
            items.push_back({L"Draft note (not printed)", [this] { editor_.send(R"({"type":"command","name":"draftNote"})"); }});
        // Inner text (0.139): thought, telepathy, signing and the rest, as the book's styles; Alt+Shift+letter does the same.
        if (lib_ && !selection.empty()) {
            const studio::innertext::Book ib = studio::innertext::bookSettings(*lib_, writingBook_);
            for (const auto& st : ib.styles) {
                std::wstring label = L"Mark as\x1F" + widen(st.name);
                if (!st.key.empty()) label += L"  (Alt+Shift+" + widen(st.key) + L")";
                items.push_back({label, [this, id = st.id] { editor_.send(json{{"type", "command"}, {"name", "markInner"}, {"style", id}}.dump()); }});
            }
            items.push_back({L"Mark as\x1FNot inner text", [this] { editor_.send(R"({"type":"command","name":"markInner","style":""})"); }});
        }
        // Set-ups and pay-offs (0.117): comments that say what's planted and where it pays off.
        if (!selection.empty()) {
            items.push_back({L"Mark as a set-up\u2026", [this] { editor_.send(R"({"type":"command","name":"setup"})"); }});
            items.push_back({L"Mark as a pay-off\u2026", [this] { editor_.send(R"({"type":"command","name":"payoff"})"); }});
        }
        // A passage the bible quotes for a character or creature (0.165).
        if (!selection.empty() && currentNode_.size())
            items.push_back({L"Use as a quote for\u2026", [this, sel = narrow(selection)] {
                pendingQuote_ = sel;   // after the menu has closed
                SetTimer(hwnd(), kQuoteTimer, 10, nullptr);
            }});
        // On a scene break (0.108): its scene's own date, in the details card.
        if (!contextBreak_.sid.empty())
            items.push_back({L"Set this scene's date\u2026", [this, b = contextBreak_] { openBreakWhen(b); }});
        if (!contextBreak_.sid.empty())
            items.push_back({L"Name this scene\u2026", [this, b = contextBreak_] {
                pendingBreakName_ = b;   // after the menu has closed
                SetTimer(hwnd(), kBreakNameTimer, 10, nullptr);
            }});
        if (!contextBreak_.sid.empty())
            items.push_back({L"Set this scene's viewpoint\u2026", [this, b = contextBreak_] {
                pendingBreakPov_ = b;   // after the menu has closed
                SetTimer(hwnd(), kBreakPovTimer, 10, nullptr);
            }});
        // Who says a line of dialogue (0.184), for read aloud: the people in this chapter, the narrator, or worked out.
        if (lib_ && contextPara_.quoted && contextPara_.block >= 0 && currentNode_.size()) {
            const int blk = contextPara_.block;
            const std::string cur = contextPara_.speaker;
            auto set = [this, blk](const std::string& who) {
                if (editor_.ready()) editor_.send(json{{"type", "setSpeaker"}, {"block", blk}, {"speaker", who}}.dump());
            };
            const std::wstring head = L"Who says this line\x1F";
            auto tick = [&](bool on) { return on ? std::wstring(L"\u2713 ") : std::wstring(); };
            items.push_back({head + tick(cur.empty()) + L"Work it out from the text", [set] { set(""); }});
            items.push_back({head + tick(cur == "-") + L"The narrator", [set] { set("-"); }});
            std::vector<Id> people;
            if (const ManuscriptNode* cn = lib_->node(currentNode_)) {
                const auto app = lib_->appearancesIn(cn->bookId);
                if (auto it = app.find(cn->id); it != app.end())
                    for (const Id& id : it->second)
                        if (const Entry* e = lib_->entry(id); e && !e->deleted && (e->kind == "character" || e->kind == "creature") && people.size() < 14) people.push_back(id);
            }
            if (!cur.empty() && cur != "-" && std::find(people.begin(), people.end(), cur) == people.end() && lib_->entry(cur)) people.insert(people.begin(), cur);
            for (const Id& id : people)
                if (const Entry* e = lib_->entry(id)) items.push_back({head + tick(cur == id) + w(e->name), [set, id] { set(id); }});
        }
        // The chapter's header picture (0.92), whatever is under the pointer.
        if (lib_)
            if (const ManuscriptNode* cn = lib_->node(currentNode_); cn && cn->kind != NodeKind::Scene)
                items.push_back({L"Choose header picture\u2026", [this, id = cn->id] {
                    pendingHeaderNode_ = id;   // after the menu has closed
                    SetTimer(hwnd(), 12, 10, nullptr);
                }});
        if (name.empty() || name.size() > 60 || name.find('\n') != std::string::npos || !lib_) return items;
        const studio::Book* bk = lib_->book(writingBook_);
        if (!bk) return items;
        if (const Entry* had = lib_->findEntryNamed(bk->worldId, bk->worldId.empty() ? bk->id : Id{}, name)) {
            items.push_back({L"Open \u201C" + w(had->name) + L"\u201D in the bible", [this, id = had->id] {
                if (const Entry* e = lib_->entry(id); e && !e->deleted) {
                    openWorldbuilding(e->worldId, e->worldId.empty() ? e->bookId : Id{});
                    openEntry(id);
                }
            }});
        } else {
            items.push_back({L"Add \u201C" + w(name) + L"\u201D to the bible\u2026", [this, name] {
                pendingBibleName_ = name;   // after the menu has closed
                SetTimer(hwnd(), 6, 10, nullptr);
            }});
        }
        return items;
    });
}

// Opens a chapter in Writing with some words found and highlighted (Review's "Show it", Appears in).
void StudioApp::showInWriting(const Id& book, const Id& node, std::vector<std::string> words) {
    pendingFind_ = std::move(words);
    const bool same = currentNode_ == node && writingBook_ == book;
    writingBook_ = book;
    currentNode_ = node;
    openWriting(book);
    // The chapter was already open (nothing reloads): find the words in it now.
    if (same && !pendingFind_.empty() && editor_.ready() && !loadPending_) {
        editor_.send(json{{"type", "find"}, {"words", pendingFind_}}.dump());
        pendingFind_.clear();
    }
}

void StudioApp::sendLoad() {
    if (!lib_ || currentNode_.empty()) return;
    const ManuscriptNode* n = lib_->node(currentNode_);
    if (!n) return;
    if (!editor_.ready()) { loadPending_ = true; return; }
    loadPending_ = false;
    readSkipped_.clear();   // a chapter loaded afresh: the editor drops its underlines too (0.184)
    const Book* b = lib_->book(n->bookId);
    const char* placeholder = n->kind == NodeKind::Scene ? "Start writing this scene."
                            : n->kind == NodeKind::Part ? "A part can open with a page of its own, such as an epigraph. Leave it empty if it doesn't."
                                                         : "Start writing this chapter.";
    sendView();   // the names for this book's world, before its text arrives
    json msg = {{"type", "load"}, {"id", n->id}, {"title", n->title}, {"language", b ? b->language : "en-GB"}, {"dark", pal_.dark},
                {"readOnly", n->deleted != 0}, {"focus", loadFocus_}, {"placeholder", placeholder}};
    loadFocus_ = true;
    // The book's chapters, for the chapter list under the chapter's name in the bar (0.49).
    msg["chapters"] = json::array();
    for (const ManuscriptNode* c : lib_->manuscriptOf(n->bookId)) {
        int depth = 0;
        for (const ManuscriptNode* p = lib_->node(c->parentId); p && depth < 4; p = lib_->node(p->parentId)) ++depth;
        msg["chapters"].push_back({{"id", c->id}, {"title", c->title}, {"kind", c->kind == NodeKind::Part ? "part" : c->kind == NodeKind::Scene ? "scene" : "chapter"},
                                   {"depth", depth}, {"words", c->wordCount}});
    }
    msg["doc"] = json::parse(lib_->nodeContent(n->id), nullptr, false);
    if (msg["doc"].is_discarded()) msg["doc"] = json::parse(doc::emptyDoc());
    msg["head"] = chapterHeadJson(*n);   // its header picture, date and viewpoint, over the text (0.92)
    lastHead_ = msg["head"].dump();
    editor_.send(msg.dump());
    sendComments();
    if (!pendingComment_.empty()) {
        editor_.send(json{{"type", "selectComment"}, {"id", pendingComment_}}.dump());
        pendingComment_.clear();
    }
    if (!pendingFind_.empty()) {
        editor_.send(json{{"type", "find"}, {"words", pendingFind_}}.dump());
        pendingFind_.clear();
    }
    if (pendingScene_ > 0) {   // a scene row in the outline (0.108)
        editor_.send(json{{"type", "goToScene"}, {"scene", pendingScene_}}.dump());
        pendingScene_ = 0;
    }
    liveWords_ = n->wordCount;
    selectionWords_ = 0;
}

void StudioApp::editorMessage(const std::string& text) {
    json m = json::parse(text, nullptr, false);
    if (!m.is_object() || !lib_) return;
    const std::string type = m.value("type", "");
    if (type == "togglePanel") {   // F3 / F4 pressed in the text
        if (m.value("which", "") == "side") { toggleOutline(); return; }
        settings_.writingDetails = !settings_.writingDetails;   // the chapter's details (0.70)
        saveSettings();
        invalidate();
        return;
    }
    if (type == "ready") {
        refreshSymbols();
        sendSymbols();   // NorthRay Glyph's (0.109), with their short codes (0.113)
        editor_.send(json{{"type", "theme"}, {"dark", pal_.dark}}.dump());
        sendView();
        if (loadPending_ || !currentNode_.empty()) sendLoad();
    } else if (type == "change") {
        const std::string id = m.value("id", "");
        if (!m.contains("doc") || !lib_->node(id)) return;
        editorDirty_ = false;
        saveFailed_ = !lib_->saveNodeContent(id, m["doc"].dump());
        editor_.send(json{{"type", "saved"}, {"id", id}, {"ok", !saveFailed_}}.dump());
        if (saveFailed_) flash(w("Couldn't save the text: " + lib_->lastError()), 15);
    } else if (type == "sprint") {   // the editor's writing sprint (0.53), for NorthRay Capture
        if (m.value("running", false)) {
            sprint_.running = true;
            sprint_.end = m.value("end", (std::int64_t)0);
            sprint_.minutes = m.value("minutes", 0);
            sprint_.words = m.value("words", (std::int64_t)0);
        } else {
            sprint_.running = false;
            sprint_.lastAt = (std::int64_t)std::time(nullptr) * 1000;
            sprint_.lastWords = m.value("words", (std::int64_t)0);
            sprint_.lastMinutes = m.value("minutes", 0);
            sprint_.lastFinished = m.value("finished", false);
        }
        writeSummary();
    } else if (type == "saved-state") {
        editorDirty_ = m.value("dirty", false);
    } else if (type == "appCommand") {   // Ctrl+K, Ctrl+/ typed in the text
        const std::string name = m.value("name", "");
        if (name == "jump") focusTopSearch();
        else if (name == "shortcuts") showShortcuts();
    } else if (type == "navigate") {
        stepNode(m.value("delta", 0) < 0 ? -1 : 1, true, true);
    } else if (type == "openNode") {   // a chapter chosen from the list in the bar (0.49)
        const std::string id = m.value("id", "");
        if (const ManuscriptNode* c = lib_ ? lib_->node(id) : nullptr; c && c->bookId == writingBook_ && !c->deleted) selectNode(c->id, true);
    } else if (type == "flushed") {
        if (closePending_) { KillTimer(hwnd(), kCloseTimer); closePending_ = false; finishClosing(); return; }
    } else if (type == "stats") {
        if (m.value("id", "") == currentNode_) {
            liveWords_ = m.value("words", (std::int64_t)0);
            selectionWords_ = m.value("selectionWords", (std::int64_t)0);
        }
    } else if (type == "picture") {
        pictureMessage(text);
        return;
    } else if (type == "comment" || type == "commentFocus") {
        commentMessage(text);
        return;
    } else if (type == "view") {
        // The writer changed the writing view: remember it; focus mode changes the layout.
        if (m.contains("settings") && m["settings"].is_object()) {
            settings_.writingView = m["settings"].dump();
            saveSettings();
            invalidate();
        }
    } else if (type == "styleRules") {
        // The writer's own rules (and ignored words) changed: kept with the world, or the independent book.
        const StyleScope sc = styleScope();
        if (sc.key.empty()) return;
        json st = {{"version", 1},
                   {"rules", m.contains("rules") && m["rules"].is_array() ? m["rules"] : json::array()},
                   {"ignore", m.contains("ignore") && m["ignore"].is_object() ? m["ignore"] : json::object()},
                   {"words", m.contains("words") && m["words"].is_array() ? m["words"] : json::array()}};   // the world's dictionary
        if (st["rules"].size() > 1000) return;
        if (!lib_->setSetting(sc.key, st.dump())) flash(w("Couldn't save the style rules: " + lib_->lastError()), 8);
    } else if (type == "styleExport") {
        if (m.contains("data")) styleFileExport(m["data"].dump());
    } else if (type == "styleImport") {
        styleFileImport();
    } else if (type == "contextWord") {
        contextWord_ = m.value("text", "");
        return;
    } else if (type == "contextPara") {    // a right-click: the paragraph under it (0.184)
        contextPara_ = {m.value("block", -1), m.value("quoted", false), m.value("speaker", std::string())};
        return;
    } else if (type == "contextBreak") {   // a right-click, on a scene break or not (0.108)
        contextBreak_ = breakFrom(m);
        return;
    } else if (type == "breakName") {      // its name under the break clicked (0.109)
        pendingBreakName_ = breakFrom(m);
        pendingBreakName_.name = m.value("name", "");
        SetTimer(hwnd(), kBreakNameTimer, 10, nullptr);
    } else if (type == "breakWhen") {      // its date under the break clicked (0.108)
        openBreakWhen(breakFrom(m));
    } else if (type == "editWhen") {
        editWhenInWriting();
    } else if (type == "entry") {
        // Ctrl+click on a name from the bible: its page in Worldbuilding.
        if (const Entry* e = lib_->entry(m.value("id", "")); e && !e->deleted) {
            const Id id = e->id;
            openWorldbuilding(e->worldId, e->worldId.empty() ? e->bookId : Id{});
            openEntry(id);
        }
    } else if (type == "link") {
        cjui::openInBrowser(m.value("href", ""));
    } else if (type == "openFonts") {
        // "Add fonts to this world…" in the typeface list (0.42): Worldbuilding › Fonts for the book's world.
        if (const Book* b = lib_ ? lib_->book(writingBook_) : nullptr) {
            openWorldbuilding(b->worldId, b->worldId.empty() ? b->id : Id{});
            openFonts({});
        }
    } else if (type == "insertImage") {
        // Same picker as covers; the image is stored once in the library by content.
        IFileOpenDialog* dlg = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
        COMDLG_FILTERSPEC types[] = {{L"Pictures (JPEG, PNG, GIF, WebP)", L"*.jpg;*.jpeg;*.png;*.gif;*.webp"}};
        dlg->SetFileTypes(1, types);
        dlg->SetTitle(L"Insert a picture");
        if (SUCCEEDED(dlg->Show(hwnd()))) {
            IShellItem* item = nullptr;
            if (SUCCEEDED(dlg->GetResult(&item))) {
                PWSTR path = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    std::ifstream f(path, std::ios::binary);
                    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                    std::wstring file = path;
                    file = file.substr(file.find_last_of(L"\\/") + 1);
                    const std::wstring stem = file.substr(0, file.find_last_of(L'.'));
                    if (bytes.size() > 200u * 1024 * 1024) flash(L"That picture is too large (over 200 MB).", 6);
                    else if (!bytes.empty()) {
                        // Into the artwork library, then the text, at the widest size that prints sharply.
                        const Id art = lib_->addArtwork(bytes, narrow(stem), narrow(file));
                        if (art.empty()) flash(w(lib_->lastError()), 8);
                        else insertArtwork(art);
                    }
                    CoTaskMemFree(path);
                }
                item->Release();
            }
        }
        dlg->Release();
    } else if (type == "pasteImage") {
        // A picture pasted into the text (0.37): into the artwork library, then the text, as if inserted.
        if (m.value("tooLarge", false)) { flash(L"That picture is too large to paste (over 40 MB). Insert it from a file instead.", 6); return; }
        const std::string bytes = decodeBase64(m.value("data", ""));
        if (bytes.empty()) { flash(L"Couldn't read the pasted picture.", 5); return; }
        const std::string mime = m.value("mime", "image/png");
        std::string ext = mime.substr(mime.find('/') + 1);
        if (ext == "jpeg") ext = "jpg";
        std::string name = m.value("name", "");
        if (name.empty() || name == "image." + ext) name = "Pasted picture." + ext;
        const std::string stem = name.substr(0, name.find_last_of('.'));
        const Id art = lib_->addArtwork(bytes, stem, name);
        if (art.empty()) flash(w(lib_->lastError()), 8);
        else insertArtwork(art);
    } else if (type == "failed") {
        editorNote_ = L"The editor stopped working. Switch to the Library and back to restart it; your text up to the last save is safe.";
        editor_.destroy();
        editorStarted_ = false;
    }
    invalidate();
}

bool StudioApp::focusMode() const {
    if (ws_ != Workspace::Writing) return false;
    json v = json::parse(settings_.writingView, nullptr, false);
    return v.is_object() && v.value("focus", false);
}

// The writing view, and every name (and other name) in the book's world bible, for the editor to link.
void StudioApp::sendView() {
    if (!editor_.ready() || !lib_) return;
    json v = json::parse(settings_.writingView, nullptr, false);
    json msg = {{"type", "view"}, {"settings", v.is_object() ? v : json::object()}, {"names", json::array()}};
    if (const Book* wb = lib_->book(writingBook_))   // this world can have its key sounds off (0.181)
        if (!wb->worldId.empty() && lib_->setting("keysounds:" + wb->worldId) == "0") msg["settings"]["sound"] = "off";
    if (lib_->book(writingBook_)) {   // the book's one typeface, on the writing page too (0.183)
        const std::string bf = lib_->setting("bookfont:" + writingBook_);
        if (!bf.empty()) {
            for (auto& f : studio::typeset::fontFamilies(typesetResources(writingBook_).fontsFolder))
                if (f.id == bf) msg["bookFont"] = f.name;
        }
    }
    msg["typing"] = json::array();   // the world's own typing shortcuts (0.182)
    if (const Book* tb = lib_->book(writingBook_))
        if (!tb->worldId.empty()) {
            const json t = json::parse(lib_->setting("typing:" + tb->worldId), nullptr, false);
            if (t.is_array()) msg["typing"] = t;
        }
    if (const Book* b = lib_->book(writingBook_)) {
        // As of the book being written (0.136): its versions, and nothing revealed in a later book.
        const studio::asof::Shelf order = b->worldId.empty() ? studio::asof::Shelf{} : studio::asof::shelfOf(*lib_, b->worldId, {});   // by series (0.147)
        // The book as the card names it, and its calendar for ages (0.189: each card says how they are in this book).
        const std::string seriesLabel = order.seriesLabel(b->id);
        const std::string bookLabel = (seriesLabel.empty() ? std::string() : seriesLabel + ": ") + b->title;
        const studio::cal::Calendar bookCal = studio::cal::calendarOfBook(*lib_, b->id);
        for (const Entry* real : lib_->entriesOf(b->worldId, b->worldId.empty() ? b->id : Id{})) {
            const Entry asOf = order.order.empty() ? *real : studio::asof::entryIn(*real, b->id, order);
            const Entry* e = &asOf;
            json names = json::array({e->name});
            for (auto& a : e->aliases) names.push_back(a);
            // What the name card shows on hover: the essentials, and the picture (from the library's objects).
            std::string details;
            int lines = 0;
            for (size_t at = 0; at < e->details.size() && lines < 6;) {
                size_t nl = e->details.find('\n', at);
                if (nl == std::string::npos) nl = e->details.size();
                std::string line = e->details.substr(at, nl - at);
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
                if (!line.empty()) { details += line + "\n"; ++lines; }
                at = nl + 1;
            }
            json one = {{"id", e->id}, {"names", names}, {"name", e->name}, {"kind", entryKindLabel(e->kind)},
                        {"summary", e->summary.substr(0, 600)}, {"details", details}, {"image", e->imageBlob}};
            one["icon"] = iconJson(*e);   // the bible's icon on the name card (0.102)
            // In this book (0.189): their age here, this book's note, and whether its versions change the card.
            {
                one["book"] = bookLabel;
                one["bookNote"] = real->bookNote(b->id).substr(0, 600);
                one["changed"] = asOf.summary != real->summary || asOf.details != real->details;
                if (real->kind == "character" || real->kind == "creature") {
                    const studio::cal::Birth bi = studio::cal::birthOf(bookCal, asOf);
                    if (bi.ageless) one["age"] = "ageless";
                    else if (!bi.appears.empty()) one["age"] = "looks " + bi.appears;
                    else if (bi.known) {
                        const auto ages = studio::cal::agesThroughBooks(*lib_, bookCal, bi, {b->id});
                        if (!ages.empty()) one["age"] = studio::cal::ageText(bookCal, ages.front());
                    }
                }
            }
            msg["names"].push_back(std::move(one));
        }
    }
    // Comic scripts: the styles, and where this chapter's page numbers start (pages in the chapters before it).
    msg["comic"] = isComic(writingBook_);
    msg["screen"] = scriptKind(writingBook_);
    if (msg["comic"].get<bool>()) {
        int pages = 0;
        for (const ManuscriptNode* n : lib_->manuscriptOf(writingBook_)) {
            if (n->id == currentNode_) break;
            const json d = json::parse(lib_->nodeContent(n->id), nullptr, false);
            if (d.is_object() && d.contains("content") && d["content"].is_array())
                for (auto& p : d["content"])
                    if (p.is_object() && p.value("type", "") == "paragraph" && p.value("attrs", json::object()).value("style", "") == "page") ++pages;
        }
        msg["comicPageStart"] = pages;
    }
    const StyleScope sc = styleScope();
    if (!sc.key.empty()) {
        json st = json::parse(lib_->setting(sc.key), nullptr, false);
        msg["style"] = {{"scope", sc.key}, {"name", sc.name}, {"label", sc.label},
                        {"rules", st.is_object() && st.contains("rules") && st["rules"].is_array() ? st["rules"] : json::array()},
                        {"ignore", st.is_object() && st.contains("ignore") && st["ignore"].is_object() ? st["ignore"] : json::object()},
                        {"words", st.is_object() && st.contains("words") && st["words"].is_array() ? st["words"] : json::array()}};
        // The world's constructed languages, for the spell checker (0.36).
        json langs = json::array();
        if (const Book* b = lib_->book(writingBook_))
            for (const auto& l : conlangs(b->worldId, b->worldId.empty() ? b->id : Id{})) {
                const conlang::SpellData sd = conlang::spellData(l);
                json words = json::array();
                std::set<std::string> whole;
                for (auto& wd : l.words)
                    if (std::find(sd.words.begin(), sd.words.end(), wd.word) != sd.words.end() && whole.insert(wd.word).second)
                        words.push_back({{"word", wd.word}, {"meaning", wd.meaning.substr(0, 200)}});
                for (auto& p : sd.words)
                    if (!whole.count(p)) words.push_back(p);   // the parts of hyphenated words
                langs.push_back({{"name", l.name}, {"words", words}, {"prefixes", sd.prefixes}, {"suffixes", sd.suffixes}});
            }
        msg["style"]["languages"] = langs;
        if (const Book* b = lib_->book(writingBook_)) sentConlangs_ = lib_->setting(conlangKey(b->worldId, b->worldId.empty() ? b->id : Id{}));
    }
    msg["fonts"] = editorFonts(writingBook_);   // the world's typefaces, for words set in them (0.41)
    // The book's own typeface by name, for the typeface box (0.42).
    {
        const auto design = studio::typeset::designFromJson(lib_->setting("typeset:" + writingBook_));
        std::string name = design.font;
        for (const auto& f : studio::typeset::fontFamilies(fontFoldersFor(writingBook_))) if (f.id == design.font) name = f.name;
        msg["bookFont"] = name;
    }
    editor_.send(msg.dump());
    // Inner-text styles (0.139): how each looks here, and their shortcut letters.
    {
        const studio::innertext::Book ib = studio::innertext::bookSettings(*lib_, writingBook_);
        json styles = json::array();
        for (const auto& st : ib.styles) styles.push_back({{"id", st.id}, {"name", st.name}, {"key", st.key}});
        json msgInner{{"type", "inner"}, {"styles", styles}, {"css", studio::innertext::editorCss(ib)}};
        // Converting the book's draft marking as text is pasted (0.146), when Typesetting › Inner text says to.
        if (ib.pasteConvert && !ib.pasteMarking.empty()) {
            static const std::map<std::string, std::string> labels = {{"asterisks", "*asterisks*"}, {"underscores", "_underscores_"},
                {"angle", "<angle brackets>"}, {"square", "[square brackets]"}, {"curly", "{curly brackets}"},
                {"single quotes", "\xE2\x80\x98single quotes\xE2\x80\x99"}, {"italics", "italics"}, {"note", "your note marks"}};
            const std::string dlg = ib.dialogue.empty() ? settings_.dialogueQuotes : ib.dialogue;
            std::string styleName = ib.pasteStyle == "note" ? std::string("notes to self") : std::string("inner text");
            for (const auto& st : ib.styles) if (st.id == ib.pasteStyle) styleName = st.name;
            json pp{{"marking", ib.pasteMarking}, {"style", ib.pasteMarking == "note" ? std::string("note") : ib.pasteStyle},
                    {"styleName", ib.pasteMarking == "note" ? std::string("notes to self") : styleName},
                    {"label", labels.count(ib.pasteMarking) ? labels.at(ib.pasteMarking) : ib.pasteMarking}, {"dialogueSingle", dlg == "single"}};
            if (ib.pasteMarking == "note") {
                pp["open"] = ib.noteOpen.empty() ? settings_.noteOpen : ib.noteOpen;
                pp["close"] = ib.noteOpen.empty() ? settings_.noteClose : ib.noteClose;
            }
            msgInner["paste"] = pp;
        }
        editor_.send(msgInner.dump());
    }
}

StudioApp::StyleScope StudioApp::styleScope() const {
    StyleScope s;
    const Book* b = lib_ ? lib_->book(writingBook_) : nullptr;
    if (!b) return s;
    if (const World* wd = b->worldId.empty() ? nullptr : lib_->world(b->worldId)) {
        s.key = "style:world:" + wd->id;
        s.name = wd->name;
        s.label = "the world " + wd->name;
    } else {
        s.key = "style:book:" + b->id;
        s.name = b->title;
        s.label = "this book";
    }
    return s;
}

void StudioApp::styleFileExport(const std::string& text) {
    IFileSaveDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    COMDLG_FILTERSPEC types[] = {{L"NorthRay style rules", L"*.nrstyle.json"}};
    dlg->SetFileTypes(1, types);
    dlg->SetDefaultExtension(L"nrstyle.json");
    std::wstring name = w(styleScope().name);
    for (auto& c : name) if (wcschr(L"\\/:*?\"<>|", c)) c = L'-';
    dlg->SetFileName((name + L" style rules.nrstyle.json").c_str());
    dlg->SetTitle(L"Export style rules");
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
    json j = json::parse(text, nullptr, false);
    std::string err;
    if (j.is_object() && atomicWrite(path, j.dump(2), err)) editor_.send(json{{"type", "notice"}, {"text", "Style rules exported."}}.dump());
    else cjui::messageBox(hwnd(), w("The rules couldn't be saved.\n\n" + err).c_str(), L"Export style rules", MB_OK | MB_ICONWARNING);
}

void StudioApp::styleFileImport() {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    COMDLG_FILTERSPEC types[] = {{L"NorthRay style rules", L"*.nrstyle.json;*.json"}};
    dlg->SetFileTypes(1, types);
    dlg->SetTitle(L"Import style rules");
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
    std::ifstream f(path.c_str(), std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (text.size() > 4 * 1024 * 1024) { editor_.send(json{{"type", "notice"}, {"text", "That file is too big to be style rules."}}.dump()); return; }
    json j = json::parse(text, nullptr, false);
    if (!j.is_object()) { editor_.send(json{{"type", "notice"}, {"text", "That file isn't NorthRay style rules."}}.dump()); return; }
    editor_.send(json{{"type", "styleImported"}, {"data", j}}.dump());   // the editor checks every rule
}

// F3, the top bar's button and the Outline button (0.99): with room, show or hide the docked outline (remembered); without,
// open or close it as a drawer beside the page, which closes again once a chapter is picked.
void StudioApp::toggleOutline() {
    if (outlineNarrow_) outlineDrawer_ = !outlineDrawer_;
    else {
        settings_.showSide = !settings_.showSide;
        saveSettings();
    }
    invalidate();
}

void StudioApp::placeEditor() {
    const bool show = ws_ == Workspace::Writing && lib_ && !currentNode_.empty() && editorNote_.empty();
    if (!show) { editor_.hide(); return; }
    const float s = gfx_.dpiScale();
    const Rect pw = toWindow(pageRect_);   // the zoomed area's page in the window (0.98)
    RECT rc{(LONG)std::lround(pw.x * s), (LONG)std::lround(pw.y * s), (LONG)std::lround(pw.right() * s), (LONG)std::lround(pw.bottom() * s)};
    editor_.place(rc);
}

// --------------------------------------------------------------- navigation

void StudioApp::openWriting(const Id& bookId) {
    if (!lib_ || !lib_->book(bookId)) return;
    commitFields();
    ws_ = Workspace::Writing;
    if (writingBook_ != bookId) { binderScroll_ = 0; currentNode_.clear(); }
    writingBook_ = bookId;
    ensureEditor();
    // Something to write in: the last node, else the first with text, else a new first chapter.
    const ManuscriptNode* cur = currentNode_.empty() ? nullptr : lib_->node(currentNode_);
    if (!cur || cur->deleted || cur->bookId != bookId) {
        currentNode_.clear();
        auto all = lib_->manuscriptOf(bookId);
        for (auto* n : all) if (n->kind != NodeKind::Part) { currentNode_ = n->id; break; }
        if (currentNode_.empty() && !all.empty()) currentNode_ = all[0]->id;
        if (currentNode_.empty()) currentNode_ = lib_->createNode(bookId, {}, NodeKind::Chapter);
    }
    selectNode(currentNode_);
}

void StudioApp::selectNode(const Id& id, bool focusEditor) {
    const ManuscriptNode* n = lib_ ? lib_->node(id) : nullptr;
    if (!n) return;
    commitFields();
    if (id != currentNode_ && editor_.ready()) editor_.send(R"({"type":"flush"})");
    loadFocus_ = focusEditor;
    if (id != currentNode_) { pic_ = {}; crop_ = {}; }
    currentNode_ = id;
    writingBook_ = n->bookId;
    outlineDrawer_ = false;   // a chapter picked from the drawer: back to the page (0.99)
    setFocus({Focus::Node, id, {}});
    sendLoad();
    invalidate();
}

void StudioApp::stepNode(int delta, bool chaptersOnly, bool focusEditor) {
    if (!lib_ || writingBook_.empty()) return;
    const auto all = lib_->manuscriptOf(writingBook_);
    long i = -1;
    for (size_t k = 0; k < all.size(); ++k) if (all[k]->id == currentNode_) i = (long)k;
    if (i < 0) return;
    for (long j = i + delta; j >= 0 && j < (long)all.size(); j += delta) {
        // Chapters only: parts are skipped unless they have text of their own.
        if (chaptersOnly && all[j]->kind == NodeKind::Part && all[j]->wordCount == 0) continue;
        selectNode(all[j]->id, focusEditor);
        return;
    }
    (void)delta;   // nothing further that way: the outline shows it (0.64)
    if (focusEditor && editor_.ready()) editor_.send(R"({"type":"focus"})");
}

// A new scene is a *** divider in the chapter's own text, not a separate page.
void StudioApp::addSceneBreak() {
    if (!lib_ || writingBook_.empty()) return;
    const ManuscriptNode* n = currentNode_.empty() ? nullptr : lib_->node(currentNode_);
    if (!n || n->kind == NodeKind::Part) {
        flash(L"Choose a chapter first: a new scene starts with a *** divider in the chapter's text.", 6);
        return;
    }
    if (!editor_.ready() || !editorNote_.empty()) {
        flash(L"The editor isn't available, so a scene divider can't be added.", 6);
        return;
    }
    commitFields();
    editor_.focus();
    editor_.send(R"({"type":"command","name":"newScene"})");
    editor_.send(R"({"type":"focus"})");
}

void StudioApp::addNode(NodeKind kind) {
    if (!lib_ || writingBook_.empty()) return;
    if (kind == NodeKind::Scene) { addSceneBreak(); return; }
    commitFields();
    const ManuscriptNode* cur = currentNode_.empty() ? nullptr : lib_->node(currentNode_);
    Id parent, after;
    if (kind == NodeKind::Part) {
        // After the part we're in (or at the end).
        const ManuscriptNode* p = cur;
        while (p && p->kind != NodeKind::Part) p = p->parentId.empty() ? nullptr : lib_->node(p->parentId);
        after = p ? p->id : Id{};
    } else if (kind == NodeKind::Chapter) {
        // After the current chapter, in the same part.
        const ManuscriptNode* c = cur;
        while (c && c->kind == NodeKind::Scene && !c->parentId.empty()) c = lib_->node(c->parentId);
        if (c && c->kind == NodeKind::Part) { parent = c->id; }
        else if (c && studio::submission::isSubmissionDocument(*c)) {}   // from the query letter or synopsis: at the book's end (0.119)
        else if (c) { parent = c->parentId; after = c->id; }
    } else {
        // A scene: inside the current chapter (after the current scene).
        const ManuscriptNode* c = cur;
        if (c && c->kind == NodeKind::Scene) { parent = c->parentId; after = c->id; }
        else if (c && c->kind == NodeKind::Chapter) { parent = c->id; }
        else if (c && c->kind == NodeKind::Part) { parent = c->id; }
    }
    const char* title = kind == NodeKind::Part ? "New part" : kind == NodeKind::Scene ? "New scene" : "New chapter";
    const Id id = lib_->createNode(writingBook_, parent, kind, title, after);
    if (id.empty()) { flash(w(lib_->lastError()), 6); return; }
    // Ready to be named: the title is selected, so typing replaces it and Enter goes to the text.
    selectNode(id, false);
    renameFocused();
}

void StudioApp::moveNodeBy(const Id& id, int delta) {
    const ManuscriptNode* n = lib_->node(id);
    if (!n) return;
    auto sibs = lib_->childrenOf(n->bookId, n->parentId);
    int idx = 0;
    for (int i = 0; i < (int)sibs.size(); ++i) if (sibs[i]->id == id) idx = i;
    const int to = idx + delta;
    if (to < 0 || to >= (int)sibs.size()) return;
    lib_->moveNode(id, n->parentId, to);
}

void StudioApp::nodeContextMenu(const Id& id) {
    const ManuscriptNode* n = lib_->node(id);
    if (!n) return;
    if (n->deleted) {
        HMENU m = CreatePopupMenu();
        AppendMenuW(m, MF_STRING, WRestore, L"&Restore");
        POINT pt;
        GetCursorPos(&pt);
        const int cmd = (int)cjui::trackMenu(m, pt, hwnd());
        DestroyMenu(m);
        if (cmd == WRestore && lib_->restore(id)) selectNode(id);
        invalidate();
        return;
    }
    selectNode(id);
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, WRename, L"&Rename\tF2");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    if (n->kind == NodeKind::Part) AppendMenuW(m, MF_STRING, WNewSceneInside, L"New &chapter in this part");
    else AppendMenuW(m, MF_STRING, WNewScene, L"New &scene (a *** divider at the end)\tCtrl+Enter in the text");
    AppendMenuW(m, MF_STRING, WNewChapterAfter, L"New chapter &after this");
    AppendMenuW(m, MF_STRING, WNewPart, L"New &part");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    HMENU kinds = CreatePopupMenu();
    const ManuscriptNode* p = n->parentId.empty() ? nullptr : lib_->node(n->parentId);
    for (int k = 0; k < 3; ++k) {
        const NodeKind nk = (NodeKind)k;
        bool ok = Library::canContain(p ? std::optional<NodeKind>(p->kind) : std::nullopt, nk);
        for (auto* c : lib_->childrenOf(n->bookId, n->id)) ok = ok && Library::canContain(nk, c->kind);
        AppendMenuW(kinds, MF_STRING | (n->kind == nk && (nk != NodeKind::Chapter || n->matter == 0) ? MF_CHECKED : 0) | (ok ? 0 : MF_GRAYED),
                    WKindBase + k, w(label(nk)).c_str());
    }
    {
        bool ok = Library::canContain(p ? std::optional<NodeKind>(p->kind) : std::nullopt, NodeKind::Chapter);
        for (auto* c : lib_->childrenOf(n->bookId, n->id)) ok = ok && Library::canContain(NodeKind::Chapter, c->kind);
        AppendMenuW(kinds, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(kinds, MF_STRING | (n->kind == NodeKind::Chapter && n->matter == 1 ? MF_CHECKED : 0) | (ok ? 0 : MF_GRAYED), WKindBase + 3, L"Front matter");
        AppendMenuW(kinds, MF_STRING | (n->kind == NodeKind::Chapter && n->matter == 2 ? MF_CHECKED : 0) | (ok ? 0 : MF_GRAYED), WKindBase + 4, L"Back matter");
    }
    AppendMenuW(m, MF_POPUP, (UINT_PTR)kinds, L"Make it a...");
    HMENU into = CreatePopupMenu();
    std::vector<Id> targets;
    targets.push_back({});
    AppendMenuW(into, MF_STRING | (Library::canContain(std::nullopt, n->kind) ? 0 : MF_GRAYED) | (n->parentId.empty() ? MF_CHECKED : 0),
                WIntoBase, L"The book (top level)");
    for (auto* x : lib_->manuscriptOf(n->bookId)) {
        if (x->id == id || x->kind == NodeKind::Scene || !Library::canContain(x->kind, n->kind)) continue;
        bool inside = false;  // not into its own descendants
        for (const ManuscriptNode* a = x; a; a = a->parentId.empty() ? nullptr : lib_->node(a->parentId)) if (a->id == id) inside = true;
        if (inside || targets.size() > 250) continue;
        AppendMenuW(into, MF_STRING | (n->parentId == x->id ? MF_CHECKED : 0), WIntoBase + (UINT)targets.size(),
                    ((x->kind == NodeKind::Part ? L"" : L"    ") + nodeLabel(*x)).c_str());
        targets.push_back(x->id);
    }
    AppendMenuW(m, MF_POPUP, (UINT_PTR)into, L"Move &into");
    AppendMenuW(m, MF_STRING, WMoveUp, L"Move &up\tAlt+Up");
    AppendMenuW(m, MF_STRING, WMoveDown, L"Move &down\tAlt+Down");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, WTrash, L"Move to &Trash\tDel");
    POINT pt;
    GetCursorPos(&pt);
    const int cmd = (int)cjui::trackMenu(m, pt, hwnd());
    DestroyMenu(m);
    if (cmd >= WIntoBase && cmd < WIntoBase + (int)targets.size()) {
        if (!lib_->moveNode(id, targets[cmd - WIntoBase], -1)) flash(w(lib_->lastError()), 6);
    } else if (cmd >= WKindBase && cmd < WKindBase + 5) {
        ManuscriptNode x = *lib_->node(id);
        const int k = cmd - WKindBase;
        x.kind = k >= 3 ? NodeKind::Chapter : (NodeKind)k;
        x.matter = k == 3 ? 1 : k == 4 ? 2 : 0;
        if (!lib_->updateNode(x)) flash(w(lib_->lastError()), 6);
        loadedFocus_ = {Focus::None, "-", ""};
    } else if (cmd) {
        writingCommand(cmd);
    }
    invalidate();
}

void StudioApp::writingCommand(int id) {
    if (!lib_) return;
    if (ws_ != Workspace::Writing || !lib_->book(writingBook_)) {
        flash(L"Open a book in Writing first (Ctrl+W, or double-click a book).", 5);
        return;
    }
    const ManuscriptNode* n = currentNode_.empty() ? nullptr : lib_->node(currentNode_);
    switch (id) {
        case WNewChapterAfter: addNode(NodeKind::Chapter); break;
        case WNewSceneInside:
            if (n && n->kind == NodeKind::Part) {
                const Id nid = lib_->createNode(n->bookId, n->id, NodeKind::Chapter, "New chapter");
                if (!nid.empty()) { selectNode(nid, false); renameFocused(); }
            } else addSceneBreak();
            break;
        case WNewPart: addNode(NodeKind::Part); break;
        case WNewChapter: addNode(NodeKind::Chapter); break;
        case WNewScene: addNode(NodeKind::Scene); break;
        case WPrev: stepNode(-1, true, true); break;
        case WNext: stepNode(1, true, true); break;
        case WLibrary:
            commitFields();
            ws_ = Workspace::Library;
            goTo(View::Book, writingBook_);
            break;
        case WRename:
            if (fields_[FName]) { SetFocus(fields_[FName]); SendMessageW(fields_[FName], EM_SETSEL, 0, -1); }
            break;
        case WMoveUp: if (n) moveNodeBy(n->id, -1); break;
        case WMoveDown: if (n) moveNodeBy(n->id, 1); break;
        case WTrash:
            if (n) {
                // At once, with Undo in the note (0.64): it's in the Trash, nothing is lost.
                const std::wstring what = nodeLabel(*n);
                if (editor_.ready()) editor_.send(R"({"type":"flush"})");
                const Id bookId = n->bookId, trashed = n->id;
                // Select a neighbour first.
                auto all = lib_->manuscriptOf(bookId);
                Id next;
                for (size_t i = 0; i < all.size(); ++i)
                    if (all[i]->id == trashed) { next = i > 0 ? all[i - 1]->id : (i + 1 < all.size() ? all[i + 1]->id : Id{}); }
                lib_->trashNode(trashed);
                // Not one of its own children.
                for (const ManuscriptNode* a = next.empty() ? nullptr : lib_->node(next); a; a = a->parentId.empty() ? nullptr : lib_->node(a->parentId))
                    if (a->id == trashed) next.clear();
                if (next.empty()) {
                    auto rest = lib_->manuscriptOf(bookId);
                    next = rest.empty() ? lib_->createNode(bookId, {}, NodeKind::Chapter) : rest[0]->id;
                }
                currentNode_.clear();
                selectNode(next);
                flashUndo(L"Moved “" + what + L"” to the Trash.", [this, trashed] {
                    if (lib_ && lib_->restore(trashed)) selectNode(trashed);
                });
            }
            break;
    }
    invalidate();
}

// ------------------------------------------------------------------- binder

void StudioApp::drawBinder(const Rect& r) {
    gfx_.fill(r, pal_.sunken);
    gfx_.line(r.right() - 0.5f, r.y, r.right() - 0.5f, r.bottom(), pal_.rule);
    const Book* b = lib_ ? lib_->book(writingBook_) : nullptr;
    if (!b) return;
    gfx_.pushClip(r);
    setHitClip(r);
    // Same grid as the Library sidebar: rows from x, text from x + 12.
    const float x = r.x + 10, wd = r.w - 20, tx0 = x + 12;
    float y = r.y + 14 - binderScroll_;

    // (Back to the Library is on the rail now: the book's page.)
    gfx_.text(L"MANUSCRIPT", {tx0, y, wd - 24, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
    {   // The scenes under each chapter, shown or not (0.108; shown by default).
        const std::wstring t = settings_.outlineScenes ? L"Hide scenes" : L"Show scenes";
        const float tw = gfx_.measureWidth(t, Font::Small);
        linkText("side:scenes", x + wd - tw - 6, y - 2, t, [this] { settings_.outlineScenes = !settings_.outlineScenes; saveSettings(); invalidate(); });
    }
    y += 20;
    y += gfx_.text(w(b->title), {tx0, y, wd - 24, 90}, Font::SerifTitle, pal_.ink) + 2;
    gfx_.text(wordsLabel(lib_->bookWordCount(b->id)), {tx0, y, wd - 24, 18}, Font::Small, pal_.inkMuted, {Align::Left, false});
    y += 30;
    {   // Three buttons across the side, each as wide as its words need, sharing the room so they always fit.
        const float room = wd - 12 - 12;
        const float m[3] = {gfx_.measureWidth(L"Chapter", Font::Body), gfx_.measureWidth(L"Scene", Font::Body), gfx_.measureWidth(L"Part", Font::Body)};
        const float extra = std::max(0.0f, (room - m[0] - m[1] - m[2]) / 3);
        float bx = tx0 - 2;
        const wchar_t* labels[3] = {L"+ Chapter", L"+ Scene", L"+ Part"};
        const char* ids[3] = {"side:add:chapter", "side:add:scene", "side:add:part"};
        const NodeKind kinds[3] = {NodeKind::Chapter, NodeKind::Scene, NodeKind::Part};
        for (int i = 0; i < 3; ++i) {
            const NodeKind k = kinds[i];
            button(ids[i], {bx, y, m[i] + extra, 30}, labels[i], [this, k] { addNode(k); });
            bx += m[i] + extra + 6;
        }
        tooltip("side:add:chapter", L"A new chapter after this one");
        tooltip("side:add:scene", L"A new scene in this chapter");
        tooltip("side:add:part", L"A new part");
    }
    y += 44;

    // Depth of each node, for indentation.
    std::function<int(const ManuscriptNode*)> depth = [&](const ManuscriptNode* n) {
        int d = 0;
        for (const ManuscriptNode* p = n->parentId.empty() ? nullptr : lib_->node(n->parentId); p;
             p = p->parentId.empty() ? nullptr : lib_->node(p->parentId)) ++d;
        return d;
    };
    const auto all = lib_->manuscriptOf(b->id);
    std::vector<Id> order;
    for (auto* n : all) order.push_back(n->id);
    bool first = true;
    // Each chapter's scenes under it (0.108): from the scene breaks in its text, with each scene's date where it differs.
    const std::size_t datesKey = std::hash<std::string>{}(lib_->setting("timeline:" + b->id) + "\x1F" + lib_->setting("dates:" + b->id) + "\x1F" +
                                                          lib_->setting("calendar:" + b->id));
    auto scenesFor = [&](const ManuscriptNode& n) -> const std::vector<studio::dates::Scene>& {
        SceneRows& r = sceneCache_[n.id];
        if (r.modified != (std::int64_t)n.modified || r.key != datesKey || !r.filled) {
            r.filled = true;
            r.modified = (std::int64_t)n.modified;
            r.key = datesKey;
            r.scenes = studio::dates::scenesOf(*lib_, n);
        }
        return r.scenes;
    };
    for (const ManuscriptNode* n : all) {
        const int d = depth(n);
        if (n->kind == NodeKind::Part && !first) y += 8;  // a little air above each part
        first = false;
        const float rh = 30.0f;
        const Rect rr{x, y, wd, rh};
        const std::string id = "node:" + n->id;
        addHit(id, rr, [this, nid = n->id] { selectNode(nid); });
        Drop drop{Drop::NodeRow, rr, n->id, n->parentId};
        drop.list = order;
        addDrop(drop);
        const bool sel = n->id == currentNode_;
        const float hv = hoverAmount(id);
        sideRowFrame("binder#sel", rr, sel, hv, binderScroll_);
        // Status dot: outline grey, draft amber, revised blue, final green.
        static const char* dots[] = {"#9A958A", "#C9922E", "#4E7DB3", "#3E8E5E"};
        const float tx = tx0 + d * 16;
        // The status as a little ring that fills as the writing gets further (0.88): an outline is an empty ring, a draft
        // a third, revised two thirds, final a full disc, so it reads without its colour too.
        {
            const cjui::Color sc = hexColor(dots[(int)n->status]);
            const float cx = tx + 3.5f, cy = rr.y + rh / 2, rad = 4.5f;
            gfx_.circle(cx, cy, rad, sc.withAlpha(0.45f), false, 1.4f);
            const int st = (int)n->status;
            if (st == 3) gfx_.circle(cx, cy, rad + 0.7f, sc, true);
            else if (st > 0) gfx_.arc(cx, cy, rad, -1.5708f, -1.5708f + 6.2832f * st / 3.0f, sc, 2.2f);
        }
        const std::int64_t words = n->kind == NodeKind::Scene ? n->wordCount : nodeTotalWords(n->id);
        const std::wstring count = words ? thousands(words) : L"";
        const float cw = count.empty() ? 0 : gfx_.measureWidth(count, Font::Small) + 8;
        std::wstring title = nodeLabel(*n);
        Font f = sel ? Font::BodyStrong : Font::Body;
        if (n->kind == NodeKind::Part) { CharUpperBuffW(title.data(), (DWORD)title.size()); f = Font::SmallStrong; }
        if (n->kind == NodeKind::Scene) f = sel ? Font::SmallStrong : Font::Small;
        gfx_.text(title, {tx + 14, rr.y, rr.right() - tx - 14 - cw - 8, rh}, f, sel ? pal_.ink : pal_.inkMuted.mix(pal_.ink, 0.35f),
                  {Align::Left, false, true, true});
        if (!count.empty())
            gfx_.text(count, {rr.right() - cw - 4, rr.y, cw, rh}, Font::Small, pal_.inkFaint, {Align::Right, false, false, true});
        // Towards its word target (0.49.1): a hairline under the row, gold once reached.
        if (n->targetWords > 0 && n->kind != NodeKind::Part) {
            const float f = std::clamp((float)words / (float)n->targetWords, 0.0f, 1.0f);
            const float bx = tx + 14, bw = rr.right() - 6 - bx, by = rr.bottom() - 3;
            gfx_.fill({bx, by, bw, 2}, pal_.rule.withAlpha(0.7f));
            gfx_.fill({bx, by, bw * f, 2}, f >= 1 ? hexColor("#C9A227") : pal_.ribbon);
        }
        {
            std::wstring st = widen(label(n->status));
            if (!st.empty()) st[0] = (wchar_t)towupper(st[0]);
            std::wstring pages;   // (0.185)
            if (n->kind == NodeKind::Chapter && n->targetPages > 0) {
                const int pg = chapterPages(n->bookId, n->id);
                pages = L"  \u00B7  " + (pg < 0 ? std::wstring(L"\u2026") : std::to_wstring(pg)) + L" of " + std::to_wstring(n->targetPages) + L" pages";
            }
            tooltip(id, st + L"  \u00B7  " + thousands(words) + (n->targetWords > 0 && n->kind != NodeKind::Part ? L" of " + thousands(n->targetWords) : L"") + L" words" + pages);
        }
        if (focused(id)) focusRing(rr);
        y += rh + 2;
        if (settings_.outlineScenes && n->kind == NodeKind::Chapter) {
            const auto& scenes = scenesFor(*n);
            for (const auto& sc : scenes) {
                const float sh = 24.0f;
                const Rect sr{x, y, wd, sh};
                const std::string sid = "scene:" + n->id + ":" + std::to_string(sc.number);
                addHit(sid, sr, [this, nid = n->id, k = sc.number] {
                    if (nid != currentNode_) { selectNode(nid); pendingScene_ = k; }
                    else if (editor_.ready()) editor_.send(json{{"type", "goToScene"}, {"scene", k}}.dump());
                });
                const float shv = hoverAmount(sid);
                if (shv > 0.01f) gfx_.fillRounded(sr, 6, pal_.surface.withAlpha(0.6f * shv));
                const float sx = tx + 14 + 12;
                std::wstring when = sc.number > 1 && sc.differs && sc.line ? w(sc.line->date) : L"";
                const float ww = when.empty() ? 0 : std::min(gfx_.measureWidth(when, Font::Small) + 6, (sr.right() - sx) * 0.62f);
                gfx_.text(sc.name.empty() ? L"Scene " + std::to_wstring(sc.number) : std::to_wstring(sc.number) + L"  " + w(sc.name),
                          {sx, sr.y, sr.right() - sx - ww - 8, sh}, Font::Small,
                          pal_.inkMuted.mix(pal_.ink, 0.2f * shv), {Align::Left, false, true, true});
                if (!when.empty())
                    gfx_.text(when, {sr.right() - ww - 4, sr.y, ww, sh}, Font::Small, pal_.inkFaint, {Align::Right, false, true, true});
                tooltip(sid, L"Go to scene " + std::to_wstring(sc.number) + (sc.line ? L"  \u00B7  " + w(sc.line->date) : L"") +
                                 L"  \u00B7  right-click to name it");
                if (focused(sid)) focusRing(sr);
                y += sh;
            }
            if (!scenes.empty()) y += 2;
        }
    }
    if (all.empty()) {
        y += gfx_.text(L"No chapters yet.", {tx0, y, wd - 24, 40}, Font::Small,
                       pal_.inkMuted) + 8;
    }
    // The query letter and synopsis (0.119): kept with the book, not part of it.
    if (const auto docs = studio::submission::documentsOf(*lib_, b->id); !docs.empty()) {
        y += 18;
        gfx_.text(L"SUBMISSION", {tx0, y, wd - 24, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
        linkText("side:subpage", x + wd - gfx_.measureWidth(L"Save or send", Font::Small) - 6, y - 2, L"Save or send",
                 [this, bid = b->id] { openSubmission(bid); });
        y += 22;
        for (const ManuscriptNode* n : docs) {
            const Rect rr{x, y, wd, 30};
            const std::string id = "node:" + n->id;
            addHit(id, rr, [this, nid = n->id] { selectNode(nid); });
            const bool sel = n->id == currentNode_;
            sideRowFrame("binder#sel", rr, sel, hoverAmount(id), binderScroll_);
            gfx_.text(nodeLabel(*n), {tx0 + 14, rr.y, rr.w - 90, rr.h}, sel ? Font::BodyStrong : Font::Body,
                      sel ? pal_.ink : pal_.inkMuted.mix(pal_.ink, 0.35f), {Align::Left, false, true, true});
            if (n->wordCount)
                gfx_.text(thousands(n->wordCount), {rr.right() - 70, rr.y, 66, rr.h}, Font::Small, pal_.inkFaint, {Align::Right, false, false, true});
            tooltip(id, L"Not part of the book: never printed, exported or counted with it");
            if (focused(id)) focusRing(rr);
            y += 32;
        }
    }
    // Trash.
    const auto trashed = lib_->trashedNodesOf(b->id);
    if (!trashed.empty()) {
        y += 16;
        const std::wstring t = (showNodeTrash_ ? L"Hide the Trash (" : L"Trash (") + std::to_wstring(trashed.size()) + L")";
        linkText("side:nodetrash", tx0, y, t, [this] { showNodeTrash_ = !showNodeTrash_; invalidate(); });
        y += 26;
        if (showNodeTrash_) {
            for (auto* n : trashed) {
                const Rect rr{x, y, wd, 30};
                const std::string id = "node:" + n->id;
                addHit(id, rr, [this, nid = n->id] {
                    if (lib_->restore(nid)) selectNode(nid);
                });
                const float hv = hoverAmount(id);
                if (hv > 0.01f) gfx_.fillRounded(rr, 8, pal_.surface.withAlpha(0.6f * hv));
                gfx_.text(nodeLabel(*n), {tx0 + 14, rr.y, rr.w - 120, rr.h}, Font::Small, pal_.inkFaint, {Align::Left, false, true, true});
                gfx_.text(L"Restore", {rr.right() - 70, rr.y, 66, rr.h}, Font::Small, pal_.ribbon.withAlpha(hv),
                          {Align::Right, false, false, true});
                y += 32;
            }
            y += gfx_.text(L"Click one to restore it. Edit > Empty Trash removes them for good.", {tx0, y + 4, wd - 24, 60},
                           Font::Small, pal_.inkFaint) + 10;
        }
    }
    binderContent_ = y + binderScroll_ - r.y + 20;
    clearHitClip();
    gfx_.popClip();
}

// ------------------------------------------------------------ details panel

void StudioApp::drawNodePanel(const Rect& r, const Rect& c, float& y) {
    (void)r;
    const ManuscriptNode* n = lib_->node(focus_.id);
    if (!n) return;
    if (breakFocused()) { drawBreakPanel(c, y, *n); return; }   // a scene in the text (0.108)
    std::wstring kicker = w(label(n->kind));
    // A scene page: "Scene 2 of The Harbour" (0.108).
    if (n->kind == NodeKind::Scene)
        if (const ManuscriptNode* p = lib_->node(n->parentId); p && sceneNumberOf(*n) > 0)
            kicker = L"Scene " + std::to_wstring(sceneNumberOf(*n)) + L" of " + nodeLabel(*p);
    CharUpperBuffW(kicker.data(), (DWORD)kicker.size());
    panelHeading(c, y, kicker, true);
    y = panelField(c, y, L"Title", FName);
    panelChoice("panel:nodestatus", c, y, L"Status", w(label(n->status)), [this] {
        HMENU m = CreatePopupMenu();
        const ManuscriptNode* x = lib_->node(focus_.id);
        for (int k = 0; k < 4; ++k)
            AppendMenuW(m, MF_STRING | (x && x->status == (NodeStatus)k ? MF_CHECKED : 0), WStatusBase + k, w(label((NodeStatus)k)).c_str());
        POINT pt;
        GetCursorPos(&pt);
        const int cmd = (int)cjui::trackMenu(m, pt, hwnd());
        DestroyMenu(m);
        if (cmd >= WStatusBase && cmd < WStatusBase + 4 && lib_->node(focus_.id)) {
            commitFields();
            ManuscriptNode u = *lib_->node(focus_.id);
            u.status = (NodeStatus)(cmd - WStatusBase);
            lib_->updateNode(u);
        }
    });
    const std::wstring kindName = n->kind == NodeKind::Chapter && n->matter == 1 ? L"Front matter"
                                : n->kind == NodeKind::Chapter && n->matter == 2 ? L"Back matter" : w(label(n->kind));
    panelChoice("panel:nodekind", c, y, L"Kind", kindName, [this] {
        const ManuscriptNode* x = lib_->node(focus_.id);
        if (!x) return;
        HMENU m = CreatePopupMenu();
        const ManuscriptNode* p = x->parentId.empty() ? nullptr : lib_->node(x->parentId);
        for (int k = 0; k < 3; ++k) {
            bool ok = Library::canContain(p ? std::optional<NodeKind>(p->kind) : std::nullopt, (NodeKind)k);
            for (auto* ch : lib_->childrenOf(x->bookId, x->id)) ok = ok && Library::canContain((NodeKind)k, ch->kind);
            const bool on = x->kind == (NodeKind)k && (k != (int)NodeKind::Chapter || x->matter == 0);
            AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : 0) | (ok ? 0 : MF_GRAYED), WKindBase + k, w(label((NodeKind)k)).c_str());
        }
        // Chapter-level pages that aren't the story: a foreword, a pronunciation guide, notes. Never numbered.
        {
            bool ok = Library::canContain(p ? std::optional<NodeKind>(p->kind) : std::nullopt, NodeKind::Chapter);
            for (auto* ch : lib_->childrenOf(x->bookId, x->id)) ok = ok && Library::canContain(NodeKind::Chapter, ch->kind);
            AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(m, MF_STRING | (x->kind == NodeKind::Chapter && x->matter == 1 ? MF_CHECKED : 0) | (ok ? 0 : MF_GRAYED), WKindBase + 3, L"Front matter");
            AppendMenuW(m, MF_STRING | (x->kind == NodeKind::Chapter && x->matter == 2 ? MF_CHECKED : 0) | (ok ? 0 : MF_GRAYED), WKindBase + 4, L"Back matter");
        }
        POINT pt;
        GetCursorPos(&pt);
        const int cmd = (int)cjui::trackMenu(m, pt, hwnd());
        DestroyMenu(m);
        if (cmd >= WKindBase && cmd < WKindBase + 5) {
            commitFields();
            ManuscriptNode u = *lib_->node(focus_.id);
            const int k = cmd - WKindBase;
            u.kind = k >= 3 ? NodeKind::Chapter : (NodeKind)k;
            u.matter = k == 3 ? 1 : k == 4 ? 2 : 0;
            if (!lib_->updateNode(u)) flash(w(lib_->lastError()), 6);
            else if (u.id == currentNode_) sendLoad();  // the placeholder text changes with the kind
        }
    });
    y = panelField(c, y, L"Synopsis", FSynopsis, 150);
    // When it happens (0.92): the date shown over the text opens these.
    if (n->kind != NodeKind::Part) {
        panelHeading(c, y, L"WHEN IN THE STORY", false);
        const bool inCal = timelineInCalendar(n->bookId);
        y = panelField(c, y, inCal ? L"Date (blank: not on the timeline)" : L"Story day (blank: not on the timeline)", FStoryDay);
        if (inCal) y = panelField(c, y, L"Time of day (14:30, dawn, evening)", FTimeOfDay);
        y = panelField(c, y, L"When, in words", FWhen);
    }
    if (n->id == currentNode_) drawNewNames(c, y);

    // Counts.
    panelHeading(c, y, L"WORDS", false);
    auto row = [&](const std::wstring& k, std::int64_t v) {
        gfx_.text(k, {c.x, y, c.w * 0.6f, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
        gfx_.text(thousands(v), {c.x + c.w * 0.6f, y, c.w * 0.4f, 20}, Font::Small, pal_.ink, {Align::Right, false});
        y += 22;
    };
    const std::int64_t own = n->id == currentNode_ && liveWords_ >= 0 ? liveWords_ : n->wordCount;
    row(std::wstring(L"This ") + (n->kind == NodeKind::Scene ? L"scene" : n->kind == NodeKind::Part ? L"part's opening" : L"chapter's text"), own);
    if (n->kind != NodeKind::Scene && !lib_->childrenOf(n->bookId, n->id).empty()) row(L"Including everything inside", nodeTotalWords(n->id) - n->wordCount + own);
    if (n->kind == NodeKind::Scene && !n->parentId.empty()) row(L"Whole chapter", nodeTotalWords(n->parentId));
    row(L"Whole book", lib_->bookWordCount(n->bookId));
    if (selectionWords_ > 0 && n->id == currentNode_) row(L"Selected", selectionWords_);

    drawNodeComments(c, y, *n);

    // Earlier versions.
    panelHeading(c, y, L"EARLIER VERSIONS", false);
    const auto versions = lib_->nodeVersions(n->id);
    if (versions.empty()) {
        y += gfx_.text(L"None yet. A copy is kept every ten minutes while you write.",
                       {c.x, y, c.w, 80}, Font::Small, pal_.inkFaint) + 8;
    }
    int shown = 0;
    for (auto& v : versions) {
        if (++shown > 12) break;
        const std::wstring when = cjui::formatDay((cj::UtcSeconds)v.saved) + L", " + cjui::formatTime((cj::UtcSeconds)v.saved);
        gfx_.text(when, {c.x, y, c.w - 70, 18}, Font::Small, pal_.ink, {Align::Left, false, true});
        gfx_.text(wordsLabel(v.wordCount) + (v.reason == "before restore" ? L" · before a restore" : L""),
                  {c.x, y + 17, c.w - 70, 18}, Font::Small, pal_.inkFaint, {Align::Left, false, true});
        const float lw = gfx_.measureWidth(L"Restore", Font::Small);
        linkText("panel:ver:" + std::to_string(v.id), c.right() - lw, y + 8, L"Restore", [this, vid = v.id, when] {
            if (cjui::messageBox(hwnd(), (L"Replace the current text with the version from " + when +
                                     L"?\n\nThe current text is kept as a version too, so you can switch back.").c_str(),
                            L"Restore an earlier version", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
                return;
            if (editor_.ready()) editor_.send(R"({"type":"flush"})");
            if (lib_->restoreNodeVersion(focus_.id, vid)) { sendLoad(); flash(L"Restored the version from " + when + L".", 4); }
            else flash(w(lib_->lastError()), 8);
        });
        gfx_.line(c.x, y + 40.5f, c.right(), y + 40.5f, pal_.rule.withAlpha(0.6f));
        y += 46;
    }
}

// -------------------------------------------------------------- your place

void StudioApp::rememberPlace() {
    const bool writing = ws_ == Workspace::Writing && lib_ && lib_->book(writingBook_);
    settings_.lastInWriting = writing;
    const Id book = writing ? writingBook_ : ws_ == Workspace::Planning ? pl_.book : ws_ == Workspace::Review ? rv_.book
                  : ws_ == Workspace::Typesetting ? ts_.book : ws_ == Workspace::Preview ? pv_.book : ws_ == Workspace::Publishing ? pb_.book
                  : ws_ == Workspace::Worldbuilding ? wb_.book : view_ == View::Book ? viewId_ : focus_.kind == Focus::Book ? focus_.id : Id{};
    if (!book.empty()) settings_.lastBook = book;   // the last book worked on stays, even from a world's page (0.129)
    settings_.lastNode = writing ? currentNode_ : Id{};
    settings_.lastPlace = placeNow().dump();
}

// Exactly where you are (0.129): the workspace and what's open in it, to go back to on the next start.
nlohmann::json StudioApp::placeNow() const {
    using json = nlohmann::json;
    json p = {{"ws", (int)ws_}};
    switch (ws_) {
        case Workspace::Writing: p["book"] = writingBook_; p["node"] = currentNode_; break;
        case Workspace::Planning: p["book"] = pl_.book; p["view"] = pl_.view; p["node"] = pl_.node; p["page"] = pl_.page; break;
        case Workspace::Review: p["book"] = rv_.book; p["section"] = rv_.section; break;
        case Workspace::Typesetting: p["book"] = ts_.book; break;
        case Workspace::Preview: p["book"] = pv_.book; break;
        case Workspace::Publishing: p["book"] = pb_.book; p["submission"] = pb_.submission; break;
        case Workspace::Worldbuilding: {
            p["world"] = wb_.world; p["book"] = wb_.book; p["kind"] = wb_.kind; p["entry"] = wb_.entry;
            const char* page = wb_.checks ? "checks" : wb_.glossary ? "glossary" : wb_.languages ? "languages" : wb_.calendarPage ? "calendar"
                             : wb_.relationsPage ? "relations" : wb_.fontsPage ? "fonts" : wb_.share ? "share" : wb_.namesPage ? "names"
                             : !wb_.familyRoot.empty() ? "family" : !wb_.mapView.empty() ? "map" : "";
            p["page"] = page;
            p["familyRoot"] = wb_.familyRoot;
            p["map"] = wb_.mapView;
            break;
        }
        default:
            p["ws"] = (int)Workspace::Library;
            p["view"] = (int)view_;
            p["id"] = viewId_;
            p["tab"] = bookTab_;
            break;
    }
    return p;
}

// On start: back to exactly where you were (0.129), else the chapter you were writing, else the book's page.
void StudioApp::restorePlace() {
    if (!lib_) return;
    using json = nlohmann::json;
    const json p = json::parse(settings_.lastPlace, nullptr, false);
    auto liveBook = [&](const std::string& id) { const Book* b = lib_->book(id); return b && !b->deleted; };
    auto str = [&](const char* k) { return p.is_object() ? p.value(k, std::string()) : std::string(); };
    if (p.is_object() && p.contains("ws")) {
        const auto ws = (Workspace)p.value("ws", 0);
        const std::string book = str("book");
        switch (ws) {
            case Workspace::Writing:
                if (liveBook(book)) {
                    const ManuscriptNode* n = lib_->node(str("node"));
                    writingBook_ = book;
                    currentNode_ = n && !n->deleted && n->bookId == book ? n->id : Id{};
                    openWriting(book);
                    return;
                }
                break;
            case Workspace::Planning:
                if (liveBook(book)) {
                    openPlanning(book);
                    pl_.view = std::clamp(p.value("view", 0), 0, 3);
                    if (const ManuscriptNode* n = lib_->node(str("node")); n && !n->deleted && n->bookId == book) pl_.node = n->id;
                    if (const ManuscriptNode* n = lib_->node(str("page")); n && !n->deleted && n->bookId == book) openPlanPage(n->id);
                    invalidate();
                    return;
                }
                break;
            case Workspace::Review: if (liveBook(book)) { openReview(book, std::clamp(p.value("section", 0), 0, 11)); return; } break;
            case Workspace::Typesetting: if (liveBook(book)) { openTypesetting(book); return; } break;
            case Workspace::Preview: if (liveBook(book)) { openPreview(book); return; } break;
            case Workspace::Publishing:
                if (liveBook(book)) {
                    if (p.value("submission", false)) openSubmission(book); else openPublishing(book);
                    return;
                }
                break;
            case Workspace::Worldbuilding: {
                const std::string world = str("world");
                if (world.empty() ? !liveBook(book) : !lib_->world(world)) break;
                openWorldbuilding(world, world.empty() ? book : Id{});
                wb_.book = liveBook(book) ? book : wb_.book;
                const std::string page = str("page"), entry = str("entry");
                if (const Entry* e = lib_->entry(entry); e && !e->deleted) openEntry(e->id);
                else {
                    openEntry({});
                    wb_.kind = str("kind");
                    if (page == "checks") wb_.checks = true;
                    else if (page == "glossary") wb_.glossary = true;
                    else if (page == "languages") openLanguages();
                    else if (page == "calendar") openCalendar();
                    else if (page == "relations") openRelations("");
                    else if (page == "fonts") openFonts("");
                    else if (page == "share") shareBible();
                    else if (page == "names") openNames();
                    else if (page == "family" && lib_->entry(str("familyRoot"))) openFamilyTree(str("familyRoot"), false);
                    else if (page == "map" && lib_->entry(str("map"))) openMap(str("map"));
                }
                invalidate();
                return;
            }
            default: {
                const auto v = (View)p.value("view", 0);
                const std::string id = str("id");
                if (v == View::Book && liveBook(id)) { goTo(View::Book, id); bookTab_ = std::clamp(p.value("tab", 0), 0, 4); return; }
                if (v == View::World && lib_->world(id)) { goTo(View::World, id); return; }
                if (const Series* sr = v == View::Series ? lib_->seriesById(id) : nullptr; sr && !sr->deleted) { goTo(View::Series, id); return; }
                if (v == View::Settings) { openSettings(); return; }
                if (v == View::AllBooks || v == View::Independent || v == View::Artwork || v == View::Authors) { goTo(v, {}); return; }
                break;
            }
        }
    }
    // An older settings file, or what it pointed at is gone: the chapter you were writing, else the last book's page.
    if (settings_.lastBook.empty() || !liveBook(settings_.lastBook)) return;
    if (settings_.lastInWriting) {
        const ManuscriptNode* n = settings_.lastNode.empty() ? nullptr : lib_->node(settings_.lastNode);
        writingBook_ = settings_.lastBook;
        currentNode_ = n && !n->deleted && n->bookId == settings_.lastBook ? n->id : Id{};
        openWriting(settings_.lastBook);
    } else {
        goTo(View::Book, settings_.lastBook);
    }
}

// -------------------------------------------------------------------- import

void StudioApp::startImport(const Id& intoBook) {
    if (!lib_ || importBusy_) return;
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    COMDLG_FILTERSPEC types[] = {{L"Books and manuscripts (EPUB, Word, OpenDocument, PDF, HTML, Markdown, text)",
                                  L"*.epub;*.docx;*.odt;*.pdf;*.html;*.htm;*.xhtml;*.md;*.markdown;*.txt"},
                                 {L"All files", L"*.*"}};
    dlg->SetFileTypes(2, types);
    dlg->SetTitle(intoBook.empty() ? L"Import a book" : L"Import into this book");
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
    if (!path.empty()) importPath(path, intoBook);
}

void StudioApp::importPath(const std::wstring& path, const Id& intoBook) {
    if (!lib_ || importBusy_ || path.empty()) return;
    commitFields();
    if (ws_ != Workspace::Import) beforeImport_ = ws_;
    ws_ = Workspace::Import;
    if (focus_.kind == Focus::Node) setFocus({});  // the panel isn't about a chapter while previewing
    importTarget_ = intoBook;
    importUseDetails_ = true;
    importPlan_.reset();
    importBusy_ = true;
    importFile_ = path.substr(path.find_last_of(L"\\/") + 1);
    resetScroll();
    // The file is read by a helper copy of the Studio in its own process
    // (see main.cpp), so a file that crashes a reader can't close the app.
    wchar_t exe[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, exe, (DWORD)std::size(exe));
    const std::wstring exePath = exe;
    const std::wstring work = stateDir() + L"\\import-" + std::to_wstring(GetTickCount64());
    HWND target = hwnd();
    std::thread([exePath, path, work, target] {
        using studio::import::Plan;
        auto* plan = new Plan();
        std::wstring cmd = L"\"" + exePath + L"\" --import-worker \"" + path + L"\" \"" + work + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof si;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exePath.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS,
                            nullptr, nullptr, &si, &pi)) {
            plan->error = "The import helper couldn't start (Windows error " + std::to_string(GetLastError()) + ").";
        } else {
            const DWORD waited = WaitForSingleObject(pi.hProcess, 10 * 60 * 1000);
            DWORD code = 0;
            if (waited == WAIT_TIMEOUT) {
                TerminateProcess(pi.hProcess, 1);
                plan->error = "Reading this file took more than ten minutes, so it was stopped.";
            } else {
                GetExitCodeProcess(pi.hProcess, &code);
                if (code >= 0xC0000000u) {
                    char hex[16];
                    std::snprintf(hex, sizeof hex, "%08lX", (unsigned long)code);
                    plan->error = std::string("The importer stopped while reading this file (error 0x") + hex +
                                  "). Nothing was changed. The file may be damaged, or use something the Studio can't read yet; "
                                  "if it opens normally elsewhere, please send it to NorthRay Software so this can be fixed.";
                } else {
                    *plan = studio::import::loadPlan(narrow(work));
                }
            }
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        std::error_code ec;
        std::filesystem::remove_all(std::filesystem::path(work), ec);
        if (!PostMessageW(target, WM_APP_IMPORT, 0, reinterpret_cast<LPARAM>(plan))) delete plan;
    }).detach();
    invalidate();
}

void StudioApp::cancelImport() {
    importPlan_.reset();
    ws_ = beforeImport_;
    resetScroll();
    if (ws_ == Workspace::Writing && !currentNode_.empty()) selectNode(currentNode_, false);  // its details again
    invalidate();
}

void StudioApp::importFinished(studio::import::Plan* plan) {
    importPlan_.reset(plan);
    importBusy_ = false;
    invalidate();
}

void StudioApp::doImport() {
    if (!lib_ || !importPlan_ || !importPlan_->ok) return;
    Id book = importTarget_;
    if (book.empty() || !lib_->book(book)) {
        book = lib_->createBook(importPlan_->meta.title.empty() ? narrow(importFile_) : importPlan_->meta.title, {});
        if (book.empty()) { flash(w(lib_->lastError()), 10); return; }
    }
    studio::import::ApplyOptions opt;
    opt.setMetadata = importUseDetails_;
    opt.setCover = importUseDetails_;
    std::vector<Id> ids;
    try {
        ids = studio::import::apply(*lib_, book, *importPlan_, opt);
    } catch (const std::exception& e) {
        flash(w(std::string("Import failed: ") + e.what()), 15);
        return;
    }
    if (ids.empty() && importPlan_->includedCount() > 0) { flash(w("Import failed: " + lib_->lastError()), 15); return; }
    const std::int64_t words = importPlan_->includedWords();
    const int count = importPlan_->includedCount();
    importPlan_.reset();
    // Open the first new chapter or scene (not a part) in the editor.
    currentNode_.clear();
    std::set<Id> fresh(ids.begin(), ids.end());
    for (auto* n : lib_->manuscriptOf(book)) {
        if (!fresh.count(n->id) && !(n->parentId.size() && fresh.count(n->parentId))) continue;
        fresh.insert(n->id);
        if (n->kind != NodeKind::Part) { currentNode_ = n->id; break; }
    }
    writingBook_ = book;
    openWriting(book);
    flash(L"Imported " + std::to_wstring(count) + (count == 1 ? L" section, " : L" sections, ") + wordsLabel(words) + L".", 8);
}

float StudioApp::pageImport(const Rect& r0) {
    // One column, the same width as the notes, so nothing drifts to the far edge on a wide window.
    const Rect r{r0.x, r0.y, std::min(r0.w, 820.0f), 0};
    float y = r.y;
    using studio::import::Role;
    if (importBusy_) {
        y += pageHeader({r.x, y, r.w, 0}, L"IMPORT", L"Reading " + importFile_ + L"...",
                        L"Finding chapters, styles and pictures. Large PDFs can take a little while.");
        return y - r.y;
    }
    if (!importPlan_) return 0;
    const auto& p = *importPlan_;
    auto cancel = [this] { cancelImport(); };
    if (!p.ok) {
        y += pageHeader({r.x, y, r.w, 0}, L"IMPORT", L"This file can't be imported", w(p.error));
        const std::wstring other = L"Choose another file...";
        const float ow = gfx_.measureWidth(other, Font::BodyStrong) + 36;
        button("imp:other", {r.x, y, ow, 34}, other, [this] { startImport(importTarget_); }, true);
        button("imp:cancel", {r.x + ow + 10, y, 100, 34}, L"Cancel", cancel);
        return y + 50 - r.y;
    }
    const Book* into = importTarget_.empty() ? nullptr : lib_->book(importTarget_);
    std::wstring sub = std::wstring(w(label(p.format))) + L" · " + importFile_ +
                       (into ? L" · adding to “" + w(into->title) + L"”" : L" · as a new book");
    if (!p.meta.author.empty()) sub = L"by " + w(p.meta.author) + L"\n" + sub;
    y += pageHeader({r.x, y, r.w, 0}, L"IMPORT", w(p.meta.title.empty() ? narrow(importFile_) : p.meta.title), sub);
    if (p.approximate) {
        const std::wstring t = p.format == studio::import::Format::Pdf
            ? L"A PDF is a picture of finished pages, not a manuscript, so its chapters and paragraphs have been worked out from the "
              L"layout. Check the list below, and read through the result before relying on it."
            : L"This file has no formal chapter structure, so chapters were found from headings like “Chapter 1”. Check the list below.";
        const float th = gfx_.measureHeight(t, r.w - 32, Font::Small);
        gfx_.fillRounded({r.x, y, r.w, th + 22}, 3, pal_.sunken);
        gfx_.fill({r.x, y, 3, th + 22}, pal_.ribbon);
        gfx_.text(t, {r.x + 16, y + 11, r.w - 32, th + 4}, Font::Small, pal_.ink);
        y += th + 38;
    }
    // Actions.
    const int count = p.includedCount();
    const std::wstring go = L"Import " + std::to_wstring(count) + (count == 1 ? L" section" : L" sections") + L" (" + wordsLabel(p.includedWords()) + L")";
    const float gw = gfx_.measureWidth(go, Font::BodyStrong) + 40;
    if (count > 0) button("imp:go", {r.x, y, gw, 34}, go, [this] { doImport(); }, true);
    else disabledButton({r.x, y, gw, 34}, go);
    button("imp:cancel", {r.x + gw + 10, y, 100, 34}, L"Cancel", cancel);
    y += 52;
    // Book details.
    {
        const Rect cb{r.x, y + 3, 18, 18};
        const std::string id = "imp:details";
        const Rect hit{r.x, y, r.w, 24};
        addHit(id, hit, [this] { importUseDetails_ = !importUseDetails_; invalidate(); });
        gfx_.strokeRounded(cb, 3, pal_.inkMuted.mix(pal_.ink, hoverAmount(id)), 1.5f);
        const float on = anim(id + "#on", importUseDetails_ ? 1.0f : 0.0f, 24.0f);
        if (on > 0.01f) gfx_.fillRounded(cb.inset(4 + 3 * (1 - on)), 2, pal_.ribbon.withAlpha(on));
        std::wstring t = into ? L"Fill in the book's empty details (author, description, ISBN, cover) from the file"
                              : L"Use the file's details for the new book (title, author, description, ISBN, cover)";
        if (!p.meta.coverBytes.empty()) t += L". A cover was found.";
        gfx_.text(t, {r.x + 28, y, r.w - 28, 24}, Font::Small, pal_.ink, {Align::Left, false, true, true});
        if (focused(id)) focusRing(hit);
        y += 42;
    }
    // Sections.
    gfx_.text(L"WHAT WAS FOUND", {r.x, y, r.w, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
    {
        // All · None · Suggested, right-aligned with the word counts below.
        const float ws = gfx_.measureWidth(L"Suggested", Font::Small), wn = gfx_.measureWidth(L"None", Font::Small),
                    wa = gfx_.measureWidth(L"All", Font::Small);
        float lx = r.right() - 10 - ws;
        linkText("imp:default", lx, y - 2, L"Suggested", [this] {
            for (auto& s : importPlan_->sections) s.include = studio::import::includedByDefault(s.role);
        });
        lx -= 16 + wn;
        linkText("imp:none", lx, y - 2, L"None", [this] { for (auto& s : importPlan_->sections) s.include = false; });
        lx -= 26 + wa;
        linkText("imp:all", lx, y - 2, L"All", [this] { for (auto& s : importPlan_->sections) s.include = true; });
    }
    y += 26;
    gfx_.line(r.x, y - 0.5f, r.right(), y - 0.5f, pal_.rule);
    for (size_t i = 0; i < p.sections.size(); ++i) {
        const auto& s = p.sections[i];
        const Rect row{r.x, y, r.w, 38};
        const std::string id = "imp:sec:" + std::to_string(i);
        addHit(id, row, [this, i] { importPlan_->sections[i].include = !importPlan_->sections[i].include; invalidate(); });
        const float hv = hoverAmount(id);
        if (hv > 0.01f) gfx_.fill(row, pal_.surface.withAlpha(0.7f * hv));
        gfx_.line(row.x, row.bottom() - 0.5f, row.right(), row.bottom() - 0.5f, pal_.rule);
        const float ix = row.x + 10 + std::min(s.level, 3) * 24;
        const Rect cb{ix, row.y + 10, 18, 18};
        gfx_.strokeRounded(cb, 3, pal_.inkMuted, 1.5f);
        const float on = anim(id + "#on", s.include ? 1.0f : 0.0f, 24.0f);
        if (on > 0.01f) gfx_.fillRounded(cb.inset(4 + 3 * (1 - on)), 2, pal_.ribbon.withAlpha(on));
        const bool part = s.role == Role::Part;
        // Right-hand columns: role tag (if not a chapter), then the word count.
        const float countW = 100, tagCol = 120;
        const float tx = ix + 30;
        const float titleRight = row.right() - countW - (s.role != Role::Chapter ? tagCol : 0) - 16;
        gfx_.text(w(s.title), {tx, row.y, std::max(40.0f, titleRight - tx), row.h}, part ? Font::BodyStrong : Font::Body,
                  s.include ? pal_.ink : pal_.inkFaint, {Align::Left, false, true, true});
        if (s.role != Role::Chapter) {
            const std::wstring role = w(studio::import::label(s.role));
            const float tw = std::min(gfx_.measureWidth(role, Font::Label) + 16, tagCol - 8);
            tag(row.right() - countW - 10 - tw, row.y + 10, role, part ? pal_.ribbon : pal_.inkMuted);
        }
        const std::wstring words = part && s.words <= studio::import::kPartPageWords ? L"title only" : wordsLabel(s.words);
        gfx_.text(words, {row.right() - countW - 10, row.y, countW, row.h}, Font::Small, pal_.inkMuted, {Align::Right, false, false, true});
        if (focused(id)) focusRing(row);
        y += 38;
    }
    if (!p.warnings.empty()) {
        y += 22;
        gfx_.text(L"NOTES", {r.x, y, r.w, 16}, Font::Label, pal_.inkFaint, {Align::Left, false});
        y += 24;
        for (auto& wn : p.warnings) y += gfx_.text(L"•  " + w(wn), {r.x, y, r.w, 80}, Font::Small, pal_.ink) + 6;
    }
    y += 16;
    y += gfx_.text(L"Nothing has been added yet. Unticked sections are left out; parts keep the chapters ticked inside them. "
                   L"Images are stored once in your library, and the original file is never changed.",
                   {r.x, y, r.w, 80}, Font::Small, pal_.inkFaint) + 10;
    return y - r.y + 20;
}

}  // namespace nrs

namespace nrs {

using nlohmann::json;
using namespace studio;

Id StudioApp::addNameToBible(const Id& bookId, const std::string& nm) {
    const studio::Book* bk = lib_ ? lib_->book(bookId) : nullptr;
    if (!bk || nm.empty()) return {};
    const Id world = bk->worldId, own = bk->worldId.empty() ? bk->id : Id{};
    if (const Entry* had = lib_->findEntryNamed(world, own, nm)) {
        flash(L"“" + widen(had->name) + L"” is already in the bible.", 5);
        return had->id;
    }
    std::vector<std::wstring> items;
    for (auto& k : entryKinds()) items.push_back(L"As a " + widen(entryKindLabel(k)));
    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i < items.size(); ++i) AppendMenuW(menu, MF_STRING, 1 + (UINT)i, items[i].c_str());
    POINT pt;
    GetCursorPos(&pt);
    const int k = (int)cjui::trackMenu(menu, pt, hwnd()) - 1;
    DestroyMenu(menu);
    if (k < 0) return {};
    const std::string kind = entryKinds()[(size_t)k];
    const Id id = lib_->createEntry(world, own, kind, nm);
    if (id.empty()) { flash(widen(lib_->lastError()), 6); return {}; }
    rv_.namesDone = false;
    liveNamesKey_.clear();
    sendView();   // the name links in the text now
    std::string l = entryKindLabel(kind);
    for (auto& c : l) c = (char)std::tolower((unsigned char)c);
    flash(L"Added “" + widen(nm) + L"” to the bible as a " + widen(l) + L". Ctrl+click it in the text to open its page.", 6);
    invalidate();
    return id;
}

// Names written in this chapter that aren't in the bible yet (used more than once in the book, and
// never in lower case), offered as you write. Worked out again every few seconds while the text changes.
void StudioApp::drawNewNames(const Rect& c, float& y) {
    if (!lib_ || writingBook_.empty()) return;
    const std::string key = writingBook_ + "|" + std::to_string(lib_->changesMade());
    const unsigned long long now = GetTickCount64();
    if (key != liveNamesKey_ && (liveNamesKey_.empty() || now - liveNamesAt_ > 4000)) {
        liveNames_ = review::nameChecks(*lib_, writingBook_);
        liveNamesKey_ = key;
        liveNamesAt_ = now;
    }
    std::set<std::string> ok;
    {
        const json j = json::parse(lib_->setting("names-ok:" + writingBook_), nullptr, false);
        if (j.is_array()) for (auto& x : j) if (x.is_string()) ok.insert(x.get<std::string>());
    }
    std::vector<const review::NameIssue*> here;
    for (const auto& is : liveNames_)
        if (is.kind == review::NameIssue::Unknown && !ok.count(is.name) &&
            std::find(is.nodes.begin(), is.nodes.end(), currentNode_) != is.nodes.end())
            here.push_back(&is);
    if (here.empty()) return;
    panelHeading(c, y, L"NEW NAMES", false);
    y += gfx_.text(L"Names in this chapter that aren't in the bible yet.", {c.x, y, c.w, 40}, Font::Small, pal_.inkMuted) + 8;
    for (size_t i = 0; i < here.size() && i < 8; ++i) {
        const auto& is = *here[i];
        gfx_.text(widen(is.name), {c.x, y, c.w - 70, 20}, Font::SmallStrong, pal_.ink, {Align::Left, false, true});
        gfx_.text(std::to_wstring(is.count) + L"×", {c.right() - 60, y, 60, 20}, Font::Small, pal_.inkFaint, {Align::Right, false});
        y += 22;
        float bw = 0;
        linkText("wr:nn:add:" + is.name, c.x, y, L"Add to the bible…", [this, nm = is.name] { addNameToBible(writingBook_, nm); }, Font::Small);
        bw = gfx_.measureWidth(L"Add to the bible…", Font::Small) + 20;
        linkText("wr:nn:ok:" + is.name, c.x + bw, y, L"Not a name", [this, nm = is.name] {
            json j = json::parse(lib_->setting("names-ok:" + writingBook_), nullptr, false);
            if (!j.is_array()) j = json::array();
            j.push_back(nm);
            lib_->setSetting("names-ok:" + writingBook_, j.dump());
            invalidate();
        }, Font::Small);
        y += 28;
    }
    y += 8;
}


// ------------------------------------------------------- the chapter's bar (0.70)

// What can be done with the chapter being written, beyond writing it: under Chapter tools in its bar.
std::vector<StudioApp::ToolItem> StudioApp::chapterTools() {
    namespace tb = studio::toolbar;
    using cjui::Icon;
    std::vector<ToolItem> t;
    const ManuscriptNode* n = lib_->node(currentNode_);
    if (!n) return t;
    t.push_back(ToolItem::item(L"Details", [this] { settings_.writingDetails = !settings_.writingDetails; saveSettings(); }, settings_.writingDetails).in("details", tb::None));
    t.push_back(ToolItem::item(L"Earlier versions…", [this] {
        setFocus({Focus::Node, currentNode_, {}});
        settings_.writingDetails = true;
        saveSettings();
    }).in("versions", tb::Check, Icon::Clock));
    t.push_back(ToolItem::item(readingAloud_ ? L"Stop reading" : L"Read aloud", [this] { readAloud(); }, readingAloud_).in("readaloud", tb::Check, Icon::Speech));
    if (!readSkipped_.empty())   // 0.184: the language words it left out, listed
        t.push_back(ToolItem::item(L"Left out (" + std::to_wstring(readSkipped_.size()) + L")", [this] { showReadSkipped(); }).in("readskipped", tb::Check, Icon::Speech));
    t.push_back(ToolItem::item(L"Plan it on the corkboard", [this, bid = n->bookId, id = n->id] { openPlanning(bid); pl_.view = 0; selectCard(id); }).in("corkboard", tb::Organise, Icon::Cards));
    if (n->kind != NodeKind::Part)
        t.push_back(ToolItem::item(L"Open its page in Planning", [this, bid = n->bookId, id = n->id] { openPlanning(bid); pl_.view = 0; openPlanPage(id); }).in("planpage", tb::Organise, Icon::Planning));
    if (n->kind != NodeKind::Scene) t.push_back(ToolItem::menu(L"Header picture", headerTools(n->id)).in("header", tb::Settings, Icon::Picture));
    t.push_back(ToolItem::item(L"When it happens…", [this] { editWhenInWriting(); }).in("when", tb::Organise, Icon::Calendar));
    // Its date written its own way (phase 5, 0.105), else as the book's format says.
    if (n->kind == NodeKind::Chapter) {
        namespace dt = studio::dates;
        const auto own = dt::chapterFormat(*lib_, n->bookId, n->id);
        const dt::Format book = dt::bookFormat(*lib_, n->bookId);
        const studio::cal::Calendar cc = studio::cal::calendarOfBook(*lib_, n->bookId);
        const studio::cal::StorySpan sp = studio::cal::storySpan(*lib_, n->bookId);
        std::vector<ToolItem> sub;
        auto sample = [&](const dt::Format& f) {
            return cc.empty() || !sp.on ? std::wstring() : L"   " + w(dt::format(cc, studio::cal::fromDay(cc, sp.any ? sp.first : sp.start), {}, f).date);
        };
        sub.push_back(ToolItem::item(L"As the book's" + sample(book), [this, bid = n->bookId, id = n->id] {
            studio::dates::setChapterFormat(*lib_, bid, id, std::nullopt);
            sendHead(true);
        }, !own));
        sub.push_back(ToolItem::line());
        for (auto& [sid, label] : dt::styles()) {
            if (sid == "custom") continue;
            dt::Format f = own ? *own : book;
            f.style = sid;
            sub.push_back(ToolItem::item(w(label) + sample(f), [this, bid = n->bookId, id = n->id, f] {
                studio::dates::setChapterFormat(*lib_, bid, id, f);
                sendHead(true);
            }, own && own->style == sid));
        }
        sub.push_back(ToolItem::item(L"Its own pattern…", [this, bid = n->bookId, id = n->id, base = own ? *own : book] {
            std::wstring v = w(base.pattern);
            if (!cjui::askText(hwnd(), L"This chapter's date",
                               L"Tokens: {D} {DD} day, {M} {MM} month number, {Month} {Mon} its name, {Year} year, {Weekday}, {Era} {EraName}.", v, L"Use it"))
                return;
            studio::dates::Format f = base;
            f.style = "custom";
            f.pattern = narrow(v);
            studio::dates::setChapterFormat(*lib_, bid, id, f);
            sendHead(true);
        }, own && own->style == "custom"));
        t.push_back(ToolItem::menu(L"Date format", sub).in("dateformat", tb::Settings, Icon::Calendar));
        t.push_back(ToolItem::item(L"Turn a typed date line into its date…", [this, bid = n->bookId, id = n->id] { convertTypedDatesUi(bid, {id}); }));
    }
    t.push_back(ToolItem::item(L"Insert a symbol from NorthRay Glyph\u2026", [this] { insertGlyphSymbol(); }).rarely("glyphsym"));
    // Inner text (0.139): what a draft marked by hand, made into styles or notes to self, in Review.
    t.push_back(ToolItem::item(L"Convert marked text\u2026", [this, bid = n->bookId] { if (editor_.ready()) editor_.send(R"({"type":"flush"})"); openReview(bid, 11); }).rarely("convertmarked"));
    t.push_back(ToolItem::line());
    t.push_back(ToolItem::heading(L"Add"));
    t.push_back(ToolItem::item(L"New chapter", [this] { addNode(NodeKind::Chapter); }).in("chapter", tb::Create, Icon::Plus));
    t.push_back(ToolItem::item(L"New scene", [this] { addNode(NodeKind::Scene); }).in("scene", tb::Create, Icon::Plus));
    t.push_back(ToolItem::item(L"New part", [this] { addNode(NodeKind::Part); }).in("part", tb::Create, Icon::Plus));
    t.push_back(ToolItem::line());
    t.push_back(ToolItem::item(L"Move up", [this] { moveNodeBy(currentNode_, -1); }).in("up", tb::Organise, Icon::Up));
    t.push_back(ToolItem::item(L"Move down", [this] { moveNodeBy(currentNode_, 1); }).in("down", tb::Organise, Icon::Down));
    t.push_back(ToolItem::item(L"Import into this book…", [this, bid = n->bookId] { startImport(bid); }).in("import", tb::ImportExport, Icon::Import));
    t.push_back(ToolItem::line());
    t.push_back(ToolItem::item(L"Move to Trash", [this] { setFocus({Focus::Node, currentNode_, {}}); trashFocused(); }).rarely("trash"));
    return t;
}

// Over the page while writing: the chapter's name (click to rename it there), its status, its words, and its tools.
void StudioApp::drawWritingBar(const Rect& r) {
    const ManuscriptNode* n = lib_->node(currentNode_);
    if (!n) return;
    sendHead();   // keeps the opening over the text in step with Planning and the details (only when it changed)
    gfx_.fill(r, pal_.paper);
    gfx_.line(r.x, r.bottom() - 0.5f, r.right(), r.bottom() - 0.5f, pal_.rule);
    const float pad = r.w > 900 ? 28 : 18;
    float x = r.x + pad;
    // Too narrow for the outline beside the page (0.99): a button that opens it as a drawer.
    if (outlineNarrow_ && !outlineDrawer_) {
        const Rect ob{x, r.y + (r.h - 32) / 2, 32, 32};
        addHit("wr:outline", ob, [this] { toggleOutline(); });
        tooltip("wr:outline", L"The outline   F3");
        const float hv = hoverAmount("wr:outline");
        gfx_.fillRounded(ob, 8, pal_.surface.mix(pal_.sunken, 0.35f * hv));
        gfx_.strokeRounded(ob, 8, pal_.rule.mix(pal_.inkFaint, 0.5f * hv));
        cjui::drawIcon(gfx_, cjui::Icon::Sidebar, {ob.x + 8, ob.y + 8, 16, 16}, pal_.inkMuted.mix(pal_.ink, hv), 1.4f);
        if (focused("wr:outline")) focusRing(ob);
        x = ob.right() + 14;
    }
    // The tools at the right first, so the name knows its room.
    const wchar_t* toolsLabel = r.w < 600 ? L"Tools" : L"Chapter tools";   // narrow (0.99): room for the name
    const bool barOn = toolBarOn("chapter");   // the tools on their own row under this bar (0.100)
    const float tw = barOn ? -8.0f : gfx_.measureWidth(toolsLabel, Font::Body) + 44;
    const float tx = r.right() - pad - tw;
    if (!barOn) menuButton("wr:tools", tx, r.y + (r.h - 32) / 2, toolsLabel, [this] { return withBarItem("chapter", chapterTools()); });
    const float dw = gfx_.measureWidth(L"Details", Font::Body) + 28;
    const Rect db{tx - 8 - dw, r.y + (r.h - 32) / 2, dw, 32};
    addHit("wr:details", db, [this] { settings_.writingDetails = !settings_.writingDetails; saveSettings(); invalidate(); });
    tooltip("wr:details", L"The chapter's details   F4");
    {
        const float hv = hoverAmount("wr:details");
        const bool on = settings_.writingDetails;
        gfx_.fillRounded(db, 8, on ? pal_.ribbon.withAlpha(pal_.dark ? 0.22f : 0.14f) : pal_.surface.mix(pal_.sunken, 0.35f * hv));
        gfx_.strokeRounded(db, 8, on ? pal_.ribbon.withAlpha(0.6f) : pal_.rule.mix(pal_.inkFaint, 0.5f * hv));
        gfx_.text(L"Details", db, Font::Body, on ? pal_.ink : pal_.inkMuted.mix(pal_.ink, hv), {Align::Center, false, false, true});
        if (focused("wr:details")) focusRing(db);
    }
    // Words, then the status, from the right of the name's room.
    const std::int64_t own = liveWords_ >= 0 ? liveWords_ : n->wordCount;
    const std::wstring words = own == 1 ? L"1 word" : thousands(own) + L" words";
    const float ww = gfx_.measureWidth(words, Font::Small) + 8;
    const std::wstring st = w(label(n->status));
    const float sw = n->kind == NodeKind::Part ? 0 : gfx_.measureWidth(st, Font::Small) + 30;
    const float nameRoom = std::max(120.0f, db.x - 24 - ww - 16 - sw - 12 - x);
    // The kind over the name, small; the name in the heading's size.
    std::wstring kind = w(label(n->kind));
    for (auto& c : kind) c = (wchar_t)towupper(c);
    const float ky = r.y + 7;
    gfx_.text(kind, {x, ky, nameRoom, 14}, Font::Label, gold_, {Align::Left, false, true});
    const Rect nr{x, ky + 15, nameRoom, 24};
    if (editingInline("wr:title")) {
        inlineBox({nr.x - 8, nr.y - 4, nameRoom + 8, 32});
    } else {
        const std::wstring title = n->title.empty() ? w(label(n->kind)) : w(n->title);
        const float tlen = std::min(nameRoom, gfx_.measureWidth(title, Font::Heading) + 4);
        editableArea("wr:ed:title", {nr.x, nr.y, tlen, nr.h}, L"Click to rename it", [this] {
            setFocus({Focus::Node, currentNode_, {}});
            loadedFocus_ = {Focus::None, "-", ""};
            loadFields();
            const ManuscriptNode before = *lib_->node(currentNode_);
            startInline("wr:title", FName, [this, before] { lib_->updateNode(before); });
        });
        gfx_.text(title, nr, Font::Heading, pal_.ink, {Align::Left, false, true, true});
    }
    float sx = x + std::min(nameRoom, std::max(gfx_.measureWidth(n->title.empty() ? w(label(n->kind)) : w(n->title), Font::Heading), 60.0f)) + 18;
    if (editingInline("wr:title")) sx = x + nameRoom + 12;
    const float cy = nr.y + nr.h / 2;
    if (sw > 0) {
        const Rect sr{sx, cy - 12, sw, 24};
        addHit("wr:status", sr, [this, sr] {
            const ManuscriptNode* x2 = lib_->node(currentNode_);
            if (!x2) return;
            std::vector<ToolItem> items;
            for (int k = 0; k < 4; ++k)
                items.push_back(ToolItem::item(w(label((NodeStatus)k)), [this, k] {
                    if (const ManuscriptNode* x3 = lib_->node(currentNode_)) {
                        ManuscriptNode u = *x3;
                        u.status = (NodeStatus)k;
                        lib_->updateNode(u);
                    }
                }, (int)x2->status == k));
            showTools(items, sr.x, sr.bottom() + 4);
        });
        tooltip("wr:status", L"Change its status");
        const Color sc = statusColour(n->status);
        const float hv = hoverAmount("wr:status");
        gfx_.fillRounded(sr, 12, sc.withAlpha((pal_.dark ? 0.18f : 0.12f) + 0.08f * hv));
        gfx_.circle(sr.x + 11, cy, 3.5f, sc, true);
        gfx_.text(st, {sr.x + 20, sr.y, sr.w - 24, sr.h}, Font::Small, pal_.ink, {Align::Left, false, false, true});
        if (focused("wr:status")) focusRing(sr);
        sx += sw + 12;
    }
    gfx_.text(words, {sx, cy - 10, ww, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, false, true});
}
// "Use as a quote for\u2026" (0.165): pick the characters and creatures the selected words are a quote for. Those the
// words name come first and are ticked.
void StudioApp::chooseQuoteFor(const std::string& selection) {
    const studio::Book* bk = lib_ ? lib_->book(writingBook_) : nullptr;
    if (!bk || currentNode_.empty()) return;
    std::vector<const Entry*> all;
    for (const Entry* e : lib_->entriesOf(bk->worldId, bk->worldId.empty() ? bk->id : Id{}))
        if (e->kind == "character" || e->kind == "creature") all.push_back(e);
    if (all.empty()) {
        cjui::messageBox(hwnd(), L"There are no characters or creatures in the bible yet to quote for.", L"Use as a quote");
        return;
    }
    std::vector<const Entry*> named;
    for (const Entry* e : all) {
        const std::vector<const Entry*> one{e};
        if (!studio::findNames(selection, one).empty()) named.push_back(e);
    }
    std::vector<const Entry*> order = named;
    for (const Entry* e : all)
        if (std::find(named.begin(), named.end(), e) == named.end()) order.push_back(e);
    std::vector<cjui::ReviewRow> rows;
    for (const Entry* e : order) {
        cjui::ReviewRow r;
        r.label = widen(e->name);
        r.tag = widen(e->kind == "creature" ? "Creature" : "Character");
        const bool isNamed = std::find(named.begin(), named.end(), e) != named.end();
        r.detail = isNamed ? L"Named in these words" : L"";
        r.ticked = isNamed && named.size() == 1;   // one named: ready to go; several: you pick
        r.tickedMeans = L"Quote";
        r.untickedMeans = L"Leave out";
        rows.push_back(std::move(r));
    }
    std::string preview = selection.size() > 160 ? selection.substr(0, 160) + "\u2026" : selection;
    const int ch = cjui::reviewBox(hwnd(), L"Use as a quote", L"Quote these words for the entries you tick: \u201C" + widen(preview) + L"\u201D", rows, {L"Use as a quote"}, 0);
    if (ch != 0) return;
    int added = 0;
    std::string err;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (!rows[i].ticked) continue;
        std::string e1;
        if (studio::quotes::add(*lib_, order[i]->id, currentNode_, selection, e1)) ++added;
        else if (err.empty()) err = e1;
    }
    if (!err.empty()) cjui::messageBox(hwnd(), widen(err), L"Use as a quote");
    else if (added) invalidate();
}

}  // namespace nrs
