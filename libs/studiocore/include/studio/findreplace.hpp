// Writing Studio 0.118: find and replace across a book or a whole series, with a preview, and charts of a book (scenes
// per viewpoint, sentence length, how often names appear). Portable and unit-tested.
#pragma once

#include "studio/library.hpp"

#include <map>
#include <string>
#include <vector>

namespace studio::findreplace {

struct Options {
    bool matchCase = false;
    bool wholeWords = true;
};

// Where `what` is in a piece of text: byte offsets of each match (letters other than A-Z match only as typed).
std::vector<std::size_t> findIn(const std::string& text, const std::string& what, const Options& o);
// The text with every match replaced, and how many there were.
std::string replaceIn(const std::string& text, const std::string& what, const std::string& with, const Options& o, int& count);

struct Hit {
    Id bookId, nodeId;
    int count = 0;
    std::string snippet;   // the first match with some words either side ("…he opened the [drawer] slowly…" without brackets)
    std::size_t at = 0, len = 0;   // where the match is in the snippet (bytes)
};
// Every chapter and scene of these books with a match, in the books' order then manuscript order. Matches are found
// within a run of text that has the same look (a word half in italics isn't found).
std::vector<Hit> find(const Library& lib, const std::vector<Id>& books, const std::string& what, const Options& o);
// Replaces every match in these chapters and scenes. Each changed one keeps its text before as a saved version, and
// `before` gets it too (node -> document JSON), for undoing the whole replace at once. Returns the matches replaced.
int replace(Library& lib, const std::vector<Id>& nodes, const std::string& what, const std::string& with, const Options& o,
            std::map<Id, std::string>* before = nullptr);

}  // namespace studio::findreplace

namespace studio::charts {

// Each sentence's length in words, in order (a sentence ends at . ! ? or … followed by a space or the end, or at a
// paragraph's end; "Mr." and initials don't end one).
std::vector<int> sentenceLengths(const std::string& plain);
// Counts in buckets of `width` words (1..width, width+1..2*width, …); the last bucket takes everything longer.
std::vector<int> histogram(const std::vector<int>& lengths, int width = 5, int buckets = 8);
// How often each name (with its other names) appears as a whole word in the text: names -> count.
int countWholeWord(const std::string& text, const std::string& word);

}  // namespace studio::charts
