// Writing Studio 0.119: manuscript format, contact details, query letter and synopsis (studio/submission.hpp).
#include "studio/submission.hpp"

#include "studio/document.hpp"
#include "studio/import.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>

namespace studio::submission {

using nlohmann::json;

namespace {

std::string trim(std::string s) {
    while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
    return s.substr(i);
}

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string withCommas(std::int64_t n) {
    std::string d = std::to_string(n < 0 ? -n : n), o;
    for (std::size_t i = 0; i < d.size(); ++i) {
        if (i && (d.size() - i) % 3 == 0) o += ',';
        o += d[i];
    }
    return (n < 0 ? "-" : "") + o;
}

}  // namespace

// ---------------------------------------------------------------- contact

Contact parseContact(const std::string& text) {
    Contact c;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return c;
    auto s = [&](const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : std::string(); };
    c.name = s("name");
    c.address = s("address");
    c.email = s("email");
    c.phone = s("phone");
    c.agent = s("agent");
    return c;
}

std::string contactJson(const Contact& c) {
    return json{{"name", c.name}, {"address", c.address}, {"email", c.email}, {"phone", c.phone}, {"agent", c.agent}}.dump();
}

std::vector<std::string> contactLines(const Contact& c, const std::string& author) {
    std::vector<std::string> out;
    const std::string name = trim(c.name).empty() ? trim(author) : trim(c.name);
    if (!name.empty()) out.push_back(name);
    std::string line;
    for (char ch : c.address + "\n") {
        if (ch == '\n' || ch == '\r' || ch == ',') {
            if (!trim(line).empty()) out.push_back(trim(line));
            line.clear();
        } else line += ch;
    }
    if (!trim(c.phone).empty()) out.push_back(trim(c.phone));
    if (!trim(c.email).empty()) out.push_back(trim(c.email));
    if (!trim(c.agent).empty()) out.push_back("Agent: " + trim(c.agent));
    return out;
}

std::string aboutWords(std::int64_t words) {
    if (words <= 0) return "";
    const std::int64_t step = words < 10000 ? 100 : 1000;
    std::int64_t r = (words + step / 2) / step * step;
    if (r == 0) r = step;
    return "about " + withCommas(r) + " words";
}

std::string surnameOf(const std::string& name) {
    std::string t = trim(name);
    // Leave off a suffix ("Jr.", "III") so the head says the family name.
    for (int pass = 0; pass < 2; ++pass) {
        const std::size_t sp = t.find_last_of(' ');
        if (sp == std::string::npos) return t;
        const std::string last = lower(t.substr(sp + 1));
        if (last == "jr" || last == "jr." || last == "sr" || last == "sr." || last == "ii" || last == "iii" || last == "iv") {
            t = trim(t.substr(0, sp));
            if (!t.empty() && t.back() == ',') t.pop_back();
            continue;
        }
        return t.substr(sp + 1);
    }
    return t;
}

// ---------------------------------------------------------------- format

Format parseFormat(const std::string& text) {
    Format f;
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return f;
    if (j.contains("paper") && j["paper"].is_string() && (j["paper"] == "a4" || j["paper"] == "letter")) f.paper = j["paper"];
    if (j.contains("face") && j["face"].is_string() && (j["face"] == "serif" || j["face"] == "courier")) f.face = j["face"];
    return f;
}

std::string formatJson(const Format& f) { return json{{"paper", f.paper}, {"face", f.face}}.dump(); }

typeset::Design manuscriptDesign(const Format& f, bool cover) {
    typeset::Design d;
    d.manuscript = true;
    d.trim = f.paper == "letter" ? "8.5x11in" : "a4";
    d.font = f.face == "courier" ? "courier-prime" : "liberation-serif";
    d.fontSize = 12;
    d.leading = f.doubleSpaced ? 24 : 14;
    d.marginTop = d.marginBottom = d.marginInside = d.marginOutside = 1.0;
    d.indentEm = 3.0;   // half an inch at 12 pt
    d.justify = false;
    d.hyphenate = false;
    d.titlePage = cover;
    d.copyrightPage = false;
    d.contents = false;
    d.leadIn = false;
    d.dropCap = false;
    d.chapterStyle = "number";
    d.frontRoman = false;
    d.chaptersOnRecto = false;
    d.runningHeads = true;
    // A third of the way down the text block: 648 pt of text on A4 or Letter is 27 double-spaced lines.
    d.chapterSinkLines = !cover ? 0 : f.doubleSpaced ? 8 : 14;   // a document on its own starts at the top
    d.sceneBreak = "#";
    d.sceneBreakBlob.clear();
    d.chapterDates = false;
    d.povIcon = false;
    d.povBreaks = false;
    return d;
}

std::string wordFontName(const Format& f) { return f.face == "courier" ? "Courier New" : "Times New Roman"; }

// ---------------------------------------------------------------- sources

typeset::Source manuscriptSource(const Library& lib, const Id& bookId, const Contact& contact) {
    typeset::Source s = typeset::snapshot(lib, bookId);
    // Front and back matter stays out, but for parts of the story itself.
    std::vector<typeset::Source::Section> kept;
    bool skipping = false;
    std::int64_t words = 0;
    for (auto& sec : s.sections) {
        if (sec.kind != NodeKind::Scene) {
            skipping = false;
            if (sec.kind == NodeKind::Chapter && sec.matter != 0) {
                const std::string t = lower(sec.title);
                skipping = t.find("prologue") == std::string::npos && t.find("epilogue") == std::string::npos &&
                           t.find("interlude") == std::string::npos;
            }
        }
        if (skipping) continue;
        words += sec.words;
        kept.push_back(std::move(sec));
    }
    s.sections = std::move(kept);
    s.contact = contactLines(contact, s.author);
    s.surname = surnameOf(s.author.empty() ? contact.name : s.author);
    s.wordsAbout = aboutWords(words);
    return s;
}

typeset::Source documentSource(const Library& lib, const Id& docId, const Contact& contact) {
    typeset::Source s;
    const ManuscriptNode* n = lib.node(docId);
    if (!n) return s;
    const Book* b = lib.book(n->bookId);
    s.id = n->bookId;
    if (b) {
        s.title = b->title;
        s.author = !b->penName.empty() ? b->penName : b->author;
        s.language = b->language;
    }
    s.surname = surnameOf(s.author.empty() ? contact.name : s.author);
    typeset::Source::Section sec;
    sec.kind = NodeKind::Chapter;
    sec.matter = 1;   // never numbered
    sec.title = lower(n->title).find("query") != std::string::npos ? std::string() : n->title;   // a letter has no heading
    sec.content = doc::withoutDraftNotes(lib.nodeContent(docId));
    sec.words = doc::wordCount(sec.content);
    s.sections.push_back(std::move(sec));
    return s;
}

// ---------------------------------------------------------------- documents

bool isSubmissionDocument(const ManuscriptNode& n) { return n.parentId == kParent; }

std::vector<const ManuscriptNode*> documentsOf(const Library& lib, const Id& bookId) { return lib.childrenOf(bookId, kParent); }

Id ensureDocument(Library& lib, const Id& bookId, const std::string& which, const Contact& contact) {
    if (!lib.book(bookId)) return {};
    const bool query = which == "query";
    const std::string title = query ? "Query letter" : "Synopsis";
    for (const ManuscriptNode* n : documentsOf(lib, bookId))
        if (lower(n->title) == lower(title)) return n->id;
    const Id id = lib.createNode(bookId, kParent, NodeKind::Chapter, title);
    if (id.empty()) return {};
    lib.saveNodeContent(id, query ? queryLetterTemplate(lib, bookId, contact) : synopsisTemplate(lib, bookId));
    return id;
}

std::string queryLetterTemplate(const Library& lib, const Id& bookId, const Contact& contact) {
    const Book* b = lib.book(bookId);
    doc::Builder d;
    auto note = [&](const std::string& t) { d.paragraph("draft"); d.text(t); };
    auto para = [&](const std::string& t, const std::string& style = "first") { d.paragraph(style); d.text(t); };
    note("A query letter fits on one page: the agent's name, a hook, a short pitch, the book's details, a few lines about you, and "
         "thanks. Replace the words in [brackets]. Notes like this one are draft notes: they're never saved into the Word "
         "document or the PDF.");
    para("Dear [the agent's name],");
    note("Why this agent: a book they represent, or something they've asked for. One sentence is enough.");
    para("[The hook: who your main character is, what they want, and what stands in their way, in two or three sentences.]");
    note("The pitch: 150 to 250 words in the present tense. End on the choice your character faces or what they stand to lose, "
         "not on how the book ends (the synopsis tells that).");
    para("[The pitch.]");
    std::string details = b ? (b->title.empty() ? std::string("[Title]") : b->title) : std::string("[Title]");
    std::string genre = b && !b->genre.empty() ? lower(b->genre) : std::string("[genre]");
    const std::string about = b ? aboutWords(lib.bookWordCount(bookId)) : std::string();
    details += ", a " + genre + " novel, is complete at " + (about.empty() ? std::string("[about 80,000 words]") : about) + ".";
    para(details + " [It will appeal to readers of two recent books in the same genre.]");
    note("Comparable titles: two books from the last three to five years that your readers will also enjoy, not the biggest "
         "names in the genre.");
    para("[About you: anything that makes you the person to write this book, and any writing credits. Two or three sentences.]");
    para("Thank you for your time and consideration. As your guidelines ask, [the first three chapters and a synopsis are "
         "attached / pasted below].");
    para("Yours sincerely,");
    const std::string name = trim(contact.name).empty() ? (b ? (!b->penName.empty() ? b->penName : b->author) : std::string()) : trim(contact.name);
    para(name.empty() ? std::string("[Your name]") : name);
    if (!trim(contact.email).empty()) para(trim(contact.email));
    if (!trim(contact.phone).empty()) para(trim(contact.phone));
    return d.toJson();
}

std::string synopsisTemplate(const Library& lib, const Id& bookId) {
    doc::Builder d;
    auto note = [&](const std::string& t) { d.paragraph("draft"); d.text(t); };
    note("A synopsis tells the whole story, ending included, in the present tense and the third person. Agents usually ask for one "
         "page (about 500 words) or two. Write a character's name in capitals the first time it appears. Notes like this one are "
         "draft notes: they're never saved into the Word document or the PDF.");
    note("Cover these turns: the main character and their world, and what they want; what sets the story going; what goes wrong, "
         "and the turn at the middle; the crisis and the climax; and how it ends, and how the character has changed.");
    std::vector<std::string> summaries;
    for (const ManuscriptNode* n : lib.manuscriptOf(bookId))
        if (n->kind != NodeKind::Part && !trim(n->synopsis).empty()) summaries.push_back(trim(n->synopsis));
    if (summaries.empty()) {
        d.paragraph("first");
        d.text("[The beginning: who the story is about, their world, and what they want.]");
        for (const char* t : {"[What sets the story going.]", "[What goes wrong, and the turn at the middle.]", "[The crisis and the climax.]",
                              "[How it ends, and how the main character has changed.]"}) {
            d.paragraph("body");
            d.text(t);
        }
    } else {
        note("Below: each chapter's summary from Planning, in order, as a first draft. Cut it down to the turns that matter and join it "
             "into a story.");
        bool first = true;
        for (const auto& t : summaries) {
            d.paragraph(first ? "first" : "body");
            d.text(t);
            first = false;
        }
    }
    return d.toJson();
}

// ---------------------------------------------------------------- files (0.122)

namespace {

std::string inlineMarkdown(const json& content) {
    std::string out;
    if (!content.is_array()) return out;
    for (const json& n : content) {
        const std::string t = n.value("type", "");
        if (t == "hard_break") { out += "  \n"; continue; }
        if (t != "text") continue;
        std::string text = n.value("text", "");
        // Characters Markdown would read as marks.
        std::string esc;
        for (char c : text) {
            if (c == '*' || c == '_' || c == '\\' || c == '`') esc += '\\';
            esc += c;
        }
        bool em = false, strong = false;
        std::string inner;   // inner text (0.139): *words*{.thought}, which the Studio's Markdown import reads back
        if (n.contains("marks") && n["marks"].is_array())
            for (const json& m : n["marks"]) {
                const std::string mt = m.value("type", "");
                if (mt == "em" || mt == "italic") em = true;
                if (mt == "strong" || mt == "bold") strong = true;
                if (mt == "inner" && m.contains("attrs") && m["attrs"].is_object()) inner = m["attrs"].value("style", "");
            }
        if (!inner.empty()) {
            size_t a = 0, b = esc.size();
            while (a < b && esc[a] == ' ') ++a;
            while (b > a && esc[b - 1] == ' ') --b;
            if (a == b) { out += esc; continue; }
            out += esc.substr(0, a) + "*" + esc.substr(a, b - a) + "*{." + inner + "}" + esc.substr(b);
            continue;
        }
        // Spaces stay outside the marks, as Markdown needs.
        size_t a = 0, b = esc.size();
        while (a < b && esc[a] == ' ') ++a;
        while (b > a && esc[b - 1] == ' ') --b;
        const std::string mark = std::string(strong ? "**" : "") + (em ? "*" : "");
        std::string closing(mark.rbegin(), mark.rend());
        out += a == b || mark.empty() ? esc : esc.substr(0, a) + mark + esc.substr(a, b - a) + closing + esc.substr(b);
    }
    return out;
}

void blocksMarkdown(const json& content, std::string& out, const std::string& prefix) {
    if (!content.is_array()) return;
    for (const json& b : content) {
        const std::string t = b.value("type", "");
        if (t == "paragraph") out += prefix + inlineMarkdown(b.value("content", json::array())) + "\n" + prefix + "\n";
        else if (t == "heading") {
            const int level = std::clamp(b.contains("attrs") && b["attrs"].is_object() ? b["attrs"].value("level", 1) : 1, 1, 5);
            out += prefix + std::string((size_t)level + 1, '#') + " " + inlineMarkdown(b.value("content", json::array())) + "\n" + prefix + "\n";
        } else if (t == "scene_break") out += prefix + "* * *\n" + prefix + "\n";
        else if (t == "blockquote") blocksMarkdown(b.value("content", json::array()), out, prefix + "> ");
        else if (t == "bullet_list" || t == "ordered_list") {
            int k = 0;
            for (const json& item : b.value("content", json::array())) {
                std::string inner;
                blocksMarkdown(item.value("content", json::array()), inner, "");
                while (!inner.empty() && inner.back() == '\n') inner.pop_back();
                out += prefix + (t == "ordered_list" ? std::to_string(++k) + ". " : std::string("- ")) + inner + "\n";
            }
            out += prefix + "\n";
        } else if (b.contains("content")) blocksMarkdown(b["content"], out, prefix);
    }
}

}  // namespace

std::string documentMarkdown(const std::string& docJson) {
    const json d = json::parse(doc::withoutDraftNotes(docJson), nullptr, false);
    std::string out;
    if (d.is_object()) blocksMarkdown(d.value("content", json::array()), out, "");
    while (out.size() >= 2 && out[out.size() - 1] == '\n' && out[out.size() - 2] == '\n') out.pop_back();
    return out;
}

std::string documentAsMarkdown(const Library& lib, const Id& docId) {
    const ManuscriptNode* n = lib.node(docId);
    if (!n) return {};
    const Book* b = lib.book(n->bookId);
    std::string head = "# " + n->title;
    if (b && !b->title.empty()) head += ": " + b->title;
    return head + "\n\n" + documentMarkdown(lib.nodeContent(docId));
}

DocumentImport importDocument(Library& lib, const Id& bookId, const std::string& which, const std::string& bytes, const std::string& fileName,
                              const Contact& contact) {
    DocumentImport r;
    const size_t dot = fileName.find_last_of('.');
    const std::string ext = dot == std::string::npos ? std::string() : lower(fileName.substr(dot));
    import::Plan plan;
    if (ext == ".docx") plan = import::readDocx(bytes, fileName);
    else if (ext == ".md" || ext == ".markdown" || ext == ".txt" || ext == ".text") plan = import::readText(bytes, fileName, ext != ".txt" && ext != ".text");
    else { r.error = "Choose a Word document (.docx), a Markdown file (.md) or a text file (.txt)."; return r; }
    if (!plan.ok) { r.error = plan.error.empty() ? std::string("That file couldn't be read.") : plan.error; return r; }
    const std::string title = which == "query" ? "Query letter" : "Synopsis";
    const Book* book = lib.book(bookId);
    auto plainTitle = [&](const std::string& t) {
        const std::string k = lower(trim(t));
        return k.empty() || k == lower(title) || k == "query" || k == "synopsis" || (book && (k == lower(book->title) || k.find(lower(title)) != std::string::npos));
    };
    // Every section of the file, one after another; a section's title as a heading unless it only names the document.
    json merged = json::array();
    for (const import::Section& s : plan.sections) {
        if (!s.include) continue;
        json d = json::parse(s.content, nullptr, false);
        if (!d.is_object() || !d.contains("content") || !d["content"].is_array()) continue;
        json content = d["content"];
        // A heading at the top that only names the document ("# Synopsis: The Lantern") goes.
        if (!content.empty() && content[0].value("type", "") == "heading") {
            std::string h;
            for (const json& t : content[0].value("content", json::array())) h += t.value("text", "");
            if (plainTitle(h) || lower(h).find(lower(title)) != std::string::npos) content.erase(content.begin());
        }
        if (!plainTitle(s.title) && plan.sections.size() > 1)
            merged.push_back({{"type", "heading"}, {"attrs", {{"level", 1}}}, {"content", json::array({json{{"type", "text"}, {"text", s.title}}})}});
        for (json& b : content) merged.push_back(std::move(b));
    }
    if (merged.empty()) { r.error = "There's no text in that file."; return r; }
    r.docId = ensureDocument(lib, bookId, which, contact);
    if (r.docId.empty()) { r.error = "The book isn't there any more."; return r; }
    r.before = lib.nodeContent(r.docId);
    const std::string next = doc::sanitise(json{{"type", "doc"}, {"content", merged}}.dump());
    if (!lib.restoreNodeText(r.docId, next)) { r.error = lib.lastError(); return r; }
    r.words = doc::wordCount(next);
    r.ok = true;
    return r;
}

}  // namespace studio::submission
