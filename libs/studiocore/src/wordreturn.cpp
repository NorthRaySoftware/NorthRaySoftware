// Writing Studio 0.120: the Word round trip (studio/wordreturn.hpp).
#include "studio/wordreturn.hpp"

#include "importutil.hpp"
#include "markup.hpp"
#include "studio/review.hpp"
#include "studio/typeset.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <functional>
#include <optional>
#include <set>
#include <cctype>
#include <map>
#include <random>

namespace studio::wordreturn {

using nlohmann::json;
using import::detail::Zip;
using markup::Token;

namespace {

std::string newId(int digits) {
    static std::mt19937_64 rng{std::random_device{}()};
    const char* hex = "0123456789abcdef";
    std::string out;
    for (int i = 0; i < digits; ++i) out += hex[rng() & 15];
    return out;
}

// Lower-case letters and digits, one space between words; curly quotes and punctuation dropped.
std::string key(const std::string& s) {
    std::string o;
    bool space = false;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (std::isalnum(c)) {
            if (space && !o.empty()) o += ' ';
            space = false;
            o += (char)std::tolower(c);
        } else if (c >= 0x80) {
            // Keep letters outside ASCII as they are (whole UTF-8 sequences), but drop typographic punctuation (E2 80 xx).
            size_t len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
            if (c == 0xE2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0x80) { space = true; i += len - 1; continue; }
            if (space && !o.empty()) o += ' ';
            space = false;
            o += s.substr(i, len);
            i += len - 1;
        } else space = true;
    }
    return o;
}

// The last `n` bytes of `s` (or the first), not cutting a UTF-8 character.
std::string tail(const std::string& s, size_t n) {
    if (s.size() <= n) return s;
    size_t at = s.size() - n;
    while (at < s.size() && ((unsigned char)s[at] & 0xC0) == 0x80) ++at;
    return s.substr(at);
}
std::string head(const std::string& s, size_t n) {
    if (s.size() <= n) return s;
    size_t at = n;
    while (at > 0 && ((unsigned char)s[at] & 0xC0) == 0x80) --at;
    return s.substr(0, at);
}

// ---------------------------------------------------------------- reading the file

struct Seg {
    int kind = 0;   // 0 as it was, 1 inserted, 2 deleted
    std::string text, author, date;
};
struct Para {
    std::string style;
    bool bodyText = false;   // its own outline level says it isn't a heading (Word's "Contents" heading: level 9)
    std::vector<Seg> segs;
    std::string original() const {   // the text as it was before the editor's changes
        std::string o;
        for (auto& s : segs) if (s.kind != 1) o += s.text;
        return o;
    }
    std::string finalText() const {
        std::string o;
        for (auto& s : segs) if (s.kind != 2) o += s.text;
        return o;
    }
};
struct Mark { size_t para = 0, at = 0; };   // a comment range end: paragraph, byte offset in its original text
struct WordComment {
    std::string author, text;
    bool hasStart = false, hasEnd = false;
    Mark start, end;
};

struct Parsed {
    std::vector<Para> paras;
    std::map<std::string, WordComment> comments;
};

Parsed parse(const std::string& documentXml, const std::string& commentsXml) {
    Parsed p;
    const std::vector<Token> toks = markup::tokenize(documentXml);
    int ins = 0, del = 0;
    std::string insAuthor, insDate, delAuthor, delDate;
    bool inPara = false, inText = false, inPPr = false, inRPr = false;
    auto here = [&]() -> Mark { return {p.paras.empty() ? 0 : p.paras.size() - 1, p.paras.empty() ? 0 : p.paras.back().original().size()}; };
    auto add = [&](int kind, const std::string& text) {
        if (!inPara || text.empty()) return;
        auto& segs = p.paras.back().segs;
        const std::string a = kind == 1 ? insAuthor : kind == 2 ? delAuthor : std::string();
        const std::string d = kind == 1 ? insDate : kind == 2 ? delDate : std::string();
        if (!segs.empty() && segs.back().kind == kind && segs.back().author == a) segs.back().text += text;
        else segs.push_back({kind, text, a, d});
    };
    for (const Token& t : toks) {
        const std::string n = t.name;
        if (t.kind == Token::Start) {
            if (n == "w:p") {
                p.paras.push_back({});
                inPara = true;
                if (t.selfClosing) inPara = false;
            } else if (n == "w:ppr" && !t.selfClosing) inPPr = true;
            else if (n == "w:rpr" && !t.selfClosing) inRPr = true;
            else if (n == "w:pstyle" && inPPr && inPara) p.paras.back().style = t.attr("w:val");
            else if (n == "w:outlinelvl" && inPPr && inPara && !inRPr) p.paras.back().bodyText = t.attr("w:val") == "9";
            else if ((n == "w:ins" || n == "w:moveto") && !t.selfClosing && !inRPr) { ++ins; insAuthor = t.attr("w:author"); insDate = t.attr("w:date"); }
            else if ((n == "w:del" || n == "w:movefrom") && !t.selfClosing && !inRPr) { ++del; delAuthor = t.attr("w:author"); delDate = t.attr("w:date"); }
            else if ((n == "w:t" || n == "w:deltext") && !t.selfClosing) inText = true;
            else if (n == "w:tab") add(del ? 2 : ins ? 1 : 0, "\t");
            else if (n == "w:br" && t.attr("w:type").empty()) add(del ? 2 : ins ? 1 : 0, "\n");
            else if (n == "w:nobreakhyphen") add(del ? 2 : ins ? 1 : 0, "-");
            else if (n == "w:commentrangestart") {
                auto& c = p.comments[t.attr("w:id")];
                c.hasStart = true;
                c.start = here();
            } else if (n == "w:commentrangeend") {
                auto& c = p.comments[t.attr("w:id")];
                c.hasEnd = true;
                c.end = here();
            } else if (n == "w:commentreference") {
                auto& c = p.comments[t.attr("w:id")];
                if (!c.hasStart) { c.hasStart = true; c.start = here(); }
                if (!c.hasEnd) { c.hasEnd = true; c.end = here(); }
            }
        } else if (t.kind == Token::End) {
            if (n == "w:p") inPara = false;
            else if (n == "w:ppr") inPPr = false;
            else if (n == "w:rpr") inRPr = false;
            else if ((n == "w:ins" || n == "w:moveto") && ins > 0) --ins;
            else if ((n == "w:del" || n == "w:movefrom") && del > 0) --del;
            else if (n == "w:t" || n == "w:deltext") inText = false;
        } else if (inText) {
            add(del ? 2 : ins ? 1 : 0, t.text);
        }
    }
    // The comments' words.
    const std::vector<Token> ct = markup::tokenize(commentsXml);
    std::string cur;
    bool inC = false, inT = false, firstPara = true;
    for (const Token& t : ct) {
        if (t.kind == Token::Start && t.name == "w:comment") {
            cur = t.attr("w:id");
            inC = true;
            firstPara = true;
            p.comments[cur].author = t.attr("w:author");
        } else if (t.kind == Token::End && t.name == "w:comment") inC = false;
        else if (inC && t.kind == Token::Start && t.name == "w:p" && !t.selfClosing) {
            if (!firstPara) p.comments[cur].text += "\n";
            firstPara = false;
        } else if (inC && t.kind == Token::Start && t.name == "w:t" && !t.selfClosing) inT = true;
        else if (t.kind == Token::End && t.name == "w:t") inT = false;
        else if (inC && inT && t.kind == Token::Text) p.comments[cur].text += t.text;
    }
    return p;
}

// The styles whose paragraphs are chapter headings: outline level 0 (Heading 1 and the Studio's own), and the
// Studio's manuscript chapter lines.
std::map<std::string, int> headingStyles(const std::string& stylesXml) {
    std::map<std::string, int> out{{"Heading1", 1}, {"MsHeading", 1}, {"MsChapter", 2}, {"ChapterNumber", 2}, {"ChapterNumeral", 2}};
    const std::vector<Token> toks = markup::tokenize(stylesXml);
    std::string id;
    for (const Token& t : toks) {
        if (t.kind == Token::Start && t.name == "w:style") id = t.attr("w:styleid");
        else if (t.kind == Token::Start && t.name == "w:outlinelvl" && !id.empty() && t.attr("w:val") == "0" && !out.count(id)) out[id] = 1;
        else if (t.kind == Token::Start && t.name == "w:name" && !id.empty()) {
            const std::string nm = key(t.attr("w:val"));
            if (nm == "heading 1" && !out.count(id)) out[id] = 1;
        }
    }
    return out;
}

// ---------------------------------------------------------------- editing a document

struct Inline { json* node; size_t a, b; bool text; };

// Each text block (paragraph or heading) in reading order.
void textBlocks(json& arr, std::vector<std::pair<json*, size_t>>& out, json* parent = nullptr) {
    if (!arr.is_array()) return;
    for (size_t i = 0; i < arr.size(); ++i) {
        json& b = arr[i];
        const std::string t = b.value("type", "");
        if (t == "paragraph" || t == "heading") out.push_back({&arr, i});
        else if (b.contains("content")) textBlocks(b["content"], out, &b);
    }
    (void)parent;
}

std::string blockText(json& block, std::vector<Inline>* map = nullptr) {
    std::string s;
    if (!block.contains("content") || !block["content"].is_array()) return s;
    for (json& n : block["content"]) {
        const std::string t = n.value("type", "");
        const size_t a = s.size();
        if (t == "text") s += n.value("text", "");
        else if (t == "hard_break") s += "\n";
        if (map) map->push_back({&n, a, s.size(), t == "text"});
    }
    return s;
}

// Finds where the change goes in one block's text: the byte offset of `removed` (or of the insertion point).
std::optional<size_t> locate(const std::string& s, const Change& c) {
    auto first = [&](const std::string& needle, size_t lead) -> std::optional<size_t> {
        if (needle.empty()) return std::nullopt;
        const size_t at = s.find(needle);
        if (at == std::string::npos) return std::nullopt;
        return at + lead;
    };
    if (auto a = first(c.before + c.removed + c.after, c.before.size())) return a;
    if (!c.removed.empty()) {
        if (auto a = first(c.removed + c.after, 0); a && !c.after.empty()) return a;
        if (auto a = first(c.before + c.removed, c.before.size()); a && !c.before.empty()) return a;
    }
    // At the very start or end of a paragraph.
    if (c.before.empty() && !c.after.empty() && s.compare(0, c.removed.size() + c.after.size(), c.removed + c.after) == 0) return size_t(0);
    if (c.after.empty() && !c.before.empty() && s.size() >= c.before.size() + c.removed.size() &&
        s.compare(s.size() - c.before.size() - c.removed.size(), std::string::npos, c.before + c.removed) == 0)
        return s.size() - c.removed.size();
    return std::nullopt;
}

}  // namespace

bool titlesMatch(const std::string& heading, const std::string& chapterTitle) {
    const std::string h = key(heading), t = key(chapterTitle);
    if (h.empty()) return false;
    if (h == t) return true;
    const typeset::ChapterTitle hp = typeset::chapterTitleParts(heading), tp = typeset::chapterTitleParts(chapterTitle);
    if (!tp.rest.empty() && key(tp.rest) == h) return true;
    if (!hp.rest.empty() && key(hp.rest) == t) return true;
    if (!hp.special && !tp.special && hp.number && hp.number == tp.number && key(hp.rest) == key(tp.rest)) return true;
    return false;
}

// ---------------------------------------------------------------- the list

std::vector<Change> pending(const Library& lib, const Id& bookId) {
    std::vector<Change> out;
    const json j = json::parse(lib.setting("wordchanges:" + bookId), nullptr, false);
    if (!j.is_array()) return out;
    for (const json& c : j) {
        if (!c.is_object()) continue;
        Change x;
        x.id = c.value("id", "");
        x.nodeId = c.value("node", "");
        x.chapter = c.value("chapter", "");
        x.removed = c.value("removed", "");
        x.added = c.value("added", "");
        x.before = c.value("before", "");
        x.after = c.value("after", "");
        x.author = c.value("author", "");
        x.date = c.value("date", "");
        x.paragraph = c.value("paragraph", 0);
        if (!x.id.empty()) out.push_back(std::move(x));
    }
    return out;
}

bool setPending(Library& lib, const Id& bookId, const std::vector<Change>& changes) {
    json j = json::array();
    for (const Change& c : changes)
        j.push_back({{"id", c.id}, {"node", c.nodeId}, {"chapter", c.chapter}, {"removed", c.removed}, {"added", c.added}, {"before", c.before},
                     {"after", c.after}, {"author", c.author}, {"date", c.date}, {"paragraph", c.paragraph}});
    return lib.setSetting("wordchanges:" + bookId, changes.empty() ? std::string() : j.dump());
}

// ---------------------------------------------------------------- applying

bool apply(std::string& docJson, const Change& c) {
    json doc = json::parse(docJson, nullptr, false);
    if (!doc.is_object() || !doc.contains("content")) return false;
    std::vector<std::pair<json*, size_t>> blocks;
    textBlocks(doc["content"], blocks);
    if (c.paragraph == 1) {
        // A new paragraph after the one ending in `before` (or first, when there's no `before`).
        for (auto& [arr, i] : blocks) {
            const std::string s = blockText((*arr)[i]);
            if (!c.before.empty() && (s.size() < c.before.size() || s.compare(s.size() - c.before.size(), std::string::npos, c.before) != 0)) continue;
            json para = {{"type", "paragraph"}, {"attrs", {{"style", "body"}}}, {"content", json::array({json{{"type", "text"}, {"text", c.added}}})}};
            arr->insert(arr->begin() + (std::ptrdiff_t)(c.before.empty() ? i : i + 1), para);
            docJson = doc.dump();
            return true;
        }
        return false;
    }
    if (c.paragraph == 2) {
        // The paragraph whose text is `removed`, taken out.
        for (auto& [arr, i] : blocks) {
            if (blockText((*arr)[i]) != c.removed) continue;
            arr->erase(arr->begin() + (std::ptrdiff_t)i);
            if (doc["content"].empty()) doc["content"] = json::array({json{{"type", "paragraph"}}});
            docJson = doc.dump();
            return true;
        }
        return false;
    }
    for (auto& [arr, i] : blocks) {
        json& block = (*arr)[i];
        std::vector<Inline> map;
        const std::string s = blockText(block, &map);
        const auto at = locate(s, c);
        if (!at) continue;
        const size_t start = *at, end = start + c.removed.size();
        // The text node the new words go in: the one the change starts in, else the one ending there.
        int chosen = -1;
        for (size_t k = 0; k < map.size(); ++k)
            if (map[k].text && map[k].a <= start && start < map[k].b) { chosen = (int)k; break; }
        if (chosen < 0)
            for (size_t k = map.size(); k-- > 0;)
                if (map[k].text && map[k].b <= start) { chosen = (int)k; break; }
        if (chosen < 0 && !map.empty() && !c.added.empty()) {   // an empty paragraph: a text node of its own
            block["content"].insert(block["content"].begin(), json{{"type", "text"}, {"text", c.added}});
            docJson = doc.dump();
            return true;
        }
        for (size_t k = 0; k < map.size(); ++k) {
            if (!map[k].text) continue;
            const Inline& in = map[k];
            const std::string old = (*in.node).value("text", "");
            std::string nt;
            const size_t keepTo = std::min(in.b, std::max(in.a, start)), keepFrom = std::max(in.a, std::min(in.b, end));
            nt += old.substr(0, keepTo - in.a);
            if ((int)k == chosen) nt += c.added;
            nt += old.substr(keepFrom - in.a);
            (*in.node)["text"] = nt;
        }
        if (chosen < 0 && !c.added.empty()) return false;
        // Hard breaks inside the removed words go too; empty text nodes are dropped.
        json kept = json::array();
        for (size_t k = 0; k < map.size(); ++k) {
            const Inline& in = map[k];
            if (in.text && (*in.node).value("text", "").empty()) continue;
            if (!in.text && in.b > in.a && in.a >= start && in.b <= end) continue;
            kept.push_back(*in.node);
        }
        block["content"] = kept;
        if (block["content"].empty()) block.erase("content");
        docJson = doc.dump();
        return true;
    }
    return false;
}

bool accept(Library& lib, const Id& bookId, const std::string& changeId) {
    auto list = pending(lib, bookId);
    auto it = std::find_if(list.begin(), list.end(), [&](const Change& c) { return c.id == changeId; });
    if (it == list.end()) return false;
    // The chapter, then any scene pages in it.
    std::vector<Id> where{it->nodeId};
    std::function<void(const Id&)> kids = [&](const Id& id) {
        for (const ManuscriptNode* n : lib.childrenOf(bookId, id)) { where.push_back(n->id); kids(n->id); }
    };
    if (lib.node(it->nodeId)) kids(it->nodeId);
    for (const Id& id : where) {
        if (!lib.node(id)) continue;
        std::string doc = lib.nodeContent(id);
        if (!wordreturn::apply(doc, *it)) continue;
        if (!lib.restoreNodeText(id, doc)) return false;   // keeps the text before as a version
        list.erase(it);
        setPending(lib, bookId, list);
        return true;
    }
    return false;
}

bool reject(Library& lib, const Id& bookId, const std::string& changeId) {
    auto list = pending(lib, bookId);
    const auto before = list.size();
    list.erase(std::remove_if(list.begin(), list.end(), [&](const Change& c) { return c.id == changeId; }), list.end());
    return list.size() != before && setPending(lib, bookId, list);
}

// ---------------------------------------------------------------- importing

Report importWord(Library& lib, const Id& bookId, const std::string& bytes) {
    Report r;
    if (!lib.book(bookId)) { r.error = "No such book."; return r; }
    Zip zip;
    std::string err, documentXml, commentsXml, stylesXml;
    if (!zip.open(bytes, import::Limits{}, err)) { r.error = "This Word file is damaged or isn't really a Word file."; return r; }
    if (zip.has("EncryptionInfo") || zip.has("EncryptedPackage")) { r.error = "This Word document is password-protected. Remove the password in Word and try again."; return r; }
    if (!zip.read("word/document.xml", documentXml, err)) { r.error = "This doesn't look like a Word document (it has no word/document.xml)."; return r; }
    if (zip.has("word/comments.xml")) zip.read("word/comments.xml", commentsXml, err);
    if (zip.has("word/styles.xml")) zip.read("word/styles.xml", stylesXml, err);
    const Parsed p = parse(documentXml, commentsXml);
    const auto heads = headingStyles(stylesXml);

    // Which chapter each paragraph belongs to.
    std::vector<const ManuscriptNode*> chapters;
    for (const ManuscriptNode* n : lib.manuscriptOf(bookId)) if (n->kind == NodeKind::Chapter) chapters.push_back(n);
    std::vector<bool> used(chapters.size(), false);
    std::vector<const ManuscriptNode*> owner(p.paras.size(), nullptr);
    std::vector<bool> isHeading(p.paras.size(), false);
    const ManuscriptNode* cur = nullptr;
    auto match = [&](const std::string& h) -> const ManuscriptNode* {
        for (int pass = 0; pass < 2; ++pass)   // a chapter not matched yet first, so two chapters of one name go in order
            for (size_t i = 0; i < chapters.size(); ++i)
                if ((pass == 1 || !used[i]) && titlesMatch(h, chapters[i]->title)) { used[i] = true; return chapters[i]; }
        return nullptr;
    };
    for (size_t i = 0; i < p.paras.size(); ++i) {
        const auto hs = heads.find(p.paras[i].style);
        const std::string text = p.paras[i].finalText();
        if (hs != heads.end() && !p.paras[i].bodyText && !key(text).empty()) {
            isHeading[i] = true;
            if (hs->second == 2) {
                // "Chapter One" on a line of its own: the title, if any, is the next heading.
                const bool titled = i + 1 < p.paras.size() && heads.count(p.paras[i + 1].style) && heads.at(p.paras[i + 1].style) == 1 &&
                                    !key(p.paras[i + 1].finalText()).empty();
                if (titled) {
                    isHeading[i + 1] = true;
                    const std::string both = text + ": " + p.paras[i + 1].finalText();
                    const ManuscriptNode* m = match(both);
                    if (!m) m = match(p.paras[i + 1].finalText());
                    if (!m) r.unmatched.push_back(p.paras[i + 1].finalText());
                    cur = m;
                    owner[i] = owner[i + 1] = cur;
                    ++i;
                    continue;
                }
            }
            cur = match(text);
            if (!cur) r.unmatched.push_back(text);
            owner[i] = cur;
            continue;
        }
        owner[i] = cur;
    }
    std::set<Id> matched;
    for (auto* n : owner) if (n) matched.insert(n->id);
    r.chapters = (int)matched.size();
    if (matched.empty()) {
        r.error = "None of the file's chapter headings match this book's chapters. It needs the chapters' titles as headings (Heading 1), as "
                  "Save as Word and the manuscript format make them.";
        return r;
    }
    auto noteAuthor = [&](const std::string& a) {
        const std::string n = a.empty() ? std::string("The editor") : a;
        if (std::find(r.authors.begin(), r.authors.end(), n) == r.authors.end()) r.authors.push_back(n);
    };
    auto inBook = [&](const Id& chapter) {   // the chapter and its scene pages, for finding words
        std::vector<Id> where{chapter};
        std::function<void(const Id&)> kids = [&](const Id& id) {
            for (const ManuscriptNode* n : lib.childrenOf(bookId, id)) { where.push_back(n->id); kids(n->id); }
        };
        kids(chapter);
        return where;
    };

    // Comments: on the words they were made on (within the paragraph they start in).
    for (const auto& [cid, c] : p.comments) {
        if (!c.hasStart || c.start.para >= p.paras.size() || c.text.empty()) continue;
        const ManuscriptNode* n = owner[c.start.para];
        if (!n) continue;
        const std::string orig = p.paras[c.start.para].original();
        const size_t a = std::min(c.start.at, orig.size());
        const size_t b = c.hasEnd && c.end.para == c.start.para ? std::min(std::max(c.end.at, a), orig.size()) : orig.size();
        const std::string quote = isHeading[c.start.para] ? std::string() : orig.substr(a, b - a);
        const std::string prefix = tail(orig.substr(0, a), 40), suffix = head(orig.substr(b), 40);
        const std::string id = newId(16);
        Id placedIn;
        if (!quote.empty())
            for (const Id& where : inBook(n->id)) {
                std::string doc = lib.nodeContent(where);
                if (review::markQuote(doc, quote, prefix, suffix, id) && lib.saveNodeContent(where, doc)) { placedIn = where; break; }
            }
        const Id target = placedIn.empty() ? n->id : placedIn;
        std::string shown = quote.size() > 200 ? head(quote, 197) + "..." : quote;
        if (!lib.addComment(target, id, shown)) continue;
        noteAuthor(c.author);
        std::string body = (c.author.empty() ? std::string("The editor") : c.author) + ": " + c.text;
        if (!quote.empty() && placedIn.empty()) body += "\n(On words that have changed since: “" + shown + "”)";
        lib.updateComment(id, body);
        if (placedIn.empty()) ++r.commentsUnplaced; else ++r.commentsPlaced;
        if (std::find(r.nodes.begin(), r.nodes.end(), target) == r.nodes.end()) r.nodes.push_back(target);
    }

    // Tracked changes: each run of changes between unchanged words is one change.
    auto list = pending(lib, bookId);
    std::string previousOriginal;
    for (size_t i = 0; i < p.paras.size(); ++i) {
        const Para& para = p.paras[i];
        const ManuscriptNode* n = owner[i];
        const std::string orig = para.original();
        if (!n || isHeading[i]) { previousOriginal = orig; continue; }
        bool anyNormal = false, anyIns = false, anyDel = false;
        for (auto& s : para.segs) (s.kind == 0 ? anyNormal : s.kind == 1 ? anyIns : anyDel) = true;
        auto push = [&](Change c) {
            c.id = newId(12);
            c.nodeId = n->id;
            c.chapter = n->title;
            noteAuthor(c.author);
            list.push_back(std::move(c));
            ++r.changes;
        };
        if (!anyNormal && anyIns && !anyDel) {   // a paragraph the editor added
            Change c;
            c.paragraph = 1;
            c.added = para.finalText();
            c.before = tail(previousOriginal, 40);
            for (auto& s : para.segs) if (s.kind == 1) { c.author = s.author; c.date = s.date; break; }
            push(c);
            continue;   // (it wasn't there before, so it's not the paragraph before the next one)
        }
        if (!anyNormal && anyDel && !anyIns) {   // a paragraph the editor deleted
            Change c;
            c.paragraph = 2;
            c.removed = orig;
            for (auto& s : para.segs) if (s.kind == 2) { c.author = s.author; c.date = s.date; break; }
            push(c);
            previousOriginal = orig;
            continue;
        }
        size_t pos = 0;   // in the original text
        for (size_t k = 0; k < para.segs.size();) {
            if (para.segs[k].kind == 0) { pos += para.segs[k].text.size(); ++k; continue; }
            Change c;
            c.author = para.segs[k].author;
            c.date = para.segs[k].date;
            const size_t start = pos;
            while (k < para.segs.size() && para.segs[k].kind != 0) {
                if (para.segs[k].kind == 2) { c.removed += para.segs[k].text; pos += para.segs[k].text.size(); }
                else c.added += para.segs[k].text;
                ++k;
            }
            c.before = tail(orig.substr(0, start), 40);
            c.after = head(orig.substr(pos), 40);
            push(c);
        }
        previousOriginal = orig;
    }
    setPending(lib, bookId, list);
    r.ok = true;
    return r;
}

}  // namespace studio::wordreturn
