#pragma once
// Read aloud (0.160): splits a chapter's text into stretches for the voice to speak and words of the book's languages
// to play from their recordings. A word of a language with no recording is left out.
#include <map>
#include <string>
#include <vector>
#include "studio/conlang.hpp"

namespace studio::readaloud {

struct Part {
    bool voice = true;        // true: speak `text`; false: play the recording `recording`
    std::string text;         // UTF-8
    std::string recording;    // the recording's key (as given in the words map)
    bool operator==(const Part&) const = default;
};

// How a word is looked up: ASCII capitals lowered, and every kind of apostrophe or glottal mark (' â â Ê¼ Ê» Ê¹ ` Â´) made the plain '.
// Words of a language go in the map under this key.
std::string key(const std::string& word);

// `words`: a language word, lowercased, to the key of its recording (empty if it has none). Matching ignores ASCII case.
std::vector<Part> split(const std::string& text, const std::map<std::string, std::string>& words);

// 0.181: how a word of a language is said. Its own IPA if it has one, else its letters read through the language's sounds
// (the first spelling system, longest spelling first). Empty when neither works (a letter no sound is spelled with).
std::string wordIpa(const conlang::Language& lang, const conlang::Word& word);

// IPA as the phoneme codes of Windows' US English voices ("h eh 1 l ow"); stress marks become a 1 after the vowel's code.
// A sound that voice has no code for is replaced by its nearest one; marks it can't use are dropped.
std::string sapiPhonemes(const std::string& ipa);

}  // namespace studio::readaloud
