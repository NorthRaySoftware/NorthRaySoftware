// Editorial tools (Milestone 9): comparing two texts, and checking a book's
// names against its world's bible.
#pragma once

#include "studio/library.hpp"

#include <cstdint>
#include <optional>
#include <map>
#include <string>
#include <vector>

namespace studio::review {

// ------------------------------------------------------------- comparing

struct DiffPart {
    enum Kind { Same, Added, Removed } kind = Same;
    std::string text;
};

// Plain text before and after, compared paragraph by paragraph and, within a
// changed paragraph, word by word. Paragraph breaks are kept as "\n\n" in the parts.
std::vector<DiffPart> diffText(const std::string& before, const std::string& after);

struct DiffStats {
    std::int64_t added = 0, removed = 0;   // words
    bool changed() const { return added || removed; }
};
DiffStats stats(const std::vector<DiffPart>& parts);

// --------------------------------------------------------------- names

struct NameIssue {
    enum Kind {
        Variant,    // looks like a misspelling of an entry's name ("Marren" for "Maren")
        Unknown,    // used often, but not in the world's bible
    } kind = Unknown;
    std::string name;
    int count = 0;
    std::string like;                 // Variant: the name it looks like
    Id entryId;                       // Variant: that entry
    std::vector<Id> nodes;            // where it appears, in order
};

// Names (words capitalised in the middle of a sentence, and never written in
// lower case) across a book's chapters and scenes, checked against the
// entries of its world or of the independent book.
std::vector<NameIssue> nameChecks(const Library& lib, const Id& bookId);

// Names in the bible that are easy to mix up (0.152): two characters or creatures (or places, or groups) whose names start
// alike and differ by a letter or two, share the same first and last letters at the same length, or rhyme. Compared by each
// entry's name (its first word, and the whole name when it has more than one word) and its aliases.
struct NameClash {
    Id a, b;
    std::string nameA, nameB;   // the two names that clash (an alias, or a first name)
    std::string why;            // "Same first letter, one letter apart", "Start and end alike", "Rhyme"
};
std::vector<NameClash> nameClashes(const Library& lib, const Id& bookId);

// ----------------------------------------------------------- continuity

// The world bible checked against itself and the manuscripts (a world's, or an independent book's).
struct FactIssue {
    Id entry;
    std::string label;       // "Eyes", "Hair", "Age", or the detail's own label
    std::string bible;       // what the bible says
    std::string other;       // what disagrees: another line in the bible, or the words in the text
    bool inBible = false;    // two lines of the entry's details disagree (often after merging copies)
    Id bookId, nodeId;       // where the text says it
    std::string snippet;     // the sentence
    // 0.86: an Age that disagrees with the age worked out from the calendar; `note` says so in words, and `bible`
    // holds the typed Age.
    bool worked = false;
    std::string note;
    std::string key() const; // to remember "it's fine"
};
// Time between chapters (0.86): a chapter's opening says how long after the one before it it is ("over a year later",
// "three days later", "the next morning"), and the dates on Planning's timeline say otherwise.
struct GapIssue {
    Id bookId, nodeId, prevId;
    std::string said;        // the words, as written
    std::string actual;      // "9 months (from 3 Frostmoon 2033 TA to 12 Thaw 2033 TA)"
    std::string snippet;     // the sentence
    std::string key() const;
};
// A bible name written with the wrong capitals in the text (0.86): "mimic" for the Mimic, "rebirth" for Rebirth.
struct CapsIssue {
    Id entry;
    std::string name;        // as the bible writes it
    std::string written;     // as the text writes it, the first time
    int count = 0;           // how many times, over all the books
    Id bookId, nodeId;       // the first
    std::string snippet;
};
struct Continuity {
    std::vector<FactIssue> facts;
    std::vector<Id> unused;  // entries whose names never appear in the manuscripts
    std::vector<GapIssue> gaps;
    std::vector<CapsIssue> capitals;
};
// The gap a chapter's opening words give ("over a year later" -> at least 365.25 days), against the days between two
// dates; empty when it fits (or the words give no gap). `unitDays`: a day, week, month and year in the calendar.
// Exposed for tests.
struct GapWords { std::string said; double lo = 0, hi = 0; };   // in days; hi < 0: no upper bound
std::optional<GapWords> gapWords(const std::string& opening, double week, double month, double year);
Continuity continuityChecks(const Library& lib, const Id& worldId, const Id& bookId = {});

int editDistance(const std::u32string& a, const std::u32string& b, int limit);

// Changes every whole-word use of `from` to `to` in a book's chapters and scenes (exact case;
// "Stienriket's" too). Each changed chapter keeps its old text as a saved version first.
// Returns how many uses were changed; `nodes` gets the chapters that changed.
int replaceName(Library& lib, const Id& bookId, const std::string& from, const std::string& to, std::vector<Id>* nodes = nullptr);
// The same, in one piece of text (for tests and the editor's open chapter).
std::string replaceWholeWord(const std::string& text, const std::string& from, const std::string& to, int& count);

// ------------------------------------------------------------- review copies

// The book as one HTML file for a beta reader: `templateHtml` (web/review-copy.html) with the
// chapters, title and a fresh copy id filled in. Pictures go inside the file. "" with `error` set.
std::string makeReviewCopy(const Library& lib, const Id& bookId, const std::string& templateHtml, std::string& error);

struct ImportReport {
    std::string reader;
    int placed = 0;       // on the words they were about
    int unplaced = 0;     // on a whole chapter, or on words changed since
    int skipped = 0;      // chapters since deleted, empty comments
    std::vector<Id> nodes;   // the chapters that got comments
    std::string error;
};
// A reader's comments file (.nrcomments): each comment becomes a Studio comment from them, marked
// on the words it was about (found by the words and what's around them).
ImportReport importReviewComments(Library& lib, const Id& bookId, const std::string& fileText);

// ------------------------------------------------- comments as text (0.122)

// The book's comments (not its set-ups and pay-offs, which go in the plan) as blocks of text, one each:
//   Comment: Jo Editor | Is this too much?      ("who | what they said", or just what was said)
//   Chapter: The Cellar
//   Words: the lock had been forced from the inside   (none: on the whole chapter)
//   Resolved: yes                                      (only when it is)
// Further lines after the Comment: line carry on its text. In Markdown, "## Comment: …".
std::string commentsText(const Library& lib, const Id& bookId);
struct CommentsImport {
    int added = 0, already = 0;            // made; the same comment on the same words already there
    std::vector<std::string> notFound;     // what couldn't be placed, and why (nothing is made for them)
    std::vector<Id> nodes;                 // chapters that got comments
    std::vector<std::string> commentIds;   // for Undo
    std::map<Id, std::string> before;      // chapters' text before (the comments mark the words)
};
// `dryRun`: only says what would happen.
bool importCommentsText(Library& lib, const Id& bookId, const std::string& text, CommentsImport& out, bool dryRun);
void undoCommentsImport(Library& lib, const CommentsImport& done);

// ------------------------------------------------- straight quotes (0.110)

// Straight quotes and apostrophes, "--" and "..." left in a book's text (pasted from elsewhere, or imported), as typing
// would have made them curly quotes, a dash and an ellipsis. Not in code.
struct QuoteIssue {
    Id nodeId;
    std::string title;
    int count = 0;              // straight quotes, -- and ...
    std::string snippet;        // around the first
};
std::vector<QuoteIssue> straightQuotes(const Library& lib, const Id& bookId);
// The same rules as typing and pasting: " and ' turn after a space, an opening bracket or a dash into opening quotes and
// otherwise closing ones (so an apostrophe is ’), "--" into an em dash, "..." into an ellipsis. `before`: the character
// before the text ("" the start of a paragraph).
std::string typographic(const std::string& text, const std::string& before = {});
// Every one fixed in a document (its JSON), or in the book's chapters (`only`: those); returns what changed, for undoing.
std::string fixQuotes(const std::string& docJson, int* changed = nullptr);
std::vector<std::pair<Id, std::string>> fixStraightQuotes(Library& lib, const Id& bookId, const std::vector<Id>& only = {});

// Marks `quote` (whitespace-insensitive; the occurrence that best matches `prefix`/`suffix`) in a
// document with a comment mark `id`. False if it isn't there.
bool markQuote(std::string& docJson, const std::string& quote, const std::string& prefix, const std::string& suffix, const std::string& id);
// markQuote, and when the words aren't there as typed, the same words in any case (0.122: "the lock" at the start of a
// sentence is "The lock"). For words typed by hand in an imported file.
bool markWords(std::string& docJson, const std::string& words, const std::string& id);

}  // namespace studio::review
