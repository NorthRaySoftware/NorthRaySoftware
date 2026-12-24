// Writing & Publishing Studio: the Author Library.
//
// Author Library -> World -> Series -> Book. Series and worlds are optional:
// a book can sit in a world without a series, or outside any world. Books join
// series through Membership rows, so organising never copies or moves files.
//
// Everything is stored in one SQLite database inside the library folder (see
// docs/studio/FORMAT.md). Each public mutation is a single transaction: it
// either happens completely or not at all. Portable C++; no Windows UI code.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

struct sqlite3;

namespace studio {

using Id = std::string;          // random UUID, lower-case hex with dashes
using Time = std::int64_t;       // seconds since 1970-01-01 UTC

enum class BookStatus { Idea, Planning, Drafting, Revising, Editing, ReadyToPublish, Published, OnHold };
enum class SeriesStatus { Planned, Ongoing, Complete, OnHold };
enum class Instalment { Novel, Novella, Companion, ShortStory, Collection };

const char* toString(BookStatus s);
const char* toString(SeriesStatus s);
const char* toString(Instalment k);
const char* label(BookStatus s);       // "Ready to publish"
const char* label(SeriesStatus s);
const char* label(Instalment k);
std::optional<BookStatus> bookStatusFrom(const std::string& s);
std::optional<SeriesStatus> seriesStatusFrom(const std::string& s);
std::optional<Instalment> instalmentFrom(const std::string& s);

// A book's place in one series (0.73): one of the main books, or a sub-book set between two of them or during one.
// A book's place in a series. Main books are numbered 1, 2, 3; the others are supplementary works (0.185), each
// tied to a main book: 1.1 immediately before it, 1.2 during it, 1.3 immediately after it, 1.4 from another
// character's perspective (all shown under that book), or 1.5 between it and the next main book. The values keep
// their order from older builds; the category number is seriesCategory().
enum class SeriesRole { Main, Between, During, Before, After, Alternate };
const char* toString(SeriesRole r);
const char* label(SeriesRole r);   // "Main book", "Between two main books", "During a main book", ...
std::optional<SeriesRole> seriesRoleFrom(const std::string& s);
int seriesCategory(SeriesRole r);         // Before 1, During 2, After 3, Alternate 4, Between 5, Main 0
bool seriesAnchored(SeriesRole r);        // Before, During, After or Alternate: shown under its main book
constexpr int kSupplementLetters = 26;    // A to Z in one category; past Z a work is left unnumbered for now

// What sort of book it is (0.73): built in (novel, novella, novelette, short story, flash fiction, collection or
// anthology, serial or episode) or the author's own (library setting "book-types"). A range in words, when given,
// lets the Studio suggest the type from the book's length (maxWords 0 = no upper limit).
struct BookType {
    std::string id;
    std::string name;
    std::int64_t minWords = 0, maxWords = 0;
    bool builtIn = false;
    std::string colour;   // "#RRGGBB": the bookmark on the cover (0.170); fixed for built-in types, chosen for the author's own
    bool hasRange() const { return minWords > 0 || maxWords > 0; }
};
const std::vector<BookType>& builtInBookTypes();
// Colours the app offers for the author's own types, in the order it suggests them.
const std::vector<std::string>& bookTypeColourPalette();
// How large a book is drawn (0.170), as a fraction of a full-size cover: sub-books (set between/during) are three
// quarters, and shorter types are smaller again. `type` may be null (no type chosen: full size by type).
double bookSizeFactor(SeriesRole role, const BookType* type);

struct World {
    Id id;
    std::string name;
    std::string description;
    std::string accent;      // "#RRGGBB" or empty
    std::string notes;
    std::string bannerBlob;  // content hash in objects/, or empty
    std::string logoBlob;
    double order = 0;
    Time created = 0, modified = 0, deleted = 0;  // deleted != 0: in the Trash
};

// A major arc (0.185): an optional group of main books inside a series.
struct SeriesArc {
    Id id;
    std::string name;
};

struct Series {
    Id id;
    Id worldId;              // empty: a series outside any world
    std::string name;
    std::string description;
    SeriesStatus status = SeriesStatus::Planned;
    std::string notes;
    std::string coverBlob;
    std::string logoBlob;
    double order = 0;
    Time created = 0, modified = 0, deleted = 0;
    std::vector<SeriesArc> arcs;   // 0.185: optional major arcs, in order (column `arcs`, JSON)
};

struct Book {
    Id id;
    Id worldId;              // empty: an independent book
    std::string title;
    std::string subtitle;
    std::string author;
    std::string penName;
    std::string synopsis;
    std::string genre;
    std::string language = "en-GB";
    std::string isbn;
    std::string edition;
    BookStatus status = BookStatus::Idea;
    std::vector<std::string> tags;
    std::string coverBlob;
    std::string trim;            // print trim size id (studio/artwork.hpp); empty = the default
    Id adaptationOf;             // 0.154: a script (or other version) of this book: its own text, not a book on the shelf
    std::string type;            // a BookType id (0.73); empty = not chosen (the Studio suggests one from the words)
    std::int64_t wordCount = 0;  // filled in by the manuscript editor (Milestone 2)
    double order = 0;            // position among the world's standalone books
    Time created = 0, modified = 0, deleted = 0;
};

// A book's place in a series. Reading order and chronological order are
// independent; `number` is free text ("1", "2.5") and empty when unnumbered.
struct Membership {
    Id seriesId;
    Id bookId;
    double readingOrder = 0;
    double chronoOrder = 0;
    std::string number;
    Instalment kind = Instalment::Novel;   // before 0.73; still written for older builds
    SeriesRole role = SeriesRole::Main;      // 0.73
    Id during;                               // a supplementary work's main book (Before, During, After, Alternate)
    Id arcId;                                // 0.185: the major arc it's in (main and between books); empty = none
};

// ------------------------------------------------------------ manuscripts
// A book's text is a tree: Part -> Chapter -> Scene, every level optional.
// Parts sit at the top; chapters at the top or in a part; scenes anywhere
// above them. Text lives in chapters and scenes (a chapter with scenes can
// still have an opening of its own).
enum class NodeKind { Part, Chapter, Scene };
enum class NodeStatus { Outline, Draft, Revised, Final };
const char* toString(NodeKind k);
const char* toString(NodeStatus s);
const char* label(NodeKind k);
const char* label(NodeStatus s);
std::optional<NodeKind> nodeKindFrom(const std::string& s);
std::optional<NodeStatus> nodeStatusFrom(const std::string& s);

struct ManuscriptNode {
    Id id;
    Id bookId;
    Id parentId;                 // empty: top level of the book
    NodeKind kind = NodeKind::Chapter;
    std::string title;
    std::string synopsis;
    NodeStatus status = NodeStatus::Draft;
    double order = 0;
    std::int64_t wordCount = 0;  // of this node's own text
    Id povId;                    // planning (6): the viewpoint character (a worldbuilding entry), or empty
    std::int64_t targetWords = 0;   // planning (6): how long it's meant to be; 0 = no target
    std::int64_t targetPages = 0;   // 0.185: how many typeset pages it's meant to fill; 0 = no target
    int matter = 0;              // chapters: 0 the story, 1 front matter, 2 back matter (unnumbered)
    Time created = 0, modified = 0, deleted = 0;
};

// One saved version of a node's text, kept so changes can be undone later.
struct NodeVersion {
    std::int64_t id = 0;
    Time saved = 0;
    std::int64_t wordCount = 0;
    std::string reason;          // "autosave", "before import", "before restore"
};

// For bulk creation (imports).
struct NewNode {
    NodeKind kind = NodeKind::Chapter;
    std::string title;
    std::string content;         // document JSON (see studio/document.hpp); empty = empty document
    std::vector<NewNode> children;
};

// A picture in the artwork library. Each stored picture is listed once (by
// its content), however many chapters use it.
struct Artwork {
    Id id;
    std::string blob;            // SHA-256 of the file in objects/
    std::string name;
    std::string kind = "illustration";   // see ArtworkKind in studio/artwork.hpp
    int width = 0, height = 0;   // pixels
    std::string format;          // png, jpeg, ...
    std::string source;          // where it came from ("Imported from novel.epub", a file name)
    std::string notes;
    Time created = 0, modified = 0, deleted = 0;
};

// One edition of a book (Milestone 7): paperback, hardback, large print or
// ebook, each with its own ISBN. Print editions can have their own trim size,
// design and paper; empty means "the book's own" (its trim and Typesetting design).
struct Edition {
    Id id;
    Id bookId;
    std::string kind = "paperback";   // "paperback", "hardback", "large-print", "ebook"
    std::string name;                 // "" = the kind's name
    std::string isbn;
    std::string trim;                 // print: trim size id, "" = the book's
    std::string design;               // print: a preset id, "" = the book's Typesetting design
    std::string paper = "white";      // print: "white" or "cream"
    bool bleed = false;               // print: 0.125in bleed in the PDF
    bool colour = false;              // print: pictures in colour (CMYK)
    double order = 0;
    Time created = 0, modified = 0;
    bool print() const { return kind != "ebook"; }
};
const char* editionKindLabel(const std::string& kind);   // "Paperback", ...

// A worldbuilding entry (Milestone 8): a character, place, group, thing, piece
// of lore or event. It belongs to a world, or (world empty) to one independent book.
struct Entry {
    Id id;
    Id worldId;
    Id bookId;                        // only when worldId is empty
    std::string kind = "character";   // "character", "race", "creature", "place", "realm", "group", "thing", "lore", "magic", "event"
    std::string name;
    std::vector<std::string> aliases; // other names it goes by (also found in the text)
    std::string summary;              // a line or two
    std::string details;              // "Label: value" lines (Age: 34, Eyes: grey, ...)
    std::string notes;
    std::string imageBlob;
    // The page's sections, in order ("Appearance & personality" -> text), from the kind's template.
    std::vector<std::pair<std::string, std::string>> sections;
    // Pictures kept with the entry: its gallery (the main picture is imageBlob). Its image boards are
    // the app's boards marked as the entry's.
    struct Picture { std::string blob, caption; };
    std::vector<Picture> gallery;
    std::vector<std::pair<Id, std::string>> bookNotes;     // notes for one book (book id -> text)
    // A map (a place's or a realm's): the picture, and entries pinned on it (x and y from 0 to 1 across it).
    struct Pin { Id entry; double x = 0, y = 0; };
    std::string mapBlob;
    std::vector<Pin> pins;
    std::string pronunciation;                             // how its name is said ("ZAH-mez"), for the glossary
    // Its symbol (0.87), shown where it has no picture yet: an emoji or a character ("🐉"), or "icon:<name>" for one of
    // the app's drawn symbols ("icon:paw"). "" = its initials.
    std::string symbol;   // also "blob:<id>", a small picture of its own as its symbol (0.101)
    // Its colour (0.101): "#RRGGBB", or "" for the automatic one (a character's as on the timeline; else its kind's).
    std::string colour;
    // How its icon shows (0.101): "" its picture, with its symbol as a badge; "symbol" its symbol alone.
    std::string iconStyle;
    // A viewpoint character's chapter header picture (0.89): the picture a chapter seen through their eyes opens with
    // when it hasn't chosen its own ("" = their symbol, as an ornament, if it's one that prints).
    std::string headerBlob;
    // The mark a scene break takes before a scene seen through their eyes (0.109), when the book's Typesetting chooses
    // viewpoint marks: "" their symbol (a character or emoji, or its picture), a mark of its own ("~ ~ ~"), or
    // "blob:<id>" a small picture.
    std::string breakMark;
    // Spoilers: facts revealed in a book, so they're kept out of what readers of earlier books see. The key
    // is "detail:<label>", "section:<title>", "summary" or "entry" (the whole entry); the value a book.
    std::vector<std::pair<std::string, Id>> revealed;
    // Book versions (0.136): a part as it stands in a book. `part` is "summary", "details" (its "Label: value" lines,
    // merged by label) or "section:<title>". From that book on (or only in it); added to the text before it, or in its
    // place. See studio/asof.hpp.
    struct Version {
        std::string part;
        Id book;
        bool only = false;
        bool replaces = false;
        std::string text;
        bool operator==(const Version&) const = default;
    };
    std::vector<Version> versions;
    // Its palette (0.149): named colours ("Hair", "#6B3A2A"), in the writer's order, beside the single Colour above. Kept
    // in the page JSON, written "Palette colour: Hair | #6B3A2A" in its text forms. See studio/palette.hpp.
    struct Swatch {
        std::string name;
        std::string hex;   // "#RRGGBB"
        bool operator==(const Swatch&) const = default;
    };
    std::vector<Swatch> palette;
    const Id& revealedIn(const std::string& key) const;   // "" = not a spoiler
    void setRevealedIn(const std::string& key, const Id& book);
    double order = 0;
    Time created = 0, modified = 0, deleted = 0;

    const std::string& section(const std::string& title) const;   // "" if it has none
    void setSection(const std::string& title, const std::string& text);
    const std::string& bookNote(const Id& book) const;
    void setBookNote(const Id& book, const std::string& text);
};
// The sections an entry page of `kind` starts with (the built-in template).
const std::vector<std::string>& defaultEntryTemplate(const std::string& kind);
// A template line is a section's title, or a choice (0.37): "Status: Alive | Dead | Missing" offers those as buttons
// (the section's text is the one picked, or anything written instead), and "Traits (any): Brave | Loyal | Proud"
// lets several be picked ("Brave, Proud"). The title alone ("Status", "Traits") is the section's name on the page.
struct SectionSpec {
    std::string title;
    std::vector<std::string> options;   // empty: a written section
    bool many = false;                  // several can be picked
};
SectionSpec sectionSpec(const std::string& templateLine);
// The section's text with `option` picked or unpicked: one choice replaces the text (picking the one already
// picked clears it); several are kept as "A, B" in the options' order, with anything written that isn't one kept after.
std::string toggleSectionOption(const SectionSpec& spec, const std::string& text, const std::string& option);
// Whether `option` is picked in `text` (case and spacing ignored).
bool sectionOptionPicked(const SectionSpec& spec, const std::string& text, const std::string& option);
// A template written one section per line, and back.
std::vector<std::string> parseEntryTemplate(const std::string& lines);
std::string entryTemplateText(const std::vector<std::string>& sections);
const std::vector<std::string>& entryKinds();          // in display order
// The parts of a character's full name that stand for them too ("Maren Ada Holt": "Maren", "Holt", "Maren Holt", ...).
std::vector<std::string> nameParts(const std::string& fullName);
// Every name an entry goes by in the text: name, other names, and (characters) their parts.
std::vector<std::string> searchNames(const Entry& e);
// Where entries' names appear in a piece of text (byte offsets), longest names first and never
// overlapping; a name several entries share gives all their ids. For links between bible pages.
struct NameSpan { size_t start = 0, end = 0; std::vector<Id> ids; };
std::vector<NameSpan> findNames(const std::string& text, const std::vector<const Entry*>& entries);
const char* entryKindLabel(const std::string& kind);   // "Character"
const char* entryKindPlural(const std::string& kind);  // "Characters"

// A relationship between two entries, read from `from`: "Ada" Member of "The Guild".
struct EntryLink {
    Id from, to;
    std::string label;
};
// The relationships offered, each with how it reads from the other side.
struct Relation { const char* label; const char* reverse; };
const std::vector<Relation>& relations();
// A relationship the author made (0.38.2), kept with the world: "Admires" / "Admired by".
// `reverse` "" = not known yet (0.150): the other page shows it with an arrow ("Lantern → Made from → this page") rather
// than copying the words, which would read backwards. `same` = it reads the same both ways ("Similar to").
struct CustomRelation {
    std::string label, reverse;
    bool same = false;
    bool operator==(const CustomRelation&) const = default;
};
// The other side's wording for a made-up relationship ("Admires" -> "Admired by", "Haunted by" -> "Haunts",
// "Guardian of" -> "Has guardian"... best guesses, which the author can change). The label itself when it reads the same
// both ways ("Neighbour of", "Lives with"); "" when there's no sure guess (0.150; was the label itself).
std::string guessReverseRelation(const std::string& label);
// Whether a label reads the same both ways by its words ("Similar to", "Cousin of", anything "… with") (0.150).
bool looksSymmetric(const std::string& label);
// What an entry of `kind` can be linked as, with the kinds each usually points at ("place group"; "" = any).
struct RelationChoice { const char* label; const char* targets; };
const std::vector<RelationChoice>& relationsFor(const std::string& kind);
std::string reverseRelation(const std::string& label);   // a built-in one's other side; "" for any other label (0.150)
// A link read from one of its entries (0.150): the words as they read from there, or, when the other side's wording isn't
// known, the link's own words with `arrow` set, to be shown "Other → label → this page".
struct ReadLink {
    EntryLink link;
    Id other;
    std::string label;
    bool arrow = false;
};
// How it's written in a sentence from its entry: "Made from Glass", or "Lantern → Made from → this page" for an arrow.
std::string readLinkWords(const ReadLink& r, const std::string& otherName);
// Whether a relationship is one of the family's: parents, children, partners (married, engaged, former), brothers and
// sisters of every kind (0.57). These show under Family rather than among an entry's other relationships.
bool isFamilyRelation(const std::string& label);
// The kinds of partner (0.184). `how` is what the link's other entry is to the one it's read from ("Surviving spouse of"
// reads from the one who lived on, so the other is "late"); `former` ones are no longer together and never drawn as a
// couple. `menu` is how a menu offers it, said of the person being added.
struct PartnerKind { const char* label; const char* how; bool former; const char* menu; };
const std::vector<PartnerKind>& partnerKinds();
// The kind a partner link is, read from its `from` side, or from its `to` side when `fromTo` is false (nullptr when the
// label isn't a partner link).
const PartnerKind* partnerKind(const std::string& label, bool fromTo = true);
// The link that says `other` is a partner of this kind (`how`), read from the person it's added to: "Married to",
// "Surviving spouse of" for a late spouse.
std::string partnerLabel(const std::string& how);
// What a partner of this kind is called (0.184): "wife", "late husband", "ex-spouse", "civil partner". `sex` 1 female, 0 male,
// 2 not known. Each word reads back as its own kind when a bible page is pasted or imported.
std::string partnerWord(const std::string& how, int sex);
// Married, in a civil partnership, or widowed: drawn with the double line of a marriage.
bool marriageLike(const std::string& how);

// A place in a family tree that isn't a bible entry (0.184): generations not written about one by one ("Four
// generations"), or a person with no page of their own ("A daughter"). Kept with the world (setting
// "familynodes:<scope>", the scope as for world maps); ids start "fn". It's joined to entries and to other nodes as
// their parent or child, so a line can run from a founder through unnamed generations to a descendant. Trees draw it as
// a card of its own; the bible's pages and lists leave it out.
struct FamilyNode {
    Id id;
    std::string kind = "generations";   // or "person"
    std::string label;                  // "" = said from the kind and count
    int count = 0;                      // the generations it stands for (0 = not said)
    std::string note;
    std::vector<Id> parents, children;  // entries or nodes
    bool operator==(const FamilyNode&) const = default;
};
bool isFamilyNodeId(const Id& id);
// Its label, or "3 generations", "Unnamed generations", "Unnamed person".
std::string familyNodeText(const FamilyNode& n);

// Where an entry's name (or another name it goes by) appears in the manuscripts.
struct Mention {
    Id bookId, nodeId;
    int count = 0;
    std::string snippet;              // the first appearance, with some text either side
};

// A snapshot of a whole book's manuscript at one moment (Milestone 9), to
// compare against later. Kept until removed (autosaved versions are pruned).
struct Snapshot {
    Id id, bookId;
    std::string name;
    Time taken = 0;
    std::int64_t words = 0;
    int parts = 0;                    // chapters, scenes and parts saved
};
struct SnapshotNode {
    Id nodeId;
    NodeKind kind = NodeKind::Chapter;
    std::string title;
    std::string content;              // document JSON as it was
    std::int64_t words = 0;
};

// A comment on part of a chapter's or scene's text (Milestone 9). The text it's
// on carries a "comment" mark with the same id.
struct Comment {
    Id id;                            // 16 hex digits, made by the editor
    Id nodeId;
    std::string body;
    std::string quote;                // the text it was made on, as it was then
    Time created = 0, modified = 0;
    Time resolved = 0;                // 0 = open
};

struct OpenResult {
    bool ok = false;
    bool created = false;          // a new, empty library was made
    std::string error;
    std::vector<std::string> notes;  // e.g. sync-folder warning, backup made
};

class Library {
public:
    // Opens the library folder, creating it (and an empty library) if needed.
    // Makes a rotating backup and checks the database's integrity.
    // `backup`: false for another NorthRay app opening it alongside Writing Studio (NorthRay Conlang), so its opening
    // doesn't push Writing Studio's own backups out of the rotation.
    static std::unique_ptr<Library> open(const std::string& folder, OpenResult& result, bool backup = true);
    ~Library();
    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;

    const std::string& folder() const { return folder_; }
    int schemaVersion() const;
    static constexpr int kSchemaVersion = 8;

    // Everything is kept in memory and written through on every change.
    const std::vector<World>& worlds() const { return worlds_; }
    const std::vector<Series>& series() const { return series_; }
    const std::vector<Book>& books() const { return books_; }
    const std::vector<Membership>& memberships() const { return memberships_; }

    const World* world(const Id& id) const;
    const Series* seriesById(const Id& id) const;
    const Book* book(const Id& id) const;

    // Views (Trash excluded unless stated). Ordered as the user arranged them.
    std::vector<const World*> liveWorlds() const;
    std::vector<const Series*> seriesIn(const Id& worldId) const;      // "" = series outside worlds
    std::vector<const Book*> standaloneBooksIn(const Id& worldId) const;  // in no live series; "" = independent
    std::vector<const Book*> booksInSeries(const Id& seriesId, bool chronological = false) const;
    std::vector<const Series*> seriesOfBook(const Id& bookId) const;
    const Membership* membership(const Id& seriesId, const Id& bookId) const;
    std::vector<const Book*> liveBooks() const;                        // not the adaptations (0.154)
    // Adaptations (0.154): a script of a book is a version with its own text, kept under the book (not on the shelves, not
    // in a series). It shares the book's world: the bible, the calendar and the planning settings by world.
    std::vector<const Book*> adaptationsOf(const Id& bookId) const;    // newest last
    // `format` is a format id ("comic", "screenplay"…). `fromText`: starts with the book's chapters, their text and plan
    // notes (as paragraphs in Body style, for the writer to turn into script); else just the chapters' names and summaries.
    Id createAdaptation(const Id& bookId, const std::string& format, bool fromText, const std::string& title = {});
    bool inTrash(const World& w) const { return w.deleted != 0; }
    bool bookVisible(const Book& b) const;      // not trashed, and its world isn't trashed
    bool seriesVisible(const Series& s) const;

    // Creating. Names are trimmed; an empty name gets a sensible default.
    Id createWorld(const std::string& name);
    Id createSeries(const std::string& name, const Id& worldId);
    Id createBook(const std::string& title, const Id& worldId, const Id& seriesId = {});

    // Editing: replaces the stored fields (id, timestamps and order are kept).
    bool updateWorld(const World& w);
    bool updateSeries(const Series& s);
    bool updateBook(const Book& b);
    bool updateMembership(const Membership& m);

    // A book's plan as it is (0.122), so a plan import can be undone: the book's record, its parts, chapters and scenes
    // (place, details and text), its places in series, and every setting that names the book or one of its nodes (and
    // `alsoSettings`, by key).
    struct PlanState {
        bool valid = false;
        Book book;
        std::vector<ManuscriptNode> nodes;
        std::map<Id, std::string> contents;
        std::vector<Membership> memberships;              // of every series the book was in
        std::map<std::string, std::string> settings;      // key -> value
        std::vector<std::string> alsoSettings;
    };
    PlanState planState(const Id& bookId, const std::vector<std::string>& alsoSettings = {}) const;
    // Puts it back: nodes made since are removed, nodes changed or trashed since are as they were, and settings made
    // since are cleared.
    bool restorePlanState(const PlanState& s);

    // Book types (0.73): the built-in ones, then the author's own.
    std::vector<BookType> bookTypes() const;
    std::optional<BookType> bookType(const std::string& id) const;
    std::vector<BookType> customBookTypes() const;
    bool setCustomBookTypes(const std::vector<BookType>& types);   // ids made from names where missing
    // The type whose range holds this many words (the narrowest when several do); "" for none or no words.
    std::string suggestedBookType(std::int64_t words) const;
    // The colour of a type's bookmark: its own, or (for an old own type without one) a steady pick from the palette.
    std::string bookTypeColour(const std::string& typeId) const;
    // A palette colour no type uses yet (falls back to cycling when all are taken).
    std::string suggestedTypeColour() const;
    // A series' numbers worked out from its reading order: main books 1, 2, 3...; one sub-book after Book 2 is
    // "2.5", several are "2.1", "2.2"...; sub-books before the first main book count from 0.
    std::vector<std::pair<Id, std::string>> autoNumbers(const Id& seriesId) const;
    bool usesAutoNumbers(const Id& seriesId) const;
    // Sets a book's role in a series (and the book it's set during), renumbering an automatically numbered series.
    bool setSeriesRole(const Id& seriesId, const Id& bookId, SeriesRole role, const Id& during = {});

    // Ordering: the given ids, in their new order.
    bool reorderWorlds(const std::vector<Id>& ids);
    bool reorderSeries(const std::vector<Id>& ids);
    bool reorderStandaloneBooks(const std::vector<Id>& ids);
    bool reorderSeriesBooks(const Id& seriesId, const std::vector<Id>& bookIds, bool chronological);
    // Major arcs (0.185). Optional: a series with none reads exactly as before. Main books are grouped by arc,
    // in the arcs' order; books in no arc come after the arcs. Supplementary works follow their main book, and a
    // book between two main books follows the one before it unless it has an arc of its own.
    std::optional<Id> addArc(const Id& seriesId, const std::string& name);
    bool renameArc(const Id& seriesId, const Id& arcId, const std::string& name);
    bool moveArc(const Id& seriesId, const Id& arcId, int delta);
    bool deleteArc(const Id& seriesId, const Id& arcId);          // its books stay in the series, in no arc
    bool setBookArc(const Id& seriesId, const Id& bookId, const Id& arcId);   // empty arcId: no arc
    const SeriesArc* arcOf(const Id& seriesId, const Id& bookId) const;     // the arc a book reads in (its main book's for a supplement)
    // ", set during <title>", ", set between books", ", alternate perspective on <title>", ... then ", in arc <name>"
    // when the series has arcs: the words Plan and bible exports use, which the Plan import reads back.
    std::string placementPhrase(const Membership& m) const;
    // Supplementary works shown under a main book, in category order (1.1 to 1.4) then their own order.
    std::vector<const Book*> supplementsOf(const Id& seriesId, const Id& mainBookId) const;

    // Moving. A book belongs to the world of any series it's in, so adding it to
    // a series in another world moves it there, and leaves series it no longer fits.
    // seriesLostByMove() lists those series so the UI can ask first.
    std::vector<const Series*> seriesLostByMove(const Id& bookId, const Id& toWorldId) const;
    bool addBookToSeries(const Id& bookId, const Id& seriesId);
    bool removeBookFromSeries(const Id& bookId, const Id& seriesId);  // keeps the book
    bool makeStandalone(const Id& bookId);                           // leaves every series
    bool moveBookToWorld(const Id& bookId, const Id& worldId);
    // Moves the series and the member books that were in its old world.
    bool moveSeriesToWorld(const Id& seriesId, const Id& worldId);

    // Trash: nothing is lost until the Trash is emptied.
    bool trashWorld(const Id& id);
    bool trashSeries(const Id& id);
    bool trashBook(const Id& id);
    bool restore(const Id& id);
    struct TrashCounts { int worlds = 0, series = 0, books = 0, entries = 0; };
    TrashCounts trashCounts() const;
    bool emptyTrash();

    // Manuscripts. Lists are live nodes in the user's order.
    const std::vector<ManuscriptNode>& nodes() const { return nodes_; }
    const ManuscriptNode* node(const Id& id) const;
    std::vector<const ManuscriptNode*> childrenOf(const Id& bookId, const Id& parentId) const;
    // Depth-first, in reading order.
    std::vector<const ManuscriptNode*> manuscriptOf(const Id& bookId) const;
    std::vector<const ManuscriptNode*> trashedNodesOf(const Id& bookId) const;  // top-most trashed nodes
    static bool canContain(std::optional<NodeKind> parent, NodeKind child);  // nullopt = book level
    // Creates after `afterId` among its siblings (or at the end). An empty
    // title gets "Chapter 3" etc. Returns "" if the nesting isn't allowed.
    Id createNode(const Id& bookId, const Id& parentId, NodeKind kind, const std::string& title = {}, const Id& afterId = {});
    bool updateNode(const ManuscriptNode& n);           // title, synopsis, status, kind, viewpoint, target
    bool moveNode(const Id& id, const Id& newParentId, int index);  // index among live siblings; -1 = end
    bool trashNode(const Id& id);                       // with everything inside it
    // Text. saveNodeContent sanitises, updates word counts (node and book) and
    // keeps a version every few minutes of editing (newest kVersionsKept).
    std::string nodeContent(const Id& id) const;        // document JSON; empty document if none
    bool saveNodeContent(const Id& id, const std::string& docJson);
    std::vector<NodeVersion> nodeVersions(const Id& id) const;  // newest first
    std::string nodeVersionContent(std::int64_t versionId) const;
    bool restoreNodeVersion(const Id& id, std::int64_t versionId);  // the current text is kept as a version first
    bool restoreNodeText(const Id& id, const std::string& docJson); // the same, from any text (a snapshot's)
    static constexpr int kVersionsKept = 40;
    static constexpr Time kVersionInterval = 10 * 60;
    // Adds a whole tree (an import) in one transaction, at the end of `parentId`.
    // Returns the ids of the top-level nodes created.
    std::vector<Id> addNodes(const Id& bookId, const Id& parentId, const std::vector<NewNode>& tree);
    std::int64_t bookWordCount(const Id& bookId) const;

    // Images and other binary files, stored once by content (SHA-256).
    std::string storeBlob(const std::string& bytes);  // returns the hash, "" on failure
    std::string blobPath(const std::string& hash) const;

    // Artwork library.
    const std::vector<Artwork>& artworks() const { return artworks_; }
    std::vector<const Artwork*> liveArtworks() const;          // newest first
    const Artwork* artwork(const Id& id) const;
    const Artwork* artworkForBlob(const std::string& hash) const;
    // Stores the picture and lists it (or returns the existing entry for the same
    // picture, bringing it out of the Trash). Returns "" if it isn't a picture.
    Id addArtwork(const std::string& bytes, const std::string& name, const std::string& source = {});
    // Lists a picture that's already stored (imports, older libraries).
    Id registerArtwork(const std::string& hash, const std::string& name, const std::string& source = {});
    bool updateArtwork(const Artwork& a);                      // name, kind, notes
    bool trashArtwork(const Id& id);                           // restore() brings it back
    // Live chapters and scenes whose text uses the picture.
    std::vector<const ManuscriptNode*> artworkUsage(const std::string& hash) const;

    // Editions of a book, in order. A book with none gets a paperback and an
    // ebook the first time ensureEditions() is called (the paperback takes the
    // book's ISBN and the publishing settings it had).
    std::vector<const Edition*> editionsOf(const Id& bookId) const;
    const Edition* edition(const Id& id) const;
    Id addEdition(const Id& bookId, const std::string& kind);
    bool updateEdition(const Edition& e);
    bool removeEdition(const Id& id);                         // gone for good (it holds settings, not writing)
    bool ensureEditions(const Id& bookId);
    // Worldbuilding: entries of a world, or of an independent book (worldId empty).
    std::vector<const Entry*> entriesOf(const Id& worldId, const Id& bookId = {}) const;   // live, by name
    std::vector<const Entry*> trashedEntries() const;
    const Entry* entry(const Id& id) const;
    Id createEntry(const Id& worldId, const Id& bookId, const std::string& kind, const std::string& name);
    bool updateEntry(const Entry& e);
    bool trashEntry(const Id& id);                     // restore() brings it back
    // Starting the bible again (0.38.1): every live entry of the world (or independent book) to the Trash, in one go;
    // with `everything`, its languages, image boards, page templates and the Checks, kinds and sharing choices too.
    // `undoBibleReset` brings it all back (the entries from the Trash, the rest as it was).
    struct BibleReset {
        std::vector<Id> trashed;
        std::vector<std::pair<std::string, std::string>> settings;   // key -> value before
    };
    bool resetBible(const Id& worldId, const Id& bookId, bool everything, BibleReset& out);
    // The world's (or independent book's) own kinds of relationship (setting "relations:world:<id>" or ":book:<id>").
    std::vector<CustomRelation> customRelations(const Id& worldId, const Id& bookId) const;
    bool setCustomRelations(const Id& worldId, const Id& bookId, const std::vector<CustomRelation>& list);
    // Adds one if no relationship (built-in or the world's) has that label already; returns the label as kept.
    std::string ensureRelation(const Id& worldId, const Id& bookId, const std::string& label);
    // How a link reads from its other side: the world's own kinds first, then the built-in ones.
    // "" when it isn't known (0.150): neither built in, nor the world's own with a reverse, nor a sure guess.
    std::string relationReverse(const Id& worldId, const Id& bookId, const std::string& label) const;
    // An entry's links as they read from it (0.150), each once: an incoming link that says what one of its own already
    // says ("Includes A" here and "Part of" this on A; a same-both-ways label on both) is left out. In the stored order.
    std::vector<ReadLink> readLinks(const Id& worldId, const Id& bookId, const Id& entryId) const;
    ReadLink readLink(const Id& worldId, const Id& bookId, const EntryLink& link, const Id& from) const;   // one, as is
    // Whether `from` already holds a link to `to` that says `label`, either way round (0.150).
    bool linkCovered(const Id& worldId, const Id& bookId, const Id& from, const Id& to, const std::string& label) const;
    // Renames a kind of relationship in every link of the world's entries (and the list), in one go.
    bool renameRelation(const Id& worldId, const Id& bookId, const std::string& from, const CustomRelation& to);
    // How many of the world's links use a label.
    int relationUses(const Id& worldId, const Id& bookId, const std::string& label) const;
    bool undoBibleReset(const BibleReset& reset);
    std::vector<EntryLink> linksOf(const Id& entryId) const;   // both directions, as stored
    const std::vector<EntryLink>& allLinks() const { return links_; }   // every link in the library (0.110: undoing imports)
    // Tidying the bible. An entry already there by this name (any case, either apostrophe), of `kind` if given.
    const Entry* findEntryNamed(const Id& worldId, const Id& bookId, const std::string& name, const std::string& kind = {}) const;
    // Folds `other` into `keep`: its names become other names, its text and picture are added, its links and
    // viewpoint chapters move over; then it goes to the Trash (so a merge can be undone from there).
    bool mergeEntries(const Id& keep, const Id& other);
    struct TidyReport { int merged = 0, moved = 0; std::vector<std::string> mergedNames; };
    // A world's bible: entries left with its books (from before they joined the world) move into it, and
    // copies of one entry (the same name and kind; or a character and a creature of one name) are merged.
    TidyReport tidyBible(const Id& worldId);
    // Entries that look filed under the wrong kind, with why.
    struct KindSuggestion { Id entry; std::string kind; std::string why; };
    std::vector<KindSuggestion> kindSuggestions(const Id& worldId, const Id& bookId = {}) const;
    // A character's close family, from the bible's relationships ("Parent of", "Child of", "Partner
    // of", "Married to", "Sibling of"); siblings include anyone sharing a parent. Each list by name.
    // `how` (0.46) says what kind each parent, child or sibling is: "" a birth parent or child, or a full brother or
    // sister; "adoptive", "step" or "foster" for parents, children and siblings; "twin" and "half" for siblings. A
    // sibling linked with its kind ("Twin of", "Half-sibling of" ...) is that kind; one found through a parent is
    // "half" when their birth parents differ, and takes the parent's kind when that parent is adoptive, step or foster.
    // 0.57: "Triplet of" makes "triplet" siblings (a triplet's triplets are the person's too). `partners` are the
    // current ones ("Partner of", "Married to", "Engaged to"), with `partnerHow` "married", "engaged" or "";
    // `formerPartners` ("Former partner of") are kept apart: never drawn as a couple.
    // 0.184: `partnerHow` and `formerHow` are a PartnerKind's how ("married", "dating", "late", "divorced"...).
    struct Family {
        std::vector<Id> parents, partners, siblings, children, formerPartners;
        std::map<Id, std::string> how, partnerHow, formerHow;
    };
    Family familyOf(const Id& entryId) const;
    Family familyOf(const Id& entryId, bool sharedParents) const;   // false: only its own links
    // Everyone joined to `root` by family (parents, children, partners, siblings), laid out as a tree:
    // each person's generation (0 = root's, negative = older) and position across (in card widths).
    struct FamilyLayout {
        // inLaw: married into this family (beside their partner; their own parents and siblings belong to their own
        // family's tree, which isn't drawn here).
        // joined (0.47, in-laws): "married" (married to one of the family), "partner", or "parent" (a child's other parent);
        // 0.57: "engaged", and "former" (a child's other parent who was a partner once).
        struct Person { Id id; int generation = 0; float x = 0; bool inLaw = false; std::string joined; };
        std::vector<Person> people;
        std::vector<std::pair<Id, Id>> couples;        // partners, drawn side by side
        std::vector<std::pair<Id, Id>> parentChild;    // parent, child
        std::map<std::pair<Id, Id>, std::string> parentHow;   // (parent, child) -> "", "adoptive", "step" or "foster"
        // Brothers and sisters of a kind ("twin", "triplet", "half", "step", "adoptive", "foster", or "" for full ones joined only by
        // their own link, with no parent drawn): drawn joined to each other (0.46).
        struct Siblings { Id a, b; std::string how; bool sharedParents = false; };
        std::vector<Siblings> siblings;
        int minGeneration = 0, maxGeneration = 0;
        float width = 0;                               // in card widths
        bool cut = false;                              // more people than `limit`: the rest are left out
    };
    // A tree (0.38.3). `bloodline` false: one person's tree: their ancestors, brothers and sisters, partners and
    // descendants (with the partners of those). true: a family from its founder: the founder and their partners, the
    // founder's brothers and sisters, and every descendant with their partners. Partners from other families are
    // `inLaw`: their own relatives aren't followed, so families joined by marriage stay separate trees.
    FamilyLayout familyLayout(const Id& root, int limit = 150, bool bloodline = false) const;
    // The families in a world: each founder's bloodline (a founder has no parents in the bible and children whose
    // other parent is a founder too, or none; or a set of brothers and sisters with no parents), named after the
    // surname most of its own people share ("" if none), largest first. `root` is a founder.
    // `name`: "The Smith family", told apart when two share a surname ("The Smith family (Ralph's)").
    struct FamilyGroup { Id root; std::string surname; int people = 0; std::string name; };
    std::vector<FamilyGroup> families(const Id& worldId, const Id& bookId = {}) const;
    // Family nodes (0.184) of a world (or a book with none).
    std::vector<FamilyNode> familyNodes(const Id& worldId, const Id& bookId) const;
    bool setFamilyNodes(const Id& worldId, const Id& bookId, const std::vector<FamilyNode>& nodes);
    // A node from the worlds whose families have been looked at (nullptr if not found).
    const FamilyNode* familyNode(const Id& id) const;
    // An entry's name, or a node's text.
    std::string familyName(const Id& id) const;
    // Free arranging (0.184): where cards of one tree were moved by hand, in card steps (x across, y down the rows) from
    // the tree's top left. A tree's places are kept per person it's drawn from and per kind (theirs, or the family's).
    std::map<Id, std::pair<float, float>> treePlaces(const Id& root, bool bloodline) const;
    bool setTreePlaces(const Id& root, bool bloodline, const std::map<Id, std::pair<float, float>>& places);
    bool addLink(const Id& from, const Id& to, const std::string& label);
    bool removeLink(const Id& from, const Id& to, const std::string& label);
    // Searches the manuscripts of the entry's world (or its book) for its names.
    std::vector<Mention> mentionsOf(const Entry& e) const;
    // For planning: which entries appear in each chapter and scene of a book
    // (node id -> entry ids, most mentioned first). One pass over the text.
    std::map<Id, std::vector<Id>> appearancesIn(const Id& bookId) const;
    // Comments (schema 8).
    std::vector<const Comment*> commentsOf(const Id& nodeId) const;     // in the order made
    std::vector<const Comment*> commentsInBook(const Id& bookId) const; // in manuscript order
    const Comment* comment(const Id& id) const;
    bool addComment(const Id& nodeId, const Id& commentId, const std::string& quote);
    bool updateComment(const Id& id, const std::string& body);
    // Resolving or removing also takes its mark out of the stored text when
    // `stripText` is set (the editor does it itself when the chapter is open).
    bool resolveComment(const Id& id, bool resolved, bool stripText);
    bool removeComment(const Id& id, bool stripText);
    bool commentAnchored(const Comment& c) const;                       // its mark is still in the text
    // Snapshots of a book (schema 7).
    Id takeSnapshot(const Id& bookId, const std::string& name);
    std::vector<Snapshot> snapshotsOf(const Id& bookId) const;    // newest first
    std::vector<SnapshotNode> snapshotNodes(const Id& snapshotId) const;   // in manuscript order
    bool renameSnapshot(const Id& snapshotId, const std::string& name);
    bool removeSnapshot(const Id& snapshotId);
    // Words added while writing, per day (local "YYYY-MM-DD"), from the editor's saves;
    // imports don't count. bookId "" = every book.
    std::map<std::string, std::int64_t> wordsWritten(const Id& bookId, const std::string& fromDay) const;
    static std::string localDay(Time t);
    // Small per-library settings (a book's typesetting design, ...), kept in the database.
    std::string setting(const std::string& key) const;
    // A world's page template for one kind (its own if edited, else the built-in one), and editing it.
    std::vector<std::string> entryTemplate(const Id& worldId, const std::string& kind) const;
    bool setEntryTemplate(const Id& worldId, const std::string& kind, const std::vector<std::string>& sections);
    // An entry's sections in its template's order, with any it has beyond the template after them.
    std::vector<std::pair<std::string, std::string>> entrySections(const Entry& e) const;
    // The choice behind one of the entry's sections ("" options if it's written, or not from the template).
    SectionSpec entrySectionSpec(const Entry& e, const std::string& title) const;
    bool setSetting(const std::string& key, const std::string& value);

    // A whole-library JSON file (without images) for moving or archiving.
    bool exportJson(const std::string& path, std::string& error) const;

    // A world as files, for keeping it in a repository (0.61, sync.cpp): path -> bytes, or a file on disk (pictures
    // and fonts, read when needed). Every row of the world's tables is one JSON file holding its columns.
    struct WorldFile {
        std::string bytes;
        std::string diskPath;
    };
    std::map<std::string, WorldFile> worldFiles(const Id& world) const;
    // Files changed elsewhere written back (bytes, or nullopt for gone), in one transaction, then everything is read
    // again. `keepVersions` adds a saved version to chapters (their text from the other computer). Rows that don't
    // belong to `world` are refused.
    bool applyWorldFiles(const Id& world, const std::map<std::string, std::optional<std::string>>& changes,
                         const std::vector<std::pair<Id, std::string>>& keepVersions, std::string& error);
    bool reload();
    // Whether another program (NorthRay Drawing, Conlang) has written to the library since the last call: SQLite's
    // data_version, which this connection's own writes don't change (suite 0.194). The first call only remembers it.
    bool changedElsewhere();
    // Makes a backup copy of the database now. Keeps the newest `keep`.
    bool backup(std::string& error, int keep = 10, std::string* madePath = nullptr);
    // A complete copy of the database written to `dbPath` (0.84: an import's preview works on one).
    bool copyDatabaseTo(const std::string& dbPath, std::string& error);
    // Rows changed through this library since it was opened (for "back up if anything changed").
    long long changesMade() const;

    const std::string& lastError() const { return error_; }
    // How many rows this connection has changed so far (0.183): a cheap way to tell that something has been saved.
    std::int64_t changeCount() const;

private:
    Library() = default;
    bool load();
    bool exec(const char* sql);
    bool begin();
    bool commit();
    void rollback();
    bool saveWorld(const World& w);
    bool saveSeries(const Series& s);
    bool saveBook(const Book& b);
    bool saveMembership(const Membership& m);
    bool renumberTx(const Id& seriesId);   // inside a transaction: the series' automatic numbers
    bool resequenceTx(const Id& seriesId);   // inside a transaction: reading order = the order shown
    bool deleteMembership(const Id& seriesId, const Id& bookId);
    bool moveBookToWorldTx(Book& b, const Id& worldId);
    bool saveNode(const ManuscriptNode& n);
    bool updateBookWordCountTx(const Id& bookId);
    bool addVersionTx(const Id& nodeId, const std::string& content, std::int64_t words, const std::string& reason);
    ManuscriptNode* nodeMut(const Id& id);
    bool loadNodes();
    void collectSubtree(const Id& id, std::vector<Id>& out) const;
    World* worldMut(const Id& id);
    Series* seriesMut(const Id& id);
    Book* bookMut(const Id& id);
    double nextOrder(double maxSoFar) const { return maxSoFar + 1; }

    std::string folder_;
    sqlite3* db_ = nullptr;
    long long dataVersion_ = -1;
    std::vector<World> worlds_;
    std::vector<Series> series_;
    std::vector<Book> books_;
    std::vector<Membership> memberships_;
    std::vector<ManuscriptNode> nodes_;
    std::vector<Artwork> artworks_;
    std::vector<Edition> editions_;
    std::vector<Entry> entries_;
    std::vector<Comment> comments_;
    bool loadComments();
    bool saveComment(const Comment& c);
    bool stripCommentMark(const Id& nodeId, const Id& commentId);
    std::vector<EntryLink> links_;
    // Look-ups for big bibles (0.59): an entry's place in entries_ by id, and each entry's links by position in
    // links_. Built when first needed; entries_ only grows between loads, and every change to links_ calls
    // linksChanged(), so they're checked by size and rebuilt then.
    mutable std::unordered_map<Id, std::size_t> entryAt_;
    mutable std::size_t entryAtSize_ = (std::size_t)-1;
    mutable std::unordered_map<Id, std::vector<std::size_t>> linksAt_;
    mutable bool linksAtValid_ = false;
    void indexEntries() const;
    // Family nodes by scope, read when a family there is first looked at, and again after any change (0.184).
    mutable std::map<std::string, std::vector<FamilyNode>> famNodes_;
    mutable long long famNodesAt_ = -1;
    const std::vector<FamilyNode>& famNodesIn(const std::string& scope) const;
    std::string famScopeOf(const Id& entryId) const;
    std::vector<EntryLink> nodeLinksOf(const Id& id) const;   // the parent links nodes make, as entries' links
    void linksChanged() { linksAtValid_ = false; }
    bool loadEntries();
    bool saveEntry(const Entry& e);
    Entry* entryMut(const Id& id);
    bool loadEditions();
    bool saveEdition(const Edition& e);
    bool loadArtworks();
    bool saveArtwork(const Artwork& a);
    Artwork* artworkMut(const Id& id);
    bool registerArtworksInText();     // lists pictures used in text that aren't listed yet
    mutable std::string error_;
    // appearancesIn, kept per chapter (0.35): a long book's Planning opens without reading every chapter again.
    // A chapter is read again when its text's length, word count or modified time changes, or the bible's names do.
    struct AppearanceCache { std::int64_t length = -1, words = -1; Time modified = 0; std::uint64_t names = 0; std::vector<std::pair<int, Id>> found; };
    mutable std::map<Id, AppearanceCache> appearanceCache_;
    mutable std::set<Id> appearanceLoaded_;   // books whose cache file has been read this session (0.72)
};

// Helpers shared with the app.
std::string newId();
Time now();
std::string sha256Hex(const std::string& bytes);
// Write-to-temp, flush, then replace: the target is never left half-written.
bool atomicWrite(const std::string& path, const std::string& bytes, std::string& error);
// True when the path looks like it's inside a cloud-sync folder.
bool looksLikeSyncFolder(const std::string& path);

}  // namespace studio
