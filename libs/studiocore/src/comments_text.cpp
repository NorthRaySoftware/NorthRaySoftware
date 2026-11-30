// Writing Studio 0.122: a book's comments as text, in and out (studio/review.hpp).
#include "studio/review.hpp"

#include "studio/plants.hpp"
#include "studio/wordreturn.hpp"

#include <algorithm>
#include <cctype>
#include <functional>
#include <random>
#include <set>
#include <sstream>

namespace studio::review {

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}
std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
bool field(const std::string& line, std::initializer_list<const char*> names, std::string& value) {
    const size_t colon = line.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    const std::string key = lower(trim(line.substr(0, colon)));
    for (const char* n : names)
        if (key == n) { value = trim(line.substr(colon + 1)); return true; }
    return false;
}
std::string newCommentId() {
    static std::mt19937_64 rng{std::random_device{}()};
    const char* hex = "0123456789abcdef";
    std::string out;
    for (int i = 0; i < 16; ++i) out += hex[rng() & 15];
    return out;
}
std::string squeeze(const std::string& s) {
    std::string o;
    bool sp = false;
    for (char c : lower(s)) {
        if (std::isspace((unsigned char)c)) { sp = !o.empty(); continue; }
        if (sp) o += ' ';
        sp = false;
        o += c;
    }
    return o;
}

struct Block { std::string body, chapter, words; bool resolved = false; };

}  // namespace

std::string commentsText(const Library& lib, const Id& bookId) {
    const plants::Marks marks = plants::parse(lib.setting("plants:" + bookId));
    std::string out;
    for (const Comment* c : lib.commentsInBook(bookId)) {
        if (marks.count(c->id)) continue;   // set-ups and pay-offs travel in the plan
        const ManuscriptNode* n = lib.node(c->nodeId);
        while (n && n->kind == NodeKind::Scene && !n->parentId.empty()) n = lib.node(n->parentId);
        if (!n) continue;
        std::istringstream in(c->body);
        std::string first, rest, l;
        std::getline(in, first);
        while (std::getline(in, l)) rest += l + "\n";
        out += (out.empty() ? "" : "\n") + std::string("Comment: ") + first + "\n" + rest;
        out += "Chapter: " + n->title + "\n";
        if (!c->quote.empty()) out += "Words: " + c->quote + "\n";
        if (c->resolved) out += "Resolved: yes\n";
    }
    return out;
}

bool importCommentsText(Library& lib, const Id& bookId, const std::string& text, CommentsImport& out, bool dryRun) {
    if (!lib.book(bookId)) return false;
    std::vector<Block> blocks;
    bool inBody = false;
    std::istringstream in(text);
    for (std::string raw; std::getline(in, raw);) {
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        std::string l = trim(raw);
        while (!l.empty() && (l[0] == '#' || l[0] == '>')) l = trim(l.substr(1));
        if (l.rfind("**", 0) == 0) { l = l.substr(2); const size_t e = l.find("**"); if (e != std::string::npos) l.erase(e, 2); }
        std::string v;
        if (field(l, {"comment", "note"}, v)) {
            Block b;
            const size_t bar = v.find('|');
            b.body = bar == std::string::npos ? v : trim(v.substr(0, bar)) + ": " + trim(v.substr(bar + 1));
            blocks.push_back(b);
            inBody = true;
            continue;
        }
        if (blocks.empty()) continue;
        if (field(l, {"chapter", "in chapter"}, v)) { blocks.back().chapter = v; inBody = false; }
        else if (field(l, {"words", "quote", "on the words"}, v)) {
            if (v.size() >= 2 && (v.front() == '"' || v.front() == '\'')) v = v.substr(1, v.size() - 2);
            blocks.back().words = v;
            inBody = false;
        } else if (field(l, {"resolved", "done"}, v)) { blocks.back().resolved = lower(v) == "yes" || lower(v) == "true"; inBody = false; }
        else if (inBody && !l.empty()) blocks.back().body += "\n" + l;
    }
    std::vector<const ManuscriptNode*> chapters;
    for (const ManuscriptNode* n : lib.manuscriptOf(bookId)) if (n->kind == NodeKind::Chapter) chapters.push_back(n);
    for (const Block& b : blocks) {
        const std::string label = "“" + (b.body.size() > 60 ? b.body.substr(0, 57) + "..." : b.body) + "”";
        if (trim(b.body).empty()) continue;
        const ManuscriptNode* ch = nullptr;
        for (const ManuscriptNode* n : chapters) if (wordreturn::titlesMatch(b.chapter, n->title)) { ch = n; break; }
        if (!ch) { out.notFound.push_back(label + ": " + (b.chapter.empty() ? std::string("no Chapter: line") : "no chapter called “" + b.chapter + "”")); continue; }
        std::vector<Id> where{ch->id};
        std::function<void(const Id&)> kids = [&](const Id& id) {
            for (const ManuscriptNode* c : lib.childrenOf(bookId, id)) { where.push_back(c->id); kids(c->id); }
        };
        kids(ch->id);
        // The same comment on the same words already there: left alone.
        bool have = false;
        for (const Comment* c : lib.commentsInBook(bookId))
            if (std::find(where.begin(), where.end(), c->nodeId) != where.end() && squeeze(c->body) == squeeze(b.body) &&
                squeeze(c->quote) == squeeze(b.words))
                have = true;
        if (have) { ++out.already; continue; }
        const std::string id = newCommentId();
        Id placed;
        if (trim(b.words).empty()) placed = ch->id;   // on the whole chapter
        else
            for (const Id& node : where) {
                std::string doc = lib.nodeContent(node);
                if (!markWords(doc, b.words, id)) continue;
                placed = node;
                if (!dryRun) {
                    if (!out.before.count(node)) out.before[node] = lib.nodeContent(node);
                    lib.saveNodeContent(node, doc);
                }
                break;
            }
        if (placed.empty()) { out.notFound.push_back(label + ": “" + b.words + "” isn't in “" + ch->title + "”"); continue; }
        ++out.added;
        if (std::find(out.nodes.begin(), out.nodes.end(), placed) == out.nodes.end()) out.nodes.push_back(placed);
        if (dryRun) continue;
        if (!lib.addComment(placed, id, b.words)) { --out.added; out.notFound.push_back(label + ": " + lib.lastError()); continue; }
        lib.updateComment(id, b.body);
        if (b.resolved) lib.resolveComment(id, true, false);
        out.commentIds.push_back(id);
    }
    return out.added > 0;
}

void undoCommentsImport(Library& lib, const CommentsImport& done) {
    for (const std::string& id : done.commentIds) lib.removeComment(id, false);
    for (const auto& [node, doc] : done.before) lib.saveNodeContent(node, doc);
}

}  // namespace studio::review
