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

// ---- 0.184: sentences, who says them, and where they are for the moving highlight.

// A chapter's text blocks (paragraphs and headings) in the order the editor has them, each with the speaker set on it by
// hand: an entry id, "-" for the narrator, "" to work it out.
struct Block {
    std::string text;
    std::string speaker;
    bool heading = false;
};
std::vector<Block> blocks(const std::string& docJson);

// A character the text can name: their id, every name they go by (name, other names, first and last names), and the
// pronoun a tag such as "she said" uses for them ("he", "she", "they"; "" when not known).
struct Person {
    std::string id;
    std::vector<std::string> names;
    std::string pronoun;
};

// One stretch to read: part of a sentence, inside or outside quotation marks. `from16`/`to16` are the whole sentence's
// place in its block's text, counted in UTF-16 units (as the editor counts), for the highlight; several stretches of one
// sentence share them. `speaker` is who says a quoted stretch ("" the narrator, or not known).
struct Stretch {
    int block = 0;
    int from16 = 0, to16 = 0;
    std::string text;
    bool quoted = false;
    std::string speaker;
    bool operator==(const Stretch&) const = default;
};

// The blocks as sentences split into quoted and unquoted stretches, with the speaker of each quoted one:
//  1. a block's speaker set by hand ("-" reads it in the narrator's voice);
//  2. a dialogue tag beside the quote in the same paragraph: "said Ada", "Ada asked", "Ada Holt replied" (a name), or "she
//     whispered" (the character last named who goes by that pronoun);
//  3. else, when the paragraph's own words outside the quotes name exactly one person ("Ada smiled. 'Come in.'"), them;
//  4. else, in an exchange of untagged lines straight after two people's lines, the one who didn't speak last.
// Double quotes (" and curly) are dialogue; single curly quotes are too in a paragraph with no double ones, when the
// opening one starts a word.
std::vector<Stretch> stretches(const std::vector<Block>& blocks, const std::vector<Person>& people);

// The pronoun a character's details give: a "Pronouns:" line ("she/her" -> "she"), else "Gender:" or "Sex:" (Female ->
// "she", Male -> "he", Non-binary -> "they"). "" when neither says.
std::string pronounFromDetails(const std::string& details);

// The UTF-16 length of UTF-8 text.
int utf16Length(const std::string& text);

}  // namespace studio::readaloud
