// Writing Studio 0.119: the Submission page in Publishing. Manuscript format for agents and editors (Word and PDF), the
// writer's contact details (kept on this PC), and the query letter and synopsis kept with each book.
#include "studio_app.hpp"
#include "cjui/dialog.hpp"

#include "studio/document.hpp"
#include "studio/publish.hpp"
#include "studio/review.hpp"
#include "studio/submission.hpp"
#include "studio/typeset.hpp"

#include <shobjidl.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <sstream>
#include <thread>

namespace nrs {

using namespace studio;
namespace sub = studio::submission;
namespace ts = studio::typeset;

static std::wstring w(const std::string& s) { return widen(s); }

static std::wstring fileOf(const std::wstring& path) { return path.substr(path.find_last_of(L"\\/") + 1); }

void StudioApp::openSubmission(const Id& bookId) {
    openPublishing(bookId);
    if (ws_ != Workspace::Publishing || pb_.book != bookId) return;
    commitFields();
    pb_.submission = true;
    pb_.scroll = 0;
    invalidate();
}

sub::Contact StudioApp::contactDetails() const { return sub::parseContact(settings_.contact); }

// Asks for each detail in turn. The first time, the name starts as the book's author. Returns false if it was cancelled.
bool StudioApp::editContactDetails(bool firstTime) {
    sub::Contact c = contactDetails();
    if (firstTime && c.name.empty())
        if (const studio::Book* b = lib_ ? lib_->book(pb_.book) : nullptr) c.name = b->author.empty() ? b->penName : b->author;
    struct Ask { const wchar_t* title; const wchar_t* text; std::string* value; };
    const Ask asks[] = {
        {L"Your name", L"Your own name, as an agent would write to you (the book can still carry a pen name).", &c.name},
        {L"Your address", L"Your postal address, with a comma between lines. Leave it blank if you'd rather not give it.", &c.address},
        {L"Your email address", L"The email address agents should reply to.", &c.email},
        {L"Your phone number", L"A phone number (optional).", &c.phone},
        {L"Your agent", L"If you have an agent: their name and agency. Leave it blank if not.", &c.agent},
    };
    if (firstTime)
        cjui::messageBox(hwnd(), L"A manuscript's first page carries your name and contact details. They're asked for once and kept on this "
                                 L"computer only, never in the library or its backups. You can change them on the Submission page.",
                         L"Your details", MB_OK | MB_ICONINFORMATION);
    for (const Ask& a : asks) {
        std::wstring v = w(*a.value);
        if (!cjui::askText(hwnd(), a.title, a.text, v, L"Next")) return false;
        *a.value = narrow(v);
    }
    settings_.contact = sub::contactJson(c);
    saveSettings();
    invalidate();
    return true;
}

sub::Format StudioApp::manuscriptFormat(const Id& bookId) const { return sub::parseFormat(lib_ ? lib_->setting("manuscript:" + bookId) : std::string()); }

void StudioApp::setManuscriptFormat(const Id& bookId, const sub::Format& f) {
    if (lib_) lib_->setSetting("manuscript:" + bookId, sub::formatJson(f));
    invalidate();
}

// Sets the pages on another thread, then writes the PDF; the result comes back to the window's thread.
static void savePdfInBackground(HWND target, ts::Source src, ts::Design design, ts::Resources res, std::string path,
                                std::function<void(bool, std::string, int)> done) {
    std::thread([=] {
        bool ok = false;
        std::string error;
        int pages = 0;
        try {
            const ts::Book book = ts::typesetBook(src, design, res);
            if (!book.ok) error = book.error.empty() ? "The pages couldn't be set." : book.error;
            else {
                pages = (int)book.pages.size();
                ok = ts::writePdf(book, path, error);
            }
        } catch (const std::exception& ex) {
            error = std::string("Typesetting stopped: ") + ex.what();
        }
        auto* fn = new std::function<void()>([done, ok, error, pages] { done(ok, error, pages); });
        if (!PostMessageW(target, WM_APP_CALL, 0, reinterpret_cast<LPARAM>(fn))) delete fn;
    }).detach();
}

void StudioApp::saveManuscript(const Id& bookId, bool pdf) {
    const studio::Book* b = lib_ ? lib_->book(bookId) : nullptr;
    if (!b || pb_.savingPdf) return;
    commitFields();
    if (contactDetails().empty() && !editContactDetails(true)) return;
    const sub::Contact contact = contactDetails();
    ts::Source src = sub::manuscriptSource(*lib_, bookId, contact);
    if (src.sections.empty()) {
        cjui::messageBox(hwnd(), L"The book has no chapters to put in a manuscript yet.", L"Manuscript", MB_OK | MB_ICONINFORMATION);
        return;
    }
    const sub::Format f = manuscriptFormat(bookId);
    const ts::Design design = sub::manuscriptDesign(f);
    const std::wstring name = w(b->title.empty() ? std::string("Untitled") : b->title) + L" - manuscript";
    if (!pdf) {
        const std::wstring path = askSavePath(L"Word document", L"*.docx", L"docx", name, L"Save the manuscript as a Word document");
        if (path.empty()) return;
        SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        studio::publish::DocxOptions o;
        o.design = design;
        o.resources = typesetResources(bookId);
        const auto r = studio::publish::writeDocx(src, narrow(path), o);
        if (!r.ok) {
            cjui::messageBox(hwnd(), w("The Word document couldn't be written.\n\n" + r.error).c_str(), L"Manuscript", MB_OK | MB_ICONWARNING);
            return;
        }
        pb_.lastExport = L"Manuscript (Word): " + fileOf(path);
        flash(L"Saved the manuscript, " + std::to_wstring(r.chapters) + (r.chapters == 1 ? L" chapter, " : L" chapters, ") + w(src.wordsAbout) + L", to " +
                  fileOf(path) + L".", 8);
        invalidate();
        return;
    }
    const std::wstring path = askSavePath(L"PDF", L"*.pdf", L"pdf", name, L"Save the manuscript as a PDF");
    if (path.empty()) return;
    pb_.savingPdf = true;
    flash(L"Setting the manuscript's pages…", 4);
    invalidate();
    savePdfInBackground(hwnd(), std::move(src), design, typesetResources(bookId), narrow(path), [this, path](bool ok, std::string error, int pages) {
        pb_.savingPdf = false;
        if (!ok) cjui::messageBox(hwnd(), w("The PDF couldn't be written.\n\n" + error).c_str(), L"Manuscript", MB_OK | MB_ICONWARNING);
        else {
            pb_.lastExport = L"Manuscript (PDF): " + fileOf(path);
            flash(L"Saved the manuscript (" + std::to_wstring(pages) + L" pages) to " + fileOf(path) + L".", 8);
        }
        invalidate();
    });
}

void StudioApp::saveSubmissionDocument(const Id& docId, bool pdf) {
    const ManuscriptNode* n = lib_ ? lib_->node(docId) : nullptr;
    if (!n || pb_.savingPdf) return;
    commitFields();
    if (currentNode_ == docId && editor_.ready()) editor_.send(R"({"type":"flush"})");
    const sub::Contact contact = contactDetails();
    ts::Source src = sub::documentSource(*lib_, docId, contact);
    sub::Format f = manuscriptFormat(n->bookId);
    f.doubleSpaced = false;   // a letter and a synopsis are usually single-spaced
    const ts::Design design = sub::manuscriptDesign(f, false);
    const studio::Book* b = lib_->book(n->bookId);
    const std::wstring name = w(b ? b->title : std::string()) + L" - " + w(n->title);
    if (!pdf) {
        const std::wstring path = askSavePath(L"Word document", L"*.docx", L"docx", name, L"Save as a Word document");
        if (path.empty()) return;
        studio::publish::DocxOptions o;
        o.design = design;
        o.resources = typesetResources(n->bookId);
        const auto r = studio::publish::writeDocx(src, narrow(path), o);
        if (!r.ok) cjui::messageBox(hwnd(), w("The Word document couldn't be written.\n\n" + r.error).c_str(), L"Save as Word", MB_OK | MB_ICONWARNING);
        else flash(L"Saved " + w(n->title) + L" to " + fileOf(path) + L".", 6);
        return;
    }
    const std::wstring path = askSavePath(L"PDF", L"*.pdf", L"pdf", name, L"Save as a PDF");
    if (path.empty()) return;
    pb_.savingPdf = true;
    savePdfInBackground(hwnd(), std::move(src), design, typesetResources(n->bookId), narrow(path), [this, path, t = w(n->title)](bool ok, std::string error, int) {
        pb_.savingPdf = false;
        if (!ok) cjui::messageBox(hwnd(), w("The PDF couldn't be written.\n\n" + error).c_str(), L"Save as PDF", MB_OK | MB_ICONWARNING);
        else flash(L"Saved " + t + L" to " + fileOf(path) + L".", 6);
        invalidate();
    });
}

void StudioApp::openSubmissionDocument(const Id& bookId, const std::string& which) {
    if (!lib_) return;
    commitFields();
    const Id id = sub::ensureDocument(*lib_, bookId, which, contactDetails());
    if (id.empty()) {
        flash(w("Couldn't make it: " + lib_->lastError()), 6);
        return;
    }
    openWriting(bookId);
    selectNode(id);
}

void StudioApp::copySubmissionText(const Id& docId) {
    if (!lib_ || !lib_->node(docId)) return;
    const std::wstring t = w(studio::doc::plainText(studio::doc::withoutDraftNotes(lib_->nodeContent(docId))));
    if (!OpenClipboard(hwnd())) { flash(L"The clipboard is busy; try again.", 4); return; }
    EmptyClipboard();
    std::wstring crlf;
    for (wchar_t ch : t) { if (ch == L'\n') crlf += L'\r'; crlf += ch; }
    const size_t bytes = (crlf.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        memcpy(GlobalLock(h), crlf.c_str(), bytes);
        GlobalUnlock(h);
        if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
    }
    CloseClipboard();
    flash(L"Copied the text (without draft notes), ready to paste into an email.", 4);
}

// ---------------------------------------------------------------- files (0.122)

// A file's text as UTF-8: its byte-order mark dropped, UTF-16 (with its mark) converted.
static std::string textOfFile(const std::string& bytes) {
    if (bytes.size() >= 2 && (unsigned char)bytes[0] == 0xFF && (unsigned char)bytes[1] == 0xFE) {
        std::wstring ws((bytes.size() - 2) / 2, L'\0');
        memcpy(ws.data(), bytes.data() + 2, ws.size() * 2);
        return narrow(ws);
    }
    if (bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0) return bytes.substr(3);
    return bytes;
}

std::wstring StudioApp::askOpenPath(const wchar_t* kind, const wchar_t* pattern, const wchar_t* title) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return {};
    COMDLG_FILTERSPEC spec[] = {{kind, pattern}};
    dlg->SetFileTypes(1, spec);
    dlg->SetTitle(title);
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
    return path;
}

static bool readBytes(const std::wstring& path, std::string& out) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

static bool writeText(const std::wstring& path, const std::string& text) {
    std::ofstream f(path.c_str(), std::ios::binary);
    f << text;
    return (bool)f;
}

void StudioApp::importSubmissionDocument(const Id& bookId, const std::string& which) {
    if (!lib_ || !lib_->book(bookId)) return;
    commitFields();
    if (editor_.ready()) editor_.send(R"({"type":"flush"})");
    const bool query = which == "query";
    const std::wstring path = askOpenPath(L"Word, Markdown or text", L"*.docx;*.md;*.markdown;*.txt",
                                          query ? L"Import a query letter" : L"Import a synopsis");
    if (path.empty()) return;
    std::string bytes;
    if (!readBytes(path, bytes)) { cjui::messageBox(hwnd(), L"Couldn't read that file.", L"Import", MB_OK | MB_ICONWARNING); return; }
    const std::string name = narrow(path.substr(path.find_last_of(L"\\/") + 1));
    const bool word = name.size() > 5 && (name.substr(name.size() - 5) == ".docx" || name.substr(name.size() - 5) == ".DOCX");
    // The book's own, replaced: said first when it has one with writing.
    for (const ManuscriptNode* d : sub::documentsOf(*lib_, bookId))
        if (d->title == (query ? "Query letter" : "Synopsis") && d->wordCount > 0) {
            const std::wstring q = L"Replace the book's " + std::wstring(query ? L"query letter" : L"synopsis") + L" (" + std::to_wstring(d->wordCount) +
                                   L" words) with " + w(name) + L"?\n\nThe text it has now is kept as a version, and Undo puts it back.";
            if (cjui::messageBox(hwnd(), q, L"Import", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
            break;
        }
    const auto r = sub::importDocument(*lib_, bookId, which, word ? bytes : textOfFile(bytes), name, contactDetails());
    if (!r.ok) { cjui::messageBox(hwnd(), w(r.error), L"Import", MB_OK | MB_ICONWARNING); return; }
    if (r.docId == currentNode_) sendLoad();
    invalidate();
    flashUndo(L"Imported " + std::to_wstring(r.words) + L" words into the " + (query ? L"query letter." : L"synopsis."),
              [this, id = r.docId, before = r.before] {
                  lib_->restoreNodeText(id, before);
                  if (id == currentNode_) sendLoad();
                  invalidate();
              }, 12);
}

void StudioApp::saveSubmissionMarkdown(const Id& docId) {
    const ManuscriptNode* n = lib_ ? lib_->node(docId) : nullptr;
    if (!n) return;
    commitFields();
    if (currentNode_ == docId && editor_.ready()) editor_.send(R"({"type":"flush"})");
    const studio::Book* b = lib_->book(n->bookId);
    const std::wstring path = askSavePath(L"Markdown", L"*.md", L"md", w(b ? b->title : std::string()) + L" - " + w(n->title), L"Save as Markdown");
    if (path.empty()) return;
    if (!writeText(path, sub::documentAsMarkdown(*lib_, docId))) { cjui::messageBox(hwnd(), L"Couldn't save it there.", L"Save as Markdown", MB_OK | MB_ICONWARNING); return; }
    flash(L"Saved " + w(n->title) + L" to " + fileOf(path) + L".", 5);
}

void StudioApp::exportCommentsText() {
    const studio::Book* b = lib_ ? lib_->book(rv_.book) : nullptr;
    if (!b) return;
    commitFields();
    const std::string text = studio::review::commentsText(*lib_, rv_.book);
    if (text.empty()) { flash(L"The book has no comments to export (set-ups and pay-offs go with the plan).", 5); return; }
    const std::wstring path = askSavePath(L"Text", L"*.txt;*.md", L"txt", w(b->title) + L" - comments", L"Export the comments");
    if (path.empty()) return;
    if (!writeText(path, text)) { cjui::messageBox(hwnd(), L"Couldn't save it there.", L"Export comments", MB_OK | MB_ICONWARNING); return; }
    flash(L"Saved the comments to " + fileOf(path) + L".", 5);
}

void StudioApp::importCommentsText() {
    const studio::Book* b = lib_ ? lib_->book(rv_.book) : nullptr;
    if (!b) return;
    commitFields();
    if (editor_.ready()) editor_.send(R"({"type":"flush"})");
    const std::wstring path = askOpenPath(L"Text or Markdown", L"*.txt;*.md;*.markdown", L"Import comments from a text file");
    if (path.empty()) return;
    std::string bytes;
    if (!readBytes(path, bytes)) { cjui::messageBox(hwnd(), L"Couldn't read that file.", L"Import comments", MB_OK | MB_ICONWARNING); return; }
    const std::string text = textOfFile(bytes);
    namespace rv = studio::review;
    rv::CommentsImport dry;
    rv::importCommentsText(*lib_, rv_.book, text, dry, true);
    if (!dry.added) {
        std::wstring msg = L"Nothing to add.";
        if (dry.already) msg += L"\n\n" + std::to_wstring(dry.already) + (dry.already == 1 ? L" comment is" : L" comments are") + L" already on the same words.";
        for (size_t i = 0; i < dry.notFound.size() && i < 12; ++i) msg += (i ? L"\n   • " : L"\n\nCan't be placed:\n   • ") + w(dry.notFound[i]);
        if (dry.notFound.empty() && !dry.already) msg += L"\n\nA comment starts with a “Comment:” line, then “Chapter:” and “Words:” lines.";
        cjui::messageBox(hwnd(), msg, L"Import comments", MB_OK | MB_ICONINFORMATION);
        return;
    }
    std::wstring q = L"Add " + std::to_wstring(dry.added) + (dry.added == 1 ? L" comment" : L" comments") + L" to “" + w(b->title) + L"”?";
    if (dry.already) q += L"\n\n" + std::to_wstring(dry.already) + L" already there (the same comment on the same words) are left as they are.";
    if (!dry.notFound.empty()) {
        q += L"\n\nNot added, because they can't be placed:";
        for (size_t i = 0; i < dry.notFound.size() && i < 12; ++i) q += L"\n   • " + w(dry.notFound[i]);
        if (dry.notFound.size() > 12) q += L"\n   • and " + std::to_wstring(dry.notFound.size() - 12) + L" more";
    }
    q += L"\n\nUndo afterwards takes them all off again.";
    if (cjui::messageBox(hwnd(), q, L"Import comments", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    auto done = std::make_shared<rv::CommentsImport>();
    rv::importCommentsText(*lib_, rv_.book, text, *done, false);
    if (std::find(done->nodes.begin(), done->nodes.end(), currentNode_) != done->nodes.end() || done->before.count(currentNode_)) sendLoad();
    rv_.allComments = false;
    invalidate();
    flashUndo(L"Added " + std::to_wstring(done->added) + (done->added == 1 ? L" comment." : L" comments."), [this, done] {
        studio::review::undoCommentsImport(*lib_, *done);
        if (done->before.count(currentNode_)) sendLoad();
        invalidate();
    }, 12);
}

// ---------------------------------------------------------------- drawing

void StudioApp::drawSubmissionPage(const Rect& r) {
    const studio::Book* b = lib_->book(pb_.book);
    if (!b) return;
    gfx_.pushClip(r);
    setHitClip(r);
    const float pad = r.w > 900 ? 40 : 28;
    const float cw = std::min(r.w - pad * 2, 760.0f);
    const Rect m{r.x + pad, r.y + 26 - pb_.scroll, cw, 0};
    std::vector<PageTab> tabs;
    for (const Edition* e : lib_->editionsOf(pb_.book)) {
        PageTab tb;
        tb.label = w(e->name.empty() ? std::string(editionKindLabel(e->kind)) : e->name);
        tb.act = [this, eid = e->id] { pb_.submission = false; chooseEdition(eid); };
        tabs.push_back(tb);
    }
    PageTab st;
    st.label = L"Submission";
    st.on = true;
    st.act = [] {};
    tabs.push_back(st);
    float y = m.y + workspaceHeader(m, L"PUBLISHING", w(b->title), "pb:tabs", tabs, L"Publishing tools", [this] {
        std::vector<ToolItem> t;
        t.push_back(ToolItem::item(L"Save the manuscript as Word…", [this] { saveManuscript(pb_.book, false); }));
        t.push_back(ToolItem::item(L"Save the manuscript as a PDF…", [this] { saveManuscript(pb_.book, true); }));
        t.push_back(ToolItem::item(L"Change your details…", [this] { editContactDetails(false); }));
        t.push_back(ToolItem::line());
        t.push_back(ToolItem::item(L"The book's page", [this] { ws_ = Workspace::Library; goTo(View::Book, pb_.book); }));
        return t;
    }, L"Send the book to agents and editors: the manuscript in the standard format, with a query letter and a synopsis.");

    auto label = [&](const std::wstring& t) {
        y += 14;
        gfx_.text(t, {m.x, y, cw, 18}, Font::Label, pal_.inkFaint, {Align::Left, false});
        y += 28;
    };
    auto note = [&](const std::wstring& t, Color c) { y += gfx_.text(t, {m.x, y, cw, 400}, Font::Small, c) + 10; };

    // ---- The manuscript.
    label(L"THE MANUSCRIPT");
    const sub::Contact contact = contactDetails();
    const ts::Source src = sub::manuscriptSource(*lib_, pb_.book, contact);
    int chapters = 0;
    for (const auto& s : src.sections) if (s.kind == NodeKind::Chapter) ++chapters;
    note(L"12 pt and double-spaced, with 1-inch margins and ragged right. Your details and the word count go on a cover page, and “" +
             w(src.surname.empty() ? std::string("Surname") : src.surname) + L" / " + w(b->title) + L" / page” at the top of every other "
             L"page. Each chapter starts a third of the way down a new page, scene breaks print as #, and THE END follows the last chapter.",
         pal_.inkMuted);
    note(std::to_wstring(chapters) + (chapters == 1 ? L" chapter, " : L" chapters, ") + w(src.wordsAbout.empty() ? std::string("no words yet") : src.wordsAbout) +
             L". Front and back matter (a dedication, acknowledgements) is left out; a prologue or epilogue stays.",
         pal_.ink);
    sub::Format f = manuscriptFormat(pb_.book);
    const float lw = 90, segW = std::min(cw - lw, 320.0f);
    gfx_.text(L"Paper", {m.x, y + 6, lw, 22}, Font::Body, pal_.ink, {Align::Left, false});
    segmented("sub:paper", {m.x + lw, y, segW, 34}, {L"A4", L"US Letter"}, f.paper == "letter" ? 1 : 0, [this](int i) {
        sub::Format g = manuscriptFormat(pb_.book);
        g.paper = i == 1 ? "letter" : "a4";
        setManuscriptFormat(pb_.book, g);
    });
    y += 44;
    gfx_.text(L"Typeface", {m.x, y + 6, lw, 22}, Font::Body, pal_.ink, {Align::Left, false});
    segmented("sub:face", {m.x + lw, y, segW, 34}, {L"Times New Roman", L"Courier"}, f.face == "courier" ? 1 : 0, [this](int i) {
        sub::Format g = manuscriptFormat(pb_.book);
        g.face = i == 1 ? "courier" : "serif";
        setManuscriptFormat(pb_.book, g);
    });
    y += 50;
    const bool any = !src.sections.empty();
    float bx = m.x;
    auto action = [&](const std::string& id, const std::wstring& t, std::function<void()> act, bool primary) {
        const float bw = buttonWidth(t) + 28;
        if (any && !pb_.savingPdf) button(id, {bx, y, bw, 36}, t, std::move(act), primary);
        else disabledButton({bx, y, bw, 36}, t);
        bx += bw + 10;
    };
    action("sub:docx", L"Save as Word…", [this] { saveManuscript(pb_.book, false); }, true);
    action("sub:pdf", pb_.savingPdf ? L"Setting the pages…" : L"Save as PDF…", [this] { saveManuscript(pb_.book, true); }, false);
    y += 48;
    note(f.face == "courier" ? L"Courier: Word documents ask for Courier New; the PDF uses Courier Prime."
                             : L"Times New Roman: the PDF uses Liberation Serif, which has the same letter widths, so the pages break the same way.",
         pal_.inkFaint);

    // ---- Your details.
    label(L"YOUR DETAILS");
    if (contact.empty()) note(L"Not given yet. They're asked for the first time you save a manuscript.", pal_.inkFaint);
    else {
        std::wstring lines;
        for (const auto& l : sub::contactLines(contact, b->author)) lines += (lines.empty() ? L"" : L"\n") + w(l);
        y += gfx_.text(lines, {m.x, y, cw, 400}, Font::Body, pal_.ink) + 10;
    }
    bx = m.x;
    {
        const std::wstring t = contact.empty() ? L"Give your details…" : L"Change your details…";
        const float bw = buttonWidth(t) + 28;
        button("sub:contact", {bx, y, bw, 34}, t, [this] { editContactDetails(contactDetails().empty()); });
        y += 44;
    }
    note(L"Kept on this computer only: never in the library, its backups or a shared copy.", pal_.inkFaint);

    // ---- Query letter and synopsis.
    label(L"QUERY LETTER AND SYNOPSIS");
    note(L"Kept with the book, at the bottom of its outline in Writing, and never printed or counted with it. Draft notes in them (advice "
         L"from the template) are left out of what you save or copy.",
         pal_.inkMuted);
    const auto docs = sub::documentsOf(*lib_, pb_.book);
    for (const char* which : {"query", "synopsis"}) {
        const bool query = std::string(which) == "query";
        const ManuscriptNode* doc = nullptr;
        for (const ManuscriptNode* d : docs)
            if ((query && d->title == "Query letter") || (!query && d->title == "Synopsis")) doc = d;
        const Rect row{m.x, y, cw, 92};
        card(row, 12, 0.6f);
        gfx_.text(query ? L"Query letter" : L"Synopsis", {row.x + 18, row.y + 12, cw - 36, 24}, Font::BodyStrong, pal_.ink, {Align::Left, false});
        const std::wstring sub2 = doc ? std::to_wstring(doc->wordCount) + L" words" + (query ? L" (aim for under 400)" : L" (one page is about 500)")
                                      : query ? L"A one-page letter to an agent, started from a template with your book's details."
                                              : L"The whole story in a page or two, started from your chapter summaries in Planning.";
        gfx_.text(sub2, {row.x + 18, row.y + 36, cw - 36, 20}, Font::Small, pal_.inkMuted, {Align::Left, false, true});
        float lx = row.x + 18;
        const float ly = row.y + 60;
        const std::string idp = std::string("sub:") + which;
        if (!doc) {
            lx += linkButton(idp + ":start", lx, ly, query ? L"Start the query letter" : L"Start the synopsis",
                             [this, which] { openSubmissionDocument(pb_.book, which); });
            lx += linkButton(idp + ":import", lx, ly, L"Import a file…", [this, which] { importSubmissionDocument(pb_.book, which); });
        } else {
            const Id did = doc->id;
            lx += linkButton(idp + ":open", lx, ly, L"Open in Writing", [this, which] { openSubmissionDocument(pb_.book, which); });
            lx += linkButton(idp + ":docx", lx, ly, L"Save as Word…", [this, did] { saveSubmissionDocument(did, false); });
            if (!pb_.savingPdf) lx += linkButton(idp + ":pdf", lx, ly, L"Save as PDF…", [this, did] { saveSubmissionDocument(did, true); });
            lx += linkButton(idp + ":copy", lx, ly, L"Copy the text", [this, did] { copySubmissionText(did); });
            lx += linkButton(idp + ":md", lx, ly, L"Save as Markdown…", [this, did] { saveSubmissionMarkdown(did); });
            lx += linkButton(idp + ":import", lx, ly, L"Import a file…", [this, which] { importSubmissionDocument(pb_.book, which); });
        }
        y += row.h + 12;
    }
    if (!pb_.lastExport.empty()) {
        y += 6;
        note(L"Last saved: " + pb_.lastExport, pal_.inkFaint);
    }
    pb_.content = y + pb_.scroll - r.y + 30;
    clearHitClip();
    gfx_.popClip();
}

void StudioApp::drawSubmissionPanel(const Rect& c, float& y) {
    panelHeading(c, y, L"SUBMISSION", true);
    y += gfx_.text(L"Agents' guidelines differ: some ask for the first three chapters, some for the first ten pages or the whole book, and "
                   L"most want them pasted into an email or attached as Word. Check each agent's page before sending.\n\nThe query letter "
                   L"and synopsis are edited in Writing like any chapter; Save as Word or PDF here sets them single-spaced with your name "
                   L"and the title at the top of each page.",
                   {c.x, y, c.w, 600}, Font::Small, pal_.inkMuted) + 14;
}

}  // namespace nrs
