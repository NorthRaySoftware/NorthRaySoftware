// Writing Studio and NorthRay Glyph (suite 0.190, Glyph 0.3): which books use which Glyph symbols, and each book's own
// copy of the sets it uses, so a symbol can change in Glyph without changing a published book, and a book still prints
// when a set is deleted or moved. Portable and tested; the app reads Glyph's shared folder (with glyphcore) and passes
// it in, and writes the usage list back for Glyph to show.
#pragma once

#include "studio/library.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace studio::glyphlink {

// A symbol and a set from NorthRay Glyph's catalogue, as Writing Studio needs them.
struct Char {
    std::uint32_t code = 0;
    std::string name, description;
    bool operator==(const Char& o) const { return code == o.code && name == o.name && description == o.description; }
};
struct Set {
    std::string font;    // the font's file name in the shared folder ("isle-marks.ttf"): the set's key
    std::string path;    // its full path
    std::string name, world;   // world: a Writing Studio world's id, "" for every world
    std::vector<Char> chars;
};

// The Glyph characters a book uses (out of `codes`): in its text (every chapter, scene and part), the typed symbols and
// scene-break marks of its world's entries (or its own, for a book without a world), its design's scene-break mark,
// and its chapter headers' symbols.
std::set<std::uint32_t> usedIn(const Library& lib, const Id& bookId, const std::set<std::uint32_t>& codes);

// A book's copy of a set: the font stored in the library (`blob`), what it held when copied, and whether the book keeps
// it as it is (`kept`) rather than following Glyph. `missing`: the set is no longer in Glyph's folder.
struct Copy {
    std::string font, name, blob;
    bool kept = false, missing = false;
    std::vector<Char> chars;
};
struct BookCopies {
    std::map<std::string, Copy> sets;   // by font file
};
BookCopies copiesOf(const Library& lib, const Id& bookId);   // the setting "glyph:<book>"
void saveCopies(Library& lib, const Id& bookId, const BookCopies& c);

// A book keeps its copy of a set as it is now, or follows Glyph again (from Glyph, or Typesetting).
struct Request { Id book; std::string font; bool keep = true; };

struct BookUse {
    Id id;
    std::string title, world;
    bool published = false;
    std::vector<std::pair<std::string, std::uint32_t>> uses;   // (font, code)
    std::vector<std::string> kept;                             // fonts it keeps its own copy of
};
struct SyncResult {
    bool changed = false;                                      // any book's copies changed
    std::vector<std::pair<Id, std::string>> newlyMissing;      // (book, set name): a set gone from Glyph since the last time
    std::vector<BookUse> books;                                // every book using Glyph symbols, for Glyph's usage list
};
// Brings every book's copies up to date. Requests come first (so a book asked to keep its copy keeps the one it has).
// A book using a set's characters gets a copy of its font, which follows Glyph unless kept; a set gone from Glyph is
// marked missing and the book keeps printing from its copy; a copy no longer used and not kept is let go.
// `readFile` reads a font (the app's shared folder); the default reads it from disk.
SyncResult sync(Library& lib, const std::vector<Set>& sets, const std::vector<Request>& requests,
                const std::function<std::string(const std::string& path)>& readFile = {});

// The fonts and characters a book's symbols come from: its copies first (as stored in the library), then Glyph's own
// for sets it has no copy of. For the typesetter and the ebook.
struct BookSymbols {
    std::vector<std::string> fonts;   // full paths
    struct Info { std::string font, name, description; };
    std::map<std::uint32_t, Info> chars;
};
BookSymbols symbolsFor(const Library& lib, const Id& bookId, const std::vector<Set>& sets);

// The sets a chooser offers for a book in `world`: that world's first, then those for every world; other worlds' last
// (`others` true) or left out.
std::vector<const Set*> setsFor(const std::vector<Set>& sets, const std::string& world, bool others = false);

// A short code's name for a symbol: its name in lower case with dashes ("Crossed Swords" -> "crossed-swords").
std::string shortName(const std::string& name);

}  // namespace studio::glyphlink
