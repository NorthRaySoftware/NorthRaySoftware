// Writing Studio 0.136: a bible page as it stands in a book. Each part (the summary, the details, a section) has its
// general text and book versions (Entry::versions): "from book N" carries on into later books, "only in book N" is that
// book's alone; each adds to the text before it or replaces it. Details merge by label: a version's "Title: Admiral"
// replaces (or adds to) the Title line only.
#pragma once

#include "studio/library.hpp"

#include <string>
#include <vector>

namespace studio::asof {

// The part's text in `book` (`order`: the world's books in reading order). An empty book: the general text.
std::string partIn(const Entry& e, const std::string& part, const std::string& general, const Id& book, const std::vector<Id>& order);
// The whole entry as it stands in `book`: summary, details and sections resolved, versions cleared, spoilers revealed in
// later books taken out, and only the notes for that book and those before it.
Entry entryIn(const Entry& e, const Id& book, const std::vector<Id>& order);
// The part's text in each book in reading order, and whether it changed there (for a page's timeline).
struct Step { Id book; std::string text; bool changed = false; };
std::vector<Step> timeline(const Entry& e, const std::string& part, const std::string& general, const std::vector<Id>& order);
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
std::vector<Labelled> labelledVersions(const Library& lib, const Entry& e, const std::string& part, const std::vector<Id>& order);

}  // namespace studio::asof
