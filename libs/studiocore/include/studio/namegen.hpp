// Writing Studio 0.125: name ideas for characters and places, from the world's own sounds. Rule-based, no AI: either a
// language's sounds and syllable shapes (with compounds of its words, which carry their meanings), or, for a world with
// no language yet, the letter patterns of the names already in its bible. Portable and unit-tested.
#pragma once

#include "studio/conlang.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace studio::namegen {

struct Options {
    std::string kind = "person";   // "person" or "place" (places run a little longer and are compounds more often)
    int length = 1;                // 0 short, 1 medium, 2 long
    std::string startsWith, endsWith;   // as written, any case
    int count = 24;
    std::uint32_t seed = 1;
    bool fromWords = true;         // a language's ideas include compounds of its words, with what they mean
};

struct Idea {
    std::string name;      // capitalised, as written
    std::string sayIt;     // how to say it (the language's guide), "" when unknown
    std::string meaning;   // for a compound: "lantern + river"
    bool operator==(const Idea&) const = default;
};

// From a language: words made of its syllable shapes and sounds, and (with fromWords) its words put together. None
// equal to `taken` (any case) or to each other. Fewer than asked when the rules allow few.
std::vector<Idea> fromLanguage(const conlang::Language& lang, const Options& o, const std::vector<std::string>& taken);
bool languageCanMakeNames(const conlang::Language& lang);   // it has vowels and syllable shapes, or words to join
// From the bible's names: new names with their letter patterns (which letters follow which, how they start and end).
// Needs three names at least; none is one of them.
std::vector<Idea> fromNames(const std::vector<std::string>& names, const Options& o, const std::vector<std::string>& taken);

// The first letter in capitals (ASCII and the Latin accented letters).
std::string capitalised(const std::string& utf8);

}  // namespace studio::namegen
