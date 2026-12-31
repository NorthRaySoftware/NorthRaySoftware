// Typesetting (Milestone 5): from a book's manuscript to finished pages.
//
// HarfBuzz shapes the text (kerning, ligatures, small capitals), Liang's
// patterns hyphenate it, a Knuth–Plass line breaker sets each paragraph as a
// whole, and the page builder lays lines on a baseline grid with chapter
// openings, running heads, folios, pictures, widow and orphan control.
//
// The result is a page display list (Book). The preview (renderPage) and the
// PDF (writePdf) both draw that same list, so they can't disagree.
#pragma once

#include "studio/artwork.hpp"
#include "studio/calendar.hpp"
#include "studio/headers.hpp"
#include "studio/library.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "studio/icons.hpp"
#include "studio/chapter_dates.hpp"

namespace studio::typeset {

// ------------------------------------------------------------------- design

struct Design {
    std::string trim;                   // trim size id (studio/artwork.hpp); "" = the book's own
    std::string font = "crimson-text";  // a folder under the fonts folder
    double fontSize = 11.5;             // pt
    double leading = 15.0;              // pt, baseline to baseline
    // Margins in inches: inside is the spine side.
    double marginTop = 0.75, marginBottom = 0.85, marginInside = 0.85, marginOutside = 0.6;
    double indentEm = 1.2;              // first-line indent of a paragraph
    bool justify = true;
    bool hyphenate = true;
    bool titlePage = true;              // the book's title, subtitle and author on page 1
    bool copyrightPage = true;          // the back of the title page: copyright line, ISBN, edition (from the book's details)
    bool contents = true;               // a contents page with page numbers
    bool leadIn = true;                 // a chapter's first few words in small capitals
    bool dropCap = false;               // a chapter's first letter large, three lines deep
    // How a chapter opens: "title" (its title), "number" ("CHAPTER ONE" above the title),
    // "numeral" (a large figure, with the title under it).
    std::string chapterStyle = "title";
    bool frontRoman = true;             // front matter numbered i, ii, iii; the story starts at 1 on a right-hand page
    bool chaptersOnRecto = false;       // chapters start on a right-hand page
    bool runningHeads = true;           // book title on left pages, chapter title on right pages
    int chapterSinkLines = 7;           // how far down the page a chapter opens
    // A comic script: Page, Panel, Dialogue, Caption and SFX paragraphs set in the industry layout
    // (PAGE ONE (four panels), Panel 1, numbered balloons), each comic page on a new page.
    bool comicScript = false;
    bool screenplay = false;      // 0.154: scene headings, action, character, parenthetical, speech, transition
    std::string sceneBreak = "* * *";
    // A small picture for the scene break instead of the mark (0.91): an Artwork picture's blob, set about a fifth of the
    // text's width ("" = the mark above).
    std::string sceneBreakBlob;
    // A chapter's date from Planning's timeline under its heading (0.85), when the book's timeline counts in calendar
    // dates: `dateForm` "words" (4 Bloomtide 2033) or "numbers" (04/04/2033), `dateEra` "abbr", "name" or "none".
    bool chapterDates = false;
    std::string dateForm = "words", dateEra = "abbr";
    // The viewpoint's icon in chapter headings (phase 4c, 0.103), off unless chosen: `povShow` "portrait" (its picture,
    // else its symbol, else initials), "symbol" (its symbol, else initials) or "initials"; `povPlace` "above" the
    // title, "before" or "beside" it on its first line; `povColour` "full" (a disc of its colour), "single" (in its
    // colour, no disc) or "text" (in the text's ink, for print in grey). `povKey`: a page listing whose icon is whose,
    // "front" (after the contents), "back" or "none".
    bool povIcon = false;
    std::string povShow = "symbol", povPlace = "above", povColour = "full", povKey = "none";
    // Viewpoint scene breaks (0.109), off unless chosen: a break before a scene seen through a character's eyes takes
    // their mark (Entry::breakMark, else their symbol) instead of the book's; anyone without one keeps the book's.
    bool povBreaks = false;
    // Manuscript format for agents and editors (0.119), from studio::submission::manuscriptDesign: a cover page with the
    // writer's contact details and the word count, "Surname / Title / page" at the top right of every other page,
    // chapters a third of the way down a new page, plain headings the size of the text, no header art or icons, and
    // THE END after the last chapter. Never saved with a book's design.
    bool manuscript = false;
};

// A scene break's own mark (0.109): text set as the mark, or a small picture (a blob); `who` the viewpoint's name.
struct BreakMark {
    std::string text, blob, who;
    bool operator==(const BreakMark& o) const { return text == o.text && blob == o.blob; }
};
// A character's mark: their own break mark, else their symbol (a typed one, or their symbol picture); nullopt: none.
std::optional<BreakMark> breakMarkOf(const Entry& e);

// What Writing shows on a chapter's scene breaks (0.111). `print`: the book's design gives breaks their viewpoint's mark;
// `book`: the book's own mark (its text, or its picture), which a break keeps when its viewpoint has no mark that prints;
// `chapter`: the chapter's viewpoint; `people`: everyone a break could be seen through (the book's characters and
// creatures, and any viewpoint the chapter or its breaks name), with their mark. `drawn`: their symbol is one of the app's
// drawn icons, which are screen-only, so their breaks keep the book's mark.
struct EditorMarks {
    bool print = false;
    BreakMark book;
    std::string chapter;
    struct Who { std::string name; std::optional<BreakMark> mark; bool drawn = false; };
    std::map<std::string, Who> people;
};
EditorMarks editorBreakMarks(const Library& lib, const ManuscriptNode& n);

struct Preset {
    const char* id;
    const char* label;
    const char* description;
    Design design;
};
// Ready-made designs (the first is the default).
const std::vector<Preset>& presets();
const Preset& preset(const std::string& id);

struct FontFamilyInfo { std::string id, name; };
// Families found in the fonts folder (each a folder of Regular/Italic/Bold/BoldItalic .ttf files).
std::vector<FontFamilyInfo> fontFamilies(const std::string& fontsFolder);

struct Resources {
    std::string fontsFolder;            // fonts/<family>/<Name>-Regular.ttf ...
    std::string hyphenationFolder;      // hyph-<lang>.pat.txt and .hyp.txt
};

// ------------------------------------------------------------- display list

struct GlyphRun {
    int font = 0;                       // index into Book::fonts
    float size = 0;                     // pt
    float y = 0;                        // baseline, pt from the top of the page
    std::vector<std::uint32_t> glyphs;  // glyph ids in that font
    std::vector<float> xs;              // each glyph's x, pt from the left of the page
    std::vector<float> dy;              // each glyph's vertical offset (marks), pt, up is negative
    bool light = false;                 // set in white (a chapter's title over its darkened header picture, 0.89)
    bool coloured = false;              // set in `rgb` (0.103: a viewpoint icon's symbol or initials)
    std::uint8_t rgb[3] = {0, 0, 0};
};
struct Rule { float x = 0, y = 0, w = 0, h = 0; };   // a filled rectangle (underlines, strike-through)
// A filled disc, or a ring when `ring` > 0 (its line width), in a colour (0.103: the viewpoint's icon).
struct Disc { float cx = 0, cy = 0, r = 0, ring = 0; std::uint8_t rgb[3] = {0, 0, 0}; };
struct PicturePlacement {
    std::string blob;
    float x = 0, y = 0, w = 0, h = 0;   // where it prints, pt
    Placement crop;                      // the part of the picture shown
    int tone = 0;                        // 0 as it is, 1 darkened, 2 faded (a header picture with its title over it, 0.89)
    std::string role;                    // "header", "scenebreak" or "viewpoint" (0.91, 0.103, for the print checks); "" = in the text
    bool round = false;                  // clipped to a circle (0.103: a viewpoint's portrait)
    std::string about;                   // who it is (the print checks name it)
};

struct Page {
    enum Kind { Title, Blank, PartTitle, ChapterOpening, Text, Copyright, Contents } kind = Text;
    std::string folio;                  // printed page number ("" = none printed)
    std::string chapter;                // the chapter it's in (for the preview's navigation)
    std::string node;                   // 0.185: the part or chapter (manuscript node id) it belongs to; "" front pages
    std::vector<GlyphRun> runs;
    std::vector<Rule> rules;
    std::vector<PicturePlacement> pictures;
    std::vector<Disc> discs;            // drawn after the pictures, under the text
};

struct FontFile {
    std::string path;                   // the .ttf file
    std::string postscriptName;
    std::map<std::uint32_t, std::string> toUnicode;   // glyph -> UTF-8 text it stands for (copy and search)
};

// What the typesetter needs from the library, copied out, so a book can be set
// on another thread while the library carries on being edited.
// A NorthRay Glyph symbol (0.111): the font that draws it, its name and what a screen reader says for it.
struct SharedSymbol {
    std::string font, name, description;
    bool operator==(const SharedSymbol& o) const { return font == o.font && name == o.name && description == o.description; }
};

struct Source {
    std::string id;                     // the book's id
    std::string title, subtitle, author, trim, language, isbn, edition;
    std::string synopsis, genre;
    // Every edition's ISBN for the copyright page, as (edition, ISBN); empty: just `isbn`.
    std::vector<std::pair<std::string, std::string>> isbns;
    std::string editionKind;            // the edition being made ("paperback", "ebook", ...; "" = none chosen)
    std::string coverPath;              // the cover picture's file ("" = none)
    bool colourPrint = false;           // the edition prints pictures in colour (0.91: the print checks say what goes grey)
    int year = 0;                       // for the copyright line (the year it's typeset)
    // Manuscript format (0.119): the cover page's contact lines, the running head's surname and the rounded word count
    // ("about 85,000 words"). Filled by studio::submission::manuscriptSource.
    std::vector<std::string> contact;
    std::string surname, wordsAbout;
    struct Section {
        std::string node;               // 0.185: its manuscript node id
        NodeKind kind = NodeKind::Chapter;
        int matter = 0;                 // chapters: 1 front matter, 2 back matter (never numbered)
        std::string title;
        std::string content;            // document JSON
        std::int64_t words = 0;
        // Its day in the book's calendar (0.85): the chapter's own place on the timeline, else its first placed scene's.
        bool dated = false;
        std::int64_t calendarDay = 0;
        // Its date line, written in the book's (or its own) date format (phase 5, 0.105): the one text Writing shows and the
        // book, ebook and Word document print. `timeLine` is the time of day when the format puts it on a line of its own.
        std::string dateLine, timeLine;
        // The same in styled parts with the format's look (5b, 0.106); a scene's only when it differs from its chapter's.
        dates::Lines dates;
        // After each scene break in its text, in order (0.108): the scene's own date line where it differs from the chapter's.
        // Printed when the line's look asks for scene dates (look.sceneDates).
        std::vector<std::optional<dates::Lines>> breakDates;
        // Each break's viewpoint mark (0.109), in order: the scene after it seen through its own viewpoint (set on the
        // break) or the chapter's. `sceneMark`: a scene page's, for the break that opens it.
        std::vector<std::optional<BreakMark>> breakMarks;
        std::optional<BreakMark> sceneMark;
        // The picture or ornament it opens with (0.89), resolved from its own, its viewpoint's and the book's defaults.
        bool hasHeader = false;
        headers::Header header;
        std::string headerFrom;         // "own", "viewpoint", "chapters" or "parts"
        std::string viewpoint;          // the viewpoint's name, when it came from them
        // Whose eyes it's seen through (0.103): their icon, for the heading's viewpoint icon and the key.
        bool hasPov = false;
        std::string povId;
        icons::Icon pov;
    };
    cal::Calendar calendar;             // the book's calendar, when its timeline counts in calendar dates (0.85)
    std::vector<Section> sections;
    std::map<std::string, std::string> picturePaths;              // blob -> file
    std::map<std::string, std::pair<int, int>> pictureSizes;      // blob -> pixels
    // The book's own copies of NorthRay Glyph's sets (0.113): fonts tried before Glyph's shared ones, and each symbol's
    // font and spoken name, so a symbol a book keeps prints as it was.
    std::vector<std::string> symbolFonts;
    std::map<std::uint32_t, SharedSymbol> symbolChars;
};
Source snapshot(const Library& lib, const Id& bookId);
// NorthRay Glyph's symbol fonts (0.109): offered to the typesetter after the book's symbol fonts, so a symbol drawn in
// Glyph prints. `stamp` changes when any of them does (glyph::stamp); the same files and stamp change nothing.
void setSharedSymbols(const std::vector<std::string>& fontFiles, const std::string& stamp);
// Glyph's characters (0.111): the shared font file that draws each, and its name and description (what a screen reader
// says for it in an ebook). From Glyph's catalogue; the ebook puts the fonts it uses inside it and names each symbol.
void setSharedSymbolChars(const std::map<std::uint32_t, SharedSymbol>& chars);
std::map<std::uint32_t, SharedSymbol> sharedSymbolChars();

// A chapter title split into its label and the rest: "Chapter 3: The Storm" -> {3, "", "The Storm"};
// "Chapter Three" -> {3, "Three", ""}. Prologues, acknowledgements and the like are `special` (never numbered).
struct ChapterTitle {
    int number = 0;
    std::string word;   // the number as written, when it's a word
    std::string rest;
    bool special = false;
};
ChapterTitle chapterTitleParts(const std::string& title);
std::string spelledNumber(int n);   // 3 -> "Three", 21 -> "Twenty-One"
// A paragraph that reads as a typed date line rather than prose (0.94): short, with a number or a day, month or year
// word, and no sign of a sentence ("12 Harvestmoon 1450 SE", "Highcliff, Day 3", "Spring, 1450"; not "He was 12.").
// Used to keep the chapter's opening, quotes and date conversion off it.
bool looksLikeDateLine(const std::string& text);
// The paragraph a chapter's opening (lead-in, drop cap) goes on (0.94), as an index into the document's top-level
// content, or -1: the first paragraph of prose before any scene break, past headings, pictures, empty lines,
// paragraphs in another style (centred, epigraph, verse...), quotations, lists and date lines.
int openingParagraph(const std::string& docJson);
// The document with that paragraph marked (`"opening": true` in its attrs), for the typesetter and the ebook alike.
std::string withOpening(const std::string& docJson);

struct Book {
    double width = 0, height = 0;       // pt
    Design design;
    std::string title, author;
    std::vector<Page> pages;
    std::vector<FontFile> fonts;
    std::map<std::string, std::string> picturePaths;   // blob -> file, for drawing pictures
    std::vector<std::string> warnings;
    // Viewpoint symbols no font of the book has (0.103): "Name (symbol)"; they're left out rather than print as boxes.
    std::vector<std::string> missingSymbols;
    std::int64_t words = 0;
    bool ok = false;
    std::string error;
};

// Sets the whole book. Slow parts (shaping, hyphenation) are cached per call.
Book typesetBook(const Source& source, const Design& design, const Resources& res);
inline Book typesetBook(const Library& lib, const Id& bookId, const Design& design, const Resources& res) {
    return typesetBook(snapshot(lib, bookId), design, res);
}
// The design saved with a book (Library::setting "typeset:<book id>"), or the default.
Design designFromJson(const std::string& json);
std::string designToJson(const Design& d);

// --------------------------------------------------------------- rendering

struct Bitmap {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;     // straight RGBA, rows top to bottom
};
// One page as pixels at `dpi`, pictures included (read from the library's objects).
Bitmap renderPage(const Book& book, int pageIndex, double dpi);
// A viewpoint's icon on its own as pixels (0.104: the Word file's headings and key), drawn as the typeset book draws it,
// `diamPt` across at `dpi` with a little room around it, on white. Empty when its symbol is in no font (`missing` set).
Bitmap renderViewpointIcon(const Source& src, const Source::Section& sec, const Design& design, const Resources& res, float diamPt, double dpi,
                           bool* missing = nullptr);

// A PDF of the whole book: fonts embedded (the parts used), text searchable and
// copyable, pictures included.
//
// printReady makes it PDF/X-1a:2001, the interior file print-on-demand printers
// ask for: PDF 1.3, text in pure black (DeviceGray), pictures in grey or CMYK,
// no transparency, a TrimBox on every page, an output intent (SWOP, CGATS TR 001)
// and the PDF/X version keys. With bleed, each page is 0.125in larger at the top,
// bottom and outside edge, and the TrimBox marks the finished page.
struct PdfOptions {
    bool printReady = false;
    bool bleed = false;
    bool colourPictures = false;        // CMYK pictures (a colour interior); otherwise grey
};
bool writePdf(const Book& book, const std::string& path, std::string& error, const PdfOptions& options = {});
// The same, as bytes (for tests and checks).
std::string pdfBytes(const Book& book, std::string& error, const PdfOptions& options = {});
// Several books in one PDF (0.189), in the order given: each page keeps its book's page size, fonts and pictures, and
// with more than one book each is a bookmark at its first page.
std::string pdfBytesOf(const std::vector<const Book*>& books, const std::string& title, const std::string& author, std::string& error,
                       const PdfOptions& options = {});
bool writePdfOf(const std::vector<const Book*>& books, const std::string& title, const std::string& author, const std::string& path,
                std::string& error, const PdfOptions& options = {});

// -------------------------------------------------------------- hyphenation

// Liang's algorithm with TeX patterns (hyph-utf8 text format).
class Hyphenator {
public:
    bool load(const std::string& patternsFile, const std::string& exceptionsFile = {});
    bool loaded() const { return !patterns_.empty(); }
    // Positions (in code points) where the word may break: 2 for "hy-phen" means after "hy".
    std::vector<int> points(const std::u32string& word) const;
    int leftMin = 2, rightMin = 3;
private:
    std::map<std::u32string, std::vector<std::uint8_t>> patterns_;
    std::map<std::u32string, std::vector<int>> exceptions_;
    size_t maxLen_ = 0;
};

// --------------------------------------------------------------- utilities

std::u32string utf32(const std::string& utf8);
std::string utf8(const std::u32string& s);

}  // namespace studio::typeset
