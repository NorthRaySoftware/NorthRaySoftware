// The bible as Markdown that Import many pages reads back exactly (0.95). See studio/bible_markdown.hpp.
#include "studio/bible_markdown.hpp"
#include "studio/importmerge.hpp"
#include "studio/asof.hpp"
#include <functional>
#include <cstdlib>
#include <ctime>
#include "studio/bible_export.hpp"
#include "studio/palette.hpp"
#include "studio/quotes.hpp"
#include "studio/worldmaps.hpp"
#include "internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <tuple>
#include <set>
#include <sstream>

namespace studio::paste {

namespace {

const char* kArrow = " \xE2\x86\x92 ";   // " → "

std::string trimmed(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t')) ++a;
    return s.substr(a);
}

std::vector<std::string> linesOf(const std::string& t) {
    std::vector<std::string> v;
    std::string cur;
    for (char c : t) {
        if (c == '\n') { v.push_back(cur); cur.clear(); }
        else cur += c;
    }
    v.push_back(cur);
    return v;
}

// Text kept as written: each line, with a \ before one that starts with # or \ so it can't be read as a heading.
std::string block(const std::string& text) {
    std::string o;
    for (const std::string& l : linesOf(text)) o += (!l.empty() && (l[0] == '#' || l[0] == '\\') ? "\\" : "") + l + "\n";
    return o + "\n";
}
std::string unescape(const std::string& l) { return !l.empty() && l[0] == '\\' ? l.substr(1) : l; }
// A one-line value: newlines can't be in it.
std::string oneLine(std::string s) {
    for (auto& c : s) if (c == '\n' || c == '\r') c = ' ';
    return s;
}

// The kind's heading: the app's own plural ("Realms and planes", "Magic and powers"). Before 0.110 this made "Realm or
// planes" and "Magic or power", which the import's kindNamed didn't know; it reads both now.
std::string plural(const std::string& kind) { return entryKindPlural(kind); }

std::string pictureExtension(const std::string& path) {
    std::ifstream f(detail::u8path(path), std::ios::binary);
    unsigned char b[12] = {0};
    f.read(reinterpret_cast<char*>(b), sizeof b);
    if (b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') return ".png";
    if (b[0] == 0xFF && b[1] == 0xD8) return ".jpg";
    if (b[0] == 'G' && b[1] == 'I' && b[2] == 'F') return ".gif";
    if (b[0] == 'R' && b[1] == 'I' && b[2] == 'F' && b[3] == 'F' && b[8] == 'W' && b[9] == 'E' && b[10] == 'B' && b[11] == 'P') return ".webp";
    if (b[0] == 'B' && b[1] == 'M') return ".bmp";
    return ".img";
}
bool looksLikePicture(const std::string& bytes) {
    if (bytes.size() < 12) return false;
    const auto* b = reinterpret_cast<const unsigned char*>(bytes.data());
    return (b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') || (b[0] == 0xFF && b[1] == 0xD8) || (b[0] == 'G' && b[1] == 'I' && b[2] == 'F') ||
           (b[0] == 'R' && b[1] == 'I' && b[2] == 'F' && b[3] == 'F' && b[8] == 'W' && b[9] == 'E') || (b[0] == 'B' && b[1] == 'M');
}

// A book's title for a note or a spoiler, and back.
std::string bookTitle(const Library& lib, const Id& id) {
    if (id.rfind(kLaterBook, 0) == 0) return id.substr(std::string(kLaterBook).size());
    const Book* b = lib.book(id);
    return b ? b->title : std::string();
}
Id bookByTitle(const Library& lib, const std::vector<Id>& books, const std::string& title) {
    for (const Id& id : books)
        if (const Book* b = lib.book(id); b && b->title == title) return id;
    return {};
}

// A book by its series and its number there (0.147), among the world's books: the series by name (capitals aside), the
// number as the series writes it, or its place when it has none.
Id bookBySeries(const Library& lib, const std::vector<Id>& books, const std::string& series, const std::string& number) {
    auto low = [](std::string x) { for (auto& c : x) c = (char)std::tolower((unsigned char)c); return x; };
    for (const Id& b : books)
        for (const Series* s : lib.seriesOfBook(b)) {
            if (low(s->name) != low(series)) continue;
            int place = 0;
            for (const Book* x : lib.booksInSeries(s->id)) {
                ++place;
                if (x->id != b) continue;
                const Membership* m = lib.membership(s->id, b);
                if ((m && !m->number.empty() ? m->number : std::to_string(place)) == number) return b;
            }
        }
    return {};
}

// The kind written after a name in a relationship line: "Ralph Smith (character)".
void splitKind(const std::string& s, std::string& name, std::string& kind) {
    name = trimmed(s);
    kind.clear();
    if (name.empty() || name.back() != ')') return;
    const size_t open = name.rfind(" (");
    if (open == std::string::npos) return;
    const std::string k = name.substr(open + 2, name.size() - open - 3);
    const auto& kinds = entryKinds();
    if (std::find(kinds.begin(), kinds.end(), k) == kinds.end()) return;
    kind = k;
    name = trimmed(name.substr(0, open));
}

// A page as the export writes it.
struct Exact {
    std::string name, kind, pronunciation, symbol, symbolPicture, breakMark, breakPicture, colour, iconStyle, picture, headerPicture, map, summary, details, notes;
    bool hasPicture = false, hasHeader = false, hasMap = false, hasGallery = false, hasPins = false, hasSymbolPicture = false, hasBreakPicture = false;
    std::vector<std::string> aliases;
    std::vector<Entry::Swatch> palette;   // "Palette colour: Hair | #6B3A2A" (0.149)
    std::vector<std::pair<std::string, std::string>> sections, bookNotes;   // title -> text; book title -> text
    // Book versions (0.136): under a part, "#### Book 2: Title" (from that book on) or "#### Only in book 3: Title".
    struct Version { std::string part, bookTitle; int bookNumber = 0; bool only = false, replaces = false; std::string text;
                     std::string seriesName, seriesNumber; };   // 0.147: "Only in <series> book <number>: <title>"
    std::vector<Version> versions;
    struct Link { std::string label, name, kind; };
    std::vector<Link> links;
    std::vector<std::pair<std::string, std::string>> revealed;   // key -> book title
    std::vector<std::pair<std::string, std::string>> gallery;    // path -> caption
    struct Pin { std::string name, kind; double x = 0, y = 0; };
    std::vector<Pin> pins;
    // Chosen quotes (0.177): "### Quotes", "Mode: fill", then "- Book / Chapter | trim: 1, 0 | the words".
    struct Quote { std::string book, chapter, text; int trimStart = 0, trimEnd = 0; };
    std::vector<Quote> quotes;
    std::string quoteMode;
    bool hasQuotes = false;
    std::vector<std::string> unread;
};

Exact readPage(const std::string& text) {
    Exact p;
    std::vector<std::string> ls = linesOf(text);
    if (!ls.empty() && ls.back().empty()) ls.pop_back();   // the text's own last newline
    enum Part { Head, Text, Links, Spoilers, Gallery, Pins, Quotes, Skip } part = Head;
    std::string* target = nullptr;
    std::string buf;
    bool inBuf = false;
    bool afterHeading = false;   // the blank line the writer puts under every heading
    std::string curPart;         // the part a "####" book version belongs to (0.136)
    auto flush = [&] {
        if (inBuf && target) {
            // The writer puts "\n\n" after each text: take exactly that off.
            std::string t = buf;
            if (t.size() >= 2 && t.compare(t.size() - 2, 2, "\n\n") == 0) t.erase(t.size() - 2);
            else while (!t.empty() && t.back() == '\n') t.pop_back();
            *target = t;
        }
        buf.clear();
        inBuf = false;
        target = nullptr;
    };
    for (const std::string& raw : ls) {
        std::string l = raw;
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.rfind("## ", 0) == 0 && p.name.empty()) { p.name = l.substr(3); continue; }
        if (l.rfind("#### ", 0) == 0) {
            flush();
            // Under a part with text (Summary, Details, a section): a book version (0.136).
            if (!curPart.empty()) {
                std::string h = l.substr(5), low;
                for (char c : h) low += (char)std::tolower((unsigned char)c);
                Exact::Version v;
                v.part = curPart;
                size_t at = 0;
                if (low.rfind("only in", 0) == 0) { v.only = true; at = 7; }
                else if (low.rfind("from", 0) == 0) at = 4;
                const bool prefixed = at > 0;
                while (at < low.size() && low[at] == ' ') ++at;
                // 0.147: "Only in: Title" (a book in no series), and "Only in The Harbour Trilogy book 2: Title" (by its
                // series and number there). The older "Book 2: Title" counted through the whole world, and is still read.
                if (prefixed && at < h.size() && h[at] == ':') {
                    size_t c = at + 1;
                    while (c < h.size() && h[c] == ' ') ++c;
                    v.bookTitle = h.substr(c);
                    p.versions.push_back(v);
                    target = &p.versions.back().text;
                    inBuf = true;
                    afterHeading = true;
                    part = Text;
                    continue;
                }
                if (prefixed && low.compare(at, 5, "book ") != 0) {
                    // "<series> book <number>: <title>": the last " book " before the colon.
                    const size_t colon = h.find(':', at);
                    const size_t bk = colon == std::string::npos ? std::string::npos : low.rfind(" book ", colon);
                    if (bk != std::string::npos && bk > at) {
                        v.seriesName = h.substr(at, bk - at);
                        v.seriesNumber = h.substr(bk + 6, colon - bk - 6);
                        while (!v.seriesNumber.empty() && v.seriesNumber.back() == ' ') v.seriesNumber.pop_back();
                        size_t c = colon + 1;
                        while (c < h.size() && h[c] == ' ') ++c;
                        v.bookTitle = h.substr(c);
                        p.versions.push_back(v);
                        target = &p.versions.back().text;
                        inBuf = true;
                        afterHeading = true;
                        part = Text;
                        continue;
                    }
                }
                if (low.compare(at, 5, "book ") == 0) {
                    at += 5;
                    size_t e = at;
                    while (e < low.size() && std::isdigit((unsigned char)low[e])) ++e;
                    if (e > at) {
                        v.bookNumber = std::atoi(low.substr(at, e - at).c_str());
                        size_t c = e;
                        while (c < h.size() && (h[c] == ' ' || h[c] == ':')) ++c;
                        v.bookTitle = h.substr(c);
                        p.versions.push_back(v);
                        target = &p.versions.back().text;
                        inBuf = true;
                        afterHeading = true;
                        part = Text;
                        continue;
                    }
                }
            }
            p.bookNotes.emplace_back(l.substr(5), std::string());
            target = &p.bookNotes.back().second;
            inBuf = true;
            afterHeading = true;
            part = Text;
            continue;
        }
        if (l.rfind("### ", 0) == 0) {
            flush();
            const std::string h = l.substr(4);
            curPart = h == "Summary" ? "summary" : h == "Details" ? "details" : h.rfind("Section: ", 0) == 0 ? "section:" + h.substr(9) : std::string();
            part = Text;
            afterHeading = true;
            if (h.find("(generated") != std::string::npos) part = Skip;
            else if (h == "Summary") { target = &p.summary; inBuf = true; }
            else if (h == "Details") { target = &p.details; inBuf = true; }
            else if (h == "Notes") { target = &p.notes; inBuf = true; }
            else if (h.rfind("Section: ", 0) == 0) {
                p.sections.emplace_back(h.substr(9), std::string());
                target = &p.sections.back().second;
                inBuf = true;
            } else if (h == "Notes per book") part = Skip;   // each book a #### of its own
            else if (h == "Family" || h == "Relationships") part = Links;
            else if (h == "Spoilers") part = Spoilers;
            else if (h == "Quotes") { part = Quotes; p.hasQuotes = true; }
            else if (h == "Gallery") { part = Gallery; p.hasGallery = true; }
            else if (h == "Map pins") { part = Pins; p.hasPins = true; }
            else { part = Skip; p.unread.push_back(l); }
            continue;
        }
        if (afterHeading) { afterHeading = false; if (l.empty()) continue; }
        if (inBuf) { buf += unescape(l) + "\n"; continue; }
        const std::string t = trimmed(l);
        if (t.empty()) continue;
        if (part == Head) {
            const size_t c = t.find(": ");
            const std::string lab = c == std::string::npos ? t : t.substr(0, c), val = c == std::string::npos ? std::string() : t.substr(c + 2);
            if (lab == "Kind") p.kind = val;
            else if (lab == "Other name") p.aliases.push_back(val);
            else if (lab == "How it's said") p.pronunciation = val;
            else if (lab == "Symbol") p.symbol = val;
            else if (lab == "Symbol picture") { p.symbolPicture = val; p.hasSymbolPicture = true; }
            else if (lab == "Scene break mark") p.breakMark = val;   // (0.122)
            else if (lab == "Scene break mark picture") { p.breakPicture = val; p.hasBreakPicture = true; }
            else if (lab == "Colour") p.colour = val;
            else if (lab == "Palette colour" || lab == "Palette color") {   // (0.149)
                Entry::Swatch sw;
                if (palette::parseLine(val, sw)) p.palette.push_back(sw);
                else p.unread.push_back(t);
            }
            else if (lab == "Icon") p.iconStyle = val == "symbol alone" ? "symbol" : "";
            else if (lab == "Picture") { p.picture = val; p.hasPicture = true; }
            else if (lab == "Header picture") { p.headerPicture = val; p.hasHeader = true; }
            else if (lab == "Map") { p.map = val; p.hasMap = true; }
            else p.unread.push_back(t);
            continue;
        }
        if (part == Skip) continue;
        const std::string item = t.rfind("- ", 0) == 0 ? t.substr(2) : t;
        if (part == Quotes) {
            if (t.rfind("Mode: ", 0) == 0) { p.quoteMode = t.substr(6); continue; }
            const size_t b1 = item.find(" | ");
            const size_t b2 = b1 == std::string::npos ? b1 : item.find(" | ", b1 + 3);
            if (b2 == std::string::npos) { p.unread.push_back(t); continue; }
            Exact::Quote q;
            const std::string where = item.substr(0, b1), trim = item.substr(b1 + 3, b2 - b1 - 3);
            const size_t sl = where.find(" / ");
            q.book = sl == std::string::npos ? std::string() : where.substr(0, sl);
            q.chapter = sl == std::string::npos ? where : where.substr(sl + 3);
            int a = 0, b = 0;
            if (std::sscanf(trim.c_str(), "trim: %d, %d", &a, &b) == 2) { q.trimStart = std::max(0, a); q.trimEnd = std::max(0, b); }
            q.text = item.substr(b2 + 3);
            p.quotes.push_back(q);
            continue;
        }
        if (part == Links || part == Spoilers) {
            const size_t a = item.find(kArrow);
            if (a == std::string::npos) { p.unread.push_back(t); continue; }
            const std::string left = item.substr(0, a), right = item.substr(a + std::string(kArrow).size());
            if (part == Spoilers) { p.revealed.emplace_back(left, right); continue; }
            Exact::Link k;
            k.label = left;
            splitKind(right, k.name, k.kind);
            p.links.push_back(k);
        } else if (part == Gallery) {
            const size_t bar = item.find(" | ");
            p.gallery.emplace_back(bar == std::string::npos ? item : item.substr(0, bar), bar == std::string::npos ? std::string() : item.substr(bar + 3));
        } else if (part == Pins) {
            // "Name (kind) @ 0.25, 0.4"
            const size_t at = item.rfind(" @ ");
            const size_t comma = at == std::string::npos ? std::string::npos : item.find(", ", at);
            if (comma == std::string::npos) { p.unread.push_back(t); continue; }
            Exact::Pin pin;
            splitKind(item.substr(0, at), pin.name, pin.kind);
            pin.x = std::atof(item.substr(at + 3, comma - at - 3).c_str());
            pin.y = std::atof(item.substr(comma + 2).c_str());
            p.pins.push_back(pin);
        }
    }
    flush();
    // A version's first word says how it combines (0.136): "Adds:" (the default) or "Replaces:".
    for (auto& v : p.versions) {
        std::string first = v.text.substr(0, v.text.find('\n')), low;
        for (char c : first) low += (char)std::tolower((unsigned char)c);
        size_t cut = 0;
        if (low.rfind("replaces:", 0) == 0) { v.replaces = true; cut = 9; }
        else if (low.rfind("adds:", 0) == 0) cut = 5;
        if (cut) {
            std::string rest = v.text.substr(cut);
            size_t a = 0;
            while (a < rest.size() && rest[a] == ' ') ++a;
            rest = rest.substr(a);
            if (!rest.empty() && rest[0] == '\n') rest = rest.substr(1);
            v.text = rest;
        }
    }
    return p;
}

std::string number(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.6g", v);
    return b;
}

std::string lowerWords(std::string s);
std::string trimWords(const std::string& s);
}  // namespace

std::vector<std::string> exportPageAliases(const std::string& pageText) { return readPage(pageText).aliases; }
std::string exportPageText(const std::string& pageText) {
    const Exact p = readPage(pageText);
    std::string t = p.summary + "\n" + p.details + "\n" + p.notes;
    for (const auto& s : p.sections) t += "\n" + s.second;
    return t;
}

bool isMarkdownExport(const std::string& text) {
    size_t a = 0;
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) a = 3;
    while (a < text.size() && (text[a] == '\n' || text[a] == '\r' || text[a] == ' ')) ++a;
    return text.compare(a, std::string(kExportMark).size(), kExportMark) == 0;
}

MarkdownExport exportMarkdown(const Library& lib, const Id& world, const Id& book, const MarkdownOptions& o) {
    MarkdownExport out;
    std::string& t = out.text;
    t = std::string(kExportMark) + ", format 1, " + merge::exportedLine(o.exportedAt ? o.exportedAt : (Time)std::time(nullptr)) + ". Import many pages reads this file back exactly: change entries here and import it "
        "again. A line starting with a backslash has it only so that a # or \\ at its start isn't read as a heading. -->\n\n";
    const Id scopeBook = world.empty() ? book : Id{};
    const std::vector<Id> books = bible::booksInOrder(lib, world, scopeBook);
    const asof::Shelf shelf = asof::shelfOf(lib, world, scopeBook);   // 0.147: books by series
    if (const auto own = lib.customRelations(world, scopeBook); !own.empty()) {   // (0.150) the world's own wordings
        t += "# Kinds of relationship\n\n";
        for (const CustomRelation& r : own) t += "- " + oneLine(relationWordsLine(r)) + "\n";
        t += "\n";
    }
    std::map<std::string, std::string> picturePath;   // blob -> path
    auto pictureFor = [&](const std::string& blob) -> std::string {
        if (blob.empty() || o.picturesFolder.empty()) return {};
        if (auto it = picturePath.find(blob); it != picturePath.end()) return it->second;
        const std::string src = lib.blobPath(blob);
        std::error_code ec;
        if (!std::filesystem::exists(detail::u8path(src), ec)) return {};
        const std::string path = o.picturesFolder + "/" + blob.substr(0, 16) + pictureExtension(src);
        picturePath[blob] = path;
        out.pictures.emplace_back(blob, path);
        return path;
    };
    if (const std::string mt = mapsText(lib, world, scopeBook, pictureFor); !mt.empty()) t += mt;   // (0.169)
    const auto all = lib.entriesOf(world, scopeBook);
    auto ref = [&](const Id& id) -> std::string {
        const Entry* e = lib.entry(id);
        return e ? oneLine(e->name) + " (" + e->kind + ")" : std::string();
    };
    std::unique_ptr<bible::View> view;
    std::map<Id, std::string> texts;
    if (o.generated) {
        bible::Options vo;
        vo.worldId = world;
        vo.bookId = scopeBook;
        view = std::make_unique<bible::View>(lib, vo);
    }
    for (const std::string& kind : entryKinds()) {
        if (!o.kinds.empty() && std::find(o.kinds.begin(), o.kinds.end(), kind) == o.kinds.end()) continue;
        bool heading = false;
        for (const Entry* e : all) {
            if (e->kind != kind || e->deleted) continue;
            if (!o.entries.empty() && std::find(o.entries.begin(), o.entries.end(), e->id) == o.entries.end()) continue;
            // As of a book (0.136): the page as it stands there, and none revealed in a later book.
            Entry asOfCopy;
            if (!o.asOf.empty()) {
                const Id rb = e->revealedIn("entry");
                int ri = -1, ai = -1;
                for (size_t i = 0; i < books.size(); ++i) { if (books[i] == rb) ri = (int)i; if (books[i] == o.asOf) ai = (int)i; }
                if (ri >= 0 && ai >= 0 && ri > ai) continue;
                asOfCopy = asof::entryIn(*e, o.asOf, shelf);
                asOfCopy.revealed.clear();
                e = &asOfCopy;
            }
            if (!heading) { t += "# " + plural(kind) + "\n\n"; heading = true; }
            ++out.entries;
            t += "## " + oneLine(e->name) + "\n\nKind: " + kind + "\n";
            for (const std::string& a : e->aliases) t += "Other name: " + oneLine(a) + "\n";
            if (!e->pronunciation.empty()) t += "How it's said: " + oneLine(e->pronunciation) + "\n";
            if (e->symbol.rfind("blob:", 0) == 0) {   // a picture as its symbol (0.101)
                if (const std::string p = pictureFor(e->symbol.substr(5)); !p.empty()) t += "Symbol picture: " + p + "\n";
            } else if (!e->symbol.empty())
                t += "Symbol: " + oneLine(e->symbol) + "\n";
            if (e->breakMark.rfind("blob:", 0) == 0) {   // their scene breaks' mark (0.122)
                if (const std::string p = pictureFor(e->breakMark.substr(5)); !p.empty()) t += "Scene break mark picture: " + p + "\n";
            } else if (!e->breakMark.empty())
                t += "Scene break mark: " + oneLine(e->breakMark) + "\n";
            if (!e->colour.empty()) t += "Colour: " + e->colour + "\n";
            for (const Entry::Swatch& sw : e->palette) t += "Palette colour: " + oneLine(palette::lineOf(sw)) + "\n";   // (0.149)
            if (e->iconStyle == "symbol") t += "Icon: symbol alone\n";
            if (const std::string p = pictureFor(e->imageBlob); !p.empty()) t += "Picture: " + p + "\n";
            if (const std::string p = pictureFor(e->headerBlob); !p.empty()) t += "Header picture: " + p + "\n";
            if (const std::string p = pictureFor(e->mapBlob); !p.empty()) t += "Map: " + p + "\n";
            t += "\n";
            // Book versions under each part (0.136): "#### Book 2: Title" (from that book on) or "#### Only in book 3: Title",
            // the first line saying "Adds:" or "Replaces:".
            auto versionsOf = [&](const std::string& part) {
                std::string v;
                std::vector<const Entry::Version*> vs;
                for (const auto& x : e->versions) if (x.part == part) vs.push_back(&x);
                auto num = [&](const Id& b) { for (size_t i = 0; i < books.size(); ++i) if (books[i] == b) return (int)i + 1; return 0; };
                std::stable_sort(vs.begin(), vs.end(), [&](auto* a, auto* b) { return num(a->book) < num(b->book); });
                for (const Entry::Version* x : vs) {
                    const int n = num(x->book);
                    const std::string title = bookTitle(lib, x->book);
                    if (n == 0 && title.empty()) continue;
                    // 0.147: by its series and number there ("#### Only in The Harbour Trilogy book 2: Title", "#### From
                    // The Harbour Trilogy book 2: Title"), a book in no series by its title ("#### Only in: Title").
                    auto sn = shelf.seriesName.find(x->book);
                    auto nb = shelf.number.find(x->book);
                    if (sn != shelf.seriesName.end() && !sn->second.empty() && nb != shelf.number.end())
                        v += "#### " + std::string(x->only ? "Only in " : "From ") + oneLine(sn->second) + " book " + nb->second + ": " + oneLine(title) + "\n\n";
                    else
                        v += "#### " + std::string(x->only ? "Only in: " : "From: ") + oneLine(title) + "\n\n";
                    const std::string mode = x->replaces ? "Replaces:" : "Adds:";
                    const bool oneLiner = part != "details" && x->text.find('\n') == std::string::npos;
                    v += block(oneLiner ? mode + " " + x->text : mode + "\n" + x->text);
                }
                return v;
            };
            const std::string vSummary = versionsOf("summary"), vDetails = versionsOf("details");
            if (!e->summary.empty() || !vSummary.empty()) t += "### Summary\n\n" + block(e->summary) + vSummary;
            if (!e->details.empty() || !vDetails.empty()) t += "### Details\n\n" + block(e->details) + vDetails;
            for (const auto& [title, text] : e->sections)   // empty ones too: the page keeps its sections
                t += "### Section: " + oneLine(title) + "\n\n" + block(text) + versionsOf("section:" + title);
            {
                std::string notes;
                for (const auto& [bid, text] : e->bookNotes) {
                    const std::string title = bookTitle(lib, bid);
                    if (!text.empty() && !title.empty()) notes += "#### " + oneLine(title) + "\n\n" + block(text);
                }
                if (!notes.empty()) t += "### Notes per book\n\n" + notes;
            }
            std::string family, others;
            for (const EntryLink& l : lib.linksOf(e->id)) {
                if (l.from != e->id) continue;   // each link once: on the page of the one it starts from
                const std::string r = ref(l.to);
                if (r.empty()) continue;
                (isFamilyRelation(l.label) ? family : others) += "- " + oneLine(l.label) + kArrow + r + "\n";
            }
            if (!family.empty()) t += "### Family\n\n" + family + "\n";
            if (!others.empty()) t += "### Relationships\n\n" + others + "\n";
            if (!e->notes.empty()) t += "### Notes\n\n" + block(e->notes);
            {
                std::string sp;
                for (const auto& [k, bid] : e->revealed)
                    if (const std::string title = bookTitle(lib, bid); !title.empty()) sp += "- " + oneLine(k) + kArrow + oneLine(title) + "\n";
                if (!sp.empty()) t += "### Spoilers\n\n" + sp + "\n";
            }
            {
                const quotes::Set qs = quotes::load(lib, e->id);
                std::string q;
                if (!qs.mode.empty()) q += "Mode: " + qs.mode + "\n";
                for (const quotes::Quote& qu : qs.items) {
                    const ManuscriptNode* n = lib.node(qu.node);
                    if (!n || n->deleted) continue;
                    q += "- " + oneLine(bookTitle(lib, n->bookId)) + " / " + oneLine(n->title) + " | trim: " + std::to_string(qu.trimStart) + ", " + std::to_string(qu.trimEnd) + " | " + oneLine(qu.text) + "\n";
                }
                if (!q.empty()) t += "### Quotes\n\n" + q + "\n";
            }
            {
                std::string g;
                for (const auto& pic : e->gallery)
                    if (const std::string p = pictureFor(pic.blob); !p.empty()) g += "- " + p + (pic.caption.empty() ? "" : " | " + oneLine(pic.caption)) + "\n";
                if (!g.empty()) t += "### Gallery\n\n" + g + "\n";
            }
            if (!e->pins.empty()) {
                std::string g;
                for (const auto& pin : e->pins)
                    if (const std::string r = ref(pin.entry); !r.empty()) g += "- " + r + " @ " + number(pin.x) + ", " + number(pin.y) + "\n";
                if (!g.empty()) t += "### Map pins\n\n" + g + "\n";
            }
            if (view) {
                std::string g;
                for (const Mention& m : lib.mentionsOf(*e)) {
                    const Book* b = lib.book(m.bookId);
                    const ManuscriptNode* n = lib.node(m.nodeId);
                    if (b && n) g += "- " + oneLine(b->title) + ", " + oneLine(n->title) + " (" + std::to_string(m.count) + ")\n";
                }
                if (!g.empty()) t += "### Appears in (generated: not imported)\n\n" + g + "\n";
                g.clear();
                for (const auto& [title, age] : bible::agesOfEntry(lib, *view, *e)) g += "- " + (title.empty() ? age : oneLine(title) + ": " + age) + "\n";
                if (!g.empty()) t += "### Ages (generated: not imported)\n\n" + g + "\n";
                g.clear();
                for (const bible::Excerpt& x : bible::excerptsOf(lib, *view, *e, texts)) g += "- " + oneLine(x.bookTitle + ", " + x.where + ": " + x.text) + "\n";
                if (!g.empty()) t += "### From the books (generated: not imported)\n\n" + g + "\n";
            }
        }
    }
    (void)books;
    return out;
}

std::vector<Batch> exportPages(const std::string& text) {
    std::vector<Batch> out;
    std::string kindHeading;
    bool inMaps = false;
    Batch* cur = nullptr;
    std::vector<std::string> all = linesOf(text);
    if (!all.empty() && all.back().empty()) all.pop_back();
    for (const std::string& raw : all) {
        std::string l = raw;
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.rfind("# ", 0) == 0) { cur = nullptr; kindHeading = kindNamed(l.substr(2)); inMaps = lowerWords(trimWords(l.substr(2))) == "maps"; continue; }
        if (inMaps) continue;   // the world's maps are read by importMaps, not as pages
        if (l.rfind("## ", 0) == 0) {
            out.push_back(Batch{kindHeading.empty() ? "character" : kindHeading, l.substr(3), l + "\n", true});
            cur = &out.back();
            continue;
        }
        if (cur) cur->text += l + "\n";
    }
    for (Batch& b : out) {
        const Exact p = readPage(b.text);
        if (!p.kind.empty()) {
            const auto& kinds = entryKinds();
            if (std::find(kinds.begin(), kinds.end(), p.kind) != kinds.end()) b.kind = p.kind;
        }
    }
    return out;
}

std::vector<VersionBook> versionBooks(const Library& lib, const std::vector<Batch>& pages, const std::vector<Id>& booksInOrder) {
    std::vector<VersionBook> out;
    for (const Batch& b : pages) {
        if (!b.exact || b.kindHeading) continue;
        const Exact p = readPage(b.text);
        for (const auto& v : p.versions) {
            const std::string key = !v.bookTitle.empty() ? v.bookTitle
                                  : !v.seriesName.empty() ? v.seriesName + " book " + v.seriesNumber : "#" + std::to_string(v.bookNumber);
            auto it = std::find_if(out.begin(), out.end(), [&](const VersionBook& x) { return x.key == key; });
            if (it == out.end()) {
                VersionBook vb;
                vb.key = key;
                vb.title = v.bookTitle;
                vb.number = v.bookNumber;
                vb.seriesName = v.seriesName;
                vb.seriesNumber = v.seriesNumber;
                if (!v.seriesName.empty()) vb.atNumber = bookBySeries(lib, booksInOrder, v.seriesName, v.seriesNumber);
                else if (v.bookNumber >= 1 && v.bookNumber <= (int)booksInOrder.size()) vb.atNumber = booksInOrder[(size_t)v.bookNumber - 1];
                vb.found = v.bookTitle.empty() ? vb.atNumber : bookByTitle(lib, booksInOrder, v.bookTitle);
                out.push_back(vb);
                it = out.end() - 1;
            }
            ++it->versions;
            const std::string name = p.name.empty() ? b.name : p.name;
            if (std::find(it->pages.begin(), it->pages.end(), name) == it->pages.end()) it->pages.push_back(name);
        }
    }
    return out;
}

bool importExact(Library& lib, const Id& world, const Id& book, const std::vector<Batch>& pages, const std::vector<Id>& booksInOrder,
                 Import& out, const std::string& baseFolder, const std::map<std::string, Id>* versionBooks) {
    const Id scopeBook = world.empty() ? book : Id{};
    std::vector<Exact> parsed;
    for (const Batch& b : pages) parsed.push_back(readPage(b.text));
    // An entry by its exact name: of that kind, else any kind.
    auto find = [&](const std::string& name, const std::string& kind) -> Id {
        Id any;
        for (const Entry* e : lib.entriesOf(world, scopeBook)) {
            if (e->name != name) continue;
            if (e->kind == kind) return e->id;
            if (any.empty()) any = e->id;
        }
        return kind.empty() ? any : Id{};
    };
    std::set<Id> seen;
    auto note = [&](const Id& id) {
        if (std::find(out.made.begin(), out.made.end(), id) != out.made.end() || !seen.insert(id).second) return;
        if (const Entry* e = lib.entry(id)) {
            out.updated.push_back(id);
            out.before.push_back(*e);
            out.linksBefore.push_back(lib.linksOf(id));
        }
    };
    // Every page's entry first, so pages naming each other link up.
    std::vector<Id> ids;
    for (size_t i = 0; i < pages.size(); ++i) {
        Id id = !pages[i].into.empty() && lib.entry(pages[i].into) ? pages[i].into : find(pages[i].name, pages[i].kind);
        if (id.empty()) {
            id = lib.createEntry(world, scopeBook, pages[i].kind, pages[i].name);
            if (id.empty()) return false;
            out.made.push_back(id);
        }
        ids.push_back(id);
    }
    auto entryFor = [&](const std::string& name, const std::string& kind) -> Id {
        Id id = find(name, kind);
        if (id.empty() && !kind.empty()) id = find(name, {});
        if (id.empty()) {
            id = lib.createEntry(world, scopeBook, kind.empty() ? "character" : kind, name);
            if (!id.empty()) out.extra.push_back(id);
        }
        return id;
    };
    auto picture = [&](const std::string& path) -> std::string {
        if (path.empty()) return {};
        std::filesystem::path p = detail::u8path(path);
        if (p.is_relative() && !baseFolder.empty()) p = detail::u8path(baseFolder) / p;
        std::ifstream f(p, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        const std::string bytes = ss.str();
        if (!f || !looksLikePicture(bytes)) { out.missingPictures.push_back(path); return {}; }
        const std::string blob = lib.storeBlob(bytes);
        if (!blob.empty()) ++out.pictures;
        return blob;
    };
    for (size_t i = 0; i < pages.size(); ++i) {
        const Exact& p = parsed[i];
        const Entry* had = lib.entry(ids[i]);
        if (!had) continue;
        note(ids[i]);
        Entry e = *had;
        for (const std::string& u : p.unread) out.unread.push_back(e.name + ": " + u);
        e.aliases = p.aliases;
        // A rename chosen in the review takes the page's name; an entry matched by another name keeps its own (0.132).
        if (!pages[i].into.empty() && !pages[i].name.empty() && merge::nameKey(pages[i].name) != merge::nameKey(e.name)) {
            if (!pages[i].keepName) {
                out.renamed.push_back({e.id, e.name});
                e.name = pages[i].name;
            }
            else if (std::none_of(e.aliases.begin(), e.aliases.end(), [&](const std::string& a) { return merge::nameKey(a) == merge::nameKey(pages[i].name); }))
                e.aliases.push_back(pages[i].name);
        }
        e.pronunciation = p.pronunciation;
        // A picture symbol stays when the file names no symbol (an export without its pictures), as Picture does.
        if (!(p.symbol.empty() && !p.hasSymbolPicture && e.symbol.rfind("blob:", 0) == 0)) e.symbol = p.symbol;
        if (p.hasSymbolPicture) {
            const std::string b = picture(p.symbolPicture);
            e.symbol = b.empty() ? std::string() : "blob:" + b;
        }
        // Their scene break mark (0.122); a picture mark stays when the file names none, as the symbol does.
        if (!(p.breakMark.empty() && !p.hasBreakPicture && e.breakMark.rfind("blob:", 0) == 0)) e.breakMark = p.breakMark;
        if (p.hasBreakPicture) {
            const std::string b = picture(p.breakPicture);
            e.breakMark = b.empty() ? std::string() : "blob:" + b;
        }
        e.colour = p.colour.size() == 7 && p.colour[0] == '#' ? p.colour : std::string();
        e.palette = p.palette;   // (0.149)
        e.iconStyle = p.iconStyle;
        e.summary = p.summary;
        e.details = p.details;
        e.notes = p.notes;
        e.sections = p.sections;
        e.versions.clear();
        // Book versions (0.145): the book of the heading's title. A title that isn't here goes where the writer chose in
        // the preview (another book, a new one, or left out); never to a book by its number alone. A heading with no
        // title is placed by its number in the world's reading order.
        for (const auto& v : p.versions) {
            Id b = v.bookTitle.empty() ? Id{} : bookByTitle(lib, booksInOrder, v.bookTitle);
            const std::string key = !v.bookTitle.empty() ? v.bookTitle
                                  : !v.seriesName.empty() ? v.seriesName + " book " + v.seriesNumber : "#" + std::to_string(v.bookNumber);
            bool chosen = false;
            if (b.empty() && versionBooks)
                if (auto it = versionBooks->find(key); it != versionBooks->end()) { b = it->second; chosen = true; }
            if (b.empty() && !chosen && v.bookTitle.empty()) {   // no title: by its number (in its series, 0.147)
                if (!v.seriesName.empty()) b = bookBySeries(lib, booksInOrder, v.seriesName, v.seriesNumber);
                else if (v.bookNumber >= 1 && v.bookNumber <= (int)booksInOrder.size()) b = booksInOrder[(size_t)v.bookNumber - 1];
            }
            if (b.empty() || !lib.book(b)) {
                out.unread.push_back(e.name + ": a version for " + (!v.bookTitle.empty() ? "\"" + v.bookTitle + "\""
                                                                    : !v.seriesName.empty() ? v.seriesName + " book " + v.seriesNumber
                                                                                            : "book " + std::to_string(v.bookNumber)) +
                                     (chosen ? ", left out as chosen" : ", a book that isn't in this world: left out"));
                continue;
            }
            e.versions.push_back({v.part, b, v.only, v.replaces, v.text});
        }
        e.bookNotes.clear();
        for (const auto& [title, text] : p.bookNotes) {
            Id b = bookByTitle(lib, booksInOrder, title);
            if (b.empty()) b = std::string(kLaterBook) + title;   // kept until that book is here
            e.bookNotes.emplace_back(b, text);
        }
        e.revealed.clear();
        for (const auto& [k, title] : p.revealed) {
            const Id b = bookByTitle(lib, booksInOrder, title);
            if (b.empty()) out.unread.push_back(e.name + ": spoiler for a book that isn't here, " + title);
            else e.revealed.emplace_back(k, b);
        }
        if (p.hasPicture) e.imageBlob = picture(p.picture);
        if (p.hasHeader) e.headerBlob = picture(p.headerPicture);
        if (p.hasMap) e.mapBlob = picture(p.map);
        if (p.hasGallery) {
            std::vector<Entry::Picture> g;
            for (const auto& [path, caption] : p.gallery)
                if (const std::string b = picture(path); !b.empty()) g.push_back({b, caption});
            e.gallery = g;
        }
        if (p.hasPins) {
            e.pins.clear();
            for (const auto& pin : p.pins)
                if (const Id to = entryFor(pin.name, pin.kind); !to.empty()) e.pins.push_back({to, pin.x, pin.y});
        }
        if (!lib.updateEntry(e)) return false;
        if (p.hasQuotes) {   // chosen quotes (0.177): exactly the page's, each found by its book's and chapter's titles
            quotes::Set qs;
            qs.mode = quotes::validMode(p.quoteMode) ? p.quoteMode : std::string();
            const quotes::Set old = quotes::load(lib, e.id);
            for (const auto& q : p.quotes) {
                Id nodeId;
                for (const Id& bid : booksInOrder) {
                    if (!q.book.empty() && bookTitle(lib, bid) != q.book) continue;
                    for (const ManuscriptNode* n : lib.manuscriptOf(bid))
                        if (!n->deleted && n->title == q.chapter) { nodeId = n->id; break; }
                    if (!nodeId.empty()) break;
                }
                if (nodeId.empty()) { out.unread.push_back(e.name + ": a quote from a chapter that isn't here, " + q.chapter); continue; }
                quotes::Quote nq;
                nq.node = nodeId;
                nq.text = q.text;
                nq.trimStart = q.trimStart;
                nq.trimEnd = q.trimEnd;
                nq.id = quotes::newQuoteId();
                for (const auto& o2 : old.items) if (o2.node == nodeId && o2.text == q.text) nq.id = o2.id;   // the same quote keeps its id
                qs.items.push_back(nq);
            }
            quotes::save(lib, e.id, qs);
        }
        // The relationships this entry starts: exactly the page's.
        std::vector<std::tuple<Id, std::string>> want;
        for (const auto& k : p.links)
            if (const Id to = entryFor(k.name, k.kind); !to.empty()) {
                // A wording the bible doesn't know becomes one of the world's own, with its other side (0.150; was copied).
                const std::string label = reverseRelation(k.label).empty() ? lib.ensureRelation(e.worldId, e.worldId.empty() ? e.bookId : Id{}, k.label) : k.label;
                want.emplace_back(to, label.empty() ? k.label : label);
            }
        for (const EntryLink& l : lib.linksOf(e.id)) {
            if (l.from != e.id) continue;
            if (std::find(want.begin(), want.end(), std::make_tuple(l.to, l.label)) == want.end()) {
                note(l.to);
                lib.removeLink(l.from, l.to, l.label);
            }
        }
        const auto now = lib.linksOf(e.id);
        for (const auto& [to, label] : want) {
            const bool there = std::any_of(now.begin(), now.end(), [&](const EntryLink& l) { return l.from == e.id && l.to == to && l.label == label; });
            if (!there) {
                note(to);
                if (lib.addLink(e.id, to, label)) ++out.links;
            }
        }
    }
    // Pages that change nothing.
    for (size_t i = 0; i < out.updated.size(); ++i) {
        const Entry* now = lib.entry(out.updated[i]);
        const Entry& was = out.before[i];
        if (now && now->aliases == was.aliases && now->pronunciation == was.pronunciation && now->symbol == was.symbol && now->breakMark == was.breakMark && now->colour == was.colour && now->palette == was.palette &&
            now->iconStyle == was.iconStyle &&
            now->summary == was.summary && now->details == was.details && now->notes == was.notes && now->sections == was.sections &&
            now->bookNotes == was.bookNotes && now->versions == was.versions && now->revealed == was.revealed && now->imageBlob == was.imageBlob &&
            lib.linksOf(out.updated[i]).size() == out.linksBefore[i].size())
            ++out.unchanged;
    }
    return true;
}

// ------------------------------------------------------------------ relationship wordings (0.150)

namespace {
std::string lowerWords(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
std::string trimWords(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}
std::string cap(std::string s) { if (!s.empty()) s[0] = (char)std::toupper((unsigned char)s[0]); return s; }
}  // namespace

std::string relationWordsLine(const CustomRelation& r) {
    if (r.same) return r.label + " | same both ways";
    return r.label + " | other side: " + (r.reverse.empty() ? std::string("not set") : r.reverse);
}

std::vector<CustomRelation> relationWordsIn(const std::string& text) {
    std::vector<CustomRelation> out;
    bool in = false;
    for (std::string l : linesOf(text)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.rfind("# ", 0) == 0) { in = lowerWords(trimWords(l.substr(2))) == "kinds of relationship"; continue; }
        if (!in || l.rfind("## ", 0) == 0) { if (l.rfind("## ", 0) == 0) in = false; continue; }
        std::string t = trimWords(l);
        if (t.rfind("- ", 0) == 0) t = trimWords(t.substr(2));
        if (t.empty()) continue;
        CustomRelation r;
        if (const size_t bar = t.find('|'); bar != std::string::npos) {
            r.label = cap(trimWords(t.substr(0, bar)));
            std::string rest = trimWords(t.substr(bar + 1));
            const std::string low = lowerWords(rest);
            if (low == "same both ways" || low == "same" || low == "reads the same both ways") r.same = true;
            else {
                if (low.rfind("other side:", 0) == 0) rest = trimWords(rest.substr(11));
                if (lowerWords(rest) != "not set" && lowerWords(rest) != "not known") r.reverse = cap(rest);
            }
        } else if (const size_t sl = t.find(" / "); sl != std::string::npos) {
            r.label = cap(trimWords(t.substr(0, sl)));
            r.reverse = cap(trimWords(t.substr(sl + 3)));
            r.same = lowerWords(r.reverse) == lowerWords(r.label);
        } else continue;
        if (r.same) r.reverse = r.label;
        if (!r.label.empty()) out.push_back(r);
    }
    return out;
}

RelationCheck checkRelations(const Library& lib, const Id& world, const Id& book, const std::vector<Batch>& pages,
                             const std::vector<CustomRelation>& given) {
    RelationCheck out;
    const Id scope = world.empty() ? book : Id{};
    const auto own = lib.customRelations(world, scope);
    auto known = [&](const std::string& label) {
        if (!reverseRelation(label).empty()) return true;
        for (auto& r : relations()) if (lowerWords(r.label) == lowerWords(label)) return true;
        for (auto& c : own) if (lowerWords(c.label) == lowerWords(label) || (!c.reverse.empty() && lowerWords(c.reverse) == lowerWords(label))) return true;
        return false;
    };
    auto givenFor = [&](const std::string& label) -> const CustomRelation* {
        for (auto& g : given) if (lowerWords(g.label) == lowerWords(label)) return &g;
        return nullptr;
    };
    // The pages' links: (page name, label, other name).
    struct L { std::string from, label, to; };
    std::vector<L> links;
    for (const Batch& b : pages) {
        if (b.kindHeading) continue;
        if (b.exact) {
            const Exact p = readPage(b.text);
            for (const auto& k : p.links) links.push_back({b.name, k.label, k.name});
        } else {
            const Page p = parse(b.text);
            for (const auto& [label, value] : p.relations) {
                std::string rel = relationFor(b.kind, label);
                if (rel.empty()) rel = cap(trimWords(label));
                for (const std::string& nm : [&] {
                         std::vector<std::string> v;
                         std::string cur;
                         for (char c : value) { if (c == ',' || c == ';') { if (!trimWords(cur).empty()) v.push_back(trimWords(cur)); cur.clear(); } else cur += c; }
                         if (!trimWords(cur).empty()) v.push_back(trimWords(cur));
                         return v;
                     }())
                    links.push_back({p.name.empty() ? b.name : p.name, rel, nm});
            }
        }
    }
    // Labels not known yet.
    for (const L& l : links) {
        if (known(l.label) || std::any_of(out.fresh.begin(), out.fresh.end(), [&](const CustomRelation& f) { return lowerWords(f.label) == lowerWords(l.label); }))
            continue;
        CustomRelation r;
        if (const CustomRelation* g = givenFor(l.label)) r = *g;
        else {
            r.label = cap(trimWords(l.label));
            r.reverse = guessReverseRelation(r.label);
            r.same = !r.reverse.empty() && lowerWords(r.reverse) == lowerWords(r.label);
        }
        out.fresh.push_back(r);
    }
    // The other side's wording, with the file's and the guesses' too.
    auto reverseOf = [&](const std::string& label) -> std::string {
        if (const CustomRelation* g = givenFor(label)) return g->same ? g->label : g->reverse;
        for (auto& f : out.fresh) if (lowerWords(f.label) == lowerWords(label)) return f.same ? f.label : f.reverse;
        return lib.relationReverse(world, scope, label);
    };
    auto nameKey = [](const std::string& s) { return lowerWords(trimWords(s.substr(0, s.find(" ("))));  };
    std::set<std::string> said;
    for (size_t i = 0; i < links.size(); ++i) {
        const L& l = links[i];
        const std::string rev = reverseOf(l.label);
        if (rev.empty()) continue;
        // Said by another page of the file (the earlier one keeps it)...
        bool covered = false;
        std::string as;
        for (size_t j = 0; j < i && !covered; ++j)
            if (nameKey(links[j].from) == nameKey(l.to) && nameKey(links[j].to) == nameKey(l.from) && lowerWords(links[j].label) == lowerWords(rev)) {
                covered = true;
                as = links[j].label;
            }
        // ...or by the bible, on the other entry, when that entry isn't a page of the file.
        if (!covered) {
            const Entry* a = lib.findEntryNamed(world, scope, nameKey(l.from).empty() ? l.from : l.from.substr(0, l.from.find(" (")));
            const Entry* o = lib.findEntryNamed(world, scope, l.to.substr(0, l.to.find(" (")));
            const bool otherIsPage = std::any_of(pages.begin(), pages.end(), [&](const Batch& b) { return nameKey(b.name) == nameKey(l.to); });
            if (a && o && !otherIsPage)
                for (const EntryLink& x : lib.linksOf(o->id))
                    if (x.from == o->id && x.to == a->id && lowerWords(x.label) == lowerWords(rev)) { covered = true; as = x.label; }
        }
        if (!covered) continue;
        const std::string line = l.from + ": " + l.label + " \xE2\x86\x92 " + l.to + ", already said on " + l.to.substr(0, l.to.find(" (")) + " as " + as;
        if (said.insert(line).second) out.covered.push_back(line);
    }
    return out;
}

void applyRelationWords(Library& lib, const Id& world, const Id& book, const std::vector<CustomRelation>& words) {
    const Id scope = world.empty() ? book : Id{};
    auto list = lib.customRelations(world, scope);
    bool changed = false;
    for (const CustomRelation& w0 : words) {
        CustomRelation w = w0;
        w.label = cap(trimWords(w.label));
        if (w.label.empty() || !reverseRelation(w.label).empty()) continue;   // built in: its own wording stands
        if (w.same) w.reverse = w.label;
        auto it = std::find_if(list.begin(), list.end(), [&](const CustomRelation& c) { return lowerWords(c.label) == lowerWords(w.label); });
        if (it == list.end()) { list.push_back(w); changed = true; }
        else if (!(*it == w)) { *it = w; changed = true; }
    }
    if (changed) lib.setCustomRelations(world, scope, list);
}

// ------------------------------------------------------------------ the world's maps (0.169)

namespace {
std::string num(double v) { char b[40]; std::snprintf(b, sizeof b, "%.6g", v); return b; }
std::string plain(std::string s) { for (auto& c : s) if (c == '|' || c == '\n' || c == '\r') c = '/'; return trimWords(s); }
std::vector<std::string> splitBar(const std::string& s) {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (c == '|') { out.push_back(trimWords(cur)); cur.clear(); } else cur += c; }
    out.push_back(trimWords(cur));
    return out;
}
std::vector<double> numbers(const std::string& s) {
    std::vector<double> v; std::string cur;
    auto flush = [&] { if (!cur.empty()) { v.push_back(std::atof(cur.c_str())); cur.clear(); } };
    for (char c : s) { if (c == ',') flush(); else if (c != ' ') cur += c; }
    flush();
    return v;
}
bool startsWithKey(const std::string& line, const char* key, std::string& rest) {
    const std::string k = std::string(key) + ":";
    if (lowerWords(line.substr(0, k.size())) != lowerWords(k)) return false;
    rest = trimWords(line.substr(k.size()));
    return true;
}
}  // namespace

static bool parseScaleText(const std::string& r, double& sz, std::string& un) { return worldmaps::parseScale(r, sz, un); }

std::string mapsText(const Library& lib, const Id& world, const Id& book, const std::function<std::string(const std::string&)>& pictureFor) {
    const std::vector<worldmaps::Map> maps = worldmaps::load(lib, worldmaps::scopeOf(world, book));
    if (maps.empty()) return {};
    std::string t = "# Maps\n\n";
    auto viewName = [](const worldmaps::Map& m, const std::string& id) -> std::string {
        for (const auto& v : m.views) if (v.id == id) return plain(v.name);
        return {};
    };
    for (const auto& m : maps) {
        t += "## " + plain(m.name) + "\n";
        t += std::string("Shape: ") + (m.shape == "sphere" ? "Globe" : "Plane") + "\n";
        if (!m.realm.empty()) if (const Entry* r = lib.entry(m.realm)) t += "Realm: " + plain(r->name) + "\n";
        if (m.wrap) t += "Wraps: yes\n";
        if (!m.baseColour.empty()) t += "Base colour: " + m.baseColour + "\n";
        if (!m.baseTexture.empty()) if (const std::string f = pictureFor(m.baseTexture); !f.empty()) t += "Base texture: " + f + "\n";
        if (m.shape == "sphere") {
            t += "Globe size: " + num(m.globeSize * 100) + "\nNorth: " + num(m.north) + "\nTilt: " + num(m.tilt) + "\n";
            if (m.size > 0) t += "Scale: " + num(m.size) + " " + oneLine(m.unit) + "\n";
            t += "Covers: " + num(m.coverage) + " | " + num(m.centreLon) + " | " + num(m.centreLat) + "\n";
            if (m.fit == "stretch") t += "Stretch: yes\n";
        }
        for (const auto& v : m.views) t += "View: " + plain(v.name) + "\n";
        for (size_t i = 0; i < m.pieces.size(); ++i) {
            const auto& p = m.pieces[i];
            std::string file;
            if (p.submap.empty()) { file = pictureFor(p.blob); if (file.empty()) continue; }
            else { const worldmaps::Map* sm = nullptr; for (const auto& o : maps) if (o.id == p.submap) sm = &o; if (!sm) continue; file = plain(sm->name); }
            std::string l = p.layer ? (p.submap.empty() ? "Layer: " : "Layer map: ") : "Picture: ";
            l += file + " | " + plain(p.name) + " | " + num(p.x) + ", " + num(p.y) + ", " + num(p.w) + ", " + num(p.h);
            if (const std::string vn = viewName(m, p.view); !vn.empty()) l += " | view: " + vn;
            if (p.globeWidth > 0) l += " | globe: " + num(p.globeWidth) + ", " + num(p.globeLon) + ", " + num(p.globeLat);
            if (!p.attach.empty()) for (size_t k = 0; k < m.pieces.size(); ++k) if (m.pieces[k].id == p.attach) l += " | on picture: " + std::to_string(k + 1);
            if (p.opacity < 1) l += " | opacity: " + num(p.opacity);
            if (p.fadeIn > 0) l += " | fade in: " + num(p.fadeIn);
            if (p.locked) l += " | locked";
            if (!p.visible) l += " | hidden";
            t += l + "\n";
        }
        t += "\n";
    }
    return t;
}

MapsImport importMaps(Library& lib, const Id& world, const Id& book, const std::string& text, const std::string& baseFolder) {
    MapsImport out;
    std::vector<std::string> lines;
    { std::istringstream in(text); std::string l; while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); lines.push_back(l); } }
    size_t i = 0;
    while (i < lines.size() && !(lines[i].rfind("# ", 0) == 0 && lowerWords(trimWords(lines[i].substr(2))) == "maps")) ++i;
    if (i >= lines.size()) return out;
    ++i;
    std::vector<std::vector<std::string>> sections;   // each: name, then its lines
    for (; i < lines.size(); ++i) {
        const std::string& l = lines[i];
        if (l.rfind("# ", 0) == 0) break;
        if (l.rfind("## ", 0) == 0) { sections.push_back({trimWords(l.substr(3))}); continue; }
        if (!sections.empty() && !trimWords(l).empty()) sections.back().push_back(trimWords(l));
    }
    if (sections.empty()) return out;
    const std::string scope = worldmaps::scopeOf(world, book);
    std::vector<worldmaps::Map> maps = worldmaps::load(lib, scope);
    auto picture = [&](const std::string& path) -> std::string {
        if (path.empty()) return {};
        std::filesystem::path p = detail::u8path(path);
        if (p.is_relative() && !baseFolder.empty()) p = detail::u8path(baseFolder) / p;
        std::ifstream f(p, std::ios::binary);
        std::stringstream ss; ss << f.rdbuf();
        const std::string bytes = ss.str();
        if (!f || !looksLikePicture(bytes)) { out.missingPictures.push_back(path); return {}; }
        const std::string blob = lib.storeBlob(bytes);
        if (!blob.empty()) ++out.pictures;
        return blob;
    };
    // Every map gets its place (and id) first, so a map placed on another can name it.
    std::vector<size_t> at;
    for (const auto& sec : sections) {
        size_t k = 0;
        for (; k < maps.size(); ++k) if (merge::nameKey(maps[k].name) == merge::nameKey(sec[0])) break;
        if (k == maps.size()) { worldmaps::Map m; m.id = worldmaps::newId(); maps.push_back(m); ++out.made; } else ++out.replaced;
        worldmaps::Map fresh; fresh.id = maps[k].id; fresh.name = sec[0];
        maps[k] = fresh;
        at.push_back(k);
    }
    for (size_t s = 0; s < sections.size(); ++s) {
        worldmaps::Map& m = maps[at[s]];
        const auto& sec = sections[s];
        std::string r;
        for (size_t n = 1; n < sec.size(); ++n) {
            const std::string& l = sec[n];
            if (startsWithKey(l, "Shape", r)) m.shape = lowerWords(r) == "globe" || lowerWords(r) == "sphere" ? "sphere" : "plane";
            else if (startsWithKey(l, "Realm", r)) { if (const Entry* e = lib.findEntryNamed(world, book, r)) m.realm = e->id; }
            else if (startsWithKey(l, "Wraps", r)) m.wrap = lowerWords(r) == "yes";
            else if (startsWithKey(l, "Base colour", r)) m.baseColour = r;
            else if (startsWithKey(l, "Base texture", r)) m.baseTexture = picture(r);
            else if (startsWithKey(l, "Globe size", r)) m.globeSize = std::atof(r.c_str()) / 100;
            else if (startsWithKey(l, "North", r)) m.north = std::atof(r.c_str());
            else if (startsWithKey(l, "Tilt", r)) m.tilt = std::atof(r.c_str());
            else if (startsWithKey(l, "Covers", r)) {
                const auto f = splitBar(r);
                if (f.size() > 0) m.coverage = std::atof(f[0].c_str());
                if (f.size() > 1) m.centreLon = std::atof(f[1].c_str());
                if (f.size() > 2) m.centreLat = std::atof(f[2].c_str());
            }
            else if (startsWithKey(l, "Scale", r)) { double sz; std::string un; if (parseScaleText(r, sz, un)) { m.size = sz; m.unit = un; } }
            else if (startsWithKey(l, "Stretch", r)) m.fit = lowerWords(r) == "yes" ? "stretch" : "";
            else if (startsWithKey(l, "View", r)) { worldmaps::View v; v.id = worldmaps::newId(); v.name = r; m.views.push_back(v); }
        }
        // Pieces after the views exist; "on picture" numbers count pieces in file order.
        std::vector<std::pair<size_t, int>> attach;
        for (size_t n = 1; n < sec.size(); ++n) {
            const std::string& l = sec[n];
            bool layer = false, isMap = false;
            if (startsWithKey(l, "Picture", r)) {}
            else if (startsWithKey(l, "Layer map", r)) { layer = true; isMap = true; }
            else if (startsWithKey(l, "Layer", r)) layer = true;
            else continue;
            const auto f = splitBar(r);
            if (f.size() < 3) continue;
            worldmaps::Piece p;
            p.id = worldmaps::newId(); p.layer = layer; p.name = f[1];
            if (isMap) {
                for (const auto& o : maps) if (merge::nameKey(o.name) == merge::nameKey(f[0])) p.submap = o.id;
                if (p.submap.empty()) continue;
            } else { p.blob = picture(f[0]); if (p.blob.empty()) continue; }
            const auto rc = numbers(f[2]);
            if (rc.size() == 4) { p.x = rc[0]; p.y = rc[1]; p.w = rc[2]; p.h = rc[3]; }
            int on = 0;
            for (size_t k = 3; k < f.size(); ++k) {
                std::string v;
                if (startsWithKey(f[k], "view", v)) { for (const auto& vw : m.views) if (merge::nameKey(vw.name) == merge::nameKey(v)) p.view = vw.id; }
                else if (startsWithKey(f[k], "globe", v)) { const auto g = numbers(v); if (g.size() == 3) { p.globeWidth = g[0]; p.globeLon = g[1]; p.globeLat = g[2]; } }
                else if (startsWithKey(f[k], "on picture", v)) on = std::atoi(v.c_str());
                else if (startsWithKey(f[k], "opacity", v)) p.opacity = std::atof(v.c_str());
                else if (startsWithKey(f[k], "fade in", v)) p.fadeIn = std::atof(v.c_str());
                else if (lowerWords(f[k]) == "locked") p.locked = true;
                else if (lowerWords(f[k]) == "hidden") p.visible = false;
            }
            m.pieces.push_back(p);
            if (on > 0) attach.emplace_back(m.pieces.size() - 1, on);
        }
        // "on picture: N" counted every Picture/Layer line, including ones skipped for a missing picture; the common case has none.
        for (const auto& [pi, on] : attach)
            if (on >= 1 && (size_t)on <= m.pieces.size() && (size_t)(on - 1) != pi) m.pieces[pi].attach = m.pieces[on - 1].id;
    }
    worldmaps::save(lib, scope, maps);
    return out;
}

}  // namespace studio::paste
