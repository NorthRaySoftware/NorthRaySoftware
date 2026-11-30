// Writing Studio 0.136: a bible page as it stands in a book. Each part (the summary, the details, a section) has its
// general text and book versions (Entry::versions): "from book N" carries on into later books, "only in book N" is that
// book's alone; each adds to the text before it or replaces it. Details merge by label: a version's "Title: Admiral"
// replaces (or adds to) the Title line only.
#pragma once

#include "studio/library.hpp"

#include <map>
#include <string>
#include <vector>

namespace studio::asof {

// The world's books as book versions see them (0.147): the reading order (each series in its reading order, then the
// books in no series), and for each book its series and number there. "From book N on" carries through the rest of
// its own series only; a book in no series is a series of its own. Made from a plain list (no series known), every
// book is in one series, as before 0.147.
struct Shelf {
    std::vector<Id> order;
    std::map<Id, Id> group;                 // book -> its series (the first it's in), or the book itself when in none
    std::map<Id, std::string> seriesName;   // book -> its series' name ("" in none)
    std::map<Id, std::string> number;       // book -> its number in the series ("2", "2.5"; its place when unnumbered)
    Shelf() = default;
    Shelf(std::vector<Id> o) : order(std::move(o)) {}   // NOLINT: a plain list converts
    Id groupOf(const Id& book) const { auto it = group.find(book); return it == group.end() ? Id("*") : it->second; }
    bool knowsSeries() const { return !group.empty(); }
    // "The Harbour Trilogy 2", or "" for a book in no series (or when no series are known).
    std::string seriesLabel(const Id& book) const;
};
Shelf shelfOf(const Library& lib, const Id& world, const Id& book);

// The part's text in `book` (`order`: the world's books in reading order). An empty book: the general text.
std::string partIn(const Entry& e, const std::string& part, const std::string& general, const Id& book, const Shelf& order);
// The whole entry as it stands in `book`: summary, details and sections resolved, versions cleared, spoilers revealed in
// later books taken out, and only the notes for that book and those before it.
Entry entryIn(const Entry& e, const Id& book, const Shelf& order);
// The part's text in each book in reading order, and whether it changed there (for a page's timeline).
struct Step { Id book; std::string text; bool changed = false; };
std::vector<Step> timeline(const Entry& e, const std::string& part, const std::string& general, const Shelf& order);
// The parts of an entry that have versions, in page order ("summary", "details", then sections).
std::vector<std::string> partsWithVersions(const Entry& e);
// "Section: Appearance" / "Summary" / "Details" for a part key.
std::string partLabel(const std::string& part);
// The general text of a part.
std::string generalText(const Entry& e, const std::string& part);

// A part's book versions for an all-books export (0.142), in reading order, each with its label: "In book 2: Title
// (adds)" for one book's alone, "From book 2 on: Title (replaces)" for one that carries on. Book-only versions with
// the same text next to each other in reading order are one: "In books 1 and 2: …". Versions for a book that's
// gone are left out.
struct Labelled { std::string label, text; bool replaces = false; };
std::vector<Labelled> labelledVersions(const Library& lib, const Entry& e, const std::string& part, const Shelf& order);
// 0.147: with series known, labels name the series: "In The Mountain Duology 1: The First Pass (adds)", "From The Harbour
// Trilogy 2 on: …", "In The Mountain Duology 1 and 2 (adds)"; a book in no series by its title alone ("In The Quiet
// Garden (adds)").

}  // namespace studio::asof
