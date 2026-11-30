// Writing Studio 0.120: the Word round trip. A Word file that comes back from an editor: their comments become Studio
// comments on the same words, and their tracked changes are kept for reviewing one by one (accept or reject), each
// accepted change made in the chapter's text. Chapters are matched by their titles. Portable and unit-tested.
#pragma once

#include "studio/library.hpp"

#include <string>
#include <vector>

namespace studio::wordreturn {

// One tracked change: in the chapter's text, `removed` (may be empty) became `added` (may be empty), between `before`
// and `after` (the original words either side in the same paragraph).
struct Change {
    std::string id;              // 12 hex digits
    Id nodeId;                   // the chapter (or a scene page in it) the change is in
    std::string chapter;         // its title when imported, for the list
    std::string removed, added;
    std::string before, after;
    std::string author, date;
    // A whole paragraph: 1 the editor added it (after the paragraph ending in `before`), 2 they deleted it.
    int paragraph = 0;
};

struct Report {
    bool ok = false;
    std::string error;
    int chapters = 0;                    // chapters in the file matched to the book's
    int commentsPlaced = 0;              // on the words they were made on
    int commentsUnplaced = 0;            // on the chapter only (the words have changed since, or span paragraphs)
    int changes = 0;                     // tracked changes added for review
    std::vector<std::string> unmatched;  // headings in the file that match no chapter
    std::vector<std::string> authors;    // who commented or changed things
    std::vector<Id> nodes;               // chapters that got comments
};

// Reads an editor's Word file: adds its comments to the book now, and appends its tracked changes to the book's list
// waiting for review (pending()). The text isn't changed until a change is accepted.
Report importWord(Library& lib, const Id& bookId, const std::string& docxBytes);

// The changes waiting for review (a library setting per book), and saving that list.
std::vector<Change> pending(const Library& lib, const Id& bookId);
bool setPending(Library& lib, const Id& bookId, const std::vector<Change>& changes);

// Makes the change in a document (JSON). False when the words around it can't be found any more.
bool apply(std::string& docJson, const Change& c);
// Accepts a change: made in its chapter (or a scene page of it), the text before kept as a version, and taken off the
// list. False (and left on the list) when it can't be found.
bool accept(Library& lib, const Id& bookId, const std::string& changeId);
// Rejects a change: taken off the list, the text left as it is.
bool reject(Library& lib, const Id& bookId, const std::string& changeId);

// Matching a heading in a Word file to a chapter title: "Chapter One" and "Chapter 1", or the title alone ("The Road"
// for "Chapter 3: The Road"), whatever the case, quotes or punctuation.
bool titlesMatch(const std::string& heading, const std::string& chapterTitle);

}  // namespace studio::wordreturn
