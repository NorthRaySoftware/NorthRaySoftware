// Writing Studio: the bible as Markdown that Import many pages reads back exactly (0.95). Portable and tested.
//
// The file starts with a marker line (kExportMark). Kinds are "# Characters" headings, entries "## Name", their parts
// "### Summary", "### Details", "### Section: Appearance", "### Notes per book" (a "#### Book title" each), "### Family",
// "### Relationships", "### Notes", "### Spoilers", "### Gallery" and "### Map pins"; fields under the entry's heading
// ("Kind:", "Other name:", one a line, "How it's said:", "Symbol:", "Picture:", "Header picture:", "Map:"). Text is
// kept as written, a line at a time: a line starting with # or \ has a \ put before it, taken off again on import.
// Parts the app works out (Appears in, ages, excerpts) can be added for reading, under headings marked "(generated:
// not imported)", which the import skips.
//
// Imported, a page sets its entry to exactly what it says: other names, how it's said, symbol, summary, details,
// sections (in order), notes per book, notes, spoilers and the relationships it starts (absent parts are empty).
// Pictures, the map and its pins change only when the page has them. So exporting and importing the same file
// changes nothing.
#pragma once

#include "studio/entry_paste.hpp"
#include "studio/library.hpp"

#include <map>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace studio::paste {

constexpr const char* kExportMark = "<!-- NorthRay Writing Studio bible export";

struct MarkdownOptions {
    std::vector<std::string> kinds;     // only these kinds ("" = every kind)
    std::vector<Id> entries;            // only these entries (empty = all of the kinds chosen)
    bool generated = false;             // add Appears in, ages and excerpts, for reading (not imported)
    std::string picturesFolder = "pictures";   // where pictures go, beside the file ("" = no pictures)
    Time exportedAt = 0;                // 0.132: the date written in the header ("Exported: …"); 0 = now
    Id asOf;                            // 0.136: every page as it stands in this book (no versions, no later spoilers)
};
struct MarkdownExport {
    std::string text;
    std::vector<std::pair<std::string, std::string>> pictures;   // blob -> path relative to the file, to be copied there
    int entries = 0;
};
MarkdownExport exportMarkdown(const Library& lib, const Id& world, const Id& book, const MarkdownOptions& options = {});

// Whether text is such an export (its first line that isn't blank is the marker).
bool isMarkdownExport(const std::string& text);
// The export's pages, one Batch each (`exact` set), for importPages and previewImport.
std::vector<Batch> exportPages(const std::string& text);
// An export page's other names, and its written text (summary, details, sections, notes) for comparing (0.132).
std::vector<std::string> exportPageAliases(const std::string& pageText);
std::string exportPageText(const std::string& pageText);
// Used by importPages for exact pages. `versionBooks` (0.145): the writer's choice for each book a version names that
// isn't found by its title (see versionBooks below), by key: the book, or empty to leave its versions out.
bool importExact(Library& lib, const Id& world, const Id& book, const std::vector<Batch>& pages, const std::vector<Id>& booksInOrder,
                 Import& out, const std::string& baseFolder, const std::map<std::string, Id>* versionBooks = nullptr);

// The books the pages' book versions name (0.145), for the import's preview. A version's heading gives a title and a
// place: since 0.147 its series and number there ("#### Only in The Harbour Trilogy book 2: The Second Siege"; "Only in:
// Title" for a book in no series); before, a number through the whole world ("#### Only in book 2: …"), still read. A version goes to the book of its
// title; never to a book by its number alone unless its heading gives no title. Unfound titles wait for the writer.
struct VersionBook {
    std::string key;                    // the title, or "#N" for a heading with no title
    std::string title;
    int number = 0;                     // the older heading's place through the whole world
    std::string seriesName, seriesNumber;   // 0.147: "Only in The Harbour Trilogy book 2: …"
    int versions = 0;                   // how many versions name it
    std::vector<std::string> pages;     // the pages they're on
    Id found;                           // the book of that title (or, for a heading with no title, at that number)
    Id atNumber;                        // the book at that number here, if any (a suggestion, never used by itself)
};
std::vector<VersionBook> versionBooks(const Library& lib, const std::vector<Batch>& pages, const std::vector<Id>& booksInOrder);

// Relationship wordings (0.150). An export starts with the world's own kinds of relationship, a line each, under
// "# Kinds of relationship": "- Admires | other side: Admired by", "- Similar to | same both ways", "- Haunts | other side:
// not set". Also read: "- Admires / Admired by".
std::vector<CustomRelation> relationWordsIn(const std::string& text);
std::string relationWordsLine(const CustomRelation& r);
// What an import does to relationships: each label its pages use that the world doesn't know yet (the file's own other side
// when it gives one, else a guess, else not known), and each line already said from the other side, by the file's other
// pages or by the bible ("Harbour: Includes → Isla's House, already said there as Part of").
struct RelationCheck {
    std::vector<CustomRelation> fresh;
    std::vector<std::string> covered;
};
RelationCheck checkRelations(const Library& lib, const Id& world, const Id& book, const std::vector<Batch>& pages,
                             const std::vector<CustomRelation>& given);
// Puts wordings into the world's own kinds (a built-in label is left as it is), the given ones winning.
void applyRelationWords(Library& lib, const Id& world, const Id& book, const std::vector<CustomRelation>& words);

// The world's maps (0.169). An export has a "# Maps" part: a "## <map name>" for each, then lines
//   Shape: Globe | Plane      Realm: <entry name>      Wraps: yes      Base colour: #RRGGBB      Base texture: <picture>
//   Globe size: 80 (per cent)  North: 15  Tilt: 23.5   Covers: <width> | <longitude> | <latitude>   Stretch: yes
//   View: Terrain             (one line a view, in order)
//   Picture: <file> | <name> | x, y, w, h | view: Terrain | globe: width, longitude, latitude
//   Layer: <file> | <name> | x, y, w, h | view: .. | on picture: 2 | opacity: 0.5 | fade in: 4 | locked | hidden
//   Layer map: <map name> | <name> | x, y, w, h | on picture: 1 | opacity ... (another map placed on this one)
// Importing a map with a name the world already has replaces that map.
std::string mapsText(const Library& lib, const Id& world, const Id& book, const std::function<std::string(const std::string& blob)>& pictureFor);
struct MapsImport {
    int made = 0, replaced = 0, pictures = 0;
    std::vector<std::string> missingPictures;
};
// Reads the "# Maps" part of an export (nothing if there is none) into the world's maps.
MapsImport importMaps(Library& lib, const Id& world, const Id& book, const std::string& text, const std::string& baseFolder);

}  // namespace studio::paste
