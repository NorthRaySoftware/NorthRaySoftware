// NorthRay Conlang (0.1): a language's sounds and what follows from them. The IPA chart with plain-English examples,
// splitting pronunciations into sounds and syllables, checking words against the syllable rules, spelling a word in
// each spelling system, readable pronunciation guides ("kah-LAH-ree"), the word and name generator, inflection patterns
// and sound changes over time. Portable and tested; used by NorthRay Conlang and Writing Studio.
#pragma once

#include "studio/conlang.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace studio::phono {

// ---- the IPA chart
enum class Kind { Consonant, Vowel };
struct Sound {
    const char* ipa;
    const char* name;      // "voiceless bilabial plosive"
    Kind kind;
    const char* place;     // consonants: "bilabial" ... "glottal"; vowels: "front", "central", "back"
    const char* manner;    // consonants: "plosive" ... ; vowels: "close" ... "open"
    bool voiced;           // consonants: voiced; vowels: rounded
    const char* example;   // in plain English: "the p in spin"
    const char* respell;   // in a reader's pronunciation guide: "p", "sh", "ee"
};
const std::vector<Sound>& chart();
const Sound* find(const std::string& ipa);
// The chart's columns and rows, in order.
const std::vector<std::string>& places();
const std::vector<std::string>& manners();
const std::vector<std::string>& vowelHeights();
const std::vector<std::string>& vowelBacks();

// ---- sounds and syllables
// A pronunciation in sounds: the language's own sounds first (longest first: "tʃ", "aː"), then the chart's; marks such
// as ʰ, ʷ, ː and combining accents go with the sound before them. Stress marks and syllable dots are left out.
std::vector<std::string> segment(const conlang::Language& lang, const std::string& ipa);
bool isVowel(const conlang::Language& lang, const std::string& sound);

struct Syllable {
    std::vector<std::string> sounds;
    bool stressed = false;
};
// Its syllables: by the language's shapes where they fit, else round each vowel (as many consonants as possible start the
// next syllable, one stays). Stress where marked (ˈ), else by the language's rule.
std::vector<Syllable> syllables(const conlang::Language& lang, const std::string& ipa);

// The language's syllable shapes with their optional parts spelled out: "(C)V(N)" -> CV, V, CVN, VN.
std::vector<std::string> expandShapes(const std::vector<std::string>& shapes);
// The sounds of a class letter: C and V are the consonants and vowels, others the language's own classes.
std::vector<std::string> classSounds(const conlang::Language& lang, char letter);

struct Problem { std::string text; };
// What's wrong with a pronunciation: sounds the language doesn't have, syllables no shape allows, banned sequences.
std::vector<Problem> check(const conlang::Language& lang, const std::string& ipa);
// The words (by index) with a pronunciation that breaks the language's rules: to compare before and after a change.
std::vector<std::size_t> brokenWords(const conlang::Language& lang);
// Whether a syllable is heavy (ends in a consonant, or has a long vowel or two vowels): for stress by weight.
bool heavy(const conlang::Language& lang, const Syllable& s);
// Where a banned sequence ("VV", "ŋk") first appears in the sounds, or -1.
int bannedAt(const conlang::Language& lang, const std::vector<std::string>& sounds, std::string* which = nullptr);

// ---- writing and saying
// A pronunciation in a spelling system (0: how the language's words are written). A sound with no spelling is written
// as it is.
std::string spell(const conlang::Language& lang, const std::string& ipa, std::size_t system = 0);
// A pronunciation guide for readers: syllables with hyphens, the stressed one in capitals: "kah-LAH-ree". In a guide
// style (0.1.1; -1: the language's own choice), a sound's own guide spelling for that style replaces the chart's.
std::string respell(const conlang::Language& lang, const std::string& ipa, int style = -1);
std::string guideSpelling(const conlang::Language& lang, const std::string& sound, int style = -1);
// A word read back into sounds by a spelling system: the pronunciation for a word that has only a spelling (0.1.1).
// `unread`: the letters no sound is spelt with (empty when it all reads).
struct Unspelled { std::string ipa; std::string unread; };
Unspelled unspell(const conlang::Language& lang, const std::string& word, std::size_t system = 0);
// Sounds suggested from the letters a language's words use (a word list with no sounds yet): each with the letters
// that spell it and how many words use it, commonest first. A starting point, never applied by itself.
struct SuggestedSound { std::string ipa, spelling; bool vowel = false; int count = 0; };
std::vector<SuggestedSound> suggestSounds(const conlang::Language& lang);

// ---- the word generator
struct GenOptions {
    int minSyllables = 1, maxSyllables = 3;
    std::string startsWith;   // "", "vowel", "consonant" or a sound
    std::string endsWith;     // the same
    std::string contains;     // a sound, or ""
    int count = 20;
    std::uint32_t seed = 1;
    bool avoidExisting = true;   // not one of the language's words
    bool avoidSimilar = false;   // 0.1.1: nor one sound away from one (kala when there's kara)
};
// Syllable shapes with their weights: "CV*3" is three times as common as "CVC" (0.1.1).
std::vector<std::pair<std::string, int>> weightedShapes(const std::vector<std::string>& shapes);
struct Generated { std::string ipa, spelling, respelling; };
// Words made of the language's syllable shapes and sounds (the first sounds of each class a little more often, as in real
// languages). Fewer than asked when the rules allow few.
std::vector<Generated> generate(const conlang::Language& lang, const GenOptions& o);

// ---- inflection
// A pattern applied to a word as written:
//   "~ar" adds an ending, "ve~" a beginning, "ve~ar" both; "-ar" and "ve-" mean the same; "~" or "" leaves it;
//   "a>~e" first takes a final "a" off ("kala" -> "kale"); a word with no "~" stands for the whole form ("went");
//   alternatives with conditions: "V: ~n | ~en" (after a vowel ~n, else ~en); conditions are V, C or a literal ending.
// 0.1.1:
//   "{i>a}~" changes the word's last i to a (sing -> sang); "{i>a}" alone does the same;
//   "<um>~" puts um inside, before the first vowel (kala -> kumala); "<um>@2~" after the first 2 letters;
//   "@~" doubles the first syllable (kala -> kakala); "~~" doubles the word, "~-~" with a hyphen;
//   vowel harmony: a harmony letter in an ending ("~lAr") takes the vowel of the word's last vowel's group.
std::string inflect(const conlang::Language& lang, const std::string& word, const std::string& pattern);
// A word's whole table: forms[row][column], its own forms set by hand where it has them.
std::vector<std::vector<std::string>> table(const conlang::Language& lang, const conlang::Paradigm& p, const conlang::Word& w);

// ---- sound changes
// A rule: "p > f / V_V", "p t k > b d g / V_V" (one for one), "e > Ø / _#", "s > h / #_", "ai > e". Sounds, class
// letters, # for the word's edge and Ø (or ∅, 0) for nothing. ">" or "→".
// 0.1.1: "stressed" or "unstressed" at the end limits a rule to sounds in (or out of) the stressed syllable; class
// letters in a run swap sounds round ("VC > CV": metathesis).
struct Rule {
    std::vector<std::vector<std::string>> from, to;   // each item a run of sounds or one class letter
    std::vector<std::string> before, after;           // the setting: sounds, class letters, "#"
    int stress = 0;                                   // 1 stressed only, -1 unstressed only
    bool valid = false;
    std::string error;
};
Rule parseRule(const conlang::Language& lang, const std::string& text);
struct Changed {
    std::string ipa;                                   // the result
    std::vector<std::pair<std::string, std::string>> steps;   // (rule, form after it) for each rule that changed it
};
// Applies `rules` in order to a pronunciation. `classesFrom`: the language whose sounds C and V stand for (the older one).
Changed applyChanges(const conlang::Language& classesFrom, const std::vector<std::string>& rules, const std::string& ipa);
// The child's words made from the parent's by the child's changes: spelled in the child's first system, with their
// meanings, parts, the parent word they came from and their history. Parent words with no pronunciation are read as
// their spelling.
std::vector<conlang::Word> derive(const conlang::Language& parent, const conlang::Language& child);
// 0.1.1: making the words again. Words the writer has changed since they were made are kept as they are; the rest are
// brought up to date, new ones added and those whose older word has gone removed. `words` is the whole new list.
std::string madeKey(const conlang::Word& w);
bool editedSinceMade(const conlang::Word& w);
struct DerivePlan {
    std::vector<conlang::Word> words;
    std::vector<std::string> added, changed, kept, removed;   // spellings, for the question before it's done
    int same = 0;
};
DerivePlan planDerive(const conlang::Language& parent, const conlang::Language& child);

}  // namespace studio::phono
