// NorthRay Writing Studio: the Windows application.
//
// Milestone 1 is the Author Library: worlds, series and books, organised
// without ever copying files. The window is three panes (library sidebar,
// page, properties) under a workspace bar whose later workspaces (Writing,
// Typesetting, ...) are visible but switched off until they exist.
#pragma once
#include "cjui/mic.hpp"

#include <optional>

#include "cjui/window.hpp"
#include "cjui/icons.hpp"
#include "studio/worldmaps.hpp"
#include "studio/globe.hpp"
#include "studio/goals.hpp"
#include "studio/plants.hpp"
#include "studio/findreplace.hpp"
#include "studio/innertext.hpp"
#include "studio/asof.hpp"
#include "studio/submission.hpp"
#include "studio/wordreturn.hpp"
#include "studio/namegen.hpp"
#include "studio/chapter_dates.hpp"
#include "glyph/glyph.hpp"
#include "studio/glyphlink.hpp"
#include "studio/conlang.hpp"
#include "studio/cover.hpp"
#include "studio/ebook.hpp"
#include "studio/artwork.hpp"
#include "studio/import.hpp"
#include "studio/bible_export.hpp"
#include "studio/library.hpp"
#include "studio/calendar.hpp"
#include "studio/entry_paste.hpp"
#include "studio/fonts.hpp"
#include "studio/toolbar.hpp"
#include "studio/typeset.hpp"
#include "studio/pagetargets.hpp"
#include "studio/publish.hpp"
#include "studio/review.hpp"
#include "studio/sync.hpp"
#include "web_pane.hpp"

#include <atomic>
#include <mutex>
#include <deque>
#include <map>
#include <thread>
#include <set>
#include <nlohmann/json.hpp>
#include <memory>
#include <string>
#include <vector>

namespace nrs {

using namespace cjui;
using studio::Id;

enum class View { Worlds, AllBooks, World, Series, Independent, Trash, Book, Settings, Artwork, FromGitHub, Authors };
// The workspace tabs along the top. Import is the preview shown before an import.
enum class Workspace { Library, Writing, Import, Typesetting, Preview, Publishing, Worldbuilding, Planning, Review };

inline constexpr float kWriteSideW = 230, kWriteBarH = 52, kViewerHeadH = 64;   // Writing's outline and chapter bar (0.70)
inline constexpr float kMinPageW = 640;      // the narrowest the page gets beside Writing's outline before it folds into a drawer (0.99)
inline constexpr float kMinCardPageW = 560;  // ... and beside a details card before the card goes under the page (0.99)
inline constexpr float kTopH = 46, kSideW = 260, kPanelW = 330, kStatusH = 28, kRailW = 76;
inline constexpr UINT WM_APP_IMPORT = WM_APP + 20;  // an import file has been read (lParam: Plan*)
inline constexpr UINT WM_APP_TYPESET = WM_APP + 21; // a book has been typeset (wParam: generation, lParam: typeset::Book*)
inline constexpr UINT WM_APP_EDITION = WM_APP + 22;
inline constexpr UINT WM_APP_SYNC_CALL = WM_APP + 23; // the sync thread asks for something done on the window's thread (lParam: std::function<void()>*)
inline constexpr UINT WM_APP_CALL = WM_APP + 25;      // run on the window's thread, then deleted (lParam: std::function<void()>*; 0.119)
inline constexpr UINT WM_APP_SYNC_DONE = WM_APP + 24; // a sync has finished (lParam: SyncResult*) // an edition has been typeset for Publishing (same parameters)

// Writing commands (menus, the outline's right-click menu).
enum WCmd {
    WNewChapterAfter = 5000, WNewSceneInside, WNewPart, WRename, WMoveUp, WMoveDown, WTrash, WRestore,
    WNewChapter, WNewScene, WPrev, WNext, WLibrary,
    WKindBase = 5100, WStatusBase = 5200, WIntoBase = 5300,
};

// What the properties panel is editing.
struct Focus {
    enum Kind { None, World, Series, Book, Node, Artwork, Picture, Edition, Entry, Plan, Snapshot, Goal, Comment, Board, BoardItem, Cover, Language, Share, Relation, Font, Thread, Beat, Structure, Sync, BookType, Calendar, Author } kind = None;
    // Author (0.190): an author profile (id), on the Library's Authors page.
    // Calendar (0.74): the bible's calendar (id its setting key), contextSeries the value being edited ("m:2:name").
    // BookType (0.73): one of the author's own book types (id), edited on the Settings page.
    // Thread, Beat (0.50): a plot thread or a structure beat (id), of a book (contextSeries). Structure: one of the
    // author's own (id), of the book whose plan is open (contextSeries).
    // Language: a constructed language (id); contextSeries "w:<word>" for one of its words.
    // Board: an image board (id). BoardItem: a picture on one (id; contextSeries: the board).
    // Picture: a picture in the open chapter's text (id: the chapter, contextSeries: its position).
    Id id;
    Id contextSeries;  // for a book shown inside a series: its number and kind there
    bool operator==(const Focus& o) const { return kind == o.kind && id == o.id && contextSeries == o.contextSeries; }
};

enum Field {
    FName, FSubtitle, FAuthor, FPenName, FGenre, FLanguage, FIsbn, FEdition, FTags, FAccent, FNumber,
    FCaption, FAlt, FDescription, FNotes, FSynopsis, FSearch, FTarget, FStoryDay, FWhen,
    FSection, FBookNote, FTemplate, FFind, FRepo, FToken, FTopSearch, FTimeOfDay, FVersion, FPicker, FTargetPages, FieldCount
};
// The fields that take several lines.
inline bool isMultiField(int f) { return f == FDescription || f == FNotes || f == FSynopsis || f == FSection || f == FBookNote || f == FTemplate || f == FVersion; }

struct Settings {
    std::string libraryFolder;
    bool gallery = true;
    bool showPanel = true;
    bool showSide = true;      // the outline / sidebar on the left (F3)
    int sort = 0;          // 0 title, 1 series order, 2 author, 3 status, 4 recently changed
    int theme = 0;         // 0 system, 1 light, 2 dark
    std::vector<std::string> collapsedWorlds;
    std::string units = "in";  // in, cm, mm, px
    // Ebook preview
    std::string ebookDevice = "ereader", ebookTheme = "white", ebookFont = "book";
    double ebookScale = 1.0;
    // Where you were: reopened on the next start.
    std::string lastBook, lastNode;
    bool lastInWriting = false;
    std::string lastPlace = "{}";   // exactly where you were (0.129): placeNow() as JSON
    // The window's place and size when it closed (0.129), in screen pixels; maximised or not.
    int winX = 0, winY = 0, winW = 0, winH = 0;
    bool winMax = false;
    bool writingDetails = false;
    bool writingPanel = true;     // Writing's side panel of tools (0.131); folded with its cross, back with Details or F4
    bool outlineScenes = true;    // Writing's outline lists each chapter's scenes under it, with their dates (0.108)
    std::string contact;   // (0.119) the writer's contact details for manuscripts, as studio::submission::contactJson; kept on this PC only
    bool typesetDesign = true;    // Typesetting's design choices shown in a card (0.71)
    bool previewChoices = true;   // Preview's device and reader's settings shown in a card (0.71)   // Writing shows the chapter's details in a card (0.70; F4)
    bool entryList = false;   // Worldbuilding shows entries as a list of rows rather than cards (0.59)
    // How buttons and menus show commands (0.87): "both" (icons with words), "icons" (icons, words as tooltips), "words".
    std::string labels = "both";
    // Books written in lately, newest first, each with the chapter it was on (0.58): NorthRay Launcher's Jump back in.
    std::vector<std::pair<std::string, std::string>> recentBooks;
    // The editor's writing view (font, size, width, focus, typewriter, spellcheck, hints, names), kept as the editor sends it.
    std::string writingView = "{}";   // JSON
    // Backups: also copied to this folder (another drive, a USB stick, a synced folder), if set.
    std::string backupFolder;
    // Tools (phase 3, 0.100): as a toolbar under the tabs, or as the "… tools" menus; each bar's changes, by bar.
    bool toolsAsMenus = false;
    int iconSize = 1;   // character icons in the bible (0.101): 0 small, 1 medium, 2 large
    std::map<std::string, studio::toolbar::Custom> toolBars;
    // Inner text (0.139): how dialogue is quoted in your books ("double" or "single"), and the marks you put round a note
    // to yourself in a draft ("[" "]"), for Convert marked text. A book can say otherwise in Typesetting.
    std::string dialogueQuotes = "double";
    std::string noteOpen = "[", noteClose = "]";
};

// A group of keyboard shortcuts ("Library" -> {"Ctrl+N", "New book"}, ...).
using ShortcutGroup = std::pair<std::wstring, std::vector<std::pair<std::wstring, std::wstring>>>;

// WM_COPYDATA's dwData for "open this book" from a second launch (NorthRay Launcher's Jump back in, 0.58).
inline constexpr ULONG_PTR kOpenBookMessage = 0x4E52424B;   // "NRBK"

// NORTHRAY_TIMING=<file> (a developer's tool, 0.72): how long the named parts of drawing take, appended when over 2 ms.
struct StudioTimer {
    explicit StudioTimer(const char* what);
    ~StudioTimer();
    const char* what;
    long long start;
};

// The bible's kinds at a glance (0.87): each kind's colour (the editor's links and name cards use the same ones) and
// its symbol (a person, a paw, a house, a mountain, a shield, a gem, a scroll, a star, a flag, a speech bubble).
cjui::Color entryKindColor(const std::string& kind, bool dark);
cjui::Icon entryKindIcon(const std::string& kind);

class StudioApp : public AppWindow {
public:
    // `icon` (0.87): drawn in the dot's colour in place of the dot.
    struct PageTab { std::wstring label; int count = -1; bool on = false; std::function<void()> act; Color dot{}; bool hasDot = false; cjui::Icon icon = cjui::Icon::None; };
    // A row of tabs (the chosen one in strong ink over the accent); tabs that don't fit before `right` go in "More".
    // Returns the row's height.
    float pageTabs(const std::string& id, float x, float y, float right, const std::vector<PageTab>& tabs, const std::vector<PageTab>& more = {});
    struct ToolItem {
        std::wstring label;
        std::function<void()> act;
        int kind = 0;   // 0 an item, 1 a line between groups, 2 a small heading, 3 a choice (0.130)
        bool checked = false, enabled = true;
        std::vector<ToolItem> sub;
        static ToolItem item(std::wstring l, std::function<void()> a, bool checked = false) { ToolItem t; t.label = std::move(l); t.act = std::move(a); t.checked = checked; return t; }
        static ToolItem line() { ToolItem t; t.kind = 1; return t; }
        static ToolItem heading(std::wstring l) { ToolItem t; t.kind = 2; t.label = std::move(l); return t; }
        static ToolItem menu(std::wstring l, std::vector<ToolItem> s) { ToolItem t; t.label = std::move(l); t.sub = std::move(s); return t; }
        // A choice (0.130): what it's set to now, and its options. The side panel shows it as a chip that opens its
        // options in place; a menu shows it as a submenu with the current one ticked.
        std::wstring value;
        std::vector<std::wstring> options;
        int current = -1;
        std::function<void(int)> pick;
        std::vector<Color> optionColours;      // a swatch beside each option, when given
        std::vector<cjui::Icon> optionIcons;   // an icon beside each option, when given
        Color chipColour{};
        bool hasChipColour = false;
        static ToolItem choice(std::wstring l, std::wstring v, std::vector<std::wstring> opts, int cur, std::function<void(int)> p) {
            ToolItem t; t.kind = 3; t.label = std::move(l); t.value = std::move(v); t.options = std::move(opts); t.current = cur; t.pick = std::move(p); return t;
        }
        ToolItem withIcon(cjui::Icon ic) const { ToolItem t = *this; t.icon = ic; return t; }
        // On a workspace's toolbar (phase 3, 0.100): its id (kept in the writer's changes), default group
        // (studio::toolbar::Group; 0 = menu only) and icon; `rare` keeps it in More whatever the writer does.
        std::string id;
        int group = 0;
        cjui::Icon icon = cjui::Icon::None;
        bool rare = false;
        ToolItem in(std::string toolId, int toolGroup, cjui::Icon toolIcon = cjui::Icon::None) const {
            ToolItem t = *this;
            t.id = std::move(toolId);
            t.group = toolGroup;
            t.icon = toolIcon;
            return t;
        }
        ToolItem rarely(std::string toolId) const { ToolItem t = *this; t.id = std::move(toolId); t.rare = true; return t; }
    };
    bool create(HINSTANCE inst, int show);
    // Command line: WritingStudio.exe [--import] <file> opens the import preview for that file.
    void handleCommandLine();
    // Opens a book at a chapter for NorthRay Launcher (0.58): from the command line, or from a second launch passed on
    // by WM_COPYDATA. `library` is the library folder the ids belong to ("" = this one).
    void openFromOutside(const std::string& book, const std::string& chapter, const std::string& library);
    void noteRecentBook();
    HACCEL accelerators() const { return accel_; }
    // Keyboard handling for the text fields (Tab order, Enter, Escape). True if handled.
    bool preTranslate(const MSG& msg);

protected:
    void drawFrame(float W, float H) override;
    bool onKeyDown(WPARAM vk, bool ctrl, bool shift) override;
    void onTimer(UINT_PTR id) override;
    void onSystemThemeChanged() override { applyTheme(); }
    LRESULT onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) override;
    void onDestroy() override;
    bool onMouseDown(float x, float y) override;
    void onMouseMove(float x, float y, bool leftDown) override;
    bool onMouseUp(float x, float y) override;
    bool onRightClick(float x, float y) override;
    bool onWheel(float x, float y, float lines) override;
    // Interface zoom (suite 0.172): what has its own Ctrl+wheel zoom here, and the native fields' fonts following it.
    bool ownZoomAt(float x, float y) override;
public:
    void keySound(int kind);   // 0 letter, 1 space, 2 enter, 3 backspace: a text box's key sound, if this world and this PC want it (0.181)
protected:
    void onInterfaceZoomChanged() override;
    const char* navPrefix() const override { return "side:"; }

private:
    // Library
    bool openLibrary(const std::string& folder, bool interactive);
    void chooseLibraryFolder();
    void exportLibrary();
    void exportWorldZip(const Id& worldId);   // a whole world in one ZIP (0.157)
    void importWorldZip();
    void backupNow();
    std::string defaultLibraryFolder() const;
    void loadSettings();
    void saveSettings();
    std::wstring stateDir() const;

    // Commands
    void buildMenu();
    void command(int id);
    void newWorld();
    void newSeries(const Id& worldId);
    void newBook(const Id& worldId, const Id& seriesId);
    void trashFocused();
    void undoTrash();
    void emptyTrash();
    void renameFocused();
    void chooseImage(Focus::Kind kind, const Id& id, int which);  // which: 0 cover/banner, 1 logo
    void contextMenuFor(const std::string& hitId, float x, float y);
    void drawDropLine(float x, float y, float len, bool vertical);
    cjui::Color povColour(const Id& id) const;
    void quickJump();
    // The workspaces' rail and the top bar's search (UI pass, 0.64; studio_pages.cpp, studio_search.cpp).
    struct Action {
        std::string id;
        std::wstring label;
        std::function<void()> act;
    };
    float actionRow(float x, float y, float maxW, const std::vector<Action>& actions);
    void sideRowFrame(const std::string& key, const cjui::Rect& rr, bool selected, float hover, float scroll);
    float sideSection(float x, float y, float w, const std::wstring& label, std::function<void()> add, const std::string& addId);
    int tabCount() const;
    bool tabActive(int i) const;
    void openTab(int i);
    void drawRail(const cjui::Rect& r);
    struct SearchHit {
        std::wstring label, right;
        int kind = 0;            // 0 chapter or scene, 1 bible entry, 2 book, 3 command, 4 workspace, 5 world
        studio::Id id;
        int cmd = 0;
        cjui::Icon icon = cjui::Icon::None;
        std::function<void()> act;   // kind 6, a tool of the page (0.100)
    };
    std::vector<SearchHit> searchHits() const;
    // The page's tools for Ctrl+K (0.100): the workspace's tools list flattened ("World map › Make a world map…"),
    // gathered when the search is drawn or keyed, so any tool can be found by name whether bars or menus show them.
    std::vector<SearchHit> paletteTools_;
    void gatherPaletteTools();
    void runSearchHit(const SearchHit& h);
    bool searchKey(WPARAM vk);
    // The searchable picker (0.171, studio_picker.cpp): a card over the page with a search box, the matches listed under
    // it with the current one marked, and, when the list is the author's own, a last row "+ Add" for what was typed.
    // Since 0.189 it's a window of cards: each with the book's cover, the entry's portrait or a mark when the item names
    // one, else its words on a small card. With `several` the window stays open: each card is ticked or unticked (its act
    // runs each time) and Done closes it.
    struct PickItem {
        std::wstring label, detail;
        bool current = false;
        std::function<void()> act;
        Id book, entry;            // a cover or a portrait on its card (0.189)
        std::wstring mark;         // else a short mark drawn big ("Aa", a symbol); "" for none
        std::string photo;         // an author's photo (0.190): a round picture, or their initials when "-"
    };
    struct Picker {
        bool open = false;
        std::wstring title, addLabel;
        std::vector<PickItem> items;
        std::function<void(const std::wstring&)> onAdd;
        int sel = 0;
        bool several = false;      // choose several (0.189)
        std::function<void()> onDone;
        int cols = 1;              // cards per row as last drawn
        float scroll = 0;
    } picker_;
    // Several books as one PDF (0.189, studio_combined.cpp): a window to choose the books (the card picker), put them in
    // order and export them, each set in its own Typesetting design, as one file with a bookmark per book.
    struct CombinedPdf {
        bool open = false;
        std::vector<Id> books;
        bool busy = false;
        std::wstring status;
    } cp_;
    void openCombinedPdf(std::vector<Id> books);
    void drawCombinedPdf();
    void exportCombinedPdf();
    void addCombinedBooks();
    Rect pickerList_{};            // the cards' area as last drawn, for the wheel
    float pickerContent_ = 0;
    // Several at once (0.189): ticking runs each item's act; Done runs onDone.
    void openPickerSeveral(const std::wstring& title, std::vector<PickItem> items, std::function<void()> onDone);
    void drawPickCard(const PickItem& it, const Rect& r, bool selected, bool visual);
    float frameW_ = 0, frameH_ = 0;
    void openPicker(const std::wstring& title, std::vector<PickItem> items, const std::wstring& addLabel = {},
                    std::function<void(const std::wstring&)> onAdd = {});
    void closePicker();
    bool pickerKey(WPARAM vk);
    Rect pickerFieldRect() const;
    std::vector<int> pickerMatches() const;
    void drawPicker();
    void drawFrameBody(float W, float H);
    void drawSearchResults();
    void focusTopSearch();
    cjui::Rect railRect_, topSearchRect_;
    int topSel_ = 0;
    std::vector<SearchHit> lastSearchHits_;
    void showShortcuts();
    static std::vector<ShortcutGroup> shortcutGroups();
    void drawDropInto(const cjui::Rect& r);
    void moveBookTo(const Id& bookId, const Id& worldId);
    void addToSeries(const Id& bookId, const Id& seriesId);
    void moveSeriesTo(const Id& seriesId, const Id& worldId);
    void popupStatusMenu();
    // Book types and places in a series (0.73, studio_booktypes.cpp).
    std::wstring bookTypeText(const studio::Book& b) const;              // the chosen type's name, or ""
    std::wstring bookTypeValue(const studio::Book& b) const;             // for a chooser: the name, or "Not chosen (… suggested)"
    void chooseBookType(const Id& bookId);
    std::wstring seriesRoleText(const studio::Membership& m) const;
    std::wstring bookSpoken(const studio::Book& b, const Id& seriesId) const;      // "Main book", "Set between books", "Set during One"
    void chooseSeriesRole(const Id& seriesId, const Id& bookId);
    // Major arcs (0.185): the series page's headings and the arc menu.
    void newArc(const Id& seriesId);
    void arcMenu(const Id& seriesId, const Id& arcId);
    const std::vector<Id>* seriesDropOrder_ = nullptr;   // while drawing a series page's arcs: the whole series' order
    float drawBookTypeSettings(const Rect& r, float y);
    // The calendar maker and month view (0.74, studio_calendar.cpp).
    std::string calendarKey() const;                 // the bible's calendar setting ("" with no bible open)
    studio::cal::Calendar scopeCalendar() const;
    void saveScopeCalendar(const studio::cal::Calendar& c);
    void changeCalendar(const std::function<void(studio::cal::Calendar&)>& f);
    void startCalendar(const studio::cal::Calendar& c);
    void openCalendar();
    void drawCalendar(const Rect& r);
    void drawCalendarPanel(const Rect& r);
    float drawMonthGrid(const Rect& r, const studio::cal::Calendar& c, std::int64_t year, int month, bool big,
                        std::function<void(int)> pick = nullptr, const std::string& hitPrefix = "calday:");
    // A little calendar under a field being edited in place, putting the date picked where the caret is (0.75).
    float drawDatePicker(const Rect& r, Field field);
    void openDatePicker(Field field);
    // An entry's dates: births and deaths with ages, through each book with calendar dates (0.75).
    float drawEntryDates(const studio::Entry& e, float x, float y, float w);
    void loadCalendarFields();
    void commitCalendarFields(const Focus& f);
    void copyCalendarText();
    void exportCalendarText();
    void importCalendarText();
    void newBookType();
    void loadBookTypeFields();
    bool commitBookTypeFields(const Id& id);
    void popupSortMenu(float x, float y);
    void popupFilterMenu(float x, float y);
    void showAbout();
    void openSettings();

    // Writing workspace (studio_writing.cpp)
    void openWriting(const Id& bookId);
    // focusEditor: put the cursor in the text once it's loaded (not when
    // moving through the outline with the keyboard, or naming a new chapter).
    void selectNode(const Id& nodeId, bool focusEditor = true);
    void stepNode(int delta, bool chaptersOnly, bool focusEditor);  // previous / next in the outline
    void restorePlace();
    void rememberPlace();
    nlohmann::json placeNow() const;
    void ensureEditor();
    void sendLoad();
    std::string formatOf(const Id& book) const { return lib_ ? lib_->setting("format:" + book) : std::string{}; }
    bool isComic(const Id& book) const { return formatOf(book) == "comic"; }
    // Script formats other than comics (0.154 to 0.156): "screenplay", "tv", "stage" or "audio"; else "".
    std::string scriptKind(const Id& book) const { const std::string f = formatOf(book); return f == "screenplay" || f == "tv" || f == "stage" || f == "audio" ? f : std::string{}; }
    bool isScreen(const Id& book) const { return !scriptKind(book).empty(); }
    static std::wstring formatLabel(const std::string& f) {
        return f == "comic" ? L"Comic script" : f == "screenplay" ? L"Screenplay" : f == "tv" ? L"TV script" : f == "stage" ? L"Stage play"
             : f == "audio" ? L"Audio drama" : L"Novel or prose";
    }
    static const char* presetOfFormat(const std::string& f) {
        return f == "comic" ? "comic-script" : f == "screenplay" ? "screenplay" : f == "tv" ? "tv-script" : f == "stage" ? "stage-play" : f == "audio" ? "audio-drama" : "";
    }
    static std::wstring formatHelp(const std::string& format, bool isVersion);   // how to get to it from prose
    void chooseFormat(const Id& bookId);                // Novel, comic script or screenplay (the Format choice)
    void chooseBookFont(const Id& bookId);              // one typeface for the whole book (0.183)
    std::wstring bookFontLabel(const Id& bookId) const;
    void newScript(const Id& bookId);                   // a script version of a book, under its Editions (0.154)
    void resetPlanUi();                                 // the plan started again, keeping chapters with writing (0.154)
    void showInWriting(const Id& book, const Id& node, std::vector<std::string> words);
    void changeNameEverywhere(const std::string& from, const std::string& to);
    // A name from the text into the bible: asks what kind, never makes a second copy, relinks the editor.
    Id addNameToBible(const Id& bookId, const std::string& name);
    void drawNewNames(const Rect& c, float& y);   // Writing's panel: names in this chapter not in the bible yet
    std::string pendingHeaderNode_;   // "Choose header picture…" chosen in the text's right-click menu (0.92)
    struct ContextPara { int block = -1; bool quoted = false; std::string speaker; } contextPara_;   // 0.184: the paragraph right-clicked
    std::string contextWord_, pendingBibleName_;  // the word right-clicked in the text; the one to add
    std::vector<studio::review::NameIssue> liveNames_;
    std::string liveNamesKey_;
    unsigned long long liveNamesAt_ = 0;
    void editorMessage(const std::string& json);
    void addNode(studio::NodeKind kind);
    void addSceneBreak();
    void nodeContextMenu(const Id& nodeId);
    void writingCommand(int id);
    void moveNodeBy(const Id& nodeId, int delta);
    void drawBinder(const Rect& r);
    void drawNodePanel(const Rect& r, const Rect& c, float& y);
    void placeEditor();
    void drawWritingBar(const Rect& r);   // the chapter's name, status and words over the page, with its tools (0.70)
    std::vector<ToolItem> chapterTools();
    // The workspaces' toolbars (phase 3, 0.100): one row of tools under the page's tabs, built from the same list as
    // its tools menu; what doesn't fit (and rare or menu-only tools) is under More. `toolBarOn` is false when tools
    // show as menus (Settings) or this bar is hidden: the caller then draws its "… tools" menu button, whose menu
    // `withBarItem` ends with Show the toolbar. Customised by right-clicking a tool (studio::toolbar::Custom, kept per
    // workspace in settings).
    bool toolBarOn(const std::string& bar) const;
    float toolBar(const std::string& bar, const Rect& r, const std::vector<ToolItem>& items);   // the row's height
    std::vector<ToolItem> withBarItem(const std::string& bar, std::vector<ToolItem> items);
    std::vector<ToolItem> toolBarMenu(const std::string& bar, const std::string& toolId);   // its right-click menu
    void changeBar(const std::string& bar, const std::function<void(studio::toolbar::Custom&)>& f);
    std::vector<ToolItem> libraryTools();
    std::vector<ToolItem> bookTools(const Id& bookId);
    struct BarState { std::vector<studio::toolbar::Tool> tools; std::map<std::string, std::wstring> labels; };
    std::map<std::string, BarState> bars_;   // last frame's tools on each bar, for its right-click menu
    void sendView();                  // the writing view and the bible's names, to the editor
    // Style rules belong to the book's world, or to the book itself when it's in no world.
    struct StyleScope { std::string key; std::string name, label; };
    StyleScope styleScope() const;
    // Constructed languages (studio_languages.cpp).
    std::string conlangKey(const Id& world, const Id& book) const;
    const std::vector<studio::conlang::Language>& conlangs(const Id& world, const Id& book) const;
    void saveConlangs(std::vector<studio::conlang::Language> langs);   // for the Worldbuilding scope shown
    void openLanguages();
    void newLanguage();
    void addLanguageWord();
    void importLanguages();
    void exportLanguage(const std::string& id);
    // 0.158: a word's own recording (Languages page, the word's panel).
    void playWordRecording(const std::string& langId, const std::string& word);
    void recordWord(const std::string& langId, const std::string& word);
    void chooseWordRecording(const std::string& langId, const std::string& word);
    void setWordRecording(const std::string& langId, const std::string& word, const std::string& recording);
    // Read aloud (0.160): the chapter spoken by Windows' own voice; words of the book's languages come from their recordings.
    void readAloud();
    void chooseReadVoice(const std::string& key);
    std::wstring readVoiceLabel(const std::string& key) const;
    std::mutex readNoteLock_;
    std::wstring readNote_;   // said once the thread is done (drained by onTimer)
    void stopReadAloud();
    // 0.184: words of the book's languages read aloud left out (no recording, no sounds), as spelt; underlined in the text.
    std::vector<std::string> readSkipped_;
    void showReadSkipped();
    std::atomic<bool> readingAloud_{false};
    std::atomic<bool> stopReading_{false};
    void playAllWordRecordings(const std::string& langId);
    void stopAllWordRecordings();
    void nextWordWithoutRecording(const std::string& langId);
    std::atomic<bool> playingAllWords_{false};
    std::atomic<bool> stopAllWords_{false};
    std::string scrollToWord_;   // a word to bring into view when the page next draws it
    bool wordRecording_ = false;
    cjui::MicRecorder mic_;
    std::string wordRecordingLang_, wordRecordingWord_;
    void removeLanguage(const std::string& id);
    void loadLanguageFields();
    void commitLanguageFields(const Focus& f);
    void drawLanguages(const Rect& r);
    void drawLanguagePanel(const Rect& r);
    mutable std::map<std::string, std::pair<std::string, std::vector<studio::conlang::Language>>> conlangCache_;   // key -> (stored JSON, read)
    std::string sentConlangs_;   // the languages' stored text the editor's spell checker last had (NorthRay Conlang changes it, 0.114)
    void refreshConlangs();
    void openInConlang(const std::string& languageId);
    void openInDrawing(const char* what, const std::string& id);
    void styleFileExport(const std::string& json);
    void styleFileImport();
    bool focusMode() const;           // Writing in focus mode: no side panels
    void backupTick();                // every 30 minutes: a backup if anything changed
    void mirrorBackups();             // copy new backups to settings_.backupFolder
    void chooseBackupFolder();
    // A world kept as a folder of text files (0.183): the folder is chosen on the world's page, and a few seconds after
    // anything stops changing (here or in the files) the two are brought together.
    void chooseTextFolder(const Id& world);
    void stopTextFolder(const Id& world);
    void textFolderTick();
    // Page targets (0.185): the book set with its Typesetting design on a worker thread, a few seconds after changes stop.
    const studio::pagetargets::Counts* pageCounts(const Id& book);   // null until the first count of that book is in
    int chapterPages(const Id& book, const Id& node);                 // -1 while counting
    void pageCountTick();
    void startPageCount();
    struct PageCountState {
        Id book;                        // the book asked about last
        Id countsBook;                  // the book `counts` is for
        std::shared_ptr<studio::pagetargets::Counts> counts;
        std::string design;             // the design JSON counted with
        std::int64_t counted = -1, seen = -1;   // Library::changeCount at the last count, and last seen
        unsigned long long seenAt = 0, startedAt = 0;
        bool busy = false;
    } pc_;
    // The spine's estimate on Typesetting (0.185).
    float drawSpineCard(const Rect& c, float y);
    void syncTextFolder(const Id& world, bool quiet);
    struct TextFolderWatch {
        std::int64_t count = -1;
        int quiet = 0;
        bool dirty = true;
        std::string diskSig;
    };
    std::map<Id, TextFolderWatch> textFolders_;
    long long changesAtBackup_ = 0;
    std::int64_t nodeTotalWords(const Id& nodeId) const;
    std::wstring nodeLabel(const studio::ManuscriptNode& n) const;
    // Import (studio_writing.cpp)
    void startImport(const Id& intoBook);   // asks for a file
    void importPath(const std::wstring& path, const Id& intoBook);
    void importFinished(studio::import::Plan* plan);
    void doImport();
    void cancelImport();
    float pageImport(const Rect& r);
    std::wstring exeDir() const;
    void goTo(View v, const Id& id = {});
    void setFocus(const Focus& f);
    void applyTheme();

    // Drawing
    void drawTopBar(const Rect& r);
    void drawSidebar(const Rect& r);
    void drawStatusBar(const Rect& r);
    void drawPanel(const Rect& r);
    float pageAllBooks(const Rect& r);
    // Author profiles (0.190, studio_authors.cpp): the Library's Authors page, its panel, and a book's author.
    float pageAuthors(const Rect& r);
    void drawAuthorPanel(const Rect& c, float& y);
    void chooseBookAuthor(const Id& book);
    std::wstring bookAuthorLabel(const Id& book);
    void newAuthor();
    void authorsFromBooks();
    void deleteAuthor(const std::string& id);
    void drawAuthorPhoto(const std::wstring& name, const std::string& blob, const Rect& r);
    float aboutAuthorRow(const std::string& id, const Rect& c, float y, const Id& book);
    float pageWorlds(const Rect& r);   // the start page: a card for each world (0.38)
    float pageWorld(const Rect& r);
    float pageSeries(const Rect& r);
    float pageIndependent(const Rect& r);
    float pageTrash(const Rect& r);
    float pageSettings(const Rect& r);
    float pageArtwork(const Rect& r);
    // Artwork (studio_artwork.cpp)
    void drawArtworkPanel(const Rect& c, float& y);
    void drawPicturePanel(const Rect& c, float& y);
    void addArtworkFiles();
    void insertArtwork(const Id& artworkId);
    void pictureMessage(const std::string& json);
    void sendPicture();
    double bookTextWidth(const Id& bookId) const;   // inches, from the book's trim size
    std::wstring length(double inches) const;       // in the chosen units
    Rect fitImage(const Rect& box, int w, int h) const;
    void popupTrimMenu();
    // Ebook preview (studio_preview.cpp)
    void openPreview(const Id& bookId);
    void ensurePreview();
    void sendPreview();
    void sendPreviewSettings();
    void previewMessage(const std::string& json);
    void drawPreviewSidebar(const Rect& r);
    void drawPreviewPanel(const Rect& r);
    // Review (studio_review.cpp)
    void openReview(const Id& bookId, int section = -1);
    void reviewFocus();
    void showReviewSection(int section);
    bool reviewAgainst(std::wstring& label, std::string& content) const;
    void compareWith(const Id& nodeId, const std::string& against);
    std::string row_is_new_guard(const Id& nodeId, const Id& snapshotId) const;
    // Comments (studio_comments.cpp)
    void sendComments();
    void commentMessage(const std::string& text);
    void showComment(const Id& id);
    void setCommentResolved(const Id& id, bool resolved);
    void deleteComment(const Id& id);
    void drawCommentPanel(const Rect& c, float& y);
    void drawNodeComments(const Rect& c, float& y, const studio::ManuscriptNode& n);
    float drawReviewComments(const Rect& m, float y);
    void makeReviewCopy();
    void importReaderComments();
    void importEditorWord();   // (0.120) comments and tracked changes from an editor's Word file
    bool focusCommentField_ = false;
    bool showResolvedComments_ = false;
    Id pendingComment_;
    std::vector<std::string> pendingFind_;   // words to find and highlight once the chapter is in the editor
    void drawReviewSidebar(const Rect& r);
    void drawReviewPage(const Rect& r);
    void drawReviewPanel(const Rect& r);
    std::int64_t dailyGoal() const;
    std::vector<studio::goals::Item> revisionList(const Id& bookId) const;   // (0.116)
    void setRevisionList(const Id& bookId, const std::vector<studio::goals::Item>& items);
    int writingStreak() const;   // days in a row with any words written (to today, or yesterday if none yet today)
    std::wstring todayLine() const;
    std::int64_t wordsToday() const;
    // Today's words, the goal and the streak, in summary.json beside the settings, for NorthRay
    // Launcher's home page, and the book being written (title, series line, cover file) for NorthRay Capture.
    // Written only when they change.
    void writeSummary();
    std::string seriesLine(const Id& bookId) const;   // "Book Three of The Alvora Chronicles", or ""
    std::string lastSummary_;
    // Planning (studio_plan.cpp)
    void openPlanning(const Id& bookId);
    void selectCard(const Id& nodeId);   // "" = the book itself
    float planHeader(const Rect& m, const std::wstring& sub);   // Planning's header, tabs and filters (0.69)
    void drawPlanThreads(const Rect& r);
    std::vector<ToolItem> planTools();
    void drawPlanBoard(const Rect& r);
    void drawPlanPanel(const Rect& r);
    // Planning's other views (studio_plot.cpp): the timeline and story structure.
    void drawPlanTimeline(const Rect& r);
    void drawPlanStructure(const Rect& r);
    void planPanelExtras(const Rect& c, float& y);     // the timeline/structure parts of the panel
    // minutes: time of day (0.75); part: a named time of day instead (0.80)
    struct StoryTime { bool placed = false; double day = 0; std::string when; int minutes = -1; std::string part; };
    // A story day as the book's timeline writes it: its calendar date when it's in calendar dates (0.75), else Day 12.
    std::wstring storyDayText(const Id& bookId, double day) const;
    bool timelineInCalendar(const Id& bookId) const;   // the book has a calendar and its timeline uses it
    std::map<Id, StoryTime> storyTimes(const Id& bookId) const;
    void setStoryTime(const Id& bookId, const Id& nodeId, const StoryTime& t);
    std::string timelineUnit(const Id& bookId) const;
    void setTimelineUnit(const Id& bookId, const std::string& unit);
    void outlineFromStructure();
    // Plot threads, beats and your own structures in the panel, and the plan as text (0.50, studio_plot.cpp).
    void loadPlanFields();
    void commitPlanFields(const Focus& f);
    void drawThreadPanel(const Rect& c, float& y);
    void drawBeatPanel(const Rect& c, float& y);
    void drawOwnStructurePanel(const Rect& c, float& y);
    void cardThreads(const Rect& c, float& y);          // a card's threads, to tick
    void newThread(const Id& tagNode);
    void selectThread(const std::string& id);
    void selectBeat(const std::string& id);
    void importPlanText();
    void exportPlanText();
    bool nodeShown(const studio::ManuscriptNode* n) const;
    void chooseViewpoint(const Id& nodeId);              // a menu of the world's characters (0.51)
    void choosePlace(const Id& nodeId);                  // a menu of the bible's places and realms (0.52)
    void quoteFromScene(const Id& nodeId);               // a sentence of the scene as a quote for a character (0.177)
    void addToCast(const Id& nodeId);                    // who's present: a menu of characters and creatures (0.59)
    void cardCast(const Rect& c, float& y);              // the WHO'S THERE part of the planning panel
    void zoomTimeline(float factor, float atX);
    std::string planPref(const Id& book, const char* key, const std::string& fallback) const;   // in "plan:<book>"
    void setPlanPref(const Id& book, const char* key, const std::string& value);   // passes the status, viewpoint and thread filters
    bool planMouseDown(float x, float y);
    bool planMouseMove(float x, float y, bool leftDown);
    bool planMouseUp(float x, float y);
    Color statusColour(studio::NodeStatus s) const;
    std::int64_t bookTarget(const Id& bookId) const;
    void setBookTarget(const Id& bookId, std::int64_t words);
    // Worldbuilding (studio_world.cpp)
    bool worldbuildingScope(Id& worldId, Id& bookId) const;
    void openWorldbuilding(const Id& worldId, const Id& bookId);
    void openEntry(const Id& entryId);   // "" = back to the cards
    void newEntry(const std::string& kind);   // "" = ask which kind
    void addRelationship();
    void addMembers();
    float drawCreatureTree(const Rect& m, float y);
    float drawPlacesOutline(const Rect& m, float y);
    void setPlaceIn(const Id& place, const Id& parent);
    // Family trees (studio_world.cpp): a character's family on their page, the whole tree as a page.
    float drawFamilySection(const Rect& m, float y, const studio::Entry& e);
    void drawFamilyTree(const Rect& r);
    void drawFamilyPanel(const Rect& r);
    void familyChipMenu(const Id& who, const Id& other, int role);
    std::wstring kinWord(const Id& other, int role, const std::string& how);
    void addFamilyMember(const Id& who, int relation);   // 0 parent, 1 partner, 2 sibling, 3 child, 4 former partner
    // 0.184: unnamed generations and people in a tree, and cards placed by hand.
    void addFamilyNodeMenu(const Id& who);                // above or below someone, generations or a person
    void addFamilyNode(const Id& who, bool above, bool person);
    void editFamilyNode(const Id& nodeId);                // its words: a number of generations, or a name for them
    void connectToFamilyNode(const Id& nodeId, bool above);
    void removeFamilyNode(const Id& nodeId);
    void tidyFamilyTree();
    std::vector<studio::FamilyNode> familyNodesHere() const;
    void saveFamilyNodes(const std::vector<studio::FamilyNode>& nodes, const std::wstring& undoNote);
    void drawFamilyNodePanel(const Rect& r, const studio::FamilyNode& n);
    void openFamilyTree(const Id& root, bool bloodline = false);   // a person's tree, or a family from its founder
    void saveFamilyTreePicture();
    void zoomFamilyTree(float factor);                              // about the middle of the page; 0 = fit
    // Maps (studio_world.cpp): a place's or realm's map picture, with entries pinned on it.
    float drawMapSection(const Rect& m, float y, const studio::Entry& e);
    void chooseMapPicture(const Id& entryId);
    // Checks (studio_world.cpp): names spelt like a bible name, facts that disagree, entries never named.
    void drawChecks(const Rect& r);
    // Pictures for pages (0.87): the page's picture filling `r` with corners of `radius` (a circle when it's half the
    // side), else its chosen symbol (an emoji or a drawn one) or its initials, on its kind's colour.
    void drawPortrait(const studio::Entry& e, const Rect& r, float radius);
    void openCompare(const Id& a, const Id& b);   // (0.117)
    void drawCompare(const Rect& r);
    // Character icons (phase 4a, 0.101): an entry's colour (its own, else a character's or creature's as on the
    // timeline, else its kind's); ink that reads on it; its symbol as a badge on a picture; the size setting's scale.
    cjui::Color entryColour(const studio::Entry& e) const;
    cjui::Color inkOn(cjui::Color c) const;
    // The same icon for the editor's viewpoint chip and name cards (4b, 0.102): colour, ink, picture, symbol or its
    // picture, initials, as JSON the editor's icon.js draws.
    nlohmann::json iconJson(const studio::Entry& e) const;
    void drawSymbolBadge(const studio::Entry& e, const Rect& pic);
    float iconScale() const { return settings_.iconSize == 0 ? 0.8f : settings_.iconSize == 2 ? 1.3f : 1.0f; }
    void chooseEntryColour(const Id& entryId);
    // Its palette (0.149, studio_palette.cpp).
    float drawPaletteSection(const Rect& m, float y, const studio::Entry& e);
    void addPaletteColour(const Id& entryId, const std::string& hex = {}, const std::wstring& name = {});
    void paletteSwatchMenu(const Id& entryId, size_t index);
    void suggestPaletteFromPicture(const Id& entryId);
    void importPaletteFile(const Id& entryId);
    void exportPaletteFile(const Id& entryId, bool ase);
    void exportArtistSheet(const Id& entryId);
    void setPalette(const Id& entryId, const std::vector<studio::Entry::Swatch>& palette, const std::wstring& said);
    std::vector<ToolItem> paletteTools(const studio::Entry& e);
    void setEntryIconStyle(const Id& entryId, bool symbolAlone);
    // The kind's symbol on a disc of its colour, `r` square; with a tooltip naming the kind when `tipId` is given.
    void drawKindMark(const std::string& kind, const Rect& r, const std::string& tipId = {});
    // Choose a page's symbol: emoji, drawn symbols, or none (its initials).
    void chooseEntrySymbol(const Id& entryId);
    // A symbol as stored ("" , an emoji, or "icon:<name>") drawn in `r`; `fallback` when it's empty (0.88).
    void drawSymbol(const std::string& symbol, const Rect& r, cjui::Color ink, cjui::Icon fallback);
    // The emoji and drawn-symbol menu; `pick` gets the chosen symbol ("" for none). `none` names the no-symbol choice.
    void chooseSymbol(const std::string& current, const std::wstring& none, std::function<void(const std::string&)> pick, bool drawnToo = true);
    // Chapter header pictures (0.89, studio_headers.cpp).
    std::string pickPicture(const std::wstring& title);
    void headerChooser(const std::string& id, const Rect& c, float& y, const studio::headers::Header& own, bool forNode,
                       const std::optional<studio::headers::Resolved>& fallback, const std::wstring& title,
                       std::function<void(const studio::headers::Header&)> save);
    void chooseViewpointHeader(const Id& entry);
    // A chapter's or scene's own page in Planning (0.90, studio_planpage.cpp).
    bool clickOpensPage() const;
    void cardClick(const Id& nodeId);        // a card clicked: its page, or its details beside the board (the corkboard's choice)
    void cardOtherClick(const Id& nodeId);   // right-clicked: the other one
    void selectQuiet(const Id& nodeId);      // selected for a change on the card itself
    void openPlanPage(const Id& nodeId);
    void closePlanPage();
    std::vector<Id> planPageOrder() const;
    void stepPlanPage(int dir);
    void drawPlanPage(const Rect& r);
    // The chapter's opening in Writing (0.92): its header picture, date and viewpoint, for the editor.
    nlohmann::json chapterHeadJson(const studio::ManuscriptNode& n);
    void sendHead(bool always = false);
    std::string lastHead_;
    std::vector<ToolItem> headerTools(const Id& node);
    void editWhenInWriting();
    // A scene's own date at its scene break (0.108, studio_headers.cpp). The break right-clicked in the text, and the one
    // whose date is open in the details card (focus: the chapter, contextSeries "break:<sid>").
    struct BreakAt { std::string sid; int scene = 0; bool dated = false; double day = 0; int minutes = -1; std::string part; std::string pov; std::string name; };
    BreakAt contextBreak_, breakAt_;
    Id pendingSceneAsk_;                 // the book to ask, once, about printing scene dates
    static constexpr UINT_PTR kSceneAskTimer = 13;
    static constexpr UINT_PTR kBreakPovTimer = 14;
    static constexpr UINT_PTR kBreakNameTimer = 15;
    static constexpr UINT_PTR kQuoteTimer = 16;
    struct QuoteRow { std::string id, book, where, text; int state = 0; };   // state: 0 found, 1 moved, 2 gone
    std::string quoteCacheKey_;
    std::vector<QuoteRow> quoteCache_;
    ULONGLONG quoteCacheAt_ = 0;
    std::string pendingQuote_;           // words selected in the chapter to use as a quote (0.165)
    void chooseQuoteFor(const std::string& selection);
    BreakAt pendingBreakPov_, pendingBreakName_;
    // A set-up or pay-off just made (0.117), labelled once the editor's message has been handled.
    struct PendingPlant { std::string id, purpose, quote; };
    PendingPlant pendingPlant_;
    static constexpr UINT_PTR kPlantTimer = 31;
    static constexpr UINT_PTR kMapsSettleTimer = 32;   // the globe drawn sharp again once turning or zooming stops (0.173)
    void finishPlant();
    void deleteCommentSilently(const Id& id);
    studio::plants::Marks plantMarks(const Id& bookId) const;
    void setPlantMarks(const Id& bookId, const studio::plants::Marks& marks);
    // The outline's scene rows (0.108): each chapter's scenes, kept until its text, the timeline or the dates change.
    struct SceneRows { bool filled = false; std::int64_t modified = 0; std::size_t key = 0; std::vector<studio::dates::Scene> scenes; };
    std::map<Id, SceneRows> sceneCache_;
    int pendingScene_ = 0;               // a scene row clicked in another chapter: shown once its text has loaded
    bool breakFocused() const { return focus_.kind == Focus::Node && focus_.contextSeries.rfind("break:", 0) == 0; }
    static BreakAt breakFrom(const nlohmann::json& m);
    nlohmann::json sceneLineJson(const studio::ManuscriptNode& n, const std::string& attrsJson);
    static std::string sceneKey(double day, int minutes, const std::string& part);
    void openBreakWhen(const BreakAt& b);
    void drawBreakPanel(const Rect& c, float& y, const studio::ManuscriptNode& n);
    void loadBreakFields();
    void commitBreakFields();
    void askSceneDatesSoon(const Id& book);
    // Viewpoint scene breaks (0.109): a character's mark, and a scene's own viewpoint set on its break.
    void setBreakMark(const Id& entry, const std::string& mark);
    void chooseBreakViewpoint(const BreakAt& b);
    // NorthRay Glyph's shared symbols (0.109): read again whenever Glyph saves (every two seconds the stamp is checked), for
    // the typesetter, the interface's own text, the editor and the symbol choosers.
    std::string symbolsFolder_, symbolsStamp_;
    std::vector<glyph::Published> symbols_;
    void refreshSymbols();
    nlohmann::json symbolsJson() const;
    // The chosen symbol as text ("" none): `world`'s sets first, then every world's; Edit in NorthRay Glyph from here (0.113).
    std::string pickGlyphSymbol(const std::wstring& title, const std::string& world = {});
    // Glyph 0.3 (Studio 0.113): books' copies of the sets they use, kept or following Glyph; the usage list Glyph reads;
    // Glyph's requests; sets gone from Glyph said once.
    int glyphTicks_ = 0;
    std::set<std::string> glyphMissingSaid_;
    std::vector<studio::glyphlink::Set> glyphSets() const;
    void syncGlyph(const std::vector<studio::glyphlink::Request>& own = {});
    void sendSymbols();                                      // the fonts and short codes, to the editor
    void openInGlyph(const std::string& font, std::uint32_t code, bool newSymbol = false);
    void insertGlyphSymbol();
    std::string bookWorld(const Id& book) const;
    // A scene's name (0.109): asked for, then on its break (sent to the editor when its chapter is open) or kept with
    // the book for scene 1. `current`: its name now, when the caller knows it.
    void nameSceneUi(const Id& chapter, int number, const std::string& sid = {}, const std::optional<std::string>& current = std::nullopt);
    nlohmann::json breakMarksJson(const studio::ManuscriptNode& n);
    void askSceneDates();
    // The number of a scene page (an import's) among its chapter's scenes, for "Scene 2 of The Harbour".
    int sceneNumberOf(const studio::ManuscriptNode& n) const;
    // A moon's disc lit by its phase (0 new, 0.5 full): waxing lit from the right, waning from the left.
    void drawMoonDisc(float cx, float cy, float rad, double phase);
    // A small calendar page: the month's name over the day, for a date on a card (0.87).
    void drawDateChip(const Rect& r, int day, const std::wstring& month);
    // The calendar's year as a wheel (0.87): months round the ring coloured by season, holidays, full and new moons and
    // eclipses, each book's span inside, and the chapter open in Writing marked. Returns the new y.
    float drawYearWheel(const Rect& m, float y, const studio::cal::Calendar& c);
    // A progress ring (0.87): how far towards a target, gold when reached, the percentage inside when there's room.
    void drawProgressRing(float cx, float cy, float rad, float fraction);
    void checkIsFine(const std::string& key);
    void drawGlossary(const Rect& r);   // every name in the bible, A to Z, with how it's said
    void shareBible();                  // a website or a printable PDF: everything, or a reader's guide
    void pinMenu(const Id& mapEntry, const Id& pinned);
    void openMap(const Id& entryId);
    void openLastWriting();
    float drawPlaceSection(const cjui::Rect& m, float y, const studio::Entry& e);
    void drawMapView(const cjui::Rect& r);
    // World maps (0.166): the Maps page, a map built from pictures placed side by side, with views.
    struct WorldMapsUi {
        bool open = false;
        std::string map, view, piece, cacheKey;   // the map shown, its view, the picture selected
        std::string flyTo;                        // a label to fly to once the page has drawn (0.184, "On the map")
        std::vector<studio::worldmaps::Map> maps;
        double cx = 0, cy = 0;                    // the map's point at the board's centre, in map units
        unsigned long long lastMove = 0;          // tick of the last turn or zoom: the globe is drawn lighter until it stops
        float zoom = 1, scale = 1;                // 1 = the whole map fits; screen pixels a map unit
        int drag = 0;                             // 1 moving the map about, 2 a picture
        bool moved = false;
        float downX = 0, downY = 0;
        double startCX = 0, startCY = 0, startPX = 0, startPY = 0;
        cjui::Rect board;
        // The globe (0.168): the point turned to, the 2:1 picture it wears and what that was made from, and Arrange mode
        // (drag a picture over the sphere, scale it).
        double lon = 0, lat = 15;
        studio::globe::Image tex;
        std::string texKey, renderKey;
        bool arrange = false;
        cjui::Rect disc;   // where the globe was drawn (its square), for the mouse
        // Selecting and working (0.169): like any editor. `sel` holds the pictures and layers picked (`piece` is the one
        // picked last), `label` the label picked; `tool` is 0 select, 1 hand (move about), 2 label (click to put one).
        std::vector<std::string> sel;
        std::string label;
        int tool = 0, handle = 0, cursor = 0;     // handle 1..8 = NW N NE E SE S SW W while resizing; cursor 0 arrow 1 move 2 nwse 3 nesw 4 ns 5 ew 6 hand 7 cross
        struct Start { std::string id; double x, y, w, h; };
        std::vector<Start> starts;                // the selection (and layers on it) as a drag began
        double gx = 0, gy = 0, gw = 0, gh = 0;    // the selection's box as a drag began, in map units
        cjui::Rect marquee;                       // the drag-box, in screen pixels (empty when none)
        bool marqueeAdd = false;
        float labelDX = 0, labelDY = 0;           // where a label's text was grabbed
        struct LabelHit { std::string id; cjui::Rect text; float sx, sy; };
        std::vector<LabelHit> labelHits;          // where labels were drawn, for the mouse
        double fit = 1;                           // scale at zoom 1 (screen pixels a map unit)
        bool layersOpen = true;                   // the "On this map" panel
        // The camera (0.173), after a globe viewer's: `full` hides the app's own chrome; `spin` turns the globe slowly. A
        // flight (`fly`) eases in and out between two views; otherwise the zoom and the centre follow their targets
        // (`tZoom`, `tLon`/`tLat`) smoothly, and a drag let go while moving coasts (`coast`) and slows.
        bool full = false, spin = false;
        bool rA = false, rB = false;              // the Measure tool's two points: a globe's longitude and latitude, a plane's map units (0.178)
        double rax = 0, ray = 0, rbx = 0, rby = 0;
        double roll = 0, tRoll = 0;               // the globe turned on the screen, kept only while looking (0.178)
        bool fly = false, flyPlane = false, follow = false, coast = false;
        double flyT0 = 0, flyDur = 1, fa0 = 0, fb0 = 0, fa1 = 0, fb1 = 0, flyHop = 0;
        float fz0 = 1, fz1 = 1, tZoom = 1, zoomSeen = 1;
        double tLon = 0, tLat = 0, vLon = 0, vLat = 0, camT = 0, dragT = 0, clickT = 0;
        float clickX = 0, clickY = 0;
    } wm_;
    void wmFly(double lon, double lat, float zoom);          // a globe: ease to a view
    void wmFlyPlane(double cx, double cy, float zoom);       // a flat map: ease to a view
    void wmStop();                                           // stop any flight, coasting or drift
    void wmStepCamera(bool sphere);                          // one frame of the camera
    void wmZoomBy(float factor, bool sphere);                // eased zoom
    void wmHome();                                           // the whole map, north up
    bool wmKey(WPARAM vk, bool ctrl, bool shift);
    cjui::Rect wmDrawLabel(float sx, float sy, float dx, float dy, const std::wstring& text, bool selected, bool linked);
    LPCWSTR wmCursorName();
    bool wmSelected(const std::string& id) const { return std::find(wm_.sel.begin(), wm_.sel.end(), id) != wm_.sel.end(); }
    void wmSelectOnly(const std::string& id);
    void wmRemoveSelection();
    void wmAddLabel(double x, double y);
    void wmEditLabel(const std::string& id);
    void wmFlyToLabel(const std::string& id);
    void openWorldMaps();
    void showOnWorldMap(const Id& entry);   // 0.184: a place's labels on the world's maps
    void drawWorldMaps(const cjui::Rect& r);
    void wmReload();
    void wmSave();
    studio::worldmaps::Map* wmCurrent();
    void wmAddPicture(bool asLayer = false);
    void wmPlaceMap();
    std::vector<studio::worldmaps::DrawItem> wmItems;   // what was drawn last, for the mouse
    bool wmMouseDown(float x, float y);
    bool wmMouseMove(float x, float y, bool leftDown);
    bool wmMouseUp(float x, float y);
    bool wmWheel(float x, float y, float lines);
    bool mapMouseDown(float x, float y);
    bool mapMouseMove(float x, float y, bool leftDown);
    bool mapMouseUp(float x, float y);
    bool mapWheel(float x, float y, float lines);
    void pinOnMenu(const Id& mapEntry);
    float drawKindSuggestions(const Rect& m, float y);
    void addGalleryPictures();
    void galleryMenu(size_t index);
    void makeMainPicture(size_t index);                    // 0.60: dropped on the main picture
    void addPictureToBoard(size_t index, const Id& board); // 0.60: dropped on one of its boards
    void newEntryBoard();
    void moveBoardToEntry(const std::string& boardId);
    Id noteBookFor(const studio::Entry& e) const;
    void setKindOf(const Id& entry, const Id& parent);   // parent "" = a species of its own
    void addKindUnder(const Id& parent);
    void entryKindMenu(const Id& entry);
    void tidyBibles();
    void drawWorldStrip(const Rect& r);   // a bible tool's way back, and the tools menu (0.68)
    std::vector<ToolItem> bibleTools();
    std::vector<ToolItem> entryTools(const studio::Entry& e);
    void entryKindChoice(int pick = -2);
    void entryKindOfChoice(int pick = -2);
    void entryFacetChoice(const std::string& key, int pick = -2);
    // The side panel (0.130): a list of tools drawn into the page as chips and icon tiles instead of a menu.
    float drawInspector(const Rect& r, const std::string& id, const std::wstring& title, const std::vector<ToolItem>& items, float& scroll,
                        float& content);
    std::string inspectorOpen_;   // the chip or group whose options are open in the panel
    // 0.131: every page's "… tools ▾" menu goes into the side panel. A page registers its tools as it draws
    // (menuButton with a label ending in "tools" does this instead of drawing a button); the frame draws the panel
    // after the page, with the page's own card (a design, an edition, details) as a second tab when it has one.
    std::function<std::vector<ToolItem>()> pageTools_;
    std::wstring pageToolsLabel_;
    // Every tools menu a page registered as it drew (a calendar's and the bible's, say), in order: each a group.
    std::vector<std::pair<std::wstring, std::function<std::vector<ToolItem>()>>> pageToolGroups_;
    std::map<std::string, int> cardTab_;   // per workspace: 0 its own card, 1 the tools
    float toolsScroll_ = 0, toolsContent_ = 0;
    bool toolsShown_ = false;
    bool planDetailsWas_ = false;
    bool toolsInPanel() const { return !settings_.toolsAsMenus; }
    void toolsCard(const Rect& r, const std::string& key, const std::wstring& ownLabel, const std::function<void(const Rect&)>& drawOwn,
                   const std::vector<ToolItem>& extra = {});
    // A choice made from a function that would ask with a menu: run once to learn its options (nothing changes), and
    // again with the index picked. `choose` is what such a function calls in place of popupAt.
    struct ChoiceCapture { std::vector<std::wstring> options; int current = -1; bool asked = false; };
    ChoiceCapture* capture_ = nullptr;
    int choose(const std::vector<std::wstring>& items, int checked, int pick);
    ToolItem choiceFrom(std::wstring label, std::wstring value, std::function<void(int)> run);
    ToolItem asOfChoice();                              // 0.136: "Show as of" a book, for the bible
    std::string summaryShown(const studio::Entry& e);           // its summary as of the book the bible shows
    std::wstring entrySpoken(const studio::Entry& e);           // for screen readers: "Name, Character, Human. Summary…" (0.187)
    std::vector<ToolItem> addSectionTools();
    void entrySpoilerChoice(const std::string& key);
    void entryNoteBookChoice();
    void trashOpenEntry();
    void startEntryEdit(const std::string& key, int field);
    void drawWorldPage(const Rect& r);
    void drawWorldPanel(const Rect& r);
    // Text with the bible's names as links to their pages (wiki-style). Returns its height.
    float drawLinkedText(const std::string& text, const Rect& r, Font f, Color c, const Id& self, const std::string& hitPrefix);
    void openEntryChoice(const std::vector<Id>& ids);   // one entry, or a menu when several share a name
    // Image boards (studio_boards.cpp): pictures arranged freely, kept with the world or independent book.
    void drawBoard(const Rect& r);
    void drawBoardPanel(const Rect& r);
    void newBoard();
    void addBoardPictures();
    nlohmann::json boardsData() const;
    void saveBoards(const nlohmann::json& j);
    bool boardMouseDown(float x, float y);
    bool boardMouseMove(float x, float y, bool leftDown);
    bool boardMouseUp(float x, float y);
    // Publishing (studio_publish.cpp)
    void openPublishing(const Id& bookId);
    const studio::Edition* currentEdition() const;
    void chooseEdition(const Id& editionId);
    void editionChanged();
    void startEditionTypeset();
    void editionTypesetFinished(int generation, studio::typeset::Book* book);
    void addEditionMenu();
    void removeCurrentEdition();
    void refreshChecks();
    void exportEditionPdf(bool printReady);
    void exportEpub();
    std::wstring askSavePath(const wchar_t* kind, const wchar_t* pattern, const wchar_t* ext, const std::wstring& name, const wchar_t* title);
    void drawPublishSidebar(const Rect& r);
    void drawPublishPage(const Rect& r);
    void drawPublishPanel(const Rect& r);
    // Submission (0.119, studio_submission.cpp): manuscript format for agents, the writer's contact details, the
    // query letter and the synopsis.
    void openSubmission(const Id& bookId);
    void drawSubmissionPage(const Rect& r);
    void drawSubmissionPanel(const Rect& c, float& y);
    studio::submission::Contact contactDetails() const;
    bool editContactDetails(bool firstTime);
    studio::submission::Format manuscriptFormat(const Id& bookId) const;
    void setManuscriptFormat(const Id& bookId, const studio::submission::Format& f);
    void saveManuscript(const Id& bookId, bool pdf);
    void saveSubmissionDocument(const Id& docId, bool pdf);
    void openSubmissionDocument(const Id& bookId, const std::string& which);
    void copySubmissionText(const Id& docId);
    // 0.122: files in and out.
    std::wstring askOpenPath(const wchar_t* kind, const wchar_t* pattern, const wchar_t* title);
    void importSubmissionDocument(const Id& bookId, const std::string& which);
    void saveSubmissionMarkdown(const Id& docId);
    void exportCommentsText();
    void importCommentsText();
    void openNames();          // (0.125) name ideas, in the bible's tools
    void drawNames(const Rect& r);
    void ideaMenu(const studio::namegen::Idea& idea);
    void exportDesignText();   // (0.123) Typeset tools
    void importDesignText();
    // The ebook cover designer and the ebook's look (studio_cover.cpp).
    studio::ebook::Style ebookStyleFor(const Id& book, const Id& edition, std::string* fontId);
    void setEbookLook(const std::string& key, bool value);
    void openCoverDesigner();
    void closeCoverDesigner();
    void renderCoverPreview();
    void chooseCoverPicture();
    void useDesignedCover();
    void exportPrintCover();
    void saveCoverDesign();
    bool coverWrap(studio::cover::Wrap& out) const;   // a print edition's measurements (false until its pages are set)
    void drawCoverDesigner(const Rect& r);
    void drawCoverPanel(const Rect& r);
    // Typesetting (studio_typeset.cpp)
    void openTypesetting(const Id& bookId);
    void prepareTypeset(const Id& bookId);   // the book's design loaded and its pages set (any workspace)
    void startTypeset();
    void typesetFinished(int generation, studio::typeset::Book* book);
    void designChanged();
    // Viewpoint icons in print (phase 4c, 0.103): whether any chapter's viewpoint has a symbol (for Typesetting's one-time
    // suggestion), and the offer to take a typed copy of the symbol off chapter titles (4.9).
    bool bookHasViewpointSymbols(const Id& bookId) const;
    void offerTypedSymbols(const Id& bookId);
    void drawTypesetSidebar(const Rect& r);
    void drawTypesetPages(const Rect& r);
    void drawTypesetPanel(const Rect& r);
    void exportPdf();
    // The manuscript as a Word document laid out as the typeset book (0.104): the design in Typesetting (or the book's
    // saved one), its viewpoint icons included.
    void exportDocx(const Id& bookId);
    // Typed date lines at the start of chapters into chapter dates (5c, 0.107): a preview of what each becomes and what's
    // left alone, then the change, with Undo. `only`: those chapters (else the whole book).
    void convertTypedDatesUi(const Id& bookId, const std::vector<Id>& only = {});
    int typedDatesCount(const Id& bookId);   // how many chapters open with one (cached until the library changes)
    std::map<std::string, std::pair<std::uint64_t, int>> typedCache_;
    void showSpread(int spread);
    void showPage(int index);       // the spread or page with that page on it
    void turnPages(int delta);      // next / previous spread (or page)
    int spreadOfPage(int pageIndex) const;
    int spreadCount() const;
    studio::typeset::Resources typesetResources(const Id& book = {}) const;
    // The font folders a book sees ("app fonts|its world's own", 0.40), and a world's (or an independent book's) own.
    std::string fontFoldersFor(const Id& book) const;
    std::string worldFontFolders(const Id& world, const Id& book) const;
    std::string ownFontsFolder(const Id& world, const Id& book) const;
    float pageBook(const Rect& r);
    float libraryTabs(const Rect& page);
    float workspaceHeader(const Rect& m, const std::wstring& kicker, const std::wstring& title, const std::string& tabsId,
                          const std::vector<PageTab>& tabs, const std::wstring& toolsLabel, std::function<std::vector<ToolItem>()> tools,
                          const std::wstring& sub);
    float reviewHeader(const Rect& m, const std::wstring& sub);
    void drawTypesetHead(const Rect& r);
    void drawPreviewHead(const Rect& r);
    void viewerHead(const Rect& r, const std::wstring& kicker, const std::wstring& title, const std::wstring& note);
    void viewerHeadNote(float rightLimit);   // its note, once the head's buttons are placed (0.129)
    std::wstring headNote_, headTitle_;
    Rect headNoteAt_{}, headTitleAt_{};
    float toggleButton(const std::string& id, float right, float y, const std::wstring& label, bool on, std::function<void()> flip,
                       const std::wstring& tip = {});   // its width; drawn leftwards from `right`
    int bookTab_ = 0;   // the book page's tab (0.69)
    float pageEmpty(const Rect& r);
    Id fallbackBook() const;
    bool chooserBox(const std::string& id, const cjui::Rect& b, const std::wstring& value, std::function<void()> act);
    float viewSwitch(const std::string& id, float left, float x, float y, float right);
    void quietEdit(const std::string& id, const Rect& section, float x, float y, const std::wstring& label, std::function<void()> act);
    float emptyState(const Rect& area, cjui::Icon icon, const std::wstring& line, const std::wstring& label, std::function<void()> act);
    // A page's help as its first sentence and a "?" (0.135): resting the pointer on the "?" shows the rest, and
    // clicking it (or Enter) opens the whole text in place, for touch and the keyboard. Returns the height drawn.
    float helpText(const std::string& id, const std::wstring& full, const Rect& r, cjui::Font f = cjui::Font::Small);
    std::set<std::string> helpOpen_;
    // Words as a flow of small chips (0.135: pictures instead of lists), wrapping at `w`. Returns the height.
    float chipFlow(const std::vector<std::wstring>& items, float x, float y, float w);
    float bookShelf(const Rect& r, const std::vector<const studio::Book*>& books, const std::string& listKey,
                    const studio::Id& seriesId, bool chronological, bool reorderable);
    std::string typeFilter_;   // the type the shelf is narrowed to (0.170), or empty
    float bookCollection(const Rect& r, const std::vector<const studio::Book*>& books, const std::string& listKey,
                         const Id& seriesId, bool chronological, bool reorderable);
    void bookCard(const Rect& r, const studio::Book& b, const Id& seriesId, const std::string& hitId, float baseW = 0, float coverX = 0);
    void bookRow(const Rect& r, const studio::Book& b, const Id& seriesId, const std::string& hitId, bool header);
    void drawCover(const Rect& r, const studio::Book& b);
    void drawCoverArt(const Rect& r, const studio::Book& b);
    Color accentFor(const studio::Book& b) const;
    Color accentOfWorld(const Id& worldId) const;
    float pageHeader(const Rect& r, const std::wstring& kicker, const std::wstring& title, const std::wstring& sub);
    // The second redesign (0.68): cards on warm paper, a page's tabs along its top, a tools menu per workspace, and
    // editing where the text is shown.
    void card(const Rect& r, float radius = 12, float lift = 1.0f);
    // A menu with its top-left (or with `right`, its top-right) corner at (x, y) in the window.
    void showTools(const std::vector<ToolItem>& items, float x, float y, bool right = false);
    // A button with a drawn chevron that opens a menu under it; its width.
    float menuButton(const std::string& id, float x, float y, const std::wstring& label, std::function<std::vector<ToolItem>()> items,
                     bool primary = false);
    // Editing in place: a click on the text puts a box there; Enter or a click elsewhere keeps it, Esc puts it back.
    void startInline(const std::string& key, int field, std::function<void()> revert, bool big = false);
    bool editingInline(const std::string& key) const { return ie_.field >= 0 && ie_.key == key; }
    void inlineBox(const Rect& r);   // the box for the edit going on, with its field in it
    float inlineHeight(float minH) const;   // how tall a box the text being edited needs
    void editableArea(const std::string& id, const Rect& r, const std::wstring& tip, std::function<void()> start);
    void settleInline();   // after a frame: focus the new box; end the edit when the focus has gone
    void endInline(bool keep);
    float toolbar(const Rect& r, bool withSearch);
    bool smallButton(const std::string& id, float x, float y, const std::wstring& label, std::function<void()> act, float* w = nullptr);
    std::vector<const studio::Book*> filteredBooks(std::vector<const studio::Book*> in) const;
    std::wstring seriesLine(const studio::Book& b) const;
    Color bookStatusColour(studio::BookStatus s) const;
    float statusTag(float x, float y, studio::BookStatus s, float maxW);   // returns its width
    std::wstring wordsText(std::int64_t n) const;                           // "12,340 words"
    float booksTotals(float x, float y, const std::vector<const studio::Book*>& books, float maxW);

    // Native text fields in the properties panel
    void createFields();
    void layoutFont();
    void placeField(Field f, const Rect& r, bool raw = false);
    void hideUnplacedFields();
    void loadFields();
    void commitFields();
public:
    // Pasting (0.37, studio_paste.cpp).
    bool pastedIntoField(HWND field, const std::wstring& text);   // true: taken as a whole bible page
    bool isListField(HWND field) const;
private:
    void watchFieldPastes();
    // Share the bible (studio_share.cpp).
    void loadShare();
    void saveShare();
    void drawShare(const Rect& r);
    void drawSharePreview(const Rect& r);
    void drawSharePanel(const Rect& r);
    void loadShareFields();
    void commitShareFields();
    void makeSharedBible();

    // Keeping a world in a GitHub repository (0.61, studio_sync.cpp). The network part runs on syncThread_, one sync
    // at a time from syncQueue_; whatever touches the library is handed back to the window's thread
    // (WM_APP_SYNC_CALL). The token lives in Windows Credential Manager, never in the library or settings.
    struct SyncJob {
        enum Kind { Check, Sync } kind = Sync;
        Id world;                  // empty: opening a world from the repository
        std::string repo;          // "owner/name"
        std::string folder;        // the library it's for
        bool quiet = false;        // automatic: no message unless something needs saying
    };
    struct SyncResult {
        SyncJob job;
        bool ok = false;
        std::string error;
        studio::sync::Report report;
        studio::sync::State state;
        studio::sync::RepoInfo info;
    };
    friend class SyncLocal;
    void openSyncPage();
    void drawSync(const Rect& r);
    void drawSyncPanel(const Rect& r);
    float pageFromGitHub(const Rect& r);
    float pageField(const Rect& r, float y, const std::wstring& label, Field f);
    void startSyncSetup(const Id& world);
    void queueSync(const SyncJob& job);
    void runNextSync();
    void syncFinished(SyncResult* res);
    void syncTick();
    void syncAllSoon();
    void stopSyncing(const Id& world);
    void replaceSyncToken(const Id& world);
    void finishClosing();
    std::thread syncThread_;
    std::atomic<bool> syncBusy_{false}, syncCancel_{false};
    std::atomic<size_t> syncSent_{0}, syncToSend_{0};   // files sent so far in this sync, for the Sync page
    std::deque<SyncJob> syncQueue_;
    Id syncRunning_;                                   // the world being synced ("-" while opening one)
    std::map<Id, std::wstring> syncNote_;              // the last sync's outcome, per world
    std::map<Id, std::vector<std::string>> syncConflicts_, syncSkipped_;
    std::map<Id, bool> syncFailed_;
    std::map<Id, long long> syncChangesAt_;            // changesMade() after the last sync
    std::map<Id, ULONGLONG> syncTriedAt_;              // GetTickCount64() of the last try
    std::wstring openNote_;                            // the Open from GitHub page's message
    bool closing_ = false;
    // The world's own kinds of relationship (studio_relations.cpp).
    void openRelations(const std::string& select);
    // How a kind of relationship reads on the other page (0.150): the guess filled in, Reads the same both ways, or Not sure
    // yet (shown with an arrow). False on Cancel.
    bool askRelationWords(studio::CustomRelation& r, const std::wstring& context);
    // Labels pasted or imported that the world doesn't know yet: each asked about, then kept (0.150).
    bool askNewRelations(std::vector<studio::CustomRelation>& fresh);
    void newRelation();
    void drawRelations(const Rect& r);
    void drawRelationsPanel(const Rect& r);
    void loadRelationFields();
    void commitRelationFields(const Focus& f);
    // A world's own typefaces (studio_fonts.cpp, 0.40).
    void openFonts(const std::string& select);
    void importFonts();
    void drawFonts(const Rect& r);
    void drawFontsPanel(const Rect& r);
    void loadFontFields();
    void commitFontFields(const Focus& f);
    float drawFontSample(const std::string& folders, const std::string& id, const std::string& style, const std::string& text, float x,
                         float y, float px, float maxW);
    std::map<std::string, studio::fonts::Sample> fontSamples_;
    // A font file's URL in the app's web pages: the library's fonts host or the app's (0.41); "" if neither.
    std::string fontUrl(const std::string& path) const;
    // The world's typefaces for the editor: [{id, name, faces: {regular, italic, bold, boldItalic}}].
    nlohmann::json editorFonts(const Id& book) const;   // preview lines, by family, style, colour, size and text
    bool pasteFromClipboard(bool replaceAll = false);   // Ctrl+V on a bible page or the cards; replaceAll: the page's text all replaced (0.46)
    void pasteEntryPage(const Id& entryId, const std::string& text, bool created, bool replaceAll = false);
    bool undoEntryPaste();
    void copyBlankPage();     // a template for the open entry's kind, on the clipboard
    void resetBible();        // every entry to the Trash, or everything (studio_paste.cpp)
    bool undoBibleReset();
    void importManyPages(bool fromClipboard);
    void exportBibleMarkdown();   // 0.95: the bible as Markdown that Import many pages reads back exactly
    void exportBiblePptx();       // 0.137: the bible as a PowerPoint deck (as of the book Show as of shows)
    void copyBlankPageFor(const std::string& kind);
    void copyBlankPageText(const std::string& kind, const std::vector<std::string>& sections);   // many bible pages from a file or the clipboard (0.39)
    void importPagesText(const std::string& text, const std::wstring& from, const std::string& baseFolder = {});
    bool undoPagesImport();
    void setFieldText(Field f, const std::string& utf8);
    std::string fieldText(Field f) const;
    float panelField(const Rect& r, float y, const std::wstring& label, Field f, float h = 30);
    // Details panel building blocks, shared by worlds, series, books, chapters and scenes.
    void panelHeading(const Rect& c, float& y, const std::wstring& kicker, bool first);
    void panelChips(const std::string& id, const Rect& c, float& y, const std::wstring& label, const std::vector<std::wstring>& options,
                    int cur, std::function<void(int)> onSelect);
    void panelChoice(const std::string& id, const Rect& c, float& y, const std::wstring& label, const std::wstring& value,
                     std::function<void()> act);
    float panelImage(const Rect& r, float y, const std::wstring& label, const std::string& blob, std::function<void()> choose,
                     std::function<void()> clear, bool wide);

    // Drag and drop
    struct Drop {
        enum Kind { ToWorld, ToIndependent, ToSeries, ReorderSeriesBooks, ReorderStandalone, ReorderSeriesList, ReorderWorlds, NodeRow, KindOf,
                    MainPicture, PictureToBoard, ToArc } kind;
        Rect rect;
        Id id;              // world, series, or the item at this position
        Id listOwner;       // series id / world id the list belongs to
        bool horizontal = false;
        bool chrono = false;
        std::vector<Id> list;  // the list being reordered, in current order
        bool into = false;     // NodeRow: always inside the target (a part's column, 0.51)
    };
    void addDrop(const Drop& d) { drops_.push_back(d); }
    const Drop* dropAt(float x, float y) const;
    void applyDrop(const Drop& d, float x, float y);

    std::unique_ptr<studio::Library> lib_;
    Settings settings_;
    std::wstring libraryNote_;

    View view_ = View::AllBooks;
    Id viewId_;
    Focus focus_, loadedFocus_;
    bool chrono_ = false;          // series page: chronological order
    std::string search_;
    std::string find_;          // Worldbuilding's "Find in the bible" (0.43)
    int statusFilter_ = -1;        // -1 all, else BookStatus
    std::string tagFilter_;
    float sideScroll_ = 0, sideContent_ = 0;
    float panelScroll_ = 0, panelContent_ = 0;
    Rect sideRect_, panelRect_, pageRect_;
    std::vector<Id> recentlyTrashed_;

    HWND fields_[FieldCount] = {};
    bool placed_[FieldCount] = {};
    RECT fieldRects_[FieldCount] = {};
    bool suppressChange_ = false;
    bool dirty_ = false;
    HFONT fieldFont_ = nullptr;
    HFONT barFont_ = nullptr;     // the top bar's search box: the window's size, not the zoomed area's (0.98)
    HFONT titleFont_ = nullptr;   // a name being edited in place, in the page title's size (0.68)
    struct InlineEdit { int field = -1; std::string key; bool placed = false, focused = false, big = false, hold = false; std::function<void()> revert; };   // hold: keep it while a date is picked (0.75)
    InlineEdit ie_;
    std::map<std::string, float> areaH_;   // how tall each editable piece of text was last drawn
    Color gold_{};   // the kicker labels' warm gold (0.68)
    bool panelAsCard_ = false;   // a details column drawn as a card on the page (0.68)
    // Responsive layout (0.99): too narrow for Writing's outline beside the page, it folds into a button and opens as a
    // drawer (not saved); too narrow for a details card beside the page, the card goes under it.
    bool outlineNarrow_ = false, outlineDrawer_ = false, cardsStacked_ = false;
    std::string lastPageKey_;   // where the last frame was (0.144): a change fades the new page in
    // The bible's books by series (0.147), for book versions: worked out again when the library changes.
    const studio::asof::Shelf& worldShelf();
    studio::asof::Shelf shelf_;
    std::string shelfKey_;
    // "The Harbour Trilogy 2: The Second Siege", or the title alone for a book in no series.
    std::wstring bookPlaceLabel(const Id& book);
    void toggleOutline();
    HBRUSH fieldBrush_ = nullptr;
    HACCEL accel_ = nullptr;

    struct DragState {
        bool armed = false, active = false;
        enum Kind { Book, Series, World, Node, Entry, Picture } kind = Book;   // Picture: an entry's picture (id = its index)
        Id id;
        float sx = 0, sy = 0;
        std::wstring label;
    } drag_;
    std::vector<Drop> drops_, lastDrops_;
    std::string lastClickId_;
    DWORD lastClickTime_ = 0;

    // Writing
    Workspace ws_ = Workspace::Library;
    Id writingBook_;               // the book open in the Writing workspace
    int focusFieldSoon_ = -1;      // a field to put the cursor in once the panel has placed it
    Id currentNode_;               // the chapter/scene in the editor
    WebPane editor_;
    bool editorStarted_ = false;
    std::wstring editorNote_;      // why the editor isn't available, if it isn't
    bool loadPending_ = false;     // send the current node once the page is ready
    std::int64_t liveWords_ = -1, selectionWords_ = 0;
    // A writing sprint in the editor, passed on to NorthRay Capture (0.53): running now, and the last one to end.
    std::map<Id, std::vector<Id>> castCache_;   // who appears where, for the summary when Planning hasn't worked it out
    struct { bool running = false; std::int64_t end = 0, words = 0; int minutes = 0;
             std::int64_t lastAt = 0, lastWords = 0; int lastMinutes = 0; bool lastFinished = false; } sprint_;
    float binderScroll_ = 0, binderContent_ = 0;
    bool showNodeTrash_ = false;
    bool closePending_ = false;    // closing: waiting for the editor's last save
    bool editorDirty_ = false;     // typing not yet saved
    bool saveFailed_ = false;      // the last save didn't work
    bool loadFocus_ = true;        // focus the editor after the next load
    // Import
    std::unique_ptr<studio::import::Plan> importPlan_;
    Id importTarget_;              // book to add to; empty = a new book
    bool importUseDetails_ = true;
    bool importBusy_ = false;
    std::wstring importFile_;
    Workspace beforeImport_ = Workspace::Library;
    // Ebook preview
    WebPane preview_;
    bool previewStarted_ = false;
    std::wstring previewNote_;
    struct PreviewState {
        Id book;
        int chapter = 0, page = 0, pages = 1;
        std::vector<std::pair<std::string, bool>> chapters;   // title, is a part
        std::int64_t words = 0;
        bool sent = false;
        float sideScroll = 0, sideContent = 0;
    } pv_;
    // Typesetting
    struct TypesetState {
        Id book;
        studio::typeset::Design design;
        std::string presetId = "classic";
        int headerTab = 0;              // the design card's chapter headers: 0 chapters, 1 parts (0.89)
        std::shared_ptr<studio::typeset::Book> result;
        int generation = 0;        // bumped for every new setting
        bool busy = false, again = false;
        int spread = 0;            // 0: the first page alone on the right; n: pages 2n-1 and 2n
        int page = 0;              // the page shown in single-page view (kept in step with spread)
        bool single = false;       // one page at a time instead of spreads
        int zoom = 0;              // 0 fit, 1 actual size, 2 twice actual size
        bool guides = false;       // margins and the baseline grid
        float panX = 0, panY = 0;  // scrolled, when zoomed in past the window
        std::vector<std::wstring> drawnKeys;   // page bitmaps in the current spread
        float sideScroll = 0, sideContent = 0, panelScroll = 0, panelContent = 0;
    } ts_;
    // Review
    struct ReviewRow {
        Id node;
        std::wstring title;
        studio::review::DiffStats st;
        bool isNew = false, gone = false;
    };
    struct DiffWord { float x, y, w; std::wstring text; int kind; };
    struct ReviewState {
        Id book;
        int section = 0;           // 0 changes, 1 snapshots, 2 names, 3 goals, 4 comments, 5 quotes, 6 revision (0.116), 7 set-ups (0.117), 8 find and replace, 9 charts (0.118)
        Id node;                   // the chapter compared
        std::string against;       // "v:<version id>" or "s:<snapshot id>"
        std::vector<studio::review::DiffPart> diff;
        studio::review::DiffStats diffStats;
        std::string diffKey;
        std::vector<DiffWord> words;
        float diffLayoutW = -1, diffHeight = 0;
        Id snapshot;               // the snapshot selected
        std::vector<ReviewRow> bookCompare;
        Id bookCompareFor;
        std::vector<studio::review::NameIssue> names;
        bool namesDone = false;
        std::vector<studio::review::QuoteIssue> quotes;   // section 5 (0.110): straight quotes left in the text
        bool quotesDone = false;
        bool allComments = false;  // comments: resolved ones too
        bool dateError = false;    // goals (0.116): the deadline typed couldn't be read as a date
        Id revItem;                // revision (0.116): the checklist item selected in the details card
        // Find and replace (0.118, section 8): what, how, where; the matches found (worked out again when any of those or the
        // library change); chapters left out; and the last replace, for one Undo.
        std::string frFind, frWith;
        bool frCase = false, frWhole = true, frSeries = false;
        std::vector<studio::findreplace::Hit> frHits;
        std::string frKey;
        std::set<Id> frOff;
        std::map<Id, std::string> frUndo;
        std::wstring frUndoWhat;
        // Charts (0.118, section 9), worked out again when the library changes.
        struct PovRow { std::wstring name; int parts = 0; std::int64_t words = 0; Color colour; };
        std::vector<PovRow> chPov;
        std::vector<int> chHist;
        double chAvg = 0;
        int chSentences = 0, chLongest = 0;
        std::vector<std::pair<std::wstring, int>> chNames;
        std::string chKey;
        // 10 editor's changes (0.120): the tracked changes waiting, cached by the setting's text.
        std::string wrKey;
        std::vector<studio::wordreturn::Change> wrList;
        // 11 inner text (0.139): Convert marked text (what the draft used, what it becomes, the matches found and the ones
        // left out, one Undo), the thought tags and the notes to self.
        int itMarking = 0;                 // a studio::innertext::Marking, or 10 for notes to self
        std::string itOpen, itClose;       // Custom
        std::string itStyle = "thought";
        int itMarkers = 0;                 // Remove, Keep, Swap
        bool itTags = false;               // take out the thought tag after each
        struct ItHit { Id node; studio::innertext::Match m; };
        std::vector<ItHit> itHits, itTagHits;
        std::vector<std::pair<Id, std::string>> itNotes;
        std::string itKey;
        std::set<int> itOff, itOn;         // left out (sure ones) and put in (unsure ones), by index
        std::set<int> itTagOff;
        std::map<Id, std::string> itUndo;
        std::wstring itUndoWhat;
        float scroll = 0, content = 0, sideScroll = 0, sideContent = 0;
    } rv_;
    // Planning
    struct PlanState {
        Id book;
        Id node;                   // the selected card ("" = the book)
        int status = -1;           // filter: a NodeStatus, or -1 for everything
        std::string pov;           // filter (0.49.3): a viewpoint character's id, "-" for none, "" for anyone
        std::string thread;        // filter (0.50): a plot thread's id, or "" for any
        int cardEdit = -1;         // 0.51: the field (FName, FSynopsis) being edited on the selected card, or -1
        bool cardEditFocused = false;
        float boardX = 0, boardW = 0;   // the corkboard's columns: scrolled along, and how wide they are
        std::map<Id, std::vector<Id>> appearances;   // node -> entries found in its text
        float scroll = 0, content = 0, sideScroll = 0, sideContent = 0, panelScroll = 0, panelContent = 0;
        int view = 0;              // 0 corkboard, 1 timeline, 2 structure, 3 threads (0.69)
        Rect selCard{};            // where the selected card was drawn on the corkboard (0.69: its pop-over goes beside it)
        bool targetOpen = false;   // the book's target, in the details card (0.69)
        // Timeline: where it is, and a card being dragged along it.
        float tlScrollX = 0, tlContentW = 0;
        Rect tlArea{};
        double tlDay0 = 0, tlPx = 80;    // the day at tlArea's left edge (before scrolling), pixels per day
        // A drag on the timeline (0.52 kinds): 0 a placed card, 1 a card not placed yet, 2 a placed story event, 3 one not yet.
        struct { bool armed = false, active = false; Id id; int kind = 0; float sx = 0, sy = 0, mx = 0, my = 0; double startDay = 0, day = 0; } tlDrag;
        float tlZoom = 0;          // 0.52: pixels per unit, or 0 to fit the story
        float tlOrigin = 0, tlX0 = 0;   // where the first day is drawn before scrolling, and now
        Rect tlDropArea{};         // where a card or event can be dropped onto the timeline
        std::string beat;          // Structure: the beat selected
        Id page;                   // a chapter's or scene's own page (0.90), "" = the views
        float pageScroll = 0, pageContent = 0;
        bool pageTextAll = false;  // its text unfolded
        bool panelOpen = true;     // the selected card's details shown (false: selected only for a change on the card)
    } pl_;
    // Worldbuilding
    // Share the bible (0.38): the choices, kept with the world.
    struct ShareState {
        bool pdf = false, guide = false;
        bool deck = false;   // 0.145: a PowerPoint deck (else `pdf` or a website)
        Id upTo;
        // Book versions in your own bible (0.142): "all" (each book's versions under their part, labelled), "asof" (as
        // the page stands in `versionsBook`, no labels, nothing from later books) or "general" (the general text only).
        std::string versions = "all";
        Id versionsBook;
        bool pictures = true, family = true, languages = true, glossary = true, plans = true, excerpts = true;   // excerpts (0.81)
        int excerptLimit = 3;            // quotes a book (0.165)
        std::string quoteMode;           // how chosen quotes are used; "" = chosen, else automatic
        std::string dateForm, dateEra;   // how dates are written (0.85): "" = as the calendar writes them
        // plans (0.76): never in a reader's guide
        studio::bible::Look look;
        int preset = 0;
        std::string font;
    };
    struct PasteUndo {
        Id entry;
        studio::Entry before;
        std::vector<studio::EntryLink> added, removed;
        std::vector<Id> made;
        bool created = false;   // the entry was made by the paste
    };
    struct WorldState {
        Id world, book;            // whose entries: a world's, or an independent book's
        std::string kind;          // the kind shown ("" = everything)
        std::string facet;         // with kind character or place: the gender or type shown ("" = all, "-" = not set)
        std::string groupBy = "gender";   // Characters split by "gender", "race" or "none"
        bool placesOutline = false;
        std::map<Id, int> placeKids;   // places directly inside each place, for the cards' "N inside" (0.48.5)
        std::vector<std::pair<std::wstring, float>> anchors;   // an entry page's sections and where they start (0.48.4), for the jump row       // Places as an outline (0.48.3): continents > nations > cities, dragged to nest
        std::set<Id> collapsed;    // creature tree: families closed
        Id entry;                  // the entry open ("" = the cards)
        // An entry's relationships as a list or a web of portraits (0.87), and the kinds of link the web leaves out.
        int relView = 0;
        std::set<std::string> relHidden;
        std::string section;       // the page section being written in the panel
        Id noteBook;               // whose notes the panel shows ("" = the book open in Writing, or the first)
        Id asOf;                   // 0.136: the bible shown as of this book ("" = all books, with their versions)
        int version = -1;          // the book version being written (an index into Entry::versions)
        std::string timelineOf;    // the entry whose page shows its timeline through the books
        bool editTemplate = false; // the panel edits the kind's page template
        Id boardEntry;             // the board open belongs to this entry (back goes to it)
        int picture = -1;          // the gallery picture selected on the entry's page
        bool spoilersOpen = false; // the entry's spoilers, in a card at the top of its page (0.68)
        Id familyRoot;             // the family tree shown ("" = none), drawn from this person
        Id pinning;                // placing this entry's pin on the open map: the next click on it says where
        bool palettePicking = false;   // (0.149) the page's picture shown to take a colour from with a click
        // The map viewer (0.48): a place's or realm's map over the whole page, zoomed and moved about, pins dragged.
        Id mapView;
        float mapZoom = 1, mapCX = 0.5f, mapCY = 0.5f;   // 1 = the whole map fits; the map's point at the board's centre
        int mapDrag = 0;                                  // 1 moving the map, 2 a pin
        Id mapPin;                                        // the pin pressed
        bool mapMoved = false;
        float mapDownX = 0, mapDownY = 0, mapStartCX = 0, mapStartCY = 0, mapPinX = 0, mapPinY = 0;
        cjui::Rect mapBoard, mapImage;                    // where the board and the picture were drawn
        bool checks = false;       // the Checks page
        // Two characters side by side (0.117): who, and where each appears (looked up when either changes).
        bool comparePage = false;
        Id compareA, compareB;
        std::map<Id, std::pair<std::string, std::vector<studio::Mention>>> compareMentions;   // by entry: its names key, mentions
        // Name ideas (0.125): from a language ("" = the names already in the bible), cached by their options.
        bool namesPage = false;
        std::string nameSource, nameKind = "person", nameStarts, nameEnds, nameKey;
        int nameLength = 1;
        std::uint32_t nameSeed = 1;
        std::vector<studio::namegen::Idea> nameIdeas;
        bool glossary = false;     // the Glossary page
        bool languages = false;    // the Languages page (constructed languages)
        bool calendarPage = false; // the Calendar page (0.74)
        int calMode = 0;           // 0 month by month, 1 making it
        int calMonth = 0;          // the month shown (index)
        std::int64_t calYear = 1;  // the year shown (plain)
        bool calYearSet = false;   // the wheel has been put on the story's year once (0.87)
        bool yearStrip = false;    // the year as a strip of months rather than a wheel (0.88)
        bool datePick = false;     // the little calendar under the field being edited (0.75)
        int pickMonth = 0;
        std::int64_t pickYear = 1;
        std::int64_t factsAt = -1;                              // changesMade() when the dated facts were gathered
        std::vector<studio::cal::DatedFact> facts;             // every entry's dates, for the month view
        std::string language;      // the language shown there
        studio::review::Continuity continuity;           // worked out for the Checks page
        std::vector<std::pair<Id, studio::review::NameIssue>> spellings;   // book, name spelt like a bible name
        std::string checksKey;
        float treeX = 0, treeW = 0;   // the tree scrolled across (Shift and the wheel), and its width
        float treeZoom = 0;           // Ctrl + wheel (0.35); 0 = fit the page
        bool treePan = false;         // dragging the tree about by its background
        // Free arranging (0.184): a card held down, and moved once the pointer goes a few pixels.
        Id treeDragId;
        bool treeDragging = false;
        float treeDragX0 = 0, treeDragY0 = 0, treeDragDX = 0, treeDragDY = 0;
        float treeStepX = 1, treeRowH = 1;                 // a card step across and a row down, on screen
        std::map<Id, std::pair<float, float>> treeCells;   // where each card was drawn, in steps (as places are kept)
        bool treeBloodline = false;   // the tree is a family from its founder (else one person's tree) (0.38.3)
        Id treeSelected;              // the person picked on the tree (shown in the panel, lines lit)
        Id treeLastClick;             // for double-clicks: re-centre the tree on someone
        DWORD treeLastClickAt = 0;
        float panX = 0, panY = 0, panTreeX = 0, panScroll = 0;
        std::vector<studio::Mention> mentions;
        Id mentionsFor;
        std::string mentionsKey;   // the names they were found for
        float scroll = 0, content = 0, sideScroll = 0, sideContent = 0, panelScroll = 0, panelContent = 0;
        std::vector<const studio::Entry*> scopeEntries;   // this frame's entries, for links
        // The bible by book: each entry's first book (in series reading order), worked out from the text
        // when anything in the library changes.
        std::vector<Id> bookOrder;
        std::map<Id, size_t> firstBook;   // entry -> index into bookOrder
        std::string firstBookKey;
        std::string kindSugKey;                          // kind suggestions, kept until the library changes (0.59)
        std::vector<studio::Library::KindSuggestion> kindSug;
        // Image boards
        std::string board;         // the board open ("" = none)
        std::string item;          // the picture selected on it
        struct { bool armed = false, active = false, resize = false; std::string item; float sx = 0, sy = 0, ox = 0, oy = 0, ow = 0; } boardDrag;
        float boardOriginX = 0, boardOriginY = 0;   // where the board's (0, 0) was drawn
        std::map<std::string, std::pair<float, float>> boardDragPos;   // live position while dragging
        float boardDragW = 0;
        std::optional<PasteUndo> pasteUndo;   // the last page pasted onto an entry, to put back (0.37)
        std::optional<studio::Library::BibleReset> resetUndo;   // the last reset, to take back (0.38.1)
        std::optional<studio::paste::Import> importUndo;        // the last pages imported, to take back (0.39)
        std::int64_t claimedAt = -1;   // changesMade() when kept book notes were last looked at (0.56)
        bool relationsPage = false;           // the Relationships page (0.38.2)
        bool fontsPage = false;               // the Fonts page (0.40)
        bool kindsOpen = false;               // "Check these kinds" opened from its one-line note (0.43)
        // Big bibles (0.59): the families, kept until the library changes; all of them shown or only the biggest;
        // the sidebar's lists of values opened past their first few.
        std::string famKey;
        std::vector<studio::Library::FamilyGroup> fams;
        bool allFamilies = false;
        std::set<std::string> facetsOpen;
        bool share = false;                   // the Share the bible page (0.38)
        bool syncPage = false;                // the Sync with GitHub page (0.61)
        std::string shareKey;                 // whose choices are loaded
        ShareState shareState;
    } wb_;
    // Publishing
    struct PublishState {
        Id book;
        Id edition;                // the edition being published
        std::shared_ptr<studio::typeset::Book> result;   // its pages (print editions)
        int generation = 0;
        bool busy = false, again = false;
        std::vector<studio::publish::Check> checks;
        std::wstring lastExport;
        float sectionY[3] = {0, 0, 0};   // where each step starts on the page
        bool submission = false;   // (0.119) the Submission page: manuscript format, contact details, query letter, synopsis
        bool savingPdf = false;    // a manuscript PDF being set
        float scroll = 0, content = 0, sideScroll = 0, sideContent = 0, panelScroll = 0, panelContent = 0;
    } pb_;
    struct CoverDesigner {
        bool open = false;
        Id book;
        studio::cover::Spec spec;
        std::string pictureBlob;
        std::wstring preview;     // the preview picture's file
        int serial = 0;
        std::string error;
        bool print = false;       // a print edition's cover: back, spine and front
        Id edition;
    } cv_;
    // The picture selected in the editor, and dragging its crop.
    struct PictureSel {
        int pos = -1;
        std::string blob, alt, caption;
        studio::Placement place;
    } pic_;
    struct CropDrag {
        int mode = 0;             // 0 none, 1 move, 2 top-left, 3 top-right, 4 bottom-left, 5 bottom-right
        float sx = 0, sy = 0;
        studio::Placement start;
    } crop_;
    Rect cropBox_;                // where the picture is drawn in the panel (0 width: not shown)
};

}  // namespace nrs
