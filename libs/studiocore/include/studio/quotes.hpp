#pragma once
// Chosen bible quotes (0.165): passages the author picks from the manuscript for a character or creature, kept with the
// entry (setting "quotes:<entry>"). Each remembers its chapter and its words, so it finds its place again when the
// chapter changes, and says so when the words are gone.
#include <string>
#include <vector>

#include "studio/library.hpp"

namespace studio::quotes {

struct Quote {
    std::string id;
    Id node;                 // the chapter or scene it's from
    std::string text;        // the words as chosen (one line, single spaces)
    int trimStart = 0;       // words taken off its start and end when shown
    int trimEnd = 0;
    bool operator==(const Quote&) const = default;
};

// How an entry uses them. "" follows the world's setting.
//   "chosen-else-auto": the chosen quotes when there are any, otherwise the automatic pick (the world's default)
//   "fill":             the chosen quotes first, then automatic ones to the limit
//   "auto":             automatic only (before 0.165's behaviour)
//   "chosen":           chosen only; none chosen shows nothing
struct Set {
    std::string mode;
    std::vector<Quote> items;
    bool empty() const { return mode.empty() && items.empty(); }
};

Set load(const Library& lib, const Id& entry);
bool save(Library& lib, const Id& entry, const Set& set);   // an empty set removes the setting
std::string newQuoteId();
bool validMode(const std::string& mode);
const char* modeLabel(const std::string& mode);              // for the pages

// Single spaces, trimmed: how a selection and a chapter's paragraphs are compared.
std::string tidy(const std::string& text);

enum class State { Ok, Moved, Gone };   // found as it was, found again by its ends (the words changed), not found
struct Resolved {
    State state = State::Gone;
    std::string full;   // the passage as the chapter has it now
    std::string text;   // with the trims taken off (what is shown)
};
// `quotable` is the chapter's quotable text (bible::quotableText).
Resolved resolve(const std::string& quotable, const Quote& q);

// Adds a passage for an entry (not twice). The selection must be words the chapter's quotable text has; false with `err`
// when not (a heading, a scene break, a date line, or text from somewhere else).
bool add(Library& lib, const Id& entry, const Id& node, const std::string& selection, std::string& err);

}  // namespace studio::quotes
