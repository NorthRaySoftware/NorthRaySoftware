// Writing Studio 0.139: inner text, set apart from narration and dialogue: thoughts, telepathy, signed speech,
// remembered speech, written text, foreign words and the writer's own kinds. Each is a character style (the editor's
// "inner" mark, by style id) whose look the book's Typesetting decides; printed and exported copies get the look
// (italic, bold, small capitals, a typeface, quotation marks). Also the converter that finds text marked in a draft
// (single quotes, asterisks, angle brackets...) and makes it inner text or a note to self. Portable and tested.
#pragma once

#include "studio/library.hpp"

#include <map>
#include <string>
#include <vector>

namespace studio::innertext {

struct Style {
    std::string id;        // "thought", "telepathy", "signed", "remembered", "written", "foreign", or "own-…"
    std::string name;      // "Thought"
    bool builtIn = false;
    bool italic = true, bold = false, smallCaps = false;
    std::string font;      // a world's own typeface family id ("" the book's)
    std::string quotes = "none";   // "none", "single", "double": marks put round it in print
    std::string colour;    // on screen only ("" none), "#RRGGBB"
    std::string key;       // its shortcut letter with Alt+Shift ("" none)
};
std::vector<Style> builtInStyles();

// A book's settings (setting "innertext:<book>"): its styles' looks, its own styles, how its dialogue is quoted
// ("" = as Settings says, "double", "single") and its note-to-self markers ("" = as Settings says).
struct Book {
    std::vector<Style> styles;          // built-ins first (with the book's looks), then its own
    std::string dialogue;               // "", "double", "single"
    std::string noteOpen, noteClose;    // "" = the app's
    bool pasteConvert = false;          // paste tidy converts the book's draft marking
    std::string pasteMarking = "";      // a Marking's name ("asterisks"...) for paste
    std::string pasteStyle = "thought";
};
Book bookSettings(const Library& lib, const Id& book);
bool setBookSettings(Library& lib, const Id& book, const Book& b);
const Style* find(const Book& b, const std::string& id);
std::string toJson(const Book& b);
Book fromJson(const std::string& json);

// A chapter's document as it prints: each inner mark becomes its style's look (italic flips as italics do, so a
// thought inside italic text comes out upright; bold, small capitals, a font) with its quotation marks round it.
// The inner marks themselves are kept (an output that knows them can use them).
std::string forPrint(const std::string& docJson, const Book& b);
// The CSS for the editor (0.139): each style's look as `.it-<id>` rules.
std::string editorCss(const Book& b);

// ---- the converter
enum class Marking { SingleQuotes, DoubleWithTag, Asterisks, Underscores, Italics, Angle, Square, Curly, TagOnly, Custom };
const char* markingName(Marking m);                 // "single quotes"...
bool markingFrom(const std::string& name, Marking& out);
struct Find {
    Marking marking = Marking::SingleQuotes;
    std::string open, close;            // Custom
    bool dialogueSingle = false;        // the book's dialogue uses single quotes (single-quoted thoughts aren't looked for)
};
struct Match {
    int paragraph = 0;                  // the paragraph's index in the document (in document order, lists included)
    std::size_t start = 0, end = 0;     // the whole match in the paragraph's text, markers included (bytes)
    std::size_t innerStart = 0, innerEnd = 0;
    std::size_t tagStart = 0, tagEnd = 0;   // a thought tag after it (", she thought"), when there is one
    std::string text;                   // the paragraph's text
    bool unsure = false;                // flagged for the writer to decide
    std::string why;                    // why it's unsure
};
// Matches in a document. Text inside dialogue is skipped, following speech across paragraphs.
std::vector<Match> findIn(const std::string& docJson, const Find& f);
// Thought tags ("she thought", "he wondered") in a document: each as a Match with its tag range.
std::vector<Match> thoughtTags(const std::string& docJson);
enum class Markers { Remove, Keep, Swap };
struct Apply {
    std::string style;                  // an inner style's id; "note" makes notes to self (the draft mark)
    Markers markers = Markers::Remove;
    std::string swapOpen, swapClose;    // Swap
    bool removeTag = false;
};
// The document with these matches converted (all from one findIn of it). `matches` may be a subset.
std::string apply(const std::string& docJson, const std::vector<Match>& matches, const Apply& a);
// A tag taken out of the text (", she thought" and the comma or space before it), for thoughtTags' matches.
std::string removeTags(const std::string& docJson, const std::vector<Match>& tags);
// A snippet around a match for a list ("…the door. ‘This can’t be right.’ She…").
std::string snippet(const Match& m, std::size_t around = 40);

// Notes to self in a document (the draft mark and the Draft note paragraph style): their text, in order.
std::vector<std::string> notesIn(const std::string& docJson);

}  // namespace studio::innertext
