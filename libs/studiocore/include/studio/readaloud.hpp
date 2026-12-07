#pragma once
// Read aloud (0.160): splits a chapter's text into stretches for the voice to speak and words of the book's languages
// to play from their recordings. A word of a language with no recording is left out.
#include <map>
#include <string>
#include <vector>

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

}  // namespace studio::readaloud
