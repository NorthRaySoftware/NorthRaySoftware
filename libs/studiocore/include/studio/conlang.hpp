// Writing Studio: constructed languages (conlangs) in a world's bible. Portable and tested.
//
// A world (or a book on its own) can have languages, each a list of words with their meanings. Their words are
// words to the spell checker: a word from one of the languages isn't marked as a misspelling, and a near miss of one
// is marked with the language's word as the suggestion. Words can be affixes: "-ar" (an ending) or "ve-" (a
// beginning); a word made of a known word with known affixes counts as spelt right.
//
// Kept as JSON in the library's settings ("conlangs:world:<id>" or "conlangs:book:<id>"). Import reads:
//   - NorthRay's own file (.nrlang, JSON: one language, or several under "languages"),
//   - spreadsheets saved as CSV or TSV (comma, semicolon or tab; a header row names the columns: word / conword /
//     lemma / headword, meaning / gloss / definition / english / translation, part of speech / pos / class / type,
//     pronunciation / ipa, notes; without one the columns are word, meaning, part of speech),
//   - SFM / MDF lexicons (Toolbox, Lexique Pro, FieldWorks exports: \lx, \ge or \de, \ps, \ph, \nt),
//   - plain word lists (one a line, optionally "word = meaning", "word - meaning", "word: meaning" or "word<tab>meaning").
// Export writes .nrlang or CSV (UTF-8 with a header row, which spreadsheets and most conlang tools read).
#pragma once

#include <map>
#include <cstdint>
#include <string>
#include <vector>

namespace studio::conlang {

struct Word {
    std::string word, meaning, part, pronunciation, notes;   // pronunciation: IPA ("kaˈlari") in NorthRay Conlang
    // NorthRay Conlang (0.1):
    std::map<std::string, std::string> forms;   // inflected forms set by hand, by table cell ("<table id>|<row>|<column>")
    std::string from;                           // made by sound changes from the parent language's word (its spelling)
    std::vector<std::string> history;           // its pronunciation through those changes, oldest first
    // NorthRay Conlang (0.1.1): a made word as it was made ("word|pronunciation|meaning|part|notes|forms"), so making the
    // words again can tell which ones the writer has changed since (and keeps those). Empty for words made by 0.1.0.
    std::string made;
    // 0.158: the writer's own recording of this word, "<blob>.<ext>" in the library (like a sound's). In files only
    // (.nrlang), `recordingData` carries its extension and bytes so the word moves between libraries with its voice.
    std::string recording;
    std::pair<std::string, std::string> recordingData;
    bool operator==(const Word&) const = default;
};

// NorthRay Conlang (0.1): a sound of the language, and how each spelling system writes it.
struct Phoneme {
    std::string ipa;
    std::vector<std::string> spellings;   // one per spelling system; empty or missing: written as its IPA
    int weight = 0;                       // 0.1.1: how common it is for the generator, 1 (rare) .. 9 (very common); 0 automatic
    std::vector<std::string> guides;      // 0.1.1: its spelling in each pronunciation-guide style; empty: the chart's
    bool operator==(const Phoneme&) const = default;
};
// An inflection table: rows and columns (cases and numbers, persons and tenses), each cell a pattern (see inflect()).
struct Paradigm {
    std::string id, name, part;           // part: the part of speech it's for ("noun")
    std::vector<std::string> rows, cols;
    std::map<std::string, std::string> cells;   // "<row>|<column>" -> pattern
    bool operator==(const Paradigm&) const = default;
};

struct Language {
    std::string id;          // stable within the bible ("lang1"...)
    std::string name;        // "Telvani"
    std::string notes;
    std::vector<Word> words;
    // NorthRay Conlang (0.1), kept by Writing Studio as it is:
    std::vector<Phoneme> consonants, vowels;
    std::vector<std::string> systems;            // spelling systems by name; the first is how its words are written
    std::map<std::string, std::string> classes;  // more sound classes: a capital letter -> its sounds ("N" -> "m n ŋ")
    std::vector<std::string> shapes;             // the syllables allowed: "CV", "(C)V(N)"
    std::string stress;                          // "first", "second", "penult", "antepenult", "last", "weight" or "" (none)
                                                 // ("weight": the second to last if it's heavy, else the third to last)
    // NorthRay Conlang (0.1.1):
    std::vector<std::string> banned;             // sequences words may not have: sounds and class letters ("VV", "ŋk")
    std::vector<std::string> guides;             // pronunciation-guide styles by name; the first is the chart's own
    int guide = 0;                               // the style its guides are shown in
    std::vector<std::string> harmony;            // vowel harmony: groups of vowels as written ("a o u", "e i y")
    std::map<std::string, std::string> harmonyLetters;   // a capital in an ending -> its vowel in each group ("A" -> "a e")
    std::vector<Paradigm> paradigms;
    std::string parent;                          // the language it descends from (its id)
    std::vector<std::string> changes;            // the sound changes from the parent, in order ("p > f / V_V")
    std::map<std::string, std::string> recordings;   // a sound's own recording: IPA -> "<blob>.<ext>" in the library
    // Only in files (0.124), so a language moves between libraries whole: its parent by name (ids differ from library to
    // library), and its recordings' sound files (IPA -> extension and bytes). Never kept in the library's settings.
    std::string parentName;
    std::map<std::string, std::pair<std::string, std::string>> recordingData;
    // 0.132 (Writing Studio): when it was last changed (seconds since 1970, UTC; 0 unknown), for the import's
    // "edited since this file was made".
    std::int64_t modified = 0;
    bool operator==(const Language&) const = default;
};

constexpr std::size_t kMaxLanguages = 50;
constexpr std::size_t kMaxWords = 50000;   // per language
constexpr std::size_t kMaxFileBytes = 32u * 1024 * 1024;

// The bible's languages, as kept in settings. Bad entries are skipped; words are trimmed and empty ones dropped.
std::string toJson(const std::vector<Language>& langs);
std::vector<Language> fromJson(const std::string& json);

// A new id not used by `langs`.
std::string newId(const std::vector<Language>& langs);

// Reads a file's bytes as one or more languages. `fileName` picks the format by its extension (.nrlang/.json,
// .csv, .tsv, .txt, .sfm/.db/.mdf/.lex); text files are sniffed (SFM markers, tabs or delimiters). A language with
// no name in the file is named after the file. False with `error` in words if nothing could be read.
bool importFile(const std::string& fileName, const std::string& bytes, std::vector<Language>& out, std::string& error);

std::string exportJson(const Language& lang);   // .nrlang (with parentName and recordingData when filled in)
// 0.124: a language as Markdown that reads back the same (.md): sounds with their spellings, spelling systems, guides,
// classes, syllable shapes, stress, sequences not allowed, vowel harmony, inflection tables, sound changes and words
// (with their forms and history). Recordings aren't in it (the .nrlang file carries them).
std::string exportMarkdown(const Language& lang);
bool isLanguageMarkdown(const std::string& text);
// What putting `incoming` in place of `current` changes, a line each, for the question before an import replaces a
// language (0.124). Empty when they're the same.
std::vector<std::string> differences(const Language& current, const Language& incoming);
std::string exportCsv(const Language& lang);    // UTF-8 with a BOM (so Excel reads the accents), CRLF lines

// Adds `incoming` to `lang`: new words are added, words already there (same spelling, ignoring case) get any
// meaning, part, pronunciation or notes they lacked. Returns how many were added.
std::size_t merge(Language& lang, const Language& incoming);

// The one import (Writing Studio 0.132): `current` with what `incoming` has put in its place. Each part the file has
// (sounds, spellings, classes, shapes, stress, tables, changes, notes...) replaces that part; parts it doesn't have
// stay. Words of the same spelling (ignoring case) are replaced, new words added, and none taken away. The id, name
// and parent stay `current`'s.
Language replaceParts(const Language& current, const Language& incoming);
// How alike two languages' word lists are, 0 to 1 (the share of spellings, ignoring case, they have in common).
double wordLikeness(const Language& a, const Language& b);
// The date an exported language file was made ("exported" in a .nrlang, "Exported:" in Markdown); 0 if none.
std::int64_t exportedAt(const std::string& bytes);

// What the spell checker needs from a language: its words (hyphenated and multi-word entries also split into their parts),
// and its affixes without their hyphens.
struct SpellData {
    std::vector<std::string> words, prefixes, suffixes;
};
SpellData spellData(const Language& lang);

}  // namespace studio::conlang
