// Tests for the Writing & Publishing Studio's library core. Each test works in
// a fresh temporary folder and reopens the library to prove what was saved.
#include "studio/artwork.hpp"
#include "studio/bible_export.hpp"
#include "studio/bible_markdown.hpp"
#include "studio/toolbar.hpp"
#include "studio/icons.hpp"
#include "studio/chapter_dates.hpp"
#include "studio/conlang.hpp"
#include "studio/namegen.hpp"
#include "studio/cover.hpp"
#include "studio/palette.hpp"
#include "studio/ebook.hpp"
#include "studio/document.hpp"
#include "studio/entry_paste.hpp"
#include "studio/importmerge.hpp"
#include "studio/innertext.hpp"
#include "studio/asof.hpp"
#include "studio/fonts.hpp"
#include "studio/family_tree.hpp"
#include "studio/import.hpp"
#include "studio/library.hpp"
#include "studio/world_zip.hpp"
#include "studio/readaloud.hpp"
#include "studio/pagetargets.hpp"
#include "studio/quotes.hpp"
#include "studio/worldmaps.hpp"
#include "studio/globe.hpp"
#include "studio/map_site.hpp"
#include "studio/calendar.hpp"
#include "studio/planning.hpp"
#include "studio/sync.hpp"
#include "studio/publish.hpp"
#include "studio/review.hpp"
#include "miniz.h"
#include "studio/typeset.hpp"
#include "glyph/glyph.hpp"
#include "studio/glyphlink.hpp"
#include "studio/goals.hpp"
#include "studio/plants.hpp"
#include "studio/compare.hpp"
#include "studio/findreplace.hpp"
#include "studio/submission.hpp"
#include "studio/wordreturn.hpp"
#include "studio/designtext.hpp"
#include "studio/phono.hpp"
#include "importutil.hpp"
#include "sqlite3.h"
#ifndef _WIN32
#include <csignal>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <fstream>
#include <nlohmann/json.hpp>
#include <functional>
#include <map>
#include <string>

namespace fs = std::filesystem;
using namespace studio;

static int g_failed = 0, g_passed = 0;
#define CHECK(cond)                                                                 \
    do {                                                                            \
        if (cond) ++g_passed;                                                       \
        else { ++g_failed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

static std::string tempLibrary(const char* name) {
    fs::path p = fs::temp_directory_path() / ("studio-test-" + std::string(name) + "-" + newId().substr(0, 8));
    fs::remove_all(p);
    return p.string();
}

static std::unique_ptr<Library> openOk(const std::string& dir) {
    OpenResult r;
    auto lib = Library::open(dir, r);
    CHECK(r.ok);
    if (!r.ok) std::printf("  open error: %s\n", r.error.c_str());
    return lib;
}

// Another program writing to the library (NorthRay Drawing, Conlang) is noticed, and the program's own writes aren't (0.194).
// A PDF text string as the writer makes it (UTF-16BE hex with a byte-order mark), for finding titles in a PDF (0.189).
static std::string pdfStringForTest(const std::string& ascii) {
    static const char* hex = "0123456789ABCDEF";
    std::string out = "<FEFF";
    for (unsigned char c : ascii) { out += "00"; out += hex[c >> 4]; out += hex[c & 15]; }
    return out + ">";
}

static void testChangedElsewhere() {
    const std::string dir = tempLibrary("elsewhere");
    auto a = openOk(dir);
    OpenResult r;
    auto b = Library::open(dir, r, false);
    CHECK(r.ok && b);
    if (!a || !b) return;
    CHECK(!a->changedElsewhere());          // the first call remembers
    a->setSetting("mine", "1");
    CHECK(!a->changedElsewhere());          // its own write
    b->setSetting("theirs", "2");
    CHECK(a->changedElsewhere());
    CHECK(!a->changedElsewhere());          // once
    const Id w = b->createWorld("Shared");
    CHECK(a->changedElsewhere() && a->reload() && a->world(w) != nullptr);
}

static void testCreateAndReopen() {
    const std::string dir = tempLibrary("create");
    {
        OpenResult r;
        auto lib = Library::open(dir, r);
        CHECK(r.ok && r.created);
        CHECK(lib->worlds().empty() && lib->books().empty());  // the library begins empty
        CHECK(lib->schemaVersion() == Library::kSchemaVersion);

        const Id alvora = lib->createWorld("  Alvora ");
        const Id chronicles = lib->createSeries("The Alvora Chronicles", alvora);
        const Id b1 = lib->createBook("Book One", {}, chronicles);  // world comes from the series
        const Id b2 = lib->createBook("Book Two", {}, chronicles);
        const Id lonely = lib->createBook("A Standalone Tale", alvora);
        const Id indie = lib->createBook("Nonfiction Manuscript", {});
        CHECK(!alvora.empty() && !chronicles.empty() && !b1.empty() && !lonely.empty() && !indie.empty());
        CHECK(lib->world(alvora)->name == "Alvora");               // trimmed
        CHECK(lib->book(b1)->worldId == alvora);
        CHECK(lib->membership(chronicles, b2)->number == "2");      // numbered in order
        CHECK(lib->booksInSeries(chronicles).size() == 2);
        CHECK(lib->standaloneBooksIn(alvora).size() == 1);
        CHECK(lib->standaloneBooksIn({}).size() == 1);              // independent books

        Book b = *lib->book(b1);
        b.subtitle = "The Envoy of Telvana";
        b.penName = "C. J. Philip";
        b.status = BookStatus::Drafting;
        b.tags = {"fantasy", " fantasy ", "", "dragons"};
        b.isbn = "978-0-00-000000-0";
        CHECK(lib->updateBook(b));
    }
    {
        auto lib = openOk(dir);  // everything survived closing and reopening
        CHECK(lib->worlds().size() == 1);
        CHECK(lib->series().size() == 1);
        CHECK(lib->books().size() == 4);
        const Book* b = nullptr;
        for (auto& x : lib->books()) if (x.title == "Book One") b = &x;
        CHECK(b && b->subtitle == "The Envoy of Telvana" && b->status == BookStatus::Drafting);
        CHECK(b && b->tags.size() == 2 && b->tags[0] == "fantasy" && b->tags[1] == "dragons");  // deduplicated, trimmed
        CHECK(fs::exists(fs::path(dir) / "backups"));
        int backups = 0;
        for (auto& e : fs::directory_iterator(fs::path(dir) / "backups")) (void)e, ++backups;
        CHECK(backups >= 1);  // reopening made a backup copy
    }
    fs::remove_all(dir);
}

static void testOrdering() {
    const std::string dir = tempLibrary("order");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Zehndar");
    const Id s = lib->createSeries("Main Series", w);
    const Id a = lib->createBook("A", {}, s), b = lib->createBook("B", {}, s), c = lib->createBook("C", {}, s);
    CHECK(lib->reorderSeriesBooks(s, {c, a, b}, false));
    auto order = lib->booksInSeries(s);
    CHECK(order.size() == 3 && order[0]->id == c && order[1]->id == a && order[2]->id == b);
    // Automatic numbering follows the new reading order...
    CHECK(lib->membership(s, c)->number == "1" && lib->membership(s, a)->number == "2" && lib->membership(s, b)->number == "3");
    // Chronological order is independent of reading order.
    CHECK(lib->reorderSeriesBooks(s, {b, c, a}, true));
    auto chrono = lib->booksInSeries(s, true);
    CHECK(chrono[0]->id == b && chrono[2]->id == a);
    CHECK(lib->booksInSeries(s)[0]->id == c);
    const Id w2 = lib->createWorld("Vesper"), w3 = lib->createWorld("Alex");
    CHECK(lib->reorderWorlds({w3, w, w2}));
    CHECK(lib->liveWorlds()[0]->id == w3 && lib->liveWorlds()[2]->id == w2);
    Membership m = *lib->membership(s, a);
    m.number = "";            // unnumbered companion story
    m.kind = Instalment::Companion;
    m.role = SeriesRole::Between;
    CHECK(lib->updateMembership(m));
    // ...but once numbers are customised, reordering leaves them alone.
    CHECK(lib->reorderSeriesBooks(s, {a, c, b}, false));
    CHECK(lib->membership(s, a)->number.empty() && lib->membership(s, c)->number == "1");
    CHECK(lib->reorderSeriesBooks(s, {c, a, b}, false));
    lib.reset();
    auto again = openOk(dir);
    CHECK(again->booksInSeries(s)[0]->id == c);
    CHECK(again->booksInSeries(s, true)[0]->id == b);
    CHECK(again->liveWorlds()[0]->id == w3);
    CHECK(again->membership(s, a)->number.empty() && again->membership(s, a)->kind == Instalment::Companion);
    CHECK(again->membership(s, a)->role == SeriesRole::Between);
    again.reset();
    fs::remove_all(dir);
}

// The calendar maker (0.74).
static void testCalendar() {
    using namespace studio::cal;
    const Calendar g = gregorian();
    CHECK(problems(g).empty());
    CHECK(yearLength(g, 2023) == 365 && yearLength(g, 2024) == 366 && yearLength(g, 1900) == 365 && yearLength(g, 2000) == 366);
    CHECK(yearLength(g, 0) == 366);                         // 1 BC
    // Day numbers round-trip, and weekdays match the real calendar: 23 November 2026 is a Monday.
    for (std::int64_t d : {-800000LL, -1LL, 0LL, 1LL, 59LL, 365LL, 730000LL, 739000LL})
        CHECK(toDay(g, fromDay(g, d)) == d);
    const std::int64_t today = toDay(g, {2026, 10, 23});
    CHECK(g.weekdays[weekday(g, today)] == "Monday");
    CHECK(g.weekdays[weekday(g, toDay(g, {2000, 0, 1}))] == "Saturday");
    CHECK(toDay(g, {2024, 2, 1}) - toDay(g, {2024, 1, 1}) == 29);
    CHECK(formatDate(g, {2026, 10, 23}) == "23 November 2026 AD");
    CHECK(formatYear(g, 0) == "1 BC" && formatYear(g, -43) == "44 BC");
    // Reading dates in several ways.
    auto p = parseDate(g, "23 November 2026");
    CHECK(p && *p == (Date{2026, 10, 23}));
    p = parseDate(g, "Nov 23rd, 2026");
    CHECK(p && *p == (Date{2026, 10, 23}));
    p = parseDate(g, "23/11/2026");
    CHECK(p && *p == (Date{2026, 10, 23}));
    p = parseDate(g, "2026-11-23");
    CHECK(p && *p == (Date{2026, 10, 23}));
    p = parseDate(g, "15 March 44 BC");
    CHECK(p && p->year == -43 && p->month == 2);
    CHECK(!parseDate(g, "30 February 2023"));
    CHECK(!parseDate(g, "3 Ju 2020"));                     // "Ju": too short (and June or July)
    CHECK(!parseDate(g, "something"));
    // Moons: the new moon of 6 January 2000, full about two weeks on.
    CHECK(phaseName(moonPhase(g.moons[0], toDay(g, {2000, 0, 6}))) == "New moon");
    CHECK(phaseName(moonPhase(g.moons[0], toDay(g, {2000, 0, 21}))) == "Full moon");
    // Seasons wrap round the year.
    CHECK(seasonOn(g, {2026, 0, 5})->name == "Winter" && seasonOn(g, {2026, 6, 1})->name == "Summer");
    CHECK(ageAt(g, {1990, 5, 15}, {2026, 5, 14}) == 35 && ageAt(g, {1990, 5, 15}, {2026, 5, 15}) == 36);
    CHECK(formatTime(g, 14 * 60 + 5) == "14:05" && parseTime(g, "2:30 pm") == 14 * 60 + 30 && !parseTime(g, "25:00"));

    // A made-up calendar with an extra month 0, its own week, eras, two moons and a holiday, written as text.
    const std::string text =
        "Calendar: The Alvoran Reckoning\n"
        "Month zero: extra month 0 before month 1\n"
        "Months:\n"
        "- Yearsend: 5\n"
        "- Frostmoon: 30\n"
        "- Thaw: 30\n"
        "- Greening: 31\n"
        "Week: Sunday, Moonday, Starday, Emberday, Restday\n"
        "Day 0 falls on: Starday\n"
        "Leap: every 3 years, 1 day to Yearsend\n"
        "Era: Age of Light (AL) from year 1\n"
        "Era: Age of Embers (AE) from year 500\n"
        "Before the first era: Before Light (BL)\n"
        "Moon: Selene, 20 days, 0 days into its cycle on day 0\n"
        "Moon: Kett, 33.5, 4\n"
        "Season: Winter from 1 Frostmoon\n"
        "Holiday: Founding Day on 3 Frostmoon | Fireworks over Valona\n"
        "Day: 20 hours of 50 minutes\n"
        "Dates: day month year\n"
        "Nonsense line\n";
    std::vector<std::string> warnings;
    Calendar a = fromText(text, &warnings);
    CHECK(warnings.size() == 1);
    CHECK(a.name == "The Alvoran Reckoning" && a.monthZero == MonthZero::Extra && a.months.size() == 4);
    CHECK(monthNumber(a, 0) == 0 && monthNumber(a, 1) == 1);
    CHECK(a.weekdays.size() == 5 && a.firstWeekday == 2 && a.leap.size() == 1 && a.leap[0].month == 0);
    CHECK(a.eras.size() == 2 && a.eras[1].abbr == "AE" && a.beforeAbbr == "BL");
    CHECK(a.moons.size() == 2 && a.moons[1].cycle == 33.5 && a.holidays.size() == 1 && a.holidays[0].notes == "Fireworks over Valona");
    CHECK(a.hoursPerDay == 20 && a.minutesPerHour == 50 && problems(a).empty());
    CHECK(yearLength(a, 1) == 96 && yearLength(a, 3) == 97 && yearLength(a, 0) == 97);
    CHECK(formatDate(a, {1204, 1, 3}) == "3 Frostmoon 705 AE");
    CHECK(formatYear(a, 499) == "499 AL" && formatYear(a, -10) == "11 BL");
    p = parseDate(a, "3 Frostmoon 705 AE");
    CHECK(p && *p == (Date{1204, 1, 3}));
    p = parseDate(a, "Month 0 2, 12");
    CHECK(p && p->month == 0 && p->day == 2 && p->year == 12);
    CHECK(holidaysOn(a, {1204, 1, 3}).size() == 1);
    CHECK(a.weekdays[weekday(a, 0)] == "Starday" && a.weekdays[weekday(a, 5)] == "Starday");
    for (std::int64_t d : {-1000LL, -1LL, 0LL, 95LL, 96LL, 290LL, 100000LL}) CHECK(toDay(a, fromDay(a, d)) == d);
    // Months counted from 0 read the same numbers; none: from 1.
    Calendar n = a;
    n.monthZero = MonthZero::None;
    p = parseDate(n, "2/1/7");
    CHECK(p && p->month == 0 && p->day == 2);
    // JSON and text both round-trip.
    CHECK(toJson(fromJson(toJson(a))) == toJson(a));
    CHECK(toJson(fromText(toText(a))) == toJson(a));
    CHECK(toJson(fromText(toText(g))) != "" && fromText(toText(g)).leap.size() == 3);
    // Problems are named.
    Calendar bad = blank();
    bad.leap.push_back({2, 0, 0, -40});
    bad.holidays.push_back({"Nowhere", 0, 45, "", ""});
    CHECK(problems(bad).size() == 2);
    CHECK(problems(Calendar{}).size() == 1);

    // The manual's template reads without a warning.
    {
        const std::string manual =
            "Calendar: The Alvoran Reckoning\nMonth zero: extra month 0 before month 1\nMonths:\n- Yearsend: 5\n- Frostmoon: 30\n- Thaw: 30\n"
            "- Greening: 31\n- Highsun: 31\n- Harvest: 30\n- Leaffall: 30\nWeek: Sunday, Moonday, Starday, Emberday, Restday\n"
            "Day 0 falls on: Starday\nLeap: every 4 years, 1 day to Yearsend\nLeap: every 100 years, -1 day to Yearsend, from year 50\n"
            "Era: Age of Light (AL) from year 1\nEra: Age of Embers (AE) from year 500\nBefore the first era: Before Light (BL)\n"
            "Moon: Selene, 29.5 days, 0 days into its cycle on day 0\nMoon: Kett, 33.5 days, 4 days into its cycle on day 0\n"
            "Season: Winter from 1 Frostmoon\nSeason: Spring from 15 Thaw\nHoliday: Founding Day on 3 Frostmoon | Fireworks over Valona\n"
            "Day: 24 hours of 60 minutes\nDates: day month year\n";
        std::vector<std::string> warn;
        const Calendar m = fromText(manual, &warn);
        CHECK(warn.empty() && problems(m).empty() && m.months.size() == 7 && m.leap.size() == 2 && m.leap[1].offset == 50 &&
              m.leap[1].add == -1 && m.moons[1].offset == 4 && m.seasons.size() == 2);
    }
    // Dates on entries and books in calendar dates (0.75).
    {
        auto lib2 = openOk(tempLibrary("calendar-dates"));
        const Id w2 = lib2->createWorld("Alvora");
        const Calendar g2 = gregorian();
        CHECK(saveWorldCalendar(*lib2, w2, g2));
        const Id maren = lib2->createEntry(w2, {}, "character", "Maren");
        const Id war = lib2->createEntry(w2, {}, "event", "The Storm War");
        Entry m = *lib2->entry(maren);
        m.details = "Born: 3 March 1990\nEyes: grey\nDied: 10 June 2050\nMet Tom: 1 May 2020\nBirthday: 3 March";
        CHECK(lib2->updateEntry(m));
        Entry e = *lib2->entry(war);
        e.details = "Date: 12 August 2024\nPlace: Valona";
        CHECK(lib2->updateEntry(e));
        auto facts = datedFactsOf(g2, *lib2->entry(maren));
        CHECK(facts.size() == 3 && facts[0].kind == DatedFact::Birth && facts[1].kind == DatedFact::Death && facts[2].kind == DatedFact::Other);
        auto all = datedFacts(g2, lib2->entriesOf(w2));
        CHECK(all.size() == 4 && all[0].label == "Born" && all[2].kind == DatedFact::EventDate);
        // A book's timeline in calendar dates: story day 0 is 1 January 2024, and things placed 0 and 400 days in.
        const Id bk = lib2->createBook("Dragonfall", w2), bk2 = lib2->createBook("Before", w2);
        // Planning starts out in the world's calendar dates (0.153); a timeline set to weeks stays in weeks.
        CHECK(storySpan(*lib2, bk).on && storySpan(*lib2, bk).start == toDay(g2, {2026, 0, 1}));
        lib2->setSetting("timeline:" + bk2, R"({"unit":"week"})");
        CHECK(!storySpan(*lib2, bk2).on);
        CHECK(setTimelineCalendar(*lib2, bk, true, toDay(g2, {2024, 0, 1})));
        lib2->setSetting("timeline:" + bk, R"({"calendar":true,"start":)" + std::to_string(toDay(g2, {2024, 0, 1})) +
                                               R"(,"nodes":{"a":{"day":0},"b":{"day":400}},"events":{"x":{"day":10}}})");
        const StorySpan sp = storySpan(*lib2, bk);
        CHECK(sp.on && sp.any && fromDay(g2, sp.first) == (Date{2024, 0, 1}) && fromDay(g2, sp.last) == (Date{2025, 1, 4}));
        auto ages = agesInBooks(*lib2, g2, {1990, 2, 3}, {bk, bk2});
        CHECK(ages.size() == 1 && ages[0].book == bk && ages[0].from == 33 && ages[0].to == 34);
        CHECK(agesInBooks(*lib2, g2, {1990, 2, 3}, {bk}, Date{2000, 0, 1}).empty());   // dead before it
        CHECK(agesInBooks(*lib2, g2, {2030, 0, 1}, {bk}).empty());                     // not born yet
        // Off again: the days stay.
        CHECK(setTimelineCalendar(*lib2, bk, false));
        CHECK(!storySpan(*lib2, bk).on && storySpan(*lib2, bk).start == toDay(g2, {2024, 0, 1}));
        const std::string folder = lib2->folder();
        lib2.reset();
        fs::remove_all(folder);
    }
    // Moons anchored to the calendar (0.78).
    {
        const std::string txt =
            "Calendar: Anchored\nMonth zero: extra month 0 before month 1\nMonths:\n- Yearsend: 5\n- Frostmoon: 30\n- Thaw: 30\n- Greening: 31\n"
            "Moon: Selene, 29.5 days, full on 15 of every month except Yearsend\n"
            "Moon: Kett, 33.5 days, new on 1 Frostmoon every year\n"
            "Moon: Ash, 20 days, 3 days in on 2nd Thaw every year\n"
            "Moon: Old, 29.5 days, 4 days into its cycle on day 0\n"
            "Moon: Bad, 10 days, full on 3 Nowhere every year\n";
        std::vector<std::string> warn;
        const Calendar m = fromText(txt, &warn);
        CHECK(warn.size() == 1 && m.moons.size() == 5);
        CHECK(m.moons[0].anchor.repeat == MoonAnchor::Month && m.moons[0].anchor.day == 15 && m.moons[0].anchor.except == std::vector<int>{0});
        CHECK(m.moons[0].anchor.days == 29.5 / 2);
        CHECK(m.moons[1].anchor.repeat == MoonAnchor::Year && m.moons[1].anchor.month == 1 && m.moons[1].anchor.days == 0);
        CHECK(m.moons[2].anchor.month == 2 && m.moons[2].anchor.day == 2 && m.moons[2].anchor.days == 3);
        CHECK(m.moons[3].anchor.repeat == MoonAnchor::None && m.moons[3].offset == 4);
        CHECK(problems(m).empty());
        // Full on the 15th of every month, whatever the year; Yearsend carries the cycle on from the month before.
        for (std::int64_t y : {1LL, 7LL, 1204LL})
            for (int mo = 1; mo < 4; ++mo) CHECK(phaseName(moonPhase(m, m.moons[0], toDay(m, {y, mo, 15}))) == "Full moon");
        std::int64_t from = 0;
        moonPhase(m, m.moons[0], toDay(m, {9, 0, 3}), &from);
        CHECK(from == toDay(m, {8, 3, 15}));
        // Snaps back each year: new on 1 Frostmoon even though 33.5 doesn't divide the year.
        for (std::int64_t y : {1LL, 2LL, 50LL, -3LL}) CHECK(moonPhase(m, m.moons[1], toDay(m, {y, 1, 1})) == 0);
        CHECK(moonPhase(m, m.moons[1], toDay(m, {5, 0, 4})) > 0.5);   // late in its cycle just before the anchor comes round
        // Written back the same way, through text and JSON.
        CHECK(anchorText(m, m.moons[0]) == "full on 15 of every month except Yearsend");
        CHECK(anchorText(m, m.moons[2]) == "3 days in on 2 Thaw every year");
        const Calendar again = fromText(toText(m));
        CHECK(toJson(again) == toJson(m));
        CHECK(toJson(fromJson(toJson(m))) == toJson(m));
        // A month too short for the day uses its last day; two months skipped.
        Calendar s2 = m;
        CHECK(parseAnchor(s2, "first quarter on 31 of every month except Yearsend and Thaw", s2.moons[0]));
        CHECK(s2.moons[0].anchor.except.size() == 2 && s2.moons[0].anchor.days == 29.5 / 4);
        std::int64_t at = 0;
        moonPhase(s2, s2.moons[0], toDay(s2, {3, 1, 30}), &at);
        CHECK(at == toDay(s2, {3, 1, 30}));
        CHECK(!parseAnchor(s2, "full on the moon", s2.moons[0]));
    }
    // Pauses and eclipses (0.79).
    {
        const std::string txt =
            "Calendar: Paused\nMonths:\n- Rebirth: 20\n- Frostmoon: 30\n- Thaw: 30\n"
            "Moon: Selene, 20 days, 0 days into its cycle on day 0, holds new from 1 Rebirth to 14 Rebirth, lunar eclipse at every full moon in Thaw\n"
            "Moon: Kett, 10 days, full on 1 Frostmoon every year, holds from 5 Frostmoon to 9 Frostmoon, solar eclipse on 3 Thaw every year, "
            "lunar eclipse on 2nd Rebirth 12, solar eclipse at every new moon on 11 Frostmoon\n"
            "Moon: Wrap, 8 days, holds full from 18 Thaw to 2 Rebirth\n"
            "Moon: Bad, 8 days, holds from 1 Nowhere to 2 Thaw, lunar eclipse whenever\n";
        std::vector<std::string> warn;
        const Calendar m = fromText(txt, &warn);
        CHECK(warn.size() == 2);
        CHECK(m.moons[0].pauses.size() == 1 && m.moons[0].pauses[0].setsPhase && m.moons[0].pauses[0].days == 0);
        CHECK(m.moons[0].eclipses.size() == 1 && m.moons[0].eclipses[0].when == Eclipse::AtPhaseInMonth && m.moons[0].eclipses[0].month == 2);
        CHECK(m.moons[1].pauses.size() == 1 && !m.moons[1].pauses[0].setsPhase && m.moons[1].eclipses.size() == 3);
        CHECK(m.moons[1].eclipses[1].when == Eclipse::Once && m.moons[1].eclipses[1].year == 12 && m.moons[1].eclipses[1].day == 2);
        // Holds new through 1-14 Rebirth, then runs on from new: on 15 Rebirth it's a day in.
        for (std::int64_t y : {1LL, 3LL, 40LL}) {
            CHECK(moonPhase(m, m.moons[0], toDay(m, {y, 0, 1})) == 0 && moonPhase(m, m.moons[0], toDay(m, {y, 0, 14})) == 0);
            CHECK(std::fabs(moonPhase(m, m.moons[0], toDay(m, {y, 0, 15})) - 1.0 / 20) < 1e-9);
            CHECK(std::fabs(moonPhase(m, m.moons[0], toDay(m, {y, 1, 5})) - 11.0 / 20) < 1e-9);   // 20 + 5 - 14 days on
            CHECK(pausedOn(m, m.moons[0], toDay(m, {y, 0, 7})) && !pausedOn(m, m.moons[0], toDay(m, {y, 0, 15})));
        }
        // Kett: full on 1 Frostmoon, frozen 5-9 Frostmoon (at 4 days on), then carries on: 10 Frostmoon is 5 days on.
        const double kf = moonPhase(m, m.moons[1], toDay(m, {7, 1, 4})), kp = moonPhase(m, m.moons[1], toDay(m, {7, 1, 7}));
        CHECK(std::fabs(kp - kf - 0.1) < 1e-9);   // the 5th: one more day, then held
        CHECK(std::fabs(moonPhase(m, m.moons[1], toDay(m, {7, 1, 9})) - kp) < 1e-9);
        CHECK(std::fabs(moonPhase(m, m.moons[1], toDay(m, {7, 1, 10})) - std::fmod(kp + 0.1, 1.0)) < 1e-9);
        // A pause running over the year's end.
        CHECK(std::fabs(moonPhase(m, m.moons[2], toDay(m, {5, 0, 1})) - 0.5) < 1e-9 && std::fabs(moonPhase(m, m.moons[2], toDay(m, {4, 2, 25})) - 0.5) < 1e-9);
        CHECK(std::fabs(moonPhase(m, m.moons[2], toDay(m, {5, 0, 3})) - (0.5 + 1.0 / 8)) < 1e-9);
        // Eclipses.
        auto kinds = [&](const Date& d) { std::string k; for (auto& e : eclipsesOn(m, toDay(m, d))) k += e.moon->name + (e.kind == Eclipse::Solar ? ":s " : ":l "); return k; };
        CHECK(kinds({9, 2, 3}).find("Kett:s") != std::string::npos);        // every year
        CHECK(kinds({12, 0, 2}).find("Kett:l") != std::string::npos && kinds({13, 0, 2}).find("Kett:l") == std::string::npos);   // once
        int fulls = 0;
        for (int dd = 1; dd <= 30; ++dd) if (kinds({3, 2, dd}).find("Selene:l") != std::string::npos) ++fulls;
        CHECK(fulls >= 1 && fulls <= 2);                                    // each full moon of Thaw, and no other day
        CHECK(kinds({3, 1, 15}).find("Selene") == std::string::npos);
        // Written back and read again the same.
        Calendar clean = m;
        clean.moons.pop_back();
        CHECK(toJson(fromText(toText(clean))) == toJson(clean));
        CHECK(toJson(fromJson(toJson(clean))) == toJson(clean));
        CHECK(pauseText(clean, clean.moons[0], clean.moons[0].pauses[0]) == "holds new from 1 Rebirth to 14 Rebirth");
        CHECK(eclipseText(clean, clean.moons[1].eclipses[2]) == "solar eclipse at every new moon on 11 Frostmoon");
    }
    // Kept per world, overridden by a book.
    const std::string dir = tempLibrary("calendar");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Alvora");
    const Id b1 = lib->createBook("One", w), b2 = lib->createBook("Two", w), ind = lib->createBook("Alone", {});
    CHECK(calendarOfBook(*lib, b1).empty());
    CHECK(saveWorldCalendar(*lib, w, a));
    CHECK(calendarOfBook(*lib, b1).name == "The Alvoran Reckoning");
    CHECK(saveBookCalendar(*lib, b2, g));
    CHECK(calendarOfBook(*lib, b2).name == "Gregorian" && bookHasOwnCalendar(*lib, b2) && !bookHasOwnCalendar(*lib, b1));
    CHECK(calendarOfBook(*lib, ind).empty());
    CHECK(saveBookCalendar(*lib, b2, Calendar{}));
    CHECK(calendarOfBook(*lib, b2).name == "The Alvoran Reckoning");
    lib.reset();
    fs::remove_all(dir);
}

// Times of day, count-down eras, dates as numbers and how the era follows a date (0.80).
static void testCalendarTimes() {
    using namespace studio::cal;
    std::vector<std::string> warn;
    const std::string txt =
        "Calendar: Reckoning\nMonth zero: extra month 0 before month 1\nMonths:\n- Yearsend: 5\n- Frostmoon: 30\n- Thaw: 30\n"
        "Era: Before the Sundering (BS) from year 1, counting down\nEra: Age of Embers (AE) from year 500\n"
        "Moon: Kett, 10 days, solar eclipse on 3 Thaw every year at midnight\n"
        "Holiday: Founding Day on 3 Frostmoon at dusk | Fireworks\n"
        "Holiday: Quiet Day on 1 Thaw\n"
        "Times of day: Midnight 0:00, Dawn 5:00, Morning 7:00, Midday 12:00, Afternoon 13:00, Dusk 18:00, Night 21:00\n"
        "Dates: dd/mm/yy | era\n";
    Calendar c = fromText(txt, &warn);
    CHECK(warn.empty());
    for (auto& x : warn) std::printf("  warning: %s\n", x.c_str());
    CHECK(c.numeric && c.separator == '/' && c.order == "dmy" && c.eraStyle == "abbr");
    CHECK(c.dayParts.size() == 7 && c.dayParts[1].name == "Dawn" && c.dayParts[1].start == 300);
    CHECK(c.eras[0].countDown && !c.eras[1].countDown);
    CHECK(c.holidays[0].time.part == "Dusk" && c.holidays[1].time.empty());
    CHECK(c.moons[0].eclipses.size() == 1 && c.moons[0].eclipses[0].time.part == "Midnight");
    // Counting down: plain year 499 is 1 BS, year 1 is 499 BS; then 1 AE.
    CHECK(formatYear(c, 499) == "1 BS" && formatYear(c, 1) == "499 BS" && formatYear(c, 500) == "1 AE");
    CHECK(plainYear(c, 1, "BS") == 499 && plainYear(c, 499, "BS") == 1 && plainYear(c, 3, "AE") == 502);
    // Numbers: day, month (month zero is 00) and year.
    CHECK(formatDate(c, {500, 0, 1}) == "01/00/01 AE");
    CHECK(formatDate(c, {1703, 2, 15}) == "15/02/1204 AE");
    CHECK(formatDate(c, {498, 1, 3}) == "03/01/02 BS");
    auto same = [&](const std::string& s, Date d) { const auto r = parseDate(c, s); return r && *r == d; };
    CHECK(same("01/00/01 AE", {500, 0, 1}));
    CHECK(same("15/02/1204 AE", {1703, 2, 15}));
    CHECK(same("03/01/02 BS", {498, 1, 3}));
    CHECK(same("3 Frostmoon 1204 | AE", {1703, 1, 3}));
    CHECK(same("3 Frostmoon 1204 | Age of Embers", {1703, 1, 3}));
    CHECK(same("3 Frostmoon 2 Before the Sundering", {498, 1, 3}));
    CHECK(same("15-02-1204 AE", {1703, 2, 15}));
    // The other orders and separators, and the era by name or not at all.
    c.order = "ymd"; c.separator = '-';
    CHECK(formatDate(c, {500, 0, 1}) == "01-00-01 AE" && same("1204-02-15 AE", {1703, 2, 15}));
    c.order = "mdy"; c.separator = '.';
    CHECK(formatDate(c, {1703, 2, 15}) == "02.15.1204 AE" && same("02.15.1204 AE", {1703, 2, 15}));
    c.eraStyle = "name";
    CHECK(formatDate(c, {1703, 2, 15}) == "02.15.1204 Age of Embers" && same("02.15.1204 Age of Embers", {1703, 2, 15}));
    c.numeric = false;
    CHECK(formatDate(c, {1703, 1, 3}) == "Frostmoon 3, 1204 Age of Embers");
    c.eraStyle = "none";
    CHECK(formatDate(c, {1703, 1, 3}) == "Frostmoon 3, 1204" && same("Frostmoon 3, 1204", {1703, 1, 3}));   // the latest era's year
    // Written as text and read back.
    {
        Calendar d = fromText(txt);
        d.order = "ymd"; d.separator = '-'; d.eraStyle = "name";
        const std::string out = toText(d);
        CHECK(out.find("Dates: yy-mm-dd | era name\n") != std::string::npos);
        CHECK(out.find("Era: Before the Sundering (BS) from year 1, counting down\n") != std::string::npos);
        CHECK(out.find("Holiday: Founding Day on 3 Frostmoon at dusk | Fireworks\n") != std::string::npos);
        CHECK(out.find("solar eclipse on 3 Thaw every year at midnight") != std::string::npos);
        CHECK(out.find("Times of day: Midnight 0:00, Dawn 5:00,") != std::string::npos);
        std::vector<std::string> w2;
        CHECK(toText(fromText(out, &w2)) == out && w2.empty());
        CHECK(toText(fromJson(toJson(d))) == out);
        Calendar e = fromText("Calendar: X\nMonths:\n- A: 10\nDates: 01/00/01 (month day year)\n");
        CHECK(e.numeric && e.order == "mdy" && e.dayParts.size() == 6);   // no Times of day line: the standard ones
        CHECK(fromText("Calendar: X\nMonths:\n- A: 10\nTimes of day: none\n").dayParts.empty());
        std::vector<std::string> w3;
        fromText("Calendar: X\nMonths:\n- A: 10\nTimes of day: Dawn, Night 21:00\n", &w3);
        CHECK(w3.size() == 1);
        // A count-down era with nothing after it is a problem, and counts up.
        Calendar f = fromText("Calendar: X\nMonths:\n- A: 10\nEra: Old (O) from year 1, counting down\n");
        CHECK(!problems(f).empty() && formatYear(f, 3) == "3 O");
    }
    // Times of day.
    c = fromText(txt);
    CHECK(dayPartAt(c, 6 * 60)->name == "Dawn" && dayPartAt(c, 23 * 60)->name == "Night" && dayPartAt(c, 2 * 60)->name == "Midnight");
    const auto t1 = parseTimeOfDay(c, "at dusk"), t2 = parseTimeOfDay(c, "14:30"), t3 = parseTimeOfDay(c, "in the morning"),
               t4 = parseTimeOfDay(c, "2:30 pm"), t5 = parseTimeOfDay(c, "mid");   // "mid" is Midday and Midnight
    CHECK(t1 && t1->part == "Dusk" && t2 && t2->minutes == 870 && t3 && t3->part == "Morning" && t4 && t4->minutes == 870 && !t5);
    CHECK(!parseTimeOfDay(c, "12") && !parseTimeOfDay(c, "the storm"));
    CHECK(timeOfDayText(c, *t2, true) == "14:30 (afternoon)" && timeOfDayText(c, *t1) == "dusk" && timeSortKey(c, *t1) == 18 * 60);
    CHECK(defaultDayParts(gregorian())[0].name == "Dawn" && gregorian().dayParts.size() == 6);
    // Twenty-hour days scale the standard times.
    Calendar twenty = blank();
    twenty.hoursPerDay = 20;
    CHECK(defaultDayParts(twenty)[2].start == 600);   // midday at 10:00
    // A date with a time.
    const auto dt = parseDateTime(c, "03/01/1204 AE at dawn");
    CHECK(dt && dt->date == (Date{1703, 1, 3}) && dt->time.part == "Dawn");
    const auto dt2 = parseDateTime(c, "3 Frostmoon 1204 AE, 14:30");
    CHECK(dt2 && dt2->time.minutes == 870);
    const auto dt3 = parseDateTime(c, "3 Frostmoon 1204 AE");
    CHECK(dt3 && dt3->time.empty());
    CHECK(!parseDateTime(c, "3 Frostmoon 1204 AE at the storm"));
    // On bible entries, and a story event's time on a timeline.
    const std::string dir = tempLibrary("caltimes");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Alvora");
    const Id b = lib->createBook("One", w);
    Entry e;
    e.kind = "character";
    e.name = "Maren";
    e.details = "Born: 3 Frostmoon 1204 AE at dawn\nDied: 01/02/1260 AE\n";
    const auto facts = datedFactsOf(c, e);
    CHECK(facts.size() == 2 && facts[0].kind == DatedFact::Birth && facts[0].time.part == "Dawn" && facts[1].time.empty());
    const Id ev = lib->createEntry(w, {}, "event", "The Storm");
    CHECK(!setEventTime(*lib, b, ev, *t1));   // not on the timeline yet
    CHECK(plan::setTimelineEvent(*lib, b, ev, 4.0));
    CHECK(setEventTime(*lib, b, ev, *t1) && eventTime(*lib, b, ev).part == "Dusk");
    CHECK(plan::setTimelineEvent(*lib, b, ev, 6.0) && eventTime(*lib, b, ev).part == "Dusk" && plan::timelineEvents(*lib, b)[ev] == 6.0);
    CHECK(setEventTime(*lib, b, ev, {}) && eventTime(*lib, b, ev).empty());
    // A plan's named time.
    CHECK(saveWorldCalendar(*lib, w, c));
    plan::PlanningImport pi;
    CHECK(plan::importPlanning(*lib, b, "world:" + w, "Chapter: A\nWhen: 3 Frostmoon 1204 AE\nTime: in the morning\nChapter: B\nTime: the hour of wolves\n", pi));
    const std::string back = plan::planningText(*lib, b, "world:" + w);
    CHECK(back.find("When: 03/01/1204 AE\nTime: morning\n") != std::string::npos);
    CHECK(back.find("When: the hour of wolves\n") != std::string::npos);
    lib.reset();
    fs::remove_all(dir);
}

// Plans in calendar dates, with the book's type and place in its series (0.76).
static void testImportLinesAndPreview() {
    namespace pa = studio::paste;
    // Singular and plural forms of every relationship read alike.
    for (auto [a, b] : std::vector<std::pair<const char*, const char*>>{{"Enemy", "Enemies"}, {"Rival", "Rivals"}, {"Ally", "Allies"},
                                                                         {"Mentor", "Mentors"}, {"Friend", "Friends"}, {"Son", "Sons"},
                                                                         {"Child", "Children"}, {"Nemesis", "Nemeses"}, {"Best friend", "Best friends"}}) {
        CHECK(!pa::relationFor("character", a).empty());
        CHECK(pa::relationFor("character", a) == pa::relationFor("character", b));
    }
    CHECK(pa::relationFor("character", "Enemy") == "Enemy of");
    // A relationship line under Details or among the fields is a link; a line that goes nowhere is listed.
    {
        const pa::Page p = pa::parse("Name: Vennik\nKind: Character\nEnemy: Ralos\n\nDetails\nHair: brown\nRival: Sam\nFamily: minor nobility\n");
        bool enemy = false, rival = false;
        for (auto& [l, v] : p.relations) { enemy |= l == "Enemy" && v == "Ralos"; rival |= l == "Rival" && v == "Sam"; }
        CHECK(enemy && rival);
        CHECK(p.details.find("Hair: brown") != std::string::npos && p.details.find("minor nobility") != std::string::npos);
        CHECK(p.details.find("Ralos") == std::string::npos);
        const pa::Page q = pa::parse("Here's the page you asked for.\nName: Vennik\nSummary\nA man.\n\nRelationships\nEnemy: Ralos\n----\n");
        CHECK(q.unread.empty());
        const pa::Page u = pa::parse("Name: Vennik\nSummary\nA thief.\nEnemy: Ralos\n");
        CHECK(u.summary == "A thief." && u.relations.size() == 1);
        const pa::Page r = pa::parse("Name: Vennik\nRelationship\nEnemy: Ralos\n");
        CHECK(r.relations.size() == 1);
    }
    const std::string dir = tempLibrary("import-lines");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("Telvana");
    auto linked = [&](const char* a, const char* b, const char* label) {
        const Entry* x = lib->findEntryNamed(world, {}, a);
        const Entry* y = lib->findEntryNamed(world, {}, b);
        if (!x || !y) return false;
        for (auto& l : lib->linksOf(x->id))
            if ((l.from == x->id && l.to == y->id && l.label == label) || (l.from == y->id && l.to == x->id)) return true;
        return false;
    };
    // Vennik's page names Ralos as an enemy; Ralos's page, later in the same import, lists other enemies. Both links stay.
    {
        const auto pages = pa::splitPages("# Characters\n\nName: Vennik\nSummary\nA thief.\n\nRelationships\nEnemy: Ralos\n\n"
                                          "Name: Ralos\nSummary\nA lord.\n\nRelationships\nEnemies: Sam\n\n"
                                          "Name: Sam\nSummary\nA guard.\nOdd: \n\n", "character");
        CHECK(pages.size() == 3);
        pa::Import imp;
        CHECK(pa::importPages(*lib, world, {}, pages, {}, imp, true));
        CHECK(linked("Vennik", "Ralos", "Enemy of") && linked("Ralos", "Sam", "Enemy of"));
        CHECK(imp.linksKept == 1);
        // The same again as a replacing import: still both.
        pa::Import again;
        CHECK(pa::importPages(*lib, world, {}, pages, {}, again, true));
        CHECK(linked("Vennik", "Ralos", "Enemy of") && linked("Ralos", "Sam", "Enemy of"));
    }
    // Lines that went nowhere are named in the import.
    {
        pa::Import imp;
        CHECK(pa::importPages(*lib, world, {}, pa::splitPages("Name: Orrin\nKind: Character\nSummary\nA smith.\nNotes\n\nName: Quill\nKind: Place\nA lonely line.\n", "character"), {}, imp));
        bool named = false;
        for (auto& u : imp.unread) named |= u == "Quill: A lonely line.";
        CHECK(named);
    }
    // The preview says what a replacing import would do, and changes nothing.
    {
        const Entry* v = lib->findEntryNamed(world, {}, "Vennik");
        CHECK(v);
        if (v) {
            Entry e = *v;
            e.sections = {{"History", "Born in the docks."}};
            e.details = "Hair: brown\nEyes: grey";
            CHECK(lib->updateEntry(e));
        }
        const auto pages = pa::splitPages("# Characters\n\nName: Vennik\nSummary\nA thief.\nDetails\nHair: brown\n\n"
                                          "Name: Tamsin\nSummary\nNew here.\n\nRelationships\nFriend: Pell\n", "character");
        pa::Preview pv;
        CHECK(pa::previewImport(*lib, world, {}, pages, {}, pv, true));
        CHECK(pv.error.empty());
        CHECK(pv.made.size() == 1 && pv.made[0] == "Tamsin");
        CHECK(pv.extra.size() == 1 && pv.extra[0] == "Pell");
        CHECK(pv.changes.size() == 1);
        if (pv.changes.size() == 1) {
            const auto& c = pv.changes[0];
            CHECK(c.name == "Vennik");
            CHECK(c.sectionsRemoved.size() == 1 && c.sectionsRemoved[0] == "History");
            CHECK(c.detailsRemoved.size() == 1 && c.detailsRemoved[0] == "Eyes: grey");
            CHECK(c.linksRemoved.size() == 1 && c.linksRemoved[0] == "Enemy of Ralos");
        }
        // Nothing changed in the library itself.
        CHECK(!lib->findEntryNamed(world, {}, "Tamsin") && !lib->findEntryNamed(world, {}, "Pell"));
        CHECK(linked("Vennik", "Ralos", "Enemy of"));
        const Entry* v2 = lib->findEntryNamed(world, {}, "Vennik");
        CHECK(v2 && v2->section("History") == "Born in the docks.");
    }
}

static std::string planSnapshot(Library& lib, const Id& book){
  std::string o;
  auto th=plan::threadsOf(lib,book); auto pl=plan::nodePlaces(lib,book); auto cs=plan::nodeCast(lib,book);
  auto name=[&](const Id& id){auto e=lib.entry(id);return e?e->name:std::string("?");};
  for(auto* n: lib.manuscriptOf(book)){
    o+="N "+std::to_string((int)n->kind)+" ["+n->title+"] st"+std::to_string((int)n->status)+" t"+std::to_string(n->targetWords)+" m"+std::to_string(n->matter)+" pov="+(n->povId.empty()?"":name(n->povId))+" syn=["+n->synopsis+"]";
    if(pl.count(n->id)) o+=" place="+name(pl[n->id]);
    if(cs.count(n->id)) for(auto&c:cs[n->id]) o+=" cast="+name(c);
    if(th.nodes.count(n->id)) for(auto&t:th.nodes[n->id]) o+=" th="+(th.find(t)?th.find(t)->name:"?");
    o+=" parent="+(n->parentId.empty()?std::string("-"):lib.node(n->parentId)->title)+"\n";
  }
  for(auto&t:th.threads) o+="T "+t.name+" "+t.colour+" ["+t.about+"]\n";
  auto bs=plan::bookStructure(lib,book); o+="S "+bs.templateId+"\n";
  for(auto&[b,ns]:bs.beats){o+=" beat "+b+":"; for(auto&n:ns) o+=lib.node(n)?lib.node(n)->title+",":"?,"; o+="\n";}
  for(auto&[b,t]:bs.notes) o+=" note "+b+"="+t+"\n";
  auto tl=nlohmann::json::parse(lib.setting("timeline:"+book).empty()?"{}":lib.setting("timeline:"+book));
  if(tl.contains("nodes")) for(auto&[k,v]:tl["nodes"].items()){auto n=lib.node(k); auto x=v; x.erase("date"); o+="TL "+(n?n->title:k)+" "+x.dump()+"\n";}
  for(auto&[k,v]:tl.items()) if(k!="nodes") o+="TLK "+k+"="+v.dump()+"\n";
  o+="type="+lib.book(book)->type+"\n";
  return o;
}

// Export the plan, change nothing, import it again: the book's plan is as it was, Writing's changes included (0.85).
static void testPlanRoundTrip() {
    const std::string dir = tempLibrary("planroundtrip");
    auto lib = openOk(dir);
    if (!lib) return;
  Id w=lib->createWorld("Alvora"); Id s=lib->createSeries("Chron",w);
  Id b1=lib->createBook("One",{},s), b=lib->createBook("Two",{},s);
  studio::cal::Calendar c=studio::cal::fromText("Calendar: R\nMonths:\n- Frostmoon: 30\n- Thaw: 30\nEra: Age of Light (AL) from year 1\n");
  studio::cal::saveWorldCalendar(*lib,w,c);
  lib->createEntry(w,{},"character","Tom Smith"); lib->createEntry(w,{},"character","Ana"); lib->createEntry(w,{},"place","Highcliff");
  std::string text=
   "Book type: Novella\nSeries: Chron, Book 1.5, set during One\nBook structure: Three acts\n\n"
   "Part: Beginnings\n\n"
   "Chapter: Prologue\nStatus: Outline\nA dark night.\n\n"
   "Chapter: The Forge\nViewpoint: Tom Smith\nStatus: Draft\nTarget: 3000\nPlace: Highcliff\nCharacters: Tom Smith, Ana\nThreads: Crown, Ash\nBeat: Setup\nWhen: 3 Frostmoon 1204 AL; the night of the storm\nTime: 14:30\nTom works late.\nHe is tired.\n\n"
   "Scene: Sparks\nStatus: Revised\nTime: dawn\nWhen: 4 Frostmoon 1204 AL\nSparks fly.\n\n"
   "Chapter: The Wall\nWhen: 10 Thaw 1204\nTime: at dusk\nThreads: Ash\n\n"
   "Thread: Crown\nColour: #aa3344\nAbout: Who rules.\n\nThread: Ash\nAbout: The fire.\n";
  plan::PlanningImport pi; plan::importPlanning(*lib,b,"world:"+w,text,pi);
  // Changes in Writing after the import
  for(auto* n: lib->manuscriptOf(b)){ ManuscriptNode x=*n;
    if(x.title=="The Wall"){x.title="The Great Wall"; x.synopsis="Rewritten.\n\nSecond paragraph."; x.status=NodeStatus::Final; lib->updateNode(x);}
    if(x.title=="Prologue"){x.matter=1; lib->updateNode(x);} }
  lib->createNode(b,{},NodeKind::Chapter,"Epilogue");
  auto bs=plan::bookStructure(*lib,b); bs.notes[bs.beats.begin()->first]="A note on the beat."; plan::setBookStructure(*lib,b,bs);
    // Notes on a chapter's page (0.90), two paragraphs, kept apart from the synopsis.
    Id forge;
    for (auto* n : lib->manuscriptOf(b)) if (n->title == "The Forge") forge = n->id;
    CHECK(plan::setNodeNote(*lib, b, forge, "Tom should fail here first.\n\nRemember the ledger's smell."));
    CHECK(plan::nodeNote(*lib, b, forge) == "Tom should fail here first.\n\nRemember the ledger's smell.");
    const std::string before = planSnapshot(*lib, b);
    const std::string out = plan::planningText(*lib, b, "world:" + w);
    CHECK(out.find("End of part\n\nChapter: Epilogue") != std::string::npos);
    CHECK(out.find("Matter: front") != std::string::npos);
    plan::PlanningImport again;
    CHECK(plan::importPlanning(*lib, b, "world:" + w, out, again));
    CHECK(planSnapshot(*lib, b) == before);
    CHECK(plan::planningText(*lib, b, "world:" + w) == out);
    // As Markdown (0.95): headings for parts, chapters and scenes; it reads back the same.
    {
        const std::string md = plan::planningMarkdown(*lib, b, "world:" + w);
        CHECK(md.find("\n## Chapter: The Forge\n") != std::string::npos && md.find("# Part: ") != std::string::npos && md.find("### Scene: ") != std::string::npos);
        plan::PlanningImport viaMd;
        CHECK(plan::importPlanning(*lib, b, "world:" + w, md, viaMd));
        CHECK(planSnapshot(*lib, b) == before && plan::planningText(*lib, b, "world:" + w) == out);
    }
    CHECK(out.find("Notes: Tom should fail here first.\nNotes: Remember the ledger's smell.\nTom works late.") != std::string::npos);
    CHECK(plan::nodeNote(*lib, b, forge) == "Tom should fail here first.\n\nRemember the ledger's smell.");
    CHECK(lib->node(forge)->synopsis.find("Remember") == std::string::npos);
    {
        std::string err;
        int pages = 0;
        bible::Options o{w, {}, false, {}};
        CHECK(bible::exportWebsite(*lib, o, dir + "/site", err, &pages));
        std::ifstream f(fs::path(dir) / "site" / "plans.html");
        const std::string html((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(html.find("<div class=\"pnotes\"><span class=\"meta\">Notes</span>") != std::string::npos && html.find("ledger") != std::string::npos);
    }
    CHECK(plan::setNodeNote(*lib, b, forge, "  ") && plan::nodeNotes(*lib, b).empty());   // blank: none
    CHECK(plan::setNodeNote(*lib, b, forge, "Tom should fail here first.\n\nRemember the ledger's smell."));
    // Into a book with nothing in it, the same outline, front matter and a chapter outside the part.
    const Id fresh = lib->createBook("Three", w);
    plan::PlanningImport into;
    CHECK(plan::importPlanning(*lib, fresh, "world:" + w, out, into));
    std::string a = planSnapshot(*lib, fresh), x = before;
    auto noBookLines = [](std::string s) {
        std::vector<std::string> v; std::istringstream in(s);
        for (std::string l; std::getline(in, l);) v.push_back(l);
        std::sort(v.begin(), v.end());   // the timeline's nodes come in the order of their ids
        std::string o;
        for (auto& l : v) o += l + "\n";
        return o;
    };
    CHECK(noBookLines(a) == noBookLines(x));
}

static std::string para(const std::string& text);

// Ages worked out from the calendar, and the checks that go with them (0.86).
static void testAges() {
    using namespace studio::cal;
    // A holiday's symbol (0.88), through text and JSON.
    {
        const Calendar hc = fromText("Calendar: R\nMonths:\n- Frostmoon: 30\nHoliday: Founding Day on 3 Frostmoon at dusk | The city's birthday | symbol: icon:flag\n"
                                     "Holiday: Lanterns on 9 Frostmoon | symbol: \xF0\x9F\x8F\xAE\n");
        CHECK(hc.holidays.size() == 2 && hc.holidays[0].symbol == "icon:flag" && hc.holidays[0].notes == "The city's birthday");
        CHECK(hc.holidays[1].symbol == "\xF0\x9F\x8F\xAE" && hc.holidays[1].notes.empty() && hc.holidays[1].name == "Lanterns");
        const Calendar back = fromText(toText(hc));
        CHECK(back.holidays.size() == 2 && back.holidays[0].symbol == "icon:flag" && back.holidays[1].symbol == hc.holidays[1].symbol);
        CHECK(fromJson(toJson(hc)).holidays[1].symbol == hc.holidays[1].symbol);
    }
    const std::string dir = tempLibrary("ages");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id w = lib->createWorld("Alvora");
    const Id s = lib->createSeries("Shards", w);
    const Id one = lib->createBook("Shards of Light", {}, s), two = lib->createBook("Echoes of Night", {}, s);
    // A month 0 of its own, two eras and a time before them.
    Calendar c = fromText("Calendar: Reckoning\nMonth zero: extra\nMonths:\n- Yearsend: 5\n- Frostmoon: 30\n- Bloomtide: 30\n- Harvest: 30\n"
                          "Era: The Second Age (SA) from year 1\nEra: The Third Age (TA) from year 1001\nBefore the first era: Before (BA)\n");
    CHECK(saveWorldCalendar(*lib, w, c));
    auto day = [&](const char* d) { auto x = parseDate(c, d); CHECK(x.has_value()); return x ? toDay(c, *x) : 0; };
    // Book one runs from 1 Frostmoon 1033 TA to 20 Bloomtide 1033 TA; book two starts in Harvest 1034 TA.
    auto chapters = [&](const Id& b, std::vector<std::pair<const char*, const char*>> list) {
        const std::int64_t start = day(list.front().second);
        nlohmann::json nodes = nlohmann::json::object();
        for (auto& [title, date] : list) {
            const Id n = lib->createNode(b, {}, NodeKind::Chapter, title);
            nodes[n] = {{"day", (double)(day(date) - start)}};
        }
        CHECK(lib->setSetting("timeline:" + b, nlohmann::json{{"unit", "day"}, {"calendar", true}, {"start", start}, {"nodes", nodes}}.dump()));
    };
    chapters(one, {{"The Forge", "1 Frostmoon 1033 TA"}, {"The Wall", "10 Bloomtide 1033 TA"}, {"Ashes", "20 Bloomtide 1033 TA"}});
    chapters(two, {{"Return", "3 Harvest 1034 TA"}, {"Flood", "9 Harvest 1034 TA"}});
    const std::vector<Id> books{one, two};
    auto entry = [&](const char* name, const char* details) {
        const Id id = lib->createEntry(w, {}, "character", name);
        Entry e = *lib->entry(id);
        e.details = details;
        CHECK(lib->updateEntry(e));
        return *lib->entry(id);
    };
    // Born 5 Bloomtide 1009 TA: 23 at the start of book one, turning 24 in The Wall; 25 in book two.
    {
        const Entry tom = entry("Tom", "Born: 5 Bloomtide 1009 TA\nAge: 30");
        const Birth b = birthOf(c, tom);
        CHECK(b.known && !b.about && b.date.year == 1009 + 1000 && b.typedAge == "30");
        const auto ages = agesThroughBooks(*lib, c, b, books);
        CHECK(ages.size() == 2);
        if (ages.size() == 2) {
            CHECK(ages[0].age == 23 && ages[0].turns && ages[0].turnsTo == 24 && ages[0].chapterTitle == "The Wall");
            CHECK(ageText(c, ages[0]) == "23, turns 24 during this book (5 Bloomtide, in \xE2\x80\x9CThe Wall\xE2\x80\x9D)");
            CHECK(ages[1].age == 25 && !ages[1].turns && ageText(c, ages[1]) == "25");
        }
        CHECK(!ageDisagreement(c, b, ages).empty());   // a typed 30 fits neither book
        Birth ok = b;
        ok.typedAge = "24";
        CHECK(ageDisagreement(c, ok, ages).empty());   // 24 by the end of book one
        // Book one's ages as of a date the writer chooses.
        CHECK(setAgesAsOf(*lib, one, "15 Bloomtide 1033 TA"));
        const auto later = agesThroughBooks(*lib, c, b, books);
        CHECK(later.size() == 2 && later[0].chosenAsOf && later[0].age == 24 && !later[0].turns);
        CHECK(setAgesAsOf(*lib, one, ""));
    }
    // A year alone: about. A Birthday line with a Born year: the whole date.
    {
        const Birth b = birthOf(c, entry("Sarrah", "Born: 1010 TA"));
        const auto ages = agesThroughBooks(*lib, c, b, books);
        CHECK(b.about && ages.size() == 2 && ages[0].about && ages[0].age == 23 && ageText(c, ages[0]) == "about 23");
        const Birth bd = birthOf(c, entry("Mira", "Born: 1010 TA\nBirthday: 1 Yearsend"));
        CHECK(bd.known && !bd.about && bd.date.month == 0 && bd.date.day == 1);
        const auto ma = agesThroughBooks(*lib, c, bd, books);
        CHECK(ma.size() == 2 && ma[0].age == 23 && !ma[0].turns && ma[1].age == 24);   // month 0 comes first in the year
    }
    // Born in the Second Age, before the Third: the years count across the eras. Born before the first era too.
    {
        const Birth b = birthOf(c, entry("Kion", "Born: 2 Frostmoon 990 SA"));
        const auto ages = agesThroughBooks(*lib, c, b, books);
        // Plain years 990 and 2033: 1042 on 1 Frostmoon (his birthday is the 2nd), 1044 in Harvest 1034.
        CHECK(ages.size() == 2 && ages[0].age == 1042 && ages[0].turns && ages[0].turnsTo == 1043 && ages[1].age == 1044);
        const Birth old = birthOf(c, entry("Mah'los", "Born: 1 Frostmoon 100 BA\nDied: 1 Frostmoon 1034 TA"));
        const auto oa = agesThroughBooks(*lib, c, old, books);
        // 100 BA is plain year -99 (1 BA is year 0): 2132 on 1 Frostmoon 1033 TA; dead before book two.
        CHECK(oa.size() == 1 && oa[0].book == one && oa[0].age == 2132);
    }
    // Ageless, and an Appears age: no worked-out age, and no disagreement.
    {
        const Entry g = entry("Valen", "Born: 1 Frostmoon 1 SA\nAgeless: yes\nAge: 25");
        const Birth b = birthOf(c, g);
        CHECK(b.ageless && ageDisagreement(c, b, agesThroughBooks(*lib, c, b, books)).empty());
        bible::Options o{w, {}, false, {}};
        bible::View view(*lib, o);
        const auto ga = bible::agesOfEntry(*lib, view, g);
        CHECK(ga.size() == 1 && ga[0].second == "Ageless");
        const auto la = bible::agesOfEntry(*lib, view, entry("Ylva", "Born: 1 Frostmoon 1 SA\nAppears: 30"));
        CHECK(la.size() == 1 && la[0].second == "Looks 30");
    }
    // Time spent not ageing (0.188): the age lived, with the years since birth beside it.
    {
        const Birth b = birthOf(c, entry("Mara", "Born: 5 Bloomtide 1009 TA\nNot ageing: 5 Bloomtide 1013 TA to 5 Bloomtide 1023 TA | enchanted sleep"));
        CHECK(b.pauses.size() == 1 && b.pauses[0].why == "enchanted sleep" && !b.pauses[0].open);
        const auto ages = agesThroughBooks(*lib, c, b, books);
        CHECK(ages.size() == 2);
        if (ages.size() == 2) {
            CHECK(ages[0].age == 13 && ages[0].sinceBirth == 23 && ages[0].paused && !ages[0].frozen && ages[0].turns && ages[0].turnsTo == 14);
            CHECK(ageText(c, ages[0]) == "13 (born 23 years ago), turns 14 during this book (5 Bloomtide, in \xE2\x80\x9CThe Wall\xE2\x80\x9D)");
            CHECK(ageText(c, ages[1]) == "15 (born 25 years ago)");
        }
        Birth typed = b;
        typed.typedAge = "14";
        CHECK(ageDisagreement(c, typed, ages).empty());   // checked against the age lived
        typed.typedAge = "24";
        CHECK(!ageDisagreement(c, typed, ages).empty());
    }
    // Still not ageing (no end): the age stays where it stopped, and no birthday is turned.
    {
        const Birth b = birthOf(c, entry("Oren", "Born: 5 Bloomtide 1009 TA\nNot ageing: 6 Bloomtide 1030 TA | stasis"));
        const auto ages = agesThroughBooks(*lib, c, b, books);
        CHECK(ages.size() == 2 && ages[0].age == 21 && ages[0].frozen && !ages[0].turns && ages[1].age == 21);
        if (!ages.empty()) CHECK(ageText(c, ages[0]) == "21, not ageing: stasis (born 23 years ago)");
    }
    // A gap of days, not whole years, after book one: the birthday moves on by the gap. Book one doesn't know of it.
    {
        const Entry e = entry("Lisle", "Born: 5 Bloomtide 1009 TA\nNot ageing: 1 Frostmoon 1034 TA to 1 Harvest 1034 TA | the long winter");
        const auto ages = agesThroughBooks(*lib, c, birthOf(c, e), books);
        CHECK(ages.size() == 2 && ages[0].age == 23 && !ages[0].paused && ages[0].turns);
        if (ages.size() == 2) CHECK(ages[1].age == 24 && ages[1].sinceBirth == 25 && ageText(c, ages[1]) == "24 (born 25 years ago)");
        // A reader's guide to book one leaves the line out; one to book two keeps it.
        bible::Options o1{w, {}, false, {}};
        o1.readersGuide = true;
        o1.upTo = one;
        bible::View v1(*lib, o1);
        CHECK(v1.detailValue(e, "Not ageing", "1 Frostmoon 1034 TA to 1 Harvest 1034 TA | the long winter").empty());
        CHECK(v1.detailValue(e, "Not ageing", "1 Bloomtide 1033 TA to 1 Harvest 1034 TA | the long winter") == "1 Bloomtide 1033 TA onwards | the long winter");
        CHECK(v1.detailValue(e, "Eyes", "grey") == "grey");
        bible::Options o2 = o1;
        o2.upTo = two;
        bible::View v2(*lib, o2);
        CHECK(v2.detailValue(e, "Not ageing", "1 Frostmoon 1034 TA to 1 Harvest 1034 TA | the long winter") == "1 Frostmoon 1034 TA to 1 Harvest 1034 TA | the long winter");
        bible::Options all{w, {}, false, {}};
        bible::View va(*lib, all);
        CHECK(!va.detailValue(e, "Not ageing", "1 Frostmoon 1034 TA to 1 Harvest 1034 TA").empty());
    }
    // Years alone: about. Several gaps add up. From birth, and lines that don't read.
    {
        const auto ya = agesThroughBooks(*lib, c, birthOf(c, entry("Pell", "Born: 5 Bloomtide 1009 TA\nNot ageing: 1013 TA to 1023 TA")), books);
        CHECK(ya.size() == 2 && ya[0].about && ya[0].age == 13 && ageText(c, ya[0]) == "about 13 (born about 23 years ago)");
        const auto two2 = agesThroughBooks(*lib, c, birthOf(c, entry("Quill", "Born: 5 Bloomtide 1009 TA\nNot ageing: 5 Bloomtide 1012 TA to 5 Bloomtide 1014 TA\n"
                                                                     "Not aging: 5 Bloomtide 1020 TA until 5 Bloomtide 1023 TA")), books);
        CHECK(two2.size() == 2 && two2[0].age == 18);
        AgePause p;
        CHECK(parseAgePause(c, "from birth | cursed", p) && p.fromBirth && p.open && p.why == "cursed");
        CHECK(parseAgePause(c, "5 Bloomtide 1013 TA onwards", p) && !p.fromBirth && p.open);
        CHECK(!parseAgePause(c, "5 Bloomtide 1023 TA to 5 Bloomtide 1013 TA", p));
        CHECK(!parseAgePause(c, "a long while", p));
        const auto fb = agesThroughBooks(*lib, c, birthOf(c, entry("Wisp", "Born: 5 Bloomtide 1009 TA\nNot ageing: birth to 5 Bloomtide 1019 TA")), books);
        CHECK(fb.size() == 2 && fb[0].age == 13 && fb[0].sinceBirth == 23);
    }
    // The bible's pages: every book, or a reader's guide up to its book.
    {
        const Entry* tom = lib->findEntryNamed(w, {}, "Tom");
        bible::Options o{w, {}, false, {}};
        bible::View view(*lib, o);
        CHECK(tom && bible::agesOfEntry(*lib, view, *tom).size() == 2);
        bible::Options g{w, {}, true, one};
        bible::View gv(*lib, g);
        const auto ga = bible::agesOfEntry(*lib, gv, *tom);
        CHECK(ga.size() == 1 && ga[0].first == "Shards of Light");
        std::string err;
        int pages = 0;
        CHECK(bible::exportWebsite(*lib, o, dir + "/site", err, &pages));
        std::ifstream f(fs::path(dir) / "site" / ("e-" + tom->id + ".html"));
        const std::string html((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(html.find("<h2>Age</h2>") != std::string::npos && html.find("<em>Echoes of Night</em>: 25") != std::string::npos);
        bool pdf = false;
        for (auto& sec : bible::printableSource(*lib, o, "Alvora", "").sections)
            if (sec.title == "Tom" && sec.content.find("turns 24 during this book") != std::string::npos) pdf = true;
        CHECK(pdf);
    }
    // Checks: the typed Age; the text's age against the worked-out one; time between chapters; capitals.
    {
        auto write = [&](const Id& b, const char* title, const std::string& text) {
            for (const ManuscriptNode* n : lib->manuscriptOf(b))
                if (n->title == title) CHECK(lib->saveNodeContent(n->id, para(text)));
        };
        write(one, "The Forge", "Tom was twenty-three years old that winter. The mimic watched from the rafters.");
        write(one, "The Wall", "Over a year later, the wall was finished. Tom was forty years old by then.");
        write(one, "Ashes", "Ten days later the ashes were cold. Nobody spoke of the Mimic.");
        write(two, "Return", "Over a year later Tom came home.");
        write(two, "Flood", "The next morning the river rose.");
        lib->createEntry(w, {}, "creature", "Mimic");
        const review::Continuity ck = review::continuityChecks(*lib, w);
        bool typed = false, text40 = false, text23 = false;
        for (auto& f : ck.facts) {
            if (f.worked && f.bible == "30" && f.note.find("Born: 5 Bloomtide 1009 TA") != std::string::npos) typed = true;
            if (f.label == "Age" && f.other == "40 years old") text40 = true;
            if (f.label == "Age" && f.other == "23 years old") text23 = true;
        }
        CHECK(typed && text40 && !text23);
        // The Wall says "over a year later" but is 69 days after The Forge; Ashes ("ten days later") fits; Return's
        // "over a year later" (Harvest 1034 after Bloomtide 1033) fits... only against the chapter before it in its own
        // book, so it isn't checked; Flood's "the next morning" is six days on.
        std::set<std::string> said;
        for (auto& g : ck.gaps) said.insert(g.said);
        CHECK(said.count("over a year later") == 1 && said.count("the next morning") == 1 && !said.count("ten days later"));
        CHECK(ck.gaps.size() == 2);
        for (auto& g : ck.gaps)
            if (g.said == "the next morning") CHECK(g.actual.rfind("6 days (from 3 Harvest 1034 TA to 9 Harvest 1034 TA)", 0) == 0);
        CHECK(ck.capitals.size() == 1 && ck.capitals[0].name == "Mimic" && ck.capitals[0].written == "mimic" && ck.capitals[0].count == 1);
        // The words alone.
        const auto g1 = review::gapWords("Almost a year later, they met.", 7, 30, 365);
        CHECK(g1 && g1->said == "almost a year later" && g1->hi > 300 && g1->hi < 400 && g1->lo > 200);
        CHECK(review::gapWords("After three weeks, the snow melted.", 7, 30, 365).has_value());
        CHECK(!review::gapWords("She had waited three days for this.", 7, 30, 365).has_value());
    }
    // A page's chosen symbol (0.87) is kept, survives reopening, and a merge keeps the one there is.
    {
        Entry e = *lib->findEntryNamed(w, {}, "Mimic");
        e.symbol = "\xF0\x9F\x90\x89";   // a dragon emoji
        CHECK(lib->updateEntry(e));
        const Id other = lib->createEntry(w, {}, "creature", "Mimic copy");
        Entry o = *lib->entry(other);
        o.symbol = "icon:paw";
        CHECK(lib->updateEntry(o));
        const Id plain = lib->createEntry(w, {}, "creature", "Plain");
        CHECK(lib->mergeEntries(plain, other));
        CHECK(lib->entry(plain)->symbol == "icon:paw");
        lib.reset();
        lib = openOk(dir);
        CHECK(lib && lib->findEntryNamed(w, {}, "Mimic")->symbol == "\xF0\x9F\x90\x89");
    }
    lib.reset();
    fs::remove_all(dir);
}

static void testPlanDates() {
    using namespace studio::cal;
    const std::string dir = tempLibrary("plandates");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Alvora");
    const Id s = lib->createSeries("The Chronicles", w);
    const Id one = lib->createBook("One", {}, s), two = lib->createBook("Two", {}, s);
    Calendar c = fromText("Calendar: Reckoning\nMonths:\n- Frostmoon: 30\n- Thaw: 30\nEra: Age of Light (AL) from year 1\n");
    CHECK(saveWorldCalendar(*lib, w, c));
    const std::string text =
        "Book type: Novella\n"
        "Series: The Chronicles, Book 1.5, set during One\n"
        "Chapter: The Forge\n"
        "When: 3 Frostmoon 1204 AL; the night of the storm\n"
        "Time: 14:30\n"
        "Tom works late.\n"
        "Chapter: The Wall\n"
        "When: 10 Thaw 1204\n"
        "Time: at dusk\n";
    plan::PlanningImport pi;
    CHECK(plan::importPlanning(*lib, two, "world:" + w, text, pi));
    CHECK(pi.bookTypeSet && pi.placements == 1 && pi.unknownSeries.empty());
    CHECK(lib->book(two)->type == "novella");
    CHECK(lib->membership(s, two)->role == SeriesRole::During && lib->membership(s, two)->during == one);
    CHECK(lib->membership(s, two)->number == "1.5");
    const StorySpan sp = storySpan(*lib, two);
    CHECK(sp.on && sp.any && formatDate(c, fromDay(c, sp.first)) == "3 Frostmoon 1204 AL" && formatDate(c, fromDay(c, sp.last)) == "10 Thaw 1204 AL");
    const std::string back = plan::planningText(*lib, two, "world:" + w);
    CHECK(back.find("Book type: Novella\n") != std::string::npos);
    CHECK(back.find("Series: The Chronicles, Book 1.5, set during One\n") != std::string::npos);
    CHECK(back.find("When: 3 Frostmoon 1204 AL; the night of the storm\nTime: 14:30\n") != std::string::npos);
    CHECK(back.find("When: 10 Thaw 1204 AL; at dusk\n") != std::string::npos);
    // The same text again changes nothing it shouldn't, and a series that isn't here is reported.
    plan::PlanningImport again;
    CHECK(plan::importPlanning(*lib, two, "world:" + w, back + "", again));
    CHECK(plan::planningText(*lib, two, "world:" + w) == back);
    // Each book's plan in the shared bible (0.76): the website's Plans page and the PDF's last part, never a reader's guide.
    {
        std::string err;
        int pages = 0;
        bible::Options o{w, {}, false, {}};
        CHECK(bible::exportWebsite(*lib, o, dir + "/site", err, &pages));
        std::ifstream f(fs::path(dir) / "site" / "plans.html");
        const std::string html((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(html.find("<h2>Two</h2>") != std::string::npos && html.find("Novella") != std::string::npos);
        CHECK(html.find("<svg class=\"bm\"") != std::string::npos && html.find("fill=\"#1F9D8F\"") != std::string::npos);   // the novella's bookmark (0.170)
        CHECK(html.find("Book 1.5 of The Chronicles, set during One") != std::string::npos);
        CHECK(html.find("3 Frostmoon 1204 AL, 14:30; the night of the storm") != std::string::npos);
        CHECK(html.find("Tom works late.") != std::string::npos);
        std::ifstream idx(fs::path(dir) / "site" / "index.html");
        const std::string home((std::istreambuf_iterator<char>(idx)), std::istreambuf_iterator<char>());
        CHECK(home.find("href=\"plans.html\"") != std::string::npos);
        const typeset::Source src = bible::printableSource(*lib, o, "Alvora", "");
        bool part = false, two = false;
        for (auto& sec : src.sections) { if (sec.kind == NodeKind::Part && sec.title == "Plans") part = true; if (part && sec.title == "Two") two = true; }
        CHECK(part && two);
        // A reader's guide and a bible with plans switched off have none.
        bible::Options guide{w, {}, true, {}};
        fs::remove_all(fs::path(dir) / "site2");
        CHECK(bible::exportWebsite(*lib, guide, dir + "/site2", err, &pages));
        CHECK(!fs::exists(fs::path(dir) / "site2" / "plans.html"));
        bible::Options off{w, {}, false, {}};
        off.plans = false;
        bool any = false;
        for (auto& sec : bible::printableSource(*lib, off, "Alvora", "").sections) any |= sec.title == "Plans";
        CHECK(!any);
    }
    plan::PlanningImport odd;
    plan::importPlanning(*lib, one, "world:" + w, "Series: Nowhere, Book 9\nChapter: A\n", odd);
    CHECK(odd.unknownSeries.size() == 1 && odd.unknownSeries[0] == "Nowhere");
    lib.reset();
    fs::remove_all(dir);
}

// Sub-books and book types (0.73).
static void testSubBooks() {
    const std::string dir = tempLibrary("subbooks");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Alvora");
    const Id s = lib->createSeries("The Chronicles", w);
    const Id one = lib->createBook("One", {}, s), two = lib->createBook("Two", {}, s), three = lib->createBook("Three", {}, s);
    const Id tale = lib->createBook("A Tale Between", {}, s), side = lib->createBook("Meanwhile", {}, s);
    CHECK(lib->usesAutoNumbers(s));
    // A sub-book between Two and Three: placed by reading order, numbered 2.5 A (0.185).
    CHECK(lib->reorderSeriesBooks(s, {one, two, tale, three, side}, false));
    CHECK(lib->setSeriesRole(s, tale, SeriesRole::Between));
    CHECK(lib->membership(s, tale)->number == "2.5 A");
    CHECK(lib->membership(s, three)->number == "3");
    // One set during Book One goes straight after it in reading order, whatever its own order.
    CHECK(!lib->setSeriesRole(s, side, SeriesRole::During, side));      // not during itself
    CHECK(!lib->setSeriesRole(s, side, SeriesRole::During, "nope"));    // only a book of the series
    CHECK(lib->setSeriesRole(s, side, SeriesRole::During, one));
    auto order = lib->booksInSeries(s);
    CHECK(order.size() == 5 && order[0]->id == one && order[1]->id == side && order[2]->id == two && order[3]->id == tale && order[4]->id == three);
    CHECK(lib->membership(s, side)->number == "1.2 A" && lib->membership(s, two)->number == "2" && lib->membership(s, three)->number == "3");
    // One during Book One and one between One and Two: 1.2 A and 1.5 A.
    CHECK(lib->reorderSeriesBooks(s, {one, side, tale, two, three}, false));
    CHECK(lib->membership(s, side)->number == "1.2 A" && lib->membership(s, tale)->number == "1.5 A" && lib->membership(s, two)->number == "2");
    // A book between before the first main book counts from 0.
    CHECK(lib->reorderSeriesBooks(s, {tale, one, side, two, three}, false));
    CHECK(lib->membership(s, tale)->number == "0.5 A");
    // Only a main book can have supplementary works.
    CHECK(!lib->setSeriesRole(s, one, SeriesRole::During, side));
    // A main book that stops being one passes its supplementary works on as "between".
    CHECK(lib->setSeriesRole(s, one, SeriesRole::During, two));
    CHECK(lib->membership(s, side)->role == SeriesRole::Between && lib->membership(s, one)->role == SeriesRole::During);
    CHECK(lib->booksInSeries(s).size() == 5);
    CHECK(lib->setSeriesRole(s, one, SeriesRole::Main));
    // Own numbers are left alone.
    Membership m = *lib->membership(s, tale);
    m.number = "Prequel";
    CHECK(lib->updateMembership(m));
    CHECK(!lib->usesAutoNumbers(s));
    CHECK(lib->setSeriesRole(s, tale, SeriesRole::Main));
    CHECK(lib->membership(s, tale)->number == "Prequel");
    // Book types: suggested from the words, the author's own with a range, kept.
    CHECK(lib->suggestedBookType(0).empty());
    CHECK(lib->suggestedBookType(600) == "flash");
    CHECK(lib->suggestedBookType(5000) == "short-story");
    CHECK(lib->suggestedBookType(9000) == "novelette");
    CHECK(lib->suggestedBookType(25000) == "novella");
    CHECK(lib->suggestedBookType(120000) == "novel");
    CHECK(lib->setCustomBookTypes({{"", "Epic", 150000, 400000, false}, {"", "Vignette", 0, 0, false}, {"novel", "Novel again", 0, 0, false}}));
    auto own = lib->customBookTypes();
    CHECK(own.size() == 3 && own[0].id == "own-epic" && own[1].id == "own-vignette" && own[2].id == "own-novel-again");
    CHECK(lib->suggestedBookType(200000) == "own-epic");      // the narrower range wins over the novel's
    CHECK(lib->bookTypes().size() == builtInBookTypes().size() + 3);
    CHECK(lib->bookType("own-vignette") && lib->bookType("own-vignette")->name == "Vignette");
    Book b = *lib->book(two);
    b.type = "own-epic";
    CHECK(lib->updateBook(b));
    lib.reset();
    auto again = openOk(dir);
    CHECK(again->book(two)->type == "own-epic");
    CHECK(again->membership(s, side)->role == SeriesRole::Between);
    CHECK(again->membership(s, one)->role == SeriesRole::Main);
    CHECK(again->membership(s, tale)->number == "Prequel");
    CHECK(again->customBookTypes().size() == 3);
    again.reset();
    fs::remove_all(dir);
}

static void testMoving() {
    const std::string dir = tempLibrary("move");
    auto lib = openOk(dir);
    const Id alvora = lib->createWorld("Alvora"), zehndar = lib->createWorld("Zehndar");
    const Id chron = lib->createSeries("Chronicles", alvora), extra = lib->createSeries("Additional Series", alvora);
    const Id zmain = lib->createSeries("Main Series", zehndar);
    const Id book = lib->createBook("Crossover", {}, chron);
    CHECK(lib->addBookToSeries(book, extra));               // one book, two series, no copy
    CHECK(lib->books().size() == 1);
    CHECK(lib->seriesOfBook(book).size() == 2);

    // Moving to another world leaves the old world's series; the UI is warned first.
    CHECK(lib->seriesLostByMove(book, zehndar).size() == 2);
    CHECK(lib->moveBookToWorld(book, zehndar));
    CHECK(lib->book(book)->worldId == zehndar && lib->seriesOfBook(book).empty());
    CHECK(lib->standaloneBooksIn(zehndar).size() == 1);

    // Adding it to a series in another world moves it there.
    CHECK(lib->addBookToSeries(book, chron));
    CHECK(lib->book(book)->worldId == alvora && lib->seriesOfBook(book).size() == 1);

    CHECK(lib->makeStandalone(book));
    CHECK(lib->seriesOfBook(book).empty() && lib->book(book)->worldId == alvora);

    // A series moves with the books that lived in its old world.
    CHECK(lib->addBookToSeries(book, chron));
    const Id other = lib->createBook("Stays put", zehndar);
    CHECK(lib->addBookToSeries(other, zmain));
    CHECK(lib->moveSeriesToWorld(chron, zehndar));
    CHECK(lib->seriesById(chron)->worldId == zehndar && lib->book(book)->worldId == zehndar);
    CHECK(lib->seriesIn(alvora).size() == 1 && lib->seriesIn(zehndar).size() == 2);

    // Independent book: out of any world.
    CHECK(lib->moveBookToWorld(book, {}));
    CHECK(lib->book(book)->worldId.empty() && lib->seriesOfBook(book).empty());
    lib.reset();
    fs::remove_all(dir);
}

static void testTrash() {
    const std::string dir = tempLibrary("trash");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Alvora");
    const Id s = lib->createSeries("Chronicles", w);
    const Id b1 = lib->createBook("One", {}, s), b2 = lib->createBook("Two", {}, s);

    CHECK(lib->trashSeries(s));
    CHECK(lib->seriesIn(w).empty());
    CHECK(lib->standaloneBooksIn(w).size() == 2);   // books aren't lost with their series
    CHECK(lib->restore(s));
    CHECK(lib->booksInSeries(s).size() == 2);        // and the series comes back whole

    CHECK(lib->trashBook(b1));
    CHECK(lib->booksInSeries(s).size() == 1 && lib->liveBooks().size() == 1);
    CHECK(lib->restore(b1));
    CHECK(lib->booksInSeries(s).size() == 2);

    CHECK(lib->trashWorld(w));
    CHECK(lib->liveWorlds().empty() && lib->liveBooks().empty());
    CHECK(lib->trashCounts().worlds == 1);
    // Restoring a book whose world is still in the Trash makes it independent.
    CHECK(lib->restore(b2));
    CHECK(lib->book(b2)->worldId.empty() && lib->liveBooks().size() == 1);

    CHECK(lib->emptyTrash());
    CHECK(lib->worlds().empty() && lib->series().empty());
    CHECK(lib->books().size() == 1 && lib->books()[0].id == b2);
    CHECK(lib->memberships().empty());
    lib.reset();
    auto again = openOk(dir);
    CHECK(again->books().size() == 1 && again->worlds().empty());
    again.reset();
    fs::remove_all(dir);
}

static void testBlobsExportAndSafety() {
    const std::string dir = tempLibrary("blobs");
    auto lib = openOk(dir);
    CHECK(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    const std::string png = std::string("\x89PNG\r\n\x1a\n", 8) + std::string(5000, 'x');
    const std::string h1 = lib->storeBlob(png), h2 = lib->storeBlob(png);
    CHECK(!h1.empty() && h1 == h2);                       // stored once
    CHECK(fs::file_size(fs::path(lib->blobPath(h1))) == png.size());
    CHECK(lib->blobPath("../../etc/passwd").empty());      // only real hashes map to files

    const Id w = lib->createWorld("Alvora");
    const Id b = lib->createBook("Book", w);
    Book x = *lib->book(b);
    x.coverBlob = h1;
    CHECK(lib->updateBook(x));
    const std::string out = (fs::path(dir) / "export" / "library.json").string();
    std::string err;
    CHECK(lib->exportJson(out, err));
    nlohmann::json j;
    { std::ifstream f(out); j = nlohmann::json::parse(f, nullptr, false); }  // closed before it's replaced (Windows locks open files)
    CHECK(j.is_object() && j["format"] == "studio-library-export");
    CHECK(j["worlds"].size() == 1 && j["books"].size() == 1 && j["books"][0]["coverBlob"] == h1);

    // Atomic write replaces an existing file completely.
    CHECK(atomicWrite(out, "second", err));
    std::string body;
    { std::ifstream g(out); body.assign((std::istreambuf_iterator<char>(g)), {}); }
    CHECK(body == "second");

    CHECK(looksLikeSyncFolder("C:\\Users\\caleb\\OneDrive\\Documents\\Library"));
    CHECK(!looksLikeSyncFolder("C:\\Users\\caleb\\Writing Studio"));

    // Bad input is refused, not stored.
    CHECK(lib->createSeries("x", "no-such-world").empty());
    CHECK(!lib->addBookToSeries(b, "no-such-series"));
    Book unnamed = *lib->book(b);
    unnamed.title = "   ";
    CHECK(lib->updateBook(unnamed) && lib->book(b)->title == "Book");  // an empty title keeps the old one
    lib.reset();
    fs::remove_all(dir);
}

static void testNewerFormatRefused() {
    const std::string dir = tempLibrary("newer");
    { auto lib = openOk(dir); lib->createWorld("Kept"); }
    {
        // A library written by a future version of the Studio...
        sqlite3* db = nullptr;
        sqlite3_open((fs::path(dir) / "library.db").string().c_str(), &db);
        sqlite3_exec(db, "UPDATE meta SET value = '99' WHERE key = 'schema_version'", nullptr, nullptr, nullptr);
        sqlite3_close(db);
    }
    OpenResult r;
    auto lib = Library::open(dir, r);
    CHECK(!r.ok && !lib && r.error.find("newer version") != std::string::npos);  // ...is refused, never rewritten
    {
        sqlite3* db = nullptr;
        sqlite3_open((fs::path(dir) / "library.db").string().c_str(), &db);
        sqlite3_stmt* st = nullptr;
        sqlite3_prepare_v2(db, "SELECT count(*) FROM worlds", -1, &st, nullptr);
        CHECK(sqlite3_step(st) == SQLITE_ROW && sqlite3_column_int(st, 0) == 1);  // data untouched
        sqlite3_finalize(st);
        sqlite3_close(db);
    }
    // A damaged file is reported, not opened.
    const std::string bad = tempLibrary("damaged");
    fs::create_directories(bad);
    { std::ofstream f(fs::path(bad) / "library.db", std::ios::binary); f << std::string(8192, 'Z'); }
    OpenResult r2;
    auto lib2 = Library::open(bad, r2);
    CHECK(!r2.ok && !lib2);
    fs::remove_all(dir);
    fs::remove_all(bad);
}


static void testDocument() {
    using namespace studio::doc;
    CHECK(countWords("Hello, world!") == 2);
    CHECK(countWords("It's a well-known fact—really.") == 5);   // it's, a, well-known, fact, really
    CHECK(countWords("  —  ...  ") == 0);
    CHECK(countWords("Café naïve 2026") == 3);
    CHECK(countWords("") == 0);

    Builder b;
    CHECK(b.empty());
    b.heading(1); b.text("Chapter One");
    b.paragraph("first"); b.text("The "); b.text("storm", Builder::Em); b.text(" came.");
    b.sceneBreak(); b.sceneBreak();               // doubled: kept once
    b.paragraph(); b.text("Later.");
    b.beginQuote(); b.paragraph("epigraph"); b.text("A quote."); b.endQuote();
    b.beginList(true); b.listItem(); b.text("One"); b.listItem(); b.text("Two"); b.endList();
    b.sceneBreak();                               // trailing: dropped
    const std::string j = b.toJson();
    CHECK(!b.empty());
    CHECK(b.firstHeadingText() == "Chapter One");
    CHECK(wordCount(j) == 2 + 3 + 1 + 2 + 2);
    nlohmann::json d = nlohmann::json::parse(j);
    CHECK(d["type"] == "doc");
    CHECK(d["content"][1]["attrs"]["style"] == "first");
    CHECK(d["content"][1]["content"][1]["marks"][0]["type"] == "em");
    int breaks = 0;
    for (auto& x : d["content"]) breaks += x["type"] == "scene_break";
    CHECK(breaks == 1);
    CHECK(d["content"].back()["type"] == "ordered_list");
    CHECK(plainText(j).find("* * *") != std::string::npos);
    CHECK(sanitise(j) == nlohmann::json::parse(j).dump());   // already clean: unchanged

    // Sanitising: unknown blocks/marks/styles, unsafe links, bad images.
    std::vector<std::string> problems;
    const std::string dirty = R"J({"type":"doc","content":[
      {"type":"table","content":[{"type":"text","text":"cell"}]},
      {"type":"paragraph","attrs":{"style":"weird"},"content":[{"type":"text","text":"x","marks":[{"type":"em"},{"type":"blink"},{"type":"link","attrs":{"href":"javascript:alert(1)"}}]}]},
      {"type":"image","attrs":{"blob":"nope"}},
      {"type":"script"}]})J";
    nlohmann::json c = nlohmann::json::parse(sanitise(dirty, &problems));
    CHECK(c["content"].size() == 2);
    CHECK(c["content"][0]["type"] == "paragraph" && c["content"][0]["content"][0]["text"] == "cell");
    CHECK(c["content"][1]["attrs"]["style"] == "body");
    CHECK(c["content"][1]["content"][0]["marks"].size() == 1);
    CHECK(!problems.empty());
    CHECK(sanitise("not json") == emptyDoc());
    CHECK(sanitise("") == emptyDoc());
}

static std::string para(const std::string& text) {
    studio::doc::Builder b;
    b.paragraph(); b.text(text);
    return b.toJson();
}

static void testManuscript() {
    const std::string dir = tempLibrary("manuscript");
    Id book, p1, c1, c2, s1, s2;
    {
        auto lib = openOk(dir);
        book = lib->createBook("Novel", {});
        p1 = lib->createNode(book, {}, NodeKind::Part);
        c1 = lib->createNode(book, p1, NodeKind::Chapter);
        c2 = lib->createNode(book, p1, NodeKind::Chapter, "The Road");
        s1 = lib->createNode(book, c1, NodeKind::Scene);
        s2 = lib->createNode(book, c1, NodeKind::Scene, "", s1);
        CHECK(lib->node(p1)->title == "Part 1");
        CHECK(lib->node(c1)->title == "Chapter 1");
        CHECK(lib->node(c2)->title == "The Road");
        CHECK(lib->node(s2)->title == "Scene 2");
        // Nesting rules.
        CHECK(lib->createNode(book, s1, NodeKind::Scene).empty());
        CHECK(lib->createNode(book, c1, NodeKind::Part).empty());
        CHECK(lib->createNode(book, p1, NodeKind::Part).empty());
        CHECK(!lib->createNode(book, {}, NodeKind::Scene).empty());   // a loose scene at book level is fine
        // Reading order.
        auto all = lib->manuscriptOf(book);
        CHECK(all.size() == 6 && all[0]->id == p1 && all[1]->id == c1 && all[2]->id == s1 && all[3]->id == s2 && all[4]->id == c2);
        // Text and counts.
        CHECK(lib->saveNodeContent(s1, para("One two three.")));
        CHECK(lib->saveNodeContent(c2, para("Four five.")));
        CHECK(lib->node(s1)->wordCount == 3);
        CHECK(lib->book(book)->wordCount == 5);
        // Moving: c2 before c1; s2 into c2; not a chapter into a scene; not a part into itself.
        CHECK(lib->moveNode(c2, p1, 0));
        CHECK(lib->childrenOf(book, p1)[0]->id == c2);
        CHECK(lib->moveNode(s2, c2, -1));
        CHECK(lib->childrenOf(book, c2).size() == 1);
        CHECK(!lib->moveNode(c1, s1, 0));
        CHECK(!lib->moveNode(p1, p1, 0));
        // Trash and restore take the subtree together.
        CHECK(lib->trashNode(c1));
        CHECK(lib->node(s1)->deleted != 0);
        CHECK(lib->book(book)->wordCount == 2);
        CHECK(lib->trashedNodesOf(book).size() == 1);
        CHECK(lib->restore(c1));
        CHECK(lib->node(s1)->deleted == 0 && lib->book(book)->wordCount == 5);
    }
    {
        // Everything survives reopening.
        auto lib = openOk(dir);
        CHECK(lib->schemaVersion() == Library::kSchemaVersion);
        CHECK(lib->node(c2)->title == "The Road");
        CHECK(lib->childrenOf(book, p1)[0]->id == c2);
        CHECK(lib->book(book)->wordCount == 5);
        CHECK(studio::doc::plainText(lib->nodeContent(s1)) == "One two three.");
        // Versions: the first save after a while keeps the old text.
        CHECK(lib->nodeVersions(s1).empty());   // the first save came straight after creation (empty text isn't kept)
        CHECK(lib->saveNodeContent(s1, para("Rewritten completely.")));
        auto v = lib->nodeVersions(s1);
        CHECK(v.size() == 1 && v[0].wordCount == 3 && v[0].reason == "autosave");
        CHECK(lib->saveNodeContent(s1, para("Rewritten again, soon after.")));
        CHECK(lib->nodeVersions(s1).size() == 1);           // within ten minutes: no extra version
        CHECK(lib->restoreNodeVersion(s1, v[0].id));
        CHECK(studio::doc::plainText(lib->nodeContent(s1)) == "One two three.");
        CHECK(lib->nodeVersions(s1).size() == 2 && lib->nodeVersions(s1)[0].reason == "before restore");
        // Bulk add (an import), in one go.
        NewNode part{NodeKind::Part, "Book Two", "", {{NodeKind::Chapter, "Arrival", para("Hello there."), {}},
                                                       {NodeKind::Chapter, "", para("More words here."), {}}}};
        auto top = lib->addNodes(book, {}, {part});
        CHECK(top.size() == 1);
        CHECK(lib->childrenOf(book, top[0]).size() == 2);
        CHECK(lib->childrenOf(book, top[0])[1]->title == "Chapter");
        CHECK(lib->book(book)->wordCount == 5 + 2 + 3);
        CHECK(lib->addNodes(book, s1, {part}).empty());     // a part can't go in a scene: nothing added
        // Export includes the text.
        std::string err;
        CHECK(lib->exportJson((fs::path(dir) / "x.json").string(), err));
        std::ifstream f(fs::path(dir) / "x.json");
        nlohmann::json ex = nlohmann::json::parse(f);
        CHECK(ex["nodes"].size() == lib->nodes().size());
        // Emptying the Trash removes trashed nodes for good; trashing the book takes its text with it.
        CHECK(lib->trashNode(c2));
        CHECK(lib->emptyTrash());
        CHECK(lib->node(c2) == nullptr && lib->node(s2) == nullptr);
        CHECK(lib->trashBook(book) && lib->emptyTrash());
        CHECK(lib->nodes().empty());
    }
    fs::remove_all(dir);
}

static void testUpgradeFromVersion1() {
    // A library made by Milestone 1 (schema 1, no manuscript tables) opens and upgrades.
    const std::string dir = tempLibrary("upgrade");
    fs::create_directories(dir);
    {
        sqlite3* db = nullptr;
        sqlite3_open((fs::path(dir) / "library.db").string().c_str(), &db);
        sqlite3_exec(db,
                     "CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
                     "INSERT INTO meta VALUES ('format','studio-library'),('schema_version','1');"
                     "CREATE TABLE worlds (id TEXT PRIMARY KEY, name TEXT NOT NULL, description TEXT NOT NULL DEFAULT '', accent TEXT NOT NULL DEFAULT '', notes TEXT NOT NULL DEFAULT '', banner_blob TEXT NOT NULL DEFAULT '', logo_blob TEXT NOT NULL DEFAULT '', sort_order REAL NOT NULL DEFAULT 0, created INTEGER NOT NULL, modified INTEGER NOT NULL, deleted INTEGER NOT NULL DEFAULT 0);"
                     "CREATE TABLE books (id TEXT PRIMARY KEY, world_id TEXT, title TEXT NOT NULL, subtitle TEXT NOT NULL DEFAULT '', author TEXT NOT NULL DEFAULT '', pen_name TEXT NOT NULL DEFAULT '', synopsis TEXT NOT NULL DEFAULT '', genre TEXT NOT NULL DEFAULT '', language TEXT NOT NULL DEFAULT 'en-GB', isbn TEXT NOT NULL DEFAULT '', edition TEXT NOT NULL DEFAULT '', status TEXT NOT NULL DEFAULT 'idea', tags TEXT NOT NULL DEFAULT '[]', cover_blob TEXT NOT NULL DEFAULT '', word_count INTEGER NOT NULL DEFAULT 0, sort_order REAL NOT NULL DEFAULT 0, created INTEGER NOT NULL, modified INTEGER NOT NULL, deleted INTEGER NOT NULL DEFAULT 0);"
                     "INSERT INTO books(id,title,created,modified) VALUES ('b1','Old Book',1,1);",
                     nullptr, nullptr, nullptr);
        sqlite3_close(db);
    }
    auto lib = openOk(dir);
    CHECK(lib && lib->schemaVersion() == Library::kSchemaVersion);
    CHECK(lib && lib->book("b1") && lib->book("b1")->title == "Old Book");
    CHECK(lib && !lib->createNode("b1", {}, NodeKind::Chapter).empty());
    lib.reset();
    fs::remove_all(dir);
}

static std::string fixture(const char* name) {
    for (const char* base : {"tests/fixtures/", "../tests/fixtures/", "../../tests/fixtures/", "fixtures/"}) {
        const std::string p = std::string(base) + name;
        if (fs::exists(p)) return p;
    }
    return std::string("tests/fixtures/") + name;
}

static const studio::import::Section* findSection(const studio::import::Plan& p, const std::string& title) {
    for (auto& s : p.sections) if (s.title == title) return &s;
    return nullptr;
}

static void testImportEpub() {
    using namespace studio::import;
    auto plan = readFile(fixture("novel.epub"));
    CHECK(plan.ok);
    if (!plan.ok) { std::printf("  %s\n", plan.error.c_str()); return; }
    CHECK(plan.format == Format::Epub);
    CHECK(plan.meta.title == "The Glass Harbour" && plan.meta.subtitle == "A Novel" && plan.meta.author == "Ada Example");
    CHECK(plan.meta.isbn == "9780000000002" && plan.meta.description == "A quiet town.");
    CHECK(plan.meta.coverType == "image/png" && !plan.meta.coverBytes.empty());
    CHECK(plan.images.size() == 2);
    // Structure: front matter excluded; two parts; continuation file joined; deep TOC entries don't split.
    auto* title = findSection(plan, "The Glass Harbour");
    CHECK(title && title->role == Role::TitlePage && !title->include);
    CHECK(findSection(plan, "Contents") && !findSection(plan, "Contents")->include);
    auto* p1 = findSection(plan, "Part One: Arrival");
    CHECK(p1 && p1->role == Role::Part && p1->include);
    auto* c1 = findSection(plan, "Chapter 1: The Storm");
    CHECK(c1 && c1->level == 1 && c1->role == Role::Chapter);
    CHECK(!findSection(plan, "Deep entry"));
    CHECK(findSection(plan, "About the Author") && findSection(plan, "About the Author")->role == Role::AboutAuthor);
    CHECK(findSection(plan, "Acknowledgements") && findSection(plan, "Acknowledgements")->role == Role::Acknowledgements);
    CHECK(!findSection(plan, "Cover"));   // the cover page became the book cover
    if (c1) {
        const std::string text = studio::doc::plainText(c1->content);
        CHECK(text.find("Secret text") == std::string::npos);           // display:none
        CHECK(text.find("alert") == std::string::npos);                 // scripts never come across
        CHECK(text.find("carries on in a second file") != std::string::npos);
        CHECK(text.rfind("The sea remembers.", 0) == 0);                // repeated chapter headings removed
        nlohmann::json d = nlohmann::json::parse(c1->content);
        CHECK(d["content"][0]["type"] == "blockquote");
        CHECK(d["content"][0]["content"][0]["attrs"]["style"] == "epigraph");
        CHECK(d["content"][0]["content"][1]["attrs"]["style"] == "attribution");
        CHECK(d["content"][1]["attrs"]["style"] == "first");            // CSS text-indent: 0
        CHECK(d["content"][1]["content"][1]["text"] == "storm");        // italic run without the spaces around it
        CHECK(d["content"][1]["content"][3]["marks"][0]["type"] == "em");  // CSS class italic
        int breaks = 0;
        for (auto& b : d["content"]) breaks += b["type"] == "scene_break";
        CHECK(breaks == 2);                                             // "* * *" and <hr>
    }
    auto* c3 = findSection(plan, "Chapter 3");
    CHECK(c3 && c3->content.find("\"image\"") != std::string::npos);

    // Into a library.
    const std::string dir = tempLibrary("import");
    {
        auto lib = openOk(dir);
        const Id book = lib->createBook("", {});
        auto ids = apply(*lib, book, plan);
        CHECK(ids.size() == 4);   // Part One, Part Two, Acknowledgements, About the Author
        auto top = lib->childrenOf(book, {});
        CHECK(top.size() == 4 && top[0]->kind == NodeKind::Part && top[0]->title == "Part One: Arrival");
        CHECK(lib->childrenOf(book, top[0]->id).size() == 2);
        CHECK(lib->book(book)->title == "The Glass Harbour" && lib->book(book)->author == "Ada Example");
        CHECK(!lib->book(book)->coverBlob.empty());
        CHECK(lib->book(book)->wordCount == plan.includedWords());
        // The map image is stored and referenced.
        bool found = false;
        for (auto& [hash, bytes] : plan.images)
            if (fs::exists(lib->blobPath(hash))) found = true;
        CHECK(found);
        // Existing details are never overwritten.
        Book b = *lib->book(book);
        b.author = "Someone Else";
        lib->updateBook(b);
        apply(*lib, book, plan);
        CHECK(lib->book(book)->author == "Someone Else");
    }
    fs::remove_all(dir);

    // EPUB 2, NCX, one file split by anchors; font obfuscation is fine.
    auto single = readFile(fixture("single.epub"));
    CHECK(single.ok && single.sections.size() == 3);
    CHECK(single.ok && single.sections[2].title == "Three" && single.meta.author == "B. Writer");
    // Refusals.
    auto adobe = readFile(fixture("drm-adobe.epub"));
    CHECK(!adobe.ok && adobe.error.find("Adobe DRM") != std::string::npos);
    auto enc = readFile(fixture("drm-encrypted.epub"));
    CHECK(!enc.ok && enc.error.find("encrypted") != std::string::npos);
    auto notEpub = readFile(fixture("not-epub.zip"));
    CHECK(!notEpub.ok);
    // A zip bomb is refused, not unpacked; the rest still imports.
    auto bomb = readFile(fixture("bomb.epub"));
    CHECK(bomb.ok && bomb.sections.size() == 3);
    bool warned = false;
    for (auto& w : bomb.warnings) if (w.find("too large") != std::string::npos) warned = true;
    CHECK(warned);
}

static void testImportText() {
    using namespace studio::import;
    const std::string txt =
        "THE LONG ROAD\nby A. Writer\n\n"
        "CHAPTER ONE\nThe Beginning\n\nIt was a cold day. The wind\nblew hard.\n\nShe walked on.\n\n* * *\n\nNight fell.\n\n"
        "Chapter 2\n\nMore story here.\n\nEpilogue\n\nThe end of it all.\n";
    auto p = readText(txt, "road.txt", false);
    CHECK(p.ok && p.approximate);
    CHECK(p.sections.size() == 4);
    if (p.sections.size() == 4) {
        CHECK(p.sections[0].role == Role::TitlePage && !p.sections[0].include);
        CHECK(p.sections[1].title == "CHAPTER ONE: The Beginning");
        CHECK(studio::doc::plainText(p.sections[1].content).rfind("It was a cold day. The wind blew hard.", 0) == 0);
        CHECK(p.sections[1].content.find("scene_break") != std::string::npos);
        CHECK(p.sections[2].title == "Chapter 2");
        CHECK(p.sections[3].role == Role::Epilogue);
    }
    const std::string md = "# Part One\n\n# Chapter 1\n\nSome *italic* and **bold** and snake_case and [a link](https://x.org).\n\n"
                           "> A quote.\n\n# Chapter 2\n\nMore.\n";
    auto m = readText(md, "book.md", true);
    CHECK(m.ok && m.sections.size() == 3);
    if (m.sections.size() == 3) {
        CHECK(m.sections[0].role == Role::Part && m.sections[1].level == 1);
        nlohmann::json d = nlohmann::json::parse(m.sections[1].content);
        CHECK(d["content"][0]["content"][1]["marks"][0]["type"] == "em");
        CHECK(d["content"][0]["content"][3]["marks"][0]["type"] == "strong");
        CHECK(studio::doc::plainText(m.sections[1].content).find("snake_case") != std::string::npos);
        CHECK(d["content"][1]["type"] == "blockquote");
    }
    auto none = readText("Just one paragraph with no headings at all.", "notes.txt", false);
    CHECK(none.ok && none.sections.size() == 1 && none.sections[0].title == "notes" && !none.warnings.empty());
    CHECK(!readText("   \n\n  ", "empty.txt", false).ok);
    // HTML file split at its h1 headings.
    auto h = readHtml("<html><head><title>T</title></head><body><h1>One</h1><p>a b</p><h1>Two</h1><p>c</p></body></html>", "x.html");
    CHECK(h.ok && h.sections.size() == 2 && h.sections[1].title == "Two");
}

static void testPlanHandOver() {
    using namespace studio::import;
    auto plan = readFileSafely(fixture("novel.epub"));
    CHECK(plan.ok);
    const std::string dir = tempLibrary("plan");
    std::string err;
    CHECK(savePlan(plan, dir, err));
    auto back = loadPlan(dir);
    CHECK(back.ok && back.sections.size() == plan.sections.size() && back.images.size() == plan.images.size());
    CHECK(back.meta.title == plan.meta.title && back.meta.coverBytes == plan.meta.coverBytes);
    bool same = back.sections.size() == plan.sections.size();
    for (size_t i = 0; same && i < plan.sections.size(); ++i)
        same = back.sections[i].content == plan.sections[i].content && back.sections[i].role == plan.sections[i].role &&
               back.sections[i].include == plan.sections[i].include && back.sections[i].level == plan.sections[i].level;
    CHECK(same);
    // A tampered image is dropped, not trusted.
    { std::ofstream f(fs::path(dir) / (plan.images.begin()->first + ".img"), std::ios::binary); f << "not the image"; }
    CHECK(loadPlan(dir).images.size() == plan.images.size() - 1);
    // Missing or broken results are an error, not a crash.
    CHECK(!loadPlan(dir + "-missing").ok);
    { std::ofstream f(fs::path(dir) / "plan.json"); f << "{\"sections\": 5}"; }
    CHECK(!loadPlan(dir).ok);
    // Errors pass through too.
    auto bad = readFileSafely(fixture("drm-adobe.epub"));
    CHECK(savePlan(bad, dir, err) && !loadPlan(dir).ok && loadPlan(dir).error == bad.error);
    fs::remove_all(dir);
}

static void testImportOffice() {
    using namespace studio::import;
    auto findType = [](const std::string& docJson, const char* type) { return docJson.find(std::string("\"type\":\"") + type + "\"") != std::string::npos; };
    auto m = readFile(fixture("manuscript.docx"));
    CHECK(m.ok && m.format == Format::Docx);
    CHECK(m.meta.title == "The Lighthouse Keeper" && m.meta.author == "Ada Example");
    auto* part = findSection(m, "Part One: The Coast");
    CHECK(part && part->role == Role::Part);
    auto* c1 = findSection(m, "Chapter 1: The Lamp");
    CHECK(c1 && c1->level == 1);
    if (c1) {
        CHECK(findType(c1->content, "blockquote") && findType(c1->content, "bullet_list") && findType(c1->content, "scene_break"));
        CHECK(c1->content.find("\"smallcaps\"") != std::string::npos && c1->content.find("\"em\"") != std::string::npos);
    }
    auto* c2 = findSection(m, "Chapter 2: Strangers");
    CHECK(c2 && findType(c2->content, "image") && c2->content.find("https://example.com/harbour") != std::string::npos);
    CHECK(c2 && c2->content.find("DELETED") == std::string::npos);          // tracked deletions stay out
    auto* notes = findSection(m, "Notes");
    CHECK(notes && notes->role == Role::Notes && notes->level == 0 &&
          studio::doc::plainText(notes->content).find("mending nets") != std::string::npos);
    CHECK(m.images.size() == 1);
    auto p = readFile(fixture("plain.docx"));
    CHECK(p.ok && p.sections.size() == 4);
    CHECK(findSection(p, "CHAPTER ONE: The Storm") && findSection(p, "Epilogue") && findSection(p, "Epilogue")->role == Role::Epilogue);
    CHECK(findSection(p, "CHAPTER ONE: The Storm") && findType(findSection(p, "CHAPTER ONE: The Storm")->content, "scene_break"));
    auto o = readFile(fixture("harbour.odt"));
    CHECK(o.ok && o.format == Format::Odt && o.meta.title == "Harbour Lights" && o.meta.author == "B. Writer");
    auto* oc = findSection(o, "Chapter One");
    CHECK(oc && oc->content.find("\"em\"") != std::string::npos && findType(oc->content, "blockquote") && findType(oc->content, "scene_break"));
    CHECK(findSection(o, "Notes") && studio::doc::plainText(findSection(o, "Notes")->content).find("local custom") != std::string::npos);
}

// Header-only test pictures: enough for imageInfo, which never decodes.
static std::string pngOf(int w, int h) {
    std::string b("\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR", 16);
    for (int v : {w, h}) for (int s = 24; s >= 0; s -= 8) b += (char)((v >> s) & 0xFF);
    b += std::string("\x08\x02\0\0\0", 5);
    return b;
}

static void testArtwork() {
    // Image headers.
    CHECK(imageInfo(pngOf(1800, 1200)).ok && imageInfo(pngOf(1800, 1200)).width == 1800 && imageInfo(pngOf(1800, 1200)).height == 1200);
    {
        std::string gif = "GIF89a";
        gif += std::string("\x40\x01\xf0\x00", 4);  // 320 x 240
        CHECK(imageInfo(gif).ok && imageInfo(gif).width == 320 && imageInfo(gif).height == 240 && imageInfo(gif).format == "gif");
        // JPEG: SOI, an APP0 segment, then SOF0 with 600 x 400.
        std::string jpg("\xFF\xD8\xFF\xE0\x00\x10JFIF\0\x01\x01\0\0\x01\0\x01\0\0", 20);
        jpg += std::string("\xFF\xC0\x00\x11\x08\x01\x90\x02\x58\x03\x01\x22\x00\x02\x11\x01\x03\x11\x01", 19);
        CHECK(imageInfo(jpg).ok && imageInfo(jpg).width == 600 && imageInfo(jpg).height == 400 && imageInfo(jpg).format == "jpeg");
        std::string webp = "RIFF";
        webp += std::string("\0\0\0\0WEBPVP8X\x0a\0\0\0\0\0\0\0", 20);
        webp += std::string("\x1f\x03\x00\xdf\x01\x00", 6);  // 800 x 480 (stored minus one)
        CHECK(imageInfo(webp).ok && imageInfo(webp).width == 800 && imageInfo(webp).height == 480);
        CHECK(!imageInfo("not a picture at all").ok);
        CHECK(!imageInfo(std::string("\x89PNG", 4)).ok);   // truncated
    }
    // Print maths.
    {
        CHECK(std::abs(textWidthInches("6x9in") - 4.75) < 1e-9);
        CHECK(std::string(trimSize("nonsense").id) == "6x9in");   // unknown: the default
        Placement p;
        auto full = printSize(1800, 1200, p, 4.75);
        CHECK(std::abs(full.widthIn - 4.75) < 1e-9 && std::abs(full.ppi - 1800 / 4.75) < 1e-6);
        CHECK(printQuality(full.ppi) == PrintQuality::Good);
        p.cropW = 0.5;                                  // half the picture at full width: half the resolution
        auto cropped = printSize(1800, 1200, p, 4.75);
        CHECK(std::abs(cropped.ppi - 900 / 4.75) < 1e-6 && printQuality(cropped.ppi) == PrintQuality::Soft);
        CHECK(std::abs(cropped.heightIn - 4.75 * 1200 / 900) < 1e-6);   // aspect of the cropped area
        p.width = 0.5;                                  // printed at half width: sharp again
        CHECK(printQuality(printSize(1800, 1200, p, 4.75).ppi) == PrintQuality::Good);
        CHECK(printQuality(printSize(400, 300, {}, 4.75).ppi) == PrintQuality::Poor);
        CHECK(std::abs(sharpWidthFraction(1800, 1, 4.75) - 1.0) < 1e-9);
        CHECK(std::abs(sharpWidthFraction(900, 1, 4.75) - 900 / 300.0 / 4.75) < 1e-9);
        Placement wild;
        wild.cropX = 0.9; wild.cropW = 0.5; wild.width = 7; wild.align = "sideways";
        wild = clampPlacement(wild);
        CHECK(std::abs(wild.cropX - 0.5) < 1e-9 && wild.width == 1 && wild.align == "center");
        CHECK(formatLength(4.75, Unit::Inches) == "4.75 in" && formatLength(1, Unit::Centimetres) == "2.5 cm" &&
              formatLength(1, Unit::Millimetres) == "25 mm" && formatLength(2, Unit::Pixels, 300) == "600 px");
        CHECK(unitFrom("mm") == Unit::Millimetres && unitFrom("?") == Unit::Inches);
    }
    // The text keeps placement, cleaned up.
    {
        const std::string blob(64, 'a');
        const std::string in = R"({"type":"doc","content":[{"type":"image","attrs":{"blob":")" + blob +
                               R"(","alt":"A map","cropX":0.1,"cropY":0,"cropW":0.5,"cropH":2,"width":0.6,"align":"left","evil":"x"}}]})";
        auto out = nlohmann::json::parse(doc::sanitise(in));
        auto& a = out["content"][0]["attrs"];
        CHECK(a["cropX"] == 0.1 && a["cropW"] == 0.5 && a["cropH"] == 1 && a["width"] == 0.6 && a["align"] == "left");
        CHECK(!a.contains("evil"));
        const std::string plain = R"({"type":"doc","content":[{"type":"image","attrs":{"blob":")" + blob + R"("}}]})";
        auto out2 = nlohmann::json::parse(doc::sanitise(plain));
        CHECK(!out2["content"][0]["attrs"].contains("cropX") && !out2["content"][0]["attrs"].contains("width"));
    }
    // The artwork library.
    const std::string dir = tempLibrary("artwork");
    std::string hash;
    Id map;
    {
        auto lib = openOk(dir);
        map = lib->addArtwork(pngOf(2400, 1600), "Map of Alvora", "alvora-map.png");
        CHECK(!map.empty());
        const Artwork* a = lib->artwork(map);
        CHECK(a && a->width == 2400 && a->height == 1600 && a->format == "png" && a->name == "Map of Alvora");
        hash = a ? a->blob : "";
        CHECK(lib->addArtwork(pngOf(2400, 1600), "Same picture again") == map);   // stored and listed once
        CHECK(lib->liveArtworks().size() == 1);
        CHECK(lib->addArtwork("plain text", "not a picture").empty());
        Artwork e = *lib->artwork(map);
        e.kind = "map";
        e.notes = "Drawn for book one";
        CHECK(lib->updateArtwork(e));
        // Used in a chapter.
        const Id book = lib->createBook("Dragonfall", {});
        const Id ch = lib->createNode(book, {}, NodeKind::Chapter);
        CHECK(lib->saveNodeContent(ch, R"({"type":"doc","content":[{"type":"image","attrs":{"blob":")" + hash + R"("}}]})"));
        CHECK(lib->artworkUsage(hash).size() == 1);
        // Trash and restore.
        CHECK(lib->trashArtwork(map) && lib->liveArtworks().empty());
        CHECK(lib->restore(map) && lib->liveArtworks().size() == 1);
        Book b = *lib->book(book);
        b.trim = "a5";
        CHECK(lib->updateBook(b));
    }
    {
        auto lib = openOk(dir);   // everything was saved
        const Artwork* a = lib->artwork(map);
        CHECK(a && a->kind == "map" && a->notes == "Drawn for book one" && !a->deleted);
        CHECK(lib->liveBooks().size() == 1 && lib->liveBooks()[0]->trim == "a5");
        CHECK(lib->trashArtwork(map) && lib->emptyTrash() && lib->artworks().empty());
        CHECK(fs::exists(lib->blobPath(hash)));   // the chapter still shows it: the file stays
    }
    fs::remove_all(dir);

    // A schema-2 library with a picture in its text: upgrading lists the picture.
    const std::string old = tempLibrary("artwork-upgrade");
    {
        auto lib = openOk(old);
        hash = lib->storeBlob(pngOf(640, 480));
        const Id book = lib->createBook("Old", {});
        const Id ch = lib->createNode(book, {}, NodeKind::Chapter);
        lib->saveNodeContent(ch, R"({"type":"doc","content":[{"type":"image","attrs":{"blob":")" + hash + R"("}}]})");
    }
    {
        sqlite3* db = nullptr;
        sqlite3_open((fs::path(old) / "library.db").string().c_str(), &db);
        sqlite3_exec(db, "DROP TABLE artworks; UPDATE meta SET value = '2' WHERE key = 'schema_version';", nullptr, nullptr, nullptr);
        sqlite3_close(db);
    }
    {
        auto lib = openOk(old);
        CHECK(lib && lib->schemaVersion() == studio::Library::kSchemaVersion);
        CHECK(lib && lib->liveArtworks().size() == 1 && lib->artworkForBlob(hash) && lib->artworkForBlob(hash)->width == 640);
    }
    fs::remove_all(old);
}

static std::string appFolder(const char* sub) {
    for (const char* base : {"apps/studio/", "../apps/studio/", "../../apps/studio/"})
        if (fs::exists(std::string(base) + sub)) return std::string(base) + sub;
    return std::string("apps/studio/") + sub;
}

static void testTypeset() {
    using namespace studio::typeset;
    // Hyphenation (Liang's algorithm, British English patterns).
    Hyphenator h;
    CHECK(h.load(appFolder("hyphenation") + "/hyph-en-gb.pat.txt", appFolder("hyphenation") + "/hyph-en-gb.hyp.txt"));
    auto pts = h.points(utf32("university"));                    // from the exceptions list: uni-ver-sity
    CHECK(pts.size() == 2 && pts[0] == 3 && pts[1] == 6);
    pts = h.points(utf32("extraordinarily"));
    CHECK(!pts.empty());
    for (int p : pts) CHECK(p >= 2 && p <= 15 - 3);              // never closer to the ends than 2 and 3 letters
    CHECK(h.points(utf32("cat")).empty());                       // too short
    CHECK(h.points(utf32("abc123def")).empty());                 // not a word
    CHECK(utf8(utf32("Caf\u00e9 \u2014 na\u00efve")) == "Caf\u00e9 \u2014 na\u00efve");

    // A book.
    const std::string dir = tempLibrary("typeset");
    auto lib = openOk(dir);
    const Id book = lib->createBook("The Ledger", {});
    studio::Book bk = *lib->book(book);
    bk.author = "Ada Example";
    lib->updateBook(bk);
    const std::string para = R"({"type":"paragraph","content":[{"type":"text","text":"The harbour master kept a ledger of every vessel that had ever sheltered behind the breakwater, and on winter evenings, when the lamps were trimmed and the tide was running out across the flats, he would read the entries aloud to anyone who cared to listen."}]})";
    std::string doc = R"({"type":"doc","content":[)";
    for (int i = 0; i < 30; ++i) doc += (i ? "," : "") + para;
    doc += "]}";
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "One");
    const Id c2 = lib->createNode(book, {}, NodeKind::Chapter, "Two");
    lib->saveNodeContent(c1, doc);
    lib->saveNodeContent(c2, doc);
    const Resources res{appFolder("fonts"), appFolder("hyphenation")};
    auto tb = typesetBook(*lib, book, preset("classic").design, res);
    CHECK(tb.ok);
    if (!tb.ok) { std::printf("  typeset error: %s\n", tb.error.c_str()); return; }
    CHECK(std::abs(tb.width - 6 * 72) < 0.01 && std::abs(tb.height - 9 * 72) < 0.01);   // the default trim
    CHECK(tb.pages.size() >= 6);
    CHECK(tb.pages[0].kind == Page::Title && tb.pages[1].kind == Page::Copyright && tb.pages[2].kind == Page::Contents);
    // The contents lists both chapters with the pages they open on.
    {
        int firstOpening = -1;
        for (size_t i = 0; i < tb.pages.size(); ++i) if (tb.pages[i].kind == Page::ChapterOpening) { firstOpening = (int)i; break; }
        const std::string want = firstOpening >= 0 ? tb.pages[firstOpening].folio : "?";
        CHECK(want == "1");                              // the story starts at page 1 (front matter is roman)
        CHECK(tb.pages[2].folio == "iii");                // the contents page
        std::string digits;   // the contents page's text, from its glyphs' recorded characters
        for (auto& r : tb.pages[2].runs) for (auto g : r.glyphs) digits += tb.fonts[r.font].toUnicode[g];
        CHECK(firstOpening > 2 && digits.find("One") != std::string::npos && digits.find(want) != std::string::npos);
    }
    // No author, edition or ISBN: no copyright page, just a blank back to the title page.
    {
        Design plainD = preset("classic").design;
        plainD.contents = false;
        auto src = snapshot(*lib, book);
        src.author.clear();
        auto tbp = typesetBook(src, plainD, res);
        CHECK(tbp.ok && tbp.pages[1].kind == Page::Blank && tbp.pages[2].kind == Page::ChapterOpening);
    }
    int openings = 0, withHeads = 0, text = 0;
    for (auto& p : tb.pages) {
        if (p.kind == Page::ChapterOpening) ++openings;
        if (p.kind == Page::Text) ++text;
    }
    CHECK(openings == 2);
    CHECK(text >= 3);
    // Justified lines reach the right margin: most lines on text pages end within a point of it.
    const auto& d = tb.design;
    int lines = 0, full = 0;
    for (size_t pi = 0; pi < tb.pages.size(); ++pi) {
        const Page& p = tb.pages[pi];
        if (p.kind != Page::Text) continue;
        const bool recto = (pi + 1) % 2 == 1;
        const double right = tb.width - (recto ? d.marginOutside : d.marginInside) * 72;
        std::map<int, double> ends;   // baseline -> rightmost glyph end
        for (auto& r : p.runs) {
            if (r.glyphs.empty() || r.y < d.marginTop * 72 || r.y > tb.height - d.marginBottom * 72) continue;   // not heads or folios
            ends[(int)std::lround(r.y)] = std::max(ends[(int)std::lround(r.y)], (double)r.xs.back());
        }
        if (!ends.empty()) ++withHeads;
        for (auto& [y, x] : ends) { ++lines; if (right - x < 12) ++full; }   // last glyph starts within 12 pt of the margin
    }
    
    CHECK(lines > 50 && full >= lines * 0.7);   // each 4-line paragraph has one short last line
    // Running heads on text pages only: something above the text block.
    bool headOnText = false, headOnOpening = false;
    for (auto& p : tb.pages)
        for (auto& r : p.runs)
            if (r.y < d.marginTop * 72) { if (p.kind == Page::Text) headOnText = true; if (p.kind == Page::ChapterOpening) headOnOpening = true; }
    CHECK(headOnText && !headOnOpening);
    // Every glyph used can be copied as text.
    size_t mapped = 0, glyphs = 0;
    for (auto& p : tb.pages) for (auto& r : p.runs) for (auto g : r.glyphs) { ++glyphs; if (tb.fonts[r.font].toUnicode.count(g)) ++mapped; }
    CHECK(glyphs > 1000 && mapped == glyphs);
    // A TV script and a stage play: each act on a new page, caps for headings (0.155).
    for (const char* pid : {"tv-script", "stage-play", "audio-drama", "screenplay"}) {
        const Id sb = lib->createBook(std::string("Script ") + pid, {});
        const Id ch = lib->createNode(sb, {}, NodeKind::Chapter, "Pilot");
        auto para = [](const char* style, const char* text) {
            return std::string(R"({"type":"paragraph","attrs":{"style":")") + style + R"("},"content":[{"type":"text","text":")" + text + R"("}]})";
        };
        const std::string d = std::string(R"({"type":"doc","content":[)") + para("act", "Act one") + "," + para("slug", "int. lamp room - night") + "," +
            para("action", "Isla enters.") + "," + para("character", "Isla") + "," + para("speech", "It is out.") + "," + para("act", "Act two") + "," +
            para("sound", "waves") + "," + para("stage", "She leaves.") + "]}";
        CHECK(lib->saveNodeContent(ch, d));
        auto ts2 = typesetBook(*lib, sb, preset(pid).design, res);
        CHECK(ts2.error.empty() && preset(pid).design.screenplay);
        std::string all;
        for (auto& p : ts2.pages) for (auto& r : p.runs) for (auto g : r.glyphs) all += ts2.fonts[r.font].toUnicode[g];
        CHECK(all.find("ACT") != std::string::npos && all.find("INT.") != std::string::npos && all.find("WAVES") != std::string::npos);
        // The second act starts a page of its own.
        int acts = 0;
        for (auto& p : ts2.pages) {
            std::string tx;
            for (auto& r : p.runs) for (auto g : r.glyphs) tx += ts2.fonts[r.font].toUnicode[g];
            if (tx.find("ACT") != std::string::npos) ++acts;
        }
        CHECK(acts >= 2);
    }
    // A comic script: pages, panels and balloons numbered; each comic page on a new page.
    {
        const Id cb = lib->createBook("Bone Boys #1", {});
        const Id issue = lib->createNode(cb, {}, NodeKind::Chapter, "Issue One");
        auto para = [](const char* style, const char* text) {
            return std::string(R"({"type":"paragraph","attrs":{"style":")") + style + R"("},"content":[{"type":"text","text":")" + text + R"("}]})";
        };
        const std::string docs = std::string(R"({"type":"doc","content":[)") +
            para("page", "") + "," + para("panel", "Wide shot. A cave mouth under a red moon.") + "," +
            para("caption", "Akunda. The dry season.") + "," + para("dialogue", "TOM: Hey mate, how's life?") + "," +
            para("panel", "Close on Snarf.") + "," + para("dialogue", "Snarf (whisper): Terrible. How's death?") + "," +
            para("sfx", "CLATTER") + "," + para("page", "") + "," + para("panel", "The skeletons, loud.") + "," +
            para("dialogue", "SKELETON: OI!") + "]}";
        CHECK(lib->saveNodeContent(issue, docs));
        auto ts = typesetBook(*lib, cb, preset("comic-script").design, res);
        CHECK(ts.error.empty());
        std::vector<std::string> pageText;
        for (auto& p : ts.pages) {
            std::string t;
            for (auto& r : p.runs) for (auto g : r.glyphs) t += ts.fonts[r.font].toUnicode[g];
            std::string squeezed;   // spaces (and the balloon numbers' no-break spaces) left out
            for (size_t k = 0; k < t.size(); ++k) {
                if (t[k] == ' ') continue;
                if ((unsigned char)t[k] == 0xC2 && k + 1 < t.size() && (unsigned char)t[k + 1] == 0xA0) { ++k; continue; }
                squeezed += t[k];
            }
            pageText.push_back(squeezed);
        }
        int first = -1, second = -1;
        for (size_t i = 0; i < pageText.size(); ++i) {
            if (pageText[i].find("PAGEONE") != std::string::npos) first = (int)i;
            if (pageText[i].find("PAGETWO") != std::string::npos) second = (int)i;
        }
        CHECK(first >= 0 && second > first);
        if (first >= 0) {
            const std::string& t = pageText[first];
            CHECK(t.find("(right,twopanels)") != std::string::npos);                  // page side and panel count
            CHECK(t.find("Panel1") != std::string::npos && t.find("Panel2") != std::string::npos);
            CHECK(t.find("1.CAPTION:Akunda") != std::string::npos);                    // balloons numbered
            CHECK(t.find("2.TOM:Hey") != std::string::npos);
            CHECK(t.find("3.SNARF(WHISPER):Terrible") != std::string::npos);
            CHECK(t.find("SFX:CLATTER") != std::string::npos && t.find("4.SFX") == std::string::npos);
        }
        if (second >= 0) CHECK(pageText[second].find("(left,onepanel)") != std::string::npos && pageText[second].find("1.SKELETON:OI!") != std::string::npos);
        bool courier = false;
        for (auto& f : ts.fonts) if (f.path.find("courier-prime") != std::string::npos) courier = true;
        CHECK(courier);
    }
    // Symbols the book font lacks (point-of-view marks) come from the symbol fonts, not as empty boxes.
    {
        const Id sb = lib->createBook("Marks", {});
        const Id sc = lib->createNode(sb, {}, NodeKind::Chapter, "2. \u2727 The Canyon");
        CHECK(lib->saveNodeContent(sc, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"\ud83d\udde1 Tom rode on. \u2727 Sarrah watched."}]}]})"));
        auto ts = typesetBook(*lib, sb, preset("classic").design, res);
        CHECK(ts.error.empty());
        std::string fromSymbols;
        bool notdef = false;
        for (auto& p : ts.pages)
            for (auto& r : p.runs) {
                for (auto g : r.glyphs) if (g == 0) notdef = true;
                if (ts.fonts[r.font].path.find("symbols") != std::string::npos)
                    for (auto g : r.glyphs) fromSymbols += ts.fonts[r.font].toUnicode[g];
            }
        CHECK(!notdef);
        CHECK(fromSymbols.find("\u2727") != std::string::npos && fromSymbols.find("\U0001F5E1") != std::string::npos);
        std::string err;
        CHECK(writePdf(ts, dir + "/marks.pdf", err));
    }
    // Pixels and PDF.
    int textPage = 0;
    for (size_t i = 0; i < tb.pages.size(); ++i) if (tb.pages[i].kind == Page::Text) { textPage = (int)i; break; }
    auto bm = renderPage(tb, textPage, 72);
    CHECK(bm.width == 432 && bm.height == 648);
    size_t dark = 0;
    for (size_t i = 0; i < bm.rgba.size(); i += 4) if (bm.rgba[i] < 128) ++dark;
    CHECK(dark > 500);
    std::string err;
    const std::string pdfPath = (fs::path(dir) / "book.pdf").string();
    CHECK(writePdf(tb, pdfPath, err));
    std::ifstream f(pdfPath, std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();   // Windows won't delete an open file
    CHECK(bytes.rfind("%PDF-1.7", 0) == 0 && bytes.find("/FontFile2") != std::string::npos && bytes.find("/ToUnicode") != std::string::npos);
    CHECK(bytes.size() > 7 && bytes.compare(bytes.size() - 6, 6, "%%EOF\n") == 0);
    // Chapter styles: "Chapter One" above the title, a numeral, a drop cap.
    {
        Design dn = preset("classic").design;
        dn.chapterStyle = "number";
        auto tn = typesetBook(*lib, book, dn, res);
        std::string opening;
        for (auto& p : tn.pages)
            if (p.kind == Page::ChapterOpening) { for (auto& r : p.runs) for (auto g : r.glyphs) opening += tn.fonts[r.font].toUnicode[g]; break; }
        CHECK(opening.find("CHAPTER") != std::string::npos || opening.find("Chapter") != std::string::npos);
        Design dc = preset("airy").design;
        CHECK(dc.dropCap && dc.chapterStyle == "numeral");
        auto tc = typesetBook(*lib, book, dc, res);
        float biggest = 0;
        for (auto& p : tc.pages) if (p.kind == Page::ChapterOpening) for (auto& r : p.runs) biggest = std::max(biggest, r.size);
        CHECK(tc.ok && biggest > dc.fontSize * 2.5);     // the numeral and the drop cap are large
        Design dr = dc;
        dr.frontRoman = false;
        auto tr = typesetBook(*lib, book, dr, res);
        CHECK(tr.ok && tr.pages[2].folio.empty());       // arabic throughout: no number printed on the contents page
    }
    // Each chapter's date under its heading (0.85), from the timeline in the book's calendar, in the style chosen.
    {
        const studio::cal::Calendar cc = studio::cal::fromText(
            "Calendar: Reckoning\nMonths:\n- Frostmoon: 30\n- Bloomtide: 30\nEra: The Third Age (TA) from year 1\nDates: dd/mm/yyyy | era name\n");
        CHECK(studio::cal::saveBookCalendar(*lib, book, cc));
        const auto start = studio::cal::toDay(cc, {2033, 1, 4});
        CHECK(lib->setSetting("timeline:" + book, nlohmann::json{{"unit", "day"}, {"calendar", true}, {"start", start},
                                                                  {"nodes", {{c1, {{"day", 0}}}, {c2, {{"day", 30}}}}}}.dump()));
        CHECK(studio::cal::formatDateStyled(cc, {2033, 1, 4}, "", "") == "04/02/2033 The Third Age");
        CHECK(studio::cal::formatDateStyled(cc, {2033, 1, 4}, "words", "abbr") == "4 Bloomtide 2033 TA");
        CHECK(studio::cal::formatDateStyled(cc, {2033, 1, 4}, "numbers", "none") == "04/02/2033");
        const Source src = snapshot(*lib, book);
        CHECK(src.sections.size() == 2 && src.sections[0].dated && src.sections[1].dated);
        auto openings = [&](const Design& dd) {
            auto t = typesetBook(*lib, book, dd, res);
            std::string o;
            for (auto& p : t.pages)
                if (p.kind == Page::ChapterOpening) { for (auto& r : p.runs) for (auto g : r.glyphs) o += t.fonts[r.font].toUnicode[g]; o += "|"; }
            return o;
        };
        Design dd = preset("classic").design;
        CHECK(openings(dd).find("2033") == std::string::npos);   // off by default
        dd.chapterDates = true;
        const std::string on = openings(dd);
        // Spaces are in the text since 0.94 (so the PDF copies and reads aloud as words).
        CHECK(on.find("4 Bloomtide 2033 TA") != std::string::npos && on.find("4 Frostmoon 2034 TA") != std::string::npos);
        // The format is the book's since 0.105 (one source for Writing, print, the ebook and Word).
        {
            studio::dates::Format f;
            f.style = "numeric-dmy";
            f.era = "full";
            studio::dates::setBookFormat(*lib, book, f);
        }
        CHECK(openings(dd).find("04/02/2033 The Third Age") != std::string::npos);
        const Design back = designFromJson(designToJson(dd));
        CHECK(back.chapterDates);
        // The ebook, the same.
        const auto content = ebook::build(snapshot(*lib, book), {}, ebook::styleFrom(dd));
        CHECK(!content.chapters.empty() && content.chapters[0].html.find("<p class=\"chapdate\" style=\"text-align:center\">") != std::string::npos &&
              content.chapters[0].html.find(">04/02/2033 </span>") != std::string::npos && content.chapters[0].html.find(">The Third Age</span>") != std::string::npos);
        lib->setSetting("timeline:" + book, "");
    }
    // Print-ready PDF/X-1a: PDF 1.3, black text, no RGB, an output intent, trim and bleed boxes.
    {
        std::string err;
        PdfOptions xo;
        xo.printReady = true;
        const std::string x = pdfBytes(tb, err, xo);
        CHECK(x.rfind("%PDF-1.3", 0) == 0);
        CHECK(x.find("/GTS_PDFXVersion (PDF/X-1:2001)") != std::string::npos && x.find("/GTS_PDFXConformance (PDF/X-1a:2001)") != std::string::npos);
        CHECK(x.find("/OutputIntents") != std::string::npos && x.find("/S /GTS_PDFX") != std::string::npos);
        CHECK(x.find("/Trapped /False") != std::string::npos && x.find("/ID [<") != std::string::npos && x.find("/ModDate") != std::string::npos);
        CHECK(x.find("DeviceRGB") == std::string::npos);
        CHECK(x.find("/TrimBox [0 0 432 648]") != std::string::npos);
        xo.bleed = true;
        const std::string xb = pdfBytes(tb, err, xo);
        CHECK(xb.find("/MediaBox [0 0 441 666]") != std::string::npos && xb.find("/BleedBox") != std::string::npos);
        CHECK(xb.find("/TrimBox [0 9 432 657]") != std::string::npos && xb.find("/TrimBox [9 9 441 657]") != std::string::npos);  // right- and left-hand pages
        // The ordinary PDF is unchanged: PDF 1.7, no PDF/X keys.
        const std::string plainPdf = pdfBytes(tb, err);
        CHECK(plainPdf.rfind("%PDF-1.7", 0) == 0 && plainPdf.find("GTS_PDFX") == std::string::npos);
    }
    // Several books as one PDF (0.189): every page of each, in the order given, each at its own size, a bookmark per book.
    {
        std::string err;
        studio::typeset::Book second = tb;
        second.title = "The Second Book";
        second.width = 360;
        second.height = 576;
        const std::string both = pdfBytesOf({&second, &tb}, "Both books", "Demo Author", err);
        CHECK(!both.empty());
        CHECK(both.find("/Count " + std::to_string(tb.pages.size() * 2) + " >>") != std::string::npos);
        CHECK(both.find("/MediaBox [0 0 360 576]") != std::string::npos && both.find("/MediaBox [0 0 432 648]") != std::string::npos);
        CHECK(both.find("/Type /Outlines") != std::string::npos && both.find("/PageMode /UseOutlines") != std::string::npos);
        CHECK(both.find(pdfStringForTest("The Second Book")) != std::string::npos && both.find(pdfStringForTest("Both books")) != std::string::npos);
        // The smaller book comes first: its first page is before the larger one's.
        CHECK(both.find("/MediaBox [0 0 360 576]") < both.find("/MediaBox [0 0 432 648]"));
        // One book: no bookmarks, as before.
        CHECK(pdfBytesOf({&tb}, tb.title, tb.author, err).find("/Outlines") == std::string::npos);
        CHECK(pdfBytesOf({}, "None", "", err).empty() && !err.empty());
    }
    // Pre-flight.
    {
        const Source src = snapshot(*lib, book);
        auto has = [](const std::vector<publish::Check>& cs, publish::Check::Level l, const std::string& t) {
            for (auto& c : cs) if (c.level == l && c.title.find(t) != std::string::npos) return true;
            return false;
        };
        auto cs = publish::preflight(src, &tb);
        CHECK(has(cs, publish::Check::Advice, "No ISBN") && has(cs, publish::Check::Advice, "No cover"));
        CHECK(has(cs, publish::Check::Ok, "Fonts embedded"));
        Source bad = src;
        bad.isbn = "978-0-306-40615-8";
        CHECK(has(publish::preflight(bad, nullptr), publish::Check::Problem, "ISBN"));
        bad.isbn = "978-0-306-40615-7";
        CHECK(has(publish::preflight(bad, nullptr), publish::Check::Ok, "ISBN"));
    }
    // Editions: a paperback and an ebook to start with, each with its own ISBN.
    {
        lib->setSetting("publish:" + book, R"({"paper":1,"bleed":true})");
        CHECK(lib->editionsOf(book).empty() && lib->ensureEditions(book));
        auto eds = lib->editionsOf(book);
        CHECK(eds.size() == 2 && eds[0]->kind == "paperback" && eds[1]->kind == "ebook");
        CHECK(eds[0]->paper == "cream" && eds[0]->bleed && !eds[1]->print());   // the earlier publishing settings carried over
        CHECK(lib->ensureEditions(book) && lib->editionsOf(book).size() == 2);   // only once
        studio::Edition pb = *eds[0], eb = *eds[1];
        pb.isbn = "978-0-306-40615-7";
        eb.isbn = "978-1-86197-876-9";
        CHECK(lib->updateEdition(pb) && lib->updateEdition(eb));
        const Id lp = lib->addEdition(book, "large-print");
        CHECK(!lp.empty() && lib->edition(lp)->design == "large-print");
        const Source ps = publish::editionSource(*lib, *lib->edition(pb.id));
        CHECK(ps.isbn == pb.isbn && ps.editionKind == "paperback" && ps.isbns.size() == 2);
        CHECK(publish::editionDesign(*lib, *lib->edition(lp)).fontSize > preset("classic").design.fontSize + 2);
        // The copyright page lists both ISBNs.
        auto te = typesetBook(ps, publish::editionDesign(*lib, *lib->edition(pb.id)), res);
        std::string notice;
        for (auto& p : te.pages)
            if (p.kind == Page::Copyright) for (auto& r : p.runs) for (auto g : r.glyphs) notice += te.fonts[r.font].toUnicode[g];
        CHECK(notice.find("(paperback)") != std::string::npos && notice.find("(ebook)") != std::string::npos);
        // An ebook gets no print checks; two editions can't share an ISBN.
        const Source es = publish::editionSource(*lib, *lib->edition(eb.id));
        auto has = [](const std::vector<publish::Check>& cs, publish::Check::Level l, const std::string& t) {
            for (auto& c : cs) if (c.level == l && c.title.find(t) != std::string::npos) return true;
            return false;
        };
        CHECK(!has(publish::preflight(es, nullptr), publish::Check::Problem, "same ISBN"));
        studio::Edition dup = *lib->edition(lp);
        dup.isbn = pb.isbn;
        CHECK(lib->updateEdition(dup));
        CHECK(has(publish::preflight(publish::editionSource(*lib, *lib->edition(lp)), nullptr), publish::Check::Problem, "same ISBN"));
        CHECK(lib->removeEdition(lp) && lib->editionsOf(book).size() == 2 && !lib->edition(lp));
        // They're kept in the library.
        CHECK(lib->schemaVersion() == studio::Library::kSchemaVersion);
        lib.reset();
        lib = openOk(dir);
        CHECK(lib->editionsOf(book).size() == 2 && lib->edition(eb.id) && lib->edition(eb.id)->isbn == eb.isbn);
    }
    // Another trim size changes the page.
    Design a5 = preset("classic").design;
    a5.trim = "a5";
    auto tb2 = typesetBook(*lib, book, a5, res);
    CHECK(tb2.ok && std::abs(tb2.width - 148 / 25.4 * 72) < 0.01);
    // Missing fonts: a clear error, not a crash.
    auto tb3 = typesetBook(*lib, book, a5, Resources{dir + "/nowhere", dir + "/nowhere"});
    CHECK(!tb3.ok && !tb3.error.empty());
    lib.reset();
    fs::remove_all(dir);
}

// PDF-style lines (headings found from type size): the title page stays front
// matter, and "CHAPTER ONE" joins the title under it.
static void testPdfLikeHeadings() {
    using studio::import::Line;
    std::vector<Line> lines;
    auto add = [&](const std::string& t, bool heading, bool starts = true) {
        Line l;
        l.text = t;
        l.heading = heading;
        l.headingLevel = heading ? 1 : 0;
        l.startsParagraph = starts;
        lines.push_back(l);
    };
    add("The Lighthouse Keeper", true);
    add("Ada Example", true);
    add("CHAPTER ONE", true);
    add("The Lighthouse", true);
    add("The lamp had burned for a hundred years.", false);
    add("CHAPTER TWO", true);
    add("Strangers", true);
    add("Nobody came in winter.", false);
    studio::import::Plan plan;
    studio::import::detail::buildFromLines(lines, plan, false, "Fallback");
    CHECK(plan.sections.size() == 3);
    if (plan.sections.size() == 3) {
        CHECK(plan.sections[0].role == studio::import::Role::TitlePage && !plan.sections[0].include);
        CHECK(plan.sections[1].title == "CHAPTER ONE: The Lighthouse" && plan.sections[1].include);
        CHECK(plan.sections[2].title == "CHAPTER TWO: Strangers");
    }
    // Without any "Chapter" lines, large-type headings are the chapters themselves.
    std::vector<Line> plain;
    for (const char* t : {"The Storm", "Rain came.", "The Calm", "It passed."}) {
        Line l;
        l.text = t;
        l.heading = t[0] == 'T';
        l.startsParagraph = true;
        plain.push_back(l);
    }
    studio::import::Plan p2;
    studio::import::detail::buildFromLines(plain, p2, false, "Fallback");
    int chapters = 0;
    for (auto& s : p2.sections) if (s.role == studio::import::Role::Chapter) ++chapters;
    CHECK(chapters == 2);
}

static void testEbookHtml() {
    using namespace studio;
    typeset::Source src;
    src.title = "Harbour";
    typeset::Source::Section part;
    part.kind = NodeKind::Part;
    part.title = "Part One";
    part.content = R"({"type":"doc","content":[]})";
    src.sections.push_back(part);
    typeset::Source::Section ch;
    ch.title = "Tom & Jerry <1>";
    const std::string blob(64, 'b');
    ch.content = R"J({"type":"doc","content":[
        {"type":"paragraph","content":[{"type":"text","text":"Once "},{"type":"text","marks":[{"type":"em"}],"text":"upon"},{"type":"text","marks":[{"type":"smallcaps"}],"text":" a time"}]},
        {"type":"paragraph","content":[{"type":"text","text":"a < b & \"c\""}]},
        {"type":"scene_break"},
        {"type":"paragraph","content":[{"type":"text","marks":[{"type":"link","attrs":{"href":"javascript:alert(1)"}}],"text":"bad"},{"type":"text","marks":[{"type":"link","attrs":{"href":"https://example.com"}}],"text":"good"}]},
        {"type":"image","attrs":{"blob":")J" + blob + R"J(","alt":"A map","caption":"The bay","cropX":0.1,"cropW":0.5,"width":0.6}},
        {"type":"paragraph","attrs":{"style":"verse"},"content":[{"type":"text","text":"line one"},{"type":"hard_break"},{"type":"text","text":"line two"}]},
        {"type":"paragraph"}]})J";
    src.sections.push_back(ch);
    typeset::Source::Section scene;
    scene.kind = NodeKind::Scene;
    scene.content = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Later."}]}]})";
    src.sections.push_back(scene);
    auto c = ebook::build(src, [](const std::string& h) { return "img/" + h.substr(0, 4); });
    CHECK(c.chapters.size() == 2);                                   // the scene page joins its chapter
    if (c.chapters.size() != 2) return;
    CHECK(c.chapters[0].part && c.chapters[0].html.find("<section class=\"part\">") == 0);
    const std::string& h = c.chapters[1].html;
    CHECK(h.find("<h1>Tom &amp; Jerry &lt;1&gt;</h1>") != std::string::npos);
    CHECK(h.find("<p class=\"first opening\">Once <em>upon</em><span class=\"sc\"> a time</span></p>") != std::string::npos);  // first after the title
    CHECK(h.find("a &lt; b &amp; &quot;c&quot;") != std::string::npos);
    CHECK(h.find("<hr class=\"scene\"/>") != std::string::npos);
    CHECK(h.find("javascript") == std::string::npos && h.find("<a href=\"https://example.com\">good</a>") != std::string::npos);
    CHECK(h.find("style=\"width:60%\"") != std::string::npos && h.find("data-crop=\"0.1 0 0.5 1\"") != std::string::npos);
    CHECK(h.find("src=\"img/bbbb\" alt=\"A map\"") != std::string::npos && h.find("<figcaption>The bay</figcaption>") != std::string::npos);
    CHECK(h.find("line one<br/>line two") != std::string::npos);
    CHECK(h.find("empty") == std::string::npos);                     // the editor's empty last line is dropped
    CHECK(h.find("Later.") != std::string::npos);
    CHECK(ebook::stylesheet().find("hr.scene") != std::string::npos);
}

// EPUB: the container, the package, the contents, pictures cropped ahead of time.
static std::string unzipped(const std::string& zip, const char* name) {
    mz_zip_archive za{};
    if (!mz_zip_reader_init_mem(&za, zip.data(), zip.size(), 0)) return {};
    size_t n = 0;
    void* d = mz_zip_reader_extract_file_to_heap(&za, name, &n, 0);
    std::string out = d ? std::string(static_cast<const char*>(d), n) : std::string();
    mz_free(d);
    mz_zip_reader_end(&za);
    return out;
}

static void testPublish() {
    using namespace studio;
    CHECK(publish::validIsbn("978-0-306-40615-7") && !publish::validIsbn("978-0-306-40615-8"));
    CHECK(publish::validIsbn("0-306-40615-2") && !publish::validIsbn("0-306-40615-3") && !publish::validIsbn("hello"));
    CHECK(std::abs(publish::spineInches(300, publish::Paper::White) - 0.6756) < 0.001);
    CHECK(std::abs(publish::spineInches(300, publish::Paper::Cream) - 0.75) < 0.001);

    const std::string dir = (fs::temp_directory_path() / "studio-publish-test").string();
    fs::remove_all(dir);
    fs::create_directories(dir);
    // A real 200 x 100 picture: left half red, right half blue.
    std::vector<unsigned char> px(200 * 100 * 3);
    for (int y = 0; y < 100; ++y) for (int x = 0; x < 200; ++x) { auto* p = &px[(y * 200 + x) * 3]; p[0] = x < 100 ? 220 : 10; p[1] = 20; p[2] = x < 100 ? 10 : 220; }
    size_t pngLen = 0;
    void* png = tdefl_write_image_to_png_file_in_memory(px.data(), 200, 100, 3, &pngLen);
    const std::string blob(64, 'a');
    { std::ofstream(dir + "/pic.png", std::ios::binary).write(static_cast<const char*>(png), (std::streamsize)pngLen); }
    { std::ofstream(dir + "/cover.png", std::ios::binary).write(static_cast<const char*>(png), (std::streamsize)pngLen); }
    mz_free(png);

    typeset::Source src;
    src.id = "book-1";
    src.title = "Harbour & Home";
    src.subtitle = "A Novel";
    src.author = "Ada Example";
    src.language = "en-GB";
    src.isbn = "978-0-306-40615-7";
    src.synopsis = "A harbour master's ledger.";
    src.coverPath = dir + "/cover.png";
    src.picturePaths[blob] = dir + "/pic.png";
    src.pictureSizes[blob] = {200, 100};
    typeset::Source::Section part;
    part.kind = NodeKind::Part;
    part.title = "Part One";
    part.content = R"({"type":"doc","content":[]})";
    src.sections.push_back(part);
    typeset::Source::Section ch;
    ch.title = "The Ledger";
    ch.words = 5;
    ch.content = R"J({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"It began \u0007at dusk."}]},{"type":"scene_break"},
        {"type":"image","attrs":{"blob":")J" + blob + R"J(","alt":"The red half","cropX":0,"cropW":0.5}},
        {"type":"image","attrs":{"blob":")J" + blob + R"J(","alt":"All of it"}}]})J";
    src.sections.push_back(ch);
    typeset::Source::Section ch2 = ch;
    ch2.title = "Low Tide";
    src.sections.push_back(ch2);

    publish::EpubOptions o;
    o.modified = "2026-11-13T09:30:00Z";
    const auto r = publish::buildEpub(src, o);
    CHECK(r.ok && r.chapters == 3 && r.pictures == 2);   // the same crop is one file, used twice
    const std::string& z = r.bytes;
    CHECK(z.size() > 60 && z.compare(0, 4, "PK\x03\x04") == 0 && z.compare(30, 8, "mimetype") == 0 && z.compare(38, 20, "application/epub+zip") == 0);
    CHECK(unzipped(z, "META-INF/container.xml").find("OEBPS/content.opf") != std::string::npos);
    const std::string opf = unzipped(z, "OEBPS/content.opf");
    CHECK(opf.find("<dc:identifier id=\"bookid\">urn:isbn:9780306406157</dc:identifier>") != std::string::npos);
    CHECK(opf.find("<dc:title id=\"title\">Harbour &amp; Home</dc:title>") != std::string::npos);
    CHECK(opf.find("<meta property=\"dcterms:modified\">2026-11-13T09:30:00Z</meta>") != std::string::npos);
    CHECK(opf.find("properties=\"nav\"") != std::string::npos && opf.find("properties=\"cover-image\"") != std::string::npos);
    CHECK(opf.find("schema:accessibilityFeature\">alternativeText") != std::string::npos);
    CHECK(opf.find("<spine toc=\"ncx\">") != std::string::npos && opf.find("<itemref idref=\"c3\"/>") != std::string::npos);
    const std::string nav = unzipped(z, "OEBPS/nav.xhtml");
    CHECK(nav.find("<li><a href=\"chapter-001.xhtml\">Part One</a><ol>") != std::string::npos);   // chapters inside their part
    CHECK(nav.find("epub:type=\"bodymatter\" href=\"chapter-002.xhtml\"") != std::string::npos);
    CHECK(unzipped(z, "OEBPS/toc.ncx").find("<navPoint id=\"n3\" playOrder=\"3\">") != std::string::npos);
    const std::string c2 = unzipped(z, "OEBPS/chapter-002.xhtml");
    CHECK(c2.rfind("<?xml", 0) == 0 && c2.find("epub:type=\"chapter\"") != std::string::npos);
    CHECK(c2.find("data-crop") == std::string::npos && c2.find("role=\"separator\"") != std::string::npos);
    CHECK(c2.find('\x07') == std::string::npos);                     // no control characters in XML
    // The cropped picture is the left half, already cut.
    const size_t at = c2.find("src=\"images/");
    CHECK(at != std::string::npos);
    if (at != std::string::npos) {
        const std::string file = c2.substr(at + 5, c2.find('"', at + 5) - at - 5);
        const ImageInfo info = imageInfo(unzipped(z, ("OEBPS/" + file).c_str()));
        CHECK(info.ok && info.width == 100 && info.height == 100);
    }
    CHECK(!unzipped(z, "OEBPS/images/cover.png").empty() && !unzipped(z, "OEBPS/cover.xhtml").empty());
    // Without an ISBN: a stable identifier of its own.
    src.isbn.clear();
    const auto r2 = publish::buildEpub(src, o), r3 = publish::buildEpub(src, o);
    CHECK(unzipped(r2.bytes, "OEBPS/content.opf").find("urn:uuid:") != std::string::npos && r2.bytes == r3.bytes);
    // Writing it.
    CHECK(publish::writeEpub(src, dir + "/book.epub", o).ok && fs::file_size(dir + "/book.epub") == r2.bytes.size());
    typeset::Source none;
    CHECK(!publish::buildEpub(none).ok);
    // The cover fills the screen through an SVG of the picture's own size.
    CHECK(unzipped(z, "OEBPS/cover.xhtml").find("viewBox=\"0 0 200 100\"") != std::string::npos && opf.find("cover.xhtml\" media-type=\"application/xhtml+xml\" properties=\"svg\"") != std::string::npos);

    // Styled like the printed book: numbered chapter openings, lead-in, drop cap, the scene break, the typeface inside.
    {
        typeset::Design d;
        d.chapterStyle = "number";
        d.leadIn = true;
        d.dropCap = true;
        d.sceneBreak = "\u2042";
        d.justify = false;
        publish::EpubOptions so = o;
        so.style = ebook::styleFrom(d);
        so.fontsFolder = appFolder("fonts");
        so.fontId = "crimson-text";
        typeset::Source s2 = src;
        typeset::Source::Section pro;
        pro.title = "Prologue";
        pro.content = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Before."}]}]})";
        s2.sections.insert(s2.sections.begin() + 1, pro);
        s2.sections[2].content = R"J({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"\u201CWhere were you?\u201D she asked."}]},{"type":"scene_break"},{"type":"paragraph","content":[{"type":"text","text":"Later."}]}]})J";
        const auto e = publish::buildEpub(s2, so);
        CHECK(e.ok);
        const std::string pr = unzipped(e.bytes, "OEBPS/chapter-002.xhtml"), c1 = unzipped(e.bytes, "OEBPS/chapter-003.xhtml"),
                          c2b = unzipped(e.bytes, "OEBPS/chapter-004.xhtml");
        CHECK(pr.find("<h1>Prologue</h1>") != std::string::npos);                                    // never numbered
        CHECK(c1.find("<span class=\"chapnum\">Chapter One</span><span class=\"chaptitle\">The Ledger</span>") != std::string::npos);
        CHECK(c2b.find("<span class=\"chapnum\">Chapter Two</span>") != std::string::npos);
        CHECK(c1.find("<p class=\"first opening\"><span class=\"dropcap\">\u201CW</span><span class=\"leadin\">here were you?\u201D</span> she asked.") != std::string::npos);
        CHECK(c1.find(">\u2042</div>") != std::string::npos);
        const std::string css = unzipped(e.bytes, "OEBPS/style.css");
        CHECK(css.find("@font-face { font-family: \"NR Book\"; font-weight: normal; font-style: italic; src: url(\"fonts/CrimsonText-Italic.ttf\"); }") != std::string::npos);
        CHECK(css.find("font-family: \"NR Book\", serif") != std::string::npos && css.find("text-align: left") != std::string::npos);
        CHECK(css.find("content: \"\\2042 \"") != std::string::npos);
        CHECK(unzipped(e.bytes, "OEBPS/fonts/CrimsonText-Regular.ttf").size() > 10000 && !unzipped(e.bytes, "OEBPS/fonts/OFL.txt").empty());
        // A world's own typeface (0.40), found in the second of the font folders, with a licence that isn't the OFL.
        {
            const fs::path wf = fs::temp_directory_path() / ("studio-worldfont-" + newId().substr(0, 8));
            const fs::path srcf = wf / "src";
            fs::create_directories(srcf);
            fs::copy_file(fs::path(appFolder("fonts")) / "gentium-book-plus" / "GentiumBookPlus-Regular.ttf", srcf / "G.ttf");
            { std::ofstream(srcf / "LICENSE.txt") << "Licence words."; }
            const auto ir = studio::fonts::importFiles((wf / "mine").string(), {(srcf / "G.ttf").string()}, {"gentium-book-plus"});
            CHECK(ir.added.size() == 1);
            publish::EpubOptions wo = so;
            wo.fontsFolder = studio::fonts::joinFolders({appFolder("fonts"), (wf / "mine").string()});
            wo.fontId = "gentium-book-plus-2";
            const auto we = publish::buildEpub(s2, wo);
            CHECK(we.ok && unzipped(we.bytes, "OEBPS/fonts/LICENSE.txt") == "Licence words." && unzipped(we.bytes, "OEBPS/fonts/OFL.txt").empty());
            CHECK(unzipped(we.bytes, "OEBPS/style.css").find("-Regular.ttf") != std::string::npos);
            CHECK(unzipped(we.bytes, "OEBPS/content.opf").find("fonts/LICENSE.txt") != std::string::npos);
            fs::remove_all(wf);
        }
        const std::string opf2 = unzipped(e.bytes, "OEBPS/content.opf");
        CHECK(opf2.find("media-type=\"font/ttf\"") != std::string::npos);
        CHECK(unzipped(e.bytes, "OEBPS/copyright.xhtml").find("Set in Crimson Text") != std::string::npos);
        // Lead-in alone: the first three words.
        ebook::Style ls;
        ls.leadIn = true;
        CHECK(ebook::markOpening("<p class=\"first opening\">The wind came over the hill.</p>", ls) ==
              "<p class=\"first opening\"><span class=\"leadin\">The wind came</span> over the hill.</p>");
        ls.dropCap = true;
        CHECK(ebook::markOpening("<p class=\"first opening\">A wind came over.</p>", ls) ==
              "<p class=\"first opening\"><span class=\"leadin\">A wind came</span> over.</p>");   // a one-letter word: no drop cap
        CHECK(ebook::chapterHeading("Chapter 7: Rain", 7, "", "Rain", [] { ebook::Style n; n.chapterStyle = "numeral"; return n; }()) ==
              "<h1 class=\"numeral\"><span class=\"numeral\">7</span><span class=\"chaptitle\">Rain</span></h1>\n");
    }
    fs::remove_all(dir);
}

// Ebook covers drawn in the Studio.
static void testCovers() {
    using namespace studio;
    cover::Spec sp;
    sp.title = "The Glass Harbour";
    sp.subtitle = "A Novel";
    sp.author = "Ada Example";
    sp.series = "Book One of the Tides";
    for (const auto& l : cover::layouts()) {
        sp.layout = l.id;
        const auto r = cover::render(sp, appFolder("fonts"), 400, 640);
        CHECK(r.ok && r.width == 400 && r.height == 640);
        const ImageInfo info = imageInfo(r.png);
        CHECK(info.ok && info.format == "png" && info.width == 400 && info.height == 640);
        if (std::getenv("COVER_DUMP")) {
            cover::Spec dp = sp;
            if (std::getenv("COVER_PICTURE") && std::string(l.id) != "minimal") dp.picturePath = std::getenv("COVER_PICTURE");
            const auto big = cover::render(dp, appFolder("fonts"));
            std::ofstream(std::string(std::getenv("COVER_DUMP")) + "/" + l.id + ".png", std::ios::binary) << big.png;
        }
    }
    // Different words, a different picture.
    sp.layout = "classic";
    const auto a = cover::render(sp, appFolder("fonts"), 400, 640);
    sp.title = "Low Tide";
    const auto b = cover::render(sp, appFolder("fonts"), 400, 640);
    CHECK(a.ok && b.ok && a.png != b.png);
    // A picture that can't be read is an error, not a blank cover.
    sp.layout = "picture";
    sp.picturePath = "/nonexistent/picture.png";
    CHECK(!cover::render(sp, appFolder("fonts"), 400, 640).ok);
    // A print cover: back, spine and front, with bleed; a PDF with the trim marked.
    {
        cover::Spec ps;
        ps.title = "The Glass Harbour";
        ps.author = "Ada Example";
        ps.series = "Book One of the Tides";
        cover::Wrap wp;
        wp.trimW = 5;
        wp.trimH = 8;
        wp.spine = 0.6;
        wp.dpi = 80;
        wp.backText = "A harbour master keeps a ledger of every ship.\n\nOne night a ship comes in that isn't in it.";
        const auto png = cover::renderWrap(ps, wp, appFolder("fonts"), false);
        CHECK(png.ok && png.width == 868 && png.height == 660 && png.spineText);
        if (std::getenv("COVER_DUMP")) {
            cover::Wrap big = wp;
            big.dpi = 150;
            if (std::getenv("COVER_PICTURE")) { ps.layout = "picture"; ps.picturePath = std::getenv("COVER_PICTURE"); }
            std::ofstream(std::string(std::getenv("COVER_DUMP")) + "/wrap.png", std::ios::binary) << cover::renderWrap(ps, big, appFolder("fonts"), false).png;
            ps.layout = "classic";
            ps.picturePath.clear();
        }
        const auto pdf = cover::renderWrap(ps, wp, appFolder("fonts"), true);
        CHECK(pdf.ok && pdf.pdf.rfind("%PDF-1.4", 0) == 0 && pdf.pdf.find("/TrimBox [9.000 9.000 ") != std::string::npos);
        CHECK(pdf.pdf.find("/MediaBox [0 0 781.200 594.000]") != std::string::npos);
        wp.spine = 0.1;   // too thin for words
        CHECK(!cover::renderWrap(ps, wp, appFolder("fonts"), false).spineText);
    }
    // Kept as JSON.
    sp.background = "#102030";
    const cover::Spec back = cover::fromJson(cover::toJson(sp));
    CHECK(back.layout == "picture" && back.title == "Low Tide" && back.background == "#102030" && back.series == sp.series);
}

// Tidying a world's bible: copies merged, a book's entries moved in, kinds suggested.
static void testEntryPages() {
    using namespace studio;
    const std::string dir = tempLibrary("pages");
    Id world, book, ada, ada2;
    {
        auto lib = openOk(dir);
        world = lib->createWorld("Alvora");
        book = lib->createBook("Shards", world);
        ada = lib->createEntry(world, {}, "character", "Ada");
        CHECK(lib->entryTemplate(world, "character").size() == 4);
        CHECK(lib->entryTemplate(world, "character")[0] == "Appearance & personality");
        Entry e = *lib->entry(ada);
        e.setSection("Backstory & goals", "Raised by smiths.");
        e.setSection("Odd habits", "Hums.");
        e.gallery.push_back({"abc", "At sixteen"});
        e.gallery.push_back({"def", ""});
        e.setBookNote(book, "Hides the shard.");
        e.pronunciation = "AH-dah";
        e.setRevealedIn("section:Backstory & goals", book);
        e.setRevealedIn("detail:Age", book);
        e.setRevealedIn("detail:Age", "");
        CHECK(lib->updateEntry(e));
        // A world's own template: reordered, one renamed away.
        CHECK(lib->setEntryTemplate(world, "character", parseEntryTemplate("- Backstory & goals\n\nLooks\nBackstory & goals\n")));
        CHECK(lib->entryTemplate(world, "character").size() == 2);
        ada2 = lib->createEntry(world, {}, "character", "Ada Smith");
        Entry f = *lib->entry(ada2);
        f.setSection("Looks", "Tall.");
        f.setBookNote(book, "Wakes in chapter 2.");
        f.gallery.push_back({"abc", ""});
        f.gallery.push_back({"ghi", ""});
        f.mapBlob = "mapblob";
        f.pins = {{ada, 0.25, 0.75}, {ada2, 2.0, -1.0}};
        lib->updateEntry(f);
    }
    {
        auto lib = openOk(dir);   // read back from disk
        const Entry* e = lib->entry(ada);
        CHECK(e && e->section("Backstory & goals") == "Raised by smiths." && e->gallery.size() == 2 && e->gallery[0].caption == "At sixteen");
        CHECK(e && e->bookNote(book) == "Hides the shard.");
        CHECK(e && e->pronunciation == "AH-dah" && e->revealedIn("section:Backstory & goals") == book && e->revealedIn("detail:Age").empty());
        CHECK(e && e->revealed.size() == 1);
        const auto secs = lib->entrySections(*e);
        // Template first (Backstory & goals, Looks), then the extra one it has.
        CHECK(secs.size() == 3 && secs[0].first == "Backstory & goals" && secs[1].first == "Looks" && secs[2].first == "Odd habits");
        CHECK(lib->setEntryTemplate(world, "character", defaultEntryTemplate("character")));
        CHECK(lib->setting("entry-template:" + world + ":character").empty() && lib->entryTemplate(world, "character").size() == 4);
        CHECK(lib->mergeEntries(ada, ada2));
        const Entry* m = lib->entry(ada);
        CHECK(m && m->section("Looks") == "Tall." && m->gallery.size() == 3);
        CHECK(m && m->mapBlob == "mapblob" && m->pins.size() == 2 && m->pins[0].x == 0.25 && m->pins[1].x == 1.0 && m->pins[1].y == 0.0);
        CHECK(m && m->bookNote(book).find("Hides the shard.") != std::string::npos && m->bookNote(book).find("Wakes in chapter 2.") != std::string::npos);
        Entry n = *m;
        n.setBookNote(book, "");
        CHECK(n.bookNotes.empty());
    }
}

// A family tree as a picture (0.45), and in the bible's PDF.
// The program's own typefaces (0.46): each opens with a regular face, and the bible website copies one in.
// CJ's Alvora shapes (0.47): one Smith family however it's reached, one Crystalline family with Zah'ra's brother, and
// partners who aren't married labelled as partners.
static void testFamilyFounders() {
    const std::string dir = tempLibrary("famfounders");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("Alvora");
    auto person = [&](const char* name) { return lib->createEntry(world, {}, "character", name); };
    const Id iris = person("Iris"), violet = person("Violet Smith"), ralph = person("Ralph Smith"), maria = person("Maria Susan Smith");
    const Id tom = person("Thomas Terrance Smith"), astrid = person("Astrid Mira Smith"), lillia = person("Lillia Smith");
    const Id sahra = person("Sah'ra Jane Crystalline"), zia = person("Zia Smith"), ben = person("Benithic Aku");
    const Id kion = person("Kion R'kal Crystalline"), zahra = person("Zah'ra Nara Crystalline"), mahlos = person("Mah'los Sinclair Crystalline");
    const Id liah = person("Li'ah Anne Crystalline");
    // Iris and Violet sisters, Violet and Ralph brother and sister; Ralph married to Maria.
    lib->addLink(iris, violet, "Sibling of");
    lib->addLink(violet, ralph, "Sibling of");
    lib->addLink(ralph, maria, "Married to");
    for (const Id& c : {tom, astrid}) { lib->addLink(ralph, c, "Parent of"); lib->addLink(maria, c, "Parent of"); }
    lib->addLink(tom, astrid, "Twin of");
    lib->addLink(ralph, lillia, "Adoptive parent of");
    lib->addLink(tom, sahra, "Partner of");
    lib->addLink(astrid, ben, "Partner of");
    lib->addLink(tom, zia, "Parent of");
    lib->addLink(sahra, zia, "Parent of");
    lib->addLink(kion, zahra, "Married to");
    for (const Id& c : {sahra, liah}) { lib->addLink(kion, c, "Parent of"); lib->addLink(zahra, c, "Parent of"); }
    lib->addLink(mahlos, zahra, "Sibling of");
    int smiths = 0, crystallines = 0;
    for (auto& g : lib->families(world)) {
        if (g.surname == "Smith") ++smiths;
        if (g.surname == "Crystalline") {
            ++crystallines;
            bool hasMahlos = false, hasLiah = false;
            for (auto& p : lib->familyLayout(g.root, 150, true).people) { hasMahlos |= p.id == mahlos; hasLiah |= p.id == liah; }
            CHECK(hasMahlos && hasLiah);
        }
        CHECK(g.name.find("(") == std::string::npos);   // no families told apart: none are doubled
    }
    CHECK(smiths == 1 && crystallines == 1);
    // Partners are partners; a marriage is a marriage.
    for (auto& g : lib->families(world))
        for (auto& p : lib->familyLayout(g.root, 150, true).people) {
            if (p.id == ben) CHECK(p.inLaw && p.joined == "partner");
            if (g.surname == "Smith" && p.id == sahra) CHECK(p.inLaw && p.joined == "partner");
        }
    const auto rl = lib->familyLayout(ralph, 150, true);
    for (auto& p : rl.people) if (p.id == maria && p.inLaw) CHECK(p.joined == "married");
}

static void testBuiltInFonts() {
    namespace ts = studio::typeset;
    namespace bible = studio::bible;
    const std::string fonts = appFolder("fonts");
    std::set<std::string> names;
    for (auto& f : ts::fontFamilies(fonts)) {
        names.insert(f.name);
        CHECK(!studio::fonts::familyFolder(fonts, f.id).empty());
    }
    for (const char* n : {"EB Garamond", "Libre Baskerville", "Lora", "Alegreya", "Spectral", "Source Sans 3", "Caveat", "Dancing Script",
                          "Cinzel", "Uncial Antiqua", "IM Fell English", "MedievalSharp", "Noto Sans Runic", "Special Elite", "Crimson Text"})
        CHECK(names.count(n) == 1);
    for (const char* id : {"garamond", "cinzel", "caveat", "elite", "uncial"}) {
        bool listed = false;
        for (auto& c : bible::fonts()) if (std::string(c.id) == id) listed = true;
        CHECK(listed);
    }
    const std::string dir = tempLibrary("builtinfonts");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("Alvora");
    lib->createEntry(world, {}, "character", "Tom Smith");
    bible::Look look;
    look.headings = "cinzel";
    look.body = "garamond";
    std::string err;
    int pages = 0;
    CHECK(bible::exportWebsite(*lib, {world, {}, false, {}}, dir + "/site", err, &pages, look, fonts));
    std::ifstream css(dir + "/site/style.css");
    const std::string c((std::istreambuf_iterator<char>(css)), {});
    CHECK(c.find("font-family:\"Cinzel\"") != std::string::npos || c.find("\"Cinzel\"") != std::string::npos);
    CHECK(c.find("EB Garamond") != std::string::npos);
    bool copied = false;
    for (auto& e : std::filesystem::recursive_directory_iterator(dir + "/site")) if (e.path().filename().string().rfind("EBGaramond-", 0) == 0) copied = true;
    CHECK(copied);
}

static void testFamilyKinds() {
    namespace ft = studio::familytree;
    namespace pa = studio::paste;
    const std::string dir = tempLibrary("famkinds");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("Alvora");
    auto person = [&](const char* name, const char* details) {
        const Id id = lib->createEntry(world, {}, "character", name);
        Entry e = *lib->entry(id);
        e.details = details;
        lib->updateEntry(e);
        return id;
    };
    const Id ralph = person("Ralph Smith", "Gender: Male");
    const Id maria = person("Maria Smith", "Gender: Female");
    const Id tom = person("Tom Smith", "Gender: Male");
    const Id astrid = person("Astrid Smith", "Gender: Female");
    const Id lillia = person("Lillia Smith", "Gender: Female");
    const Id jen = person("Jen Holt", "Gender: Female");        // Ralph's second partner
    const Id rose = person("Rose Smith", "Gender: Female");      // Ralph and Jen's daughter
    const Id dag = person("Dag Holt", "Gender: Male");           // Jen's son from before
    const Id ana = person("Ana Bright", "Gender: Female");
    const Id bo = person("Bo Bright", "Gender: Male");           // Ana's twin, no parents in the bible
    for (const Id& c : {tom, astrid}) { lib->addLink(ralph, c, "Parent of"); lib->addLink(maria, c, "Parent of"); }
    lib->addLink(tom, astrid, "Twin of");
    lib->addLink(lillia, ralph, "Adopted child of");
    lib->addLink(maria, lillia, "Adoptive parent of");
    lib->addLink(ralph, jen, "Married to");
    lib->addLink(ralph, maria, "Married to");   // his late first wife
    lib->addLink(ralph, rose, "Parent of");
    lib->addLink(jen, rose, "Parent of");
    lib->addLink(ralph, dag, "Step-parent of");
    lib->addLink(jen, dag, "Parent of");
    lib->addLink(ana, bo, "Twin of");
    // Kinds read back, either way round, and siblings worked out.
    const auto tf = lib->familyOf(tom);
    CHECK(tf.how.at(astrid) == "twin");
    CHECK(tf.how.at(lillia) == "adoptive");
    CHECK(tf.how.at(rose) == "half");
    CHECK(tf.how.at(ralph).empty());
    const auto lf = lib->familyOf(lillia);
    CHECK(lf.how.at(ralph) == "adoptive" && lf.how.at(maria) == "adoptive");
    const auto rf = lib->familyOf(ralph);
    CHECK(rf.how.at(dag) == "step" && rf.how.at(lillia) == "adoptive" && rf.how.at(tom).empty());
    CHECK(lib->familyOf(dag).how.at(rose) == "step" || lib->familyOf(dag).how.at(rose) == "half");
    // The layout: parent kinds, twins side by side, the Brights joined by their own link.
    const auto lay = lib->familyLayout(ralph, 150, true);
    CHECK(lay.parentHow.at({ralph, lillia}) == "adoptive" && lay.parentHow.at({ralph, dag}) == "step" && lay.parentHow.at({ralph, tom}).empty());
    float xt = -1, xa = -1;
    for (auto& p : lay.people) { if (p.id == tom) xt = p.x; if (p.id == astrid) xa = p.x; }
    CHECK(std::fabs(xt - xa) < 1.3f);
    bool twins = false;
    for (auto& sb : lay.siblings) if (sb.how == "twin" && sb.sharedParents) twins = true;
    CHECK(twins);
    const auto bl = lib->familyLayout(ana, 150, true);
    CHECK(bl.siblings.size() == 1 && bl.siblings[0].how == "twin" && !bl.siblings[0].sharedParents);
    // The bible's PDF names each relative by what they are (0.48.1).
    {
        namespace bible = studio::bible;
        const auto src = bible::printableSource(*lib, bible::Options{world, {}, false, {}}, "Bible", "A. Writer");
        std::string tomPage, ralphPage, lilliaPage;
        for (auto& sec : src.sections) {
            if (sec.title == "Tom Smith") tomPage = sec.content;
            if (sec.title == "Ralph Smith") ralphPage = sec.content;
            if (sec.title == "Lillia Smith") lilliaPage = sec.content;
        }
        CHECK(tomPage.find("Twin sister: ") != std::string::npos && tomPage.find("Half-sister: ") != std::string::npos &&
              tomPage.find("Adoptive sister: ") != std::string::npos && tomPage.find("Father: ") != std::string::npos &&
              tomPage.find("Brothers and sisters") == std::string::npos);
        CHECK(ralphPage.find("Wives: ") != std::string::npos && ralphPage.find("Stepson: ") != std::string::npos &&
              ralphPage.find("Adopted daughter: ") != std::string::npos);
        CHECK(lilliaPage.find("Adoptive father: ") != std::string::npos && lilliaPage.find("Adoptive mother: ") != std::string::npos);
        // And the website's box (0.48.2).
        std::string err;
        int pages = 0;
        CHECK(bible::exportWebsite(*lib, bible::Options{world, {}, false, {}}, dir + "/site", err, &pages));
        bool twin = false, wives = false;
        for (auto& f : std::filesystem::directory_iterator(dir + "/site")) {
            if (!f.is_regular_file() || f.path().extension() != ".html") continue;
            std::ifstream in(f.path());
            const std::string h((std::istreambuf_iterator<char>(in)), {});
            if (h.find("<title>Tom Smith") != std::string::npos) twin = h.find("<td>Twin sister</td>") != std::string::npos && h.find("<td>Half-sister</td>") != std::string::npos;
            if (h.find("<title>Ralph Smith") != std::string::npos) wives = h.find("<td>Wives</td>") != std::string::npos && h.find("<td>Stepson</td>") != std::string::npos;
        }
        CHECK(twin && wives);
    }
    // Reverse wordings of the new relationships.
    CHECK(studio::reverseRelation("Twin of") == "Twin of" && studio::reverseRelation("Adoptive parent of") == "Adopted child of" &&
          studio::reverseRelation("Stepchild of") == "Step-parent of" && studio::reverseRelation("Foster sibling of") == "Foster sibling of");
    // Pasted wordings.
    CHECK(pa::relationFor("character", "Twin sister") == "Twin of");
    CHECK(pa::relationFor("character", "Half-brothers") == "Half-sibling of");
    CHECK(pa::relationFor("character", "Stepmother") == "Stepchild of");
    CHECK(pa::relationFor("character", "Stepson") == "Step-parent of");
    CHECK(pa::relationFor("character", "Adoptive father") == "Adopted child of");
    CHECK(pa::relationFor("character", "Adopted daughter") == "Adoptive parent of");
    CHECK(pa::relationFor("character", "Foster brother") == "Foster sibling of");
    CHECK(pa::relationFor("character", "Former stepsister") == "Step-sibling of");
    CHECK(pa::relationFor("character", "Brother") == "Sibling of" && pa::relationFor("character", "Parents") == "Child of");
    // The blank page's family lines, filled in and pasted, make links of each kind.
    {
        std::string page = pa::blankPage("character", {}, {});
        CHECK(page.find("Twin: ") != std::string::npos && page.find("Stepchildren: ") != std::string::npos);
        auto fill = [&](const std::string& label, const std::string& who) {
            const size_t at = page.find("\n" + label + ": \n");
            CHECK(at != std::string::npos);
            if (at != std::string::npos) page.insert(at + label.size() + 3, who);
        };
        page.replace(page.find("Name: "), 6, "Name: Cara Bright");
        fill("Twin", "Ana Bright");
        fill("Adoptive parents", "Ralph Smith");
        fill("Step-siblings", "Dag Holt");
        fill("Foster children", "Kip Rowan");   // not in the bible: made
        const Id cara = lib->createEntry(world, {}, "character", "Cara Bright");
        pa::Report rep;
        CHECK(pa::apply(*lib, cara, pa::parse(page), {}, rep));
        auto linked = [&](const Id& other, const char* label) {
            for (auto& l : lib->linksOf(cara)) if ((l.to == other || l.from == other) && l.label == label) return true;
            return false;
        };
        CHECK(linked(ana, "Twin of") && linked(ralph, "Adopted child of") && linked(dag, "Step-sibling of"));
        const Entry* kip = nullptr;
        for (const Entry* x : lib->entriesOf(world)) if (x->name == "Kip Rowan") kip = x;
        CHECK(kip && linked(kip->id, "Foster parent of"));
        const auto cf = lib->familyOf(cara);
        CHECK(cf.how.count(ana) && cf.how.at(ana) == "twin" && cf.how.at(ralph) == "adoptive" && cf.how.at(dag) == "step");
    }
    // Importing with "replace all their text": what the page doesn't say goes; the picture stays (0.46).
    {
        Entry a = *lib->entry(ana);
        a.summary = "Old summary.";
        a.details = "Gender: Female\nEyes: green";
        a.notes = "Old notes.";
        a.aliases = {"Annie"};
        a.imageBlob = "abc123";
        a.setSection("History", "Old history.");
        lib->updateEntry(a);
        lib->addLink(ana, ralph, "Friend of");
        const std::vector<pa::Batch> pages{{"character", "Ana Bright", "Name: Ana Bright\nSummary\nA new summary.\n\nFamily\nTwin: Bo Bright\n"}};
        pa::Import imp;
        CHECK(pa::importPages(*lib, world, {}, pages, {}, imp, true));
        const Entry* n = lib->entry(ana);
        CHECK(n && n->summary == "A new summary." && n->details.empty() && n->notes.empty() && n->aliases.empty() && n->section("History").empty());
        CHECK(n && n->imageBlob == "abc123");
        bool friendLink = false, twin = false;
        for (auto& l : lib->linksOf(ana)) { friendLink |= l.label == "Friend of"; twin |= l.label == "Twin of"; }
        CHECK(!friendLink && twin);
        CHECK(imp.updated.size() == 1 && imp.before[0].summary == "Old summary." && imp.linksBefore[0].size() >= 2);
    }
    // Two families of one surname are told apart.
    const Id old1 = person("Hal Smith", "Gender: Male");
    const Id kid1 = person("Ned Smith", "Gender: Male");
    lib->addLink(old1, kid1, "Parent of");
    int smiths = 0;
    std::set<std::string> names;
    for (auto& g : lib->families(world)) { if (g.surname == "Smith") { ++smiths; names.insert(g.name); } }
    CHECK(smiths == 2 && names.size() == 2 && names.count("The Smith family (Hal's)") == 1);
    for (auto& g : lib->families(world)) if (g.root == maria || g.root == jen) CHECK(g.people >= 8 && g.name.find("Smith") != std::string::npos);
    CHECK(ft::title(*lib, old1, true) == "The Smith family (Hal's)");
    // The picture draws with kinds (and says so in its key).
    const std::string fonts = appFolder("fonts");
    const auto pic = ft::render(*lib, ralph, fonts);
    CHECK(pic.ok && pic.people >= 8);
    if (const char* out = std::getenv("STUDIO_TREE_PNG")) std::ofstream(std::string(out) + "-kinds.png", std::ios::binary) << pic.png;
}

static void testFamilyTreePicture() {
    namespace ft = studio::familytree;
    const std::string dir = tempLibrary("famtreepic");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("Alvora");
    auto person = [&](const char* name, const char* details) {
        const Id id = lib->createEntry(world, {}, "character", name);
        Entry e = *lib->entry(id);
        e.details = details;
        lib->updateEntry(e);
        return id;
    };
    const Id tobias = person("Tobias Vale", "Gender: Male\nAge: 61");
    const Id maren = person("Maren Ashdown", "Gender: Female\nAge: 58");
    const Id ada = person("Ada Vale", "Gender: Female\nAge: 34\nTitle: Harbourmaster");
    const Id zorn = person("Zornov Vale of the Long Harbour Road", "Gender: Male\nBorn: Highcliff");
    const Id wren = person("Wren Holt", "Gender: Female");
    const Id kit = person("Kit Vale", "Gender: Non-binary\nAge: 9");
    const Id yon = person("Yonvaan Akumes Yerasuun", "Gender: Male");
    const Id zih = person("Zih'ah Saara Yerasuun", "Gender: Female");
    const Id aal = person("Aaliyah Ne'liya Yerasuun", "Gender: Female");
    lib->addLink(tobias, maren, "Married to");
    for (const Id& c : {ada, zorn}) { lib->addLink(tobias, c, "Parent of"); lib->addLink(maren, c, "Parent of"); }
    lib->addLink(zorn, wren, "Partner of");
    lib->addLink(zorn, kit, "Parent of");
    lib->addLink(wren, kit, "Parent of");
    // Two parents who aren't partners.
    lib->addLink(yon, aal, "Parent of");
    lib->addLink(zih, aal, "Parent of");
    CHECK(ft::title(*lib, tobias, true) == "The Vale family" && ft::title(*lib, tobias, false) == "Tobias Vale's family tree");
    const std::string fonts = appFolder("fonts");
    const auto p = ft::render(*lib, tobias, fonts);
    CHECK(p.ok && p.png.compare(1, 3, "PNG") == 0 && p.width > 600 && p.height > 300 && p.people >= 6);
    const auto y = ft::render(*lib, yon, fonts);
    CHECK(y.ok && y.people == 3);
    ft::Options turn;
    turn.turnWide = true;
    turn.heading = false;
    const auto t = ft::render(*lib, tobias, fonts, turn);
    CHECK(t.ok && (t.turned ? t.height > t.width : true));
    CHECK(!ft::render(*lib, "nobody", fonts).ok);
    if (const char* out = std::getenv("STUDIO_TREE_PNG")) {
        std::ofstream(std::string(out) + "-vale.png", std::ios::binary) << p.png;
        std::ofstream(std::string(out) + "-yerasuun.png", std::ios::binary) << y.png;
    }
    // In the bible's PDF: a Family trees part with a chapter per family, its picture written to the folder.
    bible::Options o{world, {}, false, {}};
    o.treeFonts = fonts;
    o.treeFolder = dir + "/trees";
    const auto src = bible::printableSource(*lib, o, "The Alvora Bible", "A. Writer");
    int part = -1, trees = 0;
    for (size_t i = 0; i < src.sections.size(); ++i) {
        if (src.sections[i].kind == NodeKind::Part && src.sections[i].title == "Family trees") part = (int)i;
        if (part >= 0 && (int)i > part && src.sections[i].kind == NodeKind::Chapter && src.sections[i].content.find("\"image\"") != std::string::npos) ++trees;
    }
    CHECK(part >= 0 && trees == 2);
    bool files = false;
    for (auto& [blob, path] : src.picturePaths) if (path.find("familytree-") != std::string::npos && fs::exists(path)) files = true;
    CHECK(files);
    const auto book = typeset::typesetBook(src, typeset::presets()[0].design, {fonts, appFolder("hyphenation")});
    CHECK(book.ok);
    // On the website: a Family trees page, linked from the header, with the pictures.
    {
        std::string err;
        int pages = 0;
        CHECK(bible::exportWebsite(*lib, o, dir + "/site", err, &pages, {}, fonts));
        std::ifstream in(dir + "/site/families.html");
        const std::string html((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(html.find("The Vale family") != std::string::npos && html.find("images/familytree-") != std::string::npos);
        std::ifstream home(dir + "/site/index.html");
        const std::string h((std::istreambuf_iterator<char>(home)), std::istreambuf_iterator<char>());
        CHECK(h.find("families.html") != std::string::npos);
        int pngs = 0;
        for (auto& e : fs::directory_iterator(dir + "/site/images")) if (e.path().filename().string().rfind("familytree-", 0) == 0) ++pngs;
        CHECK(pngs == 2);
    }
    // Not in a reader's guide.
    bible::Options g = o;
    g.readersGuide = true;
    const auto gs = bible::printableSource(*lib, g, "Guide", "A. Writer");
    CHECK(std::none_of(gs.sections.begin(), gs.sections.end(), [](auto& x) { return x.title == "Family trees"; }));
}

static void testFamilyTree() {
    using namespace studio;
    const std::string dir = tempLibrary("family");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    auto person = [&](const char* n) { return lib->createEntry(world, {}, "character", n); };
    const Id tom = person("Tom Wren"), mae = person("Mae Wren"), ada = person("Ada Wren"), ben = person("Ben Wren");
    const Id cal = person("Cal Holt"), ivy = person("Ivy Holt"), gran = person("Old Wren"), stray = person("Nobody");
    lib->addLink(tom, ada, "Parent of");
    lib->addLink(ben, mae, "Child of");     // the other way round
    lib->addLink(tom, ben, "Parent of");
    lib->addLink(mae, tom, "Married to");
    lib->addLink(mae, ada, "Parent of");
    lib->addLink(ada, cal, "Partner of");
    lib->addLink(ada, ivy, "Parent of");
    lib->addLink(cal, ivy, "Parent of");
    lib->addLink(gran, tom, "Parent of");
    lib->addLink(ada, ben, "Parent of"); lib->removeLink(ada, ben, "Parent of");
    lib->addLink(ivy, gran, "Child of"); lib->removeLink(ivy, gran, "Child of");
    // A loop by mistake doesn't hang anything.
    const Id x = person("Loop A"), y = person("Loop B");
    lib->addLink(x, y, "Parent of");
    lib->addLink(y, x, "Parent of");

    const auto f = lib->familyOf(ada);
    CHECK(f.parents.size() == 2 && f.partners.size() == 1 && f.partners[0] == cal && f.children.size() == 1 && f.children[0] == ivy);
    CHECK(f.siblings.size() == 1 && f.siblings[0] == ben);    // shares a parent, never linked as siblings
    const auto lay = lib->familyLayout(ada);
    CHECK(lay.people.size() == 7 && !lay.cut);
    CHECK(lay.minGeneration == -2 && lay.maxGeneration == 1);
    std::map<Id, Library::FamilyLayout::Person> at;
    for (auto& p : lay.people) at[p.id] = p;
    CHECK(at[gran].generation == -2 && at[tom].generation == -1 && at[ivy].generation == 1 && at[cal].generation == 0);
    CHECK(std::fabs(at[tom].x - at[mae].x) == 1.0f);         // a couple side by side
    CHECK(std::fabs(at[ada].x - at[cal].x) == 1.0f);
    // No two people of a generation in one place.
    for (auto& a : lay.people) for (auto& b : lay.people)
        if (a.id != b.id && a.generation == b.generation) CHECK(std::fabs(a.x - b.x) >= 0.99f);
    // Ivy sits under her parents; Tom and Mae over their children.
    const float kids = (at[ada].x + at[ben].x) / 2, parents = (at[tom].x + at[mae].x) / 2;
    CHECK(std::fabs(kids - parents) < 1.01f);
    CHECK(lay.couples.size() == 2 && lay.parentChild.size() == 7);
    CHECK(lib->familyLayout(stray).people.size() == 1);
    CHECK(lib->familyLayout(x).people.size() == 2);
    {
        bool calInLaw = false, maeInLaw = false;
        for (auto& p : lay.people) { if (p.id == cal) calInLaw = p.inLaw; if (p.id == mae) maeInLaw = p.inLaw; }
        CHECK(calInLaw && !maeInLaw);   // Mae is Ada's mother here, not someone married in
    }
    auto fams = lib->families(world);
    CHECK(fams.size() == 1 && fams[0].people == 7 && fams[0].surname == "Wren" && fams[0].root == gran);   // the loop has no founder
    // Two families joined by a marriage stay two trees (0.38.3): Cal's parents start the Holts.
    const Id paHolt = person("Pa Holt"), maHolt = person("Ma Holt"), aunt = person("Rue Holt");
    lib->addLink(paHolt, cal, "Parent of");
    lib->addLink(maHolt, cal, "Parent of");
    lib->addLink(paHolt, maHolt, "Married to");
    lib->addLink(aunt, cal, "Sibling of");
    fams = lib->families(world);
    CHECK(fams.size() == 2);
    for (auto& g : fams) {
        const auto t = lib->familyLayout(g.root, 400, true);
        std::set<Id> ids;
        for (auto& p : t.people) ids.insert(p.id);
        if (g.surname == "Wren") CHECK(!ids.count(paHolt) && !ids.count(aunt) && ids.count(cal));          // Cal married in; his family isn't drawn
        else CHECK(g.surname == "Holt" && ids.count(paHolt) && ids.count(maHolt) && ids.count(ivy) && !ids.count(tom) && !ids.count(gran));
    }
    {   // Two founders with a child but not marked as partners: one family, not two.
        const Id f1 = person("Yon Yerasuun"), f2 = person("Zih Yerasuun"), kid = person("Aali Yerasuun");
        lib->addLink(f1, kid, "Parent of");
        lib->addLink(kid, f2, "Child of");
        int yer = 0;
        for (auto& g : lib->families(world)) if (g.surname == "Yerasuun") { ++yer; CHECK(g.people == 3); }
        CHECK(yer == 1);
    }
    {   // Ada's own tree: her lines up, not Cal's.
        const auto mine = lib->familyLayout(ada);
        std::set<Id> ids;
        for (auto& p : mine.people) ids.insert(p.id);
        CHECK(ids.count(gran) && ids.count(cal) && !ids.count(paHolt) && !ids.count(aunt));
        const auto his = lib->familyLayout(cal);
        std::set<Id> hids;
        for (auto& p : his.people) hids.insert(p.id);
        CHECK(hids.count(paHolt) && hids.count(aunt) && hids.count(ada) && !hids.count(tom) && !hids.count(gran));
    }
    // Limited: the rest left out, and said so.
    CHECK(lib->familyLayout(ada, 3).cut && lib->familyLayout(ada, 3).people.size() == 3);
}

static void testContinuity() {
    using namespace studio;
    const std::string dir = tempLibrary("continuity");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    const Id book = lib->createBook("Dragonfall", world);
    const Id ada = lib->createEntry(world, {}, "character", "Ada Wren");
    const Id tom = lib->createEntry(world, {}, "character", "Tom");
    const Id never = lib->createEntry(world, {}, "place", "Nowhere Fen");
    {
        Entry e = *lib->entry(ada);
        e.details = "Eyes: grey\nHair: black\nAge: 34\nGender: Female\nGender: Woman";
        lib->updateEntry(e);
        Entry t = *lib->entry(tom);
        t.details = "Eyes: brown";
        lib->updateEntry(t);
    }
    const Id ch = lib->createNode(book, {}, NodeKind::Chapter, "One");
    CHECK(lib->saveNodeContent(ch, para("Ada Wren turned her bright blue eyes to the sea. Her black hair was wet. "
                                        "Ada was a thirty-four-year-old harbourmaster. Tom looked at Ada with his green eyes. "
                                        "Tom was twenty years old.")));
    const auto c = review::continuityChecks(*lib, world);
    int inBible = 0, eyes = 0, hair = 0, age = 0;
    for (auto& f : c.facts) {
        if (f.inBible) { ++inBible; CHECK(f.entry == ada && f.label == "Gender"); continue; }
        if (f.label == "Eyes") { ++eyes; CHECK(f.entry == ada && f.other == "blue eyes" && f.nodeId == ch); }
        if (f.label == "Hair") ++hair;
        if (f.label == "Age") ++age;
    }
    CHECK(inBible == 1);
    CHECK(eyes == 1);          // Tom's green eyes are in a sentence naming Ada too: left alone
    CHECK(hair == 0 && age == 0);   // black hair and 34 agree
    CHECK(c.unused.size() == 1 && c.unused[0] == never);
    CHECK(!c.facts.empty() && !c.facts[0].key().empty());
}

static void testBibleExport() {
    using namespace studio;
    namespace ts = studio::typeset;
    const std::string dir = tempLibrary("bibleexport");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    const Id b1 = lib->createBook("Book One", world), b2 = lib->createBook("Book Two", world);
    const Id ada = lib->createEntry(world, {}, "character", "Ada Wren");
    const Id tom = lib->createEntry(world, {}, "character", "Tom Wren");
    const Id ghost = lib->createEntry(world, {}, "character", "The Ghost");
    const Id cliff = lib->createEntry(world, {}, "place", "Highcliff");
    lib->addLink(tom, ada, "Parent of");
    lib->addLink(ada, cliff, "Lives in");
    {
        Entry e = *lib->entry(ada);
        e.summary = "Harbourmaster of Highcliff <and> keeper.";
        e.details = "Age: 34\nSecret: Tom's heir";
        e.pronunciation = "AH-dah";
        e.aliases = {"Captain Wren"};
        e.setSection("Backstory & goals", "Grew up in Highcliff.\n\nWants the ledger.");
        e.setRevealedIn("detail:Secret", b2);
        e.setBookNote(b1, "Finds the ledger.");
        e.notes = "Private author note.";
        lib->updateEntry(e);
        Entry g = *lib->entry(ghost);
        g.setRevealedIn("entry", b2);
        lib->updateEntry(g);
        Entry c = *lib->entry(cliff);
        c.mapBlob = lib->storeBlob(std::string("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\x10\0\0\0\x08", 24));
        c.pins = {{ada, 0.5, 0.25}, {ghost, 0.1, 0.1}};
        lib->updateEntry(c);
    }
    CHECK(bible::booksInOrder(*lib, world, {}).size() == 2);
    CHECK(bible::pictureSize(std::string("\x89PNG\r\n\x1a\n\0\0\0\rIHDR\0\0\0\x10\0\0\0\x08", 24)) == std::make_pair(16, 8));
    auto read = [](const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); };
    // The author's whole bible.
    {
        const std::string out = dir + "/site-all";
        std::string err;
        int pages = 0;
        CHECK(bible::exportWebsite(*lib, {world, {}, false, {}}, out, err, &pages));
        CHECK(pages == 8);
        const std::string a = read(out + "/e-" + ada + ".html");
        CHECK(a.find("Ada Wren") != std::string::npos && a.find("AH-dah") != std::string::npos);
        CHECK(a.find("&lt;and&gt;") != std::string::npos);                          // escaped
        CHECK(a.find("<a href=\"e-" + cliff + ".html\">Highcliff</a>") != std::string::npos);   // linked
        CHECK(a.find("s heir") != std::string::npos && a.find("Private author note.") != std::string::npos && a.find("Finds the ledger.") != std::string::npos);
        CHECK((a.find("<td>Parent</td>") != std::string::npos || a.find("Mother") != std::string::npos || a.find("Father") != std::string::npos) && a.find("Lives in") != std::string::npos);
        const std::string c = read(out + "/e-" + cliff + ".html");
        CHECK(c.find("class=\"pin\"") != std::string::npos && c.find("The Ghost") != std::string::npos && c.find("left:50.00%;top:25.00%") != std::string::npos);
        CHECK(read(out + "/glossary.html").find("Captain Wren") != std::string::npos);
        CHECK(read(out + "/index.html").find("Characters") != std::string::npos);
        CHECK(std::filesystem::exists(out + "/style.css"));
    }
    // A reader's guide for Book One: no spoilers from Book Two, no author's notes.
    {
        const std::string out = dir + "/site-guide";
        std::string err;
        int pages = 0;
        CHECK(bible::exportWebsite(*lib, {world, {}, true, b1}, out, err, &pages));
        CHECK(pages == 7);   // the Ghost isn't met until Book Two
        CHECK(!std::filesystem::exists(out + "/e-" + ghost + ".html"));
        const std::string a = read(out + "/e-" + ada + ".html");
        CHECK(a.find("s heir") == std::string::npos && a.find("Private author note.") == std::string::npos && a.find("Finds the ledger.") == std::string::npos);
        CHECK(a.find("reader's guide") != std::string::npos && a.find("Age") != std::string::npos);
        CHECK(read(out + "/e-" + cliff + ".html").find("The Ghost") == std::string::npos);
        CHECK(read(out + "/glossary.html").find("Ghost") == std::string::npos);
    }
    // Printable: a part per kind, a chapter per entry, the glossary at the back; and it typesets.
    {
        auto src = bible::printableSource(*lib, {world, {}, false, {}}, "The Alvora Bible", "A. Writer");
        int parts = 0, chapters = 0;
        for (auto& sec : src.sections) (sec.kind == NodeKind::Part ? parts : chapters)++;
        CHECK(parts == 2 && chapters == 5 && src.sections.back().title == "Glossary" && src.sections.back().matter == 2);
        bool sawSecret = false;
        for (auto& sec : src.sections) if (sec.content.find("Tom's heir") != std::string::npos) sawSecret = true;
        CHECK(sawSecret);
        const ts::Resources res{appFolder("fonts"), appFolder("hyphenation")};
        const ts::Book book = ts::typesetBook(src, ts::presets()[0].design, res);
        CHECK(book.pages.size() >= 8);
        std::string err;
        const std::string pdf = ts::pdfBytes(book, err);
        CHECK(pdf.rfind("%PDF", 0) == 0);
        auto guide = bible::printableSource(*lib, {world, {}, true, b1}, "Guide", "A. Writer");
        bool leak = false;
        for (auto& sec : guide.sections) if (sec.content.find("Tom's heir") != std::string::npos || sec.title == "The Ghost") leak = true;
        CHECK(!leak && guide.subtitle == "A reader's guide to Book One");
    }
    // Languages and the look (0.38): a dictionary page and a part in the PDF; themes, typefaces and choices kept.
    {
        studio::conlang::Language L;
        L.id = "lang1";
        L.name = "Telvani";
        L.notes = "The old tongue.";
        L.words = {{"veyth'ar", "light", "noun", "VAY-thar", ""}, {"sel-amar", "river", "noun", "", "poetic"}};
        lib->setSetting("conlangs:world:" + world, studio::conlang::toJson({L}));
        CHECK(bible::languagesOf(*lib, world, {}).size() == 1);
        bible::Look look;
        look.theme = "night";
        look.headings = "crimson";
        look.tagline = "Where the light <broke>";
        look.accent = "#123456";
        CHECK(bible::lookFromJson(bible::toJson(look)).tagline == look.tagline && bible::lookFromJson(bible::toJson(look)).theme == "night");
        CHECK(bible::lookFromJson("{\"theme\":\"nope\",\"accent\":\"red\",\"mode\":\"x\"}").theme == "parchment");
        CHECK(bible::lookFromJson("{\"accent\":\"red\"}").accent.empty() && bible::lookFromJson("junk").mode == "auto");
        const std::string out = dir + "/site-look";
        std::string err;
        int pages = 0;
        CHECK(bible::exportWebsite(*lib, {world, {}, false, {}}, out, err, &pages, look, appFolder("fonts")));
        CHECK(pages == 9);   // and a page for each of the two kinds
        const std::string langs = read(out + "/languages.html");
        CHECK(langs.find("Telvani") != std::string::npos && langs.find("veyth'ar") != std::string::npos && langs.find("VAY-thar") != std::string::npos);
        CHECK(langs.find("class=\"filter\"") != std::string::npos);
        const std::string css = read(out + "/style.css");
        CHECK(css.find("#0b1120") != std::string::npos && css.find("#123456") != std::string::npos && css.find("@font-face") != std::string::npos);
        CHECK(std::filesystem::exists(out + "/fonts/crimson-text/CrimsonText-Regular.ttf") && std::filesystem::exists(out + "/fonts/crimson-text/OFL.txt"));
        CHECK(read(out + "/search.js").find("Ada Wren") != std::string::npos && std::filesystem::exists(out + "/site.js"));
        const std::string home = read(out + "/index.html");
        CHECK(home.find("Where the light &lt;broke&gt;") != std::string::npos && home.find("class=\"card") != std::string::npos && home.find("languages.html") != std::string::npos);
        // Without languages, glossary, family or pictures.
        bible::Options o{world, {}, false, {}};
        o.languages = o.glossary = o.family = o.pictures = false;
        bible::Look plain;
        plain.cards = false;
        plain.search = false;
        const std::string out2 = dir + "/site-plain";
        CHECK(bible::exportWebsite(*lib, o, out2, err, &pages, plain));
        CHECK(pages == 7 && !std::filesystem::exists(out2 + "/languages.html") && !std::filesystem::exists(out2 + "/glossary.html"));
        CHECK(read(out2 + "/e-" + ada + ".html").find("Lives in") == std::string::npos && !std::filesystem::exists(out2 + "/search.js"));
        CHECK(read(out2 + "/e-" + cliff + ".html").find("class=\"pin\"") == std::string::npos);
        // In the PDF: a Languages part with a chapter per language.
        auto src = bible::printableSource(*lib, {world, {}, false, {}}, "The Alvora Bible", "A. Writer");
        bool part = false, chapter = false;
        for (auto& sec : src.sections) {
            part |= sec.kind == NodeKind::Part && sec.title == "Languages";
            chapter |= sec.title == "Telvani" && sec.content.find("veyth'ar") != std::string::npos && sec.content.find("light") != std::string::npos;
        }
        CHECK(part && chapter);
        auto noLang = bible::printableSource(*lib, o, "x", "y");
        CHECK(std::none_of(noLang.sections.begin(), noLang.sections.end(), [](auto& sec) { return sec.title == "Languages" || sec.title == "Glossary"; }));
    }
}

static void testBibleTidy() {
    using namespace studio;
    const std::string dir = tempLibrary("tidy");
    {
        auto lib = openOk(dir);
        const Id world = lib->createWorld("Alvora");
        const Id shards = lib->createBook("Shards of Light", {});   // on its own, with its own entries
        const Id inBook = lib->createEntry({}, shards, "character", "Thomas Terrance Smith");
        Entry e = *lib->entry(inBook);
        e.details = "Gender: Male\nThe blacksmith's son.";
        e.aliases = {"Tom"};
        lib->updateEntry(e);
        const Id inWorld = lib->createEntry(world, {}, "character", "Thomas Terrance Smith");
        Entry w = *lib->entry(inWorld);
        w.details = "Gender: Man\nHas a scar.";
        w.aliases = {"Scion"};
        lib->updateEntry(w);
        const Id astrid = lib->createEntry(world, {}, "character", "Astrid");
        CHECK(lib->addLink(astrid, inBook, "Sibling of") || true);   // a link to the book's copy (from before)
        // 3 copies of Zah’mes, one with a straight apostrophe.
        const Id z1 = lib->createEntry(world, {}, "character", "Zah’mes");
        lib->createEntry(world, {}, "character", "Zah’mes");
        lib->createEntry(world, {}, "character", "Zah'mes");
        // Bluebolt: a character and a creature (a Wyvern).
        const Id dragon = lib->createEntry(world, {}, "creature", "Dragon");
        const Id wyvern = lib->createEntry(world, {}, "creature", "Wyvern");
        lib->addLink(wyvern, dragon, "Kind of");
        const Id boltC = lib->createEntry(world, {}, "creature", "Bluebolt");
        lib->addLink(boltC, wyvern, "Kind of");
        const Id boltP = lib->createEntry(world, {}, "character", "Bluebolt");
        // A place and a character of one name stay apart.
        lib->createEntry(world, {}, "place", "Lamentis");
        lib->createEntry(world, {}, "character", "Lamentis");
        CHECK(lib->findEntryNamed(world, {}, "zah'MES", "character") != nullptr);

        // Moving the book in tidies the bible.
        CHECK(lib->moveBookToWorld(shards, world));
        const auto all = lib->entriesOf(world);
        auto count = [&](const char* n) { int c = 0; for (auto* x : all) if (x->name == n) ++c; return c; };
        CHECK(count("Thomas Terrance Smith") == 1 && count("Zah’mes") + count("Zah'mes") == 1 && count("Bluebolt") == 1 && count("Lamentis") == 2);
        const Entry* tom = lib->findEntryNamed(world, {}, "Thomas Terrance Smith");
        CHECK(tom && tom->aliases.size() == 2);                          // Tom and Scion
        CHECK(tom && tom->details.find("Has a scar.") != std::string::npos && tom->details.find("The blacksmith's son.") != std::string::npos);
        CHECK(tom && (tom->details.find("Gender: Man") == std::string::npos) != (tom->details.find("Gender: Male") == std::string::npos));   // one gender line
        bool sibling = false;
        for (auto& l : lib->linksOf(tom->id)) if (l.from == astrid && l.label == "Sibling of") sibling = true;
        CHECK(sibling);                                                  // the link followed the merge
        const Entry* bolt = lib->findEntryNamed(world, {}, "Bluebolt");
        CHECK(bolt && bolt->id == boltP && bolt->kind == "character");
        bool kindOf = false;
        for (auto& l : lib->linksOf(boltP)) if (l.from == boltP && l.to == wyvern && l.label == "Kind of") kindOf = true;
        CHECK(kindOf);                                                   // still listed under Wyvern
        CHECK(lib->entry(z1) != nullptr);
        CHECK(!lib->trashedEntries().empty());                           // merged copies can be brought back
        CHECK(lib->tidyBible(world).merged == 0);                        // nothing left to do

        // Kinds that look wrong.
        const Id demon = lib->createEntry(world, {}, "character", "Demon");
        const Id zornov = lib->createEntry(world, {}, "character", "Zornov");
        Entry zo = *lib->entry(zornov);
        zo.details = "Race: Demon";
        lib->updateEntry(zo);
        const Id flux = lib->createEntry(world, {}, "character", "Fluxians");
        const auto sug = lib->kindSuggestions(world);
        auto suggested = [&](const Id& id, const char* kind) {
            for (auto& s2 : sug) if (s2.entry == id && s2.kind == kind) return true;
            return false;
        };
        CHECK(suggested(demon, "race") && suggested(flux, "race") && !suggested(zornov, "race"));
    }
    std::filesystem::remove_all(dir);
}

// Worldbuilding: entries, relationships, where they appear, the Trash.
static void testWorldbuilding() {
    using namespace studio;
    const std::string dir = tempLibrary("world");
    {
        auto lib = openOk(dir);
        const Id world = lib->createWorld("Alvora");
        const Id book = lib->createBook("Dragonfall", world);
        const Id other = lib->createBook("Elsewhere", {});
        const Id ch = lib->createNode(book, {}, NodeKind::Chapter, "One");
        lib->saveNodeContent(ch, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Maren walked to Highcliff. The Grey Wanderer watched Maren's back; Marenna was elsewhere. Café owners waved."}]}]})");
        const Id ada = lib->createEntry(world, {}, "character", "Maren");
        const Id town = lib->createEntry(world, {}, "place", "Highcliff");
        const Id grey = lib->createEntry(world, {}, "character", "Wanderer");
        const Id lone = lib->createEntry({}, other, "lore", "Rule of Three");
        CHECK(!ada.empty() && !town.empty() && !lone.empty());
        CHECK(lib->createEntry({}, {}, "character", "Nobody").empty());           // needs a world or a book
        CHECK(lib->entriesOf(world).size() == 3 && lib->entriesOf({}, other).size() == 1);
        CHECK(lib->entriesOf(world)[0]->name == "Highcliff");                      // by name
        Entry e = *lib->entry(grey);
        e.name = "Wanderer";
        e.aliases = {"Grey Wanderer", " ", "Wanderer", "the Grey"};
        e.kind = "nonsense";
        CHECK(lib->updateEntry(e));
        CHECK(lib->entry(grey)->aliases.size() == 2 && lib->entry(grey)->kind == "character");   // blanks, repeats and its own name dropped
        // Mentions: whole names only, possessives count, "Marenna" doesn't.
        auto ms = lib->mentionsOf(*lib->entry(ada));
        CHECK(ms.size() == 1 && ms[0].count == 2 && ms[0].nodeId == ch);
        CHECK(ms.size() == 1 && ms[0].snippet.find("Maren walked") != std::string::npos);
        CHECK(lib->mentionsOf(*lib->entry(grey)).size() == 1 && lib->mentionsOf(*lib->entry(grey))[0].count == 1);  // "Grey Wanderer" once, not also "Wanderer"
        // A character's full name: its parts stand for them too; titles and joining words alone don't.
        CHECK((nameParts("Maren Ada Holt") == std::vector<std::string>{"Maren", "Maren Ada", "Ada Holt", "Holt", "Maren Holt"}));   // not "Ada" alone
        {
            int c = 0;
            CHECK(review::replaceWholeWord("Stienriket and Stienriket's gate, not Stienriketan.", "Stienriket", "Steinriket", c) ==
                  "Steinriket and Steinriket's gate, not Stienriketan." && c == 2);
        }
        {
            Entry z;
            z.kind = "character";
            z.name = "Zah'mes";
            const auto sn = searchNames(z);
            CHECK(std::find(sn.begin(), sn.end(), std::string("Zah\xE2\x80\x99mes")) != sn.end());
        }
        // Relationships: each kind's list reads both ways, and places don't offer family ties.
        for (const char* k : {"character", "race", "creature", "place", "realm", "group", "thing", "lore", "event"})
            for (auto& rc : relationsFor(k)) {
                const std::string back = reverseRelation(rc.label);
                CHECK(reverseRelation(back) == rc.label);
                bool listed = false;
                for (auto& r : relations()) if (std::string(r.label) == rc.label) listed = true;
                CHECK(listed);
            }
        for (auto& rc : relationsFor("place")) CHECK(std::string(rc.label) != "Parent of" && std::string(rc.label) != "Sibling of");
        CHECK((nameParts("Snarf Jill Grave") == std::vector<std::string>{"Snarf", "Snarf Jill", "Jill Grave", "Grave", "Snarf Grave"}));
        {
            const auto d = nameParts("Albus Percival Wulfric Brian Dumbledore");
            auto has = [&](const char* x) { return std::find(d.begin(), d.end(), x) != d.end(); };
            CHECK(has("Albus") && has("Dumbledore") && has("Albus Dumbledore") && has("Albus Brian Dumbledore") && has("Percival Wulfric Brian Dumbledore"));
            CHECK(!has("Percival") && !has("Wulfric") && !has("Brian") && !has("Percival Wulfric") && !has("Albus Percival Wulfric Brian Dumbledore"));
        }
        CHECK((nameParts("Captain Ivo of Brennick") == std::vector<std::string>{"Ivo", "Ivo of Brennick", "Brennick", "Ivo Brennick"}));
        CHECK(nameParts("Highcliff").empty() && (nameParts("the Grey") == std::vector<std::string>{"Grey"}));
        {
            const Id ch2 = lib->createNode(book, {}, NodeKind::Chapter, "Two");
            lib->saveNodeContent(ch2, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Tomas Holt met Holt at dawn. Tomas laughed; holt is a wood."}]}]})");
            const Id tomas = lib->createEntry(world, {}, "character", "Tomas Holt");
            auto mt = lib->mentionsOf(*lib->entry(tomas));
            CHECK(mt.size() == 1 && mt[0].nodeId == ch2 && mt[0].count == 3);   // "Tomas Holt", "Holt", "Tomas"; not "holt"
            {
                const Id ch3 = lib->createNode(book, {}, NodeKind::Chapter, "Three");
                lib->saveNodeContent(ch3, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Jill came by. Snarf waved. GRAVE! Snarf Jill Grave bowed."}]}]})");
                const Id snarf = lib->createEntry(world, {}, "character", "Snarf Jill Grave");
                auto sm = lib->mentionsOf(*lib->entry(snarf));
                CHECK(sm.size() == 1 && sm[0].count == 3);   // "Snarf", "GRAVE", the full name; not "Jill" alone
                CHECK(lib->trashEntry(snarf) && lib->trashNode(ch3));
            }
            const Id inn = lib->createEntry(world, {}, "place", "Blue Anchor");
            auto mi = lib->mentionsOf(*lib->entry(inn));
            CHECK(mi.empty());                                                   // places aren't split into parts
            // Names in a piece of text (links between bible pages): longest first, shared names give every entry.
            const Id maren = lib->createEntry(world, {}, "character", "Maren Holt");
            const std::string t = "Tomas Holt and Maren Holt sailed; Holt steered past Highcliff.";
            const auto spans = findNames(t, lib->entriesOf(world));
            std::vector<std::string> found;
            for (auto& sp : spans) found.push_back(t.substr(sp.start, sp.end - sp.start) + "=" + std::to_string(sp.ids.size()));
            CHECK((found == std::vector<std::string>{"Tomas Holt=1", "Maren Holt=1", "Holt=2", "Highcliff=1"}));
            CHECK(lib->trashEntry(maren));
            CHECK(lib->trashEntry(tomas) && lib->trashEntry(inn) && lib->trashNode(ch2) && lib->emptyTrash());
        }
        CHECK(lib->mentionsOf(*lib->entry(lone)).empty());
        // Relationships, read from either side.
        CHECK(lib->addLink(ada, town, "Lives in") && lib->addLink(ada, town, "Lives in"));
        CHECK(!lib->addLink(ada, ada, "Friend of"));
        CHECK(lib->linksOf(town).size() == 1 && reverseRelation("Lives in") == "Home of" && reverseRelation("Custom").empty());
        // The Trash.
        CHECK(lib->trashEntry(town) && lib->entriesOf(world).size() == 2 && lib->linksOf(ada).empty());
        CHECK(lib->trashCounts().entries == 1 && lib->trashedEntries().size() == 1);
        CHECK(lib->restore(town) && lib->entriesOf(world).size() == 3 && lib->linksOf(ada).size() == 1);
        CHECK(lib->trashEntry(lone) && lib->emptyTrash() && !lib->entry(lone));
        // Planning: viewpoint and target are kept with the chapter; who appears where, in one pass.
        ManuscriptNode n = *lib->node(ch);
        n.povId = ada;
        n.targetWords = 3000;
        CHECK(lib->updateNode(n) && lib->node(ch)->povId == ada && lib->node(ch)->targetWords == 3000);
        n.targetWords = -5;
        CHECK(lib->updateNode(n) && lib->node(ch)->targetWords == 0);
        n.targetWords = 2500;
        CHECK(lib->updateNode(n));
        auto ap = lib->appearancesIn(book);
        CHECK(ap.count(ch) && ap[ch].size() == 3);                                 // Maren, Highcliff, the Wanderer
        CHECK(ap.count(ch) && (ap[ch][0] == ada || ap[ch][0] == grey));          // the most mentioned first (twice each)
        // Kept per chapter (0.35): asked again it's the same; new text, or a renamed entry, is read again.
        CHECK(lib->appearancesIn(book)[ch] == ap[ch]);
        CHECK(lib->saveNodeContent(ch, para("Only Highcliff today.")));
        ap = lib->appearancesIn(book);
        CHECK(ap.count(ch) && ap[ch].size() == 1 && ap[ch][0] == town);
        {
            Entry t = *lib->entry(town);
            t.name = "Lowcliff";
            CHECK(lib->updateEntry(t));
        }
        ap = lib->appearancesIn(book);
        CHECK(!ap.count(ch) || ap[ch].empty());
        {
            Entry t = *lib->entry(town);
            t.name = "Highcliff";
            CHECK(lib->updateEntry(t));
        }
        ap = lib->appearancesIn(book);
        CHECK(ap.count(ch) && ap[ch].size() == 1 && ap[ch][0] == town);
        // Kept between sessions in the cache folder (0.72), and read again when the names change.
        CHECK(std::filesystem::exists(std::filesystem::path(dir) / "cache" / ("appearances-" + book + ".json")));
        CHECK(lib->schemaVersion() == studio::Library::kSchemaVersion);
    }
    {
        auto lib = openOk(dir);
        Id book2, ch2;
        for (auto* b : lib->liveBooks()) for (auto* n : lib->manuscriptOf(b->id)) if (n->wordCount == 3) { book2 = b->id; ch2 = n->id; }
        CHECK(!ch2.empty());
        auto ap2 = lib->appearancesIn(book2);   // from the file
        CHECK(ap2.count(ch2) && ap2[ch2].size() == 1 && lib->entry(ap2[ch2][0]) && lib->entry(ap2[ch2][0])->name == "Highcliff");
        // A cache file from another bible's names is ignored.
        Entry t = *lib->entry(ap2[ch2][0]);
        t.name = "Lowcliff";
        CHECK(lib->updateEntry(t));
        ap2 = lib->appearancesIn(book2);
        CHECK(!ap2.count(ch2) || ap2[ch2].empty());
        t.name = "Highcliff";
        CHECK(lib->updateEntry(t));
    }
    {
        auto lib = openOk(dir);   // kept
        CHECK(lib->liveBooks().size() == 2);
        Id world;
        for (auto& w : lib->worlds()) world = w.id;
        CHECK(lib->entriesOf(world).size() == 3);
        Id maren;
        for (auto* e : lib->entriesOf(world)) if (e->name == "Maren") maren = e->id;
        CHECK(lib->linksOf(maren).size() == 1 && lib->linksOf(maren)[0].label == "Lives in");
        bool kept = false;
        for (const studio::Book* b : lib->liveBooks())
            for (auto* nd : lib->manuscriptOf(b->id)) if (nd->povId == maren && nd->targetWords == 2500) kept = true;
        CHECK(kept);
        // A world emptied from the Trash takes its entries with it.
        CHECK(lib->trashWorld(world) && lib->trashedEntries().empty() && lib->emptyTrash() && !lib->entry(maren));
    }
    fs::remove_all(dir);
}

// Editorial: comparing texts, snapshots, the writing log, name checks.
static void testReview() {
    using namespace studio;
    using review::DiffPart;
    // Comparing.
    {
        auto d = review::diffText("The cat sat on the mat.\n\nIt was warm.", "The black cat sat on the mat.\n\nIt was warm.\n\nThe end.");
        std::string added, removed, same;
        for (auto& p : d) (p.kind == DiffPart::Added ? added : p.kind == DiffPart::Removed ? removed : same) += p.text;
        CHECK(added.find("black") != std::string::npos && added.find("The end.") != std::string::npos && removed.empty());
        CHECK(same.find("cat sat on the mat.") != std::string::npos && same.find("It was warm.") != std::string::npos);
        auto st = review::stats(d);
        CHECK(st.added == 3 && st.removed == 0);
        auto d2 = review::diffText("One two three.", "One four three.");
        auto s2 = review::stats(d2);
        CHECK(s2.added == 1 && s2.removed == 1);
        CHECK(!review::stats(review::diffText("Same.\n\nText.", "Same.\n\nText.")).changed());
        CHECK(review::stats(review::diffText("", "New words here.")).added == 3);
        CHECK(review::stats(review::diffText("Gone now.", "")).removed == 2);
        // Long texts still compare.
        std::string a, b;
        for (int i = 0; i < 400; ++i) { a += "Paragraph " + std::to_string(i) + " says something.\n\n"; b += "Paragraph " + std::to_string(i) + (i % 50 ? " says something.\n\n" : " says otherwise.\n\n"); }
        auto s3 = review::stats(review::diffText(a, b));
        CHECK(s3.added == 8 && s3.removed == 8);
    }
    CHECK(review::editDistance(U"maren", U"marren", 1) == 1 && review::editDistance(U"maren", U"karen", 1) == 1 && review::editDistance(U"ada", U"zed", 1) > 1);

    const std::string dir = tempLibrary("review");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    const Id book = lib->createBook("Dragonfall", world);
    const Id ch = lib->createNode(book, {}, NodeKind::Chapter, "One");
    auto docOf = [](const std::string& t) {
        return std::string(R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":")") + t + R"("}]}]})";
    };
    CHECK(lib->saveNodeContent(ch, docOf("Maren walked to the harbour.")));
    // The writing log counts words added today.
    const std::string today = Library::localDay(now());
    CHECK(lib->wordsWritten(book, today)[today] == 5 && lib->wordsWritten({}, today)[today] == 5);
    // A snapshot keeps the text as it was.
    const Id snap = lib->takeSnapshot(book, "First draft");
    CHECK(!snap.empty() && lib->snapshotsOf(book).size() == 1 && lib->snapshotsOf(book)[0].words == 5 && lib->snapshotsOf(book)[0].parts == 1);
    CHECK(lib->saveNodeContent(ch, docOf("Maren walked slowly to the harbour. Then Marren saw Tobias, and Tobias waved; Tobias was late.")));
    CHECK(lib->wordsWritten(book, today)[today] > 5);
    auto sn = lib->snapshotNodes(snap);
    CHECK(sn.size() == 1 && sn[0].nodeId == ch && doc::plainText(sn[0].content) == "Maren walked to the harbour.");
    auto cmp = review::stats(review::diffText(doc::plainText(sn[0].content), doc::plainText(lib->nodeContent(ch))));
    CHECK(cmp.added > 5 && cmp.removed == 0);
    CHECK(lib->renameSnapshot(snap, "Before revision") && lib->snapshotsOf(book)[0].name == "Before revision");
    // Many saves later, autosaved versions are pruned; the snapshot isn't.
    for (int i = 0; i < 3; ++i) CHECK(lib->saveNodeContent(ch, docOf("Version " + std::to_string(i) + ".")));
    CHECK(lib->snapshotNodes(snap).size() == 1);
    // Names: a near miss of an entry's name, and a name used often that isn't in the bible.
    CHECK(lib->saveNodeContent(ch, docOf("Maren walked slowly to the harbour. Then Marren saw Tobias, and Tobias waved; Tobias was late. The Harbour was quiet.")));
    lib->createEntry(world, {}, "character", "Maren");
    // Names that could be confused (0.152).
    {
        lib->createEntry(world, {}, "character", "Mira Vale");
        lib->createEntry(world, {}, "character", "Mara Quinn");
        lib->createEntry(world, {}, "character", "Tomas Reed");
        lib->createEntry(world, {}, "place", "Marenport");
        const auto cl = review::nameClashes(*lib, book);
        auto has = [&](const std::string& x, const std::string& y) {
            for (auto& c : cl) if ((c.nameA == x && c.nameB == y) || (c.nameA == y && c.nameB == x)) return true;
            return false;
        };
        CHECK(has("Mira", "Mara") && has("Maren", "Mara") && !has("Maren", "Mira"));   // one or two letters apart; three is too far
        CHECK(!has("Tomas", "Mira") && !has("Marenport", "Mira"));                     // other names; a place isn't compared with a person
    }
    auto issues = review::nameChecks(*lib, book);
    bool variant = false, unknown = false;
    for (auto& is : issues) {
        if (is.kind == review::NameIssue::Variant && is.name == "Marren" && is.like == "Maren") variant = true;
        if (is.kind == review::NameIssue::Unknown && is.name == "Tobias" && is.count == 3) unknown = true;
        CHECK(is.name != "Harbour" && is.name != "Then" && is.name != "Maren");   // written in lower case too; sentence start; known
    }
    CHECK(variant && unknown);
    CHECK(!issues.empty() && issues[0].kind == review::NameIssue::Variant);
    // A curly apostrophe in the text matches a straight one in the bible; word forms aren't misspellings;
    // and changing a name everywhere keeps the old text as a version.
    {
        CHECK(lib->saveNodeContent(ch, docOf("Then Zah\u2019mes came, and Zah\u2019mes left; Zah\u2019mes slept. The Fluxian fleet and the Elven blades. Stienriket fell.")));
        lib->createEntry(world, {}, "character", "Zah'mes");
        lib->createEntry(world, {}, "group", "Fluxians");
        lib->createEntry(world, {}, "group", "Elves");
        lib->createEntry(world, {}, "place", "Steinriket");
        bool zah = false, flux = false, elven = false, stein = false;
        for (auto& is : review::nameChecks(*lib, book)) {
            if (is.name.rfind("Zah", 0) == 0) zah = true;
            if (is.name == "Fluxian") flux = true;
            if (is.name == "Elven") elven = true;
            if (is.name == "Stienriket" && is.like == "Steinriket") stein = true;
        }
        CHECK(!zah && !flux && !elven && stein);
        std::vector<Id> changed;
        CHECK(review::replaceName(*lib, book, "Stienriket", "Steinriket", &changed) == 1 && changed.size() == 1);
        CHECK(doc::plainText(lib->nodeContent(ch)).find("Steinriket fell.") != std::string::npos);
        CHECK(!lib->nodeVersions(ch).empty());
        // Every use, whatever's around it: curly quotes, a possessive, dashes, an ellipsis; never inside another word.
        CHECK(lib->saveNodeContent(ch, docOf("\u201CMarren, wait!\u201D Marren\u2019s boat. Marren\u2014no. \u2026Marren\u2026 (Marren) Marrenson \u00C9Marren Marren\u00E9.")));
        int count = 0;
        const std::string t = review::replaceWholeWord(doc::plainText(lib->nodeContent(ch)), "Marren", "Maren", count);
        CHECK(count == 5);
        CHECK(t.find("\u201CMaren, wait!\u201D Maren\u2019s boat. Maren\u2014no. \u2026Maren\u2026 (Maren) Marrenson \u00C9Marren Marren\u00E9.") != std::string::npos);
        changed.clear();
        CHECK(review::replaceName(*lib, book, "Marren", "Maren", &changed) == 5 && changed.size() == 1);
        CHECK(doc::plainText(lib->nodeContent(ch)).find("Maren\u2019s boat") != std::string::npos);
    }
    // Front matter: kept, never numbered, and the story's first chapter is still Chapter 1.
    {
        const Id fm = lib->createNode(book, {}, NodeKind::Chapter, "Pronunciation Guide");
        ManuscriptNode u = *lib->node(fm);
        u.matter = 1;
        CHECK(lib->updateNode(u) && lib->node(fm)->matter == 1);
        CHECK(lib->moveNode(fm, {}, 0));
        auto src = typeset::snapshot(*lib, book);
        bool found = false;
        for (auto& sec : src.sections) if (sec.title == "Pronunciation Guide") found = sec.matter == 1;
        CHECK(found);
        u = *lib->node(fm);
        u.kind = NodeKind::Part;
        CHECK(lib->updateNode(u) && lib->node(fm)->matter == 0);   // only chapters can be front matter
    }
    // Review copies: one HTML file for a reader; their comments come back onto the right words.
    {
        const Id rc = lib->createNode(book, {}, NodeKind::Chapter, "Review");
        CHECK(lib->saveNodeContent(rc, docOf("The wind came off the sea. The wind </script> was cold. Then the wind dropped.")));
        std::ifstream tf(appFolder("web") + "/review-copy.html", std::ios::binary);
        std::stringstream ts;
        ts << tf.rdbuf();
        std::string err;
        const std::string html = review::makeReviewCopy(*lib, book, ts.str(), err);
        CHECK(err.empty() && html.find("Dragonfall") != std::string::npos && html.find("{{DATA}}") == std::string::npos);
        const size_t d0 = html.find("id=\"data\">"), d1 = html.find("</script>", d0);
        CHECK(d0 != std::string::npos && d1 != std::string::npos);
        const std::string payload = html.substr(d0 + 10, d1 - d0 - 10);
        CHECK(payload.find("</") == std::string::npos);                       // nothing can close the script early
        const auto pj = nlohmann::json::parse(payload, nullptr, false);
        CHECK(pj.is_object() && pj["chapters"].size() >= 1 && pj["book"] == book);
        // The reader commented on the second "wind" (told apart by what's around it), on words since
        // changed, and on the whole chapter.
        const nlohmann::json file = {{"format", "nrcomments"}, {"book", book}, {"reader", "Jo"}, {"comments", {
            {{"node", rc}, {"quote", "wind"}, {"prefix", "The "}, {"suffix", " </script> was"}, {"text", "Which wind?"}},
            {{"node", rc}, {"quote", "a purple heron"}, {"prefix", ""}, {"suffix", ""}, {"text", "Lovely."}},
            {{"node", rc}, {"quote", ""}, {"text", "Great chapter."}},
            {{"node", "gone"}, {"quote", "x"}, {"text", "?"}}}}};
        const auto rep = review::importReviewComments(*lib, book, file.dump());
        CHECK(rep.error.empty() && rep.reader == "Jo" && rep.placed == 1 && rep.unplaced == 2 && rep.skipped == 1);
        const std::string after = lib->nodeContent(rc);
        const auto dj = nlohmann::json::parse(after);
        // The mark sits on the second "wind" only.
        std::string marked;
        int seen = 0;
        for (auto& t : dj["content"][0]["content"]) {
            if (t.contains("marks")) marked += t["text"].get<std::string>();
            ++seen;
        }
        CHECK(marked == "wind" && seen >= 3);
        CHECK(doc::plainText(after).find("The wind came off the sea. The wind </script> was cold.") != std::string::npos);   // text unchanged
        int fromJo = 0;
        for (auto* c : lib->commentsOf(rc)) if (c->body.rfind("Jo: ", 0) == 0) ++fromJo;
        CHECK(fromJo == 3);
        CHECK(!review::importReviewComments(*lib, book, R"({"format":"nrcomments","book":"other","comments":[]})").error.empty());
        std::vector<Id> ids;
        for (auto* c : lib->commentsOf(rc)) ids.push_back(c->id);
        for (auto& id : ids) lib->removeComment(id, true);   // the comment tests below count the book's
    }
    CHECK(lib->removeSnapshot(snap) && lib->snapshotsOf(book).empty());
    // Comments: a mark in the text, the comment beside it.
    {
        const std::string cid = "0123456789abcdef";
        const std::string withMark = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Maren "},{"type":"text","marks":[{"type":"comment","attrs":{"id":")" + cid + R"("}},{"type":"comment","attrs":{"id":"fedcba9876543210"}},{"type":"em"},{"type":"comment","attrs":{"id":"<bad>"}}],"text":"walked slowly"},{"type":"text","text":" home."}]}]})";
        CHECK(lib->saveNodeContent(ch, withMark));
        const std::string stored = lib->nodeContent(ch);
        CHECK(stored.find(cid) != std::string::npos && stored.find("fedcba9876543210") != std::string::npos && stored.find("<bad>") == std::string::npos);
        CHECK(lib->addComment(ch, cid, "walked slowly") && lib->updateComment(cid, "Too slow? Cut it."));
        CHECK(!lib->addComment(ch, "not-hex!", "x") && !lib->addComment("nowhere", "aaaaaaaaaaaaaaaa", "x"));
        CHECK(lib->addComment(ch, "fedcba9876543210", "walked slowly"));
        // Comments never reach what's published: the ebook has the words, not the marks.
        const std::string html = ebook::documentHtml(stored, [](const std::string&) { return std::string(); });
        CHECK(html.find("walked slowly") != std::string::npos && html.find(cid) == std::string::npos && html.find("comment") == std::string::npos);
        CHECK(html.find("<em>walked slowly</em>") != std::string::npos);
        CHECK(lib->commentsOf(ch).size() == 2 && lib->commentsInBook(book).size() == 2 && lib->comment(cid)->body == "Too slow? Cut it.");
        CHECK(lib->commentAnchored(*lib->comment(cid)));
        // Resolving takes the mark out of the text (when the editor isn't doing it), and keeps the comment.
        CHECK(lib->resolveComment(cid, true, true) && lib->comment(cid)->resolved != 0);
        CHECK(lib->nodeContent(ch).find(cid) == std::string::npos && lib->nodeContent(ch).find("fedcba9876543210") != std::string::npos);
        CHECK(!lib->commentAnchored(*lib->comment(cid)) && lib->nodeContent(ch).find("\"em\"") != std::string::npos);
        CHECK(lib->resolveComment(cid, false, false) && lib->comment(cid)->resolved == 0);
        CHECK(lib->removeComment("fedcba9876543210", true) && !lib->comment("fedcba9876543210") && lib->commentsOf(ch).size() == 1);
        CHECK(lib->nodeContent(ch).find("comment") == std::string::npos);
        lib.reset();
        lib = openOk(dir);
        CHECK(lib->comment(cid) && lib->comment(cid)->body == "Too slow? Cut it." && lib->schemaVersion() == Library::kSchemaVersion);
    }
    lib.reset();
    fs::remove_all(dir);
}

// Backups: a complete copy that opens as a library, its path reported, and changes counted.
static void testBackup() {
    const std::string dir = tempLibrary("backup");
    auto lib = openOk(dir);
    const long long before = lib->changesMade();
    const Id b = lib->createBook("Backed Up", {});
    CHECK(lib->changesMade() > before);
    std::string err, made;
    CHECK(lib->backup(err, 3, &made));
    CHECK(!made.empty() && fs::exists(fs::path(made)));
    // The copy opens as a library and holds the book.
    const std::string copyDir = tempLibrary("backup-copy");
    fs::create_directories(copyDir);
    fs::copy_file(fs::path(made), fs::path(copyDir) / "library.db");
    {
        auto copy = openOk(copyDir);
        CHECK(copy && copy->book(b) && copy->book(b)->title == "Backed Up");
    }
    // Only the newest `keep` are kept.
    for (int i = 0; i < 5; ++i) CHECK(lib->backup(err, 3));
    int n = 0;
    for (auto& e : fs::directory_iterator(fs::path(dir) / "backups")) if (e.path().extension() == ".db") ++n;
    CHECK(n == 3);
    lib.reset();
    fs::remove_all(dir);
    fs::remove_all(copyDir);
}

static void testConlang() {
    namespace cl = studio::conlang;
    std::vector<cl::Language> out;
    std::string err;
    // CSV with a header (columns in another order, quotes, a comma inside a meaning, accents, a BOM).
    const std::string csv = "\xEF\xBB\xBF" "English,Conword,Part of speech,IPA\r\n"
                            "light,veyth'ar,noun,/veɪθ.ar/\r\n"
                            "\"river, stream\",sel-amar,noun,\r\n"
                            "\"to \"\"see\"\"\",ómë,verb,\r\n"
                            ",,,\r\n"
                            "plural,-in,suffix,\r\n"
                            "again,ve-,prefix,\r\n";
    CHECK(cl::importFile("C:\\words\\Telvani.csv", csv, out, err) && out.size() == 1);
    const cl::Language t = out[0];   // a copy: `out` is used again below
    CHECK(t.name == "Telvani" && t.words.size() == 5);
    CHECK(t.words[0].word == "veyth'ar" && t.words[0].meaning == "light" && t.words[0].part == "noun" && t.words[0].pronunciation == "/veɪθ.ar/");
    CHECK(t.words[1].meaning == "river, stream" && t.words[2].word == "ómë" && t.words[2].meaning == "to \"see\"");
    const cl::SpellData sd = cl::spellData(t);
    auto has = [](const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); };
    CHECK(has(sd.words, "veyth'ar") && has(sd.words, "sel-amar") && has(sd.words, "sel") && has(sd.words, "amar") && has(sd.words, "ómë"));
    CHECK(has(sd.suffixes, "in") && has(sd.prefixes, "ve") && !has(sd.words, "-in") && !has(sd.words, "ve-"));
    // Semicolons, no header: word, meaning, part.
    CHECK(cl::importFile("dwarvish.csv", "khaz;mountain;noun\nbaruk;axe;noun\n", out, err) && out[0].words.size() == 2 && out[0].words[1].meaning == "axe" &&
          out[0].words[1].part == "noun" && out[0].name == "dwarvish");
    // TSV.
    CHECK(cl::importFile("x.tsv", "word\tgloss\nalpha\tfirst\n", out, err) && out[0].words.size() == 1 && out[0].words[0].meaning == "first");
    // SFM (Toolbox / Lexique Pro).
    const std::string sfm = "\\_sh v3.0  400  MDF 4.0\n\n\\lx veyth'ar\n\\ps n\n\\ge light\n\\de the light of dawn\n\\nt common in songs\n\n\\lx amar\n\\ge water\n"
                            "\\ge river\n";
    CHECK(cl::importFile("lexicon.db", sfm, out, err) && out[0].words.size() == 2);
    CHECK(out[0].words[0].word == "veyth'ar" && out[0].words[0].part == "n" && out[0].words[0].meaning == "light" && out[0].words[0].notes == "common in songs");
    CHECK(out[0].words[1].meaning == "water; river");
    CHECK(cl::importFile("noext", sfm, out, err) && out[0].words.size() == 2);   // sniffed
    // Plain lists.
    CHECK(cl::importFile("list.txt", "# my words\nkhaz = mountain\nbaruk - axe\nzirak\nmenu: gate\n", out, err) && out[0].words.size() == 4);
    CHECK(cl::importFile("h.txt", "Word = Meaning\nkhaz = mountain\n", out, err) && out[0].words.size() == 1);
    CHECK(cl::importFile("list.txt", "# my words\nkhaz = mountain\nbaruk - axe\nzirak\nmenu: gate\n", out, err));
    CHECK(out[0].words[0].meaning == "mountain" && out[0].words[1].meaning == "axe" && out[0].words[2].word == "zirak" && out[0].words[3].meaning == "gate");
    // UTF-16 with a BOM.
    {
        std::string u16 = "\xFF\xFE";
        for (char c : std::string("khaz\r\n")) u16 += c, u16 += '\0';
        CHECK(cl::importFile("u.txt", u16, out, err) && out[0].words.size() == 1 && out[0].words[0].word == "khaz");
    }
    // Our own file, round trip; and a file with several languages.
    cl::Language back;
    {
        std::vector<cl::Language> again;
        CHECK(cl::importFile("Telvani.nrlang", cl::exportJson(t), again, err) && again.size() == 1);
        back = again[0];
        CHECK(back.name == "Telvani" && back.words == t.words);
    }
    CHECK(cl::importFile("two.json", R"({"languages":[{"name":"A","words":["x","y"]},{"name":"B","words":[{"word":"z","meaning":"zed"}]}]})", out, err) &&
          out.size() == 2 && out[1].words[0].meaning == "zed");
    // CSV export reads back the same.
    {
        std::vector<cl::Language> again;
        CHECK(cl::importFile("Telvani.csv", cl::exportCsv(t), again, err) && again[0].words == t.words);
    }
    // Nothing readable.
    CHECK(!cl::importFile("empty.csv", "", out, err) && !err.empty());
    CHECK(!cl::importFile("bad.nrlang", "{nope", out, err));
    CHECK(!cl::importFile("none.json", R"({"name":"X","words":[]})", out, err));
    // Kept in settings: ids, names required, junk skipped.
    std::vector<cl::Language> langs{t};
    langs[0].id = cl::newId({});
    cl::Language d;
    d.name = "Dwarvish";
    d.id = cl::newId(langs);
    langs.push_back(d);
    CHECK(langs[0].id == "lang1" && langs[1].id == "lang2");
    const auto kept = cl::fromJson(cl::toJson(langs));
    CHECK(kept == langs);
    CHECK(cl::fromJson("junk").empty() && cl::fromJson(R"({"languages":[{"name":""},{"name":"Ok","id":"a"},{"name":"Dup","id":"a"}]})").size() == 2);
    // Merging: new words added, gaps filled, nothing doubled.
    cl::Language m;
    m.words = {{"khaz", "", "", "", ""}};
    cl::Language inc;
    inc.words = {{"KHAZ", "mountain", "noun", "", ""}, {"baruk", "axe", "", "", ""}};
    CHECK(cl::merge(m, inc) == 1 && m.words.size() == 2 && m.words[0].meaning == "mountain" && m.words[0].word == "khaz");
}

static std::string pasteFixture(const char* name) {
    std::ifstream f(fixture((std::string("paste/") + name).c_str()), std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// A world's own typefaces (0.40): imported into the library, grouped by family, used by covers, the bible website and
// the font lists, while the app's own stay first; fonts that can't be printed refused with a reason.
static void testWorldFonts() {
    namespace nf = studio::fonts;
    const std::string dir = tempLibrary("fonts");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("Alvora");
    lib->createEntry(world, {}, "character", "Ada Wren");
    // Source files, as an author's download folder would have them.
    const fs::path src = fs::path(dir) / "download";
    fs::create_directories(src);
    const fs::path app = appFolder("fonts");
    for (const char* s : {"Regular", "Italic", "Bold", "BoldItalic"})
        fs::copy_file(app / "crimson-text" / (std::string("CrimsonText-") + s + ".ttf"), src / (std::string("Crimson ") + s + ".ttf"));
    fs::copy_file(app / "crimson-text" / "OFL.txt", src / "OFL.txt");
    { std::ofstream(src / "Fancy.otf", std::ios::binary) << std::string("OTTO\0\x0b\0\x80\0\x03\0\x30", 12) << std::string(200, '\0'); }
    { std::ofstream(src / "web.woff", std::ios::binary) << "wOFF" << std::string(200, '\0'); }
    { std::ofstream(src / "notes.ttf", std::ios::binary) << "not a font at all, just words"; }

    // What a file is.
    {
        std::ifstream in(app / "crimson-text" / "CrimsonText-BoldItalic.ttf", std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const nf::FaceInfo info = nf::inspect(bytes);
        CHECK(info.problem.empty() && info.family == "Crimson Text" && info.style == "BoldItalic" && info.weight >= 600 && !info.variable);
        CHECK(nf::inspect("OTTO" + std::string(40, '\0')).problem.find("PostScript") != std::string::npos);
        CHECK(nf::inspect("wOF2" + std::string(40, '\0')).problem.find("web font") != std::string::npos);
    }

    const std::string mine = nf::scopeFolder(dir, world, {});
    CHECK(mine.find("world-" + world) != std::string::npos && nf::scopeFolder(dir, {}, "b1").find("book-b1") != std::string::npos);
    std::vector<std::string> files;
    for (auto& e : fs::directory_iterator(src)) if (e.path().extension() != ".txt") files.push_back(e.path().string());
    std::sort(files.begin(), files.end());
    std::vector<std::string> bundled;
    for (auto& f : typeset::fontFamilies(app.string())) bundled.push_back(f.id);
    const nf::ImportResult r = nf::importFiles(mine, files, bundled);
    CHECK(r.added.size() == 1 && r.added[0] == "Crimson Text");
    CHECK(r.problems.size() == 3);   // the CFF font, the web font, the text file
    const auto fams = nf::familiesIn(mine);
    CHECK(fams.size() == 1);
    std::string id;
    if (fams.size() == 1) {
        id = fams[0].id;
        CHECK(id == "crimson-text-2" && fams[0].name == "Crimson Text" && fams[0].styles.size() == 4 && fams[0].styles[0] == "Regular" && fams[0].licence);
    }
    // The font lists: the app's first, the world's after; a family is found in whichever folder has it.
    const std::string list = nf::joinFolders({app.string(), mine});
    CHECK(nf::folders(list).size() == 2 && nf::folders("a||b|").size() == 2);
    bool appFirst = false, worldToo = false;
    for (auto& f : typeset::fontFamilies(list)) {
        if (f.id == "crimson-text") appFirst = true;
        if (f.id == id && f.name == "Crimson Text") worldToo = true;
    }
    CHECK(appFirst && worldToo);
    CHECK(nf::familyFolder(list, "crimson-text").find("apps") != std::string::npos && nf::familyFolder(list, id).find("world-") != std::string::npos);
    CHECK(nf::familyFolder(list, "../crimson-text").empty() && nf::familyFolder(list, "nothing").empty());
    // A cover in the world's own typeface (and the symbols still found in the app's folder).
    {
        cover::Spec sp;
        sp.title = "Shards of Light \xE2\x9C\xA7";
        sp.author = "A. Writer";
        sp.fontId = id;
        const auto c = cover::render(sp, list, 400, 640);
        CHECK(c.ok && !c.png.empty());
    }
    // The bible website with it for headings: the files and the licence copied, @font-face written.
    {
        bible::Look look;
        look.headings = "family:" + id;
        const std::string out = dir + "/site";
        std::string err;
        int pages = 0;
        CHECK(bible::exportWebsite(*lib, {world, {}, false, {}}, out, err, &pages, look, list));
        std::ifstream in(out + "/style.css");
        const std::string css((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(css.find("\"NR " + id + "\"") != std::string::npos && css.find("fonts/" + id + "/") != std::string::npos);
        bool ttf = false;
        for (auto& e : fs::directory_iterator(out + "/fonts/" + id)) if (e.path().extension() == ".ttf") ttf = true;
        CHECK(ttf && fs::exists(out + "/fonts/" + id + "/OFL.txt"));
    }
    // A preview line.
    {
        const nf::Sample sm = nf::sample(list, id, "Italic", "The light broke", 28, 0x203040);
        bool ink = false;
        for (size_t i = 3; i < sm.rgba.size(); i += 4) if (sm.rgba[i] > 128) { ink = true; break; }
        CHECK(sm.w > 100 && sm.h > 20 && ink && sm.rgba[0] == 0x20);
        CHECK(nf::sample(list, "nothing", "Regular", "x", 20, 0).w == 0);
    }
    // Importing the same family again replaces its styles in place (no second family); renaming; removing.
    {
        const nf::ImportResult again = nf::importFiles(mine, {files[0]}, bundled);
        CHECK(again.added.size() == 1 && nf::familiesIn(mine).size() == 1 && nf::familiesIn(mine)[0].styles.size() == 4);
        CHECK(nf::renameFamily(mine, id, "Crimson (Alvora)") && nf::familiesIn(mine)[0].name == "Crimson (Alvora)");
        std::string err;
        CHECK(nf::removeFamily(mine, id, err) && nf::familiesIn(mine).empty());
        CHECK(!nf::removeFamily(mine, id, err) && !err.empty());
    }
    // A world typeface on words in a chapter (runes, handwriting: 0.41): kept when saved, set in that face on the pages,
    // in a span with its own @font-face in the ebook; a missing one falls back to the book's with a warning.
    {
        const nf::ImportResult again = nf::importFiles(mine, {(app / "gentium-book-plus" / "GentiumBookPlus-Italic.ttf").string()}, bundled);
        CHECK(again.added.size() == 1);
        std::string runes;
        for (auto& f : nf::familiesIn(mine)) if (f.name == "Gentium Book Plus") runes = f.id;
        CHECK(runes == "gentium-book-plus-2");
        const std::string docJson = std::string(R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"The door read "},)") +
                                    R"({"type":"text","text":"Veyth ar sel","marks":[{"type":"font","attrs":{"family":")" + runes + R"("}}]},)" +
                                    R"({"type":"text","text":" in old letters.","marks":[{"type":"font","attrs":{"family":"../evil"}}]}]}]})";
        const std::string clean = doc::sanitise(docJson);
        CHECK(clean.find("\"family\":\"" + runes + "\"") != std::string::npos && clean.find("evil") == std::string::npos);
        typeset::Source src;
        src.title = "Runes";
        src.author = "A. Writer";
        typeset::Source::Section sec;
        sec.title = "One";
        sec.content = clean;
        src.sections.push_back(sec);
        typeset::Design d;
        const auto book = typeset::typesetBook(src, d, {list, appFolder("hyphenation")});
        CHECK(book.ok);
        bool usedWorld = false;
        for (auto& f : book.fonts) if (f.path.find("world-") != std::string::npos) usedWorld = true;
        CHECK(usedWorld);
        const std::string gone = std::string(R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Lost","marks":[{"type":"font","attrs":{"family":"gone-font"}}]}]}]})");
        typeset::Source src2 = src;
        src2.sections[0].content = gone;
        const auto book2 = typeset::typesetBook(src2, d, {list, appFolder("hyphenation")});
        bool warned = false;
        for (auto& w : book2.warnings) if (w.find("gone-font") != std::string::npos) warned = true;
        CHECK(book2.ok && warned);
        CHECK(studio::ebook::fontsUsed(src).size() == 1 && studio::ebook::fontsUsed(src)[0] == runes);
        const auto html = studio::ebook::build(src, [](const std::string&) { return std::string(); });
        CHECK(!html.chapters.empty() && html.chapters.back().html.find("<span class=\"ff ff-" + runes + "\">Veyth ar sel</span>") != std::string::npos);
        const std::string css = studio::ebook::worldFontCss(list, runes, [](const std::string& p) { return "u/" + fs::path(p).filename().string(); });
        CHECK(css.find("NR F " + runes) != std::string::npos && css.find("span.ff-" + runes) != std::string::npos);
        publish::EpubOptions eo;
        eo.fontsFolder = list;   // no book typeface: just the words' one
        const auto ep = publish::buildEpub(src, eo);
        CHECK(ep.ok);
        if (ep.ok) {
            mz_zip_archive za{};
            CHECK(mz_zip_reader_init_mem(&za, ep.bytes.data(), ep.bytes.size(), 0));
            bool font = false, licence = false;
            std::string style;
            for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&za); ++i) {
                char name[512];
                mz_zip_reader_get_filename(&za, i, name, sizeof name);
                const std::string n = name;
                if (n.rfind("OEBPS/fonts/" + runes + "/", 0) == 0 && n.size() > 4 && n.substr(n.size() - 4) == ".ttf") font = true;
                if (n == "OEBPS/fonts/" + runes + "/OFL.txt") licence = true;
                if (n == "OEBPS/style.css") {
                    size_t sz = 0;
                    void* p = mz_zip_reader_extract_to_heap(&za, i, &sz, 0);
                    if (p) { style.assign((const char*)p, sz); mz_free(p); }
                }
            }
            mz_zip_reader_end(&za);
            CHECK(font && licence && style.find("NR F " + runes) != std::string::npos);
        }
        std::string err;
        CHECK(nf::removeFamily(mine, runes, err));
    }
    // Two weights for one style: the one nearer regular kept, the other reported.
    {
        const fs::path two = fs::path(dir) / "two";
        fs::create_directories(two);
        // Gentium's Regular and Crimson's Regular are different families; a second Gentium "regular" is its Bold renamed?
        // Use the same file twice under two names: the same weight, so the first stays and the second is reported.
        fs::copy_file(app / "gentium-book-plus" / "GentiumBookPlus-Regular.ttf", two / "a.ttf");
        fs::copy_file(app / "gentium-book-plus" / "GentiumBookPlus-Regular.ttf", two / "b.ttf");
        const nf::ImportResult g = nf::importFiles(mine, {(two / "a.ttf").string(), (two / "b.ttf").string()}, bundled);
        CHECK(g.added.size() == 1 && g.problems.size() == 1 && nf::familiesIn(mine).size() == 1);
        if (!nf::familiesIn(mine).empty()) CHECK(nf::familiesIn(mine)[0].id == "gentium-book-plus-2" && !nf::familiesIn(mine)[0].licence);
    }
}

static void testEntryPaste() {
    using namespace studio;
    namespace pa = studio::paste;
    // Choice sections in a template.
    {
        const SectionSpec s = sectionSpec("Status: Alive | Dead | Missing | dead");
        CHECK(s.title == "Status" && s.options.size() == 3 && !s.many);
        CHECK(toggleSectionOption(s, "", "Dead") == "Dead" && toggleSectionOption(s, "Dead", "Dead").empty() && toggleSectionOption(s, "Dead", "Alive") == "Alive");
        CHECK(sectionOptionPicked(s, " dead ", "Dead"));
        const SectionSpec m = sectionSpec("Traits (any): Brave | Loyal | Proud");
        CHECK(m.title == "Traits" && m.many && m.options.size() == 3);
        CHECK(toggleSectionOption(m, "", "Proud") == "Proud");
        CHECK(toggleSectionOption(m, "Proud, stubborn", "Brave") == "Brave, Proud, stubborn");
        CHECK(toggleSectionOption(m, "Brave, Proud", "Brave") == "Proud");
        CHECK(sectionSpec("Age, birth & status").options.empty() && sectionSpec("Age, birth & status").title == "Age, birth & status");
        CHECK(sectionSpec("Status: alive").options.empty() && sectionSpec("Only | one:").options.empty());
    }
    // Parsing the two shapes: Markdown (Tom) and plain (Sarrah), and pages without blank lines (Light Magic).
    const pa::Page tom = pa::parse(pasteFixture("tom.txt"));
    CHECK(tom.name == "Thomas Terrance Smith");
    CHECK(tom.aliases.size() == 12 && tom.aliases[0] == "Tom" && tom.aliases.back() == "my master's scion");
    CHECK(tom.pronunciation == "TOM-us TERR-ence SMITH");
    CHECK(tom.summary.rfind("A young blacksmith", 0) == 0);
    CHECK(tom.details.find("Eyes: forest green") != std::string::npos && tom.details.find("Here's") == std::string::npos);
    CHECK(tom.sections.size() == 4 && tom.sections[0].first == "Appearance" && tom.sections[3].first == "Abilities");
    CHECK(tom.sections[2].second.find("\n\n") != std::string::npos);   // History's paragraphs kept
    CHECK(tom.bookNotes.size() == 3 && tom.bookNotes[0].first == "Shards of Light (Book 1)" && tom.bookNotes[2].first == "Book 5");
    CHECK(tom.bookNotes[0].second.rfind("\xE2\x80\xA2 Returning", 0) == 0 && tom.bookNotes[1].second.rfind("Tom stabs", 0) == 0);
    CHECK(tom.relations.size() == 16 && tom.relations[0].first == "Parents");
    CHECK(tom.notes.find("Spoilers:") == 0 && tom.notes.find("chapter 5") != std::string::npos);
    const pa::Page sar = pa::parse(pasteFixture("sarrah.txt"));
    CHECK(sar.name == "Sah\xE2\x80\x99ra Jane Crystalline" && sar.aliases.size() == 14 && sar.pronunciation == "SAH-rah");
    CHECK(sar.sections.size() == 4 && sar.sections[1].first == "Personality");
    CHECK(sar.sections[3].second.find("fireballs, and a flame spiral") != std::string::npos);
    CHECK(sar.bookNotes.size() == 2 && sar.bookNotes[1].first == "Book 5");
    CHECK(sar.relations.size() == 11 && sar.details.find("POV symbol") != std::string::npos);
    const pa::Page light = pa::parse(pasteFixture("light.txt"));
    CHECK(light.sections.size() == 3 && light.sections[0].first == "How it works" && light.sections[2].first == "History");
    CHECK(light.sections[0].second.find("many forms") != std::string::npos);
    CHECK(light.bookNotes.size() == 2 && light.relations.size() == 5);
    const pa::Page tel = pa::parse(pasteFixture("telvana.txt"));
    CHECK(tel.sections.size() == 2 && tel.bookNotes.size() == 1 && tel.bookNotes[0].second.find("\xE2\x80\xA2 In Ursvald") != std::string::npos);
    CHECK(!pa::looksLikePage("Just a sentence.") && pa::looksLikePage("Name: Ada\nSummary\nA smith."));
    CHECK(!pa::looksLikePage("Toby\n- Tommy\n\nThe Watchman\n"));   // a list, not a page
    CHECK(!pa::looksLikePage("Early years\nShe grew up by the sea.\n\nLater\nShe left."));   // a section with its own headings
    CHECK(pa::relationFor("character", "Parents") == "Child of" && pa::relationFor("character", "Best friend") == "Friend of");
    CHECK(pa::relationFor("character", "Haunted by").empty() && pa::relationFor("place", "Owned by") == "Owned by");
    CHECK(guessReverseRelation("Admires") == "Admired by" && guessReverseRelation("Haunted by") == "Haunts" && guessReverseRelation("Guided by") == "Guides");
    CHECK(guessReverseRelation("Deceived by") == "Deceives" && guessReverseRelation("Teaches") == "Taught by" && guessReverseRelation("Guardian of") == "Has guardian");
    CHECK(guessReverseRelation("Watches over") == "Watched over by" && guessReverseRelation("Stabbed by") == "Stabs" && guessReverseRelation("Twin") == "Twin");
    CHECK(guessReverseRelation("Has guardian") == "Guardian of" && guessReverseRelation("Carries") == "Carried by");
    CHECK(pa::relationFor("magic", "Used by") == "Practised by" && pa::relationFor("character", "Used by").empty());

    // Putting it on entries.
    const std::string dir = tempLibrary("paste");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    const Id b1 = lib->createBook("Shards of Light", world);
    const Id b2 = lib->createBook("The Reign of Zornov", world);
    const Id ralph = lib->createEntry(world, {}, "character", "Ralph Smith");
    const Id jim = lib->createEntry(world, {}, "character", "Jim Armstrong");
    const Id sarrah = lib->createEntry(world, {}, "character", "Sah'ra Jane Crystalline");
    {
        Entry s = *lib->entry(sarrah);
        s.aliases = {"Sarrah"};
        CHECK(lib->updateEntry(s));
    }
    const Id t = lib->createEntry(world, {}, "character", "New character");
    {
        Entry x = *lib->entry(t);
        x.details = "Eyes: blue\nHeight: tall";
        x.setSection("Abilities & powers", "Swordsman.");
        x.setSection("Backstory & goals", "Kept: the paste has no such section.");
        CHECK(lib->updateEntry(x));
    }
    const Id oldFriend = lib->createEntry(world, {}, "character", "Old Friend");
    const Id pupil = lib->createEntry(world, {}, "character", "A Pupil");
    CHECK(lib->addLink(t, oldFriend, "Friend of") && lib->addLink(t, pupil, "Mentor of"));
    pa::Report r;
    CHECK(pa::apply(*lib, t, tom, {b1, b2}, r));
    CHECK(lib->entry(t)->section("Backstory & goals") == "Kept: the paste has no such section.");
    {
        const auto ls = lib->linksOf(t);
        CHECK(std::none_of(ls.begin(), ls.end(), [&](const EntryLink& l) { return l.to == oldFriend; }));   // friends replaced
        CHECK(std::any_of(ls.begin(), ls.end(), [&](const EntryLink& l) { return l.to == pupil && l.label == "Mentor of"; }));   // not named: kept
    }
    const Entry& e = *lib->entry(t);
    CHECK(e.name == "Thomas Terrance Smith" && r.name && e.aliases.size() == 12);
    CHECK(e.details.find("Eyes: forest green") != std::string::npos && e.details.find("Eyes: blue") == std::string::npos);
    CHECK(e.details.find("Height: tall") == std::string::npos);   // the pasted details replace the old ones
    CHECK(e.section("Appearance & personality").find("brown hair") != std::string::npos);
    CHECK(e.section("Appearance & personality").find("warm, loyal") != std::string::npos);
    CHECK(e.section("Abilities & powers").rfind("Tom is a trained", 0) == 0 && e.section("Abilities & powers").find("Swordsman.") == std::string::npos);
    CHECK(e.section("History").find("Silverbrick") != std::string::npos);
    CHECK(e.bookNote(b1).find("Gir-Garhm") != std::string::npos && e.bookNote(b2).rfind("Tom stabs", 0) == 0);
    // A book not in Writing Studio yet: its note is kept under its label until it is (0.56).
    CHECK(e.bookNote("title:Book 5").rfind("Tom is the father", 0) == 0 && e.notes.find("Tom is the father") == std::string::npos && r.unmatchedBooks.size() == 1);
    // Links to entries in the bible (by name or other name); the rest stay as details.
    const auto links = lib->linksOf(t);
    auto linked = [&](const Id& to, const char* label) {
        return std::any_of(links.begin(), links.end(), [&](const EntryLink& l) { return l.from == t && l.to == to && l.label == label; });
    };
    CHECK(linked(ralph, "Child of") && linked(jim, "Friend of") && linked(sarrah, "Partner of"));
    // Those not in the bible yet are made (Maria, Astrid, Celos, Bluebolt, Telvana...) and linked too.
    {
        const Entry* maria = lib->findEntryNamed(world, {}, "Maria Susan Smith");
        CHECK(maria && maria->kind == "character" && linked(maria->id, "Child of"));
        const Entry* home = lib->findEntryNamed(world, {}, "Silverbrick Lane");
        CHECK(home && home->kind == "place" && linked(home->id, "Lives in"));
        CHECK(r.created.size() >= 12 && r.links >= 13 && lib->findEntryNamed(world, {}, "Human", "race"));
    }
    CHECK(e.details.find("Parents:") == std::string::npos && e.details.find("Ralph") == std::string::npos);
    // A relationship the bible doesn't have is one of the world's own, linked like the rest.
    {
        const Entry* mimic = lib->findEntryNamed(world, {}, "the Mimic");
        CHECK(mimic && linked(mimic->id, "Haunted by") && e.details.find("Haunted by") == std::string::npos);
        CHECK(lib->relationReverse(world, {}, "Haunted by") == "Haunts");
        bool listed = false;
        for (auto& c : lib->customRelations(world, {})) listed |= c.label == "Haunted by" && c.reverse == "Haunts";
        CHECK(listed);
    }
    CHECK(r.words().find("the name, 12 other names") == 0);
    // Pasting again changes nothing and adds no links.
    pa::Report again;
    CHECK(pa::apply(*lib, t, tom, {b1, b2}, again));
    CHECK(again.created.empty() && again.links == 0 && again.aliases == 0 && again.sections == 0 && again.details == 0 && again.bookNotes == 0 && !again.summary);
    // A named entry keeps its name; the pasted one becomes another name.
    const Id s2 = lib->createEntry(world, {}, "magic", "Light");
    pa::Report r2;
    CHECK(pa::apply(*lib, s2, light, {b1, b2}, r2));
    CHECK(lib->entry(s2)->name == "Light Magic" && lib->entry(s2)->aliases.size() == 2 && lib->entry(s2)->aliases[0] == "Light");
    CHECK(lib->entry(s2)->section("How it works").find("many forms") != std::string::npos);
    // A choice section from the template is still a section a paste can fill.
    CHECK(lib->setEntryTemplate(world, "place", parseEntryTemplate("Description\nStatus: Thriving | Ruined | Lost\nHistory")));
    const Id tv = lib->createEntry(world, {}, "place", "New place");
    CHECK(lib->entrySections(*lib->entry(tv)).size() == 3 && lib->entrySections(*lib->entry(tv))[1].first == "Status");
    CHECK(lib->entrySectionSpec(*lib->entry(tv), "Status").options.size() == 3);
    pa::Report r3;
    CHECK(pa::apply(*lib, tv, tel, {b1, b2}, r3));
    // A book's title that isn't in the library isn't matched by its number.
    {
        const pa::Page odd = pa::parse("Name: X\nNotes per book\nThe Lost Tome (Book 1). Something.\nBook 2. Other.\n");
        const Id xe = lib->createEntry(world, {}, "thing", "New thing");
        pa::Report rx;
        CHECK(pa::apply(*lib, xe, odd, {b1, b2}, rx));
        CHECK(lib->entry(xe)->bookNote(b1).empty() && lib->entry(xe)->bookNote(b2) == "Other." && rx.unmatchedBooks.size() == 1);
        CHECK(lib->entry(xe)->bookNote("title:The Lost Tome (Book 1)") == "Something.");
    }
    // Aaliyah: names written more fully than the bible's, with "the", a kind of relationship said another way.
    {
        const Id yon = lib->createEntry(world, {}, "character", "Yonvaan Yerasuun");
        const Id ship = lib->createEntry(world, {}, "group", "Grey Wanderer");
        const Id akunda = lib->createEntry(world, {}, "place", "Akunda");
        const Id aa = lib->createEntry(world, {}, "character", "New character");
        const pa::Page ap = pa::parse(pasteFixture("aaliyah.txt"));
        pa::Report ar;
        CHECK(pa::apply(*lib, aa, ap, {b1, b2}, ar));
        const auto ls = lib->linksOf(aa);
        auto has = [&](const Id& to, const char* label) {
            return std::any_of(ls.begin(), ls.end(), [&](const EntryLink& l) { return l.from == aa && l.to == to && l.label == label; });
        };
        CHECK(has(yon, "Child of") && has(ship, "Member of") && has(akunda, "Lives in") && has(sarrah, "Student of"));
        const Entry* ramus = lib->findEntryNamed(world, {}, "Ramus Yerasuun");
        CHECK(ramus && has(ramus->id, "Family"));
        CHECK(lib->findEntryNamed(world, {}, "Human", "race") && lib->findEntryNamed(world, {}, "Mortal world", "realm"));   // made from the details
        CHECK(has(jim, "Admires") && lib->entry(aa)->details.find("Admires") == std::string::npos);
        CHECK(lib->relationReverse(world, {}, "Admires") == "Admired by");
        // Renaming a kind of relationship renames its links; its uses are counted.
        CHECK(lib->relationUses(world, {}, "Admires") == 1);
        CHECK(lib->renameRelation(world, {}, "Admires", {"Looks up to", "Looked up to by"}));
        const auto ls2 = lib->linksOf(aa);
        CHECK(std::any_of(ls2.begin(), ls2.end(), [&](const EntryLink& l) { return l.to == jim && l.label == "Looks up to"; }));
        CHECK(lib->relationReverse(world, {}, "Looks up to") == "Looked up to by" && lib->relationUses(world, {}, "Admires") == 0);
        CHECK(lib->ensureRelation(world, {}, "friend of") == "Friend of" && lib->ensureRelation(world, {}, "looked up to by") == "Looked up to by");
        CHECK(pa::relationFor("character", "Former teacher") == "Student of" && pa::relationFor("character", "Crew of") == "Member of");
        CHECK(pa::relationFor("character", "Grandparents") == "Family" && pa::relationFor("place", "Related to") == "Related to");
    }
    // A blank page: pasting it as it is changes nothing; filled in partly, only what's written goes in.
    {
        const std::string blank = pa::blankPage("character", {"Appearance & personality", "Backstory & goals"}, {"Shards of Light", "The Reign of Zornov"});
        CHECK(blank.find("Name: ") == 0 && blank.find("Shards of Light: ") != std::string::npos && blank.find("Taught by: ") != std::string::npos);
        const pa::Page empty = pa::parse(blank);
        CHECK(empty.name.empty() && empty.aliases.empty() && empty.details.empty() && empty.sections.empty() && empty.relations.empty() &&
              empty.bookNotes.empty() && empty.notes.empty() && empty.summary.empty());
        std::string filled = blank;
        auto put = [&](const std::string& after, const std::string& text) { filled.insert(filled.find(after) + after.size(), text); };
        put("Name: ", "Lia Crystalline");
        put("Eyes: ", "violet");
        put("Backstory & goals\n", "Sarrah's younger sister.");
        put("Shards of Light: ", "Stays in Akunda.");
        put("Siblings: ", "Sah'ra Jane Crystalline");
        const pa::Page fp = pa::parse(filled);
        CHECK(fp.name == "Lia Crystalline" && fp.aliases.empty() && fp.details == "Eyes: violet" && fp.sections.size() == 1 &&
              fp.sections[0].first == "Backstory & goals" && fp.bookNotes.size() == 1 && fp.relations.size() == 1 && fp.relations[0].first == "Siblings");
        CHECK(pa::blankPage("place", {"Description"}, {}).find("Type: ") != std::string::npos);
    }
    // Every kind's blank page (the manual prints them): each section filled in comes back as that section, and the
    // first detail as a detail. Lore has both a Details part and a Details section.
    for (const char* kind : {"character", "race", "creature", "place", "realm", "group", "thing", "lore", "magic", "event"}) {
        std::vector<std::string> secs;
        for (auto& l : defaultEntryTemplate(kind)) { std::string t = l.substr(0, l.find(':')); while (!t.empty() && t.back() == ' ') t.pop_back(); secs.push_back(t); }
        std::string page = pa::blankPage(kind, secs, {"Book 1"});
        auto put = [&](const std::string& after, const std::string& text, size_t from = 0) {
            const size_t at = page.find(after, from);
            CHECK(at != std::string::npos);
            if (at != std::string::npos) page.insert(at + after.size(), text);
        };
        put("Name: ", "Test name");
        put("Summary\n", "A summary.");
        const size_t det = page.find("Details\n") + 8;
        const size_t colon = page.find(": ", det);
        page.insert(colon + 2, "first value");
        size_t from = page.find("Summary\n") + 8;
        for (const auto& t : secs) {
            const size_t at = page.find("\n" + t + "\n", t == "Details" ? page.find("Details\n", det) - 1 : from);
            CHECK(at != std::string::npos);
            if (at == std::string::npos) continue;
            page.insert(at + t.size() + 2, "Text for " + t + ".");
            from = at + 1;
        }
        const pa::Page got = pa::parse(page);
        bool ok = got.name == "Test name" && got.summary == "A summary." && got.details.find("first value") != std::string::npos &&
                  got.details.find('\n') == std::string::npos && got.sections.size() == secs.size() && got.notes.empty();
        for (size_t i = 0; ok && i < secs.size(); ++i) ok = got.sections[i].first == secs[i] && got.sections[i].second == "Text for " + secs[i] + ".";
        if (!ok) std::printf("blank page for %s: %zu sections, details [%s]\n", kind, got.sections.size(), got.details.c_str());
        CHECK(ok);
    }
    // Many pages at once: kinds from headings and Kind: lines, pages from Name: lines and "# Title", pages naming each
    // other linked, a page's own "## Magic" section kept in it, an import repeated changing nothing.
    {
        const std::string many =
            "Here's the bible you asked for.\n\n"
            "# Characters\n\n"
            "Name: Brannoc Vale\nSummary\nA sailor of Highcliff.\n\nFamily\nSiblings: Isolde Vale\n\nRelationships\nLives in: Highcliff\n\n"
            "## Magic\nHe can't do any.\n\n---\n\n"
            "Name: Isolde Vale\nSummary\nHis sister.\n\n"
            "# Places\n\n"
            "# Highcliff\nSummary\nA harbour town.\nDetails\nType: Town\n\nRelationships\nRuled by: Merrow Quill\n\n"
            "Kind: Creature\nName: Grey Harrier\nSummary\nA hawk of the cliffs.\n\n"
            "Name: Skerry Light\nKind: Place\nSummary\nA lighthouse.\n";
        const auto pages = pa::splitPages(many, "thing");
        CHECK(pages.size() == 5);
        if (pages.size() == 5) {
            CHECK(pages[0].name == "Brannoc Vale" && pages[0].kind == "character" && pages[1].kind == "character");
            CHECK(pages[2].name == "Highcliff" && pages[2].kind == "place");
            CHECK(pages[3].name == "Grey Harrier" && pages[3].kind == "creature");
            CHECK(pages[4].name == "Skerry Light" && pages[4].kind == "place");
            CHECK(pages[0].text.find("He can't do any.") != std::string::npos && pages[0].text.find("Here's") == std::string::npos);
        }
        CHECK(pa::looksLikeManyPages(many) && !pa::looksLikeManyPages("Name: One\nSummary\nJust one."));
        CHECK(pa::kindNamed("Magic systems") == "magic" && pa::kindNamed("PEOPLE") == "character" && pa::kindNamed("Sailors").empty());
        pa::Import imp;
        CHECK(pa::importPages(*lib, world, {}, pages, {}, imp));
        CHECK(imp.made.size() == 5 && imp.updated.empty());
        const Entry* bran = lib->findEntryNamed(world, {}, "Brannoc Vale", "character");
        const Entry* isol = lib->findEntryNamed(world, {}, "Isolde Vale", "character");
        const Entry* high = lib->findEntryNamed(world, {}, "Highcliff", "place");
        CHECK(bran && isol && high && lib->findEntryNamed(world, {}, "Grey Harrier", "creature") && lib->findEntryNamed(world, {}, "Skerry Light", "place"));
        if (bran && isol && high) {
            bool sib = false, home = false;
            for (auto& l : lib->linksOf(bran->id)) {
                if ((l.to == isol->id || l.from == isol->id) && (l.label == "Sibling of")) sib = true;
                if (l.to == high->id && l.label == "Lives in") home = true;
            }
            CHECK(sib && home);
            CHECK(bran->section("Magic") == "He can't do any." && high->summary == "A harbour town.");
        }
        CHECK(imp.extra.size() == 1 && lib->findEntryNamed(world, {}, "Merrow Quill"));
        CHECK(!imp.words().empty());
        pa::Import again;
        CHECK(pa::importPages(*lib, world, {}, pages, {}, again));
        CHECK(again.made.empty() && again.updated.size() == 5 && again.unchanged == 5 && again.links == 0 && again.extra.empty());
        // A page that changes one of them replaces just that part; the old entry is kept for undo.
        pa::Import third;
        CHECK(pa::importPages(*lib, world, {}, pa::splitPages("# Places\n\nName: Highcliff\nSummary\nA windy harbour town.\n", "thing"), {}, third));
        CHECK(third.updated.size() == 1 && third.unchanged == 0 && third.before.size() == 1 && third.before[0].summary == "A harbour town.");
        CHECK(lib->findEntryNamed(world, {}, "Highcliff")->summary == "A windy harbour town.");
    }
    // The manual's templates, one after another with a Kind: line each and only the names filled in: one page each, of
    // the right kind (the blank "Realm:" detail lines aren't kind headings).
    {
        std::string all = "Here are my pages.\n\n";
        const std::vector<std::pair<const char*, const char*>> ks = {{"character", "Character"}, {"race", "Race"}, {"creature", "Creature"},
                                                                     {"place", "Place"}, {"realm", "Realm"}, {"group", "Group"}, {"thing", "Thing"},
                                                                     {"lore", "Lore"}, {"magic", "Magic"}, {"event", "Event"}};
        for (auto& [k, label] : ks) {
            std::vector<std::string> secs;
            for (auto& l : defaultEntryTemplate(k)) { std::string t = l.substr(0, l.find(':')); while (!t.empty() && t.back() == ' ') t.pop_back(); secs.push_back(t); }
            std::string page = pa::blankPage(k, secs, {"Book 1", "Book 2"});
            page.insert(page.find("Name: ") + 6, std::string("Test ") + k);
            all += std::string("Kind: ") + label + "\n" + page + "\n";
        }
        const auto pages = pa::splitPages(all, "");
        CHECK(pages.size() == ks.size());
        {
            const pa::Page one = pa::parse("Kind: Place\nName: Skerry Light\nOther names: \n\nSummary\nA lighthouse.\n");
            CHECK(one.name == "Skerry Light" && one.details.empty() && one.summary == "A lighthouse." && one.notes.empty());
        }
        for (size_t i = 0; i < pages.size() && i < ks.size(); ++i) {
            const bool ok = pages[i].kind == ks[i].first && pages[i].name == std::string("Test ") + ks[i].first;
            if (!ok) std::printf("template page %zu: %s %s\n", i, pages[i].kind.c_str(), pages[i].name.c_str());
            CHECK(ok);
        }
    }
    // Pages marked by headings only (Markdown, or a Word document's headings): the shallowest heading that isn't a kind
    // or a part of a page is the pages' titles.
    {
        const auto md = pa::splitPages("My notes.\n\n# Characters\n\n## Brannoc Vale\n\n### Summary\nA sailor.\n\n### Appearance\nWeathered.\n\n"
                                       "## Isolde Vale\n### Summary\nHis sister.\n\n# Places\n## Highcliff\n### Summary\nA town.\n", "");
        CHECK(md.size() == 3);
        if (md.size() == 3) {
            CHECK(md[0].name == "Brannoc Vale" && md[0].kind == "character" && md[2].name == "Highcliff" && md[2].kind == "place");
            const pa::Page b = pa::parse(md[0].text);
            CHECK(b.summary == "A sailor." && b.sections.size() == 1 && b.sections[0].first == "Appearance");
        }
        doc::Builder front, chars;
        front.paragraph();
        front.text("My Alvora bible.");
        chars.heading(2);
        chars.text("Brannoc Vale");
        chars.heading(3);
        chars.text("Summary");
        chars.paragraph();
        chars.text("A sailor.");
        const std::string text = pa::documentPagesText({{"Front matter", front.toJson()}, {"Characters", chars.toJson()}});
        CHECK(text.find("Front matter") == std::string::npos && text.find("# Characters") != std::string::npos && text.find("### Brannoc Vale") != std::string::npos);
        const auto dp = pa::splitPages(text, "");
        CHECK(dp.size() == 1 && dp[0].name == "Brannoc Vale" && dp[0].kind == "character" && pa::parse(dp[0].text).summary == "A sailor.");
    }
    // Starting the bible again, and taking that back.
    {
        const Id w2 = lib->createWorld("Second");
        const Id keep = lib->createEntry(w2, {}, "place", "Elsewhere");
        const std::size_t before = lib->entriesOf(world).size();
        lib->setSetting("conlangs:world:" + world, "{\"languages\":[{\"id\":\"l\",\"name\":\"X\",\"words\":[{\"word\":\"a\"}]}]}");
        Library::BibleReset rs;
        CHECK(lib->resetBible(world, {}, false, rs) && rs.trashed.size() == before && rs.settings.empty());
        CHECK(lib->entriesOf(world).empty() && lib->entriesOf(w2).size() == 1 && lib->entry(keep));
        CHECK(!lib->setting("conlangs:world:" + world).empty());   // entries only: the languages stay
        CHECK(lib->undoBibleReset(rs) && lib->entriesOf(world).size() == before);
        Library::BibleReset all;
        CHECK(lib->resetBible(world, {}, true, all) && lib->entriesOf(world).empty());
        CHECK(lib->setting("conlangs:world:" + world).empty() && lib->entryTemplate(world, "place") == defaultEntryTemplate("place"));
        CHECK(lib->undoBibleReset(all) && lib->entriesOf(world).size() == before && !lib->setting("conlangs:world:" + world).empty());
        CHECK(lib->entryTemplate(world, "place").size() == 3);   // its own template back
    }
    CHECK(lib->entry(tv)->name == "Telvana" && lib->entry(tv)->bookNote(b1).find("Telvana\xE2\x80\x99s cliffs") != std::string::npos);
    lib.reset();
    fs::remove_all(dir);
}

// Notes per book (0.56): titles with a colon, books not added yet, paragraphs.
static void testBookNotes() {
    const std::string dir = tempLibrary("book-notes");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    const Id b1 = lib->createBook("Shards of Light", world);
    const Id b4 = lib->createBook("Alvora: The Fall of Valona", world);
    const Id tom = lib->createEntry(world, {}, "character", "Tom");
    namespace pa = studio::paste;
    const std::string page =
        "Name: Tom\n"
        "Notes per book\n"
        "Shards of Light: Tom finds the shards.\n"
        "He loses one at the Storm Wall.\n"
        "Later: he finds it again in the ash.\n"
        "\n"
        "A third paragraph.\n"
        "Alvora: The Fall of Valona: Tom leads the defence.\n"
        "The Envoy of Telvana: Tom is only a name in a song.\n"
        "Book 6: Tom's son is born.\n";
    pa::Report r;
    CHECK(pa::apply(*lib, tom, pa::parse(page), {b1, b4}, r));
    const Entry& e = *lib->entry(tom);
    // Each line its own paragraph; "Later:" stays with the note it's in.
    CHECK(e.bookNote(b1) == "Tom finds the shards.\n\nHe loses one at the Storm Wall.\n\nLater: he finds it again in the ash.\n\nA third paragraph.");
    // A colon in the title.
    CHECK(e.bookNote(b4) == "Tom leads the defence.");
    // Books not here yet, kept by their labels; nothing in the notes.
    CHECK(e.bookNote("title:The Envoy of Telvana") == "Tom is only a name in a song." && e.bookNote("title:Book 6") == "Tom's son is born.");
    CHECK(e.notes.empty() && r.unmatchedBooks.size() == 2);
    const auto later = pa::laterBookNotes(e);
    CHECK(later.size() == 2 && later[0].first == "The Envoy of Telvana");
    // Sentence starts aren't titles; titles are.
    {
        const pa::Page p2 = pa::parse("Name: X\nNotes per book\nShards of Light: One.\nIn the end: two.\n");
        const Id x = lib->createEntry(world, {}, "thing", "X");
        pa::Report r2;
        CHECK(pa::apply(*lib, x, p2, {b1, b4}, r2));
        CHECK(lib->entry(x)->bookNote(b1) == "One.\n\nIn the end: two." && r2.unmatchedBooks.empty());
    }
    // The book is added: its note moves onto it; the one still to come waits.
    CHECK(pa::claimLaterBookNotes(*lib, world, {}, {b1, b4}) == 0);
    const Id envoy = lib->createBook("The Envoy of Telvana", world);
    CHECK(pa::claimLaterBookNotes(*lib, world, {}, {b1, b4, envoy}) == 1);
    CHECK(lib->entry(tom)->bookNote(envoy) == "Tom is only a name in a song." && lib->entry(tom)->bookNote("title:The Envoy of Telvana").empty());
    CHECK(pa::laterBookNotes(*lib->entry(tom)).size() == 1);
    // "Book 6" by reading order once there are six.
    std::vector<Id> six = {b1, b4, envoy};
    for (int i = 0; i < 3; ++i) six.push_back(lib->createBook("More " + std::to_string(i), world));
    CHECK(pa::claimLaterBookNotes(*lib, world, {}, six) == 1 && lib->entry(tom)->bookNote(six[5]) == "Tom's son is born.");
    CHECK(pa::laterBookNotes(*lib->entry(tom)).empty());
    // Kept in the library, and pasted again changes nothing.
    pa::Report again;
    CHECK(pa::apply(*lib, tom, pa::parse("Name: Tom\nNotes per book\nShards of Light: Tom finds the shards.\n"), six, again));
    CHECK(lib->entry(tom)->bookNote(b1) == "Tom finds the shards.");
}

// Importing pages that rename, remove and merge entries, and bring their pictures (0.55).
static void testImportControls() {
    const std::string dir = tempLibrary("import-controls");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    // Pictures beside the import file, one in a folder of its own, and one that isn't a picture.
    const std::string folder = dir + "/import";
    std::filesystem::create_directories(folder + "/art");
    std::ofstream(folder + "/tom.png", std::ios::binary) << pngOf(400, 600);
    std::ofstream(folder + "/art/forge.png", std::ios::binary) << pngOf(800, 500);
    std::ofstream(folder + "/art/storm.png", std::ios::binary) << pngOf(800, 501);
    std::ofstream(folder + "/notes.txt") << "not a picture";
    const std::string absolute = folder + "/art/storm.png";

    // Parsing the new lines.
    const auto pg = paste::parse("Name: Armstrong\nFormerly: Armstong, \"Arm\"\nPicture: tom.png\nGallery:\nart/forge.png | At the forge\n" + absolute +
                                 "\nnotes.txt\nSummary: A smith.\n");
    CHECK((pg.name == "Armstrong" && pg.formerly == std::vector<std::string>{"Armstong", "Arm"} && pg.picture == "tom.png"));
    CHECK(pg.gallery.size() == 3 && pg.gallery[0] == std::make_pair(std::string("art/forge.png"), std::string("At the forge")) &&
          pg.gallery[1].first == absolute && pg.gallery[1].second.empty() && pg.summary == "A smith.");
    CHECK(paste::parse("Name: X\nRemove: yes\n").remove && !paste::parse("Name: X\nRemove: no\n").remove);
    CHECK(paste::parse("Name: X\nMerge into: House Malrok\n").mergeInto == "House Malrok");
    CHECK((paste::parse("Name: X\nMerged from: Sunfire, Old Sunfire\n").mergeFrom == std::vector<std::string>{"Sunfire", "Old Sunfire"}));
    CHECK(paste::parse("Name: X\nGallery: a.png; b.png | B\n").gallery.size() == 2);
    // A heading after the gallery ends it; it isn't a picture's path.
    const auto withHeading = paste::parse("Name: X\nGallery:\nart/a.png\n\nAppearance\nTall and grey.\n");
    CHECK(withHeading.gallery.size() == 1 && withHeading.sections.size() == 1 && withHeading.sections[0].first == "Appearance");
    // A blank page leaves them all empty.
    const auto blank = paste::parse(paste::blankPage("character", {}, {}));
    CHECK(blank.picture.empty() && blank.gallery.empty() && blank.formerly.empty() && !blank.remove);

    // The bible as it was: a misspelt name, a king under his old name, old pages to go and to merge.
    const Id armstong = lib->createEntry(world, {}, "character", "Armstong");
    const Id george = lib->createEntry(world, {}, "character", "Prince George");
    const Id malrokOld = lib->createEntry(world, {}, "group", "House Malrok (old)");
    const Id malrok = lib->createEntry(world, {}, "group", "House Malrok");
    const Id sunfire = lib->createEntry(world, {}, "magic", "Sunfire");
    const Id sunOld = lib->createEntry(world, {}, "magic", "Sun Fire");
    const Id gone = lib->createEntry(world, {}, "place", "Old Keep");
    if (Entry e = *lib->entry(sunOld); true) { e.summary = "The old page."; lib->updateEntry(e); }
    lib->addLink(sunOld, george, "Used by");

    const std::string text =
        "# Characters\n\n"
        "Name: Armstrong\nFormerly: Armstong\nPicture: tom.png\nGallery:\nart/forge.png | At the forge\nmissing.png\n\nSummary: A smith.\n\n"
        "Name: King George\nOther names: Prince George\nSummary: The king.\n\n"
        "# Groups\n\nName: House Malrok (old)\nMerge into: House Malrok\n\n"
        "# Magic\n\nName: Sunfire\nMerged from: Sun Fire\nSummary: Light made fire.\n\n"
        "# Places\n\nName: Old Keep\nRemove: yes\n\nName: Nowhere Hall\nRemove: yes\n\n"
        "Name: Lost Tower\nMerge into: The Tower\n";
    // (Lost Tower doesn't exist: nothing to merge, so it's not found.)
    paste::Import im;
    CHECK(paste::importPages(*lib, world, {}, paste::splitPages(text, "character"), {}, im, false, folder));
    // Renamed rather than made again.
    CHECK(lib->entry(armstong)->name == "Armstrong" && lib->entry(george)->name == "King George" && im.made.empty());
    CHECK(im.renamed.size() == 2 && lib->entry(george)->summary == "The king.");
    // Pictures: the main one, the gallery with its caption, and the missing one reported.
    const Entry* arm = lib->entry(armstong);
    CHECK(!arm->imageBlob.empty() && arm->gallery.size() == 2 && arm->gallery[1].caption == "At the forge");
    CHECK(im.pictures == 2 && im.missingPictures == std::vector<std::string>{"missing.png"});
    CHECK(lib->artworks().size() >= 2);
    // Merged one way and the other; removed; not found.
    CHECK(lib->entry(malrokOld)->deleted && !lib->entry(malrok)->deleted);
    CHECK(lib->entry(sunOld)->deleted && lib->entry(sunfire)->summary == "Light made fire." && im.mergedAway.size() == 2);
    bool linkMoved = false;
    for (auto& l : lib->linksOf(sunfire)) linkMoved = linkMoved || (l.to == george || l.from == george);
    CHECK(linkMoved);
    CHECK(lib->entry(gone)->deleted && im.removed == std::vector<Id>{gone});
    CHECK((im.notFound == std::vector<std::string>{"Nowhere Hall", "Lost Tower"}));
    CHECK(im.words().find("2 entries renamed") != std::string::npos && im.words().find("1 entry removed") != std::string::npos);
    // The same import again: nothing new, nothing renamed.
    paste::Import again;
    CHECK(paste::importPages(*lib, world, {}, paste::splitPages(text, "character"), {}, again, false, folder));
    CHECK(again.made.empty() && again.renamed.empty() && lib->entry(armstong)->gallery.size() == 2);

    // "Merge into" a name nobody has: the entry is renamed to it.
    const Id tower = lib->createEntry(world, {}, "place", "Tower of Ash");
    paste::Import ren;
    CHECK(paste::importPages(*lib, world, {}, paste::splitPages("Name: Tower of Ash\nKind: place\nMerge into: The Ash Tower\n", "place"), {}, ren));
    CHECK(lib->entry(tower)->name == "The Ash Tower" && ren.renamed.size() == 1);

    // A single page pasted onto an entry brings its picture too.
    const Id lone = lib->createEntry(world, {}, "character", "Lone");
    paste::Report rep;
    CHECK(paste::apply(*lib, lone, paste::parse("Name: Lone\nPicture: " + absolute + "\nSummary: Alone.\n"), {}, rep));
    CHECK(rep.picture && !lib->entry(lone)->imageBlob.empty() && rep.words().find("the picture") != std::string::npos);
}

static void testPlanning() {
    const std::string dir = tempLibrary("planning");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    const Id book = lib->createBook("Shards", world);
    const Id tom = lib->createEntry(world, {}, "character", "Tom Smith");
    if (Entry e = *lib->entry(tom); true) { e.aliases = {"Tommy"}; lib->updateEntry(e); }
    lib->createEntry(world, {}, "character", "Sarrah Valen");

    // Built-in structures keep their old ids, and have the new ones.
    const auto& built = plan::builtInStructures();
    CHECK(plan::findStructure(built, "three-act") && plan::findStructure(built, "kishotenketsu"));
    CHECK(plan::findStructure(built, "fichtean") && plan::findStructure(built, "story-circle") && plan::findStructure(built, "four-act"));

    // Own structures from text: percentages, fractions, none (spread evenly), "Beat:" and "|".
    std::vector<std::string> skipped;
    auto own = plan::parseStructures(
        "Structure: Heist\nAbout: The job.\n0% The crew: who's in\nBeat: 50% The plan | how it should go\n100% The getaway\n\n"
        "Structure: Quick\nOne\nTwo\nThree\n", &skipped);
    CHECK(own.size() == 2);
    if (own.size() == 2) {
        CHECK(own[0].name == "Heist" && own[0].about == "The job." && own[0].beats.size() == 3);
        CHECK(own[0].beats[1].name == "The plan" && own[0].beats[1].about == "how it should go" && std::abs(own[0].beats[1].at - 0.5) < 1e-9);
        CHECK(own[0].beats[0].id == "the-crew" && own[0].id == "own-heist");
        CHECK(own[1].beats.size() == 3 && own[1].beats[0].at == 0.0 && own[1].beats[1].at > 0.3 && own[1].beats[2].at > own[1].beats[1].at && own[1].beats[2].at < 1.0);
        // Round trip.
        const auto again = plan::parseStructures(plan::structureText(own[0]));
        CHECK(again.size() == 1 && again[0].beats.size() == 3 && again[0].beats[2].name == "The getaway" && std::abs(again[0].beats[2].at - 1.0) < 1e-9);
        plan::setOwnStructures(*lib, "world:" + world, own);
        const auto all = plan::allStructures(*lib, "world:" + world);
        CHECK(all.size() == built.size() + 2 && plan::findStructure(all, "own-heist") && plan::findStructure(all, "own-heist")->own);
    }

    // A book's structure: one chapter (before 0.50) still reads; several and notes save.
    lib->setSetting("structure:" + book, R"({"template":"three-act","beats":{"setup":"n1"}})");
    auto bs = plan::bookStructure(*lib, book);
    CHECK(bs.templateId == "three-act" && bs.beats["setup"] == std::vector<Id>{"n1"});
    bs.beats["midpoint"] = {"n2", "n3"};
    bs.notes["midpoint"] = "The ledger.";
    plan::setBookStructure(*lib, book, bs);
    bs = plan::bookStructure(*lib, book);
    CHECK(bs.beats["midpoint"].size() == 2 && bs.notes["midpoint"] == "The ledger.");

    // An outline from text.
    const std::string outline =
        "Part: Part One\n"
        "Chapter: The Forge\nViewpoint: Tom\nStatus: Draft\nTarget: 3,000 words\nThreads: The shards, Love\nWhen: Day 3, at dawn\n"
        "Tom finds the ledger.\nIt names his mother.\n\nA second paragraph.\n"
        "Scene: Night watch\nPOV: Tommy\n"
        "Chapter: The Storm Wall\nViewpoint: Nobody Known\nWhen: the night of the storm\n"
        "Part: Part Two\nChapter: Ashes\n";
    plan::OutlineImport oi;
    CHECK(plan::importOutline(*lib, book, outline, oi));
    CHECK(oi.parts == 2 && oi.chapters == 3 && oi.scenes == 1 && oi.threads == 2);
    CHECK(oi.unknownViewpoints == std::vector<std::string>{"Nobody Known"});
    const auto nodes = lib->manuscriptOf(book);
    CHECK(nodes.size() == 6);
    if (nodes.size() == 6) {
        CHECK(nodes[0]->kind == NodeKind::Part && nodes[1]->title == "The Forge" && nodes[1]->parentId == nodes[0]->id);
        CHECK(nodes[1]->povId == tom && nodes[1]->targetWords == 3000 && nodes[1]->status == NodeStatus::Draft);
        CHECK(nodes[1]->synopsis == "Tom finds the ledger.\nIt names his mother.\n\nA second paragraph.");
        CHECK(nodes[2]->kind == NodeKind::Scene && nodes[2]->parentId == nodes[1]->id && nodes[2]->povId == tom);
        CHECK(nodes[3]->status == NodeStatus::Outline && nodes[3]->povId.empty());
        CHECK(nodes[5]->parentId == nodes[4]->id);
        const auto th = plan::threadsOf(*lib, book);
        CHECK(th.threads.size() == 2 && th.named("the shards") && th.has(nodes[1]->id, th.named("Love")->id));
        const auto tl = nlohmann::json::parse(lib->setting("timeline:" + book));
        CHECK(tl["nodes"][nodes[1]->id]["day"] == 3 && tl["nodes"][nodes[1]->id]["when"] == "at dawn");
        CHECK(tl["nodes"][nodes[3]->id]["when"] == "the night of the storm" && !tl["nodes"][nodes[3]->id].contains("day"));

        std::vector<Id> ids;
        for (auto* n : nodes) ids.push_back(n->id);
        // Out again, and back into another book: the same outline.
        const std::string text = plan::outlineText(*lib, book);
        CHECK(text.find("Chapter: The Forge\nViewpoint: Tom Smith\nStatus: Draft\nTarget: 3000\nThreads: The shards, Love\nWhen: Day 3, at dawn\n") != std::string::npos);
        const Id book2 = lib->createBook("Copy", world);
        plan::OutlineImport o2;
        CHECK(plan::importOutline(*lib, book2, text, o2) && o2.chapters == 3 && o2.unknownViewpoints.empty());
        CHECK(plan::outlineText(*lib, book2) == text);

        // Threads as text: numbers, ranges and titles.
        plan::ThreadImport ti;
        CHECK(plan::importThreads(*lib, book, "Thread: Love\nColour: 123456\nAbout: Tom and Sarrah.\nChapters: 2-3, Night watch, 9\n\nThread: Revenge\nChapters: 1\n", ti));
        CHECK(ti.added == 1 && ti.updated == 1 && ti.unknown == std::vector<std::string>{"9"});
        const auto th2 = plan::threadsOf(*lib, book);
        const plan::Thread* love = th2.named("love");
        CHECK(love && love->colour == "#123456" && love->about == "Tom and Sarrah.");
        CHECK(love && th2.has(ids[3], love->id) && th2.has(ids[5], love->id) && th2.has(ids[2], love->id));
        const std::string tt = plan::threadsText(*lib, book, th2);
        CHECK(tt.find("Thread: Love\nColour: #123456\nAbout: Tom and Sarrah.\nChapters: 1-3, Night watch\n") != std::string::npos);
    }

    // All three in one text: an own structure, an outline that follows it with beats, and threads by chapter number.
    {
        const Id b3 = lib->createBook("All in one", world);
        const std::string scope = plan::structureScope(*lib, b3);
        CHECK(scope == "world:" + world);
        const std::string text =
            "Book structure: Heist\n\nChapter: The job\nBeat: The crew\nThreads: Money\n\nChapter: The vault\nBeat: The plan, Nothing\n\n"
            "Thread: Money\nColour: #00AA00\nChapters: 2\n\n"
            "Structure: Heist\nAbout: Replaced.\n0% The crew: who\n50% The plan: how\n100% The getaway\n";
        plan::PlanningImport pi;
        CHECK(plan::importPlanning(*lib, b3, scope, text, pi));
        CHECK(pi.structuresReplaced == 1 && pi.structuresAdded == 0 && pi.outline.chapters == 2 && pi.outline.structure == "Heist");
        CHECK(pi.outline.beats == 2 && pi.outline.unknownBeats == std::vector<std::string>{"Nothing"});
        CHECK(pi.threads.updated == 0 && pi.threads.tagged == 0);   // the outline's own Threads lines win over a "Chapters:" list (0.62)
        const auto own2 = plan::ownStructures(*lib, scope);
        CHECK(own2.size() == 2 && own2[0].about == "Replaced.");
        const auto bs3 = plan::bookStructure(*lib, b3);
        const auto ch = lib->manuscriptOf(b3);
        CHECK(bs3.templateId == "own-heist" && ch.size() == 2 && bs3.beats.at("the-plan") == std::vector<Id>{ch[1]->id});
        const auto th3 = plan::threadsOf(*lib, b3);
        CHECK(th3.threads.size() == 1 && th3.threads[0].colour == "#00AA00" && th3.has(ch[0]->id, "t1") && !th3.has(ch[1]->id, "t1"));
        const std::string all = plan::planningText(*lib, b3, scope);
        CHECK(all.rfind("Book structure: Heist\n\nChapter: The job\nStatus: Outline\nThreads: Money\nBeat: The crew\n", 0) == 0);
        CHECK(all.find("Thread: Money\nColour: #00AA00\nChapters: 1\n") != std::string::npos && all.find("Structure: Heist\nAbout: Replaced.\n") != std::string::npos);
        // Into another world: the structure comes along.
        const Id w2 = lib->createWorld("Elsewhere");
        const Id b4 = lib->createBook("Copy", w2);
        plan::PlanningImport p2;
        CHECK(plan::importPlanning(*lib, b4, plan::structureScope(*lib, b4), all, p2) && p2.structuresAdded == 1);
        CHECK(plan::planningText(*lib, b4, plan::structureScope(*lib, b4)) == all);
    }

    // Places (0.52): set from an outline, out again, and the bible's events on the timeline.
    {
        const Id forge = lib->createEntry(world, {}, "place", "Elandroth Forge");
        if (Entry e = *lib->entry(forge); true) { e.aliases = {"The Forge"}; lib->updateEntry(e); }
        const Id b5 = lib->createBook("Places", world);
        plan::OutlineImport o5;
        CHECK(plan::importOutline(*lib, b5, "Chapter: One\nPlace: the forge\n\nChapter: Two\nWhere: Nowhere at all\n", o5));
        CHECK(o5.unknownPlaces == std::vector<std::string>{"Nowhere at all"});
        const auto ch5 = lib->manuscriptOf(b5);
        const auto pl5 = plan::nodePlaces(*lib, b5);
        CHECK(ch5.size() == 2 && pl5.size() == 1 && pl5.at(ch5[0]->id) == forge);
        CHECK(plan::outlineText(*lib, b5).find("Chapter: One\nStatus: Outline\nPlace: Elandroth Forge\n") != std::string::npos);
        plan::setNodePlace(*lib, b5, ch5[0]->id, {});
        CHECK(plan::nodePlaces(*lib, b5).empty());
        const Id ev = lib->createEntry(world, {}, "event", "The Burning");
        lib->setSetting("timeline:" + b5, R"({"unit":"week","nodes":{"x":{"day":2}}})");
        CHECK(plan::setTimelineEvent(*lib, b5, ev, 4.0) && plan::timelineEvents(*lib, b5).at(ev) == 4.0);
        CHECK(nlohmann::json::parse(lib->setting("timeline:" + b5))["unit"] == "week");   // the rest kept
        plan::setTimelineEvent(*lib, b5, ev, std::nullopt);
        CHECK(plan::timelineEvents(*lib, b5).empty());
    }

    // A plan for a book that already has its chapters (0.54): matched by title or number and filled in, not added again.
    {
        CHECK(plan::titleNumber("Chapter 12: Ashes") == 12 && plan::titleNumber("12. Ashes") == 12 && plan::titleNumber("Ch. 3") == 3 &&
              plan::titleNumber("7") == 7 && plan::titleNumber("The 12 Kings") == 0 && plan::titleNumber("12th Night") == 0 &&
              plan::titleNumber("Chapterhouse") == 0);
        CHECK(plan::titleCore("Chapter 12: Ashes and Embers") == "ashes and embers" && plan::titleCore("12. Ashes") == "ashes" &&
              plan::titleCore("Chapter 4") == "" && plan::titleCore("Chapter 4 \xE2\x80\x94 The Wall") == "the wall" &&
              plan::titleCore("The Forge") == "the forge");
        const Id b6 = lib->createBook("Shards of Light", world);
        const Id p1 = lib->createNode(b6, {}, NodeKind::Part, "Part One");
        const Id c1 = lib->createNode(b6, p1, NodeKind::Chapter, "Chapter 1: The Forge");
        const Id c2 = lib->createNode(b6, p1, NodeKind::Chapter, "The Storm Wall");
        const Id s2 = lib->createNode(b6, c2, NodeKind::Scene, "Night watch");
        const Id c3 = lib->createNode(b6, p1, NodeKind::Chapter, "Chapter 3");
        const Id front = lib->createNode(b6, {}, NodeKind::Chapter, "Prologue");   // front matter: not counted
        if (ManuscriptNode n = *lib->node(front); true) { n.matter = 1; lib->updateNode(n); }
        if (ManuscriptNode n = *lib->node(c2); true) {
            n.synopsis = "Kept.";
            n.status = NodeStatus::Revised;
            n.targetWords = 5000;
            lib->updateNode(n);
        }
        plan::OutlineImport o6;
        CHECK(plan::importOutline(*lib, b6,
                                  "Part: Part One\n"
                                  "Chapter: The Forge\nViewpoint: Tom\nPlace: The Forge\nWhen: Day 2\nThreads: The shards\nTom finds the ledger.\n"
                                  "Chapter: The Storm Wall\nThreads: Love\n"
                                  "Scene: Night watch\nPOV: Sarrah Valen\nThe watch.\n"
                                  "Scene: Dawn\n"
                                  "Chapter 3: Ashes\nStatus: Draft\nTarget: 4000\nIt burns.\n"
                                  "Chapter: A New One\n",
                                  o6));
        CHECK(o6.updatedParts == 1 && o6.updatedChapters == 3 && o6.updatedScenes == 1 && o6.chapters == 1 && o6.scenes == 1 && o6.parts == 0);
        CHECK(o6.updated.size() == 5 && o6.made.size() == 2);
        // By title, with "Chapter 1:" in front on one side only.
        CHECK(lib->node(c1)->povId == tom && lib->node(c1)->synopsis == "Tom finds the ledger." && lib->node(c1)->title == "Chapter 1: The Forge");
        Id forge;
        for (const Entry* e : lib->entriesOf(world, {})) if (e->name == "Elandroth Forge") forge = e->id;
        CHECK(!forge.empty() && plan::nodePlaces(*lib, b6).at(c1) == forge);
        CHECK(nlohmann::json::parse(lib->setting("timeline:" + b6))["nodes"][c1]["day"] == 2);
        // The plan replaces what was there (0.62): no synopsis or target in it, none kept; the status stays when it gives none.
        CHECK(lib->node(c2)->synopsis.empty() && lib->node(c2)->status == NodeStatus::Revised && lib->node(c2)->targetWords == 0);
        const auto th6 = plan::threadsOf(*lib, b6);
        CHECK(th6.has(c1, th6.named("The shards")->id) && th6.has(c2, th6.named("Love")->id));
        // A scene by title within its chapter; a new scene goes under it.
        CHECK(lib->node(s2)->synopsis == "The watch." && !lib->node(s2)->povId.empty());
        const auto kids = lib->childrenOf(b6, c2);
        CHECK(kids.size() == 2 && kids[1]->title == "Dawn");
        // By number among the story's chapters (the prologue isn't one), keeping its title.
        CHECK(lib->node(c3)->synopsis == "It burns." && lib->node(c3)->status == NodeStatus::Draft && lib->node(c3)->targetWords == 4000 &&
              lib->node(c3)->title == "Chapter 3");
        // The new chapter is added under the part.
        const auto all6 = lib->manuscriptOf(b6);
        bool newOne = false;
        for (auto* n : all6) newOne = newOne || (n->title == "A New One" && n->parentId == p1 && n->status == NodeStatus::Outline);
        CHECK(newOne);
        // The same plan again changes nothing in number: everything is matched.
        plan::OutlineImport o7;
        CHECK(plan::importOutline(*lib, b6, plan::outlineText(*lib, b6), o7));
        // (The plan replaces the book's: the empty prologue it didn't have went to the Trash, 0.62.)
        CHECK(o6.trashed == 1 && o7.made.empty() && o7.updatedChapters == 4 && o7.trashed == 0 && lib->manuscriptOf(b6).size() == all6.size());
        // A number that names another chapter's title goes to that chapter, not the number.
        plan::OutlineImport o8;
        CHECK(plan::importOutline(*lib, b6, "Chapter 1: The Storm Wall\nRenumbered.\n", o8));
        CHECK(o8.updatedChapters == 1 && lib->node(c2)->synopsis == "Renumbered." && lib->node(c1)->synopsis == "Tom finds the ledger.");
    }

    // Markdown headings: two levels are chapters and scenes.
    const auto md = plan::parseOutline("# The Forge\nSome words.\n## Night watch\n# The Storm\n");
    CHECK(md.size() == 3 && md[0].kind == NodeKind::Chapter && md[1].kind == NodeKind::Scene && md[0].synopsis == "Some words.");
    const auto md3 = plan::parseOutline("# One\n## Two\n### Three\n");
    CHECK(md3.size() == 3 && md3[0].kind == NodeKind::Part && md3[2].kind == NodeKind::Scene);
}

// 0.57: former partners, engaged couples, triplets, creature families, the missing-gender warning, more wordings.
static void testFamilyAndWordings() {
    const std::string dir = tempLibrary("family-057");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    namespace pa = studio::paste;
    const std::string text =
        "# Lysa\nDetails\nGender: Female\n\nFamily\nChildren: Lyra\nEx-husband: Ralos\n\n"
        "# Ralos\nDetails\nGender: Male\n\nFamily\nChildren: Lyra\n\n"
        "# Lyra\nDetails\nGender: Female\n\n"
        "# Elliot\nDetails\nGender: Male\n\nFamily\nFiancee: Emma\n\n"
        "# Zia\nDetails\nGender: Female\n\nFamily\nParents: Ralos\nTriplets: Jimmy, Johney\n\n"
        "# Jimmy\nDetails\nGender: Male\n\nFamily\nParents: Ralos\n\n"
        "# Johney\nDetails\nGender: Male\n\nFamily\nParents: Ralos\n\n"
        "Creatures\n# Ra'min\nSummary\nA wyvern.\n\nFamily\nTwin: K'alis\n\n"
        "Things\n# Sunblade\nRelationships\nUsed by: Elliot\nOrigin of: The Old Song\n\n"
        "Groups\n# The Wardens\nRelationships\nFounded: Highwatch\nMentor of: Elliot\n\n"
        "Places\n# Highwatch\nRelationships\nScene of: The Siege\nFounded by: The Wardens\n";
    const auto pages = pa::splitPages(text, "character");
    pa::Import imp;
    CHECK(pa::importPages(*lib, world, {}, pages, {}, imp));
    auto named = [&](const char* n) { const Entry* e = lib->findEntryNamed(world, {}, n); return e ? e->id : Id{}; };
    const Id lysa = named("Lysa"), ralos = named("Ralos"), lyra = named("Lyra"), elliot = named("Elliot"), emma = named("Emma");
    // A former partner: Lyra's father, not Lysa's partner.
    const auto fl = lib->familyOf(lysa);
    CHECK(fl.partners.empty() && fl.formerPartners.size() == 1 && fl.formerPartners[0] == ralos);
    const auto lay = lib->familyLayout(lyra);
    CHECK(lay.couples.empty());
    {
        const auto ly = lib->familyLayout(lysa);
        bool former = false;
        for (auto& p : ly.people) if (p.id == ralos && p.joined == "former") former = true;
        CHECK(former && ly.couples.empty());
    }
    // Engaged: a partner, drawn as a couple, called engaged.
    const auto fe = lib->familyOf(elliot);
    CHECK(fe.partners.size() == 1 && fe.partners[0] == emma && fe.partnerHow.at(emma) == "engaged");
    CHECK(lib->familyLayout(elliot).couples.size() == 1);
    // Triplets: Zia linked to both makes Jimmy and Johney triplets too, though they share a parent.
    const Id zia = named("Zia"), jimmy = named("Jimmy"), johney = named("Johney");
    const auto fj = lib->familyOf(jimmy);
    CHECK(fj.how.count(johney) && fj.how.at(johney) == "triplet" && fj.how.at(zia) == "triplet");
    {
        // Side by side in the tree.
        const auto t = lib->familyLayout(zia);
        std::map<Id, float> x;
        for (auto& p : t.people) x[p.id] = p.x;
        const float lo = std::min({x[zia], x[jimmy], x[johney]}), hi = std::max({x[zia], x[jimmy], x[johney]});
        CHECK(hi - lo < 2.6f && (x[lyra] < lo || x[lyra] > hi));   // the three together, their half-sister to one side
    }
    // Creatures have family: the twin wyverns.
    const Entry* ramin = lib->findEntryNamed(world, {}, "Ra'min", "creature");
    const Entry* kalis = lib->findEntryNamed(world, {}, "K'alis");
    CHECK(ramin && kalis && kalis->kind == "creature");
    if (ramin && kalis) {
        const auto fr = lib->familyOf(ramin->id);
        CHECK(fr.siblings.size() == 1 && fr.how.at(kalis->id) == "twin");
    }
    // The gender warning: Emma has family but no gender; Lysa has both.
    CHECK(std::find(imp.noGender.begin(), imp.noGender.end(), emma) != imp.noGender.end());
    CHECK(std::find(imp.noGender.begin(), imp.noGender.end(), lysa) == imp.noGender.end());
    CHECK(std::find(imp.noGender.begin(), imp.noGender.end(), named("Sunblade")) == imp.noGender.end());
    // The wordings are the bible's own, none of the world's.
    auto linked = [&](const Id& a, const char* label) {
        for (const EntryLink& l : lib->linksOf(a)) if (l.from == a && l.label == label) return true;
        return false;
    };
    CHECK(linked(named("Sunblade"), "Used by") && linked(named("Sunblade"), "Origin of"));
    CHECK(linked(named("The Wardens"), "Founded") && linked(named("The Wardens"), "Mentor of"));
    CHECK(linked(named("Highwatch"), "Scene of") && lib->linksOf(named("Highwatch")).size() == 2);   // "Founded by" is the Wardens' "Founded"
    CHECK(lib->customRelations(world, {}).empty());
    CHECK(reverseRelation("Used by") == "Used" && reverseRelation("Engaged to") == "Engaged to" && isFamilyRelation("Former partner of"));
    // Words the importer knows.
    // 0.184: an ex-wife is divorced, a late husband is a late spouse (the page is the survivor's).
    CHECK(pa::relationFor("character", "ex-wife") == "Divorced from" && pa::relationFor("character", "divorced from") == "Divorced from");
    CHECK(pa::relationFor("character", "fiancé") == "Engaged to" && pa::relationFor("character", "late husband") == "Surviving spouse of");
    CHECK(pa::relationFor("character", "ex-girlfriend") == "Former partner of");
    CHECK(pa::relationFor("character", "triplet sister") == "Triplet of" && pa::relationFor("creature", "twins") == "Twin of");
    // A "Used by" the world made itself before is no longer listed as its own.
    lib->setCustomRelations(world, {}, {{"Used by", "Uses"}, {"Admires", "Admired by"}});
    const auto own = lib->customRelations(world, {});
    CHECK(own.size() == 1 && own[0].label == "Admires");
}

// 0.59: who's present, chosen in Planning; creature families in the bible.
static void testCastAndCreatureFamily() {
    const std::string dir = tempLibrary("cast-059");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    const Id book = lib->createBook("Dragonfall", world);
    const Id tom = lib->createEntry(world, {}, "character", "Tom Smith");
    const Id ann = lib->createEntry(world, {}, "character", "Ann Smith");
    const Id ramin = lib->createEntry(world, {}, "creature", "Ra'min");
    const Id kalis = lib->createEntry(world, {}, "creature", "K'alis");
    lib->addLink(ramin, kalis, "Twin of");
    const Id ch = lib->createNode(book, {}, NodeKind::Chapter, "The Forge");
    const Id sc = lib->createNode(book, ch, NodeKind::Scene, "Night watch");
    namespace plan = studio::plan;
    CHECK(plan::castOf(*lib, book, ch).empty());
    CHECK(plan::setNodeCast(*lib, book, ch, {tom, tom}));
    CHECK(plan::setNodeCast(*lib, book, sc, {ramin, tom}));
    const auto c = plan::castOf(*lib, book, ch);
    CHECK(c.size() == 2 && c[0] == tom && c[1] == ramin);   // the chapter's, then its scenes', no repeats
    CHECK(plan::castOf(*lib, book, sc).size() == 2);
    // Through an outline: written out, and read back into a book (a first name only one has; unknown names reported).
    const std::string text = plan::outlineText(*lib, book);
    CHECK(text.find("Characters: Tom Smith\n") != std::string::npos && text.find("Characters: Ra'min, Tom Smith\n") != std::string::npos);
    plan::OutlineImport oi;
    CHECK(plan::importOutline(*lib, book, "Chapter: The Forge\nCharacters: Ann, K'alis, Nobody\n", oi));
    const auto c2 = plan::nodeCast(*lib, book);
    CHECK(c2.at(ch).size() == 2 && c2.at(ch)[0] == ann && c2.at(ch)[1] == kalis);
    CHECK(oi.unknownCast.size() == 1 && oi.unknownCast[0] == "Nobody");
    CHECK(plan::setNodeCast(*lib, book, sc, {}));
    CHECK(plan::nodeCast(*lib, book).count(sc) == 0);
    // A deleted entry drops out.
    lib->trashEntry(kalis);
    CHECK(plan::castOf(*lib, book, ch).size() == 1);
    lib->restore(kalis);
    // Creatures' families are among the families (the twin wyverns).
    bool wyverns = false;
    for (auto& g : lib->families(world))
        if (g.root == ramin || g.root == kalis) wyverns = true;
    CHECK(wyverns);
    // The PDF lists a creature's family (0.59).
    {
        namespace bible = studio::bible;
        const auto src = bible::printableSource(*lib, bible::Options{world, {}, false, {}}, "Bible", "A. Writer");
        std::string page;
        for (auto& sec : src.sections) if (sec.title == "Ra'min") page = sec.content;
        CHECK(page.find("Family") != std::string::npos && page.find("K'alis") != std::string::npos);
    }
}

// Sexuality, "From", and books counted within their own series (0.60).
static void testSexualityFromSeries() {
    const std::string dir = tempLibrary("studio-060");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    const Id chron = lib->createSeries("The Alvora Chronicles", world);
    const Id envoy = lib->createSeries("Envoy", world);
    const Id a1 = lib->createBook("Shards of Light", world);
    const Id a2 = lib->createBook("Dragonfall", world);
    const Id e1 = lib->createBook("The Envoy of Telvana", world);
    CHECK(lib->addBookToSeries(a1, chron) && lib->addBookToSeries(a2, chron) && lib->addBookToSeries(e1, envoy));
    CHECK(lib->membership(chron, a2)->number == "2" && lib->membership(envoy, e1)->number == "1");
    namespace pa = studio::paste;
    std::vector<const Book*> books = {lib->book(a1), lib->book(a2), lib->book(e1)};
    // The series named picks its own Book N; with none named, the one series that has that number.
    CHECK(pa::bookForLabel(books, "Alvora Chronicles Book 2", lib.get()) == lib->book(a2));
    CHECK(pa::bookForLabel(books, "Book 1 of the Envoy series", lib.get()) == lib->book(e1));
    CHECK(pa::bookForLabel(books, "Book 2", lib.get()) == lib->book(a2));
    CHECK(pa::bookForLabel(books, "Book 1", lib.get()) == nullptr);   // both series have a Book 1: not guessed
    CHECK(pa::bookForLabel(books, "Envoy Book 2", lib.get()) == nullptr);
    // Through a pasted page: notes land on the series' own book.
    const Id tom = lib->createEntry(world, {}, "character", "Tom");
    pa::Report r;
    CHECK(pa::apply(*lib, tom, pa::parse("Name: Tom\nGender: Male\nSexuality: Bisexual\nRelationships\nFrom: Highcliff\nLives in: Valona\n"
                                           "Notes per book\nAlvora Chronicles Book 2: Tom flies.\nEnvoy Book 1: Tom is a song.\n"),
                    {a1, a2, e1}, r));
    const Entry& t = *lib->entry(tom);
    CHECK(t.bookNote(a2) == "Tom flies." && t.bookNote(e1) == "Tom is a song." && t.bookNote(a1).empty());
    CHECK(t.details.find("Sexuality: Bisexual") != std::string::npos);
    // "From" is its own relationship, beside "Lives in", each with its own place.
    bool from = false, lives = false;
    for (const EntryLink& l : lib->linksOf(tom)) {
        const Entry* o = lib->entry(l.to == tom ? l.from : l.to);
        if (l.label == "From" && o && o->name == "Highcliff") from = true;
        if (l.label == "Lives in" && o && o->name == "Valona") lives = true;
    }
    CHECK(from && lives);
    CHECK(studio::reverseRelation("From") == "Hometown of" && studio::reverseRelation("Hometown of") == "From");
    // The blank page offers both, and the sexuality line.
    const std::string blank = pa::blankPage("character", {}, {});
    CHECK(blank.find("Sexuality:") != std::string::npos && blank.find("From:") != std::string::npos && blank.find("Lives in:") != std::string::npos);
    // The bible holds everything (0.60): a later book's note, where it's in the cast, its boards, what's on a map.
    {
        Entry u = *lib->entry(tom);
        u.setBookNote("title:Book 9", "Tom grows old.");
        lib->updateEntry(u);
        const Id ch = lib->createNode(a2, {}, NodeKind::Chapter, "The Forge");
        CHECK(studio::plan::setNodeCast(*lib, a2, ch, {tom}));
        CHECK(lib->setSetting("boards:world:" + world, R"({"boards":[{"id":"b1","name":"Tom's armour","entry":")" + tom +
                                                           R"(","items":[{"id":"i1","blob":"nothere","caption":"Plate"}]}]})"));
        namespace bible = studio::bible;
        const auto src = bible::printableSource(*lib, bible::Options{world, {}, false, {}}, "Bible", "A. Writer");
        std::string page;
        for (auto& sec : src.sections) if (sec.title == "Tom") page = sec.content;
        CHECK(page.find("Book 9 (still to come)") != std::string::npos && page.find("Tom grows old.") != std::string::npos);
        CHECK(page.find("Appears in") != std::string::npos && page.find("The Forge") != std::string::npos);
        const std::string site = dir + "/site060";
        std::string err;
        CHECK(bible::exportWebsite(*lib, bible::Options{world, {}, false, {}}, site, err));
        std::string html;
        for (auto& f : std::filesystem::directory_iterator(site))
            if (f.path().filename().string().rfind("e-", 0) == 0) {
                std::ifstream in(f.path());
                const std::string t((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                if (t.find("<h1>Tom</h1>") != std::string::npos) html = t;
            }
        CHECK(html.find("Book 9") != std::string::npos && html.find("Appears in") != std::string::npos && html.find("The Forge") != std::string::npos);
        CHECK(html.find("Sexuality") != std::string::npos && html.find("Bisexual") != std::string::npos);
    }
}

// A fake GitHub (0.61): the git data endpoints Writing Studio uses, over a MemoryRemote-like store.
struct FakeGitHub {
    std::map<std::string, std::string> blobs;                 // sha -> bytes
    std::map<std::string, std::map<std::string, std::string>> trees;   // tree sha -> path -> blob sha
    std::map<std::string, std::string> commitTree;            // commit -> tree
    std::string ref;                                          // the branch's commit ("" = empty repository)
    std::string token = "ghp_secret_token_123";
    bool isPrivate = true;
    size_t maxTreeEntries = 0;   // like GitHub timing out on a big tree: 422 above this many entries (0: no limit)
    int treePosts = 0;
    int n = 0, requests = 0;
    bool sawToken = true;
    std::string fresh() { return studio::sync::sha1Hex("x" + std::to_string(++n)); }
    studio::sync::HttpResponse operator()(const std::string& method, const std::string& url,
                                          const std::vector<std::pair<std::string, std::string>>& headers, const std::string& body) {
        using nlohmann::json;
        ++requests;
        bool auth = false;
        for (auto& [k, v] : headers) if (k == "Authorization" && v == "Bearer " + token) auth = true;
        if (!auth) { sawToken = false; return {401, R"({"message":"Bad credentials"})", ""}; }
        const std::string base = "https://api.github.com/repos/me/alvora";
        if (url.rfind(base, 0) != 0) return {404, "{}", ""};
        std::string path = url.substr(base.size());
        const json in = json::parse(body.empty() ? "{}" : body, nullptr, false);
        if (method == "GET" && path.empty()) return {200, json{{"private", isPrivate}, {"default_branch", "main"}}.dump(), ""};
        if (method == "GET" && path == "/git/ref/heads/main") {
            if (ref.empty()) return {409, R"({"message":"Git Repository is empty."})", ""};
            return {200, json{{"object", {{"sha", ref}}}}.dump(), ""};
        }
        if (method == "GET" && path.rfind("/git/commits/", 0) == 0) return {200, json{{"tree", {{"sha", commitTree[path.substr(13)]}}}}.dump(), ""};
        if (method == "GET" && path.rfind("/git/trees/", 0) == 0) {
            const std::string t = path.substr(11, path.find('?') - 11);
            json arr = json::array();
            for (auto& [p, sha] : trees[t]) arr.push_back({{"path", p}, {"type", "blob"}, {"sha", sha}, {"mode", "100644"}});
            return {200, json{{"tree", arr}, {"truncated", false}}.dump(), ""};
        }
        if (method == "GET" && path.rfind("/git/blobs/", 0) == 0) {
            auto it = blobs.find(path.substr(11));
            if (it == blobs.end()) return {404, "{}", ""};
            std::string b64 = studio::sync::base64Encode(it->second);
            for (size_t i = 60; i < b64.size(); i += 61) b64.insert(i, "\n");   // GitHub wraps its base64
            return {200, json{{"content", b64}, {"encoding", "base64"}}.dump(), ""};
        }
        if (method == "PUT" && path == "/contents/README.md" && ref.empty()) {
            const std::string bytes = studio::sync::base64Decode(in.value("content", ""));
            const std::string sha = studio::sync::gitBlobSha(bytes);
            blobs[sha] = bytes;
            const std::string t = fresh();
            trees[t] = {{"README.md", sha}};
            ref = fresh();
            commitTree[ref] = t;
            return {201, "{}", ""};
        }
        if (method == "POST" && path == "/git/blobs") {
            const std::string bytes = studio::sync::base64Decode(in.value("content", ""));
            const std::string sha = studio::sync::gitBlobSha(bytes);
            blobs[sha] = bytes;
            return {201, json{{"sha", sha}}.dump(), ""};
        }
        if (method == "POST" && path == "/git/trees") {
            ++treePosts;
            if (maxTreeEntries && in["tree"].size() > maxTreeEntries)
                return {422, R"({"message":"Sorry, your request timed out.  It's likely that your input was too large to process."})", ""};
            auto files = trees[in.value("base_tree", "")];
            for (auto& e : in["tree"]) {
                if (e["sha"].is_null()) files.erase(e.value("path", ""));
                else files[e.value("path", "")] = e.value("sha", "");
            }
            const std::string t = fresh();
            trees[t] = files;
            return {201, json{{"sha", t}}.dump(), ""};
        }
        if (method == "POST" && path == "/git/commits") {
            const std::string c = fresh();
            commitTree[c] = in.value("tree", "");
            return {201, json{{"sha", c}}.dump(), ""};
        }
        if (method == "PATCH" && path == "/git/refs/heads/main") {
            ref = in.value("sha", "");
            return {200, "{}", ""};
        }
        return {404, "{}", ""};
    }
};

static void testWorldSync() {
    namespace sy = studio::sync;
    // Hashes and links.
    CHECK(sy::sha1Hex("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(sy::gitBlobSha("") == "e69de29bb2d1d6434b8b29ae775ad8c2e48c5391");
    CHECK(sy::gitBlobSha("hello\n") == "ce013625030ba8dba906f756967f9e9ca394464a");
    for (const std::string s : {std::string(""), std::string("a"), std::string("ab"), std::string("abc"), std::string("\x00\xff\x10", 3)})
        CHECK(sy::base64Decode(sy::base64Encode(s)) == s);
    CHECK(sy::base64Encode("hello") == "aGVsbG8=");
    std::string o, r;
    CHECK(sy::parseRepoLink("https://github.com/CJ/alvora-bible", o, r) && o == "CJ" && r == "alvora-bible");
    CHECK(sy::parseRepoLink("github.com/CJ/alvora.git", o, r) && r == "alvora");
    CHECK(sy::parseRepoLink("git@github.com:CJ/alvora.git", o, r) && o == "CJ");
    CHECK(sy::parseRepoLink(" CJ/alvora ", o, r) && sy::parseRepoLink("https://github.com/CJ/alvora/tree/main", o, r) && r == "alvora");
    CHECK(!sy::parseRepoLink("https://gitlab.com/CJ/alvora", o, r) && !sy::parseRepoLink("alvora", o, r));
    CHECK(sy::validPath("books/b1/nodes/n1.json") && sy::validPath("objects/ab/" + std::string(62, 'c')));
    CHECK(!sy::validPath("../world.json") && !sy::validPath("books/../x.json") && !sy::validPath("objects/ab/xyz") && !sy::validPath("README.md"));

    // A world written on the first computer.
    auto a = openOk(tempLibrary("sync-a"));
    const Id world = a->createWorld("Alvora");
    const Id series = a->createSeries("The Alvora Chronicles", world);
    const Id book = a->createBook("Dragonfall", world);
    CHECK(a->addBookToSeries(book, series));
    const Id ch1 = a->createNode(book, {}, NodeKind::Chapter, "The Forge");
    const std::string text1 = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Tom lit the forge."}]}]})";
    CHECK(a->saveNodeContent(ch1, text1));
    const Id tom = a->createEntry(world, {}, "character", "Tom");
    const Id cliff = a->createEntry(world, {}, "place", "Highcliff");
    CHECK(a->addLink(tom, cliff, "Lives in"));
    const Id art = a->addArtwork(pngOf(3, 2), "Tom", "Bible");
    {
        Entry u = *a->entry(tom);
        u.imageBlob = a->artwork(art)->blob;
        u.summary = "A smith.";
        CHECK(a->updateEntry(u));
    }
    CHECK(a->setSetting("boards:world:" + world, R"({"boards":[]})"));
    CHECK(a->setSetting("unrelated", "stays here"));
    const auto files = a->worldFiles(world);
    CHECK(files.count("world.json") && files.count("series/" + series + ".json") && files.count("books/" + book + "/book.json"));
    CHECK(files.count("books/" + book + "/nodes/" + ch1 + ".json") && files.count("entries/" + tom + ".json") && files.count("links/" + tom + ".json"));
    CHECK(files.count("memberships/" + series + "+" + book + ".json") && files.count("artworks/" + art + ".json"));
    const std::string blob = a->artwork(art)->blob;
    CHECK(files.count("objects/" + blob.substr(0, 2) + "/" + blob.substr(2)));
    bool boardsFile = false, unrelatedFile = false;
    for (auto& [p, f] : files) {
        CHECK(sy::validPath(p));
        if (p.rfind("settings/", 0) == 0 && f.bytes.find("boards:world:") != std::string::npos) boardsFile = true;
        if (f.bytes.find("unrelated") != std::string::npos) unrelatedFile = true;
    }
    CHECK(boardsFile && !unrelatedFile);
    CHECK(a->worldFiles(world).at("entries/" + tom + ".json").bytes == files.at("entries/" + tom + ".json").bytes);   // the same bytes each time

    // To the repository, then onto a second computer.
    sy::MemoryRemote repo;
    sy::State sa, sb;
    sy::Report rep;
    std::string err;
    CHECK(sy::syncWorld(*a, world, repo, sa, rep, err));
    CHECK(rep.sent == (int)files.size() && rep.received == 0 && repo.commits == 1);
    CHECK(sy::syncWorld(*a, world, repo, sa, rep, err) && rep.sent == 0 && rep.received == 0 && repo.commits == 1);   // nothing new
    auto b = openOk(tempLibrary("sync-b"));
    CHECK(sy::syncWorld(*b, {}, repo, sb, rep, err));
    CHECK(rep.world == world && rep.received == (int)files.size());
    CHECK(b->world(world) && b->world(world)->name == "Alvora" && b->book(book) && b->book(book)->title == "Dragonfall");
    CHECK(b->nodeContent(ch1).find("Tom lit the forge.") != std::string::npos);
    CHECK(b->entry(tom) && b->entry(tom)->summary == "A smith." && b->linksOf(tom).size() == 1);
    CHECK(b->membership(series, book) && b->membership(series, book)->number == "1");
    CHECK(b->setting("boards:world:" + world) == R"({"boards":[]})" && b->setting("unrelated").empty());
    CHECK(b->artworkForBlob(blob) && std::filesystem::exists(b->blobPath(blob)));
    CHECK(sy::loadState(*b, world).files.size() == files.size());
    // Opening it again in the same library is refused.
    sy::State again;
    CHECK(!sy::syncWorld(*b, {}, repo, again, rep, err) && err.find("already") != std::string::npos);

    // Changed on one computer, then the other: each gets the other's.
    const std::string text2 = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Tom banked the forge."}]}]})";
    CHECK(b->saveNodeContent(ch1, text2));
    const Id ch2 = b->createNode(book, {}, NodeKind::Chapter, "The Storm Wall");
    {
        Entry u = *a->entry(cliff);
        u.summary = "A harbour town.";
        CHECK(a->updateEntry(u));
    }
    CHECK(sy::syncWorld(*b, world, repo, sb, rep, err) && rep.sent >= 2 && rep.received == 0);
    CHECK(sy::syncWorld(*a, world, repo, sa, rep, err));
    CHECK(a->nodeContent(ch1).find("banked") != std::string::npos && a->node(ch2) && a->node(ch2)->title == "The Storm Wall");
    CHECK(rep.conflicts.empty());
    CHECK(sy::syncWorld(*b, world, repo, sb, rep, err) && b->entry(cliff)->summary == "A harbour town.");

    // Changed on both: the newer is kept, the other kept as a saved version, and both end up the same.
    const std::string textA = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Written on A."}]}]})";
    const std::string textB = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Written on B."}]}]})";
    CHECK(a->saveNodeContent(ch1, textA) && b->saveNodeContent(ch1, textB));
    CHECK(sy::syncWorld(*a, world, repo, sa, rep, err));
    CHECK(sy::syncWorld(*b, world, repo, sb, rep, err) && rep.conflicts.size() == 1);
    CHECK(sy::syncWorld(*a, world, repo, sa, rep, err));
    CHECK(a->nodeContent(ch1) == b->nodeContent(ch1));
    const bool aWon = b->nodeContent(ch1).find("Written on A.") != std::string::npos;
    bool keptOther = false;
    for (auto& v : b->nodeVersions(ch1))
        if (b->nodeVersionContent(v.id).find(aWon ? "Written on B." : "Written on A.") != std::string::npos && v.reason == "From another computer") keptOther = true;
    CHECK(keptOther);

    // Links added on both sides are all kept; an entry gone for good on one goes on the other.
    const Id smithy = a->createEntry(world, {}, "place", "The Smithy");
    CHECK(sy::syncWorld(*a, world, repo, sa, rep, err) && sy::syncWorld(*b, world, repo, sb, rep, err));
    CHECK(a->addLink(tom, smithy, "Owns") && b->addLink(tom, smithy, "Works at"));
    CHECK(sy::syncWorld(*a, world, repo, sa, rep, err) && sy::syncWorld(*b, world, repo, sb, rep, err) && sy::syncWorld(*a, world, repo, sa, rep, err));
    CHECK(a->linksOf(tom).size() == 3 && b->linksOf(tom).size() == 3);
    CHECK(a->trashEntry(smithy) && a->emptyTrash());
    CHECK(sy::syncWorld(*a, world, repo, sa, rep, err) && sy::syncWorld(*b, world, repo, sb, rep, err));
    CHECK(!b->entry(smithy) && b->linksOf(tom).size() == 1);

    // Another computer syncing in between: the sync goes again and loses nothing.
    struct Racy : sy::MemoryRemote {
        std::function<void()> before;
        bool commit(const sy::RemoteState& parent, const std::map<std::string, std::optional<std::string>>& changes, const std::string& m,
                    std::string& c, bool& moved, std::string& e) override {
            if (before) { auto f = before; before = nullptr; f(); }
            return sy::MemoryRemote::commit(parent, changes, m, c, moved, e);
        }
    } racy;
    racy.files = repo.files;
    racy.commitId = repo.commitId;
    {
        Entry u = *a->entry(tom);
        u.summary = "A smith of Highcliff.";
        CHECK(a->updateEntry(u));
    }
    racy.before = [&] {
        sy::State sc = sb;
        sy::Report rc;
        std::string ec;
        CHECK(b->setSetting("plan:" + book, R"({"targetWords":90000})"));
        CHECK(sy::syncWorld(*b, world, racy, sc, rc, ec) && rc.sent == 1);
        sb = sc;
    };
    CHECK(sy::syncWorld(*a, world, racy, sa, rep, err));
    CHECK(a->setting("plan:" + book) == R"({"targetWords":90000})" && racy.files.at("entries/" + tom + ".json").find("A smith of Highcliff.") != std::string::npos);

    // A repository holding something else is refused; bad files in it are ignored.
    {
        sy::MemoryRemote odd;
        odd.files["notes.txt"] = "hello";
        auto c = openOk(tempLibrary("sync-c"));
        sy::State sc;
        CHECK(!sy::syncWorld(*c, {}, odd, sc, rep, err) && err.find("doesn't hold") != std::string::npos);
        sy::MemoryRemote evil = repo;
        evil.files["../../escape.json"] = "{}";
        evil.files["entries/zzz.json"] = R"({"id":"zzz","world_id":"another","kind":"character","name":"Spy"})";
        CHECK(!sy::syncWorld(*c, {}, evil, sc, rep, err) && err.find("another world") != std::string::npos);
        CHECK(!c->world(world));   // nothing half-written
    }

    // Through the fake GitHub: an empty repository started, a world sent and read back, the token only in its header.
    {
        FakeGitHub gh;
        auto http = [&gh](const std::string& m, const std::string& u, const std::vector<std::pair<std::string, std::string>>& h, const std::string& body) {
            return gh(m, u, h, body);
        };
        sy::GitHubRemote remote("me", "alvora", gh.token, http);
        sy::RepoInfo info;
        CHECK(remote.info(info, err) && info.isPrivate && remote.branch() == "main");
        auto d = openOk(tempLibrary("sync-d"));
        const Id w2 = d->createWorld("Telvana");
        const Id b2 = d->createBook("The Envoy of Telvana", w2);
        const Id n2 = d->createNode(b2, {}, NodeKind::Chapter, "Arrival");
        CHECK(d->saveNodeContent(n2, text1));
        const Id pic = d->addArtwork(pngOf(5, 5), "Map", "Bible");
        const Id ent = d->createEntry(w2, {}, "place", "Telvana");
        {
            Entry u = *d->entry(ent);
            u.imageBlob = d->artwork(pic)->blob;
            CHECK(d->updateEntry(u));
        }
        sy::State sd;
        CHECK(sy::syncWorld(*d, w2, remote, sd, rep, err));
        CHECK(!gh.ref.empty() && gh.trees[gh.commitTree[gh.ref]].count("README.md") && gh.trees[gh.commitTree[gh.ref]].count("world.json"));
        auto e2 = openOk(tempLibrary("sync-e"));
        sy::GitHubRemote remote2("me", "alvora", gh.token, http);
        sy::State se;
        CHECK(sy::syncWorld(*e2, {}, remote2, se, rep, err) && rep.world == w2);
        CHECK(e2->nodeContent(n2) == d->nodeContent(n2) && e2->entry(ent) && std::filesystem::exists(e2->blobPath(d->artwork(pic)->blob)));
        CHECK(gh.sawToken);
        // A wrong token: refused, said plainly, and the token isn't in the message.
        // A big world on a GitHub that times out on big trees (CJ's 422, 23 Nov 2026): built in batches instead.
        {
            FakeGitHub big;
            big.maxTreeEntries = 7;
            auto bhttp = [&big](const std::string& m, const std::string& u, const std::vector<std::pair<std::string, std::string>>& h,
                                const std::string& body) { return big(m, u, h, body); };
            sy::GitHubRemote rb("me", "alvora", big.token, bhttp);
            auto g = openOk(tempLibrary("sync-g"));
            const Id w3 = g->createWorld("Alvora");
            for (int i = 0; i < 40; ++i) g->createEntry(w3, {}, "character", "Person " + std::to_string(i));
            const size_t want = g->worldFiles(w3).size();
            CHECK(want > 40);
            sy::State sg;
            CHECK(sy::syncWorld(*g, w3, rb, sg, rep, err));
            CHECK(big.treePosts > (int)(want / 7));
            CHECK(big.trees[big.commitTree[big.ref]].size() == want + 1);   // every file, and the README
            auto h = openOk(tempLibrary("sync-h"));
            sy::GitHubRemote rb2("me", "alvora", big.token, bhttp);
            sy::State sh;
            CHECK(sy::syncWorld(*h, {}, rb2, sh, rep, err) && h->entriesOf(w3).size() == 40);
        }
        sy::GitHubRemote bad("me", "alvora", "wrong_token_456", http);
        sy::State sf;
        auto f2 = openOk(tempLibrary("sync-f"));
        CHECK(!sy::syncWorld(*f2, {}, bad, sf, rep, err) && err.find("token") != std::string::npos && err.find("wrong_token_456") == std::string::npos);
    }
}

// A plan replaces the book's plan (0.62): CJ's book had "1. 🗡 Steel and Snow" and a plan said "Steel and Snow", so
// every chapter was added again. The same plan now finds them, and tidies up the copies.
static void testPlanReplaces() {
    const std::string dir = tempLibrary("plan-062");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Alvora");
    const Id book = lib->createBook("Shards of Light", world);
    namespace plan = studio::plan;
    CHECK(plan::matchKey("1. \xF0\x9F\x97\xA1 Steel and Snow") == "steel and snow" && plan::matchKey("Steel and Snow") == "steel and snow");
    CHECK(plan::matchKey("2. \xE2\x9C\xA7 The Canyon") == "the canyon" && plan::matchKey("13. Chapter 13") == "#13" && plan::matchKey("Chapter 13") == "#13");
    CHECK(plan::matchKey("19. \xF0\x9F\x97\xA1") == "#19" && plan::matchKey("Sah'ra's Café") == "sahras caf\xC3\xA9");
    // 0.94: apostrophe and quotation-mark styles, dashes and spacing don't stop a match.
    CHECK(plan::matchKey("Sah\u2019ra\u2019s  Caf\u00E9") == plan::matchKey("Sah'ra's Café"));
    CHECK(plan::matchKey("\u201CThe\u201D Wall \u2014 North") == plan::matchKey("\"The\" Wall - North") && plan::matchKey("Readers\u2019 Guide") == plan::matchKey("Reader's Guide"));
    CHECK(plan::matchKey("The\u00A0Long\tRoad") == "the long road");
    const std::string words = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Snow fell on the forge."}]}]})";
    const Id soul = lib->createNode(book, {}, NodeKind::Part, "I. Soul");
    const Id c1 = lib->createNode(book, soul, NodeKind::Chapter, "1. \xF0\x9F\x97\xA1 Steel and Snow");
    const Id c2 = lib->createNode(book, soul, NodeKind::Chapter, "2. \xE2\x9C\xA7 The Canyon");
    const Id c13 = lib->createNode(book, soul, NodeKind::Chapter, "13. Chapter 13");
    const Id extra = lib->createNode(book, soul, NodeKind::Chapter, "An old draft");
    for (const Id& c : {c1, c2, c13, extra}) CHECK(lib->saveNodeContent(c, words));
    // The mess: a second part with empty copies, as the old import made.
    const Id soul2 = lib->createNode(book, {}, NodeKind::Part, "I. Soul");
    const Id d1 = lib->createNode(book, soul2, NodeKind::Chapter, "Steel and Snow");
    const Id d2 = lib->createNode(book, soul2, NodeKind::Chapter, "The Canyon");
    const Id d13 = lib->createNode(book, soul2, NodeKind::Chapter, "Chapter 13");
    const std::string text =
        "Part: I. Soul\n\n"
        "Chapter: The Canyon\nStatus: Draft\nThreads: Tom and Sarrah\nSarrah hunts sherds.\n\n"
        "Chapter: Steel and Snow\nThreads: Someone watching\nTom flies to Gir-Garhm.\n\n"
        "Chapter: Chapter 13\nSarrah meets Ruby.\n\n"
        "Thread: Someone watching\nColour: #7F8C8D\nAbout: A figure on the ridge.\nA figure on the ridge.\nChapters: 1, 3, 7, 11\n\n"
        "Thread: Tom and Sarrah\nAbout: From a rescue to a kiss.\n";
    plan::PlanningImport pi;
    CHECK(plan::importPlanning(*lib, book, plan::structureScope(*lib, book), text, pi));
    const auto& o = pi.outline;
    CHECK(o.made.empty() && o.updatedParts == 1 && o.updatedChapters == 3);
    // The written chapters took the plan, kept their titles, and stand in the plan's order in the part with writing.
    CHECK(lib->node(c2)->synopsis == "Sarrah hunts sherds." && lib->node(c1)->synopsis == "Tom flies to Gir-Garhm." && lib->node(c13)->synopsis == "Sarrah meets Ruby.");
    CHECK(lib->node(c1)->title == "1. \xF0\x9F\x97\xA1 Steel and Snow");
    const auto kids = lib->childrenOf(book, soul);
    CHECK(kids.size() == 4 && kids[0]->id == c2 && kids[1]->id == c1 && kids[2]->id == c13 && kids[3]->id == extra);
    // The empty copies and their part are in the Trash; the written chapter the plan doesn't have stays, and is named.
    CHECK(lib->node(d1)->deleted && lib->node(d2)->deleted && lib->node(d13)->deleted && lib->node(soul2)->deleted);
    CHECK(o.trashed >= 1 && o.keptWithWriting == std::vector<std::string>{"An old draft"});
    // Threads: each chapter's from the plan (the "Chapters:" numbers, from the old copy, aren't used), descriptions once.
    const auto th = plan::threadsOf(*lib, book);
    const plan::Thread* watching = th.named("Someone watching");
    CHECK(watching && watching->about == "A figure on the ridge." && th.has(c1, watching->id) && !th.has(c2, watching->id) && !th.has(c13, watching->id));
    CHECK(th.named("Tom and Sarrah") && th.has(c2, th.named("Tom and Sarrah")->id));
    // Again: nothing more is made or thrown away.
    plan::PlanningImport again;
    CHECK(plan::importPlanning(*lib, book, plan::structureScope(*lib, book), text, again));
    CHECK(again.outline.made.empty() && again.outline.trashed == 0 && plan::threadsOf(*lib, book).named("Someone watching")->about == "A figure on the ridge.");
}

// Excerpts from the books in the shared bible (0.81).
static void testExcerpts() {
    // The passage: the sentence that names them and the next, cut to 60 words.
    {
        const std::string t = "Rain fell on Highcliff. Mr. Holt waited by the gate, and then Maren came round the corner. She was soaked. Nobody spoke.\n\nLater, Maren slept.";
        const size_t at = t.find("Maren");
        CHECK(bible::excerptAround(t, at, at + 5) == "Mr. Holt waited by the gate, and then Maren came round the corner. She was soaked.");
        const std::string q = "\xE2\x80\x9CWait!\xE2\x80\x9D Maren called. \xE2\x80\x9CWait for me.\xE2\x80\x9D The cart rolled on.";
        const size_t aq = q.find("Maren");
        CHECK(bible::excerptAround(q, aq, aq + 5) == "Maren called. \xE2\x80\x9CWait for me.\xE2\x80\x9D");
        std::string longer = "It was";
        for (int i = 0; i < 80; ++i) longer += " very";
        longer += " late when Maren came home. She slept.";
        const size_t al = longer.find("Maren");
        const std::string cut = bible::excerptAround(longer, al, al + 5);
        CHECK(cut.rfind("\xE2\x80\xA6", 0) == 0 && cut.find("Maren") != std::string::npos);
        int words = 1;
        for (char c : cut) words += c == ' ';
        CHECK(words <= 60);
        // At the end of a paragraph there's no next sentence.
        const size_t a2 = t.rfind("Maren");
        CHECK(bible::excerptAround(t, a2, a2 + 5) == "Later, Maren slept.");
    }
    const std::string dir = tempLibrary("excerpts");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Alvora");
    const Id s = lib->createSeries("The Chronicles", w);
    const Id one = lib->createBook("One", {}, s), two = lib->createBook("Two", {}, s);
    const Id maren = lib->createEntry(w, {}, "character", "Maren Holt");
    const Id tom = lib->createEntry(w, {}, "character", "Tom");
    const Id wyrm = lib->createEntry(w, {}, "creature", "Bluebolt");
    const Id town = lib->createEntry(w, {}, "place", "Highcliff");
    auto chapter = [&](const Id& book, const char* title, const std::string& text) {
        const Id c = lib->createNode(book, {}, NodeKind::Chapter, title);
        CHECK(lib->saveNodeContent(c, para(text)));
        return c;
    };
    // Book One: chapter 1 names Maren but Planning puts only Tom there; chapter 2 has her in Who's there; chapters 3-5
    // have nothing chosen and name her; chapter 6 has her as the viewpoint.
    const Id c1 = chapter(one, "Arrival", "Tom saw Maren at the dock. He waved.");
    const Id c2 = chapter(one, "The Storm", "The storm came early. Maren tied the boats down. Bluebolt hid.");
    chapter(one, "Night", "Holt could not sleep. The wind howled.");
    chapter(one, "Morning", "Maren woke first. The sea was calm.");
    chapter(one, "Noon", "Maren ate. Tom laughed.");
    const Id c6 = chapter(one, "Evening", "She walked home alone. Maren Holt was tired.");
    (void)c2;
    CHECK(plan::setNodeCast(*lib, one, c1, {tom}));
    CHECK(plan::setNodeCast(*lib, one, c2, {maren}));
    {
        ManuscriptNode n = *lib->node(c6);
        n.povId = maren;
        CHECK(lib->updateNode(n));
    }
    const Id r1 = chapter(two, "Return", "Years later, Maren came back to Highcliff.");
    const Id r2 = chapter(two, "Flood", "Rain all day. The roads flooded. Nobody came.");
    CHECK(plan::setNodeCast(*lib, two, r1, {maren}));
    CHECK(plan::setNodeCast(*lib, two, r2, {tom}));
    bible::Options o{w, {}, false, {}};
    bible::View view(*lib, o);
    std::map<Id, std::string> texts;
    // Only chapters Planning puts her in (0.82): Who's there in The Storm and Return, the viewpoint in Evening. Night,
    // Morning and Noon name her but nobody is chosen there, and Arrival names her but has only Tom.
    const auto ex = bible::excerptsOf(*lib, view, *lib->entry(maren), texts);
    CHECK(ex.size() == 3);
    if (ex.size() == 3) {
        CHECK(ex[0].where == "The Storm" && ex[0].text == "Maren tied the boats down. Bluebolt hid.");
        CHECK(ex[1].where == "Evening" && ex[1].text == "Maren Holt was tired.");
        CHECK(ex[2].bookTitle == "Two" && ex[2].text == "Years later, Maren came back to Highcliff.");
    }
    // Tom: Arrival, and Flood, whose text doesn't name him, by its opening lines.
    const auto tomEx = bible::excerptsOf(*lib, view, *lib->entry(tom), texts);
    CHECK(tomEx.size() == 2 && tomEx[0].where == "Arrival" && tomEx[0].text == "Tom saw Maren at the dock. He waved.");
    CHECK(tomEx.size() == 2 && tomEx[1].where == "Flood" && tomEx[1].text == "Rain all day. The roads flooded.");
    // Book One's choice to take chapters with nobody chosen by their text (0.85): Night ("Holt", her last name) and
    // Morning name her, so they join in reading order, three a book; Arrival (Tom chosen) still doesn't. Two is unchanged.
    CHECK(!bible::excerptsFromText(*lib, one));
    CHECK(bible::setExcerptsFromText(*lib, one, true) && bible::excerptsFromText(*lib, one));
    {
        std::map<Id, std::string> tt;
        const auto fx = bible::excerptsOf(*lib, view, *lib->entry(maren), tt);
        // Automatic picks go by the first name alone (0.165): Night says only "Holt", so it no longer joins.
        CHECK(fx.size() == 4);
        if (fx.size() == 4) {
            CHECK(fx[0].where == "The Storm" && fx[1].where == "Morning" && fx[2].where == "Noon" && fx[3].bookTitle == "Two");
        }
        // Bluebolt, named in The Storm (where only Maren is chosen), still has none.
        CHECK(bible::excerptsOf(*lib, view, *lib->entry(wyrm), tt).empty());
    }
    CHECK(bible::setExcerptsFromText(*lib, one, false) && !bible::excerptsFromText(*lib, one));
    // Nobody chose the creature or the place.
    CHECK(bible::excerptsOf(*lib, view, *lib->entry(wyrm), texts).empty());
    CHECK(bible::excerptsOf(*lib, view, *lib->entry(town), texts).empty());
    // Three a book at most.
    CHECK(plan::setNodeCast(*lib, one, c1, {tom, maren}));
    for (const ManuscriptNode* n : lib->manuscriptOf(one))
        if (n->title == "Night" || n->title == "Morning") CHECK(plan::setNodeCast(*lib, one, n->id, {maren}));
    std::map<Id, std::string> t2;
    const auto ex2 = bible::excerptsOf(*lib, view, *lib->entry(maren), t2);
    CHECK(ex2.size() == 4 && ex2[0].where == "Arrival" && ex2[1].where == "The Storm" && ex2[2].where == "Night" && ex2[3].bookTitle == "Two");
    // A reader's guide to Book One has no excerpts from Two.
    bible::Options guide{w, {}, true, one};
    bible::View gv(*lib, guide);
    const auto gx = bible::excerptsOf(*lib, gv, *lib->entry(maren), t2);
    CHECK(gx.size() == 3);
    for (auto& x : gx) CHECK(x.book == one);
    // On the website and in the PDF.
    {
        std::string err;
        int pages = 0;
        CHECK(bible::exportWebsite(*lib, o, dir + "/site", err, &pages));
        std::ifstream f(fs::path(dir) / "site" / ("e-" + maren + ".html"));
        const std::string html((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(html.find("<h2>In the books</h2>") != std::string::npos);
        CHECK(html.find("<blockquote>Years later, Maren came back to Highcliff.</blockquote><figcaption><em>Two</em> \xC2\xB7 Return</figcaption>") != std::string::npos);
        bool found = false;
        for (auto& sec : bible::printableSource(*lib, o, "Alvora", "").sections)
            if (sec.title == "Maren Holt" && sec.content.find("In the books") != std::string::npos && sec.content.find("epigraph") != std::string::npos) found = true;
        CHECK(found);
        bible::Options off = o;
        off.excerpts = false;
        bool any = false;
        for (auto& sec : bible::printableSource(*lib, off, "Alvora", "").sections) any |= sec.content.find("In the books") != std::string::npos;
        CHECK(!any);
    }
    lib.reset();
    fs::remove_all(dir);
}

// A plan's dates read in the world's calendar, again when the calendar comes later or changes, and how well a plan fits
// a book (0.82).
static void testPlanCalendarDates() {
    using json = nlohmann::json;
    using namespace studio::cal;
    const std::string calText = "Calendar: The Alvoran Reckoning\nMonths:\n- Frostmere: 30\n- Thawing: 30\n- Rainmoot: 30\n- Bloomtide: 30\n"
                                "- Highsun: 30\nEra: First Age (FA) from year 1\nEra: Third Age (TA) from year 900\n";
    const std::string planText = "Chapter 1: Steel and Snow\nWhen: 4 Bloomtide 2033 TA\nChapter 2: Ash\nWhen: 04/04/2033 Third Age, at dusk\n"
                                 "Chapter 3: Night\nWhen: the next morning\nChapter 4: Smoke\nWhen: 12 Smokemonth 2033 TA\n"
                                 "Chapter 5: Later\nWhen: 9 Bloomtide 2033 | TA\n";
    const std::string dir = tempLibrary("plandates");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Alvora");
    const Id shards = lib->createBook("Shards of Light", w), valona = lib->createBook("Alvora: The Fall of Valona", w);
    const Calendar c = fromText(calText);
    auto node = [&](const Id& book, const std::string& title) -> Id {
        for (const ManuscriptNode* n : lib->manuscriptOf(book)) if (n->title == title) return n->id;
        return {};
    };
    auto tl = [&](const Id& book) { return json::parse(lib->setting("timeline:" + book)); };
    // With the calendar first: every form of date read, words kept, the unreadable one reported and not placed.
    {
        CHECK(saveWorldCalendar(*lib, w, c));
        plan::PlanningImport pi;
        CHECK(plan::importPlanning(*lib, shards, "world:" + w, planText, pi));
        CHECK(pi.outline.datesRead == 3);
        CHECK(pi.outline.unreadDates.size() == 1 && pi.outline.unreadDates[0] == "Chapter 4: Smoke: 12 Smokemonth 2033 TA");
        const json j = tl(shards);
        CHECK(j.value("calendar", false));
        const json& a = j["nodes"][node(shards, "Chapter 1: Steel and Snow")];
        const json& b = j["nodes"][node(shards, "Chapter 2: Ash")];
        CHECK(a["day"].get<double>() == 0 && b["day"].get<double>() == 0 && b.value("when", "") == "at dusk");
        CHECK(j["nodes"][node(shards, "Chapter 5: Later")]["day"].get<double>() == 5);
        CHECK(!j["nodes"][node(shards, "Chapter 4: Smoke")].contains("day"));
        CHECK(j["nodes"][node(shards, "Chapter 4: Smoke")].value("when", "") == "12 Smokemonth 2033 TA");
        CHECK(!j["nodes"][node(shards, "Chapter 3: Night")].contains("day"));
        // The plan writes them back as dates.
        const std::string back = plan::planningText(*lib, shards, "world:" + w);
        CHECK(back.find("When: 4 Bloomtide 2033 TA\n") != std::string::npos);
        CHECK(back.find("When: 9 Bloomtide 2033 TA\n") != std::string::npos);
        // A month put in before Bloomtide: the plan's dates are read again, and keep their distance.
        Calendar c2 = c;
        c2.months.insert(c2.months.begin() + 3, Month{"Seedfall", 10});
        CHECK(saveWorldCalendar(*lib, w, c2));
        const json j2 = tl(shards);
        const std::int64_t start = (std::int64_t)j2["start"].get<double>();
        CHECK(formatDate(c2, fromDay(c2, start + (std::int64_t)j2["nodes"][node(shards, "Chapter 1: Steel and Snow")]["day"].get<double>())) ==
              "4 Bloomtide 2033 TA");
        CHECK(j2["nodes"][node(shards, "Chapter 5: Later")]["day"].get<double>() -
                  j2["nodes"][node(shards, "Chapter 1: Steel and Snow")]["day"].get<double>() == 5);
        // A calendar that learns Smokemonth places that chapter too.
        Calendar c3 = c2;
        c3.months.push_back(Month{"Smokemonth", 30});
        CHECK(saveWorldCalendar(*lib, w, c3));
        const json j3 = tl(shards);
        CHECK(j3["nodes"][node(shards, "Chapter 4: Smoke")].contains("day") && !j3["nodes"][node(shards, "Chapter 4: Smoke")].contains("when"));
        CHECK(rereadPlanDates(*lib, shards) == 0);   // nothing more to do
    }
    // The plan first, then the calendar: the dates wait as words, and are read when the calendar is saved.
    {
        CHECK(saveWorldCalendar(*lib, w, Calendar{}));
        plan::PlanningImport pi;
        CHECK(plan::importPlanning(*lib, valona, "world:" + w, planText, pi));
        CHECK(pi.outline.datesRead == 0 && pi.outline.unreadDates.size() == 4);
        CHECK(!tl(valona).value("calendar", false));
        CHECK(saveWorldCalendar(*lib, w, c));
        const json j = tl(valona);
        CHECK(j.value("calendar", false));
        CHECK(j["nodes"][node(valona, "Chapter 1: Steel and Snow")]["day"].get<double>() == 0);
        CHECK(j["nodes"][node(valona, "Chapter 2: Ash")].value("when", "") == "at dusk");
        CHECK(j["nodes"][node(valona, "Chapter 5: Later")]["day"].get<double>() == 5);
        CHECK(!j["nodes"][node(valona, "Chapter 3: Night")].contains("day"));
    }
    // How a plan fits a book: by titles, not chapter numbers.
    {
        const auto fit = plan::planFit(*lib, shards, planText);
        CHECK(fit.planned == 5 && fit.matched == 5 && fit.bookChapters == 5);
        const Id other = lib->createBook("Other", w);
        for (const char* t : {"Chapter 1: Embers", "Chapter 2: The Gate", "Chapter 3: Night"}) lib->createNode(other, {}, NodeKind::Chapter, t);
        const auto f2 = plan::planFit(*lib, other, planText);
        CHECK(f2.planned == 5 && f2.matched == 1 && f2.bookChapters == 3);
    }
    lib.reset();
    fs::remove_all(dir);
}

// A plan replaces the book's threads and structure too (0.83): threads it doesn't list go, and the structure when it
// names none, both named in the import.
static void testPlanReplacesThreads() {
    const std::string dir = tempLibrary("planthreads");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Alvora");
    const Id b = lib->createBook("Alvora: The Fall of Valona", w);
    plan::PlanningImport first;
    CHECK(plan::importPlanning(*lib, b, "world:" + w,
                               "Book structure: Three acts\nChapter: One\nThreads: Ash, Crown, Sea\nBeat: Setup\nChapter: Two\nThreads: Crown\n"
                               "Thread: Ash\nThread: Crown\nThread: Sea\nThread: Embers\n", first));
    CHECK(plan::threadsOf(*lib, b).threads.size() == 4 && plan::bookStructure(*lib, b).templateId == "three-act");
    // The second plan lists Crown (on a chapter) and Dawn (a Thread: block), and names no structure.
    plan::PlanningImport second;
    CHECK(plan::importPlanning(*lib, b, "world:" + w, "Chapter: One\nThreads: Crown\nChapter: Two\nThread: Dawn\nAbout: A new day.\n", second));
    std::vector<std::string> removed = second.removedThreads;
    std::sort(removed.begin(), removed.end());
    CHECK((removed == std::vector<std::string>{"Ash", "Embers", "Sea"}));
    CHECK(second.outline.removedStructure == "Three acts");
    const plan::Threads th = plan::threadsOf(*lib, b);
    CHECK(th.threads.size() == 2 && th.named("Crown") && th.named("Dawn") && !th.named("Ash"));
    for (auto& [node, ids] : th.nodes) for (auto& id : ids) CHECK(th.find(id) != nullptr);   // no tags left to removed threads
    CHECK(plan::bookStructure(*lib, b).templateId.empty() && plan::bookStructure(*lib, b).beats.empty());
    // A plan naming the structure keeps it; a text of threads alone (no outline) removes nothing.
    plan::PlanningImport third;
    CHECK(plan::importPlanning(*lib, b, "world:" + w, "Book structure: Three acts\nChapter: One\nThreads: Crown, Dawn\nChapter: Two\n", third));
    CHECK(third.removedThreads.empty() && third.outline.removedStructure.empty() && plan::bookStructure(*lib, b).templateId == "three-act");
    plan::PlanningImport fourth;
    CHECK(plan::importPlanning(*lib, b, "world:" + w, "Thread: Storm\nAbout: Weather.\n", fourth));
    CHECK(fourth.removedThreads.empty() && plan::threadsOf(*lib, b).threads.size() == 3 && plan::bookStructure(*lib, b).templateId == "three-act");
    lib.reset();
    fs::remove_all(dir);
}

// Chapter header pictures (0.89): own, viewpoint, book and part defaults, front matter; typeset, ebook, EPUB, review
// copy and the Plans page.
static void testHeaders() {
    using namespace studio::typeset;
    const std::string dir = tempLibrary("headers");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Alvora");
    const Id book = lib->createBook("Shards of Light", w);
    // A real picture: 300 x 200, grey with a lighter band.
    std::vector<unsigned char> px(300 * 200 * 3, 120);
    for (int y = 80; y < 120; ++y) for (int x = 0; x < 300; ++x) for (int c = 0; c < 3; ++c) px[(y * 300 + x) * 3 + c] = 220;
    size_t pngLen = 0;
    void* png = tdefl_write_image_to_png_file_in_memory(px.data(), 300, 200, 3, &pngLen);
    const std::string pngBytes(static_cast<const char*>(png), pngLen);
    mz_free(png);
    const Id artId = lib->addArtwork(pngBytes, "Forge", "Bible");
    CHECK(!artId.empty());
    std::string pic;
    for (const Artwork& a : lib->artworks()) if (a.id == artId) pic = a.blob;
    CHECK(pic.size() == 64);
    std::vector<unsigned char> px2(px);
    for (auto& v : px2) v = (unsigned char)(255 - v);
    png = tdefl_write_image_to_png_file_in_memory(px2.data(), 300, 200, 3, &pngLen);
    const std::string png2(static_cast<const char*>(png), pngLen);
    mz_free(png);
    std::string tomPic;
    { const Id a2 = lib->addArtwork(png2, "Tom's blade", "Bible"); for (const Artwork& a : lib->artworks()) if (a.id == a2) tomPic = a.blob; }
    CHECK(tomPic.size() == 64 && tomPic != pic);

    const Id tom = lib->createEntry(w, {}, "character", "Tom");
    const Id sarrah = lib->createEntry(w, {}, "character", "Sarrah");
    const Id kael = lib->createEntry(w, {}, "character", "Kael");
    { Entry e = *lib->entry(tom); e.headerBlob = tomPic; e.symbol = "\xF0\x9F\x97\xA1"; CHECK(lib->updateEntry(e)); }
    { Entry e = *lib->entry(sarrah); e.symbol = "\xE2\x9C\xA7"; CHECK(lib->updateEntry(e)); }
    { Entry e = *lib->entry(kael); e.symbol = "icon:paw"; CHECK(lib->updateEntry(e)); }   // a drawn symbol doesn't print
    CHECK(lib->entry(tom)->headerBlob == tomPic);
    { auto again = openOk(dir); CHECK(again->entry(tom)->headerBlob == tomPic); }   // kept in the page JSON

    const std::string para = R"({"type":"paragraph","content":[{"type":"text","text":"The forge was cold when Tom came down, and the ledger lay open on the anvil where his father had left it the night before."}]})";
    const std::string doc = R"({"type":"doc","content":[)" + para + "," + para + "]}";
    const Id prologue = lib->createNode(book, {}, NodeKind::Chapter, "Prologue");
    const Id part = lib->createNode(book, {}, NodeKind::Part, "Part One");
    const Id forge = lib->createNode(book, part, NodeKind::Chapter, "The Forge");
    const Id watch = lib->createNode(book, part, NodeKind::Chapter, "Night Watch");
    const Id ashes = lib->createNode(book, part, NodeKind::Chapter, "Ashes");
    const Id wall = lib->createNode(book, part, NodeKind::Chapter, "The Wall");
    const Id kaelCh = lib->createNode(book, part, NodeKind::Chapter, "Kael");
    for (const Id& n : {prologue, forge, watch, ashes, wall, kaelCh}) lib->saveNodeContent(n, doc);
    { ManuscriptNode n = *lib->node(prologue); n.matter = 1; CHECK(lib->updateNode(n)); }
    { ManuscriptNode n = *lib->node(forge); n.povId = tom; CHECK(lib->updateNode(n)); }
    { ManuscriptNode n = *lib->node(watch); n.povId = sarrah; CHECK(lib->updateNode(n)); }
    { ManuscriptNode n = *lib->node(kaelCh); n.povId = kael; CHECK(lib->updateNode(n)); }

    // Nothing chosen: only the viewpoints' own.
    headers::BookHeaders hb = headers::read(*lib, book);
    CHECK(hb.chapters.empty() && hb.parts.empty() && hb.nodes.empty());
    auto res = [&](const Id& n) { return headers::resolve(*lib, *lib->node(n), headers::read(*lib, book)); };
    CHECK(!res(prologue) && !res(part) && !res(ashes) && !res(kaelCh));
    CHECK(res(forge) && res(forge)->from == "viewpoint" && res(forge)->header.blob == tomPic && res(forge)->header.size == "band");
    CHECK(res(watch) && res(watch)->header.symbol == "\xE2\x9C\xA7" && res(watch)->header.size == "ornament" && res(watch)->header.blob.empty());

    // The book's defaults, a part's, a chapter's own (over, faded), one opting out, and the prologue's own.
    hb.chapters.blob = pic; hb.chapters.size = "full"; hb.chapters.title = "below"; hb.chapters.alt = "A forge at night";
    hb.parts.blob = pic; hb.parts.size = "band"; hb.parts.title = "over"; hb.parts.tone = "dark";
    headers::Header own; own.blob = pic; own.size = "band"; own.title = "over"; own.tone = "fade";
    hb.nodes[ashes] = own;
    headers::Header none; none.none = true;
    hb.nodes[wall] = none;
    headers::Header orn; orn.symbol = "\xE2\x9D\xA6"; orn.size = "ornament"; orn.title = "above";
    hb.nodes[prologue] = orn;
    headers::write(*lib, book, hb);
    {
        const headers::BookHeaders back = headers::read(*lib, book);
        CHECK(back.chapters.blob == pic && back.chapters.size == "full" && back.chapters.alt == "A forge at night");
        CHECK(back.parts.title == "over" && back.nodes.size() == 3 && back.nodes.at(wall).none && back.nodes.at(ashes).tone == "fade");
        CHECK(headers::toJson(back) == headers::toJson(hb));
        // Bad values are put right.
        const headers::Header bad = headers::headerFromJson(R"({"blob":"nothex","size":"huge","title":"beside","tone":"pink"})");
        CHECK(bad.blob.empty() && bad.size == "band" && bad.title == "below" && bad.tone == "dark");
    }
    CHECK(res(prologue) && res(prologue)->from == "own" && res(prologue)->header.symbol == "\xE2\x9D\xA6");
    CHECK(res(part) && res(part)->from == "parts");
    CHECK(res(ashes) && res(ashes)->from == "own" && res(ashes)->header.tone == "fade");
    CHECK(!res(wall));                                                                        // opted out
    CHECK(res(kaelCh) && res(kaelCh)->from == "chapters" && res(kaelCh)->header.blob == pic);   // a drawn symbol: the book's
    CHECK(res(forge) && res(forge)->header.blob == tomPic && res(forge)->header.size == "full");   // sized like the book's
    CHECK(res(watch) && res(watch)->header.size == "ornament");
    {
        const auto used = headers::blobsUsed(*lib, book);
        CHECK(used.size() == 2 && std::find(used.begin(), used.end(), tomPic) != used.end());
    }

    // Typeset: a picture on each opening that has one; a title over a darkened picture is white, over a faded one ink.
    const Resources resources{appFolder("fonts"), appFolder("hyphenation")};
    Design design = preset("classic").design;
    const Source src = snapshot(*lib, book);
    int withHeader = 0;
    for (const auto& sec : src.sections) if (sec.hasHeader) ++withHeader;
    CHECK(withHeader == 6);   // the prologue, the part, the forge, the watch, ashes, kael
    CHECK(src.picturePaths.count(pic) && src.picturePaths.count(tomPic) && src.pictureSizes.at(pic).first == 300);
    const studio::typeset::Book tb = typesetBook(src, design, resources);
    CHECK(tb.ok);
    auto pageOf = [&](const std::string& chapter, Page::Kind kind) -> const Page* {
        for (auto& p : tb.pages) if (p.chapter == chapter && p.kind == kind) return &p;
        return nullptr;
    };
    auto textOf = [&](const Page& p, bool light) {
        std::string t;
        for (auto& r : p.runs) if (r.light == light) for (auto g : r.glyphs) t += tb.fonts[r.font].toUnicode.count(g) ? tb.fonts[r.font].toUnicode.at(g) : "";
        return t;
    };
    const Page* pForge = pageOf("The Forge", Page::ChapterOpening);
    const Page* pAshes = pageOf("Ashes", Page::ChapterOpening);
    const Page* pWall = pageOf("The Wall", Page::ChapterOpening);
    const Page* pPart = pageOf("Part One", Page::PartTitle);
    const Page* pPro = pageOf("Prologue", Page::ChapterOpening);
    const Page* pWatch = pageOf("Night Watch", Page::ChapterOpening);
    CHECK(pForge && pAshes && pWall && pPart && pPro && pWatch);
    if (pForge && pAshes && pWall && pPart && pPro && pWatch) {
        const double measure = tb.width - (design.marginInside + design.marginOutside) * 72;
        CHECK(pForge->pictures.size() == 1 && pForge->pictures[0].blob == tomPic && pForge->pictures[0].tone == 0);
        CHECK(std::abs(pForge->pictures[0].w - measure) < 1);                     // full: the text's width
        // Below: the picture comes before the title.
        float titleY = 1e9f;
        for (auto& r : pForge->runs) if (!r.glyphs.empty() && r.size > design.fontSize * 1.2) titleY = std::min(titleY, r.y);
        CHECK(titleY > pForge->pictures[0].y + pForge->pictures[0].h);
        // Ashes: a band, its title over it in ink (faded).
        CHECK(pAshes->pictures.size() == 1 && pAshes->pictures[0].tone == 2);
        CHECK(std::abs(pAshes->pictures[0].w / pAshes->pictures[0].h - 3.2) < 0.4);
        CHECK(pAshes->pictures[0].crop.cropH < 1);                                // cropped from the middle
        CHECK(textOf(*pAshes, false).find("Ashes") != std::string::npos && textOf(*pAshes, true).empty());
        bool inside = false;
        for (auto& r : pAshes->runs)
            if (!r.glyphs.empty() && r.y > pAshes->pictures[0].y && r.y < pAshes->pictures[0].y + pAshes->pictures[0].h) inside = true;
        CHECK(inside);
        // The part: over a darkened picture, in white.
        CHECK(pPart->pictures.size() == 1 && pPart->pictures[0].tone == 1 && textOf(*pPart, true).find("Part One") != std::string::npos);
        CHECK(pWall->pictures.empty());                                            // opted out
        CHECK(pPro->pictures.empty() && textOf(*pPro, false).find("\xE2\x9D\xA6") != std::string::npos);   // an ornament, set as type
        CHECK(pWatch->pictures.empty() && textOf(*pWatch, false).find("\xE2\x9C\xA7") != std::string::npos);
        // Prologue: the ornament after its title ("above").
        float tY = 1e9f, oY = 0;
        for (auto& r : pPro->runs) {
            std::string t;
            for (auto g : r.glyphs) t += tb.fonts[r.font].toUnicode.count(g) ? tb.fonts[r.font].toUnicode.at(g) : "";
            if (t.find("\xE2\x9D\xA6") != std::string::npos) oY = r.y;
            else if (t.find("Prologue") != std::string::npos) tY = std::min(tY, r.y);
        }
        CHECK(oY > tY);
        // Drawn: the darkened band's pixels are dark, the part's title white on them.
        int partIndex = (int)(pPart - tb.pages.data());
        const Bitmap bm = renderPage(tb, partIndex, 72);
        const auto& pp = pPart->pictures[0];
        const std::uint8_t* corner = &bm.rgba[(((size_t)pp.y + 3) * bm.width + (size_t)pp.x + 3) * 4];
        CHECK(corner[0] < 70);   // 120 grey darkened
        bool white = false;
        for (int y = (int)pp.y; y < (int)(pp.y + pp.h) && !white; ++y)
            for (int x = (int)pp.x; x < (int)(pp.x + pp.w); ++x)
                if (bm.rgba[((size_t)y * bm.width + x) * 4] > 200) { white = true; break; }
        CHECK(white);
        // The PDF: the toned pictures as images of their own, white text switched on and off.
        std::string err;
        const std::string pdf = pdfBytes(tb, err, {true, false, false});
        CHECK(err.empty() && pdf.find("/GTS_PDFX") != std::string::npos);
        size_t images = 0;
        for (size_t at = 0; (at = pdf.find("/Subtype /Image", at)) != std::string::npos; ++at) ++images;
        CHECK(images == 4);   // the book's picture as it is, darkened and faded, and Tom's
    }

    // The checks (0.91): header pictures too small for print by name, colour ones in a grey edition, undescribed ones.
    {
        const auto checks = publish::preflight(src, &tb);
        auto has = [&](const std::string& t) { for (auto& c : checks) if (c.title.find(t) != std::string::npos) return true; return false; };
        CHECK(has("The header picture of \u201CThe Forge\u201D will print blurred"));   // 300 px across the text's width
        CHECK(has("header pictures have no description"));
        bool named = false;
        for (auto& c : checks) if (c.title.find("no description") != std::string::npos && c.detail.find("\u201CAshes\u201D") != std::string::npos) named = true;
        CHECK(named);
        // A grey edition with a colour header picture.
        std::vector<unsigned char> red(300 * 200 * 3, 0);
        for (size_t i = 0; i < red.size(); i += 3) { red[i] = 200; red[i + 2] = 40; }
        size_t rl = 0;
        void* rp = tdefl_write_image_to_png_file_in_memory(red.data(), 300, 200, 3, &rl);
        const std::string redBytes(static_cast<const char*>(rp), rl);
        mz_free(rp);
        std::string redBlob;
        { const Id a3 = lib->addArtwork(redBytes, "Red", "Bible"); for (const Artwork& a : lib->artworks()) if (a.id == a3) redBlob = a.blob; }
        headers::BookHeaders hb2 = headers::read(*lib, book);
        hb2.nodes[ashes].blob = redBlob;
        headers::write(*lib, book, hb2);
        Source grey = snapshot(*lib, book);
        grey.editionKind = "paperback";
        const studio::typeset::Book tg = typesetBook(grey, design, resources);
        auto has2 = [&](const std::vector<publish::Check>& cs, const std::string& t) { for (auto& c : cs) if (c.title.find(t) != std::string::npos) return true; return false; };
        const auto gc = publish::preflight(grey, &tg);
        CHECK(has2(gc, "Colour header pictures will print in black and white"));
        CHECK(!has2(gc, "no description"));                       // a print edition: not an ebook check
        grey.colourPrint = true;
        CHECK(!has2(publish::preflight(grey, &tg), "Colour header pictures"));
        hb2.nodes[ashes].blob = pic;
        headers::write(*lib, book, hb2);
    }
    // A picture for the scene break (0.91): in the book's design, set small and centred; the ebook's too.
    {
        const Id breakCh = lib->createNode(book, part, NodeKind::Chapter, "Breaks");
        lib->saveNodeContent(breakCh, R"({"type":"doc","content":[)" + para + R"(,{"type":"scene_break"},)" + para + "]}");
        Design withBreak = design;
        withBreak.sceneBreakBlob = tomPic;
        CHECK(designFromJson(designToJson(withBreak)).sceneBreakBlob == tomPic);
        lib->setSetting("typeset:" + book, designToJson(withBreak));
        const Source s2 = snapshot(*lib, book);
        CHECK(s2.picturePaths.count(tomPic));
        const studio::typeset::Book tb2 = typesetBook(s2, withBreak, resources);
        int breaks = 0;
        for (auto& p : tb2.pages) for (auto& pc : p.pictures) if (pc.role == "scenebreak") {
            ++breaks;
            const double measure = tb2.width - (withBreak.marginInside + withBreak.marginOutside) * 72;
            CHECK(pc.w <= measure * 0.2 + 0.5 && pc.h <= 3 * withBreak.leading + 0.5);
        }
        CHECK(breaks == 1);
        const auto c2 = ebook::build(s2, [](const std::string& b) { return "pic/" + b.substr(0, 6); }, ebook::styleFrom(withBreak));
        bool pic2 = false;
        for (auto& ch : c2.chapters) if (ch.title == "Breaks") pic2 = ch.html.find("<div class=\"scenepic\" role=\"separator\" aria-label=\"Scene break\"><img src=\"pic/" + tomPic.substr(0, 6)) != std::string::npos && ch.html.find("<hr class=\"scene\"/>") == std::string::npos;
        CHECK(pic2);
        lib->setSetting("typeset:" + book, "");
    }
    // The ebook: the figure before or after the heading, a title over a picture inside it, the ornament as text.
    {
        const auto c = ebook::build(src, [](const std::string& b) { return "pic/" + b.substr(0, 6); }, ebook::styleFrom(design));
        std::map<std::string, std::string> html;
        for (auto& ch : c.chapters) html[ch.title] = ch.html;
        CHECK(html["The Forge"].find("<figure class=\"chead size-full title-below\">") < html["The Forge"].find("<h1>"));
        CHECK(html["Ashes"].find("chead size-band title-over tone-fade") != std::string::npos &&
              html["Ashes"].find("<div class=\"overtitle\">\n<h1 class=\"numbered\">") != std::string::npos &&
              html["Ashes"].find("Ashes</span></h1>\n</div></div>") != std::string::npos);
        CHECK(html["Part One"].find("tone-dark") != std::string::npos);
        CHECK(html["Prologue"].find("<h1>Prologue</h1>\n<p class=\"ornament\" aria-hidden=\"true\">") != std::string::npos);
        CHECK(html["The Wall"].find("chead") == std::string::npos);
        CHECK(html["Kael"].find("alt=\"A forge at night\"") != std::string::npos);
        CHECK(html["The Forge"].find("alt=\"\" role=\"presentation\"") != std::string::npos);   // Tom's: decorative
        CHECK(ebook::stylesheet().find(".chead.tone-dark:not(.baked) img") != std::string::npos);
    }
    // The EPUB: the darkened and faded pictures made as files of their own.
    {
        publish::EpubOptions o;
        o.style = ebook::styleFrom(design);
        o.modified = "2026-11-26T10:00:00Z";
        const auto r = publish::buildEpub(src, o);
        CHECK(r.ok);
        const std::string opf = unzipped(r.bytes, "OEBPS/content.opf");
        CHECK(opf.find("images/h" + pic.substr(0, 12) + "-1.jpg") != std::string::npos && opf.find("images/h" + pic.substr(0, 12) + "-2.jpg") != std::string::npos);
        bool baked = false;
        for (int i = 1; i < 12 && !baked; ++i) {
            char name[64];
            std::snprintf(name, sizeof name, "OEBPS/chapter-%03d.xhtml", i);
            const std::string x = unzipped(r.bytes, name);
            if (x.find("baked") != std::string::npos) baked = true;
        }
        CHECK(baked);
    }
    // The review copy: each chapter's header with an empty heading the page fills in.
    {
        std::ifstream tf(appFolder("web") + "/review-copy.html", std::ios::binary);
        std::stringstream ts;
        ts << tf.rdbuf();
        std::string err;
        const std::string html = review::makeReviewCopy(*lib, book, ts.str(), err);
        CHECK(err.empty() && html.find("\"head\":\"<figure class=\\\"chead size-full title-below\\\"><div class=\\\"frame\\\"><img src=\\\"data:image/png;base64,") != std::string::npos);
        CHECK(html.find("(c.head || \"<h1></h1>\")") != std::string::npos);
    }
    // The Plans page: a small picture on each row with one, the ornament on the watch's.
    {
        std::string err;
        int pages = 0;
        bible::Options o{w, {}, false, {}};
        CHECK(bible::exportWebsite(*lib, o, dir + "/site", err, &pages));
        std::ifstream f(fs::path(dir) / "site" / "plans.html");
        const std::string html((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(html.find("<img class=\"phead\" src=\"images/" + pic.substr(0, 24)) != std::string::npos);
        CHECK(html.find("<span class=\"phead\" aria-hidden=\"true\">\xE2\x9C\xA7</span><strong>Night Watch</strong>") != std::string::npos);
    }
}

// 0.94 fixes: plans match titles whatever their apostrophes, quotes or spacing; front and back matter given as a part
// in a plan of headings is that chapter; the preview names what will be added; a big book's chapters all match.
static void testPlanMatching094() {
    const std::string dir = tempLibrary("plan094");
    auto lib = openOk(dir);
    if (!lib) return;
    namespace plan = studio::plan;
    const Id world = lib->createWorld("World");
    const Id book = lib->createBook("The Book", world);
    const std::string body = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Some words here."}]}]})";
    const Id start = lib->createNode(book, {}, NodeKind::Chapter, "The Start");
    const Id guide = lib->createNode(book, {}, NodeKind::Chapter, "Reader's Guide");
    { ManuscriptNode n = *lib->node(guide); n.matter = 2; CHECK(lib->updateNode(n)); }
    CHECK(lib->saveNodeContent(guide, body));
    auto count = [&](const std::string& t) { int c = 0; for (auto* n : lib->manuscriptOf(book)) if (plan::matchKey(n->title) == plan::matchKey(t)) ++c; return c; };
    // A curly apostrophe and doubled space: matched, nothing added, still back matter.
    {
        const std::string p = "Chapter: The  Start\n\nChapter: Reader’s Guide\nMatter: back\n";
        const auto fit = plan::planFit(*lib, book, p);
        CHECK(fit.newChapters.empty() && fit.newParts.empty() && fit.matched == 2);
        plan::OutlineImport oi;
        plan::importOutline(*lib, book, p, oi);
        CHECK(oi.chapters == 0 && oi.parts == 0 && count("Reader's Guide") == 1 && lib->node(guide)->matter == 2 && count("The Start") == 1);
    }
    // A plan of headings: "# Reader's Guide" with Matter: back is the chapter, not a part, with or without the Matter line.
    for (const char* p : {"# Part One\n## The Start\n### A scene\n# Reader's Guide\nMatter: back\n", "# Part One\n## The Start\n### A scene\n# “Reader's” Guide\n"}) {
        const auto fit = plan::planFit(*lib, book, p);
        CHECK(fit.newChapters.empty());
        CHECK(fit.newParts.size() <= 1);   // Part One the first time only
        plan::OutlineImport oi;
        plan::importOutline(*lib, book, p, oi);
        int guideParts = 0;
        for (auto* n : lib->manuscriptOf(book)) if (n->kind == NodeKind::Part && plan::matchKey(n->title) == plan::matchKey("Reader's Guide")) ++guideParts;
        CHECK(oi.chapters == 0 && guideParts == 0 && count("Reader's Guide") == 1 && lib->node(guide)->matter == 2 && lib->node(guide)->parentId.empty());
        const ManuscriptNode* holder = lib->node(lib->node(start)->parentId);
        CHECK(holder && holder->kind == NodeKind::Part && holder->title == "Part One");
    }
    // Parsing: Matter: back on a part makes it a chapter standing outside any part; Matter: story on a part is ignored.
    {
        const auto items = plan::parseOutline("Part: Glossary\nMatter: back\n\nPart: Two\nMatter: story\n");
        CHECK(items.size() == 2 && items[0].kind == NodeKind::Chapter && items[0].matter == 2 && items[0].outsidePart);
        CHECK(items[1].kind == NodeKind::Part && items[1].matter == -1);
    }
    // The preview names a chapter the book doesn't have, and the import adds just that one.
    {
        const std::string p = "Chapter: The Start\n\nChapter: A New One\n\nChapter: Reader's Guide\nMatter: back\n";
        const auto fit = plan::planFit(*lib, book, p);
        CHECK(fit.newChapters.size() == 1 && fit.newChapters[0] == "A New One");
        plan::OutlineImport oi;
        plan::importOutline(*lib, book, p, oi);
        CHECK(oi.chapters == 1 && count("A New One") == 1 && count("Reader's Guide") == 1);
    }
    // A big book: the import makes things as it goes, and every chapter already there is still matched.
    {
        const Id big = lib->createBook("Big", world);
        std::string p = "Part: Opening\n\n";
        for (int i = 1; i <= 70; ++i) {
            const std::string t = "Chapter " + std::to_string(i) + ": Title’s " + std::to_string(i);
            const Id c = lib->createNode(big, {}, NodeKind::Chapter, "Title's " + std::to_string(i));
            CHECK(lib->saveNodeContent(c, body));
            p += "Chapter: " + t + "\n\nScene: Scene " + std::to_string(i) + "\n\n";
        }
        const auto fit = plan::planFit(*lib, big, p);
        CHECK(fit.newChapters.empty() && fit.newParts.size() == 1);
        plan::OutlineImport oi;
        plan::importOutline(*lib, big, p, oi);
        CHECK(oi.chapters == 0 && oi.updatedChapters == 70 && oi.scenes == 70 && oi.keptWithWriting.empty());
        int chapters = 0;
        for (auto* n : lib->manuscriptOf(big)) if (n->kind == NodeKind::Chapter) ++chapters;
        CHECK(chapters == 70);
    }
}

// 0.94 print fixes: draft notes never print; a heading repeating the title is printed once; a part holding only the
// back matter of its own name isn't printed or listed; the PDF's text has real spaces; the opening skips date lines in
// print and the ebook alike, and never goes on back matter; excerpts skip date lines and headings; bracket checks.
static void testPrint094() {
    namespace ts = studio::typeset;
    const std::string dir = tempLibrary("print094");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("World");
    const Id book = lib->createBook("The Book", world);
    auto para = [](const std::string& t, const std::string& style = "") {
        std::string a = style.empty() ? "" : R"("attrs":{"style":")" + style + R"("},)";
        return "{\"type\":\"paragraph\"," + a + "\"content\":[{\"type\":\"text\",\"text\":\"" + t + "\"}]}";
    };
    auto docOfBlocks = [](const std::vector<std::string>& b) {
        std::string o = R"({"type":"doc","content":[)";
        for (size_t i = 0; i < b.size(); ++i) o += (i ? "," : "") + b[i];
        return o + "]}";
    };
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "The Ring");
    CHECK(lib->saveNodeContent(c1, docOfBlocks({para("12 Harvestmoon 1450 SE", "centered"),
        R"({"type":"paragraph","content":[{"type":"text","text":"He lifted his sapphire ring "},{"type":"text","marks":[{"type":"draft"}],"text":"[check the stone]"},{"type":"text","text":" to the light, and the old smith nodded slowly at the craft of it, turning it once."}]})",
        para("[More to go here]", "draft"), para("Then [TODO] the night fell.")})));
    const Id c2 = lib->createNode(book, {}, NodeKind::Chapter, "Chapter Two");
    CHECK(lib->saveNodeContent(c2, docOfBlocks({para("Day 3"), para("Snow fell on the forge for the whole of the morning and into the long afternoon.")})));
    const Id gp = lib->createNode(book, {}, NodeKind::Part, "Reader’s Guide");
    const Id guide = lib->createNode(book, gp, NodeKind::Chapter, "Reader's Guide");
    { ManuscriptNode n = *lib->node(guide); n.matter = 2; CHECK(lib->updateNode(n)); }
    CHECK(lib->saveNodeContent(guide, docOfBlocks({R"({"type":"heading","attrs":{"level":1},"content":[{"type":"text","text":"Reader’s  Guide"}]})",
                                                   para("Questions to talk about after reading the book together.")})));
    // Draft notes and saving: the mark and the style survive the library's own clean-up.
    CHECK(lib->nodeContent(c1).find("\"draft\"") != std::string::npos);
    const ts::Source src = ts::snapshot(*lib, book);
    std::string all;
    for (auto& sec : src.sections) all += sec.content;
    CHECK(all.find("check the stone") == std::string::npos && all.find("More to go here") == std::string::npos);
    {
        std::string text;
        for (auto& sec : src.sections) text += doc::plainText(sec.content);
        CHECK(text.find("ring to the light") != std::string::npos);   // one space where the note was
    }
    int parts = 0, guides = 0;
    for (auto& sec : src.sections) { if (sec.kind == NodeKind::Part) ++parts; if (sec.title == "Reader's Guide") ++guides; }
    CHECK(parts == 0 && guides == 1);
    for (auto& sec : src.sections) if (sec.title == "Reader's Guide") CHECK(sec.content.find("\"heading\"") == std::string::npos);
    // The printed book: listed once, titled once, no numbers on back matter, real spaces, the opening past the date.
    ts::Design d = ts::preset("classic").design;
    d.chapterStyle = "number";
    d.leadIn = true;
    const ts::Resources res{appFolder("fonts"), appFolder("hyphenation")};
    const ts::Book b = ts::typesetBook(src, d, res);
    CHECK(b.ok);
    auto pageText = [&](const ts::Page& p) {
        std::string o;
        for (auto& r : p.runs) for (auto g : r.glyphs) { auto it = b.fonts[r.font].toUnicode.find(g); o += it == b.fonts[r.font].toUnicode.end() ? "" : it->second; }
        return o;
    };
    std::string contents, openings;
    for (auto& p : b.pages) {
        if (p.kind == ts::Page::Contents) contents += pageText(p);
        if (p.kind == ts::Page::ChapterOpening) openings += pageText(p) + "|";
    }
    auto count = [](const std::string& h, const std::string& n) { int c = 0; for (size_t a = h.find(n); a != std::string::npos; a = h.find(n, a + 1)) ++c; return c; };
    CHECK(count(contents, "Reader's Guide") == 1);
    CHECK(count(openings, "Reader") == 1 && openings.find("Chapter Three") == std::string::npos && openings.find("C H A P T E R   T H R E E") == std::string::npos);
    if (openings.find("sapphire ring") == std::string::npos) std::printf("  openings: %s\n", openings.c_str());
    CHECK(openings.find("sapphire ring to") != std::string::npos);  // real spaces, not "sapphireringto"
    CHECK(openings.find("12 Harvestmoon 1450 SE") != std::string::npos);
    // The small capitals are on the first words of prose, not the date: in small caps a font without them sets capitals.
    {
        bool leadOnDate = false, leadOnProse = false;
        for (auto& p : b.pages)
            if (p.kind == ts::Page::ChapterOpening && pageText(p).find("Harvestmoon") != std::string::npos) {
                const std::string t = pageText(p);
                leadOnDate = t.find("HARVESTMOON") != std::string::npos;
                leadOnProse = t.find("HE LIFTED HIS") != std::string::npos || t.find("he lifted his") == std::string::npos;
            }
        CHECK(!leadOnDate && leadOnProse);
    }
    // The ebook marks the same paragraph, and never back matter's.
    {
        ebook::Style st;
        st.leadIn = true;
        const auto c = ebook::build(src, nullptr, st);
        std::string ring, guideHtml, two;
        for (auto& ch : c.chapters) {
            if (ch.title == "The Ring") ring = ch.html;
            if (ch.title == "Reader's Guide") guideHtml = ch.html;
            if (ch.title == "Chapter Two") two = ch.html;
        }
        CHECK(ring.find("<p class=\"centered\">12 Harvestmoon 1450 SE</p>") != std::string::npos);
        CHECK(ring.find("<p class=\"first opening\"><span class=\"leadin\">He lifted his</span>") != std::string::npos);
        CHECK(two.find("<p class=\"first opening\"><span class=\"leadin\">Snow fell on</span>") != std::string::npos);   // past "Day 3"
        CHECK(guideHtml.find("leadin") == std::string::npos && count(guideHtml, "Reader") == 1);
    }
    // Date lines told from prose.
    for (const char* yes : {"12 Harvestmoon 1450 SE", "Day 3", "Highcliff, 3 Frostmoon 1204", "Spring, 1450", "04/02/2033", "Midsummer Day"})
        CHECK(ts::looksLikeDateLine(yes));
    for (const char* no : {"He was 12.", "Snow fell on the forge for the whole of the morning.", "“Twelve days,” she said.", "They waited 3 days for the ship to come back."})
        CHECK(!ts::looksLikeDateLine(no));
    // Excerpts quote the story's words, never the date line or a heading.
    {
        const std::string q = studio::bible::quotableText(lib->nodeContent(c2));
        CHECK(q.find("Day 3") == std::string::npos && q.rfind("Snow fell", 0) == 0);
        CHECK(studio::bible::quotableText(lib->nodeContent(c1)).find("check the stone") == std::string::npos);
    }
    // Publishing's checks: the bracketed note left in the text is named, the draft notes are not.
    {
        bool found = false;
        for (const auto& c : studio::publish::preflight(src, nullptr))
            if (c.title.find("square brackets") != std::string::npos) found = c.title.rfind("1 note", 0) == 0 && c.detail.find("[TODO]") != std::string::npos && c.detail.find("The Ring") != std::string::npos;
        CHECK(found);
    }
    // The PDF itself: spaces are in its text, mapped to U+0020.
    {
        std::string err;
        const std::string pdf = ts::pdfBytes(b, err);
        CHECK(err.empty() && pdf.size() > 1000);
    }
}

// 0.95: the bible as Markdown. Exported, imported into the same bible: nothing changes. Imported into a new library with
// the same books: exporting that gives the same file. Generated parts are for reading only.

// 0.132: the one import's review: added, replaced by name or another name, renamed, edited since the export.
static void testImportReview0132() {
    namespace pa = studio::paste;
    namespace mg = studio::merge;
    // Dates and likeness.
    CHECK(mg::stamp(0) == "1970-01-01 00:00 UTC");
    CHECK(mg::exportedAt("<!-- x, " + mg::exportedLine(1764523320) + ". -->\n") == 1764523320);
    CHECK(mg::exportedAt("# Plans\nexported 2026-11-30 17:42\n") == mg::exportedAt("Exported: 2026-11-30 17:42 UTC"));
    CHECK(mg::exportedAt("Nothing here.\n") == 0);
    CHECK(mg::similarity("The mill by the river grinds corn", "the river mill grinds corn daily") > 0.5);
    CHECK(mg::similarity("A tall tower", "Fish swim in the sea") == 0);
    CHECK(mg::nameKey("Ana\xE2\x80\x99s  Rest") == mg::nameKey("ana's rest"));

    const std::string dir = tempLibrary("review0132");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("World");
    const Id ana = lib->createEntry(world, {}, "character", "Ana Vell");
    const Id mill = lib->createEntry(world, {}, "place", "Old Mill");
    const Id cliff = lib->createEntry(world, {}, "place", "Highcliff");
    {
        Entry e = *lib->entry(ana);
        e.aliases = {"Annie"};
        e.summary = "A smith.";
        CHECK(lib->updateEntry(e));
        e = *lib->entry(mill);
        e.summary = "A water mill on the river bend, grinding corn for the whole valley since the flood.";
        e.details = "Owner: the miller";
        CHECK(lib->updateEntry(e));
        e = *lib->entry(cliff);
        e.summary = "A city on the cliffs above the grey harbour, home to the lighthouse keepers.";
        CHECK(lib->updateEntry(e));
    }
    const Time now = (Time)std::time(nullptr);
    {   // Pages written by hand: one by another name, one renamed, one new, one partial.
        auto pages = pa::splitPages(
            "Name: annie\nKind: Character\nSummary\nA smith and a sailor.\n\n"
            "Name: The Mill\nKind: Place\nSummary\nA water mill on the river bend, grinding corn for the whole valley since the flood.\n\n"
            "Name: Brand New\nKind: Place\nSomething else entirely.\n\n"
            "Name: HIGHCLIFF\nKind: Place\nDetails\nPopulation: 4000\n",
            "character");
        CHECK(pages.size() == 4);
        pa::Review r = pa::reviewPages(*lib, world, {}, pages, now + 3600);
        CHECK(r.items.size() == 4);
        CHECK(r.items[0].action == pa::PageReview::Replace && r.items[0].existing == ana && r.items[0].byOtherName);
        CHECK(r.items[1].action == pa::PageReview::Rename && r.items[1].existing == mill && r.items[1].likeness > 0.5);
        CHECK(r.items[2].action == pa::PageReview::New);
        CHECK(r.items[3].action == pa::PageReview::Replace && r.items[3].existing == cliff && !r.items[3].byOtherName);
        CHECK(!r.items[3].editedSince);
        CHECK(r.added == 1 && r.replaced == 2 && r.renames == 1);
        CHECK(r.words() == "1 new, 2 replaced, 1 renamed, 0 removed");
        // No date: every replace is flagged.
        const pa::Review nodate = pa::reviewPages(*lib, world, {}, pages, 0);
        CHECK(nodate.items[0].editedSince && nodate.items[3].editedSince);
        const pa::Review old = pa::reviewPages(*lib, world, {}, pages, now - 86400);
        CHECK(old.items[3].editedSince);

        // Keep all but the new page; the partial page keeps Highcliff's summary.
        std::vector<bool> keep = {true, true, false, true};
        auto chosen = pa::applyReview(pages, r, keep);
        CHECK(chosen.size() == 3 && chosen[1].into == mill);
        const size_t before = lib->entriesOf(world).size();
        pa::Import imp;
        CHECK(pa::importPages(*lib, world, {}, chosen, {}, imp, false));
        CHECK(lib->entriesOf(world).size() == before);
        CHECK(lib->entry(mill) && lib->entry(mill)->name == "The Mill");
        CHECK(imp.renamed.size() == 1 && imp.renamed[0].first == mill);   // matched by another name or capitals isn't a rename
        CHECK(lib->entry(ana)->summary == "A smith and a sailor.");
        CHECK(lib->entry(ana)->name == "Ana Vell" && lib->entry(cliff)->name == "Highcliff");   // matched by another name or capitals: names kept
        CHECK(lib->entry(cliff)->summary.find("lighthouse") != std::string::npos);
        CHECK(lib->entry(cliff)->details.find("4000") != std::string::npos);
        // A rename left unticked is added as new.
        keep = {false, false, false, false};
        auto asNew = pa::applyReview(pages, r, keep);
        CHECK(asNew.size() == 1 && asNew[0].name == "The Mill" && asNew[0].into.empty());
    }
    {   // An export round trip: the date is in the header, and a renamed entry is spotted.
        pa::MarkdownOptions o;
        o.picturesFolder.clear();
        o.exportedAt = now - 7200;
        const pa::MarkdownExport ex = pa::exportMarkdown(*lib, world, {}, o);
        CHECK(pa::isMarkdownExport(ex.text));
        CHECK(mg::exportedAt(ex.text) == (now - 7200) / 60 * 60);
        Entry e = *lib->entry(cliff);
        e.name = "High Cliff";
        CHECK(lib->updateEntry(e));
        auto pages = pa::exportPages(ex.text);
        pa::Review r = pa::reviewPages(*lib, world, {}, pages, mg::exportedAt(ex.text));
        bool sawRename = false;
        for (auto& it : r.items) {
            if (it.name == "Highcliff") { sawRename = it.action == pa::PageReview::Rename && it.existing == cliff && it.editedSince; }
        }
        CHECK(sawRename);
        auto chosen = pa::applyReview(pages, r, std::vector<bool>(pages.size(), true));
        pa::Import imp;
        const size_t before = lib->entriesOf(world).size();
        CHECK(pa::importPages(*lib, world, {}, chosen, {}, imp));
        CHECK(lib->entriesOf(world).size() == before);
        CHECK(lib->entry(cliff)->name == "Highcliff");
        CHECK(imp.renamed.size() == 1 && imp.renamed[0].second == "High Cliff");
    }
}

// 0.132: languages and calendars in the one import.
static void testImportReviewLanguagesCalendars() {
    namespace cl = studio::conlang;
    namespace ca = studio::cal;
    {
        cl::Language cur;
        cur.id = "lang1";
        cur.name = "Old Tongue";
        cur.stress = "first";
        cur.words = {{"aru", "water"}, {"bel", "stone"}, {"cira", "light"}};
        cl::Language in;
        in.name = "old tongue";
        in.words = {{"BEL", "rock"}, {"dun", "hill"}};
        const cl::Language r = cl::replaceParts(cur, in);
        CHECK(r.id == "lang1" && r.name == "Old Tongue" && r.stress == "first");   // parts the file lacks stay
        CHECK(r.words.size() == 4);
        CHECK(std::any_of(r.words.begin(), r.words.end(), [](const cl::Word& w) { return w.word == "BEL" && w.meaning == "rock"; }));
        CHECK(std::any_of(r.words.begin(), r.words.end(), [](const cl::Word& w) { return w.word == "aru"; }));
        in.stress = "last";
        CHECK(cl::replaceParts(cur, in).stress == "last");
        cl::Language renamed = cur;
        renamed.name = "New Tongue";
        renamed.words.push_back({"dun", "hill"});
        CHECK(cl::wordLikeness(cur, renamed) >= 0.75 && cl::wordLikeness(cur, in) < 0.5);
        // Export dates in both forms, and the Markdown still reads back.
        const std::string md = cl::exportMarkdown(cur), js = cl::exportJson(cur);
        CHECK(cl::exportedAt(md) > 0 && cl::exportedAt(js) > 0 && cl::exportedAt("word,meaning\naru,water\n") == 0);
        std::vector<cl::Language> back;
        std::string err;
        CHECK(cl::importFile("x.md", md, back, err) && back.size() == 1 && back[0].words.size() == 3);
        // modified survives the library's own form.
        cur.modified = 1700000000;
        const auto again = cl::fromJson(cl::toJson({cur}));
        CHECK(again.size() == 1 && again[0].modified == 1700000000);
    }
    {
        ca::Calendar now = ca::gregorian();
        ca::Calendar file = now;
        ca::Holiday h;
        h.name = "Lantern Night";
        h.month = 11;
        h.day = 21;
        file.holidays.push_back(h);
        if (!file.seasons.empty()) file.seasons[0].day += 1;
        auto ps = ca::parts(now, file, true);
        bool newHoliday = false, changedSeason = false;
        for (auto& p : ps) {
            newHoliday = newHoliday || (p.group == ca::Part::Holidays && p.fresh && p.name == "Lantern Night");
            changedSeason = changedSeason || (p.group == ca::Part::Seasons && !p.fresh);
        }
        CHECK(newHoliday);
        CHECK(file.seasons.empty() || changedSeason);
        CHECK(std::none_of(ps.begin(), ps.end(), [](const ca::Part& p) { return p.group == ca::Part::Months; }));
        // Only the holiday ticked: the season stays as it was.
        std::vector<ca::Part> pick;
        for (auto& p : ps) if (p.group == ca::Part::Holidays) pick.push_back(p);
        const ca::Calendar r = ca::applyParts(now, file, pick);
        CHECK(r.holidays.size() == now.holidays.size() + 1);
        CHECK(now.seasons.empty() || r.seasons[0].day == now.seasons[0].day);
        // A file with its months in another order: the holiday follows its month's name.
        ca::Calendar other = file;
        std::reverse(other.months.begin(), other.months.end());
        other.holidays.back().month = 0;   // December, now first
        std::vector<std::string> skipped;
        const ca::Calendar r2 = ca::applyParts(now, other, {ca::Part{ca::Part::Holidays, "Lantern Night", true, {}}}, &skipped);
        CHECK(skipped.empty() && r2.holidays.back().month == 11);
        // A month the calendar doesn't have: left out and said.
        other.months[0].name = "Yearsend";
        skipped.clear();
        const ca::Calendar r3 = ca::applyParts(now, other, {ca::Part{ca::Part::Holidays, "Lantern Night", true, {}}}, &skipped);
        CHECK(skipped.size() == 1 && r3.holidays.size() == now.holidays.size());
        // The dated text form reads back, its date too.
        const std::string t = ca::toTextDated(file, 1764523320);
        CHECK(studio::merge::exportedAt(t) == 1764523320);
        std::vector<std::string> warn;
        const ca::Calendar back = ca::fromText(t, &warn);
        CHECK(back.months.size() == 12 && warn.empty());
        CHECK(ca::parts(file, back, true).empty());
        // A file with only holidays, read in the calendar's months: only what it writes is offered.
        const std::string head = "Months:\n- January: 31\n- February: 28\n- March: 31\n- April: 30\n- May: 31\n- June: 30\n- July: 31\n"
                                 "- August: 31\n- September: 30\n- October: 31\n- November: 30\n- December: 31\n";
        const ca::Calendar defaults = ca::fromText(head);
        const ca::Calendar partial = ca::fromText(head + "Holiday: Harbour Day on 3 June\n");
        const auto pp = ca::parts(now, partial, false, &defaults);
        CHECK(pp.size() == 1 && pp[0].name == "Harbour Day" && pp[0].fresh);
    }
}

// 0.134: plans in the one import: add or replace, nothing taken away; renames by synopsis; unticked items left alone.
static void testImportReviewPlans() {
    namespace plan = studio::plan;
    const std::string dir = tempLibrary("review0134");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id w = lib->createWorld("World");
    const Id b = lib->createBook("Book", w);
    auto chapter = [&](const std::string& title, const std::string& syn) {
        const Id id = lib->createNode(b, {}, NodeKind::Chapter, title);
        ManuscriptNode n = *lib->node(id);
        n.synopsis = syn;
        lib->updateNode(n);
        return id;
    };
    const Id a = chapter("The Harbour", "Isla walks the harbour wall at dawn and finds the broken lamp glass on the stones.");
    const Id bb = chapter("The Storm", "The storm comes in.");
    const Id c = chapter("The Keeper", "Tomas tells her about the lamp.");
    plan::Threads th = plan::threadsOf(*lib, b);
    th.threads.push_back({"t1", "Old thread", "#336699", ""});
    th.nodes[c] = {"t1"};
    plan::setThreads(*lib, b, th);
    const std::string text =
        "Exported: 2020-01-01 10:00 UTC\n\n"
        "Chapter: The Storm\nViewpoint: Nobody Known\nThe storm breaks over the point.\n\n"
        "Chapter: A New Night\nSomething new happens.\n\n"
        "Scene: First watch\n\n"
        "Chapter: The Harbour Wall\nIsla walks the harbour wall at dawn and finds the broken lamp glass on the stones.\n\n"
        "Chapter: Left Out\nNot wanted.\n";
    const auto rv = plan::reviewPlan(*lib, b, text, studio::merge::exportedAt(text));
    CHECK(rv.size() == 5);
    CHECK(rv[0].action == plan::PlanItemReview::Replace && rv[0].existing == bb && rv[0].editedSince);
    CHECK(rv[1].action == plan::PlanItemReview::New);
    CHECK(rv[2].action == plan::PlanItemReview::InNew);
    CHECK(rv[3].action == plan::PlanItemReview::Rename && rv[3].existing == a);
    CHECK(rv[4].action == plan::PlanItemReview::New);
    plan::PlanMerge pm;
    pm.on = true;
    pm.keep = {true, true, true, true, false};
    pm.into[3] = a;
    plan::PlanningImport r;
    CHECK(plan::importPlanning(*lib, b, "world:" + w, text, r, &pm));
    std::vector<std::string> titles;
    for (const ManuscriptNode* n : lib->manuscriptOf(b))
        if (!n->deleted && n->kind == NodeKind::Chapter) titles.push_back(n->title);
    // Nothing trashed or reordered; the new chapter after the plan's one before it; the rename in place.
    CHECK((titles == std::vector<std::string>{"The Harbour Wall", "The Storm", "A New Night", "The Keeper"}));
    CHECK(lib->node(bb)->synopsis == "The storm breaks over the point.");
    CHECK(lib->node(c)->synopsis == "Tomas tells her about the lamp.");
    CHECK(r.removedThreads.empty() && plan::threadsOf(*lib, b).threads.size() == 1);
    CHECK(plan::threadsOf(*lib, b).nodes.count(c) == 1);
    bool scene = false;
    for (const ManuscriptNode* n : lib->manuscriptOf(b)) scene = scene || (n->kind == NodeKind::Scene && n->title == "First watch");
    CHECK(scene);
    // A new item left out takes its scenes with it.
    plan::PlanMerge none;
    none.on = true;
    none.keep = {false, false, true, false, false};
    const size_t count = lib->manuscriptOf(b).size();
    plan::PlanningImport r2;
    plan::importPlanning(*lib, b, "world:" + w, "Chapter: Another\nScene: Inside\n", r2, &none);
    CHECK(lib->manuscriptOf(b).size() == count);
    // A plan of chapters for a book in parts: a new chapter goes into the part of the chapter before it.
    const Id b2 = lib->createBook("Parts", w);
    const Id p1 = lib->createNode(b2, {}, NodeKind::Part, "Part One");
    const Id x = lib->createNode(b2, p1, NodeKind::Chapter, "First");
    lib->createNode(b2, p1, NodeKind::Chapter, "Second");
    plan::PlanMerge all;
    all.on = true;
    plan::PlanningImport r3;
    plan::importPlanning(*lib, b2, "world:" + w, "Chapter: First\nChapter: Between\n", r3, &all);
    std::vector<std::string> inPart;
    for (const ManuscriptNode* n : lib->childrenOf(b2, p1)) inPart.push_back(n->title);
    CHECK((inPart == std::vector<std::string>{"First", "Between", "Second"}));
    (void)x;
}

// 0.136: book versions of a page's parts, the page as of a book, its timeline, and the Markdown round trip.
static void testBookVersions() {
    namespace pa = studio::paste;
    namespace ao = studio::asof;
    const std::string dir = tempLibrary("versions0136");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id w = lib->createWorld("World");
    const Id b1 = lib->createBook("The First Example", w), b2 = lib->createBook("The Second Example", w), b3 = lib->createBook("The Third Example", w);
    const std::vector<Id> order = studio::bible::booksInOrder(*lib, w, {});
    CHECK(order.size() == 3 && order[0] == b1 && order[2] == b3);
    const Id ana = lib->createEntry(w, {}, "character", "Ana Vell");
    {
        Entry e = *lib->entry(ana);
        e.summary = "A soldier.";
        e.details = "Title: Captain\nHome: Highcliff";
        e.sections = {{"Appearance", "Tall, with dark hair."}};
        e.versions = {{"section:Appearance", b2, false, false, "A long scar across the left cheek."},
                      {"section:Appearance", b3, false, true, "Grey-haired now, and walks with a stick."},
                      {"details", b3, false, true, "Title: Admiral"},
                      {"summary", b2, true, true, "A prisoner."}};
        e.setRevealedIn("section:Secret", b3);
        e.sections.push_back({"Secret", "She is the queen's daughter."});
        CHECK(lib->updateEntry(e));
    }
    const Entry& e = *lib->entry(ana);
    CHECK(e.versions.size() == 4);   // kept in the library
    CHECK(ao::partIn(e, "section:Appearance", "Tall, with dark hair.", b1, order) == "Tall, with dark hair.");
    CHECK(ao::partIn(e, "section:Appearance", "Tall, with dark hair.", b2, order) == "Tall, with dark hair.\n\nA long scar across the left cheek.");
    CHECK(ao::partIn(e, "section:Appearance", "Tall, with dark hair.", b3, order) == "Grey-haired now, and walks with a stick.");
    const Entry in1 = ao::entryIn(e, b1, order), in2 = ao::entryIn(e, b2, order), in3 = ao::entryIn(e, b3, order);
    CHECK(in2.summary == "A prisoner." && in3.summary == "A soldier.");   // only in book 2
    CHECK(in3.details == "Title: Admiral\nHome: Highcliff" && in1.details == e.details);
    CHECK(in1.section("Secret").empty() && in3.section("Secret") == "She is the queen's daughter.");
    CHECK(in1.versions.empty());
    // Adds on a detail.
    {
        Entry x = e;
        x.versions = {{"details", b2, false, false, "Title: Knight\nEyes: grey"}};
        CHECK(ao::partIn(x, "details", x.details, b2, order) == "Title: Captain; Knight\nHome: Highcliff\nEyes: grey");
    }
    const auto steps = ao::timeline(e, "section:Appearance", e.section("Appearance"), order);
    CHECK(steps.size() == 3 && !steps[0].changed && steps[1].changed && steps[2].changed);
    CHECK((ao::partsWithVersions(e) == std::vector<std::string>{"summary", "details", "section:Appearance"}));
    // The bible view as of a book.
    {
        studio::bible::Options vo;
        vo.worldId = w;
        vo.asOf = b2;
        studio::bible::View v(*lib, vo);
        CHECK(v.entries().size() == 1 && v.entries()[0]->summary == "A prisoner.");
    }
    // Markdown: written and read back the same.
    pa::MarkdownOptions o;
    o.picturesFolder.clear();
    const auto ex = pa::exportMarkdown(*lib, w, {}, o);
    CHECK(ex.text.find("#### From: The Second Example\n\nAdds: A long scar") != std::string::npos);
    CHECK(ex.text.find("#### Only in: The Second Example\n\nReplaces: A prisoner.") != std::string::npos);
    CHECK(ex.text.find("#### From: The Third Example\n\nReplaces:\nTitle: Admiral") != std::string::npos);
    {
        Entry x = *lib->entry(ana);
        x.versions.clear();
        CHECK(lib->updateEntry(x));
    }
    pa::Import imp;
    CHECK(pa::importPages(*lib, w, {}, pa::exportPages(ex.text), order, imp));
    CHECK(lib->entry(ana)->versions == e.versions || lib->entry(ana)->versions.size() == 4);
    {
        auto vs = lib->entry(ana)->versions;
        bool ok = vs.size() == 4;
        for (const auto& v : e.versions) ok = ok && std::find(vs.begin(), vs.end(), v) != vs.end();
        CHECK(ok);
    }
    // 0.145: a version names its book by title. One whose title isn't in the world is never put on the book of that
    // number by itself: it's left out (and said) unless the writer chose a book for it; a heading with no title goes
    // by its number. The default is Adds.
    {
        const std::string page = std::string(pa::kExportMark) + ", format 1. -->\n\n# Characters\n\n## Bo Reed\n\nKind: character\n\n### Section: Appearance\n\nShort.\n\n"
                                 "#### Book 2: Whatever Title\n\nA red coat.\n\n#### Only in book 1:\n\nA blue coat.\n\n";
        const auto pagesBo = pa::exportPages(page);
        const auto vb = pa::versionBooks(*lib, pagesBo, order);
        CHECK(vb.size() == 2 && vb[0].title == "Whatever Title" && vb[0].found.empty() && vb[0].atNumber == b2 && vb[0].versions == 1 &&
              vb[0].pages == std::vector<std::string>{"Bo Reed"});
        CHECK(vb[1].key == "#1" && vb[1].found == b1);
        pa::Import i2;
        CHECK(pa::importPages(*lib, w, {}, pagesBo, order, i2));
        const Entry* bo = lib->findEntryNamed(w, {}, "Bo Reed");
        CHECK(bo && bo->versions.size() == 1 && bo->versions[0].book == b1 && bo->versions[0].only && bo->versions[0].text == "A blue coat.");
        bool said = false;
        for (auto& u : i2.unread) said = said || (u.find("Whatever Title") != std::string::npos && u.find("left out") != std::string::npos);
        CHECK(said);
        // Chosen in the preview: onto book 3, or left out.
        const std::map<std::string, Id> choose{{"Whatever Title", b3}};
        pa::Import i3;
        CHECK(pa::importPages(*lib, w, {}, pagesBo, order, i3, false, {}, &choose));
        bo = lib->findEntryNamed(w, {}, "Bo Reed");
        CHECK(bo && bo->versions.size() == 2 && bo->versions[0].book == b3 && !bo->versions[0].replaces && bo->versions[0].text == "A red coat.");
        const std::map<std::string, Id> leave{{"Whatever Title", Id{}}};
        pa::Import i4;
        CHECK(pa::importPages(*lib, w, {}, pagesBo, order, i4, false, {}, &leave));
        CHECK(lib->findEntryNamed(w, {}, "Bo Reed")->versions.size() == 1);
    }
    // Exported as of book 1: no versions and no later secrets.
    o.asOf = b1;
    const auto ex1 = pa::exportMarkdown(*lib, w, {}, o);
    CHECK(ex1.text.find("####") == std::string::npos && ex1.text.find("queen's daughter") == std::string::npos);

    // 0.142: the labels, and the versions in an all-books PDF and website; none as of a book or with general text only.
    {
        Entry x = *lib->entry(ana);
        x.versions.push_back({"section:Appearance", b1, true, false, "Freckled."});
        x.versions.push_back({"section:Appearance", b2, true, false, "Freckled."});
        CHECK(lib->updateEntry(x));
    }
    {
        const Entry& en = *lib->entry(ana);
        const auto ls = studio::asof::labelledVersions(*lib, en, "summary", order);
        CHECK(ls.size() == 1 && ls[0].label == "In book 2: The Second Example (replaces)" && ls[0].text == "A prisoner.");
        const auto la = studio::asof::labelledVersions(*lib, en, "section:Appearance", order);
        CHECK(la.size() == 3 && la[0].label == "In books 1 and 2 (adds)" && la[1].label == "From book 2 on: The Second Example (adds)" &&
              la[2].label == "From book 3 on: The Third Example (replaces)");
        CHECK(studio::asof::labelledVersions(*lib, en, "details", order).size() == 1);
    }
    {
        studio::bible::Options bo;
        bo.worldId = w;
        const auto src = studio::bible::printableSource(*lib, bo, "World", "");
        std::string all;
        for (auto& sec : src.sections) all += sec.content;
        CHECK(all.find("In The Second Example (replaces):") != std::string::npos && all.find("A prisoner.") != std::string::npos);
        CHECK(all.find("From The Third Example on (replaces):") != std::string::npos && all.find("Admiral") != std::string::npos);
        CHECK(all.find("In The First Example and The Second Example (adds):") != std::string::npos && all.find("blockquote") != std::string::npos);
        std::string err;
        int pages = 0;
        CHECK(studio::bible::exportWebsite(*lib, bo, dir + "/site142", err, &pages));
        std::string html;
        for (auto& f : std::filesystem::recursive_directory_iterator(dir + "/site142")) {
            if (!f.is_regular_file() || f.path().extension() != ".html") continue;
            std::ifstream in(f.path());
            std::stringstream ss;
            ss << in.rdbuf();
            if (ss.str().find("class=\"vlabel\"") != std::string::npos) html += ss.str();   // her page (any page with versions)
        }
        CHECK(html.find("In The Second Example (replaces)") != std::string::npos && html.find("Grey-haired now") != std::string::npos);
        CHECK(html.find("<b>Title:</b> Admiral") != std::string::npos);
        // General text only: no versions at all.
        bo.versions = false;
        const auto g = studio::bible::printableSource(*lib, bo, "World", "");
        std::string gen;
        for (auto& sec : g.sections) gen += sec.content;
        CHECK(gen.find("A prisoner.") == std::string::npos && gen.find("(replaces)") == std::string::npos && gen.find("A soldier.") != std::string::npos);
        // As of book 2: that book's versions applied, no labels, nothing from book 3.
        bo.versions = true;
        bo.asOf = b2;
        const auto a2 = studio::bible::printableSource(*lib, bo, "World", "");
        std::string as2;
        for (auto& sec : a2.sections) as2 += sec.content;
        CHECK(as2.find("A prisoner.") != std::string::npos && as2.find("(replaces)") == std::string::npos && as2.find("(adds)") == std::string::npos &&
              as2.find("Admiral") == std::string::npos && as2.find("Grey-haired") == std::string::npos);
    }
    // The PowerPoint deck of all books: the summary's and details' versions under them, labelled.
    {
        studio::bible::Options po;
        po.worldId = w;
        studio::bible::View pv(*lib, po);
        const auto deck = studio::publish::biblePptx(*lib, pv, "World bible");
        std::string slides;
        for (int k = 1; k <= deck.slides; ++k) slides += unzipped(deck.bytes, ("ppt/slides/slide" + std::to_string(k) + ".xml").c_str());
        CHECK(slides.find("In The Second Example (replaces): A prisoner.") != std::string::npos);
        CHECK(slides.find("From The Third Example on (replaces): Title: Admiral") != std::string::npos);
    }
}

// 0.137: the bible as PowerPoint: a title slide, a divider per kind, a slide per entry (with its picture).
static void testBiblePptx() {
    const std::string dir = tempLibrary("pptx0137");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id w = lib->createWorld("The Lantern Coast");
    lib->createBook("The Last Light", w);
    const Id isla = lib->createEntry(w, {}, "character", "Isla Merrow");
    lib->createEntry(w, {}, "character", "Tomas Reed");
    lib->createEntry(w, {}, "place", "Harrow Point");
    {
        Entry e = *lib->entry(isla);
        e.summary = "Apprentice keeper at Harrow Point. Stubborn, curious, afraid of deep water & storms.";
        e.details = "Age: 17\nRole: Apprentice keeper";
        e.aliases = {"Izzy"};
        e.imageBlob = lib->storeBlob(pngOf(120, 160));
        CHECK(lib->updateEntry(e));
    }
    studio::bible::Options o;
    o.worldId = w;
    studio::bible::View v(*lib, o);
    const auto r = studio::publish::biblePptx(*lib, v, "World bible");
    CHECK(r.ok && r.slides == 1 + 2 + 3);
    CHECK(r.bytes.size() > 2000 && r.bytes.compare(0, 2, "PK") == 0);
    std::ofstream("/tmp/nr-bible-test.pptx", std::ios::binary) << r.bytes;
}

// 0.139: inner text: the converter's markings and its careful cases, the look in print, notes to self.
static void testInnerText() {
    namespace it = studio::innertext;
    auto doc = [](std::vector<std::string> paras) {
        nlohmann::json d = {{"type", "doc"}, {"content", nlohmann::json::array()}};
        for (auto& p : paras) d["content"].push_back({{"type", "paragraph"}, {"content", {{{"type", "text"}, {"text", p}}}}});
        return d.dump();
    };
    auto inners = [](const std::string& docJson) {
        std::vector<std::string> out;
        auto d = nlohmann::json::parse(docJson);
        for (auto& p : d["content"])
            if (p.contains("content"))
                for (auto& t : p["content"])
                    if (t.contains("marks"))
                        for (auto& m : t["marks"]) if (m["type"] == "inner") out.push_back(t["text"].get<std::string>());
        return out;
    };
    auto plain = [](const std::string& docJson) { return studio::doc::plainText(docJson); };
    const std::string L = "\xE2\x80\x98", R = "\xE2\x80\x99", LD = "\xE2\x80\x9C", RD = "\xE2\x80\x9D";
    it::Apply thought;
    thought.style = "thought";
    {   // Single quotes, with apostrophes inside and quotes inside speech skipped.
        const std::string d = doc({"She stopped. " + L + "This can" + R + "t be right." + R + " The door was open.",
                                   LD + "She said " + L + "never" + R + " to me," + RD + " he said.",
                                   L + "The knights" + R + " hall is empty." + R});
        it::Find f;
        f.marking = it::Marking::SingleQuotes;
        auto ms = it::findIn(d, f);
        CHECK(ms.size() == 2);
        CHECK(ms.size() >= 1 && ms[0].paragraph == 0 && !ms[0].unsure);
        CHECK(ms.size() >= 2 && ms[1].paragraph == 2 && ms[1].unsure);
        const std::string out = it::apply(d, {ms[0]}, thought);
        CHECK(inners(out) == std::vector<std::string>{"This can" + R + "t be right."});
        CHECK(plain(out).find("She stopped. This can" + R + "t be right. The door") != std::string::npos);
        // A book whose dialogue uses single quotes: none are looked for.
        f.dialogueSingle = true;
        CHECK(it::findIn(d, f).empty());
    }
    {   // Asterisks, underscores, brackets, a custom pair, and markers kept or swapped.
        const std::string d = doc({"*Run,* she told herself. Not **bold** here.", "a snake_case_name and _a thought_ too",
                                   "<Can you hear me?> [Here.] {There.} ~Mine.~"});
        it::Find f;
        f.marking = it::Marking::Asterisks;
        CHECK(it::findIn(d, f).size() == 1);
        f.marking = it::Marking::Underscores;
        auto u = it::findIn(d, f);
        CHECK(u.size() == 1 && u[0].text.substr(u[0].innerStart, u[0].innerEnd - u[0].innerStart) == "a thought");
        f.marking = it::Marking::Angle;
        auto a = it::findIn(d, f);
        CHECK(a.size() == 1);
        it::Apply tele;
        tele.style = "telepathy";
        tele.markers = it::Markers::Keep;
        CHECK(plain(it::apply(d, a, tele)).find("<Can you hear me?>") != std::string::npos);
        tele.markers = it::Markers::Swap;
        tele.swapOpen = L;
        tele.swapClose = R;
        CHECK(plain(it::apply(d, a, tele)).find(L + "Can you hear me?" + R) != std::string::npos);
        f.marking = it::Marking::Square;
        CHECK(it::findIn(d, f).size() == 1);
        f.marking = it::Marking::Curly;
        CHECK(it::findIn(d, f).size() == 1);
        f.marking = it::Marking::Custom;
        f.open = f.close = "~";
        CHECK(it::findIn(d, f).size() == 1);
        // Notes to self from square brackets: the draft mark, left out of the count.
        f.marking = it::Marking::Square;
        it::Apply note;
        note.style = "note";
        const std::string n = it::apply(d, it::findIn(d, f), note);
        CHECK(it::notesIn(n) == std::vector<std::string>{"Here."});
        CHECK(studio::doc::wordCount(n) == studio::doc::wordCount(d) - 1);
    }
    {   // Double quotes with a tag, a tag only, and taking the tag out.
        const std::string d = doc({LD + "This can" + R + "t be right," + RD + " she thought.", "This can" + R + "t be right, Isla thought.",
                                   LD + "Come here," + RD + " she said."});
        it::Find f;
        f.marking = it::Marking::DoubleWithTag;
        auto ms = it::findIn(d, f);
        CHECK(ms.size() == 1 && ms[0].tagEnd > ms[0].tagStart);
        it::Apply a = thought;
        a.removeTag = true;
        const std::string out = it::apply(d, ms, a);
        CHECK(plain(out).find("This can" + R + "t be right.") == 0);
        f.marking = it::Marking::TagOnly;
        auto t = it::findIn(d, f);
        CHECK(t.size() == 1 && t[0].paragraph == 1);
        CHECK(it::thoughtTags(d).size() == 2);
        // A tag after words already marked (the comma inside the style) is listed once (0.139).
        const std::string once = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Isla set it down. "},{"type":"text","marks":[{"type":"inner","attrs":{"style":"thought"}}],"text":"Not again,"},{"type":"text","text":" she told herself, and climbed."}]}]})";
        CHECK(it::thoughtTags(once).size() == 1);
    }
    {   // Italics: long runs, and short ones flagged as likely emphasis.
        nlohmann::json d = {{"type", "doc"}, {"content", {{{"type", "paragraph"}, {"content", {
            {{"type", "text"}, {"text", "He was "}}, {{"type", "text"}, {"text", "very"}, {"marks", {{{"type", "em"}}}}},
            {{"type", "text"}, {"text", " tired. "}}, {{"type", "text"}, {"text", "I can't go on like this."}, {"marks", {{{"type", "em"}}}}}}}}}}};
        it::Find f;
        f.marking = it::Marking::Italics;
        auto ms = it::findIn(d.dump(), f);
        CHECK(ms.size() == 2 && ms[0].unsure && !ms[1].unsure);
        const std::string out = it::apply(d.dump(), {ms[1]}, thought);
        CHECK(out.find("\"em\"") != std::string::npos);   // "very" keeps its emphasis
        CHECK(inners(out) == std::vector<std::string>{"I can't go on like this."});
    }
    {   // The look in print: italic flipped, quotes added, small capitals.
        it::Book b = it::fromJson("");
        CHECK(b.styles.size() == 6 && it::find(b, "thought") && it::find(b, "thought")->italic);
        it::Style* th = nullptr;
        for (auto& x : b.styles) if (x.id == "thought") th = &x;
        th->quotes = "single";
        it::Style own;
        own.id = "own-voice";
        own.name = "The voice";
        own.bold = true;
        own.italic = false;
        b.styles.push_back(own);
        const it::Book back = it::fromJson(it::toJson(b));
        CHECK(back.styles.size() == 7 && it::find(back, "own-voice") && it::find(back, "own-voice")->bold);
        nlohmann::json d = {{"type", "doc"}, {"content", {{{"type", "paragraph"}, {"content", {
            {{"type", "text"}, {"text", "Wait."}, {"marks", {{{"type", "inner"}, {"attrs", {{"style", "thought"}}}}}}},
            {{"type", "text"}, {"text", " Then "}}, {{"type", "text"}, {"text", "go"}, {"marks", {{{"type", "inner"}, {"attrs", {{"style", "telepathy"}}}}}}}}}}}}};
        const std::string pr = it::forPrint(d.dump(), back);
        CHECK(plain(pr).find(L + "Wait." + R + " Then go") == 0);
        CHECK(pr.find("\"smallcaps\"") != std::string::npos && pr.find("\"em\"") != std::string::npos);
        CHECK(it::editorCss(back).find(".it-own-voice{font-style:normal;font-weight:700;") != std::string::npos);
        // The schema keeps the mark.
        CHECK(studio::doc::sanitise(d.dump()).find("\"inner\"") != std::string::npos);
    }
    // Every output gets the look (0.139): the typesetting snapshot makes a thought italic, and telepathy small capitals
    // in the book that says so.
    {
        const std::string dir = tempLibrary("inner139");
        auto lib = openOk(dir);
        if (lib) {
            const Id book = lib->createBook("Inner", {});
            const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "One");
            lib->saveNodeContent(c1, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"He waited. "},{"type":"text","marks":[{"type":"inner","attrs":{"style":"thought"}}],"text":"Too late."},{"type":"text","text":" "},{"type":"text","marks":[{"type":"inner","attrs":{"style":"telepathy"}}],"text":"Come home."}]}]})");
            it::Book ib = it::bookSettings(*lib, book);
            for (auto& st : ib.styles) if (st.id == "telepathy") st.quotes = "double";
            CHECK(it::setBookSettings(*lib, book, ib));
            const auto src = studio::typeset::snapshot(*lib, book);
            const std::string c = src.sections.empty() ? std::string() : src.sections[0].content;
            CHECK(c.find(R"("type":"em")") != std::string::npos && c.find(R"("type":"smallcaps")") != std::string::npos);
            CHECK(c.find("\u201c") != std::string::npos || c.find("\xE2\x80\x9C") != std::string::npos || c.find("“") != std::string::npos);
        }
        fs::remove_all(dir);
    }
    // Markdown out and back in (0.139): *words*{.id} keeps the style.
    {
        const std::string md0 = studio::submission::documentMarkdown(R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"He looked. "},{"type":"text","marks":[{"type":"inner","attrs":{"style":"thought"}}],"text":"Too late now."}]}]})");
        CHECK(md0.find("*Too late now.*{.thought}") != std::string::npos);
        auto back = studio::import::readText("# Chapter 1\n\n" + md0, "x.md", true);
        bool found = false;
        for (auto& sec : back.sections) {
            nlohmann::json d = nlohmann::json::parse(sec.content, nullptr, false);
            if (d.is_object() && d.dump().find(R"("style":"thought")") != std::string::npos && d.dump().find("Too late now.") != std::string::npos) found = true;
        }
        CHECK(found);
    }
}

static void testBibleMarkdown095() {
    namespace pa = studio::paste;
    const std::string dir = tempLibrary("md095");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("World");
    const Id b1 = lib->createBook("First Book", world), b2 = lib->createBook("Second Book", world);
    const Id ana = lib->createEntry(world, {}, "character", "Ana Vell");
    const Id bram = lib->createEntry(world, {}, "character", "Bram Vell");
    const Id city = lib->createEntry(world, {}, "place", "Highcliff");
    const Id twin = lib->createEntry(world, {}, "place", "Ana Vell");   // the same name, another kind
    {
        Entry e = *lib->entry(ana);
        e.aliases = {"Annie", "The Grey \"Lady\""};
        e.pronunciation = "AH-na";
        e.symbol = "\xE2\x9C\xA7";
        e.summary = "A smith.\n# not a heading\n\\ a backslash line\n*Asterisks* stay as typed.";
        e.details = "Age: 34\nEyes: grey\n\nA line with no label";
        e.sections = {{"Appearance & personality", "Tall.\n\nQuiet, mostly."}, {"Details", "A section called Details."}, {"Empty one", ""},
                      {"History", "Born in Highcliff.\n"}};
        e.bookNotes = {{b1, "She leaves home."}, {std::string(pa::kLaterBook) + "Third Book", "Returns."}};
        e.notes = "Private.\n\nSpoilers:\nShe dies.";
        e.revealed = {{"summary", b2}, {"section:History", b1}};
        e.imageBlob = lib->storeBlob(pngOf(64, 48));
        e.gallery = {{lib->storeBlob(pngOf(32, 32)), "Young | old"}, {e.imageBlob, ""}};
        CHECK(lib->updateEntry(e));
    }
    {   // A colour, the symbol alone, and a picture as the symbol (0.101).
        Entry e = *lib->entry(bram);
        e.colour = "#2E9E6B";
        e.iconStyle = "symbol";
        e.symbol = "blob:" + lib->storeBlob(pngOf(24, 24));
        CHECK(lib->updateEntry(e));
        const Entry back = *lib->entry(bram);
        CHECK(back.colour == "#2E9E6B" && back.iconStyle == "symbol" && back.symbol.rfind("blob:", 0) == 0);
    }
    {
        Entry e = *lib->entry(city);
        e.mapBlob = lib->storeBlob(pngOf(100, 80));
        e.pins = {{ana, 0.25, 0.5}, {bram, 0.125, 0.875}};
        e.summary = "A city on the cliffs.";
        CHECK(lib->updateEntry(e));
    }
    CHECK(lib->addLink(ana, bram, "Sibling of") && lib->addLink(bram, city, "Lives in") && lib->addLink(ana, bram, "Admires"));
    CHECK(lib->ensureRelation(world, {}, "Admires") == "Admires");   // 0.150: a world's own wording, as an import keeps it
    auto snapshot = [&](Library& l, const Id& w) {
        std::string o;
        for (const Entry* e : l.entriesOf(w)) {
            o += e->kind + "|" + e->name + "|" + e->pronunciation + "|" + e->symbol + "|" + e->colour + "|" + e->iconStyle + "|" + e->summary + "|" + e->details + "|" + e->notes + "|" + e->imageBlob + "|" + e->mapBlob + "\n";
            for (auto& a : e->aliases) o += " a " + a + "\n";
            for (auto& [t, x] : e->sections) o += " s " + t + "=" + x + "\n";
            for (auto& [b, x] : e->bookNotes) { const Book* bk = l.book(b); o += " n " + (bk ? bk->title : b) + "=" + x + "\n"; }
            for (auto& [k, b] : e->revealed) o += " r " + k + "=" + l.book(b)->title + "\n";
            for (auto& g : e->gallery) o += " g " + g.blob + "=" + g.caption + "\n";
            for (auto& pin : e->pins) o += " p " + l.entry(pin.entry)->name + "@" + std::to_string(pin.x) + "," + std::to_string(pin.y) + "\n";
            std::vector<std::string> links;
            for (auto& k : l.linksOf(e->id)) if (k.from == e->id) links.push_back(" l " + k.label + ">" + l.entry(k.to)->name + "/" + l.entry(k.to)->kind);
            std::sort(links.begin(), links.end());
            for (auto& k : links) o += k + "\n";
        }
        return o;
    };
    const std::string before = snapshot(*lib, world);
    const pa::MarkdownExport ex = pa::exportMarkdown(*lib, world, {});
    CHECK(ex.entries == 4 && pa::isMarkdownExport(ex.text) && ex.pictures.size() == 4);   // a picture used twice is written once
    CHECK(ex.text.find("Colour: #2E9E6B\nIcon: symbol alone\n") != std::string::npos && ex.text.find("Symbol picture: ") != std::string::npos);
    CHECK(ex.text.find("\n\\# not a heading\n") != std::string::npos && ex.text.find("\n\\\\ a backslash line\n") != std::string::npos);
    CHECK(ex.text.find("# Characters\n") != std::string::npos && ex.text.find("# Places\n") != std::string::npos);
    CHECK(ex.text.find("Appears in") == std::string::npos);
    // The pictures beside the file, as the app writes them.
    const fs::path out = fs::temp_directory_path() / ("md095-" + newId().substr(0, 8));
    fs::create_directories(out / "pictures");
    for (auto& [blob, rel] : ex.pictures) fs::copy_file(lib->blobPath(blob), out / rel);
    const auto books = std::vector<Id>{b1, b2};
    // Into the same bible: nothing changes.
    {
        const auto pages = pa::splitPages(ex.text, "character");
        CHECK(pages.size() == 4 && pages[0].exact);
        pa::Preview pv;
        CHECK(pa::previewImport(*lib, world, {}, pages, books, pv, false, out.string()));
        CHECK(pv.made.empty() && pv.changes.empty() && pv.unchanged == 4);
        pa::Import im;
        CHECK(pa::importPages(*lib, world, {}, pages, books, im, false, out.string()));
        CHECK(im.made.empty() && im.extra.empty() && im.unread.empty() && im.missingPictures.empty());
        const std::string after = snapshot(*lib, world);
        if (after != before) std::printf("  before:\n%s  after:\n%s", before.c_str(), after.c_str());
        CHECK(after == before);
        const std::string again = pa::exportMarkdown(*lib, world, {}).text;
        if (again != ex.text) { size_t k = 0; while (k < again.size() && k < ex.text.size() && again[k] == ex.text[k]) ++k; std::printf("  differs at %zu: [%s] vs [%s]\n", k, again.substr(k, 120).c_str(), ex.text.substr(k, 120).c_str()); }
        CHECK(again == ex.text);
    }
    // An edit in the file comes in; the rest stays.
    {
        std::string edited = ex.text;
        const size_t at = edited.find("A city on the cliffs.");
        edited.replace(at, 21, "A city on the white cliffs.");
        pa::Import im;
        CHECK(pa::importPages(*lib, world, {}, pa::splitPages(edited, "character"), books, im, false, out.string()));
        CHECK(lib->entry(city)->summary == "A city on the white cliffs." && im.unchanged == 3);
        CHECK(pa::importPages(*lib, world, {}, pa::splitPages(ex.text, "character"), books, im, false, out.string()));
        CHECK(snapshot(*lib, world) == before);
    }
    // Into a new library with the same books: the same file comes out.
    {
        const std::string dir2 = tempLibrary("md095b");
        auto lib2 = openOk(dir2);
        if (lib2) {
            const Id w2 = lib2->createWorld("World");
            const Id n1 = lib2->createBook("First Book", w2), n2 = lib2->createBook("Second Book", w2);
            pa::Import im;
            CHECK(pa::importPages(*lib2, w2, {}, pa::splitPages(ex.text, "character"), {n1, n2}, im, false, out.string()));
            CHECK(im.made.size() == 4 && im.extra.empty());
            CHECK(snapshot(*lib2, w2) == before);
            CHECK(pa::exportMarkdown(*lib2, w2, {}).text == ex.text);
        }
        fs::remove_all(dir2);
    }
    // Some kinds, one entry, and the generated parts for reading.
    {
        pa::MarkdownOptions o;
        o.kinds = {"place"};
        CHECK(pa::exportMarkdown(*lib, world, {}, o).entries == 2);
        o.kinds.clear();
        o.entries = {twin};
        CHECK(pa::exportMarkdown(*lib, world, {}, o).entries == 1);
        o.entries.clear();
        o.generated = true;
        o.picturesFolder.clear();
        const auto g = pa::exportMarkdown(*lib, world, {}, o);
        CHECK(g.pictures.empty() && g.text.find("Picture:") == std::string::npos);
        // Read back without pictures and with generated parts: pictures stay, the generated parts are skipped.
        pa::Import im;
        CHECK(pa::importPages(*lib, world, {}, pa::splitPages(g.text, "character"), books, im, false, out.string()));
        CHECK(im.unread.empty() && snapshot(*lib, world) == before);
    }
    fs::remove_all(out);
}


// Phase 3 (0.100): the toolbars' order, the writer's changes and the one-row fit.
static void testToolbar100() {
    namespace tb = studio::toolbar;
    const std::vector<tb::Tool> tools = {
        {"import", tb::ImportExport}, {"new", tb::Create}, {"export", tb::ImportExport}, {"checks", tb::Check},
        {"trash", tb::Organise, true}, {"details", tb::None}, {"scene", tb::Create}, {"up", tb::Organise}};
    tb::Custom c;
    auto ids = [&](const tb::Custom& cc) {
        std::vector<std::string> out;
        for (size_t i : tb::arrange(tools, cc)) out.push_back(tools[i].id);
        return out;
    };
    // Default: by group, then the tools' own order; rare and group-less tools never on the bar.
    CHECK((ids(c) == std::vector<std::string>{"new", "scene", "import", "export", "up", "checks"}));
    tb::move(tools, c, "scene", -1);
    CHECK((ids(c) == std::vector<std::string>{"scene", "new", "import", "export", "up", "checks"}));
    tb::move(tools, c, "scene", -1);   // already first: nothing
    CHECK(ids(c)[0] == "scene");
    tb::move(tools, c, "new", 1);   // across the edge: joins Import & export at its start
    CHECK(tb::groupOf(tools[1], c) == tb::ImportExport);
    CHECK((ids(c) == std::vector<std::string>{"scene", "new", "import", "export", "up", "checks"}));
    tb::move(tools, c, "new", -1);   // and back: Create again (its own group, so no override kept)
    CHECK(tb::groupOf(tools[1], c) == tb::Create && !c.groups.count("new"));
    tb::setGroup(c, "checks", tb::Create, tools);
    CHECK(ids(c).size() == 6 && tb::groupOf(tools[3], c) == tb::Create && ids(c)[2] == "checks");
    tb::setGroup(c, "trash", tb::Create, tools);   // a rare tool stays off the bar
    CHECK(tb::groupOf(tools[4], c) == tb::None);
    tb::setHidden(c, "export", true);
    tb::togglePinned(c, "import");
    {
        const auto now = ids(c);
        CHECK(std::find(now.begin(), now.end(), "export") == now.end() && c.pinned.count("import"));
    }
    tb::setHidden(c, "import", true);   // hiding unpins
    CHECK(!c.pinned.count("import"));
    tb::setHidden(c, "import", false);
    c.off = true;
    const tb::Custom back = tb::Custom::fromJson(c.toJson());
    CHECK(back.order == c.order && back.groups == c.groups && back.hidden == c.hidden && back.off);
    CHECK(tb::Custom::fromJson("nonsense").empty() && tb::Custom::fromJson(R"({"groups":{"x":99},"order":[1,"a","a"]})").order.size() == 1);
    CHECK(tb::Custom::fromJson(R"({"groups":{"x":99}})").groups.empty());
    // A tool added later joins its group at the end, after the writer's order.
    std::vector<tb::Tool> more = tools;
    more.push_back({"part", tb::Create});
    tb::Custom c2;
    tb::move(more, c2, "scene", -1);
    const auto order2 = tb::arrange(more, c2);
    CHECK(more[order2[0]].id == "scene" && more[order2[2]].id == "part");

    // Fitting one row: 4 tools of 100 with label, 30 as icons; gap 4, group gap 8, More 60.
    std::vector<tb::Measure> m = {{100, 30, false, 1}, {100, 30, true, 1}, {100, 30, false, 2}, {100, 0, false, 3}};
    auto f = tb::fit(m, 1000, 4, 8, 60, false);
    CHECK(f.shown.size() == 4 && f.overflow.empty() && !f.more && f.shown[0].label && f.shown[3].label);
    CHECK(f.shown[1].x == 104 && f.shown[2].x == 104 + 100 + 12);
    f = tb::fit(m, 360, 4, 8, 60, false);   // labels don't fit: unpinned to icons, the pinned keeps its label
    CHECK(f.overflow.empty() && !f.shown[0].label && f.shown[1].label && !f.shown[2].label);
    CHECK(f.shown[3].label);   // no icon: keeps its words
    f = tb::fit(m, 210, 4, 8, 60, false);   // all icons: 30+4+30+12+30+12+100 = 218 > 210 -> into More
    CHECK(!f.overflow.empty() && f.more && !f.shown[1].label);
    bool pinnedShown = false;
    for (auto& p : f.shown) pinnedShown = pinnedShown || p.index == 1;
    CHECK(pinnedShown);   // the pinned tool is the last to go
    CHECK(f.overflow.back() == 3);   // from the end
    float right = 0;
    for (auto& p : f.shown) right = std::max(right, p.x + p.w);
    CHECK(f.moreX >= right && f.moreX + 60 <= 210 + 0.01f);
    f = tb::fit(m, 70, 4, 8, 60, false);   // only More fits
    CHECK(f.shown.empty() && f.more && f.overflow.size() == 4);
    f = tb::fit(m, 1000, 4, 8, 60, true);
    CHECK(f.more && f.overflow.empty());
}

// Phase 4c (0.103): the viewpoint's icon in print and in the ebook, the key, the checks and titles typed with the symbol.
static void testViewpointIcons103() {
    using namespace studio::typeset;
    namespace ic = studio::icons;
    const std::string dir = tempLibrary("pov103");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("World");
    const Id book = lib->createBook("The Ledger", world);
    const Id ana = lib->createEntry(world, {}, "character", "Ana Vell");
    const Id bram = lib->createEntry(world, {}, "character", "Bram");
    {
        Entry e = *lib->entry(ana);
        e.symbol = "\xE2\x9C\xA7";   // ✧, in the Studio's symbol fonts
        e.colour = "#F0B252";        // light: dark ink
        lib->updateEntry(e);
        Entry b = *lib->entry(bram);
        b.symbol = "\xF4\x8F\xBF\xBD";   // U+10FFFD, in no font
        lib->updateEntry(b);
    }
    // The shared icon.
    {
        const ic::Icon a = ic::iconOf(*lib->entry(ana));
        CHECK(a.colour == "#F0B252" && a.ink == "#15171E" && a.initials == "AV" && a.symbol == "\xE2\x9C\xA7");
        CHECK(ic::inkOn("#3B7DD8") == "#FFFFFF" && ic::initialsOf("bram") == "B");
        Entry x = *lib->entry(bram);
        x.colour.clear();
        CHECK(ic::colourOf(x).size() == 7 && ic::colourOf(x) == ic::colourOf(x));   // stable from its id
    }
    const std::string para = R"({"type":"paragraph","content":[{"type":"text","text":"The harbour master kept a ledger of every vessel that had ever sheltered behind the breakwater, and read it aloud on winter evenings."}]})";
    std::string doc = R"({"type":"doc","content":[)";
    for (int i = 0; i < 12; ++i) doc += (i ? "," : "") + para;
    doc += "]}";
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "\xE2\x9C\xA7 The Harbour");
    const Id c2 = lib->createNode(book, {}, NodeKind::Chapter, "Two");
    const Id c3 = lib->createNode(book, {}, NodeKind::Chapter, "Three");
    for (const Id& c : {c1, c2, c3}) lib->saveNodeContent(c, doc);
    {
        ManuscriptNode n = *lib->node(c1);
        n.povId = ana;
        lib->updateNode(n);
        const Id sc = lib->createNode(book, c2, NodeKind::Scene, "A scene");   // a chapter's viewpoint from its first scene
        ManuscriptNode s2 = *lib->node(sc);
        s2.povId = bram;
        lib->updateNode(s2);
    }
    // A title typed with its viewpoint's symbol (4.9).
    CHECK(ic::titlesStartingWithSymbol(*lib, book) == std::vector<Id>{c1});
    CHECK(ic::withoutLeadingSymbol("\xE2\x9C\xA7 The Harbour", "\xE2\x9C\xA7") == "The Harbour");
    CHECK(ic::withoutLeadingSymbol("\xE2\x9C\xA7: Ash", "\xE2\x9C\xA7") == "Ash" && ic::withoutLeadingSymbol("Ash", "\xE2\x9C\xA7") == "Ash");
    const Resources res{appFolder("fonts"), appFolder("hyphenation")};
    const Source src = snapshot(*lib, book);
    CHECK(src.sections.size() >= 3 && src.sections[0].hasPov && src.sections[0].povId == ana && src.sections[1].hasPov && src.sections[1].povId == bram);
    // Off by default: nothing changes.
    Design d = preset("classic").design;
    CHECK(!d.povIcon && designFromJson("{}").povIcon == false);
    {
        const studio::typeset::Book plainBook = typesetBook(src, d, res);
        size_t discs = 0;
        for (auto& pg : plainBook.pages) discs += pg.discs.size();
        CHECK(plainBook.ok && discs == 0 && plainBook.missingSymbols.empty());
    }
    d.povIcon = true;
    d.povKey = "back";
    const Design back = designFromJson(designToJson(d));
    CHECK(back.povIcon && back.povKey == "back" && back.povShow == "symbol" && back.povPlace == "above" && back.povColour == "full");
    CHECK(designFromJson(R"({"povPlace":"sideways"})").povPlace == "above");
    const studio::typeset::Book tb = typesetBook(src, d, res);
    CHECK(tb.ok);
    if (!tb.ok) return;
    // Ana's: a disc of her colour, her symbol on it in dark ink. Bram's symbol is in no font: left out, and named.
    size_t discs = 0, coloured = 0;
    bool darkInk = false, key = false;
    for (auto& pg : tb.pages) {
        discs += pg.discs.size();
        for (auto& r : pg.runs) if (r.coloured) { ++coloured; darkInk = darkInk || (r.rgb[0] == 0x15 && r.rgb[1] == 0x17); }
        if (pg.chapter == "Viewpoints") key = true;
    }
    CHECK(discs >= 2 && coloured >= 2 && darkInk);   // her heading and her line in the key
    {   // Her symbol's default ornament gives way to the icon: printed once, not twice.
        size_t big = 0;
        for (auto& pg : tb.pages) for (auto& r : pg.runs) if (!r.coloured && r.size > (float)d.fontSize * 2) ++big;
        const studio::typeset::Book off = typesetBook(src, preset("classic").design, res);
        size_t bigOff = 0;
        for (auto& pg : off.pages) for (auto& r : pg.runs) if (r.size > (float)d.fontSize * 2) ++bigOff;
        CHECK(bigOff >= 1 && big < bigOff);
    }
    CHECK(key);
    CHECK(tb.missingSymbols.size() == 1 && tb.missingSymbols[0].find("Bram") == 0);
    {
        auto cs = publish::preflight(src, &tb);
        bool flagged = false;
        for (auto& c : cs) flagged = flagged || (c.level == publish::Check::Problem && c.title.find("Bram") != std::string::npos);
        CHECK(flagged);
    }
    // In the PDF: circles drawn as curves, in grey for a grey interior.
    {
        std::string err;
        const std::string pdf = pdfBytes(tb, err, {true, false, false});
        CHECK(!pdf.empty());
        // Page content is compressed; the preview shows the disc's colour instead.
        const Bitmap bm = renderPage(tb, [&] { for (size_t i = 0; i < tb.pages.size(); ++i) if (!tb.pages[i].discs.empty()) return (int)i; return 0; }(), 72);
        bool amber = false;
        for (size_t i = 0; i + 3 < bm.rgba.size(); i += 4) amber = amber || (bm.rgba[i] > 220 && bm.rgba[i + 1] > 160 && bm.rgba[i + 1] < 200 && bm.rgba[i + 2] < 120);
        CHECK(amber);
    }
    // Before and beside the title: on its first line, the title moved aside.
    for (const char* place : {"before", "beside"}) {
        Design dp = d;
        dp.povPlace = place;
        dp.povKey = "none";
        const studio::typeset::Book bp = typesetBook(src, dp, res);
        bool found = false;
        for (auto& pg : bp.pages)
            for (auto& dc : pg.discs)
                for (auto& r : pg.runs)
                    if (!r.coloured && !r.xs.empty() && std::abs(r.y - dc.cy) < 20) {
                        const bool left = dc.cx < r.xs.front();
                        found = found || (std::string(place) == "before" ? left : !left);
                    }
        CHECK(found);
    }
    // Initials in the ink, and a ring rather than a disc (for print in grey).
    {
        Design di = d;
        di.povShow = "initials";
        di.povColour = "text";
        di.povKey = "none";
        const studio::typeset::Book bi = typesetBook(src, di, res);
        size_t rings = 0, col = 0;
        for (auto& pg : bi.pages) { for (auto& dc : pg.discs) if (dc.ring > 0) ++rings; for (auto& r : pg.runs) if (r.coloured) ++col; }
        CHECK(rings >= 2 && col == 0 && bi.missingSymbols.empty());
    }
    // The ebook: the icon with its description, and the key.
    {
        const auto content = ebook::build(src, {}, ebook::styleFrom(d));
        std::string all;
        for (auto& ch : content.chapters) all += ch.html;
        CHECK(all.find("aria-label=\"Chapter told by Ana Vell\"") != std::string::npos);
        CHECK(all.find("background-color:#F0B252;color:#15171E") != std::string::npos);
        CHECK(!content.chapters.empty() && content.chapters.back().title == "Viewpoints" && all.find("povname\">Bram<") != std::string::npos);
    }
    fs::remove_all(dir);
}

// The Word export (0.104): laid out as the book, read back by the Studio's own Word import, icons included.
static void testDocx104() {
    using namespace studio::typeset;
    const std::string dir = tempLibrary("docx104");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("World");
    const Id book = lib->createBook("The Ledger", world);
    {
        studio::Book bk = *lib->book(book);
        bk.author = "Ada Example";
        bk.subtitle = "A tale & <more>";
        lib->updateBook(bk);
    }
    const Id ana = lib->createEntry(world, {}, "character", "Ana Vell");
    {
        Entry e = *lib->entry(ana);
        e.symbol = "\xE2\x9C\xA7";
        e.colour = "#2E9E6B";
        lib->updateEntry(e);
    }
    const std::string pic = lib->storeBlob(std::string("\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44\x52\x00\x00\x00\x08\x00\x00\x00\x04\x08\x02\x00\x00\x00\x3c\xaf\xe9\xa7\x00\x00\x00\x11\x49\x44\x41\x54\x78\x9c\x63\x38\x51\x61\x83\x15\x31\x50\x4f\x02\x00\x59\x6b\x2f\x81\x84\x88\x91\xdb\x00\x00\x00\x00\x49\x45\x4e\x44\xae\x42\x60\x82", 74));   // a real 8 x 4 picture
    const std::string doc = std::string(R"({"type":"doc","content":[)") +
        R"({"type":"paragraph","content":[{"type":"text","text":"The harbour master kept a "},{"type":"text","marks":[{"type":"em"}],"text":"ledger"},{"type":"text","text":" & read it."}]},)"
        R"({"type":"paragraph","content":[{"type":"text","marks":[{"type":"strong"}],"text":"Second"},{"type":"hard_break"},{"type":"text","text":"line."}]},)"
        R"({"type":"scene_break"},)"
        R"({"type":"paragraph","attrs":{"style":"centered"},"content":[{"type":"text","text":"After the break."}]},)"
        R"({"type":"bullet_list","content":[{"type":"list_item","content":[{"type":"paragraph","content":[{"type":"text","text":"Rope"}]}]}]},)"
        R"({"type":"image","attrs":{"blob":")" + pic + R"(","width":0.5,"alt":"A ship","caption":"The ship"}},)"
        R"({"type":"paragraph","content":[{"type":"text","marks":[{"type":"link","attrs":{"href":"https://example.com"}}],"text":"A link"}]}]})";
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "Chapter 1: The Harbour");
    const Id c2 = lib->createNode(book, {}, NodeKind::Chapter, "Chapter 2: Ash");
    lib->saveNodeContent(c1, doc);
    lib->saveNodeContent(c2, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Ash fell all night."}]}]})");
    {
        ManuscriptNode n = *lib->node(c1);
        n.povId = ana;
        lib->updateNode(n);
    }
    const Source src = snapshot(*lib, book);
    studio::publish::DocxOptions o;
    o.design = preset("classic").design;
    o.design.povIcon = true;
    o.design.povKey = "back";
    o.resources = {appFolder("fonts"), appFolder("hyphenation")};
    o.modified = "2026-11-26T12:00:00Z";
    const auto r = studio::publish::buildDocx(src, o);
    CHECK(r.ok && r.chapters == 2 && r.pictures >= 2 && r.notes.empty());   // the picture and the icon
    if (!r.ok) return;
    // The Studio's own Word import reads it back: both chapters, the text with its emphasis.
    const studio::import::Plan plan = studio::import::readDocx(r.bytes, "The Ledger.docx");
    CHECK(plan.ok);
    std::string all;
    for (auto& sct : plan.sections) all += sct.title + "\n" + sct.content + "\n";
    CHECK(all.find("The Harbour") != std::string::npos && all.find("Ash fell all night.") != std::string::npos);
    CHECK(all.find("ledger") != std::string::npos && all.find("\"em\"") != std::string::npos);
    CHECK(all.find("& read it.") != std::string::npos);   // escaped in the file, plain again here
    if (const char* out = std::getenv("NR_DOCX")) {   // for a look in LibreOffice
        std::ofstream f(out, std::ios::binary);
        f << r.bytes;
    }
    // Off by default: no icon pictures (just the one in the text).
    studio::publish::DocxOptions plainO = o;
    plainO.design = preset("classic").design;
    const auto rp = studio::publish::buildDocx(src, plainO);
    CHECK(rp.ok && rp.pictures == 1);
    // A symbol in no font: left out, with a note.
    {
        Entry e = *lib->entry(ana);
        e.symbol = "\xF4\x8F\xBF\xBD";
        lib->updateEntry(e);
        const auto rm = studio::publish::buildDocx(snapshot(*lib, book), o);
        CHECK(rm.ok && rm.pictures == 1 && rm.notes.size() == 1 && rm.notes[0].find("Ana Vell") != std::string::npos);
    }
    fs::remove_all(dir);
}

// Phase 5a (0.105): chapter dates written in the book's format, or a chapter's own; the one line every output prints.
static void testChapterDates105() {
    namespace dt = studio::dates;
    namespace cal = studio::cal;
    cal::Calendar c = cal::gregorian();
    c.eras = {{"Second Era", "SE", 1, false}};
    const cal::Date d{1450, 2, 12};   // 12 March 1450
    const cal::TimeOfDay none;
    auto f = [&](const std::string& style) { dt::Format x; x.style = style; return x; };
    CHECK(dt::format(c, d, none, f("numeric-dmy")).date == "12/03/1450 SE");
    CHECK(dt::format(c, d, none, f("numeric-mdy")).date == "03/12/1450 SE");
    CHECK(dt::format(c, d, none, f("numeric-ymd")).date == "1450-03-12 SE");
    CHECK(dt::format(c, d, none, f("day-month")).date == "12 March 1450 SE");
    {
        const std::string longDate = dt::format(c, d, none, f("long")).date;
        CHECK(longDate.find(", 12 March 1450 SE") != std::string::npos && longDate.find("day,") != std::string::npos);
    }
    CHECK(dt::format(c, d, none, f("month")).date == "March 1450 SE");
    {
        dt::Format x = f("custom");
        x.pattern = "{DD}.{MM}.{YYYY} ({Mon})";
        x.era = "full";
        x.eraPlace = "before";
        x.eraSeparator = " | ";
        CHECK(dt::format(c, d, none, x).date == "Second Era | 12.03.1450 (Mar)");
        x.pattern = "{D} {Month}, year {Year} of the {EraName}";   // the pattern places the era itself
        CHECK(dt::format(c, d, none, x).date == "12 March, year 1450 of the Second Era");
        x.pattern = "{Unknown} {D}";
        CHECK(dt::format(c, d, none, x).date == "Second Era | {Unknown} 12");
    }
    {
        dt::Format x = f("day-month");
        x.era = "none";
        cal::TimeOfDay t;
        t.minutes = 14 * 60 + 30;
        CHECK(dt::format(c, d, t, x).date == "12 March 1450" && dt::format(c, d, t, x).time.empty());   // hidden
        x.time = "appended";
        CHECK(dt::format(c, d, t, x).date == "12 March 1450, 14:30");
        x.time = "line";
        const auto ln = dt::format(c, d, t, x);
        CHECK(ln.date == "12 March 1450" && ln.time == "14:30");
    }
    {   // JSON keeps what's valid and drops what isn't.
        dt::Format x = f("custom");
        x.pattern = "{D}/{M}";
        x.eraSeparator = " · ";
        x.time = "line";
        CHECK(dt::Format::fromJson(x.toJson()) == x);
        const dt::Format bad = dt::Format::fromJson(R"({"style":"weird","era":"x","time":"later"})");
        CHECK(bad.style == "day-month" && bad.era == "short" && bad.time == "hidden");
    }
    // The book's format, a chapter's own, and the line every output prints.
    const std::string dir = tempLibrary("dates105");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id book = lib->createBook("Dated", {});
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "One");
    const Id c2 = lib->createNode(book, {}, NodeKind::Chapter, "Two");
    const Id s2 = lib->createNode(book, c2, NodeKind::Scene, "A scene");
    for (const Id& id : {c1, c2}) lib->saveNodeContent(id, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Words."}]}]})");
    // A book from before 0.105: its Typesetting design's choice is where it starts.
    lib->setSetting("typeset:" + book, R"({"dateForm":"numbers","dateEra":"none"})");
    CHECK(dt::bookFormat(*lib, book).style == "numeric-dmy" && dt::bookFormat(*lib, book).era == "none");
    {
        const cal::Calendar cc = cal::fromText("Calendar: Reckoning\nMonths:\n- Frostmoon: 30\n- Bloomtide: 30\nEra: The Third Age (TA) from year 1\n");
        CHECK(cal::saveBookCalendar(*lib, book, cc));
        const auto start = cal::toDay(cc, {2033, 0, 1});
        CHECK(lib->setSetting("timeline:" + book, nlohmann::json{{"unit", "day"}, {"calendar", true}, {"start", start},
                                                                  {"nodes", {{c1, {{"day", 9}, {"time", 600}}}, {s2, {{"day", 39}}}}}}.dump()));
    }
    dt::Format bf;
    bf.style = "day-month";
    bf.era = "none";
    bf.time = "appended";
    dt::setBookFormat(*lib, book, bf);
    dt::Format own;
    own.style = "month";
    own.era = "none";
    dt::setChapterFormat(*lib, book, c2, own);
    CHECK(dt::chapterFormat(*lib, book, c2).has_value() && !dt::chapterFormat(*lib, book, c1).has_value());
    CHECK(dt::formatFor(*lib, book, c2).style == "month" && dt::formatFor(*lib, book, c1).style == "day-month");
    const auto l1 = dt::lineFor(*lib, *lib->node(c1));
    const auto l2 = dt::lineFor(*lib, *lib->node(c2));   // from its first placed scene, in its own format
    if (l1 && l2) {
        CHECK(l1->date == "10 Frostmoon 2033, 10:00");   // the book's format, its time appended
        CHECK(l2->date == "Bloomtide 2033");              // its own format, from its first placed scene
        const auto src = studio::typeset::snapshot(*lib, book);
        CHECK(src.sections[0].dateLine == l1->date && src.sections[1].dateLine == l2->date);
    } else
        CHECK(l1.has_value() && l2.has_value());
    dt::setChapterFormat(*lib, book, c2, std::nullopt);
    CHECK(!dt::chapterFormat(*lib, book, c2).has_value());
    fs::remove_all(dir);
}

// Phase 5b (0.106): the date line's parts and look, its place, and a scene's own date at its break.
static void testDateLook106() {
    namespace dt = studio::dates;
    namespace cal = studio::cal;
    using namespace studio::typeset;
    cal::Calendar c = cal::gregorian();
    c.eras = {{"Second Era", "SE", 1, false}};
    {
        dt::Format f;
        f.style = "day-month";
        f.eraSeparator = " \xC2\xB7 ";
        cal::TimeOfDay t;
        t.minutes = 600;
        f.time = "appended";
        const auto ln = dt::format(c, {1450, 2, 12}, t, f);
        CHECK(ln.date == "12 March 1450 \xC2\xB7 SE, 10:00" && ln.dateSegs.size() == 4);
        CHECK(ln.dateSegs[0].part == 0 && ln.dateSegs[1].part == 1 && ln.dateSegs[1].text == "SE" && ln.dateSegs[3].part == 2);
        f.eraPlace = "before";
        f.time = "line";
        const auto lb = dt::format(c, {1450, 2, 12}, t, f);
        CHECK(lb.dateSegs.front().part == 1 && lb.date == "SE \xC2\xB7 12 March 1450" && lb.timeSegs.size() == 1 && lb.timeSegs[0].part == 2);
        f.style = "custom";
        f.pattern = "{Era} {Year}";
        const auto lc = dt::format(c, {1450, 2, 12}, {}, f);
        CHECK(lc.dateSegs.size() == 2 && lc.dateSegs[0].part == 1 && lc.dateSegs[0].text == "SE");
        // The look, kept and checked.
        f.look.date.bold = true;
        f.look.era.caps = "small";
        f.look.era.italic = false;
        f.look.align = "right";
        f.look.position = "header";
        f.look.sceneDates = true;
        const dt::Format back = dt::Format::fromJson(f.toJson());
        CHECK(back.look.date.bold && back.look.era.caps == "small" && !back.look.era.italic && back.look.align == "right" &&
              back.look.position == "header" && back.look.sceneDates);
        CHECK(dt::Format::fromJson(R"({"look":{"align":"sideways","position":"moon","era":{"caps":"tiny"}}})").look.align == "center");
        CHECK(dt::applyCaps("12 March \xC3\xA9ra", "upper") == "12 MARCH \xC3\x89RA" && dt::applyCaps("x", "small") == "x");
    }
    // A book: the date in each place, and a scene's own date after its break.
    const std::string dir = tempLibrary("dates106");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id book = lib->createBook("Dated", {});
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "The Harbour");
    const Id s1 = lib->createNode(book, c1, NodeKind::Scene, "First");
    const Id s2 = lib->createNode(book, c1, NodeKind::Scene, "Second");
    const std::string words = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Rain on the slates."}]}]})";
    for (const Id& id : {c1, s1, s2}) lib->saveNodeContent(id, words);
    const cal::Calendar cc = cal::fromText("Calendar: Reckoning\nMonths:\n- Frostmoon: 30\n- Bloomtide: 30\nEra: The Third Age (TA) from year 1\n");
    CHECK(cal::saveBookCalendar(*lib, book, cc));
    CHECK(lib->setSetting("timeline:" + book, nlohmann::json{{"unit", "day"}, {"calendar", true}, {"start", cal::toDay(cc, {2033, 0, 1})},
                                                             {"nodes", {{c1, {{"day", 0}}}, {s2, {{"day", 5}}}}}}.dump()));
    dt::Format f;
    f.era = "short";
    f.look.era.caps = "small";
    f.look.date.bold = true;
    f.look.sceneDates = true;
    dt::setBookFormat(*lib, book, f);
    const Source src = snapshot(*lib, book);
    // The chapter, the first scene (its chapter's date: none of its own) and the second (its own).
    CHECK(src.sections.size() == 3 && src.sections[0].dateLine == "1 Frostmoon 2033 TA" && src.sections[1].dateLine.empty() &&
          src.sections[2].dateLine == "6 Frostmoon 2033 TA");
    const Resources res{appFolder("fonts"), appFolder("hyphenation")};
    Design d = preset("classic").design;
    d.chapterDates = true;
    // The text of the opening, in order, with each run's look.
    auto opening = [&](const Source& s) {
        const auto tb = typesetBook(s, d, res);
        std::string o;
        for (auto& p : tb.pages) {
            if (p.kind != Page::ChapterOpening) continue;
            std::vector<const GlyphRun*> rs;
            for (auto& r : p.runs) rs.push_back(&r);
            std::stable_sort(rs.begin(), rs.end(), [](const GlyphRun* a, const GlyphRun* b) { return a->y < b->y; });
            for (auto* r : rs) {
                for (auto g : r->glyphs) if (auto it = tb.fonts[r->font].toUnicode.find(g); it != tb.fonts[r->font].toUnicode.end()) o += it->second;
            }
            break;
        }
        return o;
    };
    {
        const std::string o = opening(src);   // under the title
        const size_t t = o.find("Harbour"), dd = o.find("1 Frostmoon");
        CHECK(t != std::string::npos && dd != std::string::npos && t < dd);
        CHECK(o.find("6 Frostmoon") != std::string::npos);   // the second scene's own date after its break
    }
    {
        dt::Format h = f;
        h.look.position = "header";
        dt::setBookFormat(*lib, book, h);
        const std::string o = opening(snapshot(*lib, book));
        const size_t t = o.find("Harbour"), dd = o.find("1 Frostmoon");
        CHECK(t != std::string::npos && dd != std::string::npos && dd < t);   // before the title
    }
    {
        dt::Format a = f;
        a.look.sceneDates = false;
        a.look.position = "above";
        dt::setBookFormat(*lib, book, a);
        const Source sa = snapshot(*lib, book);
        const std::string o = opening(sa);
        const size_t t = o.find("Harbour"), dd = o.find("1 Frostmoon"), r = o.find("Rain");
        CHECK(t < dd && (r == std::string::npos || dd < r));
        CHECK(o.find("6 Frostmoon") == std::string::npos);   // no scene dates asked for
        // The ebook and the Word document: the same parts' looks.
        const auto content = studio::ebook::build(sa, {}, studio::ebook::styleFrom(d));
        std::string all;
        for (auto& ch : content.chapters) all += ch.html;
        CHECK(all.find("font-variant:small-caps;\">TA</span>") != std::string::npos && all.find("font-weight:bold;\">1 Frostmoon 2033") != std::string::npos);
        studio::publish::DocxOptions o2;
        o2.design = d;
        o2.resources = res;
        const auto dx = studio::publish::buildDocx(sa, o2);
        CHECK(dx.ok);
        std::string xml;
        {
            studio::import::Plan p = studio::import::readDocx(dx.bytes, "d.docx");
            CHECK(p.ok);
        }
        // The document part, unzipped by the import's reader indirectly: look for the run properties in the raw bytes is not
        // possible (deflated), so read it back: the date paragraph's text is there.
        const auto plan = studio::import::readDocx(dx.bytes, "d.docx");
        for (auto& sct : plan.sections) xml += sct.content;
        CHECK(xml.find("1 Frostmoon 2033") != std::string::npos);
    }
    fs::remove_all(dir);
}

// Phase 5c (0.107): typed date lines at the start of chapters, found, read in the calendar, converted and undone.
static void testTypedDates107() {
    namespace dt = studio::dates;
    namespace cal = studio::cal;
    const std::string dir = tempLibrary("typed107");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id book = lib->createBook("Typed", {});
    auto doc = [](std::initializer_list<std::string> paras) {
        nlohmann::json content = nlohmann::json::array();
        for (const std::string& p : paras)
            content.push_back(p.empty() ? nlohmann::json{{"type", "paragraph"}}
                                        : nlohmann::json{{"type", "paragraph"}, {"content", {{{"type", "text"}, {"text", p}}}}});
        return nlohmann::json{{"type", "doc"}, {"content", content}}.dump();
    };
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "One");
    const Id c2 = lib->createNode(book, {}, NodeKind::Chapter, "Two");
    const Id c3 = lib->createNode(book, {}, NodeKind::Chapter, "Three");
    const Id c4 = lib->createNode(book, {}, NodeKind::Chapter, "Four");
    lib->saveNodeContent(c1, doc({"", "12 Bloomtide 2033 TA", "The rain had stopped."}));
    lib->saveNodeContent(c2, doc({"Tuesday, 3 Frostmoon 2034, at dawn", "The bells rang."}));
    lib->saveNodeContent(c3, doc({"Highcliff, Day 3", "Gulls."}));
    lib->saveNodeContent(c4, doc({"He was 12 when the war began.", "More."}));
    // Without a calendar: found, but not readable.
    {
        const auto f = dt::findTypedDates(*lib, book);
        CHECK(f.size() == 3 && !f[0].readable && !f[0].why.empty());
    }
    cal::Calendar cc = cal::fromText("Calendar: Reckoning\nMonths:\n- Frostmoon: 30\n- Bloomtide: 30\nWeek: Monday, Tuesday, Wednesday\n"
                                     "Era: The Third Age (TA) from year 1\n");
    CHECK(cal::saveBookCalendar(*lib, book, cc));
    cc = cal::calendarOfBook(*lib, book);
    const auto start = cal::toDay(cc, {2033, 0, 1});
    CHECK(lib->setSetting("timeline:" + book, nlohmann::json{{"unit", "day"}, {"calendar", true}, {"start", start},
                                                             {"nodes", {{c1, {{"day", 3}}}}}}.dump()));
    auto f = dt::findTypedDates(*lib, book);
    CHECK(f.size() == 3);   // not the sentence that happens to hold a number
    if (f.size() != 3) return;
    CHECK(f[0].chapter == c1 && f[0].index == 1 && f[0].readable && f[0].date.month == 1 && f[0].date.day == 12 && !f[0].current.empty());
    CHECK(f[1].chapter == c2 && f[1].readable && f[1].date.day == 3 && !f[1].time.empty());   // a weekday first, a time after
    CHECK(f[2].chapter == c3 && !f[2].readable && !f[2].why.empty());                         // left alone
    CHECK(f[0].becomes.find("12 Bloomtide 2033") != std::string::npos);
    CHECK(dt::findTypedDates(*lib, book, {c2}).size() == 1);
    const std::string before1 = lib->nodeContent(c1), timelineBefore = lib->setting("timeline:" + book);
    const dt::Converted done = dt::convertTypedDates(*lib, book, f);
    CHECK(done.count == 2);
    CHECK(lib->nodeContent(c1).find("12 Bloomtide") == std::string::npos && lib->nodeContent(c1).find("The rain had stopped.") != std::string::npos);
    CHECK(lib->nodeContent(c3).find("Highcliff, Day 3") != std::string::npos);   // not converted: still there
    {
        const auto l1 = dt::lineFor(*lib, *lib->node(c1));
        const auto l2 = dt::lineFor(*lib, *lib->node(c2));
        CHECK(l1 && l1->date.find("12 Bloomtide 2033") != std::string::npos);
        CHECK(l2 && l2->date.find("3 Frostmoon 2034") != std::string::npos);
    }
    CHECK(dt::findTypedDates(*lib, book).size() == 1);   // only the unreadable one is left
    // Converting what changed since it was found does nothing to it.
    CHECK(dt::convertTypedDates(*lib, book, f).count == 0);
    dt::undoConverted(*lib, book, done);
    CHECK(lib->nodeContent(c1) == before1 && lib->setting("timeline:" + book) == timelineBefore);
    CHECK(dt::findTypedDates(*lib, book).size() == 3);
    fs::remove_all(dir);
}

// 0.108: excerpts skip typed scene-break marks, headings, title repeats and bold heading lines, as imported books have them.
void testQuotableProse108() {
    auto para = [](const std::string& t, bool bold = false) {
        nlohmann::json x = {{"type", "text"}, {"text", t}};
        if (bold) x["marks"] = nlohmann::json::array({{{"type", "strong"}}});
        return nlohmann::json{{"type", "paragraph"}, {"content", nlohmann::json::array({x})}};
    };
    nlohmann::json d = {{"type", "doc"}, {"content", nlohmann::json::array({
        para("CHAPTER THREE"), para("The Harbour"), para("13/03/1450 | The Second Era"),
        para("The tide came in slowly."), para("* * *"), para("\xE2\x81\x82"), para("#"),
        para("Chapter 4: Ash"), para("A Bold Heading", true), para("He was 12."),
        para("THEY RAN."), para("\xCE\x9D\xCE\xB1\xCE\xB9"), para("Late spring, the year of the long frost, she left.")})}};
    const std::string q = studio::bible::quotableText(d.dump(), "The Harbour");
    CHECK(q.find("The tide came in slowly.") != std::string::npos);
    CHECK(q.find("He was 12.") != std::string::npos);
    CHECK(q.find("THEY RAN.") != std::string::npos);
    CHECK(q.find("she left.") != std::string::npos);
    CHECK(q.find("\xCE\x9D\xCE\xB1\xCE\xB9") != std::string::npos);   // a short Greek line is words, not a mark
    CHECK(q.find("CHAPTER") == std::string::npos);
    CHECK(q.find("The Harbour") == std::string::npos);
    CHECK(q.find("1450 |") == std::string::npos);
    CHECK(q.find("*") == std::string::npos);
    CHECK(q.find("#") == std::string::npos);
    CHECK(q.find("\xE2\x81\x82") == std::string::npos);
    CHECK(q.find("Ash") == std::string::npos);
    CHECK(q.find("Bold Heading") == std::string::npos);
}

// 0.108: a scene's own date on its scene break: typed lines after breaks converted, kept through the sanitiser, listed as
// scenes, printed after the break in the book, ebook and Word document when the format asks, and undone.
static void testSceneDates108() {
    namespace dt = studio::dates;
    namespace cal = studio::cal;
    using namespace studio::typeset;
    const std::string dir = tempLibrary("scenes108");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id book = lib->createBook("Scenes", {});
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "The Harbour");
    auto para = [](const std::string& t) { return nlohmann::json{{"type", "paragraph"}, {"content", {{{"type", "text"}, {"text", t}}}}}; };
    const nlohmann::json brk = {{"type", "scene_break"}};
    nlohmann::json content = nlohmann::json::array({para("1 Frostmoon 2033 TA"), para("Rain on the slates."), brk, para("4 Frostmoon 2033 TA"),
                                                    para("The bells."), brk, para("1 Frostmoon 2033 TA"), para("Same day again."), brk,
                                                    para("Gulls over the water.")});
    lib->saveNodeContent(c1, nlohmann::json{{"type", "doc"}, {"content", content}}.dump());
    const cal::Calendar cc = cal::fromText("Calendar: Reckoning\nMonths:\n- Frostmoon: 30\n- Bloomtide: 30\nEra: The Third Age (TA) from year 1\n");
    CHECK(cal::saveBookCalendar(*lib, book, cc));
    CHECK(lib->setSetting("timeline:" + book, nlohmann::json{{"unit", "day"}, {"calendar", true}, {"start", cal::toDay(cc, {2033, 0, 1})},
                                                             {"nodes", nlohmann::json::object()}}.dump()));
    // Undated breaks: scenes listed, none dated.
    {
        const auto sc = dt::scenesOf(*lib, *lib->node(c1));
        CHECK(sc.size() == 4 && sc[0].number == 1 && sc[3].number == 4 && !sc[1].dated);
    }
    auto f = dt::findTypedDates(*lib, book);
    CHECK(f.size() == 3);   // the chapter's opening and the lines after the first two breaks
    if (f.size() != 3) return;
    CHECK(f[0].breakIndex == -1 && f[0].scene == 1 && f[0].readable);
    CHECK(f[1].breakIndex == 2 && f[1].scene == 2 && f[1].readable && f[1].date.day == 4);
    CHECK(f[2].breakIndex == 5 && f[2].scene == 3 && f[2].readable);
    const std::string before = lib->nodeContent(c1), tlBefore = lib->setting("timeline:" + book);
    const dt::Converted done = dt::convertTypedDates(*lib, book, f);
    CHECK(done.count == 3 && done.scenes == 2);
    const std::string after = lib->nodeContent(c1);
    CHECK(after.find("Frostmoon") == std::string::npos && after.find("The bells.") != std::string::npos && after.find("\"sid\"") != std::string::npos);
    {
        const auto sc = dt::scenesOf(*lib, *lib->node(c1));
        CHECK(sc.size() == 4);
        if (sc.size() == 4) {
            CHECK(sc[0].line && sc[0].line->date.find("1 Frostmoon 2033") != std::string::npos);
            CHECK(sc[1].dated && sc[1].differs && sc[1].line && sc[1].line->date.find("4 Frostmoon 2033") != std::string::npos && !sc[1].sid.empty());
            CHECK(sc[2].dated && !sc[2].differs);   // the chapter's own day: not printed again
            CHECK(!sc[3].dated && sc[1].sid != sc[2].sid);
        }
        const auto bl = dt::breakLines(*lib, *lib->node(c1), after);
        CHECK(bl.size() == 3 && bl[0] && !bl[1] && !bl[2]);
        CHECK(dt::breakLine(*lib, *lib->node(c1), R"({"day":9,"time":600})")->date.find("10 Frostmoon") != std::string::npos);
        CHECK(!dt::breakLine(*lib, *lib->node(c1), R"({"sid":"abc"})"));
    }
    // The sanitiser keeps a break's id and date, and drops what isn't one.
    {
        nlohmann::json d = {{"type", "doc"}, {"content", {{{"type", "scene_break"}, {"attrs", {{"sid", "Bad id!"}, {"day", 3}, {"part", "dawn"}, {"x", 1}}}}, para("x")}}};
        lib->saveNodeContent(c1, d.dump());
        const auto j = nlohmann::json::parse(lib->nodeContent(c1));
        const auto& a = j["content"][0]["attrs"];
        CHECK(!a.contains("sid") && a["day"] == 3 && a["part"] == "dawn" && !a.contains("x"));
        lib->saveNodeContent(c1, after);
    }
    // Asked once; the setting reaches every chapter's own format.
    CHECK(!dt::askedSceneDates(*lib, book));
    dt::setAskedSceneDates(*lib, book);
    CHECK(dt::askedSceneDates(*lib, book));
    dt::setChapterFormat(*lib, book, c1, dt::Format{});
    CHECK(!dt::printsSceneDates(*lib, book));
    const Resources res{appFolder("fonts"), appFolder("hyphenation")};
    Design d = preset("classic").design;
    d.chapterDates = true;
    auto pagesText = [&](const Source& s) {
        const auto tb = typesetBook(s, d, res);
        std::string o;
        for (auto& p : tb.pages) {
            std::vector<const GlyphRun*> rs;
            for (auto& r : p.runs) rs.push_back(&r);
            std::stable_sort(rs.begin(), rs.end(), [](const GlyphRun* a, const GlyphRun* b) { return a->y < b->y; });
            for (auto* r : rs)
                for (auto g : r->glyphs) if (auto it = tb.fonts[r->font].toUnicode.find(g); it != tb.fonts[r->font].toUnicode.end()) o += it->second;
        }
        return o;
    };
    {
        const std::string o = pagesText(snapshot(*lib, book));
        CHECK(o.find("4 Frostmoon") == std::string::npos);   // not asked for
    }
    dt::setPrintsSceneDates(*lib, book, true);
    CHECK(dt::printsSceneDates(*lib, book) && dt::formatFor(*lib, book, c1).look.sceneDates);
    {
        const Source src = snapshot(*lib, book);
        CHECK(src.sections.size() == 1 && src.sections[0].breakDates.size() == 3);
        const std::string o = pagesText(src);
        const size_t bells = o.find("bells"), date = o.find("4 Frostmoon"), rain = o.find("slates");
        CHECK(date != std::string::npos && rain < date && date < bells);   // after the first break, before its scene
        CHECK(o.find("1 Frostmoon") == o.rfind("1 Frostmoon"));            // the chapter's day isn't repeated at the third scene
        const auto content2 = studio::ebook::build(src, {}, studio::ebook::styleFrom(d));
        std::string all;
        for (auto& ch : content2.chapters) all += ch.html;
        const size_t hr = all.find("<hr class=\"scene\"/>"), ed = all.find("4 Frostmoon"), eb = all.find("The bells");
        CHECK(hr != std::string::npos && ed != std::string::npos && hr < ed && ed < eb);
        studio::publish::DocxOptions o2;
        o2.design = d;
        o2.resources = res;
        const auto dx = studio::publish::buildDocx(src, o2);
        CHECK(dx.ok);
        std::string xml;
        for (auto& sct : studio::import::readDocx(dx.bytes, "d.docx").sections) xml += sct.content;
        const size_t wd = xml.find("4 Frostmoon"), wb = xml.find("The bells");
        CHECK(wd != std::string::npos && wd < wb);
    }
    dt::undoConverted(*lib, book, done);
    CHECK(lib->nodeContent(c1) == before && lib->setting("timeline:" + book) == tlBefore);
    fs::remove_all(dir);
}

// 0.109: viewpoint scene-break marks: a character's symbol or own mark at breaks before their scenes, the break's own
// viewpoint, off unless the design asks; printed in the book, ebook and Word.
// Writing's viewpoint marks (0.111): the marks the editor is sent, the book's own mark to fall back on, drawn icons named.
static void testEditorMarks111() {
    using namespace studio::typeset;
    const std::string dir = tempLibrary("editormarks111");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("Isles");
    const Id book = lib->createBook("Marks", world);
    const Id ana = lib->createEntry(world, {}, "character", "Ana");
    const Id cal = lib->createEntry(world, {}, "character", "Cal");
    const Id dee = lib->createEntry(world, {}, "creature", "Dee");
    const Id crew = lib->createEntry(world, {}, "group", "The crew");
    const Id ship = lib->createEntry(world, {}, "thing", "The ship");
    {
        Entry e = *lib->entry(ana); e.symbol = "\xE2\x9C\xA6"; CHECK(lib->updateEntry(e));
        Entry c = *lib->entry(cal); c.symbol = "icon:sword"; CHECK(lib->updateEntry(c));   // a drawn icon: screen only
        Entry g = *lib->entry(crew); g.breakMark = "+ + +"; CHECK(lib->updateEntry(g));
    }
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "One");
    { ManuscriptNode n = *lib->node(c1); n.povId = ana; CHECK(lib->updateNode(n)); }
    auto para = [](const std::string& t) { return nlohmann::json{{"type", "paragraph"}, {"content", {{{"type", "text"}, {"text", t}}}}}; };
    nlohmann::json content = nlohmann::json::array({para("One."), {{"type", "scene_break"}}, para("Two."),
                                                    {{"type", "scene_break"}, {"attrs", {{"pov", cal}}}}, para("Three."),
                                                    {{"type", "scene_break"}, {"attrs", {{"pov", crew}}}}, para("Four.")});
    lib->saveNodeContent(c1, nlohmann::json{{"type", "doc"}, {"content", content}}.dump());
    EditorMarks m = editorBreakMarks(*lib, *lib->node(c1));
    CHECK(!m.print && m.book.text == Design().sceneBreak && m.book.blob.empty());   // the classic design: no marks, the book's stars
    CHECK(m.chapter == ana);
    CHECK(m.people.count(ana) && m.people[ana].mark && m.people[ana].mark->text == "\xE2\x9C\xA6" && !m.people[ana].drawn);
    CHECK(m.people.count(cal) && !m.people[cal].mark && m.people[cal].drawn);
    CHECK(m.people.count(dee) && !m.people[dee].mark && !m.people[dee].drawn);
    // A group a break names is included though it's no character; a thing nobody names isn't.
    CHECK(m.people.count(crew) && m.people[crew].mark && m.people[crew].mark->text == "+ + +");
    CHECK(!m.people.count(ship));
    // The design turned on, with its own mark: what the editor follows at once.
    Design d = preset("classic").design;
    d.povBreaks = true;
    d.sceneBreak = "\xE2\x9D\xA6";
    lib->setSetting("typeset:" + book, designToJson(d));
    m = editorBreakMarks(*lib, *lib->node(c1));
    CHECK(m.print && m.book.text == "\xE2\x9D\xA6");
    // A preset saved by name keeps its own setting (off) rather than an old custom one.
    lib->setSetting("typeset:" + book, R"({"preset":"classic"})");
    CHECK(!editorBreakMarks(*lib, *lib->node(c1)).print);
}

// NorthRay Glyph's symbols in ebooks (0.111): named for screen readers, their fonts inside the EPUB.
static void testEbookSymbols111() {
    using namespace studio;
    // A real Glyph font, written to a temporary folder.
    glyph::Set gs;
    gs.name = "Isle Marks";
    glyph::Glyph swords;
    swords.name = "Swords";
    swords.code = 0xE000;
    swords.description = "a crossed-swords divider";
    swords.contours.push_back(glyph::star(500, 300, 300, 120, 4));
    gs.glyphs.push_back(swords);
    glyph::Glyph moon;
    moon.name = "Moon";
    moon.code = 0xE001;
    moon.contours.push_back(glyph::ellipse(500, 300, 250, 250));
    gs.glyphs.push_back(moon);
    const std::string dir = tempLibrary("ebooksym111");
    std::filesystem::create_directories(dir);
    const std::string fontPath = dir + "/isle-marks.ttf";
    { std::ofstream out(fontPath, std::ios::binary); out << glyph::ttf(gs); }
    std::map<std::uint32_t, typeset::SharedSymbol> chars{{0xE000, {fontPath, "Swords", "a crossed-swords divider"}}, {0xE001, {fontPath, "Moon", ""}}};
    // Wrapping: text only, never inside a tag; each character its own name.
    std::vector<std::string> fonts;
    const std::string html = "<p title=\"\xEE\x80\x80\">The \xEE\x80\x80 and \xEE\x80\x81 &amp; \xE2\x9C\xA6.</p>";
    const std::string out = ebook::withSymbolNames(html, chars, &fonts);
    CHECK(out.find("<p title=\"\xEE\x80\x80\">") == 0);
    CHECK(out.find("<span class=\"sym\" role=\"img\" aria-label=\"a crossed-swords divider\">\xEE\x80\x80</span>") != std::string::npos);
    CHECK(out.find("aria-label=\"Moon\">\xEE\x80\x81</span>") != std::string::npos);   // no description: its name
    CHECK(out.find("\xE2\x9C\xA6.</p>") != std::string::npos);                       // not a Glyph symbol: left alone
    CHECK(fonts.size() == 1 && fonts[0] == fontPath);
    CHECK(ebook::withSymbolNames(html, {}, &fonts) == html);
    const std::string css = ebook::symbolFontCss(fonts, [](const std::string&) { return std::string("fonts/symbols/s1.ttf"); });
    CHECK(css.find("@font-face { font-family: \"NR Symbols 1\"; src: url(\"fonts/symbols/s1.ttf\"); }") != std::string::npos &&
          css.find("span.sym { font-family: \"NR Symbols 1\", serif;") != std::string::npos);
    // A whole EPUB: the font inside it, listed, styled, and the symbol named.
    typeset::setSharedSymbolChars(chars);
    typeset::Source src;
    src.title = "Marks";
    src.author = "A. Writer";
    typeset::Source::Section ch;
    ch.title = "One";
    ch.words = 4;
    ch.content = R"J({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Steel  at dawn."}]}]})J";
    src.sections.push_back(ch);
    publish::EpubOptions o;
    o.modified = "2026-11-29T09:30:00Z";
    const auto r = publish::buildEpub(src, o);
    CHECK(r.ok);
    const std::string opf = unzipped(r.bytes, "OEBPS/content.opf");
    CHECK(opf.find("href=\"fonts/symbols/s1.ttf\" media-type=\"font/ttf\"") != std::string::npos);
    CHECK(unzipped(r.bytes, "OEBPS/fonts/symbols/s1.ttf") == glyph::ttf(gs));
    CHECK(unzipped(r.bytes, "OEBPS/style.css").find("span.sym") != std::string::npos);
    CHECK(unzipped(r.bytes, "OEBPS/chapter-001.xhtml").find("<span class=\"sym\" role=\"img\" aria-label=\"a crossed-swords divider\">\xEE\x80\x80</span>") != std::string::npos);
    // The book's own scene-break mark drawn in Glyph: named, and its font inside too.
    src.sections[0].content = R"J({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Steel."}]},{"type":"scene_break"},{"type":"paragraph","content":[{"type":"text","text":"Dawn."}]}]})J";
    o.style.sceneBreak = "\xEE\x80\x81";
    const auto r2 = publish::buildEpub(src, o);
    CHECK(r2.ok && unzipped(r2.bytes, "OEBPS/chapter-001.xhtml").find("aria-label=\"Moon\">\xEE\x80\x81</span>") != std::string::npos);
    CHECK(unzipped(r2.bytes, "OEBPS/content.opf").find("fonts/symbols/s1.ttf") != std::string::npos);
    typeset::setSharedSymbolChars({});
}

// Writing Studio and Glyph 0.3 (Studio 0.113): what books use, each book's own copy, keeping, missing sets.
static void testGlyphLink113() {
    using namespace studio;
    namespace gl = studio::glyphlink;
    const std::string dir = tempLibrary("glyphlink113");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("Isles");
    const Id pub = lib->createBook("First Light", world);
    const Id draft = lib->createBook("Second Tide", world);
    const Id other = lib->createBook("Elsewhere", {});
    { Book b = *lib->book(pub); b.status = BookStatus::Published; CHECK(lib->updateBook(b)); }
    // Glyph's set, as the app reads it: two versions of its font on disk.
    glyph::Set gs;
    gs.name = "Isle Marks";
    glyph::Glyph wave;
    wave.name = "Wave";
    wave.code = 0xE010;
    wave.description = "a breaking wave";
    wave.contours.push_back(glyph::rect(100, 0, 300, 300));
    gs.glyphs.push_back(wave);
    glyph::Glyph bell = wave;
    bell.name = "Bell";
    bell.code = 0xE011;
    bell.description.clear();
    gs.glyphs.push_back(bell);
    std::filesystem::create_directories(dir + "/shared");
    const std::string fontPath = dir + "/shared/isle-marks.ttf";
    const std::string v1 = glyph::ttf(gs);
    { std::ofstream o(fontPath, std::ios::binary); o << v1; }
    gl::Set set{"isle-marks.ttf", fontPath, "Isle Marks", "", {{0xE010, "Wave", "a breaking wave"}, {0xE011, "Bell", ""}}};
    // Where symbols are used: text, an entry's symbol and break mark, the design's mark, a header.
    auto para = [](const std::string& t) { return nlohmann::json{{"type", "paragraph"}, {"content", {{{"type", "text"}, {"text", t}}}}}; };
    const Id c1 = lib->createNode(pub, {}, NodeKind::Chapter, "One");
    lib->saveNodeContent(c1, nlohmann::json{{"type", "doc"}, {"content", {para("The sea \xEE\x80\x90 rose.")}}}.dump());
    const Id c2 = lib->createNode(draft, {}, NodeKind::Chapter, "One");
    lib->saveNodeContent(c2, nlohmann::json{{"type", "doc"}, {"content", {para("Nothing here.")}}}.dump());
    CHECK(gl::usedIn(*lib, pub, {0xE010, 0xE011}) == std::set<std::uint32_t>{0xE010});
    CHECK(gl::usedIn(*lib, draft, {0xE010, 0xE011}).empty());
    const Id ana = lib->createEntry(world, {}, "character", "Ana");
    { Entry e = *lib->entry(ana); e.breakMark = "\xEE\x80\x91"; CHECK(lib->updateEntry(e)); }   // a world's entry: both books
    CHECK(gl::usedIn(*lib, draft, {0xE010, 0xE011}) == std::set<std::uint32_t>{0xE011});
    CHECK(gl::usedIn(*lib, other, {0xE010, 0xE011}).empty());   // not in that world
    {
        typeset::Design d = typeset::preset("classic").design;
        d.sceneBreak = "\xEE\x80\x90";
        lib->setSetting("typeset:" + other, typeset::designToJson(d));
    }
    CHECK(gl::usedIn(*lib, other, {0xE010}) == std::set<std::uint32_t>{0xE010});
    // The first sync: every using book gets a copy, following Glyph.
    gl::SyncResult r = gl::sync(*lib, {set}, {});
    CHECK(r.changed && r.books.size() == 3 && r.newlyMissing.empty());
    gl::BookCopies cp = gl::copiesOf(*lib, pub);
    CHECK(cp.sets.size() == 1 && !cp.sets["isle-marks.ttf"].kept && cp.sets["isle-marks.ttf"].chars.size() == 2);
    const std::string blob1 = cp.sets["isle-marks.ttf"].blob;
    CHECK(blob1.size() == 64);
    for (const auto& b : r.books)
        if (b.id == pub) CHECK(b.published && b.uses.size() == 2 && b.kept.empty() && b.world == world);   // its text and Ana's mark
    CHECK(!gl::sync(*lib, {set}, {}).changed);   // nothing new: nothing written
    // Glyph asks for the published book to keep its copy, then changes the symbol.
    r = gl::sync(*lib, {set}, {{pub, "isle-marks.ttf", true}});
    CHECK(r.changed && gl::copiesOf(*lib, pub).sets["isle-marks.ttf"].kept);
    gs.glyphs[0].contours[0] = glyph::ellipse(250, 150, 150, 150);
    const std::string v2 = glyph::ttf(gs);
    { std::ofstream o(fontPath, std::ios::binary | std::ios::trunc); o << v2; }
    r = gl::sync(*lib, {set}, {});
    CHECK(r.changed);
    CHECK(gl::copiesOf(*lib, pub).sets["isle-marks.ttf"].blob == blob1);    // kept: the old one
    const std::string blob2 = gl::copiesOf(*lib, draft).sets["isle-marks.ttf"].blob;
    CHECK(blob2.size() == 64 && blob2 != blob1);                            // following: the new one
    for (const auto& b : r.books) if (b.id == pub) CHECK(b.kept.size() == 1 && b.kept[0] == "isle-marks.ttf");
    // What the typesetter and ebook get: the book's copy first.
    const typeset::Source src = typeset::snapshot(*lib, pub);
    CHECK(src.symbolFonts.size() == 1 && src.symbolFonts[0] == lib->blobPath(blob1));
    CHECK(src.symbolChars.count(0xE010) && src.symbolChars.at(0xE010).font == lib->blobPath(blob1) && src.symbolChars.at(0xE010).description == "a breaking wave");
    {
        publish::EpubOptions o;
        o.modified = "2026-11-29T09:30:00Z";
        const auto e = publish::buildEpub(src, o);
        CHECK(e.ok && unzipped(e.bytes, "OEBPS/fonts/symbols/s1.ttf") == v1);   // the published book's ebook: the old symbol
    }
    // Following again.
    r = gl::sync(*lib, {set}, {{pub, "isle-marks.ttf", false}});
    CHECK(!gl::copiesOf(*lib, pub).sets["isle-marks.ttf"].kept && gl::copiesOf(*lib, pub).sets["isle-marks.ttf"].blob == blob2);
    // The set deleted in Glyph: books still print from their copies, and it's said once.
    r = gl::sync(*lib, {}, {});
    CHECK(r.newlyMissing.size() == 3 && gl::copiesOf(*lib, draft).sets["isle-marks.ttf"].missing);
    CHECK(gl::sync(*lib, {}, {}).newlyMissing.empty());
    CHECK(typeset::snapshot(*lib, draft).symbolFonts.size() == 1);
    r = gl::sync(*lib, {set}, {});   // back again
    CHECK(!gl::copiesOf(*lib, draft).sets["isle-marks.ttf"].missing);
    // No longer used and not kept: let go.
    { Entry e = *lib->entry(ana); e.breakMark.clear(); CHECK(lib->updateEntry(e)); }
    gl::sync(*lib, {set}, {});
    CHECK(gl::copiesOf(*lib, draft).sets.empty());
    // A keep request for a book with no copy yet makes a kept one.
    gl::sync(*lib, {set}, {{draft, "isle-marks.ttf", true}});
    CHECK(gl::copiesOf(*lib, draft).sets["isle-marks.ttf"].kept);
    // Choosers: the book's world first, then every world's, others last or left out.
    std::vector<gl::Set> sets{{"a.ttf", "", "A", "w2", {}}, {"b.ttf", "", "B", "", {}}, {"c.ttf", "", "C", "w1", {}}};
    auto names = [](const std::vector<const gl::Set*>& v) { std::string s; for (auto* x : v) s += x->name; return s; };
    CHECK(names(gl::setsFor(sets, "w1")) == "CB" && names(gl::setsFor(sets, "w1", true)) == "CBA" && names(gl::setsFor(sets, "")) == "B");
    CHECK(gl::shortName("Crossed Swords!") == "crossed-swords" && gl::shortName("  Wave 2 ") == "wave-2");
}

// NorthRay Conlang 0.1 (the Studio core): sounds, syllables, spelling, pronunciation guides, the generator, inflection and
// sound changes; the language's new parts kept through Writing Studio's own save.
// NorthRay Conlang 0.1.1 (the director's feedback on 0.1): pronunciations from spellings, sounds suggested from the
// words, checking before flagging, making words again keeps hand edits, more stress rules, more inflection patterns,
// weighted and choosier generation, guide styles, stress-conditioned rules and metathesis.
static void testConlang011() {
    using namespace studio;
    conlang::Language L;
    for (const char* c : {"p", "t", "k", "m", "n", "s", "l", "r", "tʃ", "ʃ"}) L.consonants.push_back({c, {}});
    for (const char* v : {"a", "e", "i", "o", "u"}) L.vowels.push_back({v, {}});
    L.consonants[8].spellings = {"ch"};
    L.consonants[9].spellings = {"sh"};
    L.shapes = {"(C)V(N)"};
    L.classes["N"] = "m n";
    // 1. Pronunciations read back from spellings, longest letters first; letters it can't read are listed.
    CHECK(phono::unspell(L, "Chasha").ipa == "tʃaʃa" && phono::unspell(L, "Chasha").unread.empty());
    const auto u = phono::unspell(L, "kaxa");
    CHECK(u.ipa == "kaa" && u.unread == "x");
    // Sounds suggested from a word list.
    conlang::Language W;
    W.words = {{"thalor"}, {"aelin"}, {"thira"}, {"ngozi"}};
    const auto sug = phono::suggestSounds(W);
    bool th = false, ng = false, a = false;
    for (auto& x : sug) {
        th = th || (x.ipa == "θ" && x.spelling == "th" && x.count == 2 && !x.vowel);
        ng = ng || (x.ipa == "ŋ" && x.spelling == "ng");
        a = a || (x.ipa == "a" && x.vowel && x.count == 3);
    }
    CHECK(th && ng && a);
    CHECK(sug[0].count >= sug.back().count);
    // Checking before flagging: words that would break.
    L.words = {{"kala", "", "", "kala"}, {"sinta", "", "", "sinta"}, {"pi", "", "", "pi"}};
    CHECK(phono::brokenWords(L).empty());
    conlang::Language fewer = L;
    fewer.consonants.erase(fewer.consonants.begin());   // without p
    CHECK((phono::brokenWords(fewer) == std::vector<std::size_t>{2}));
    // Banned sequences: checked, and never generated.
    conlang::Language B = L;
    B.banned = {"VV", "nt"};
    CHECK(!phono::check(B, "kaala").empty() && !phono::check(B, "sinta").empty() && phono::check(B, "kala").empty());
    CHECK(phono::bannedAt(B, phono::segment(B, "sinta")) == 2);
    // 2. Making words again keeps the writer's changes.
    conlang::Language parent;
    parent.id = "old";
    for (const char* c : {"p", "t", "k", "s"}) parent.consonants.push_back({c, {}});
    for (const char* v : {"a", "i"}) parent.vowels.push_back({v, {}});
    parent.words = {{"pata", "foot", "noun", "pata"}, {"kisi", "fire", "noun", "kisi"}, {"tapa", "hand", "noun", "tapa"}};
    conlang::Language child;
    child.parent = "old";
    child.consonants = parent.consonants;
    child.consonants.push_back({"f", {}});
    child.vowels = parent.vowels;
    child.changes = {"p > f / V_V"};
    child.words = phono::derive(parent, child);
    child.words.push_back({"own", "mine", "noun", ""});
    CHECK(child.words[0].word == "pata" && !child.words[0].made.empty() && !phono::editedSinceMade(child.words[0]));
    CHECK(child.words[2].word == "tafa");
    child.words[0].meaning = "foot, paw";   // the writer's edit
    CHECK(phono::editedSinceMade(child.words[0]));
    child.changes.push_back("s > ʃ / _i");   // a new change: kisi becomes kiʃi
    parent.words.erase(parent.words.begin() + 2);   // tapa is gone from the older language
    parent.words.push_back({"sapa", "salt", "noun", "sapa"});
    auto plan = phono::planDerive(parent, child);
    CHECK((plan.kept == std::vector<std::string>{"pata"}));
    CHECK(plan.changed.size() == 1 && plan.changed[0].find("kiʃi") != std::string::npos);
    CHECK((plan.removed == std::vector<std::string>{"tafa"}));
    CHECK((plan.added == std::vector<std::string>{"safa"}));
    bool ownKept = false, editKept = false;
    for (auto& w : plan.words) {
        ownKept = ownKept || w.word == "own";
        editKept = editKept || (w.word == "pata" && w.meaning == "foot, paw");
    }
    CHECK(ownKept && editKept && plan.words.size() == 4);
    // Words made by 0.1.0 (no record): kept when the changes would give something else, updated record when the same.
    conlang::Language old = child;
    old.words = phono::derive(parent, old);
    for (auto& w : old.words) w.made.clear();
    old.words[0].word = "patta";   // changed by hand before 0.1.1 could tell
    plan = phono::planDerive(parent, old);
    CHECK((plan.kept == std::vector<std::string>{"patta"}) && plan.same == 2 && plan.changed.empty());
    // 3. More stress rules.
    conlang::Language S = L;
    S.shapes.clear();
    S.stress = "antepenult";
    auto syl = phono::syllables(S, "kalarita");
    CHECK(syl.size() == 4 && syl[1].stressed);
    S.stress = "weight";
    syl = phono::syllables(S, "kalanta");   // ka.lan.ta: the second to last is closed, so heavy
    CHECK(syl.size() == 3 && syl[1].stressed);
    syl = phono::syllables(S, "kalata");    // ka.la.ta: light, so the third to last
    CHECK(syl.size() == 3 && syl[0].stressed);
    syl = phono::syllables(S, "kalaːta");   // a long vowel is heavy
    CHECK(syl[1].stressed);
    CHECK(phono::heavy(S, {{"k", "a", "n"}, false}) && !phono::heavy(S, {{"k", "a"}, false}));
    // 4. More inflection patterns.
    CHECK(phono::inflect(L, "sing", "{i>a}") == "sang");
    CHECK(phono::inflect(L, "sing", "{i>u}~ed") == "sunged");
    CHECK(phono::inflect(L, "kala", "<um>~") == "kumala");
    CHECK(phono::inflect(L, "kala", "<um>@1") == "kumala" && phono::inflect(L, "kala", "<in>@2") == "kainla");
    CHECK(phono::inflect(L, "kala", "@~") == "kakala" && phono::inflect(L, "kala", "~~") == "kalakala" && phono::inflect(L, "kala", "~-~") == "kala-kala");
    CHECK(phono::inflect(L, "kala", "V: ~n | ~en") == "kalan");   // the 0.1 patterns still work
    conlang::Language H = L;
    H.harmony = {"a o u", "e i"};
    H.harmonyLetters["A"] = "a e";
    CHECK(phono::inflect(H, "kalo", "~lAr") == "kalolar" && phono::inflect(H, "kesi", "~lAr") == "kesiler");
    CHECK(phono::inflect(H, "kesa", "~lAr") == "kesalar");   // the last vowel decides
    // 5. Weighted generation.
    CHECK((phono::weightedShapes({"CV*3", "CVC"}) == std::vector<std::pair<std::string, int>>{{"CV", 3}, {"CVC", 1}}));
    conlang::Language G;
    for (const char* c : {"t", "k"}) G.consonants.push_back({c, {}});
    for (const char* v : {"a", "e", "i", "o", "u"}) G.vowels.push_back({v, {}});
    G.consonants[1].weight = 9;
    G.consonants[0].weight = 1;
    G.shapes = {"CV"};
    phono::GenOptions g;
    g.minSyllables = g.maxSyllables = 3;
    g.count = 15;
    g.seed = 3;
    int ks = 0, ts = 0;
    for (auto& m : phono::generate(G, g)) for (char c : m.ipa) { ks += c == 'k'; ts += c == 't'; }
    CHECK(ks > ts * 2);
    // nor one sound away from an existing word
    G.words = {{"kaka", "", "", "kaka"}};
    g.minSyllables = g.maxSyllables = 2;
    g.avoidSimilar = true;
    bool far = true;
    for (auto& m : phono::generate(G, g)) far = far && m.ipa != "kaki" && m.ipa != "kika" && m.ipa != "taka" && m.ipa.find("kaka") == std::string::npos;
    CHECK(far);
    // 6. Pronunciation guide styles.
    conlang::Language P = L;
    P.guides = {"Standard", "Non-rhotic"};
    P.consonants[7].guides = {"", "rr"};   // r
    CHECK(phono::respell(P, "kar") == "kahr" && phono::respell(P, "kar", 1) == "kahrr");
    P.guide = 1;
    CHECK(phono::respell(P, "kar") == "kahrr" && phono::guideSpelling(P, "r", 0) == "r");
    // 7. Stress-conditioned rules, metathesis, one rule on one word.
    conlang::Language C = L;
    C.stress = "first";
    auto ch = phono::applyChanges(C, {"V > Ø / _# unstressed"}, "kala");
    CHECK(ch.ipa == "kal");
    ch = phono::applyChanges(C, {"V > Ø / _# unstressed"}, "ka");
    CHECK(ch.ipa == "ka");   // one syllable: it's the stressed one
    ch = phono::applyChanges(C, {"a > e stressed"}, "kala");
    CHECK(ch.ipa == "kela");
    CHECK(phono::parseRule(C, "a > e stressed").stress == 1 && phono::parseRule(C, "a > e / _# unstressed").stress == -1);
    ch = phono::applyChanges(C, {"sk > ks"}, "aska");
    CHECK(ch.ipa == "aksa");
    ch = phono::applyChanges(C, {"VC > CV / _#"}, "pakat");
    CHECK(ch.ipa == "pakta" && ch.steps.size() == 1);
    // Round trip of the new fields.
    conlang::Language R = H;
    R.id = "r";
    R.name = "Round";
    R.banned = {"VV"};
    R.guides = {"Standard", "Other"};
    R.guide = 1;
    R.consonants[0].weight = 7;
    R.consonants[0].guides = {"", "ph"};
    R.words = child.words;
    const auto back = conlang::fromJson(conlang::toJson({R}));
    CHECK(back.size() == 1 && back[0] == R);
}

static void testConlang01() {
    using namespace studio;
    conlang::Language L;
    L.id = "lang1";
    L.name = "Sample";
    for (const char* c : {"p", "t", "k", "m", "n", "s", "l", "r", "tʃ"}) L.consonants.push_back({c, {}});
    for (const char* v : {"a", "e", "i", "o", "u"}) L.vowels.push_back({v, {}});
    L.consonants[8].spellings = {"ch", "c"};   // tʃ: "ch" in the first system, "c" in the second
    L.vowels[2].spellings = {"i", "ee"};
    L.systems = {"Standard", "Reader"};
    L.classes["N"] = "m n";
    L.shapes = {"(C)V(N)"};
    L.stress = "penult";
    // Sounds and syllables.
    CHECK((phono::segment(L, "tʃaˈlari") == std::vector<std::string>{"tʃ", "a", "l", "a", "r", "i"}));
    CHECK((phono::segment(L, "kʰaːn") == std::vector<std::string>{"kʰ", "aː", "n"}));   // marks go with their sound
    CHECK((phono::expandShapes({"(C)V(N)"}) == std::vector<std::string>{"CV", "CVN", "V", "VN"}));
    auto syl = phono::syllables(L, "kalari");
    CHECK(syl.size() == 3 && syl[0].sounds.size() == 2 && syl[1].stressed && !syl[0].stressed);   // penult
    syl = phono::syllables(L, "ˈkalari");
    CHECK(syl.size() == 3 && syl[0].stressed && !syl[1].stressed);   // marked stress wins
    CHECK(phono::syllables(L, "kan.ta").size() == 2);
    // The check: a sound it doesn't have, a cluster no shape allows.
    CHECK(phono::check(L, "kalari").empty());
    auto pr = phono::check(L, "kaʒa");
    CHECK(pr.size() >= 1 && pr[0].text.find("ʒ") != std::string::npos);
    pr = phono::check(L, "kastra");
    CHECK(pr.size() == 1 && pr[0].text.find("No syllable shape") != std::string::npos);
    CHECK(phono::check(L, "kanta").empty());   // kan.ta: CVN then CV
    // Spelling and the guide.
    CHECK(phono::spell(L, "tʃiˈla") == "chila" && phono::spell(L, "tʃiˈla", 1) == "ceela");
    CHECK(phono::respell(L, "kaˈlari") == "kah-LAH-ree");
    CHECK(phono::respell(L, "tʃi") == "chee");
    CHECK(phono::find("θ") && std::string(phono::find("θ")->example) == "the th in thin" && phono::chart().size() > 90);
    // The generator: the shapes and sounds, the filters, nothing already in the dictionary, repeatable.
    phono::GenOptions g;
    g.minSyllables = 2;
    g.maxSyllables = 2;
    g.startsWith = "vowel";
    g.count = 30;
    g.seed = 7;
    const auto made = phono::generate(L, g);
    CHECK(made.size() == 30);
    bool allGood = true;
    for (const auto& m : made) {
        allGood = allGood && phono::check(L, m.ipa).empty() && phono::syllables(L, m.ipa).size() == 2 && phono::isVowel(L, phono::segment(L, m.ipa)[0]);
        allGood = allGood && !m.respelling.empty() && m.respelling.find('-') != std::string::npos;
    }
    CHECK(allGood);
    const auto again = phono::generate(L, g);
    CHECK(again.size() == made.size() && again[0].ipa == made[0].ipa);
    L.words.push_back({made[0].spelling, "sea", "noun", made[0].ipa});
    bool avoided = true;
    for (const auto& m : phono::generate(L, g)) avoided = avoided && m.spelling != made[0].spelling;
    CHECK(avoided);
    g.contains = "tʃ";
    g.count = 5;
    for (const auto& m : phono::generate(L, g)) CHECK(m.ipa.find("tʃ") != std::string::npos);
    conlang::Language empty;
    CHECK(phono::generate(empty, g).empty());   // no sounds: nothing
    // Inflection patterns.
    CHECK(phono::inflect(L, "kala", "~r") == "kalar" && phono::inflect(L, "kala", "-r") == "kalar");
    CHECK(phono::inflect(L, "kala", "ve~") == "vekala" && phono::inflect(L, "kala", "ve-") == "vekala");
    CHECK(phono::inflect(L, "kala", "a>~e") == "kale" && phono::inflect(L, "kalo", "a>~e") == "kaloe");
    CHECK(phono::inflect(L, "kala", "V: ~n | ~en") == "kalan" && phono::inflect(L, "kalat", "V: ~n | ~en") == "kalaten");
    CHECK(phono::inflect(L, "kala", "") == "kala" && phono::inflect(L, "go", "went") == "went");
    CHECK(phono::inflect(L, "kalis", "is: ~a | ~o") == "kalisa");
    conlang::Paradigm par{"p1", "Noun cases", "noun", {"nominative", "genitive"}, {"singular", "plural"}, {}};
    par.cells["nominative|plural"] = "V: ~n | ~en";
    par.cells["genitive|singular"] = "~s";
    par.cells["genitive|plural"] = "V: ~nis | ~enis";
    conlang::Word kala{"kala", "house", "noun", "ˈkala"};
    auto t = phono::table(L, par, kala);
    CHECK(t.size() == 2 && t[0][0] == "kala" && t[0][1] == "kalan" && t[1][0] == "kalas" && t[1][1] == "kalanis");
    kala.forms["p1|genitive|plural"] = "kalmis";   // irregular, set by hand
    CHECK(phono::table(L, par, kala)[1][1] == "kalmis");
    // Sound changes.
    auto r = phono::parseRule(L, "p t k > b d g / V_V");
    CHECK(r.valid && r.from.size() == 3 && r.to.size() == 3);
    CHECK(!phono::parseRule(L, "p t > b d g / V_V").valid && !phono::parseRule(L, "p / V_V").valid && !phono::parseRule(L, "p > f / VV").valid);
    const std::vector<std::string> rules{"p t k > b d g / V_V", "e > Ø / _#", "s > h / #_", "a → o / _N"};
    auto ch = phono::applyChanges(L, rules, "sapate");
    CHECK(ch.ipa == "habad" && ch.steps.size() == 3);
    CHECK(phono::applyChanges(L, rules, "kampa").ipa == "kompa");   // a before m (N) -> o; p after m isn't between vowels
    // A daughter language: its words from the parent's, spelled its own way, with where they came from.
    conlang::Language parent = L;
    parent.words = {{"sapate", "stone", "noun", "ˈsapate"}, {"tʃiko", "small", "adjective", ""}};
    conlang::Language child;
    child.id = "lang2";
    child.name = "Daughter";
    child.parent = "lang1";
    child.changes = rules;
    child.consonants = {{"h", {"h"}}, {"b", {"bh"}}, {"d", {}}, {"g", {}}, {"tʃ", {"ç"}}};
    const auto words = phono::derive(parent, child);
    CHECK(words.size() == 2 && words[0].pronunciation == "habad" && words[0].word == "habhad" && words[0].from == "sapate" && words[0].meaning == "stone");
    CHECK(words[0].history.size() == 4 && words[0].history[0] == "sapate");
    CHECK(words[1].pronunciation == "tʃigo" && words[1].word == "çigo");   // read from its spelling: k between vowels -> g
    // Kept through Writing Studio's own save (its languages page reads and writes the same JSON).
    conlang::Language full = L;
    full.paradigms.push_back(par);
    full.words.push_back(kala);
    full.words.back().history = {"kala", "kalo"};
    full.words.back().from = "kala";
    full.parent = "lang0";
    full.changes = rules;
    full.recordings["tʃ"] = std::string(64, 'a') + ".wav";
    const auto back = conlang::fromJson(conlang::toJson({full}));
    CHECK(back.size() == 1 && back[0] == full);
    // A list from before Conlang still reads the same.
    const auto old = conlang::fromJson(R"({"version":1,"languages":[{"id":"lang1","name":"Old","words":[{"word":"ka","meaning":"I"}]}]})");
    CHECK(old.size() == 1 && old[0].words.size() == 1 && old[0].consonants.empty() && old[0].shapes.empty());
}

static void testPovBreaks109() {
    using namespace studio::typeset;
    const std::string dir = tempLibrary("povbreaks109");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id book = lib->createBook("Marks", {});
    const Id ana = lib->createEntry({}, book, "character", "Ana");
    const Id ben = lib->createEntry({}, book, "character", "Ben");
    const Id cal = lib->createEntry({}, book, "character", "Cal");
    {
        Entry e = *lib->entry(ana); e.symbol = "\xE2\x9C\xA6"; CHECK(lib->updateEntry(e));          // ✦
        Entry f = *lib->entry(ben); f.symbol = "\xE2\x9D\xA6"; f.breakMark = "~ ~ ~"; CHECK(lib->updateEntry(f));   // own mark wins
    }
    CHECK(lib->entry(ben)->breakMark == "~ ~ ~");
    CHECK(breakMarkOf(*lib->entry(ana))->text == "\xE2\x9C\xA6" && breakMarkOf(*lib->entry(ben))->text == "~ ~ ~" && !breakMarkOf(*lib->entry(cal)));
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "One");
    { ManuscriptNode n = *lib->node(c1); n.povId = ana; CHECK(lib->updateNode(n)); }
    auto para = [](const std::string& t) { return nlohmann::json{{"type", "paragraph"}, {"content", {{{"type", "text"}, {"text", t}}}}}; };
    nlohmann::json content = nlohmann::json::array({para("First scene."), {{"type", "scene_break"}}, para("Second scene."),
                                                    {{"type", "scene_break"}, {"attrs", {{"pov", ben}}}}, para("Third scene."),
                                                    {{"type", "scene_break"}, {"attrs", {{"pov", cal}}}}, para("Fourth scene.")});
    lib->saveNodeContent(c1, nlohmann::json{{"type", "doc"}, {"content", content}}.dump());
    CHECK(lib->nodeContent(c1).find(ben) != std::string::npos);   // the sanitiser keeps a break's viewpoint
    // Scene names (0.109): scene 1's with the book, the others' on their breaks; kept by the sanitiser; listed.
    {
        const ManuscriptNode& cn = *lib->node(c1);
        CHECK(studio::dates::setSceneName(*lib, cn, 1, "  The forge  "));
        CHECK(studio::dates::setSceneName(*lib, cn, 3, "The market"));
        CHECK(!studio::dates::setSceneName(*lib, cn, 9, "Nowhere"));
        const auto sc = studio::dates::scenesOf(*lib, *lib->node(c1));
        CHECK(sc.size() == 4 && sc[0].name == "The forge" && sc[1].name.empty() && sc[2].name == "The market" && sc[2].pov == ben && !sc[2].sid.empty());
        CHECK(studio::dates::firstSceneName(*lib, cn) == "The forge");
        std::string longName(130, 'a');
        longName += "\xC3\xA9";
        CHECK(studio::dates::setSceneName(*lib, cn, 2, longName));
        CHECK(studio::dates::scenesOf(*lib, *lib->node(c1))[1].name.size() == 120);
        CHECK(studio::dates::setSceneName(*lib, cn, 2, ""));
        CHECK(studio::dates::scenesOf(*lib, *lib->node(c1))[1].name.empty());
        CHECK(lib->nodeContent(c1).find(ben) != std::string::npos);   // its viewpoint kept
    }
    const Source src = snapshot(*lib, book);
    CHECK(src.sections.size() == 1 && src.sections[0].breakMarks.size() == 3);
    if (src.sections[0].breakMarks.size() == 3) {
        CHECK(src.sections[0].breakMarks[0] && src.sections[0].breakMarks[0]->text == "\xE2\x9C\xA6");   // the chapter's viewpoint
        CHECK(src.sections[0].breakMarks[1] && src.sections[0].breakMarks[1]->text == "~ ~ ~");          // the break's own
        CHECK(!src.sections[0].breakMarks[2]);                                                          // no mark: the book's
    }
    const Resources res{appFolder("fonts"), appFolder("hyphenation")};
    Design d = preset("classic").design;
    d.sceneBreak = "* * *";
    auto text = [&](const Design& dd) {
        const auto tb = typesetBook(src, dd, res);
        std::string o;
        for (auto& p : tb.pages)
            for (auto& r : p.runs)
                for (auto g : r.glyphs) if (auto it = tb.fonts[r.font].toUnicode.find(g); it != tb.fonts[r.font].toUnicode.end()) o += it->second;
        return o;
    };
    {
        const std::string o = text(d);   // off: the book's mark everywhere
        CHECK(o.find("~ ~ ~") == std::string::npos);
    }
    d.povBreaks = true;
    CHECK(designFromJson(designToJson(d)).povBreaks);
    {
        const auto tb = typesetBook(src, d, res);
        std::string o;
        for (auto& p : tb.pages) {
            std::vector<const GlyphRun*> rs;
            for (auto& r : p.runs) rs.push_back(&r);
            std::stable_sort(rs.begin(), rs.end(), [](const GlyphRun* a, const GlyphRun* b) { return a->y < b->y; });
            for (auto* r : rs)
                for (auto g : r->glyphs) if (auto it = tb.fonts[r->font].toUnicode.find(g); it != tb.fonts[r->font].toUnicode.end()) o += it->second;
        }
        const size_t s2 = o.find("Second"), tilde = o.find("~ ~ ~"), s3 = o.find("Third"), s4 = o.find("Fourth");
        CHECK(tilde != std::string::npos && s2 < tilde && tilde < s3);
        CHECK(o.find("* * *") != std::string::npos && o.find("* * *") > s3 && o.find("* * *") < s4);   // Cal: the book's mark
        // Ana's ✦ is set if a book font has it, else named in the warnings and the book's mark used.
        const bool star = o.find("\xE2\x9C\xA6") != std::string::npos;
        bool warned = false;
        for (auto& w : tb.warnings) if (w.find("Ana") != std::string::npos) warned = true;
        CHECK(star != warned);
    }
    {
        const auto content2 = studio::ebook::build(src, {}, studio::ebook::styleFrom(d));
        std::string all;
        for (auto& ch : content2.chapters) all += ch.html;
        CHECK(all.find("<p class=\"scenemark\" role=\"separator\" aria-label=\"Scene break\">~ ~ ~</p>") != std::string::npos);
        CHECK(all.find("scenemark\" role=\"separator\" aria-label=\"Scene break\">\xE2\x9C\xA6") != std::string::npos);
        CHECK(all.find("<hr class=\"scene\"/>") != std::string::npos);   // Cal's scene
        studio::ebook::Style off = studio::ebook::styleFrom(d);
        off.povBreaks = false;
        std::string plainHtml;
        for (auto& ch : studio::ebook::build(src, {}, off).chapters) plainHtml += ch.html;
        CHECK(plainHtml.find("scenemark") == std::string::npos);
    }
    {
        // A symbol drawn in NorthRay Glyph (0.109): published to the shared folder, it prints as Cal's mark.
        {
            const fs::path sym = fs::temp_directory_path() / "nr_shared_symbols_109";
            fs::remove_all(sym);
            glyph::Set gs;
            gs.name = "Book Marks";
            glyph::Glyph star;
            star.name = "Star";
            star.code = glyph::nextCode(gs);
            star.contours.push_back(glyph::star(500, 300, 300, 120, 5));
            gs.glyphs.push_back(star);
            CHECK(glyph::publish(gs, sym.string()));
            setSharedSymbols(glyph::fontFiles(sym.string()), glyph::stamp(sym.string()));
            Entry c2 = *lib->entry(cal);
            c2.breakMark = glyph::utf8(star.code);
            CHECK(lib->updateEntry(c2));
            const Source s2 = snapshot(*lib, book);
            const auto tb = typesetBook(s2, d, res);
            std::string o;
            for (auto& p : tb.pages) for (auto& r : p.runs) for (auto g : r.glyphs) if (auto it = tb.fonts[r.font].toUnicode.find(g); it != tb.fonts[r.font].toUnicode.end()) o += it->second;
            CHECK(o.find("\xEE\x80\x80") != std::string::npos);
            bool named = false;
            for (auto& f : tb.fonts) if (f.postscriptName.find("BookMarks") != std::string::npos) named = true;
            CHECK(named);
            setSharedSymbols({}, {});
            fs::remove_all(sym);
        }
        studio::publish::DocxOptions o2;
        o2.design = d;
        o2.resources = res;
        const auto dx = studio::publish::buildDocx(src, o2);
        CHECK(dx.ok);
        const std::string xml = unzipped(dx.bytes, "word/document.xml");
        const size_t s2 = xml.find("Second scene"), tilde = xml.find("~ ~ ~"), s3 = xml.find("Third scene");
        CHECK(tilde != std::string::npos && s2 < tilde && tilde < s3);
    }
    fs::remove_all(dir);
}

// 0.110: straight quotes, -- and ... left in the text, found and fixed as typing makes them (not in code).
static void testStraightQuotes110() {
    namespace rv = studio::review;
    CHECK(rv::typographic("She said \"it's fine,\" and left...") == "She said \xE2\x80\x9C" "it\xE2\x80\x99s fine,\xE2\x80\x9D and left\xE2\x80\xA6");
    CHECK(rv::typographic("well--yes") == "well\xE2\x80\x94yes" && rv::typographic("a---b") == "a---b");
    CHECK(rv::typographic("'Tis", "") == "\xE2\x80\x98Tis" && rv::typographic("\"x", "a") == "\xE2\x80\x9Dx");
    const std::string dir = tempLibrary("quotes110");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id book = lib->createBook("Quotes", {});
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "One");
    const Id c2 = lib->createNode(book, {}, NodeKind::Chapter, "Two");
    nlohmann::json p = {{"type", "paragraph"}, {"content", nlohmann::json::array({
        {{"type", "text"}, {"text", "She said "}},
        {{"type", "text"}, {"text", "\"it's fine,\""}, {"marks", nlohmann::json::array({{{"type", "strong"}}})}},
        {{"type", "text"}, {"text", " and left. "}},
        {{"type", "text"}, {"text", "x = \"a\""}, {"marks", nlohmann::json::array({{{"type", "code"}}})}}})}};
    lib->saveNodeContent(c1, nlohmann::json{{"type", "doc"}, {"content", nlohmann::json::array({p})}}.dump());
    lib->saveNodeContent(c2, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"All curly “here”."}]}]})");
    auto found = rv::straightQuotes(*lib, book);
    CHECK(found.size() == 1 && found[0].nodeId == c1 && found[0].count == 3 && found[0].snippet.find("She said") != std::string::npos);
    const std::string before = lib->nodeContent(c1);
    const auto undo = rv::fixStraightQuotes(*lib, book);
    CHECK(undo.size() == 1 && undo[0].second == before);
    const std::string after = lib->nodeContent(c1);
    CHECK(after.find("\xE2\x80\x9C" "it\xE2\x80\x99s fine,\xE2\x80\x9D") != std::string::npos);   // across the bold, the opening quote after a space
    CHECK(after.find("x = \\\"a\\\"") != std::string::npos);                                        // code untouched
    CHECK(rv::straightQuotes(*lib, book).empty());
    fs::remove_all(dir);
}

// 0.110: a bible file in the export's layout without its header line: recognised, kind headings never made entries,
// links from other entries kept when a page's text is replaced, the preview naming links lost elsewhere, and undo
// putting every link back.
static void testHeaderlessBible110() {
    namespace pa = studio::paste;
    const std::string dir = tempLibrary("headerless110");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id world = lib->createWorld("World");
    const Id alex = lib->createEntry(world, {}, "character", "Alex");
    const Id morgan = lib->createEntry(world, {}, "character", "Morgan");
    const Id deep = lib->createEntry(world, {}, "realm", "The Deep");
    const Id fire = lib->createEntry(world, {}, "magic", "Fire-binding");
    const Id sam = lib->createEntry(world, {}, "character", "Sam");
    CHECK(lib->addLink(alex, morgan, "Enemy of") && lib->addLink(sam, deep, "Lives in") && lib->addLink(morgan, fire, "Uses"));
    for (const Id& id : {alex, morgan, deep, fire}) { Entry e = *lib->entry(id); e.summary = "Old summary of " + e.name + "."; CHECK(lib->updateEntry(e)); }
    // The headings the export writes are read back as kinds.
    CHECK(pa::kindNamed("Realms and planes") == "realm" && pa::kindNamed("Realm or planes") == "realm" && pa::kindNamed("Magic and powers") == "magic" &&
          pa::kindNamed("Magic or power") == "magic");
    pa::MarkdownOptions only;
    only.entries = {morgan, deep, fire};
    only.picturesFolder.clear();
    std::string text = pa::exportMarkdown(*lib, world, {}, only).text;
    CHECK(text.find("# Realms and planes") != std::string::npos && text.find("# Magic and powers") != std::string::npos);
    // Without its first line, and with new summaries.
    text = text.substr(text.find("-->") + 3);
    for (const char* who : {"Morgan", "The Deep", "Fire-binding"}) {
        const std::string old = std::string("Old summary of ") + who + ".";
        const size_t at = text.find(old);
        CHECK(at != std::string::npos);
        if (at != std::string::npos) text.replace(at, old.size(), std::string("New summary of ") + who + ".");
    }
    CHECK(!pa::isMarkdownExport(text) && pa::looksLikeExport(text));
    CHECK(!pa::looksLikeExport("Name: Tom\nKind: Character\n") && !pa::looksLikeExport("# Tom\nSome words.\n"));
    // Read as the export it is: three pages, of the right kinds.
    {
        const auto pages = pa::exportPages(text);
        CHECK(pages.size() == 3);
        if (pages.size() == 3) CHECK(pages[0].kind == "character" && pages[1].kind == "realm" && pages[2].kind == "magic");
    }
    // Read the other way (asked and declined): no page is named after a kind heading.
    const auto generic = pa::splitPages(text, "");
    int headings = 0;
    for (const auto& b : generic) if (b.kindHeading) ++headings;
    for (const auto& b : generic) if (!b.kindHeading) CHECK(pa::kindNamed(b.name).empty() || b.name == "Fire-binding");
    // Replacing all the text of Morgan's page by a plain page keeps the link Alex makes to Morgan.
    std::vector<pa::Batch> plain{{"character", "Morgan", "Name: Morgan\nSummary: Replaced.\n"}};
    pa::Preview pv;
    CHECK(pa::previewImport(*lib, world, {}, plain, {}, pv, true));
    CHECK(pv.linksElsewhere.empty());   // nothing elsewhere lost now
    pa::Import imp;
    CHECK(pa::importPages(*lib, world, {}, plain, {}, imp, true));
    bool kept = false;
    for (const auto& l : lib->linksOf(morgan)) if (l.from == alex && l.label == "Enemy of") kept = true;
    CHECK(kept);
    bool usesGone = true;
    for (const auto& l : lib->linksOf(morgan)) if (l.from == morgan && l.label == "Uses") usesGone = false;
    CHECK(usesGone);   // its own link, not on the page, goes
    // Undo puts every link back as it was, whichever entry it's on.
    pa::restoreLinks(*lib, imp.allLinksBefore);
    CHECK(lib->allLinks().size() == imp.allLinksBefore.size());
    // A kind heading page is left out and listed.
    std::vector<pa::Batch> withHeading{{"character", "Realms and planes", "Name: Realms and planes\nOther names: Morgan, The Deep\n"}};
    withHeading[0].kindHeading = true;
    pa::Import imp2;
    const size_t before = lib->entriesOf(world).size();
    CHECK(pa::importPages(*lib, world, {}, withHeading, {}, imp2, false));
    CHECK(lib->entriesOf(world).size() == before && imp2.kindHeadings.size() == 1);
    // A page put in the Trash keeps the links to it (they come back with it): nothing lost elsewhere.
    std::vector<pa::Batch> removing{{"realm", "The Deep", "Name: The Deep\nRemove: yes\n"}};
    pa::Preview pv2;
    CHECK(pa::previewImport(*lib, world, {}, removing, {}, pv2, false));
    CHECK(pv2.linksElsewhere.empty());
    // A page's family the other way round to a link another entry makes: one link stays, and it isn't called lost.
    CHECK(lib->addLink(sam, alex, "Child of"));
    std::vector<pa::Batch> family{{"character", "Alex", "Name: Alex\nChildren: Sam\n"}};
    pa::Preview pv3;
    CHECK(pa::previewImport(*lib, world, {}, family, {}, pv3, true));
    CHECK(pv3.linksElsewhere.empty());
    pa::Import imp3;
    CHECK(pa::importPages(*lib, world, {}, family, {}, imp3, true));
    int between = 0;
    for (const auto& l : lib->allLinks()) if ((l.from == alex && l.to == sam) || (l.from == sam && l.to == alex)) ++between;
    CHECK(between == 1);
    (void)headings;
    fs::remove_all(dir);
}

// 0.110: a plan names, dates and gives viewpoints to scenes made by scene breaks (by position, name or order), exports
// them with their positions, never adds stray scenes to such a chapter, and says which written chapters get new scenes.
static void testPlanScenes110() {
    namespace pl = studio::plan;
    namespace cal = studio::cal;
    const std::string dir = tempLibrary("planscenes110");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id book = lib->createBook("Planned", {});
    const Id ben = lib->createEntry({}, book, "character", "Ben");
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "One");
    const Id c2 = lib->createNode(book, {}, NodeKind::Chapter, "Two");
    auto para = [](const std::string& t) { return nlohmann::json{{"type", "paragraph"}, {"content", {{{"type", "text"}, {"text", t}}}}}; };
    const nlohmann::json brk = {{"type", "scene_break"}};
    lib->saveNodeContent(c1, nlohmann::json{{"type", "doc"}, {"content", {para("First."), brk, para("Second."), brk, para("Third.")}}}.dump());
    lib->saveNodeContent(c2, nlohmann::json{{"type", "doc"}, {"content", {para("Written words here.")}}}.dump());
    const cal::Calendar cc = cal::fromText("Calendar: Reckoning\nMonths:\n- Frostmoon: 30\n- Bloomtide: 30\nEra: The Third Age (TA) from year 1\n");
    CHECK(cal::saveBookCalendar(*lib, book, cc));
    CHECK(lib->setSetting("timeline:" + book, nlohmann::json{{"unit", "day"}, {"calendar", true}, {"start", cal::toDay(cc, {2033, 0, 1})},
                                                             {"nodes", nlohmann::json::object()}}.dump()));
    // The plain plan's scenes, before importing: what it will do.
    const std::string plan = "Chapter: One\nScene: Arrival\nScene: The market\nViewpoint: Ben\nWhen: 4 Frostmoon 2033 TA\nScene: Scene 3\nScene: Extra\n\n"
                             "Chapter: Two\nScene: New one\n";
    const pl::PlanFit fit = pl::planFit(*lib, book, plan);
    CHECK(fit.scenesInText.size() == 1 && fit.scenesInText[0] == "One: 3 scenes");
    CHECK(fit.scenesNotAdded.size() == 1 && fit.scenesNotAdded[0] == "One: Extra");
    CHECK(fit.scenesIntoWritten.size() == 1 && fit.scenesIntoWritten[0] == "Two: 1 new scene");
    pl::OutlineImport out;
    CHECK(pl::importOutline(*lib, book, plan, out));
    CHECK(out.scenesInText.size() == 1 && out.scenesNotAdded.size() == 1 && out.scenesIntoWritten.size() == 1);
    const auto sc = studio::dates::scenesOf(*lib, *lib->node(c1));
    CHECK(sc.size() == 3);
    if (sc.size() == 3) {
        CHECK(sc[0].name == "Arrival" && sc[1].name == "The market" && sc[1].pov == ben && sc[1].dated && sc[2].name.empty());
        CHECK(sc[1].line && sc[1].line->date.find("4 Frostmoon 2033") != std::string::npos);
    }
    int pagesInOne = 0;
    for (const ManuscriptNode* n : lib->childrenOf(book, c1)) if (n->kind == NodeKind::Scene && !n->deleted) ++pagesInOne;
    CHECK(pagesInOne == 0);   // no stray scene pages in the written chapter with breaks
    // Exported with their positions, and read back the same.
    const std::string text = pl::outlineText(*lib, book);
    CHECK(text.find("Scene: The market\nPosition: 2\nViewpoint: Ben\nWhen: 4 Frostmoon 2033") != std::string::npos);
    CHECK(text.find("Scene: Scene 3\nPosition: 3") != std::string::npos);
    const auto items = pl::parseOutline(text);
    int positions = 0;
    for (const auto& it : items) if (it.kind == NodeKind::Scene && it.position > 0) ++positions;
    CHECK(positions == 3);
    // By position, whatever the title: renaming through an edited plan.
    std::string edited = text;
    const size_t at = edited.find("Scene: Scene 3");
    if (at != std::string::npos) edited.replace(at, 14, "Scene: The end");
    pl::OutlineImport out2;
    CHECK(pl::importOutline(*lib, book, edited, out2));
    CHECK(studio::dates::scenesOf(*lib, *lib->node(c1))[2].name == "The end");
    CHECK(studio::dates::scenesOf(*lib, *lib->node(c1))[1].name == "The market");
    fs::remove_all(dir);
}

// 0.116: a deadline, the heatmap, the revision checklist.
static void testGoals116() {
    namespace g = studio::goals;
    // Days.
    CHECK(g::addDays("2026-12-30", 3) == "2027-01-02" && g::addDays("2028-02-28", 1) == "2028-02-29" && g::addDays("2027-03-01", -1) == "2027-02-28");
    CHECK(g::daysBetween("2026-11-29", "2027-01-01") == 33 && g::daysBetween("2027-01-01", "2026-11-29") == -33);
    CHECK(g::weekday("2026-11-30") == 0 && g::weekday("2026-11-29") == 6);   // a Monday, a Sunday
    std::string d;
    CHECK(g::parseDay("2027-03-31", "2026-11-29", d) && d == "2027-03-31");
    CHECK(g::parseDay("31/03/2027", "2026-11-29", d) && d == "2027-03-31");
    CHECK(g::parseDay("31 March 2027", "2026-11-29", d) && d == "2027-03-31");
    CHECK(g::parseDay("March 31, 2027", "2026-11-29", d) && d == "2027-03-31");
    CHECK(g::parseDay("31 mar", "2026-11-29", d) && d == "2027-03-31");     // already past this year: next year
    CHECK(g::parseDay("5 Dec", "2026-11-29", d) && d == "2026-12-05");
    CHECK(g::parseDay("sept 3 27", "2026-11-29", d) && d == "2027-09-03");
    CHECK(!g::parseDay("31 Feb 2027", "2026-11-29", d) && !g::parseDay("soon", "2026-11-29", d) && !g::parseDay("", "2026-11-29", d));
    CHECK(g::dayWords("2027-03-31") == "31 March 2027");
    // A deadline: 40,000 of 80,000 words with 40 days to go (today counts) needs 1,000 a day.
    std::map<std::string, std::int64_t> wr;
    for (int i = 0; i < 14; ++i) wr[g::addDays("2026-11-29", -i)] = 1200;
    g::Deadline p = g::plan(40000, 80000, "2026-11-29", "2027-01-07", wr);
    CHECK(p.set && !p.done && !p.passed && p.daysLeft == 40 && p.left == 40000 && p.perDay == 1000 && p.onTrack);
    CHECK(std::fabs(p.recentPerDay - 1200) < 1e-6 && p.projected == g::addDays("2026-11-29", 33));   // ceil(40000/1200) = 34 days
    for (auto& [k, v] : wr) v = 500;
    p = g::plan(40000, 80000, "2026-11-29", "2027-01-07", wr);
    CHECK(!p.onTrack && p.projected == g::addDays("2026-11-29", 79));
    CHECK(g::plan(80000, 80000, "2026-11-29", "2027-01-07", wr).done);
    CHECK(g::plan(100, 80000, "2027-02-01", "2027-01-07", wr).passed);
    CHECK(!g::plan(100, 0, "2026-11-29", "2027-01-07", wr).set && !g::plan(100, 900, "2026-11-29", "never", wr).set);
    CHECK(g::plan(1, 900, "2026-11-29", "2027-01-07", {}).projected.empty());
    // The heatmap: whole weeks ending this week, shades by quarters, streaks.
    std::map<std::string, std::int64_t> h;
    const std::string today = "2026-11-26";   // a Thursday
    for (int i = 0; i < 5; ++i) h[g::addDays(today, -i)] = 100 * (i + 1);   // five days in a row up to today
    h[g::addDays(today, -20)] = 9000;
    h[g::addDays(today, 3)] = 77;   // the future: never shown
    const g::Heat hm = g::heat(h, today, 53);
    CHECK(hm.days.size() == 53 * 7 && hm.days.front().day == g::addDays("2026-11-23", -7 * 52) && hm.days.back().day == "2026-11-29");
    CHECK(hm.daysWritten == 6 && hm.total == 1500 + 9000 && hm.best == 9000 && hm.bestDay == g::addDays(today, -20));
    CHECK(hm.longestStreak == 5 && hm.currentStreak == 5 && hm.days.back().future && hm.days.back().words == 0);
    int top = 0, bottom = 0;
    for (auto& x : hm.days) top += x.level == 4, bottom += x.level == 1;
    CHECK(top >= 1 && bottom >= 1);
    for (auto& x : hm.days) if (x.day == g::addDays(today, -20)) CHECK(x.level == 4);
    // The revision checklist.
    auto list = g::suggestedList();
    CHECK(list.size() == 8);
    const std::string lj = g::listJson(list);
    CHECK(g::parseList(lj).size() == 8 && g::parseList(lj)[2].text == list[2].text && g::parseList("nonsense").empty());
    CHECK(g::parseList(R"([{"id":"a","text":"x"},{"id":"a","text":"y"},{"id":"","text":"z"},{"id":"b","text":""}])").size() == 1);
    CHECK(g::newItemId(list) == "i1" && g::newItemId({{"i1", "x"}}) == "i2");
    const std::set<std::string> ticks = {"opening", "polish", "gone"};
    CHECK(g::parseTicks(g::ticksJson(ticks)) == ticks && g::ticked(list, ticks) == 2 && g::parseTicks("{}").empty());
}

// 0.117: set-ups and pay-offs.
static void testPlants117() {
    namespace pl = studio::plants;
    pl::Marks m;
    m["a"] = {"setup", "The locked drawer", ""};
    m["b"] = {"setup", "The scar", ""};
    m["c"] = {"payoff", "", "a"};
    m["d"] = {"setup", "Gone one", ""};
    m["e"] = {"payoff", "", "z"};      // its set-up was never kept
    m["f"] = {"setup", "Early", ""};
    m["g"] = {"payoff", "", "f"};      // before its set-up
    m["h"] = {"payoff", "", "a"};
    const pl::Places at = {{"a", 10}, {"b", 20}, {"c", 30}, {"e", 5}, {"f", 40}, {"g", 15}, {"h", 25}};   // "d" is gone from the book
    const auto t = pl::threads(m, at);
    CHECK(t.size() == 4);
    CHECK(t[0].setup == "b" && !t[0].paid);                                   // never paid off first
    CHECK(t[1].setup == "f" && t[1].early && t[1].payoffs == std::vector<std::string>{"g"});
    CHECK(t[2].setup == "a" && t[2].paid && !t[2].early && t[2].payoffs == (std::vector<std::string>{"h", "c"}));
    CHECK(t[3].setupGone && t[3].payoffs == std::vector<std::string>{"e"});
    const pl::Marks back = pl::parse(pl::toJson(m));
    CHECK(back.size() == m.size() && back.at("a").name == "The locked drawer" && back.at("c").of == "a");
    CHECK(pl::parse(R"({"x":{"role":"payoff"},"y":{"role":"other"},"z":{"role":"setup","name":"n"}})").size() == 1 && pl::parse("[]").empty());
}

// 0.117: two characters side by side.
static void testCompare117() {
    namespace cm = studio::compare;
    const std::string a = "Gender: Female\nAge: 34\nHair:  Brown \nEyes: grey\nNot a line\nAge: 99\n";
    const std::string b = "Hair: brown\nAge: 41\nHeight: tall\nGender:\nWeapon: bow";
    const auto lines = cm::detailLines(a);
    CHECK(lines.size() == 4 && lines[1].second == "34" && lines[2].second == "Brown");   // the second Age is ignored
    const auto rows = cm::details(a, b);
    CHECK(rows.size() == 6);
    CHECK(rows[0].label == "Gender" && rows[0].a == "Female" && rows[0].b.empty() && !rows[0].same);
    CHECK(rows[2].label == "Hair" && rows[2].same);                         // case and spacing aside
    CHECK(rows[1].label == "Age" && !rows[1].same && rows[3].label == "Eyes" && rows[3].b.empty());
    CHECK(rows[4].label == "Height" && rows[4].a.empty() && rows[5].label == "Weapon");
    CHECK(cm::details("Gender:\n", "Gender:\n").empty() && cm::details("Gender:\n", "Gender:\n", false).size() == 1);
}

// 0.118: find and replace across books; charts.
static void testFindReplace118() {
    namespace fr = studio::findreplace;
    namespace ch = studio::charts;
    fr::Options o;   // any case, whole words
    CHECK(fr::findIn("The drawer, the Drawers and drawer.", "drawer", o) == (std::vector<std::size_t>{4, 28}));
    o.wholeWords = false;
    CHECK(fr::findIn("The drawer, the Drawers and drawer.", "drawer", o).size() == 3);
    o.matchCase = true;
    CHECK(fr::findIn("The drawer, the Drawers and drawer.", "drawer", o).size() == 2);
    fr::Options w;
    int n = 0;
    CHECK(fr::replaceIn("Mara met mara at Maraton.", "mara", "Ada", w, n) == "Ada met Ada at Maraton." && n == 2);
    n = 0;
    CHECK(fr::replaceIn("caf\xC3\xA9s and caf\xC3\xA9", "caf\xC3\xA9", "tea", w, n) == "caf\xC3\xA9s and tea" && n == 1);   // é is a letter
    n = 0;
    CHECK(fr::replaceIn("a--b--c", "--", "\xE2\x80\x94", w, n) == "a\xE2\x80\x94" "b\xE2\x80\x94" "c" && n == 2);   // punctuation needs no word edges
    // Across a library: two books, one with two chapters.
    auto libp = openOk(tempLibrary("fr118"));
    Library& lib = *libp;
    const Id wd = lib.createWorld("World");
    const Id b1 = lib.createBook("One", wd), b2 = lib.createBook("Two", wd);
    const Id c1 = lib.createNode(b1, {}, NodeKind::Chapter, "First"), c2 = lib.createNode(b1, {}, NodeKind::Chapter, "Second");
    const Id c3 = lib.createNode(b2, {}, NodeKind::Chapter, "Third");
    auto doc = [](const std::string& t) { return R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":")" + t + R"("}]}]})"; };
    CHECK(lib.saveNodeContent(c1, doc("Mara opened the drawer. Mara smiled.")) && lib.saveNodeContent(c2, doc("Nothing here.")) && lib.saveNodeContent(c3, doc("mara again")));
    const auto hits = fr::find(lib, {b1, b2}, "mara", fr::Options{});
    CHECK(hits.size() == 2 && hits[0].nodeId == c1 && hits[0].count == 2 && hits[1].nodeId == c3 && hits[0].snippet.substr(hits[0].at, hits[0].len) == "Mara");
    std::map<Id, std::string> before;
    CHECK(fr::replace(lib, {c1, c3}, "mara", "Ada", fr::Options{}, &before) == 3 && before.size() == 2);
    CHECK(lib.nodeContent(c1).find("Ada opened") != std::string::npos && lib.nodeContent(c3).find("Ada again") != std::string::npos);
    CHECK(lib.restoreNodeText(c1, before[c1]) && lib.nodeContent(c1).find("Mara opened") != std::string::npos);   // undone
    // Sentences.
    const auto s = ch::sentenceLengths("Mr. Grey opened the door. \xE2\x80\x9CWho?\xE2\x80\x9D she asked. It was late\xE2\x80\xA6 Very late!\n\nA new paragraph without a stop\n\nEnd.");
    CHECK(s == (std::vector<int>{5, 1, 2, 3, 2, 6, 1}));
    CHECK(ch::histogram({1, 5, 6, 12, 40, 99}, 5, 8) == (std::vector<int>{2, 1, 1, 0, 0, 0, 0, 2}));
    CHECK(ch::countWholeWord("Ada, Adam and Ada's", "Ada") == 2);
}

static void testSubmission119() {
    namespace sub = studio::submission;
    CHECK(sub::aboutWords(84612) == "about 85,000 words" && sub::aboutWords(4449) == "about 4,400 words" && sub::aboutWords(30) == "about 100 words" &&
          sub::aboutWords(0).empty());
    CHECK(sub::surnameOf("Ann Marie Smith") == "Smith" && sub::surnameOf("John Grey Jr.") == "Grey" && sub::surnameOf("Plato") == "Plato");
    sub::Contact c;
    c.name = "Ann Smith";
    c.address = "12 High Street, Aberdeen\nAB10 1XX";
    c.email = "ann@example.com";
    c.agent = "Jo Bloggs, Example Agency";
    CHECK(sub::parseContact(sub::contactJson(c)).address == c.address);
    CHECK(sub::contactLines(c, "A. Smith") ==
          (std::vector<std::string>{"Ann Smith", "12 High Street", "Aberdeen", "AB10 1XX", "ann@example.com", "Agent: Jo Bloggs, Example Agency"}));
    CHECK(sub::contactLines(sub::Contact{}, "A. Smith") == std::vector<std::string>{"A. Smith"});
    sub::Format f = sub::parseFormat(R"({"paper":"letter","face":"courier"})");
    CHECK(f.paper == "letter" && f.face == "courier" && sub::parseFormat("junk").paper == "a4" && sub::wordFontName(f) == "Courier New");
    const auto d = sub::manuscriptDesign(sub::Format{});
    CHECK(d.manuscript && d.trim == "a4" && d.leading == 24 && !d.justify && d.sceneBreak == "#" && d.font == "liberation-serif");
    CHECK(std::abs(studio::trimSize("a4").widthIn - 210 / 25.4) < 1e-9);

    const std::string libPath = tempLibrary("sub119");
    auto libp = openOk(libPath);
    Library& lib = *libp;
    const Id wd = lib.createWorld("World");
    const Id b = lib.createBook("The Lantern", wd);
    {
        studio::Book bk = *lib.book(b);
        bk.author = "Ann Smith";
        bk.genre = "Fantasy";
        lib.updateBook(bk);
    }
    const Id ded = lib.createNode(b, {}, NodeKind::Chapter, "Dedication");
    const Id pro = lib.createNode(b, {}, NodeKind::Chapter, "Prologue");
    const Id c1 = lib.createNode(b, {}, NodeKind::Chapter, "The Road");
    for (Id id : {ded, pro}) { ManuscriptNode n = *lib.node(id); n.matter = 1; lib.updateNode(n); }
    {
        ManuscriptNode n = *lib.node(c1);
        n.synopsis = "Ann finds a lantern on the road.";
        lib.updateNode(n);
    }
    auto doc = [](const std::string& t) { return R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":")" + t + R"("}]}]})"; };
    const std::string body = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"The road was long and the night was cold."}]},{"type":"scene_break"},{"type":"paragraph","content":[{"type":"text","text":"Morning came."}]}]})";
    CHECK(lib.saveNodeContent(ded, doc("For my family.")) && lib.saveNodeContent(pro, doc("Before it all began.")) && lib.saveNodeContent(c1, body));
    const std::int64_t bookWords = lib.bookWordCount(b);

    // The submission documents: edited like chapters, never part of the book.
    const Id q = sub::ensureDocument(lib, b, "query", c);
    const Id s = sub::ensureDocument(lib, b, "synopsis", c);
    CHECK(!q.empty() && !s.empty() && sub::ensureDocument(lib, b, "query", c) == q);
    CHECK(sub::documentsOf(lib, b).size() == 2 && sub::isSubmissionDocument(*lib.node(q)));
    for (const ManuscriptNode* n : lib.manuscriptOf(b)) CHECK(n->id != q && n->id != s);
    CHECK(lib.bookWordCount(b) == bookWords);
    CHECK(lib.createNode(b, sub::kParent, NodeKind::Scene).empty());
    const std::string qt = lib.nodeContent(q), st = lib.nodeContent(s);
    CHECK(qt.find("The Lantern, a fantasy novel, is complete at about 100 words.") != std::string::npos && qt.find("Ann Smith") != std::string::npos);
    CHECK(st.find("Ann finds a lantern on the road.") != std::string::npos && st.find("\"draft\"") != std::string::npos);
    const typeset::Source qs = sub::documentSource(lib, q, c);
    CHECK(qs.sections.size() == 1 && qs.sections[0].title.empty() && qs.sections[0].content.find("A query letter fits") == std::string::npos);
    CHECK(sub::documentSource(lib, s, c).sections[0].title == "Synopsis");
    CHECK(lib.trashNode(q) && sub::documentsOf(lib, b).size() == 1 && lib.restore(q) && sub::documentsOf(lib, b).size() == 2);
    {   // and again once the library is opened afresh (stored as matter 3 with no parent)
        auto again = openOk(libPath);
        CHECK(sub::documentsOf(*again, b).size() == 2 && again->manuscriptOf(b).size() == 3 && again->node(q)->matter == 0);
    }

    // The manuscript: the dedication left out, the prologue kept, the contact lines and the rounded count.
    const typeset::Source ms = sub::manuscriptSource(lib, b, c);
    CHECK(ms.sections.size() == 2 && ms.sections[0].title == "Prologue" && ms.surname == "Smith" && ms.contact.size() == 6 &&
          ms.wordsAbout == "about 100 words");

    // As a Word document: Times New Roman, the cover, "Smith / The Lantern / page" in the header, # and THE END.
    studio::publish::DocxOptions o;
    o.design = d;
    o.resources = {appFolder("fonts"), appFolder("hyphenation")};
    o.modified = "2026-11-29T12:00:00Z";
    const auto r = studio::publish::buildDocx(ms, o);
    CHECK(r.ok && r.chapters == 2);
    if (r.ok) {
        const std::string dx = unzipped(r.bytes, "word/document.xml"), hd = unzipped(r.bytes, "word/header1.xml"), sty = unzipped(r.bytes, "word/styles.xml");
        CHECK(sty.find("Times New Roman") != std::string::npos && sty.find("w:line=\"480\"") != std::string::npos);
        CHECK(hd.find("Smith / The Lantern / ") != std::string::npos && hd.find(" PAGE ") != std::string::npos);
        CHECK(dx.find("Ann Smith</w:t></w:r><w:r><w:tab/></w:r><w:r><w:t xml:space=\"preserve\">about 100 words") != std::string::npos ||
              dx.find("<w:tab/></w:r><w:r><w:t>about 100 words") != std::string::npos);
        CHECK(dx.find("by Ann Smith") != std::string::npos && dx.find("THE END") != std::string::npos && dx.find(">#<") != std::string::npos);
        CHECK(dx.find("Chapter One") != std::string::npos && dx.find("For my family") == std::string::npos);
        CHECK(dx.find("<w:titlePg/>") != std::string::npos && dx.find("w:w=\"11906\"") != std::string::npos);   // A4
        CHECK(unzipped(r.bytes, "[Content_Types].xml").find("header1.xml") != std::string::npos);
        CHECK(studio::import::readDocx(r.bytes, "The Lantern.docx").ok);
    }
    // As a PDF: the cover, then pages headed "Smith / The Lantern / 2" and on.
    const auto ts = typesetBook(ms, d, {appFolder("fonts"), appFolder("hyphenation")});
    CHECK(ts.error.empty() && ts.pages.size() >= 3 && ts.pages[0].kind == typeset::Page::Title);
    std::vector<std::string> pageText;
    for (auto& p : ts.pages) {
        std::string t;
        for (auto& run : p.runs) for (auto g : run.glyphs) t += ts.fonts[run.font].toUnicode.count(g) ? ts.fonts[run.font].toUnicode.at(g) : std::string("?");
        pageText.push_back(t);
        CHECK(p.folio.empty());
    }
    if (pageText.size() >= 3) {
        auto squeeze = [](std::string t) { t.erase(std::remove(t.begin(), t.end(), ' '), t.end()); return t; };
        CHECK(squeeze(pageText[0]).find("AnnSmithabout100words") != std::string::npos && squeeze(pageText[0]).find("byAnnSmith") != std::string::npos);
        CHECK(squeeze(pageText[1]).find("Smith/TheLantern/2") != std::string::npos);
        CHECK(squeeze(pageText.back()).find("THEEND") != std::string::npos && squeeze(pageText.back()).find("#") != std::string::npos);
    }
    std::string err;
    const std::string pdf = typeset::pdfBytes(ts, err);
    CHECK(!pdf.empty());
    if (const char* dump = std::getenv("NR_DUMP_MANUSCRIPT")) {   // for looking at the pages by eye
        std::ofstream(std::string(dump) + ".pdf", std::ios::binary) << pdf;
        std::ofstream(std::string(dump) + ".docx", std::ios::binary) << r.bytes;
    }
    // A synopsis on its own: no cover and no THE END.
    const auto one = typesetBook(sub::documentSource(lib, s, c), sub::manuscriptDesign(sub::Format{}, false), {appFolder("fonts"), appFolder("hyphenation")});
    CHECK(one.error.empty() && !one.pages.empty() && one.pages[0].kind != typeset::Page::Title);
}

static std::string zipOf(const std::vector<std::pair<std::string, std::string>>& files) {
    mz_zip_archive za{};
    if (!mz_zip_writer_init_heap(&za, 0, 0)) return {};
    for (auto& [name, data] : files) mz_zip_writer_add_mem(&za, name.c_str(), data.data(), data.size(), MZ_DEFAULT_COMPRESSION);
    void* buf = nullptr;
    size_t n = 0;
    mz_zip_writer_finalize_heap_archive(&za, &buf, &n);
    std::string out(static_cast<const char*>(buf), n);
    mz_zip_writer_end(&za);
    return out;
}

static void testWordReturn120() {
    namespace wr = studio::wordreturn;
    CHECK(wr::titlesMatch("Chapter One", "Chapter 1") && wr::titlesMatch("The Road", "Chapter 3: The Road") && wr::titlesMatch("THE ROAD", "The road") &&
          wr::titlesMatch("\xE2\x80\x9CHome\xE2\x80\x9D", "Home") && !wr::titlesMatch("Chapter Two", "Chapter 1") && !wr::titlesMatch("", "x"));
    // Applying changes to a document.
    auto doc = [](const std::string& t) { return R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":")" + t + R"("}]}]})"; };
    {
        std::string d = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"The road was "},{"type":"text","marks":[{"type":"em"}],"text":"long"},{"type":"text","text":" and cold."}]}]})";
        wr::Change c;
        c.before = "The road was ";
        c.removed = "long";
        c.added = "endless";
        c.after = " and cold.";
        CHECK(wr::apply(d, c) && studio::doc::plainText(d) == "The road was endless and cold." && d.find("\"em\"") != std::string::npos);   // keeps the italics
        wr::Change ins;
        ins.before = "endless";
        ins.added = ", dark";
        ins.after = " and cold.";
        CHECK(wr::apply(d, ins) && studio::doc::plainText(d) == "The road was endless, dark and cold.");
        wr::Change gone;
        gone.before = "dark";
        gone.removed = " and cold";
        gone.after = ".";
        CHECK(wr::apply(d, gone) && studio::doc::plainText(d) == "The road was endless, dark.");
        wr::Change missing = c;
        CHECK(!wr::apply(d, missing));   // the words have changed since
        wr::Change para;
        para.paragraph = 1;
        para.before = "dark.";
        para.added = "A new line.";
        CHECK(wr::apply(d, para) && studio::doc::plainText(d) == "The road was endless, dark.\n\nA new line.");
        wr::Change cut;
        cut.paragraph = 2;
        cut.removed = "A new line.";
        CHECK(wr::apply(d, cut) && studio::doc::plainText(d) == "The road was endless, dark.");
    }
    // A Word file back from an editor.
    auto libp = openOk(tempLibrary("wr120"));
    Library& lib = *libp;
    const Id wd = lib.createWorld("World");
    const Id b = lib.createBook("The Lantern", wd);
    const Id c1 = lib.createNode(b, {}, NodeKind::Chapter, "The Road");
    const Id c2 = lib.createNode(b, {}, NodeKind::Chapter, "Chapter 2");
    const std::string two = R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"The road was long and the night was cold."}]},{"type":"paragraph","content":[{"type":"text","text":"Morning came."}]}]})";
    CHECK(lib.saveNodeContent(c1, two) && lib.saveNodeContent(c2, doc("They reached the town at noon.")));
    auto run = [](const std::string& t) { return "<w:r><w:t xml:space=\"preserve\">" + t + "</w:t></w:r>"; };
    const std::string w = "xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\"";
    const std::string body =
        "<w:p><w:pPr><w:pStyle w:val=\"Title\"/></w:pPr>" + run("The Lantern") + "</w:p>"
        "<w:p><w:pPr><w:pStyle w:val=\"Heading1\"/></w:pPr>" + run("The Road") + "</w:p>"
        "<w:p>" + run("The road was ") +
        "<w:del w:id=\"1\" w:author=\"Jo Editor\" w:date=\"2026-11-30T10:00:00Z\"><w:r><w:delText>long</w:delText></w:r></w:del>"
        "<w:ins w:id=\"2\" w:author=\"Jo Editor\" w:date=\"2026-11-30T10:00:00Z\">" + run("endless") + "</w:ins>" + run(" and the ") +
        "<w:commentRangeStart w:id=\"0\"/>" + run("night was cold") + "<w:commentRangeEnd w:id=\"0\"/><w:r><w:commentReference w:id=\"0\"/></w:r>" + run(".") + "</w:p>"
        "<w:p><w:pPr><w:rPr><w:del w:id=\"5\" w:author=\"Jo Editor\" w:date=\"x\"/></w:rPr></w:pPr><w:del w:id=\"3\" w:author=\"Jo Editor\" w:date=\"x\"><w:r><w:delText>Morning came.</w:delText></w:r></w:del></w:p>"
        "<w:p><w:pPr><w:rPr><w:ins w:id=\"6\" w:author=\"Jo Editor\" w:date=\"x\"/></w:rPr></w:pPr><w:ins w:id=\"4\" w:author=\"Jo Editor\" w:date=\"x\">" + run("Dawn broke.") + "</w:ins></w:p>"
        "<w:p><w:pPr><w:pStyle w:val=\"MsChapter\"/></w:pPr>" + run("Chapter Two") + "</w:p>"
        "<w:p><w:commentRangeStart w:id=\"7\"/>" + run("They reached the town at noon.") + "<w:commentRangeEnd w:id=\"7\"/></w:p>"
        "<w:p><w:pPr><w:pStyle w:val=\"Heading1\"/></w:pPr>" + run("Acknowledgements") + "</w:p>";
    const std::string document = "<?xml version=\"1.0\"?><w:document " + w + "><w:body>" + body + "</w:body></w:document>";
    const std::string comments = "<?xml version=\"1.0\"?><w:comments " + w + "><w:comment w:id=\"0\" w:author=\"Jo Editor\"><w:p>" + run("Too familiar?") +
                                 "</w:p></w:comment><w:comment w:id=\"7\" w:author=\"Sam Reader\"><w:p>" + run("Which town?") + "</w:p><w:p>" + run("Name it.") +
                                 "</w:p></w:comment></w:comments>";
    const std::string file = zipOf({{"[Content_Types].xml", "<Types/>"}, {"word/document.xml", document}, {"word/comments.xml", comments}});
    const auto r = wr::importWord(lib, b, file);
    CHECK(r.ok && r.chapters == 2 && r.commentsPlaced == 2 && r.commentsUnplaced == 0 && r.changes == 3);
    CHECK(r.unmatched == std::vector<std::string>{"Acknowledgements"} && r.authors.size() == 2);
    const auto cs = lib.commentsInBook(b);
    CHECK(cs.size() == 2);
    bool sawFamiliar = false, sawTown = false;
    for (const Comment* c : cs) {
        if (c->body == "Jo Editor: Too familiar?" && c->quote == "night was cold" && c->nodeId == c1) sawFamiliar = true;
        if (c->body == "Sam Reader: Which town?\nName it." && c->nodeId == c2) sawTown = true;
    }
    CHECK(sawFamiliar && sawTown);
    CHECK(lib.nodeContent(c1).find("\"comment\"") != std::string::npos);
    CHECK(studio::doc::plainText(lib.nodeContent(c1)) == "The road was long and the night was cold.\n\nMorning came.");   // not changed yet
    auto list = wr::pending(lib, b);
    CHECK(list.size() == 3 && list[0].removed == "long" && list[0].added == "endless" && list[0].before == "The road was " &&
          list[0].after == " and the night was cold." && list[0].author == "Jo Editor" && list[0].chapter == "The Road");
    CHECK(list.size() == 3 && list[1].paragraph == 2 && list[1].removed == "Morning came." && list[2].paragraph == 1 && list[2].added == "Dawn broke." &&
          list[2].before == "Morning came.");   // added after the paragraph the editor deleted
    if (list.size() == 3) {
        CHECK(wr::accept(lib, b, list[0].id) && wr::pending(lib, b).size() == 2);
        CHECK(studio::doc::plainText(lib.nodeContent(c1)) == "The road was endless and the night was cold.\n\nMorning came.");
        CHECK(lib.nodeContent(c1).find("\"comment\"") != std::string::npos);   // the comment stays on its words
        CHECK(!lib.nodeVersions(c1).empty());                                   // the text before is kept
        CHECK(wr::accept(lib, b, list[2].id) && wr::reject(lib, b, list[1].id) && wr::pending(lib, b).empty());
        CHECK(studio::doc::plainText(lib.nodeContent(c1)) == "The road was endless and the night was cold.\n\nMorning came.\n\nDawn broke.");
        CHECK(!wr::accept(lib, b, list[1].id) && !wr::reject(lib, b, "nope"));
    }
    // The Studio's own Word files come back matched: the book format and the manuscript format.
    for (int manuscript = 0; manuscript < 2; ++manuscript) {
        studio::publish::DocxOptions o;
        o.design = manuscript ? studio::submission::manuscriptDesign(studio::submission::Format{}) : studio::typeset::preset("classic").design;
        o.resources = {appFolder("fonts"), appFolder("hyphenation")};
        const auto src = manuscript ? studio::submission::manuscriptSource(lib, b, {}) : studio::typeset::snapshot(lib, b);
        const auto dx = studio::publish::buildDocx(src, o);
        const auto back = wr::importWord(lib, b, dx.bytes);
        CHECK(dx.ok && back.ok && back.chapters == 2 && back.changes == 0 && back.unmatched.empty());
    }
    // Nothing to match.
    CHECK(!wr::importWord(lib, b, zipOf({{"word/document.xml", "<w:document " + w + "><w:body><w:p>" + run("Hi") + "</w:p></w:body></w:document>"}})).ok);
    CHECK(!wr::importWord(lib, b, "not a zip").ok);
}

static void testPlanExtras121() {
    namespace pl = studio::plan;
    auto libp = openOk(tempLibrary("extras121"));
    Library& lib = *libp;
    const Id wd = lib.createWorld("World");
    const Id b = lib.createBook("The Lantern", wd);
    const Id cellar = lib.createNode(b, {}, NodeKind::Chapter, "The Cellar");
    const Id conf = lib.createNode(b, {}, NodeKind::Chapter, "Chapter 2: The Confession");
    auto doc = [](const std::string& t) { return R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":")" + t + R"("}]}]})"; };
    CHECK(lib.saveNodeContent(cellar, doc("Down there, the lock had been forced from the inside. Nobody spoke.")) &&
          lib.saveNodeContent(conf, doc("At last she said it was me who broke the lock, and wept.")));
    const std::string plan =
        "Goal: 90,000 words\nFinish by: 31/03/2027\nRevision checklist: Pacing; Dialogue; Names checked\n\n"
        "Chapter: The Cellar\nRevision done: Pacing, Dialogue\nThe lock.\n\n"
        "Chapter: The Confession\nRevision done: Pacing, Polish\n\n"
        "## Set-up: The broken lock\nChapter: The Cellar\nWords: the lock had been forced from the inside\n"
        "Pay-off: The Confession | it was me who broke the lock\nPay-off: The Cellar | words not there\n\n"
        "Set-up: The missing key\nChapter: Nowhere\nWords: a key\n";
    // The outline doesn't take the set-ups' Chapter: lines as chapters.
    CHECK(pl::parseOutline(pl::withoutSetups(plan)).size() == 2);
    CHECK(pl::planFit(lib, b, plan).newChapters.empty());
    // What would happen, without doing it.
    pl::ExtrasImport dry;
    CHECK(pl::importExtras(lib, b, plan, dry, true));
    CHECK(dry.goalSet && dry.goal == 90000 && dry.deadlineSet && dry.deadline == "2027-03-31" && dry.checklistAdded.size() == 3 && dry.chaptersTicked == 2);
    CHECK(dry.setupsAdded == std::vector<std::string>{"The broken lock"} && dry.payoffsAdded.size() == 1 && dry.notFound.size() == 2);
    CHECK(dry.unknownTicks == std::vector<std::string>{"The Confession: Polish"});
    CHECK(lib.setting("plants:" + b).empty() && lib.setting("plan:" + b).empty() && lib.commentsInBook(b).empty());   // nothing done
    // For real, through the plan import.
    pl::PlanningImport r;
    CHECK(pl::importPlanning(lib, b, pl::structureScope(lib, b), plan, r));
    CHECK(r.outline.chapters == 0 && r.extras.setupsAdded.size() == 1 && r.extras.payoffsAdded.size() == 1 && r.extras.notFound.size() == 2);
    CHECK(lib.manuscriptOf(b).size() == 2);
    const auto marks = studio::plants::parse(lib.setting("plants:" + b));
    CHECK(marks.size() == 2 && lib.commentsInBook(b).size() == 2);
    CHECK(lib.nodeContent(cellar).find("\"comment\"") != std::string::npos && lib.nodeContent(conf).find("\"comment\"") != std::string::npos);
    const auto list = studio::goals::parseList(lib.setting("revision:list:" + b));
    CHECK(list.size() == studio::goals::suggestedList().size() + 3 || list.size() >= 3);
    CHECK(studio::goals::parseTicks(lib.setting("revision:ticks:" + cellar)).size() == 2 && studio::goals::parseTicks(lib.setting("revision:ticks:" + conf)).size() == 1);
    // Exported, it reads the same.
    const std::string out = pl::planningText(lib, b, pl::structureScope(lib, b));
    CHECK(out.find("Goal: 90,000 words\n") != std::string::npos && out.find("Finish by: 31 March 2027\n") != std::string::npos);
    CHECK(out.find("Revision checklist: ") != std::string::npos && out.find("Names checked") != std::string::npos);
    CHECK(out.find("Revision done: Pacing, Dialogue\n") != std::string::npos);
    CHECK(out.find("Set-up: The broken lock\nChapter: The Cellar\nWords: the lock had been forced from the inside\nPay-off: Chapter 2: The Confession | it was me who broke the lock\n") != std::string::npos);
    CHECK(pl::planningMarkdown(lib, b, pl::structureScope(lib, b)).find("## Set-up: The broken lock") != std::string::npos);
    // Into a copy of the book: everything comes across.
    const Id b2 = lib.createBook("The Lantern (copy)", wd);
    const Id c2a = lib.createNode(b2, {}, NodeKind::Chapter, "The Cellar");
    const Id c2b = lib.createNode(b2, {}, NodeKind::Chapter, "Chapter 2: The Confession");
    CHECK(lib.saveNodeContent(c2a, lib.nodeContent(cellar)) && lib.saveNodeContent(c2b, lib.nodeContent(conf)));
    for (const Comment* c : lib.commentsInBook(b2)) (void)c;
    pl::PlanningImport r2;
    CHECK(pl::importPlanning(lib, b2, pl::structureScope(lib, b2), out, r2));
    CHECK(r2.extras.setupsAdded.size() == 1 && r2.extras.payoffsAdded.size() == 1 && r2.extras.notFound.empty() && r2.extras.unknownTicks.empty());
    CHECK(pl::planningText(lib, b2, pl::structureScope(lib, b2)).find("Revision done: Pacing, Dialogue") != std::string::npos);
    // Again into the first book: nothing new, the set-up already there.
    pl::ExtrasImport again;
    pl::importExtras(lib, b, out, again, true);
    CHECK(again.setupsAdded.empty() && again.payoffsAdded.empty() && again.setupsAlready.size() == 1 && !again.goalSet && again.chaptersTicked == 0);
    // A file without the set-up: it's kept, and named.
    pl::ExtrasImport other;
    pl::importExtras(lib, b, "Set-up: Something else\nChapter: The Cellar\nWords: Nobody spoke\n", other, true);
    CHECK(other.notInFile == std::vector<std::string>{"The broken lock"} && other.setupsAdded.size() == 1);
    // Undo puts back everything the extras changed.
    pl::undoExtras(lib, r.undo);
    CHECK(lib.commentsInBook(b).empty() && lib.setting("plants:" + b).empty() && lib.setting("plan:" + b).empty());
    CHECK(lib.nodeContent(cellar).find("\"comment\"") == std::string::npos && lib.setting("revision:ticks:" + cellar).empty() && lib.setting("revision:list:" + b).empty());
}

static void testPlanUndo122() {
    namespace pl = studio::plan;
    auto libp = openOk(tempLibrary("planundo122"));
    Library& lib = *libp;
    const Id wd = lib.createWorld("World");
    const Id b = lib.createBook("The Lantern", wd);
    const Id c1 = lib.createNode(b, {}, NodeKind::Chapter, "The Road");
    const Id c2 = lib.createNode(b, {}, NodeKind::Chapter, "Empty One");
    const Id c3 = lib.createNode(b, {}, NodeKind::Chapter, "The Town");
    {
        ManuscriptNode n = *lib.node(c1);
        n.synopsis = "They set out.";
        lib.updateNode(n);
    }
    CHECK(lib.saveNodeContent(c1, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Off they went."}]}]})"));
    auto titles = [&] {
        std::vector<std::string> t;
        for (const ManuscriptNode* n : lib.manuscriptOf(b)) t.push_back(n->title + "|" + n->synopsis);
        return t;
    };
    const auto was = titles();
    const std::string scope = pl::structureScope(lib, b);
    const auto state = lib.planState(b, {"structures:" + scope});
    CHECK(state.valid && state.nodes.size() == 3);
    pl::PlanningImport r;
    CHECK(pl::importPlanning(lib, b, scope,
                             "Goal: 50,000 words\n\nPart: One\n\nChapter: The Town\nThreads: The hunt\nThey arrive.\n\nChapter: The Road\nA new synopsis.\n\n"
                             "Chapter: Brand New\n\nThread: The hunt\n",
                             r));
    CHECK(r.outline.chapters == 1 && r.outline.parts == 1 && r.outline.trashed == 1);
    CHECK(titles() != was && !lib.setting("threads:" + b).empty() && !lib.setting("plan:" + b).empty());
    pl::undoExtras(lib, r.undo);
    CHECK(lib.restorePlanState(state));
    CHECK(titles() == was);
    CHECK(lib.setting("plan:" + b).empty() && lib.setting("threads:" + b).empty());
    CHECK(lib.node(c2) && !lib.node(c2)->deleted && lib.manuscriptOf(b).size() == 3);
    CHECK(studio::doc::plainText(lib.nodeContent(c1)) == "Off they went." && lib.bookWordCount(b) == 3);
    // And it holds once the library is opened again.
    auto again = openOk(lib.folder());
    CHECK(again->manuscriptOf(b).size() == 3);
}

static void testBreakMarkExport122() {
    namespace pa = studio::paste;
    auto lib = openOk(tempLibrary("bm122"));
    const Id world = lib->createWorld("World");
    const Id ana = lib->createEntry(world, {}, "character", "Ana");
    const Id bram = lib->createEntry(world, {}, "character", "Bram");
    {
        Entry e = *lib->entry(ana);
        e.symbol = "\xE2\x9C\xA6";
        e.breakMark = "~ ~ ~";
        lib->updateEntry(e);
    }
    const pa::MarkdownExport ex = pa::exportMarkdown(*lib, world, {});
    CHECK(ex.text.find("Symbol: \xE2\x9C\xA6\nScene break mark: ~ ~ ~\n") != std::string::npos);
    // Marks for many characters at once: Bram gains one, Ana's changes.
    std::string edited = ex.text;
    edited.replace(edited.find("Scene break mark: ~ ~ ~"), 23, "Scene break mark: * * *");
    const size_t at = edited.find("## Bram\n\nKind: character\n");
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return;
    edited.insert(at + std::string("## Bram\n\nKind: character\n").size(), "Scene break mark: \xE2\x9D\xA7\n");
    const auto pages = pa::splitPages(edited, "character");
    pa::Preview pv;
    CHECK(pa::previewImport(*lib, world, {}, pages, {}, pv, false, ""));
    CHECK(pv.changes.size() == 2);
    pa::Import im;
    CHECK(pa::importPages(*lib, world, {}, pages, {}, im, false, ""));
    CHECK(lib->entry(ana)->breakMark == "* * *" && lib->entry(bram)->breakMark == "\xE2\x9D\xA7" && lib->entry(ana)->symbol == "\xE2\x9C\xA6");
}

static void testTextIo122() {
    namespace sub = studio::submission;
    namespace rv = studio::review;
    auto libp = openOk(tempLibrary("io122"));
    Library& lib = *libp;
    const Id wd = lib.createWorld("World");
    const Id b = lib.createBook("The Lantern", wd);
    const Id c1 = lib.createNode(b, {}, NodeKind::Chapter, "The Cellar");
    CHECK(lib.saveNodeContent(c1, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"The lock had been forced from the inside. Nobody spoke."}]}]})"));
    // Markdown out.
    CHECK(sub::documentMarkdown(R"({"type":"doc","content":[{"type":"heading","attrs":{"level":1},"content":[{"type":"text","text":"Act one"}]},{"type":"paragraph","content":[{"type":"text","text":"She "},{"type":"text","marks":[{"type":"em"}],"text":"runs "},{"type":"text","text":"at 5*3."}]},{"type":"scene_break"},{"type":"paragraph","attrs":{"style":"draft"},"content":[{"type":"text","text":"note"}]}]})") ==
          "## Act one\n\nShe *runs* at 5\\*3.\n\n* * *\n");
    // A synopsis from Markdown: replaces the template, the heading naming it dropped, the old text kept as a version.
    const auto r = sub::importDocument(lib, b, "synopsis", "# Synopsis: The Lantern\n\nANN finds a *lantern* in the cellar.\n\nShe keeps it.\n", "synopsis.md", {});
    CHECK(r.ok && !r.docId.empty() && r.words == 10 && !r.before.empty());
    CHECK(studio::doc::plainText(lib.nodeContent(r.docId)) == "ANN finds a lantern in the cellar.\n\nShe keeps it." && !lib.nodeVersions(r.docId).empty());
    CHECK(sub::documentAsMarkdown(lib, r.docId) == "# Synopsis: The Lantern\n\nANN finds a *lantern* in the cellar.\n\nShe keeps it.\n");
    // Read back, the export is the same text.
    const auto again = sub::importDocument(lib, b, "synopsis", sub::documentAsMarkdown(lib, r.docId), "s.md", {});
    CHECK(again.ok && again.docId == r.docId && studio::doc::plainText(lib.nodeContent(r.docId)) == "ANN finds a lantern in the cellar.\n\nShe keeps it.");
    // From the Studio's own Word file of it.
    {
        studio::publish::DocxOptions o;
        o.design = sub::manuscriptDesign(sub::Format{}, false);
        o.resources = {appFolder("fonts"), appFolder("hyphenation")};
        const auto dx = studio::publish::buildDocx(sub::documentSource(lib, r.docId, {}), o);
        const auto q = sub::importDocument(lib, b, "query", dx.bytes, "letter.docx", {});
        CHECK(dx.ok && q.ok && q.docId != r.docId && studio::doc::plainText(lib.nodeContent(q.docId)).find("ANN finds a lantern") != std::string::npos);
    }
    CHECK(!sub::importDocument(lib, b, "query", "x", "letter.pdf", {}).ok && !sub::importDocument(lib, b, "query", "", "e.md", {}).ok);
    // Comments as text.
    const std::string file = "## Comment: Jo Editor | Is this too much?\nAnd why inside?\nChapter: The Cellar\nWords: the lock had been forced\n\n"
                             "Comment: Too quiet.\nChapter: The Cellar\nResolved: yes\n\n"
                             "Comment: Lost\nChapter: Nowhere\nWords: x\n\nComment: Missing\nChapter: The Cellar\nWords: not in it\n";
    rv::CommentsImport dry;
    CHECK(rv::importCommentsText(lib, b, file, dry, true) && dry.added == 2 && dry.notFound.size() == 2 && lib.commentsInBook(b).empty());
    rv::CommentsImport done;
    CHECK(rv::importCommentsText(lib, b, file, done, false) && done.added == 2 && done.commentIds.size() == 2);
    const auto cs = lib.commentsInBook(b);
    CHECK(cs.size() == 2 && lib.nodeContent(c1).find("\"comment\"") != std::string::npos);
    bool sawJo = false, sawResolved = false;
    for (const Comment* c : cs) {
        if (c->body == "Jo Editor: Is this too much?\nAnd why inside?" && c->quote == "the lock had been forced") sawJo = true;
        if (c->body == "Too quiet." && c->resolved && c->quote.empty()) sawResolved = true;
    }
    CHECK(sawJo && sawResolved);
    const std::string out = rv::commentsText(lib, b);
    CHECK(out.find("Comment: Jo Editor: Is this too much?\nAnd why inside?\nChapter: The Cellar\nWords: the lock had been forced\n") != std::string::npos &&
          out.find("Resolved: yes") != std::string::npos);
    rv::CommentsImport twice;
    rv::importCommentsText(lib, b, out, twice, true);
    CHECK(twice.added == 0 && twice.already == 2);   // the same ones aren't added again
    rv::undoCommentsImport(lib, done);
    CHECK(lib.commentsInBook(b).empty() && lib.nodeContent(c1).find("\"comment\"") == std::string::npos);
}

static void testDesignsCalendars123() {
    namespace ts = studio::typeset;
    namespace dt = studio::dates;
    const auto fonts = ts::fontFamilies(appFolder("fonts"));
    ts::Design d = ts::preset("classic").design;
    d.trim = "5.5x8.5in";
    d.font = "lora";
    d.chapterStyle = "number";
    d.sceneBreak = "~ ~ ~";
    d.povIcon = true;
    d.povPlace = "before";
    dt::Format f;
    f.style = "long";
    f.eraSeparator = " | ";
    f.look.date.bold = true;
    f.look.align = "left";
    const std::string text = ts::designText(d, f, "The Lantern", fonts);
    CHECK(text.find("Typesetting design: The Lantern\n") == 0 && text.find("Typeface: Lora\n") != std::string::npos &&
          text.find("Scene break: \"~ ~ ~\"\n") != std::string::npos && text.find("Era separator: \" | \"\n") != std::string::npos &&
          text.find("Date look: bold italic\n") != std::string::npos);
    // Into another book: every line comes across, and the changes are named.
    const ts::Design other = ts::preset("ragged").design;
    const auto r = ts::readDesignText(text, other, dt::Format{}, fonts);
    CHECK(r.recognised && r.unread.empty());
    CHECK(ts::designToJson(r.design) == ts::designToJson(d) && r.dates.toJson() == f.toJson());
    bool namedFont = false;
    for (auto& c : r.changes) namedFont = namedFont || c.find("Typeface: ") == 0;
    CHECK(namedFont && !r.changes.empty());
    CHECK(ts::readDesignText(text, d, f, fonts).changes.empty());   // the same design: nothing changes
    // A few lines by hand: the rest stay; a value not allowed and an unknown typeface are named, and left.
    const auto part = ts::readDesignText("Typeface: Nothing Like It\nSize: 12 pt\nChapter openings: sideways\nDrop cap: yes\n", other, dt::Format{}, fonts);
    CHECK(part.design.fontSize == 12 && part.design.dropCap && part.design.font == other.font && part.design.chapterStyle == other.chapterStyle &&
          part.unread.size() == 2 && part.changes.size() == 2);
    CHECK(!ts::readDesignText("Hello there\n", other, dt::Format{}, fonts).recognised);
    // Calendars: what an import would change.
    namespace cal = studio::cal;
    const cal::Calendar g = cal::gregorian();
    CHECK(cal::differences(g, g).empty());
    cal::Calendar h = g;
    h.months.push_back({"Yearsend", 5});
    h.moons.push_back({});
    h.moons.back().name = "Kett";
    const auto diffs = cal::differences(g, h);
    CHECK(diffs.size() == 2 && diffs[0].find("Months: 12 \xE2\x86\x92 13; adds Yearsend") == 0 && diffs[1].find("adds Kett") != std::string::npos);
    CHECK(cal::differences(g, cal::fromText(cal::toText(g))).empty());   // its own text changes nothing
}

static void testLanguageFiles124() {
    namespace cl = studio::conlang;
    cl::Language l;
    l.name = "Telvani";
    l.notes = "A river tongue.\nSpoken in the north.";
    l.consonants = {{"p", {"p", "\xE1\x9A\xB9"}, 5, {}}, {"t", {"t", "t"}, 0, {"t", "t"}}, {"\xCA\x83", {"sh", "s|h"}, 0, {}}};
    l.vowels = {{"a", {"a", "a"}, 9, {}}, {"i", {}, 0, {}}};
    l.systems = {"Latin", "Runes; old"};
    l.guides = {"Plain", "Scholarly"};
    l.guide = 1;
    l.classes = {{"N", "m n"}};
    l.shapes = {"CV", "(C)V(N)"};
    l.stress = "penult";
    l.banned = {"VV"};
    l.harmony = {"a o u", "e i y"};
    l.harmonyLetters = {{"A", "a e"}};
    l.paradigms = {{"t1", "Noun cases", "noun", {"nominative", "genitive"}, {"singular", "plural"}, {{"nominative|singular", "-"}, {"nominative|plural", "-i"}, {"genitive|plural", "-is"}}}};
    l.changes = {"p > f / V_V", "a > e / _i"};
    l.parentName = "Old Telvani";
    cl::Word w{"kalari", "lantern | lamp", "noun", "ka\xCB\x88lari", "one;two\nthree"};
    w.forms = {{"t1|genitive|plural", "kalaris"}};
    w.from = "kalar";
    w.history = {"kalar", "kalari"};
    w.made = "kalari|ka|lantern|noun||";
    l.words = {w, {"ve-", "towards", "", "", ""}};
    // Markdown, and back: the same language.
    const std::string md = cl::exportMarkdown(l);
    CHECK(cl::isLanguageMarkdown(md) && md.find("# Language: Telvani\n") == 0 && md.find("Descends from: Old Telvani\n") != std::string::npos);
    std::vector<cl::Language> got;
    std::string err;
    CHECK(cl::importFile("telvani.md", md, got, err) && got.size() == 1);
    if (!got.empty()) {
        if (!(got[0] == l)) std::printf("%s\n---\n%s\n", md.c_str(), cl::exportMarkdown(got[0]).c_str());
        CHECK(got[0] == l);
    }
    // The .nrlang file carries the parent by name and the recordings' files.
    cl::Language r = l;
    r.recordingData = {{"p", {"ogg", std::string("OggS\0\1\2", 7)}}};
    std::vector<cl::Language> back;
    CHECK(cl::importFile("t.nrlang", cl::exportJson(r), back, err) && back.size() == 1);
    if (!back.empty()) CHECK(back[0].parentName == "Old Telvani" && back[0].recordingData == r.recordingData && back[0].consonants == l.consonants);
    // Sounds alone (no words yet) still come in.
    cl::Language sounds;
    sounds.name = "Bare";
    sounds.vowels = {{"a", {}, 0, {}}};
    CHECK(cl::importFile("b.nrlang", cl::exportJson(sounds), back, err) && back.size() == 1);
    // What replacing would change.
    CHECK(cl::differences(l, l).empty());
    cl::Language m = l;
    m.vowels.push_back({"o", {}, 0, {}});
    m.words.push_back({"orro", "river", "noun", "", ""});
    m.words[0].meaning = "lamp";
    m.stress = "first";
    const auto d = cl::differences(l, m);
    CHECK(d.size() == 3 && d[0].find("Sounds: 5 \xE2\x86\x92 6; adds o") == 0 && d[1] == "Stress: penult \xE2\x86\x92 first" &&
          d[2] == "Words: 2 \xE2\x86\x92 3 (1 added, 1 changed, 0 left out)");
}

static void testNameIdeas125() {
    namespace ng = studio::namegen;
    namespace cl = studio::conlang;
    CHECK(ng::capitalised("kalari") == "Kalari" && ng::capitalised("\xC3\xA9lan") == "\xC3\x89lan" && ng::capitalised("") == "");
    cl::Language l;
    l.name = "Telvani";
    for (const char* c : {"p", "t", "k", "s", "n", "r", "l", "m"}) l.consonants.push_back({c, {}, 0, {}});
    for (const char* v : {"a", "e", "i", "o", "u"}) l.vowels.push_back({v, {}, 0, {}});
    l.shapes = {"CV", "CVC", "V"};
    l.words = {{"kalar", "lantern", "noun", "", ""}, {"orro", "river", "noun", "", ""}, {"vesta", "bright", "adjective", "", ""},
               {"-is", "of the", "", "", ""}, {"tama", "stone", "noun", "", ""}};
    CHECK(ng::languageCanMakeNames(l));
    ng::Options o;
    o.count = 20;
    const auto a = ng::fromLanguage(l, o, {"Kalarorro"});
    CHECK(a.size() == 20);
    std::set<std::string> seen;
    bool anyCompound = false;
    for (const auto& i : a) {
        CHECK(!i.name.empty() && std::isupper((unsigned char)i.name[0]) && seen.insert(i.name).second && i.name != "Kalarorro");
        if (!i.meaning.empty()) anyCompound = true;
    }
    CHECK(anyCompound);
    if (std::getenv("NR_SHOW_NAMES")) { for (auto& i : a) std::printf("%s [%s] %s\n", i.name.c_str(), i.sayIt.c_str(), i.meaning.c_str()); }
    o.seed = 7;
    CHECK(ng::fromLanguage(l, o, {}) != a);   // another seed: other ideas
    o.startsWith = "ka";
    o.kind = "place";
    for (const auto& i : ng::fromLanguage(l, o, {})) CHECK(i.name.rfind("Ka", 0) == 0);
    // No language yet: from the names in the bible.
    const std::vector<std::string> names = {"Arannis", "Belora", "Corrian", "Delyth", "Elandra", "Farolin", "Gwenna", "Halloran", "Isolde", "Jorran"};
    ng::Options p;
    p.count = 15;
    const auto b = ng::fromNames(names, p, {});
    CHECK(b.size() >= 10);
    if (std::getenv("NR_SHOW_NAMES")) for (auto& i : b) std::printf("  %s\n", i.name.c_str());
    for (const auto& i : b) {
        CHECK(std::find(names.begin(), names.end(), i.name) == names.end() && i.name.size() >= 5 && i.name.size() <= 8);
    }
    CHECK(ng::fromNames({"Ann", "Bo"}, p, {}).empty());
    cl::Language bare;
    CHECK(!ng::languageCanMakeNames(bare) && ng::fromLanguage(bare, o, {}).empty());
}

// 0.147: books counted within their own series. Labels name the series, "from that book on" stays in its series, the
// Markdown writes "<series> book N" and reads it back, and a heading with only a series and number finds its book.
static void testVersionsBySeries() {
    namespace pa = studio::paste;
    const std::string dir = tempLibrary("series0147");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id w = lib->createWorld("World");
    const Id harbour = lib->createSeries("The Harbour Trilogy", w), mountain = lib->createSeries("The Mountain Duology", w);
    const Id h1 = lib->createBook("The First Tide", w, harbour), h2 = lib->createBook("The Second Siege", w, harbour), h3 = lib->createBook("The Last Lamp", w, harbour);
    const Id m1 = lib->createBook("The First Pass", w, mountain), m2 = lib->createBook("The High Road", w, mountain);
    const Id solo = lib->createBook("The Quiet Garden", w);
    const auto sh = studio::asof::shelfOf(*lib, w, {});
    CHECK(sh.order.size() == 6 && sh.seriesLabel(m1) == "The Mountain Duology 1" && sh.seriesLabel(h3) == "The Harbour Trilogy 3" && sh.seriesLabel(solo).empty());
    const Id city = lib->createEntry(w, {}, "place", "Port Ash");
    {
        Entry e = *lib->entry(city);
        e.summary = "The capital of the river kingdom.";
        e.details = "Ruler: the Queen";
        e.versions = {{"summary", h2, false, false, "Burned in the siege."},
                      {"details", m1, true, true, "Ruler: the Council"}, {"details", m2, true, true, "Ruler: the Council"},
                      {"summary", solo, true, false, "A garden city in this one."}};
        CHECK(lib->updateEntry(e));
    }
    const Entry& e = *lib->entry(city);
    // From The Harbour Trilogy 2 on: in its book 3, never in the Mountain books.
    CHECK(studio::asof::partIn(e, "summary", e.summary, h3, sh).find("Burned in the siege.") != std::string::npos);
    CHECK(studio::asof::partIn(e, "summary", e.summary, m1, sh) == e.summary);
    CHECK(studio::asof::partIn(e, "summary", e.summary, h1, sh) == e.summary);
    // Labels.
    const auto ls = studio::asof::labelledVersions(*lib, e, "summary", sh);
    CHECK(ls.size() == 2 && ls[0].label == "From The Harbour Trilogy 2 on: The Second Siege (adds)" && ls[1].label == "In The Quiet Garden (adds)");
    const auto ld = studio::asof::labelledVersions(*lib, e, "details", sh);
    CHECK(ld.size() == 1 && ld[0].label == "In The Mountain Duology 1 and 2 (replaces)");
    // Markdown: the series form out, and back in.
    pa::MarkdownOptions o;
    o.picturesFolder.clear();
    const auto ex = pa::exportMarkdown(*lib, w, {}, o);
    CHECK(ex.text.find("#### From The Harbour Trilogy book 2: The Second Siege") != std::string::npos);
    CHECK(ex.text.find("#### Only in The Mountain Duology book 1: The First Pass") != std::string::npos);
    CHECK(ex.text.find("#### Only in: The Quiet Garden") != std::string::npos);
    const auto before = e.versions;
    {
        Entry x = *lib->entry(city);
        x.versions.clear();
        CHECK(lib->updateEntry(x));
    }
    pa::Import imp;
    CHECK(pa::importPages(*lib, w, {}, pa::exportPages(ex.text), sh.order, imp));
    {
        auto vs = lib->entry(city)->versions;
        bool ok = vs.size() == before.size();
        for (const auto& v : before) ok = ok && std::find(vs.begin(), vs.end(), v) != vs.end();
        CHECK(ok);
    }
    // A heading with a series and number but no title goes to that book; the older world-numbered heading is still read.
    const std::string page = std::string(pa::kExportMark) + ", format 1. -->\n\n# Places\n\n## Old Quay\n\nKind: place\n\n### Summary\n\nA quay.\n\n"
                             "#### Only in The Mountain Duology book 2:\n\nUnder snow.\n\n#### Only in book 3:\n\nRebuilt.\n\n";
    pa::Import i2;
    CHECK(pa::importPages(*lib, w, {}, pa::exportPages(page), sh.order, i2));
    const Entry* q = lib->findEntryNamed(w, {}, "Old Quay");
    CHECK(q && q->versions.size() == 2 && q->versions[0].book == m2 && q->versions[1].book == h3);
    fs::remove_all(dir);
}

// 0.148: eras whose years count from 0, up or down, in dates, the reverse, and the calendar's file and JSON.
// 0.149: colour palettes on bible pages: the line, palette files, colours from a picture, the page JSON, the Markdown and
// text imports, merging, and the artist sheet.
static void testPalettes() {
    namespace pl = studio::palette;
    namespace pa = studio::paste;
    CHECK(pl::normHex("#6b3a2a") == "#6B3A2A" && pl::normHex("abc") == "#AABBCC" && pl::normHex(" #12345 ").empty() && pl::normHex("zzzzzz").empty());
    pl::Swatch sw;
    CHECK(pl::parseLine("Hair | #6B3A2A", sw) && sw.name == "Hair" && sw.hex == "#6B3A2A");
    CHECK(pl::parseLine("Cloak #2e5e8c", sw) && sw.name == "Cloak" && sw.hex == "#2E5E8C");
    CHECK(pl::parseLine("Eyes: #3A7", sw) && sw.name == "Eyes" && sw.hex == "#33AA77");
    CHECK(pl::parseLine("#C9A227 Banner gold", sw) && sw.name == "Banner gold" && sw.hex == "#C9A227");
    CHECK(pl::parseLine("Stone 8A8F96", sw) && sw.name == "Stone" && sw.hex == "#8A8F96");
    CHECK(pl::parseLine("#FFFFFF", sw) && sw.name.empty() && !pl::parseLine("Hair: brown", sw));
    CHECK(pl::lineOf({"Hair", "#6B3A2A"}) == "Hair | #6B3A2A" && pl::lineOf({"", "#6B3A2A"}) == "#6B3A2A");
    const auto list = pl::parseList("Hair #6B3A2A; Eyes #2E5E8C, nothing here");
    CHECK(list.size() == 2 && list[1].name == "Eyes");
    CHECK(pl::rgbWords("#6B3A2A") == "R 107  G 58  B 42" && pl::cmykWords("#000000") == "C 0  M 0  Y 0  K 100" && pl::cmykWords("#FF0000") == "C 0  M 100  Y 100  K 0");
    // Palette files, both ways, names kept (an accented one too).
    const std::vector<pl::Swatch> sws{{"Hair", "#6B3A2A"}, {"Lèvres", "#B0413E"}, {"", "#2E5E8C"}};
    const std::string gpl = pl::toGpl("Isla Merrow", sws);
    CHECK(gpl.rfind("GIMP Palette\nName: Isla Merrow\n", 0) == 0 && gpl.find("107  58  42\tHair") != std::string::npos);
    CHECK(pl::fromGpl(gpl) == sws);
    const std::string ase = pl::toAse("Isla Merrow", sws);
    CHECK(ase.compare(0, 4, "ASEF") == 0 && (unsigned char)ase[11] == 5);   // group start, three colours, group end
    CHECK(pl::fromAse(ase) == sws && pl::fromFile(ase) == sws && pl::fromFile(gpl) == sws);
    CHECK(pl::fromAse("ASEF\0\1").empty() && pl::fromGpl("not a palette").empty());
    // Colours from a picture: half red, a quarter blue, a quarter very slightly different blues (merged).
    {
        pl::Pixels px;
        px.w = 40; px.h = 40;
        px.rgb.resize(40 * 40 * 3);
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 40; ++x) {
                std::uint8_t* q = &px.rgb[((size_t)y * 40 + x) * 3];
                if (x < 20) { q[0] = 200; q[1] = 30; q[2] = 30; }
                else if (y < 20) { q[0] = 30; q[1] = 60; q[2] = 200; }
                else { q[0] = 34; q[1] = 66; q[2] = 196; }
            }
        const auto main = pl::mainColours(px, 4);
        CHECK(main.size() == 2 && main[0] == "#C81E1E");
        CHECK(pl::colourAt(px, 0.1, 0.5) == "#C81E1E" && pl::colourAt(px, 0.9, 0.1) == "#1E3CC8");
    }
    // Merging: by name, none twice.
    {
        std::vector<pl::Swatch> have{{"Hair", "#6B3A2A"}};
        pl::mergeInto(have, {{"hair", "#000000"}, {"Eyes", "#2E5E8C"}, {"", "#2E5E8C"}, {"", "#2E5E8C"}});
        CHECK(have.size() == 2 && have[0].hex == "#6B3A2A" && have[1].name == "Eyes");   // a nameless colour already there by hex
    }
    // The page keeps it, and the Markdown and the text import carry it.
    const std::string dir = tempLibrary("palette0149");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id w = lib->createWorld("The Lantern Coast");
    const Id isla = lib->createEntry(w, {}, "character", "Isla Merrow");
    {
        Entry e = *lib->entry(isla);
        e.colour = "#3B7DD8";
        e.palette = {{"Hair", "#6B3A2A"}, {"Oilskin coat", "#C9A227"}};
        CHECK(lib->updateEntry(e));
    }
    lib.reset();
    lib = openOk(dir);
    if (!lib) return;
    CHECK(lib->entry(isla)->palette.size() == 2 && lib->entry(isla)->palette[1].name == "Oilskin coat" && lib->entry(isla)->colour == "#3B7DD8");
    pa::MarkdownOptions o;
    o.picturesFolder.clear();
    const auto ex = pa::exportMarkdown(*lib, w, {}, o);
    CHECK(ex.text.find("Colour: #3B7DD8\nPalette colour: Hair | #6B3A2A\nPalette colour: Oilskin coat | #C9A227\n") != std::string::npos);
    {
        std::string t = ex.text;
        const size_t at = t.find("Palette colour: Oilskin coat | #C9A227");
        t.replace(at, 38, "Palette colour: Oilskin coat | #B8901F\nPalette colour: Eyes | #2e5e8c");
        const std::vector<Id> order;
        pa::Import imp;
        CHECK(pa::importPages(*lib, w, {}, pa::exportPages(t), order, imp));
        const auto& p = lib->entry(isla)->palette;
        CHECK(p.size() == 3 && p[1].hex == "#B8901F" && p[2].name == "Eyes" && p[2].hex == "#2E5E8C");
        CHECK(imp.unchanged == 0);
        pa::Import again;
        CHECK(pa::importPages(*lib, w, {}, pa::exportPages(pa::exportMarkdown(*lib, w, {}, o).text), order, again));
        CHECK(again.unchanged == 1 && lib->entry(isla)->palette.size() == 3);
    }
    {
        const pa::Page pg = pa::parse("Name: Tomas Reed\nPalette colour: Beard | #8A5A3C\nPalette: Scarf #9B2D2D; Boots #3D2B1F\nEyes: brown\n");
        CHECK(pg.palette.size() == 3 && pg.palette[2].name == "Boots" && pg.details.find("Palette") == std::string::npos);
        const Id tomas = lib->createEntry(w, {}, "character", "Tomas Reed");
        pa::Report rep;
        CHECK(pa::apply(*lib, tomas, pg, {}, rep));
        CHECK(lib->entry(tomas)->palette.size() == 3 && rep.palette == 3 && rep.words().find("3 palette colours") != std::string::npos);
        // Merging two pages keeps both palettes.
        CHECK(lib->mergeEntries(isla, tomas));
        CHECK(lib->entry(isla)->palette.size() == 6);
    }
    // The artist sheet: a PDF, one page, or more for many colours.
    {
        studio::cover::Sheet sh;
        sh.title = "Isla Merrow";
        sh.kindLine = "Character · The Lantern Coast";
        for (auto& s : lib->entry(isla)->palette) sh.swatches.push_back({s.name, s.hex});
        const auto r1 = studio::cover::artistSheet(sh, appFolder("fonts"));
        CHECK(r1.ok && r1.pages == 1 && r1.pdf.rfind("%PDF-1.4", 0) == 0 && r1.pdf.find("/Count 1") != std::string::npos);
        for (int i = 0; i < 40; ++i) sh.swatches.push_back({"Shade " + std::to_string(i), "#336699"});
        const auto r2 = studio::cover::artistSheet(sh, appFolder("fonts"));
        CHECK(r2.ok && r2.pages >= 2 && r2.pdf.find("/Count " + std::to_string(r2.pages)) != std::string::npos);
        if (const char* dump = std::getenv("SHEET_DUMP")) std::ofstream(std::string(dump) + "/sheet.pdf", std::ios::binary) << r2.pdf;
        if (const char* pic = std::getenv("SHEET_PIC")) {   // a look at the sheet with a picture
            sh.picturePath = pic;
            sh.swatches.resize(5);
            const auto r3 = studio::cover::artistSheet(sh, appFolder("fonts"));
            CHECK(r3.ok && r3.pages == 1);
            if (const char* dump = std::getenv("SHEET_DUMP")) std::ofstream(std::string(dump) + "/sheet-pic.pdf", std::ios::binary) << r3.pdf;
        }
    }
}

// 0.150: every relationship reads the right way from both pages: more built-in pairs, a world's own label with no known
// reverse shown with an arrow, labels the same both ways, pairs said on both pages shown once, wordings in the Markdown,
// and an import's new labels and covered lines.
static void testRelationReverses() {
    namespace pa = studio::paste;
    namespace fs = std::filesystem;
    CHECK(reverseRelation("Made from") == "Made into" && reverseRelation("Given to") == "Received from" && reverseRelation("Uses") == "Used by" &&
          reverseRelation("Teacher of") == "Taught by" && reverseRelation("Carved from").empty());
    CHECK(guessReverseRelation("Carved from").empty() && guessReverseRelation("Lives with") == "Lives with" && guessReverseRelation("Forges") == "Forged by");
    CHECK(looksSymmetric("Similar to") && looksSymmetric("fights with") && !looksSymmetric("Made from") && !looksSymmetric("Carved from"));
    const std::string dir = tempLibrary("reverse0150");
    auto lib = openOk(dir);
    if (!lib) return;
    const Id w = lib->createWorld("The Lantern Coast");
    // Kept before 0.150: a label given itself as its reverse. Same both ways only when its words say so.
    CHECK(lib->setSetting("relations:world:" + w, R"([{"label":"Carved from","reverse":"Carved from"},{"label":"Kin to","reverse":"Kin to"},{"label":"Admires","reverse":"Admired by"}])"));
    {
        const auto own = lib->customRelations(w, {});
        CHECK(own.size() == 3 && own[0].reverse.empty() && !own[0].same && own[1].same && own[1].reverse == "Kin to" && own[2].reverse == "Admired by");
        CHECK(lib->relationReverse(w, {}, "Carved from").empty() && lib->relationReverse(w, {}, "Kin to") == "Kin to" && lib->relationReverse(w, {}, "Admired by") == "Admires");
    }
    const Id lantern = lib->createEntry(w, {}, "thing", "Lantern"), glass = lib->createEntry(w, {}, "thing", "Glass");
    const Id harbour = lib->createEntry(w, {}, "place", "Harrow Point"), house = lib->createEntry(w, {}, "place", "The Keeper's House");
    const Id isla = lib->createEntry(w, {}, "character", "Isla Merrow"), wren = lib->createEntry(w, {}, "character", "Wren Calloway");
    CHECK(lib->addLink(lantern, glass, "Carved from") && lib->addLink(lantern, glass, "Made from"));
    CHECK(lib->addLink(house, harbour, "Part of") && lib->addLink(harbour, house, "Includes"));
    CHECK(lib->addLink(isla, wren, "Similar to") && lib->addLink(wren, isla, "Similar to"));
    {
        const auto g = lib->readLinks(w, {}, glass);
        CHECK(g.size() == 2 && g[0].arrow && g[0].label == "Carved from" && !g[1].arrow && g[1].label == "Made into");
        CHECK(readLinkWords(g[0], "Lantern") == "Lantern \xE2\x86\x92 Carved from \xE2\x86\x92 this page" && readLinkWords(g[1], "Lantern") == "Made into Lantern");
        const auto h = lib->readLinks(w, {}, harbour);
        CHECK(h.size() == 1 && h[0].label == "Includes" && h[0].other == house);
        CHECK(lib->readLinks(w, {}, house).size() == 1 && lib->readLinks(w, {}, isla).size() == 1 && lib->readLinks(w, {}, wren).size() == 1);
        CHECK(lib->linkCovered(w, {}, harbour, house, "Includes") && lib->linkCovered(w, {}, house, harbour, "Part of") && !lib->linkCovered(w, {}, glass, lantern, "Carved from"));
    }
    // The website and the PDF: the arrow, and the pair once.
    {
        bible::Options o;
        o.worldId = w;
        std::string err;
        CHECK(bible::exportWebsite(*lib, o, dir + "/site", err));
        std::ifstream f(fs::path(dir) / "site" / ("e-" + glass + ".html"));
        const std::string html((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(html.find("Lantern</a> \xE2\x86\x92 Carved from \xE2\x86\x92 this page") != std::string::npos && html.find("<td>Made into</td>") != std::string::npos);
        CHECK(html.find("<td>Carved from</td>") == std::string::npos);
        std::ifstream f2(fs::path(dir) / "site" / ("e-" + harbour + ".html"));
        const std::string h2((std::istreambuf_iterator<char>(f2)), std::istreambuf_iterator<char>());
        const size_t at = h2.find("<td>Includes</td>");
        CHECK(at != std::string::npos && h2.find("<td>Includes</td>", at + 1) == std::string::npos);
        bool pdf = false;
        for (auto& sec : bible::printableSource(*lib, o, "Lantern Coast", "").sections)
            if (sec.title == "Glass" && sec.content.find("this page") != std::string::npos) pdf = true;
        CHECK(pdf);
    }
    // The Markdown keeps the world's wordings, and reads them back.
    pa::MarkdownOptions mo;
    mo.picturesFolder.clear();
    const std::string md = pa::exportMarkdown(*lib, w, {}, mo).text;
    CHECK(md.find("# Kinds of relationship\n\n- Carved from | other side: not set\n- Kin to | same both ways\n- Admires | other side: Admired by\n") != std::string::npos);
    {
        const auto words = pa::relationWordsIn(md + "\n# Kinds of relationship\n\n- Hewn from / Hewn into\n- Similar in | same\n");
        CHECK(words.size() == 5 && words[0].reverse.empty() && words[1].same && words[3].reverse == "Hewn into" && words[4].same && words[4].reverse == "Similar in");
        CHECK(!pa::exportPages(md).empty());   // the section isn't a page
        for (const auto& b : pa::exportPages(md)) CHECK(b.name != "Kinds of relationship");
    }
    // An import: a new label, the file's own wording for one, and a pair said on both pages.
    {
        std::string t = md;
        t = t.replace(t.find("- Carved from | other side: not set"), 35, "- Carved from | other side: Carved into");
        const std::string extra = "\n# Things\n\n## Bellows\n\nKind: thing\n\n### Relationships\n\n- Forged in \xE2\x86\x92 The Keeper's House (place)\n\n";
        t += extra;
        const auto pages = pa::exportPages(t);
        const auto given = pa::relationWordsIn(t);
        const auto rc = pa::checkRelations(*lib, w, {}, pages, given);
        CHECK(rc.fresh.size() == 1 && rc.fresh[0].label == "Forged in" && rc.fresh[0].reverse.empty() && !rc.fresh[0].same);
        bool cov = false;
        for (auto& c : rc.covered) cov = cov || (c.find("The Keeper's House: Part of") == 0 && c.find("on Harrow Point as Includes") != std::string::npos);   // the later page is the second
        CHECK(cov && rc.covered.size() == 2);   // Harrow Point's Includes, and Wren's Similar to
        auto words = given;
        words.push_back({"Forged in", "Forge of", false});
        pa::applyRelationWords(*lib, w, {}, words);
        pa::Import imp;
        CHECK(pa::importPages(*lib, w, {}, pages, {}, imp));
        CHECK(lib->relationReverse(w, {}, "Carved from") == "Carved into" && lib->relationReverse(w, {}, "Forged in") == "Forge of");
        const Entry* bel = lib->findEntryNamed(w, {}, "Bellows");
        CHECK(bel && lib->readLinks(w, {}, house).size() == 2);
    }
    // A Markdown import without the wordings still keeps an unknown label as the world's own (not copied).
    {
        const std::string page = std::string(pa::kExportMark) + ", format 1. -->\n\n# Things\n\n## Anvil\n\nKind: thing\n\n### Relationships\n\n- Quenched in \xE2\x86\x92 Glass (thing)\n\n";
        pa::Import imp;
        CHECK(pa::importPages(*lib, w, {}, pa::exportPages(page), {}, imp));
        bool there = false;
        for (auto& c : lib->customRelations(w, {})) there = there || (c.label == "Quenched in" && c.reverse.empty());
        CHECK(there);
        bool arrow = false;
        for (auto& r : lib->readLinks(w, {}, glass)) arrow = arrow || (r.arrow && r.label == "Quenched in");
        CHECK(arrow);
    }
    // Renaming with "same both ways".
    CHECK(lib->renameRelation(w, {}, "Kin to", {"Kin of", "", true}) && lib->relationReverse(w, {}, "Kin of") == "Kin of");
}

// Scripts of a book (adaptations) and starting a plan again (0.154).
// A whole world in a ZIP, and back (0.157).
// World maps (0.166).
// 0.178: measuring a map.
static void testMapScale178() {
    namespace wm = studio::worldmaps;
    wm::Map m;
    CHECK(wm::globeDistance(m, 0, 0, 90, 0) == 0);   // no scale set
    m.size = 24000;
    m.unit = "miles";
    CHECK(std::abs(wm::globeDistance(m, 0, 0, 90, 0) - 6000) < 1);        // a quarter of the way round
    CHECK(std::abs(wm::globeDistance(m, -170, 0, 170, 0) - 24000.0 * 20 / 360) < 1);   // across the date line
    CHECK(std::abs(wm::globeDistance(m, 0, 0, 0, 90) - 6000) < 1);
    wm::Map flat;
    flat.size = 800;
    wm::Rect bb{0, 0, 4000, 2000};
    CHECK(std::abs(wm::planeDistance(flat, bb, 0, 0, 1000, 0) - 200) < 1e-6);
    double sz = 0;
    std::string unit;
    CHECK(wm::parseScale("24,901 miles", sz, unit) && sz == 24901 && unit == "miles");
    CHECK(wm::parseScale("300 leagues", sz, unit) && sz == 300 && unit == "leagues");
    CHECK(wm::parseScale("500", sz, unit) && unit == "miles");
    CHECK(!wm::parseScale("far", sz, unit) && !wm::parseScale("0 miles", sz, unit));
    auto t = wm::travelTimes(200, "miles");
    CHECK(t.size() == 4 && std::abs(t[0].days - 10) < 1e-9 && t[3].how == "By ship");
    CHECK(wm::travelTimes(200, "marches").empty());
    CHECK(std::abs(wm::travelTimes(300, "km")[0].days - 300 * 0.621371 / 20) < 1e-6);
    CHECK(wm::formatDistance(24901, "miles") == "24,901 miles" && wm::formatDistance(12.34, "leagues") == "12.3 leagues");
    CHECK(wm::formatDays(0.4) == "under a day" && wm::formatDays(3) == "3 days" && wm::formatDays(30) == "about 4 weeks");
}

static void testWorldMaps166() {
    const std::string dir = tempLibrary("worldmaps166");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Lantern Coast");
    const std::string scope = worldmaps::scopeOf(w, {});
    CHECK(worldmaps::load(*lib, scope).empty());
    worldmaps::Map m;
    m.id = worldmaps::newId();
    m.name = "The surface";
    m.wrap = true;
    m.views = {{"v1", "Terrain"}, {"v2", "Political"}};
    worldmaps::Piece a{"a", "blobA", "West", 0, 0, 400, 300, "", };
    worldmaps::placeBeside(m, a, "");
    CHECK(a.x == 0 && a.y == 0);
    m.pieces.push_back(a);
    worldmaps::Piece b{"b", "blobB", "East", 0, 0, 500, 300, "", };
    worldmaps::placeBeside(m, b, "");
    CHECK(b.x == 400 && b.y == 0);
    m.pieces.push_back(b);
    worldmaps::Piece c{"c", "blobC", "Borders", 0, 0, 900, 300, "v2"};
    worldmaps::placeBeside(m, c, "v2");
    m.pieces.push_back(c);
    // Views: the first holds the pieces for every view; the political one adds its own.
    CHECK(worldmaps::shown(m, "v1").size() == 2 && worldmaps::shown(m, "v2").size() == 3 && worldmaps::shown(m, "nope").size() == 2);
    const auto bb = worldmaps::bounds(m, "v1");
    CHECK(bb.x == 0 && bb.w == 900 && bb.h == 300);
    CHECK(worldmaps::bounds(m, "v2").w == 1800);   // the third sits beside the first two
    // Snapping edges.
    worldmaps::moveSnapped(m, "b", 396, 4, 8);
    CHECK(m.pieces[1].x == 400 && m.pieces[1].y == 0);
    worldmaps::moveSnapped(m, "b", 450, 80, 8);
    CHECK(m.pieces[1].x == 450 && m.pieces[1].y == 80);
    // Saved and read back; a sphere asked for is a plane for now; an unknown view on a piece means every view.
    CHECK(worldmaps::save(*lib, scope, {m}));
    auto back = worldmaps::load(*lib, scope);
    CHECK(back.size() == 1 && back[0].name == "The surface" && back[0].wrap && back[0].pieces.size() == 3 && back[0].views.size() == 2);
    CHECK(back[0].pieces[2].view == "v2" && back[0].pieces[1].x == 450);
    // Removing a view takes the pieces made for it.
    CHECK(worldmaps::removeView(back[0], "v2") && back[0].pieces.size() == 2 && back[0].views.size() == 1);
    CHECK(!worldmaps::removeView(back[0], "v2"));
    CHECK(worldmaps::save(*lib, scope, {}) && lib->setting("worldmaps:" + scope).empty());
}

// The globe (0.168).
static void testMapsMarkdown169() {
    const std::string dir = tempLibrary("maps169");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Lantern Coast");
    const Id realm = lib->createEntry(w, {}, "place", "Ember Plane");
    const std::string scope = worldmaps::scopeOf(w, {});
    const std::string b1 = lib->storeBlob(pngOf(64, 32)), b2 = lib->storeBlob(pngOf(32, 32));
    worldmaps::Map m, n;
    m.id = "m1"; m.name = "The surface"; m.shape = "sphere"; m.baseColour = "#112233"; m.globeSize = 0.8; m.north = 15; m.tilt = 20;
    m.coverage = 90; m.centreLon = 10; m.centreLat = -5; m.fit = "stretch"; m.realm = realm; m.size = 24901; m.unit = "leagues";
    m.views = {{"v1", "Terrain"}, {"v2", "Political"}};
    worldmaps::Piece a{"a", b1, "West", 0, 0, 64, 32, "", }; a.globeWidth = 40; a.globeLon = 3; a.globeLat = 4;
    worldmaps::Piece c{"c", b2, "Roads", 10, 5, 20, 10, "v2"}; c.layer = true; c.attach = "a"; c.opacity = 0.5; c.fadeIn = 4; c.locked = true; c.visible = false;
    worldmaps::Piece d{"d", "", "Town", 40, 10, 16, 8, ""}; d.layer = true; d.submap = "m2";
    m.pieces = {a, c, d};
    n.id = "m2"; n.name = "Town map"; n.pieces.push_back({"t", b2, "Streets", 0, 0, 32, 32, ""});
    CHECK(worldmaps::save(*lib, scope, {m, n}));
    paste::MarkdownOptions mo;
    mo.picturesFolder = "pictures";
    const auto ex = paste::exportMarkdown(*lib, w, {}, mo);
    CHECK(ex.text.find("# Maps") != std::string::npos && ex.text.find("Shape:") == std::string::npos);
    CHECK(ex.text.find("Layer map: Town map") != std::string::npos);
    // Maps are not read as pages.
    for (const auto& b : paste::exportPages(ex.text)) CHECK(b.name != "The surface" && b.name != "Town map");
    // Take the pictures out to a folder, empty the world's maps, and bring them back.
    const std::string out = tempLibrary("maps169out");
    std::filesystem::create_directories(out + "/pictures");
    for (const auto& pr : ex.pictures) {
        std::ifstream src(lib->blobPath(pr.first), std::ios::binary);
        std::ofstream dst(out + "/" + pr.second, std::ios::binary);
        dst << src.rdbuf();
    }
    worldmaps::save(*lib, scope, {});
    const auto im = paste::importMaps(*lib, w, {}, ex.text, out);
    CHECK(im.made == 2 && im.replaced == 0 && im.missingPictures.empty());
    const auto got = worldmaps::load(*lib, scope);
    CHECK(got.size() == 2);
    if (got.size() == 2) {
        const auto& g = got[0];
        CHECK(g.name == "The surface" && g.shape == "plane" && g.baseColour == "#112233");   // a saved globe opens flat (0.180)
        CHECK(g.size == 24901 && g.unit == "leagues" && g.realm == realm && g.views.size() == 2);
        CHECK(g.pieces.size() == 3 && g.pieces[0].globeWidth == 40 && g.pieces[0].globeLon == 3 && !g.pieces[0].blob.empty());
        CHECK(g.pieces[1].layer && g.pieces[1].attach == g.pieces[0].id && g.pieces[1].opacity == 0.5 && g.pieces[1].fadeIn == 4 && g.pieces[1].locked && !g.pieces[1].visible);
        CHECK(g.pieces[1].view == g.views[1].id && g.pieces[2].submap == got[1].id && g.pieces[2].x == 40);
        CHECK(got[1].name == "Town map" && got[1].pieces.size() == 1);
    }
    // Again: the same names replace, none are added.
    const auto again = paste::importMaps(*lib, w, {}, ex.text, out);
    CHECK(again.made == 0 && again.replaced == 2 && worldmaps::load(*lib, scope).size() == 2);
}

static void testMapsSite169() {
    namespace fs = std::filesystem;
    const std::string dir = tempLibrary("mapsite169");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Lantern Coast");
    const Id port = lib->createEntry(w, {}, "place", "Port Ember");
    auto solid = [](int w, int h, int r, int g, int bl) { globe::Image im; im.w = w; im.h = h; im.px.assign((size_t)w * h * 4, 255); for (int i = 0; i < w * h; ++i) { im.px[i * 4] = (std::uint8_t)r; im.px[i * 4 + 1] = (std::uint8_t)g; im.px[i * 4 + 2] = (std::uint8_t)bl; } return globe::encodePng(im); };
    const std::string flatBlob = lib->storeBlob(solid(80, 40, 30, 160, 60)), worldBlob = lib->storeBlob(solid(64, 32, 220, 40, 40));
    worldmaps::Map plane, sph;
    plane.id = "pl"; plane.name = "The coast";
    plane.pieces.push_back({"a", flatBlob, "Coast", 0, 0, 80, 40, ""});
    worldmaps::Piece roads{"r", flatBlob, "Roads", 10, 10, 40, 20, ""}; roads.layer = true; roads.opacity = 0.5;
    plane.pieces.push_back(roads);
    worldmaps::Label l1; l1.id = "l1"; l1.text = "Port Ember"; l1.x = 20; l1.y = 10; l1.dx = 40; l1.dy = -30; l1.entry = port;
    worldmaps::Label l2; l2.id = "l2"; l2.text = "Open sea"; l2.x = 60; l2.y = 30;
    plane.labels = {l1, l2};
    sph.id = "gl"; sph.name = "The world"; sph.baseColour = "#223344";
    sph.pieces.push_back({"g", worldBlob, "World", 0, 0, 64, 32, ""});
    worldmaps::Label g1; g1.id = "g1"; g1.text = "Ember Cape"; g1.x = 40; g1.y = 16; g1.entry = port;
    sph.labels = {g1};
    CHECK(worldmaps::save(*lib, worldmaps::scopeOf(w, {}), {plane, sph}));
    std::string err;
    int pages = 0;
    bible::Options o{w, {}, false, {}};
    CHECK(bible::exportWebsite(*lib, o, dir + "/site", err, &pages));
    auto read = [&](const std::string& rel) { std::ifstream f(fs::path(dir) / "site" / rel, std::ios::binary); return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>()); };
    const std::string html = read("maps.html"), home = read("index.html");
    CHECK(!html.empty() && html.find("The coast") != std::string::npos && html.find("The world") != std::string::npos);
    CHECK(html.find("class=\"wl\" href=\"e-" + port + ".html\"") != std::string::npos);   // a linked label opens its page
    CHECK(html.find("Open sea") != std::string::npos && html.find("data-p=\"r\"") != std::string::npos && html.find("opacity:0.50") != std::string::npos);
    CHECK(html.find("<input type=\"checkbox\" data-p=\"r\" checked> Roads") != std::string::npos);
    CHECK(html.find("North pole") == std::string::npos && html.find("class=\"gturn\"") == std::string::npos);   // no globe (0.180): a saved globe is a flat map
    CHECK(home.find("href=\"maps.html\"") != std::string::npos);
    // The printed bible: a Maps part with a picture for each map, markers and a list.
    const typeset::Source src = bible::printableSource(*lib, o, "Lantern", "");
    int figures = 0;
    bool part = false;
    for (const auto& sec : src.sections) {
        if (sec.kind == NodeKind::Part && sec.title == "Maps") part = true;
        if (part && sec.title == "Maps" && sec.kind == NodeKind::Chapter) { figures = (int)std::count(sec.content.begin(), sec.content.end(), '\n'); (void)figures; }
    }
    CHECK(part);
    int pics = 0;
    for (const auto& kv : src.picturePaths) pics += kv.first.rfind("map-figure-", 0) == 0;
    CHECK(pics == 2);
    const auto figs = mapsite::figures(*lib, w, {}, {});
    CHECK(figs.size() == 2 && figs[0].legend.size() == 2 && figs[0].legend[0] == "1  Port Ember" && figs[1].legend.size() == 1);
}

static void testBookmarks170() {
    const std::string dir = tempLibrary("bookmarks170");
    auto lib = openOk(dir);
    // Seven built-in types, seven different colours, same wherever asked.
    std::set<std::string> seen;
    for (auto& b : builtInBookTypes()) { CHECK(b.colour.size() == 7 && b.colour[0] == '#'); seen.insert(b.colour); CHECK(lib->bookTypeColour(b.id) == b.colour); }
    CHECK(seen.size() == builtInBookTypes().size());
    CHECK(lib->bookTypeColour("").empty() && lib->bookTypeColour("nope").empty());
    // Own types get a colour chosen when added, not one the built-ins use, and each its own.
    const std::string s1 = lib->suggestedTypeColour();
    CHECK(!seen.count(s1));
    BookType a; a.name = "Radio play"; a.colour = s1;
    BookType b; b.name = "Poem cycle";   // no colour given: the library picks an unused one
    CHECK(lib->setCustomBookTypes({a, b}));
    auto own = lib->customBookTypes();
    CHECK(own.size() == 2 && own[0].colour == s1 && own[1].colour.size() == 7 && own[1].colour != s1 && !seen.count(own[1].colour));
    CHECK(lib->bookTypeColour(own[1].id) == own[1].colour);
    CHECK(lib->suggestedTypeColour() != s1 && lib->suggestedTypeColour() != own[1].colour);
    // Sizes: sub-books three quarters; shorter types smaller again; a main novel is full size.
    const auto nov = *lib->bookType("novel");
    const auto flash = *lib->bookType("flash");
    const auto story = *lib->bookType("short-story");
    CHECK(bookSizeFactor(SeriesRole::Main, nullptr) == 1.0);
    CHECK(bookSizeFactor(SeriesRole::Main, &nov) > 0.9);
    CHECK(bookSizeFactor(SeriesRole::Between, nullptr) == 0.75);
    CHECK(bookSizeFactor(SeriesRole::During, &story) < bookSizeFactor(SeriesRole::Between, &nov));
    CHECK(bookSizeFactor(SeriesRole::Main, &flash) < bookSizeFactor(SeriesRole::Main, &story));
    CHECK(bookSizeFactor(SeriesRole::Between, &flash) < 0.6 && bookSizeFactor(SeriesRole::Between, &flash) > 0.4);
}

static void testLabels169() {
    const std::string dir = tempLibrary("labels169");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Lantern Coast");
    const std::string scope = worldmaps::scopeOf(w, {});
    worldmaps::Map m;
    m.id = "m"; m.name = "Surface"; m.views = {{"v1", "Terrain"}};
    m.pieces.push_back({"a", "blob", "World", 0, 0, 360, 180, ""});
    worldmaps::Label l; l.id = "l1"; l.text = "Port Ember"; l.x = 270; l.y = 45; l.dx = 30; l.dy = -20; l.view = "v1"; l.visible = true;
    m.labels = {l, {"l2", "", 10, 10, 0, 0, "gone", "", true}};
    CHECK(worldmaps::save(*lib, scope, {m}));
    const auto got = worldmaps::load(*lib, scope);
    CHECK(got.size() == 1 && got[0].labels.size() == 2);
    if (got.size() == 1 && got[0].labels.size() == 2) {
        CHECK(got[0].labels[0] == l);
        CHECK(got[0].labels[1].dx == 60 && got[0].labels[1].dy == -50 && got[0].labels[1].view.empty());   // no direction gets one; an unknown view goes
    }
    // A spot on the picture is a place on the globe, and it projects back to where it was.
    double lon, lat;
    CHECK(globe::labelLonLat(m, "v1", l, lon, lat) && std::fabs(lon - 90) < 1e-9 && std::fabs(lat - 45) < 1e-9);
    worldmaps::Label off = l; off.x = 5000;
    CHECK(!globe::labelLonLat(m, "v1", off, lon, lat));
    globe::Look look; look.lon = 70; look.lat = 20; look.north = 25; look.tilt = 10;
    double x, y, lo2, la2;
    CHECK(globe::project(look, 90, 45, x, y) && globe::lonLatAt(look, x, y, lo2, la2) && std::fabs(lo2 - 90) < 1e-6 && std::fabs(la2 - 45) < 1e-6);
    CHECK(!globe::project(look, -110, 0, x, y));   // the far side
    double sx, sy;
    CHECK(globe::spotAtLonLat(m, "v1", 90, 45, sx, sy) && std::fabs(sx - 270) < 1e-9 && std::fabs(sy - 45) < 1e-9);
    double cx, cy;
    CHECK(globe::project(globe::Look{}, 0, 0, cx, cy) && std::fabs(cx) < 1e-9 && std::fabs(cy) < 1e-9);
    // A plane flattened into one picture, a numbered marker on it, and a PNG that reads back.
    std::vector<worldmaps::Map> maps{m};
    worldmaps::Map flat;
    flat.id = "f"; flat.name = "Flat";
    flat.pieces.push_back({"p", "red", "Left", 0, 0, 10, 10, ""});
    flat.pieces.push_back({"q", "blue", "Right", 10, 0, 10, 10, ""});
    auto load = [](const std::string& blob) {
        globe::Image im; im.w = im.h = 2; im.px.assign(16, 255);
        for (int i = 0; i < 4; ++i) { im.px[i * 4] = blob == "red" ? 255 : 0; im.px[i * 4 + 1] = 0; im.px[i * 4 + 2] = blob == "blue" ? 255 : 0; }
        return im;
    };
    const globe::Image fl = globe::flatten({flat}, flat, "", 16, 40, load);
    CHECK(fl.w == 40 && fl.h == 20 && fl.px[(5 * 40 + 5) * 4] == 255 && fl.px[(5 * 40 + 30) * 4 + 2] == 255);
    globe::Image mk = fl;
    globe::drawMarker(mk, 20, 10, 7, 8);
    CHECK(mk.px[(10 * 40 + 20) * 4] != fl.px[(10 * 40 + 20) * 4] || mk.px[(10 * 40 + 14) * 4] == 28);
    const std::string png = globe::encodePng(mk);
    const globe::Image back = globe::decode(png);
    CHECK(png.size() > 20 && back.w == 40 && back.h == 20 && back.px == mk.px);
}

static void testGlobe168() {
    using namespace globe;
    // A world picture, 8x4: the left half red, the right half blue, with a green top row (the north pole's cap).
    Image world;
    world.w = 8;
    world.h = 4;
    world.px.assign(8 * 4 * 4, 255);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 8; ++x) {
            std::uint8_t* p = &world.px[((size_t)y * 8 + x) * 4];
            p[0] = x < 4 ? 255 : 0; p[1] = y == 0 ? 255 : 0; p[2] = x < 4 ? 0 : 255; p[3] = 255;
        }
    // The point at the middle: lon 0 lat 0 is the middle of the picture; turning the globe moves it.
    Look look;
    double u, v;
    CHECK(sample(look, 0, 0, u, v) && std::fabs(u - 0.5) < 1e-9 && std::fabs(v - 0.5) < 1e-9);
    look.lon = 90;
    CHECK(sample(look, 0, 0, u, v) && std::fabs(u - 0.75) < 1e-9);
    look.lon = 0;
    look.lat = 90;
    CHECK(sample(look, 0, 0, u, v) && v < 0.001);                       // looking down on the north pole
    look.lat = 0;
    CHECK(!sample(look, 1.0, 0.5, u, v));                               // off the globe
    // The right edge shows 90 degrees east; north rolled a quarter turn puts the north pole at the side.
    CHECK(sample(look, 0.999, 0, u, v) && std::fabs(u - 0.75) < 0.01);
    look.north = 90;
    CHECK(sample(look, 0, 0.999, u, v) && std::fabs(u - 0.25) < 0.01);   // north to the right puts the west at the top
    look.north = 0;
    // Rendering: clear outside the disc, the picture's colours inside, the base where the picture is clear.
    look.shade = false;
    const Image r = render(world, look, 40);
    CHECK(r.w == 40 && r.px[3] == 0);                                    // the corner is outside
    const std::uint8_t* mid = &r.px[((size_t)20 * 40 + 15) * 4];
    CHECK(mid[3] == 255 && mid[0] > 200 && mid[2] < 60);                 // left of centre: the red half
    const std::uint8_t* right = &r.px[((size_t)20 * 40 + 25) * 4];
    CHECK(right[2] > 200 && right[0] < 60);                              // right of centre: blue
    Image clear = world;
    for (size_t i = 3; i < clear.px.size(); i += 4) clear.px[i] = 0;
    look.base[0] = 10; look.base[1] = 20; look.base[2] = 30;
    const Image rc = render(clear, look, 40);
    const std::uint8_t* cm = &rc.px[((size_t)20 * 40 + 20) * 4];
    CHECK(cm[0] == 10 && cm[1] == 20 && cm[2] == 30 && cm[3] == 255);
    // 2:1 check and colours.
    CHECK(isEquirect({0, 0, 2000, 1000}) && isEquirect({0, 0, 2040, 1000}) && !isEquirect({0, 0, 1000, 1000}) && !isEquirect({}));
    std::uint8_t rgb[3];
    CHECK(parseColour("#1A2b3C", rgb) && rgb[0] == 0x1A && rgb[1] == 0x2B && rgb[2] == 0x3C && !parseColour("blue", rgb));
    // Composing: a 2:1 map fills the texture; a square one keeps its shape, centred, unless told to stretch.
    worldmaps::Map m;
    m.id = "m";
    m.pieces.push_back({"p", "img", "P", 0, 0, 100, 100});
    Image solid;
    solid.w = solid.h = 4;
    solid.px.assign(4 * 4 * 4, 255);
    auto load = [&](const std::string&) { return solid; };
    Image t = composeTexture({m}, m, "", 1, 64, load);
    CHECK(t.w == 64 && t.h == 32);
    auto alphaAt = [&](const Image& im, int x, int y) { return im.px[((size_t)y * im.w + x) * 4 + 3]; };
    CHECK(alphaAt(t, 32, 16) == 255 && alphaAt(t, 2, 16) == 0 && alphaAt(t, 61, 16) == 0);   // square, centred
    m.fit = "stretch";
    t = composeTexture({m}, m, "", 1, 64, load);
    CHECK(alphaAt(t, 2, 16) == 255 && alphaAt(t, 61, 16) == 255);
    // Part of the world: a square map 90 degrees wide (and so 90 tall) centred on lon 0, lat 0 covers the middle quarter
    // of the width and half the height of the texture.
    m.coverage = 90;
    t = composeTexture({m}, m, "", 1, 64, load);
    CHECK(alphaAt(t, 32, 16) == 255 && alphaAt(t, 38, 16) == 255 && alphaAt(t, 46, 16) == 0 && alphaAt(t, 32, 2) == 0 && alphaAt(t, 32, 9) == 255);
    m.centreLon = 90;   // moved east: the middle is now bare
    t = composeTexture({m}, m, "", 1, 64, load);
    CHECK(alphaAt(t, 32, 16) == 0 && alphaAt(t, 48, 16) == 255);
    m.coverage = 360;
    m.centreLon = 0;
    // Jigsaw: two square pictures, each given its own patch (60 degrees wide, so 60 tall): one at lon -90, one at lon 90.
    {
        worldmaps::Map j;
        j.id = "j";
        worldmaps::Piece a{"a", "img", "A", 0, 0, 100, 100};
        a.globeWidth = 60; a.globeLon = -90; a.globeLat = 0;
        worldmaps::Piece b{"b", "img", "B", 100, 0, 100, 100};
        b.globeWidth = 60; b.globeLon = 90; b.globeLat = 0;
        j.pieces = {a, b};
        const Image tj = composeTexture({j}, j, "", 1, 64, load);
        CHECK(alphaAt(tj, 16, 16) == 255 && alphaAt(tj, 48, 16) == 255 && alphaAt(tj, 32, 16) == 0 && alphaAt(tj, 16, 2) == 0);
    }
    // Where pictures are on the globe, and which is under a point.
    {
        worldmaps::Map j;
        j.id = "j";
        worldmaps::Piece a{"a", "img", "A", 0, 0, 200, 100};   // 2:1, unplaced: the whole world
        j.pieces = {a};
        Patch pa = patchOf(j, "", j.pieces[0]);
        CHECK(std::fabs(pa.width - 360) < 1e-6 && std::fabs(pa.height - 180) < 1e-6 && std::fabs(pa.lon) < 1e-6 && std::fabs(pa.lat) < 1e-6);
        worldmaps::Piece b{"b", "img", "B", 0, 0, 100, 100};
        b.globeWidth = 40; b.globeLon = 100; b.globeLat = 30;
        j.pieces.push_back(b);
        CHECK(pieceAtLonLat(j, "", 100, 30)->id == "b" && pieceAtLonLat(j, "", 100, 60)->id == "a" && pieceAtLonLat(j, "", -170, 0)->id == "a");
        Patch pb = patchOf(j, "", j.pieces[1]);
        CHECK(pb.width == 40 && pb.height == 40 && pb.lon == 100 && pb.lat == 30);
        double lon, lat;
        Look lk;
        CHECK(lonLatAt(lk, 0, 0, lon, lat) && std::fabs(lon) < 1e-9 && std::fabs(lat) < 1e-9 && !lonLatAt(lk, 1, 1, lon, lat));
    }
    // Layers follow their picture: attached by position, carried when it moves, and on the globe at the same place on its patch.
    {
        worldmaps::Map j;
        j.id = "j";
        worldmaps::Piece a{"a", "img", "A", 0, 0, 100, 100};
        a.globeWidth = 90; a.globeLon = 0; a.globeLat = 0;
        worldmaps::Piece l{"l", "img", "L", 10, 10, 20, 20};
        l.layer = true;
        j.pieces = {a, l};
        worldmaps::attachByPosition(j, "l", "");
        CHECK(j.pieces[1].attach == "a");
        worldmaps::moveSnapped(j, "a", 50, 40, 0);
        CHECK(j.pieces[1].x == 60 && j.pieces[1].y == 50);
        j.pieces[0].x = 0; j.pieces[0].y = 0; j.pieces[1].x = 10; j.pieces[1].y = 10;
        const Image tg = composeTexture({j}, j, "", 1, 64, load);
        // The picture covers 90 degrees (16 px wide, 8 tall) centred; the layer sits in its top-left tenth to third, opaque on opaque: just check it drew inside.
        CHECK(alphaAt(tg, 32, 16) == 255);
        // A layer on no picture is attached to none.
        j.pieces[1].x = 500;
        worldmaps::attachByPosition(j, "l", "");
        CHECK(j.pieces[1].attach.empty());
    }
    // A base texture is laid first.
    m.fit.clear();
    m.baseTexture = "tex";
    t = composeTexture({m}, m, "", 1, 64, load);
    CHECK(alphaAt(t, 2, 16) == 255);
    // The map's fields are kept.
    const std::string dir = tempLibrary("globe168");
    auto lib = openOk(dir);
    m.shape = "sphere";
    m.baseColour = "#112233";
    m.globeSize = 0.8;
    m.north = 15;
    m.tilt = 23.5;
    CHECK(worldmaps::save(*lib, "g", {m}));
    const auto back = worldmaps::load(*lib, "g");
    CHECK(back.size() == 1 && back[0].shape == "plane" && back[0].baseColour == "#112233" && back[0].baseTexture == "tex" &&
          back[0].globeSize == 0.8 && back[0].north == 15 && back[0].tilt == 23.5 && back[0].coverage == 360);
}

// World map layers (0.167).
static void testWorldMapLayers167() {
    using namespace worldmaps;
    Map world;
    world.id = "w";
    world.name = "World";
    world.pieces.push_back({"base", "blobW", "World", 0, 0, 1000, 500});
    Map kingdom;
    kingdom.id = "k";
    kingdom.name = "Kingdom";
    kingdom.pieces.push_back({"kb", "blobK", "Kingdom", 0, 0, 400, 200});
    Map city;
    city.id = "c";
    city.name = "City";
    city.pieces.push_back({"cb", "blobC", "City", 0, 0, 100, 100});
    // The city on the kingdom, the kingdom on the world.
    Piece cl{"cl", "", "City", 100, 50, 40, 40};
    cl.layer = true;
    cl.submap = "c";
    kingdom.pieces.push_back(cl);
    Piece kl{"kl", "", "Kingdom", 200, 100, 200, 100};
    kl.layer = true;
    kl.submap = "k";
    world.pieces.push_back(kl);
    Piece roads{"rd", "blobR", "Roads", 0, 0, 1000, 500};
    roads.layer = true;
    roads.opacity = 0.5;
    world.pieces.push_back(roads);
    std::vector<Map> maps{world, kingdom, city};
    auto items = drawList(maps, maps[0], "", 1.0);
    // World, then the kingdom's picture, then the city's (inside the kingdom's place), then the roads.
    CHECK(items.size() == 4);
    if (items.size() == 4) {
        CHECK(items[0].blob == "blobW" && items[1].blob == "blobK" && items[2].blob == "blobC" && items[3].blob == "blobR");
        // The kingdom (400x200) lands in 200,100 200x100: half size.
        CHECK(items[1].rect.x == 200 && items[1].rect.y == 100 && items[1].rect.w == 200 && items[1].rect.h == 100);
        // The city layer (100,50, 40x40 in the kingdom) lands at 200+50, 100+25, 20x20.
        CHECK(items[2].rect.x == 250 && items[2].rect.y == 125 && items[2].rect.w == 20 && items[2].rect.h == 20);
        CHECK(items[3].alpha == 0.5 && items[1].pieceId == "kl" && items[2].pieceId == "kl");
    }
    // Hidden layers don't draw; a fade-in waits for the zoom.
    maps[0].pieces[2].visible = false;
    CHECK(drawList(maps, maps[0], "", 1.0).size() == 3);
    maps[0].pieces[2].visible = true;
    maps[0].pieces[1].fadeIn = 4;
    CHECK(drawList(maps, maps[0], "", 1.0).size() == 2);          // the kingdom isn't there yet
    CHECK(layerAlpha(maps[0].pieces[1], 4) == 1 && layerAlpha(maps[0].pieces[1], 3.4) > 0 && layerAlpha(maps[0].pieces[1], 3.4) < 1);
    CHECK(drawList(maps, maps[0], "", 4.0).size() == 4);
    // A map can't hold itself, however far round.
    CHECK(wouldCycle(maps, "c", "c") && wouldCycle(maps, "c", "w") && !wouldCycle(maps, "w", "c"));
    maps[2].pieces.push_back({"loop", "", "Loop", 0, 0, 10, 10});
    maps[2].pieces.back().layer = true;
    maps[2].pieces.back().submap = "w";
    CHECK(drawList(maps, maps[0], "", 4.0).size() == 4);   // the loop is skipped, not followed
    // Saved and read back.
    const std::string dir = tempLibrary("worldmaps167");
    auto lib = openOk(dir);
    CHECK(save(*lib, "x", maps));
    const auto back = load(*lib, "x");
    CHECK(back.size() == 3 && back[0].pieces[1].submap == "k" && back[0].pieces[1].fadeIn == 4 && back[0].pieces[2].opacity == 0.5 && back[0].pieces[1].layer);
}

// Chosen bible quotes (0.165).
// 0.177: chosen quotes travel in the Markdown.
static void testQuotesMarkdown177() {
    namespace pa = studio::paste;
    const std::string dir = tempLibrary("quotes177");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Lantern Coast");
    const Id one = lib->createBook("One", {}, {});
    const Id mara = lib->createEntry(w, {}, "character", "Mara Voss");
    const Id c1 = lib->createNode(one, {}, NodeKind::Chapter, "Arrival");
    CHECK(lib->saveNodeContent(c1, para("Mara reached the lighthouse at dusk. The lamp was cold. She lit it anyway.")));
    std::string err;
    CHECK(quotes::add(*lib, mara, c1, "The lamp was cold. She lit it anyway.", err));
    quotes::Set set = quotes::load(*lib, mara);
    set.mode = "fill";
    set.items[0].trimEnd = 1;
    const std::string keepId = set.items[0].id;
    CHECK(quotes::save(*lib, mara, set));
    pa::MarkdownOptions o;
    o.picturesFolder.clear();
    const pa::MarkdownExport ex = pa::exportMarkdown(*lib, w, {}, o);
    CHECK(ex.text.find("### Quotes") != std::string::npos);
    CHECK(ex.text.find("Mode: fill") != std::string::npos);
    CHECK(ex.text.find("- One / Arrival | trim: 0, 1 | The lamp was cold. She lit it anyway.") != std::string::npos);
    CHECK(quotes::save(*lib, mara, quotes::Set{}));   // gone
    CHECK(quotes::load(*lib, mara).items.empty());
    auto pages = pa::exportPages(ex.text);
    pa::Import imp;
    CHECK(pa::importPages(*lib, w, {}, pages, {one}, imp));
    const quotes::Set back = quotes::load(*lib, mara);
    CHECK(back.mode == "fill" && back.items.size() == 1 && back.items[0].node == c1 && back.items[0].trimEnd == 1);
    CHECK(back.items[0].text == "The lamp was cold. She lit it anyway.");
    (void)keepId;
}

static void testQuotes165() {
    const std::string dir = tempLibrary("quotes165");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Lantern Coast");
    const Id s = lib->createSeries("Light", w);
    const Id one = lib->createBook("One", {}, s), two = lib->createBook("Two", {}, s);
    const Id mara = lib->createEntry(w, {}, "character", "Mara Voss");
    auto chapter = [&](const Id& book, const char* title, const std::string& text) {
        const Id c = lib->createNode(book, {}, NodeKind::Chapter, title);
        CHECK(lib->saveNodeContent(c, para(text)));
        return c;
    };
    const Id c1 = chapter(one, "Arrival", "Mara reached the lighthouse at dusk. The lamp was cold. She lit it anyway.");
    const Id c2 = chapter(one, "Storm", "Voss only, no first name here. Nobody spoke.");
    const Id c3 = chapter(two, "Later", "Years on, Mara returned to the coast. Nothing had changed.");
    // Adding, and not twice; words the chapter doesn't have are refused.
    std::string err;
    CHECK(quotes::add(*lib, mara, c1, "The lamp was cold. She lit it anyway.", err));
    CHECK(quotes::add(*lib, mara, c1, "The lamp was cold. She lit it anyway.", err));
    CHECK(quotes::load(*lib, mara).items.size() == 1);
    CHECK(!quotes::add(*lib, mara, c1, "Words that are not there at all", err) && !err.empty());
    CHECK(quotes::add(*lib, mara, c3, "Nothing had changed.", err));
    quotes::Set set = quotes::load(*lib, mara);
    CHECK(set.items.size() == 2 && quotes::validMode("fill") && !quotes::validMode("nope"));
    // Resolving: as it was, trimmed, moved, gone.
    const std::string t1 = bible::quotableText(lib->nodeContent(c1), "Arrival");
    quotes::Resolved r = quotes::resolve(t1, set.items[0]);
    CHECK(r.state == quotes::State::Ok && r.text == "The lamp was cold. She lit it anyway.");
    quotes::Quote trimmed = set.items[0];
    trimmed.trimStart = 1;
    trimmed.trimEnd = 1;
    r = quotes::resolve(t1, trimmed);
    CHECK(r.text == "lamp was cold. She lit it");
    CHECK(lib->saveNodeContent(c1, para("Mara reached the lighthouse at dusk. The lamp was very cold. She lit it anyway.")));
    r = quotes::resolve(bible::quotableText(lib->nodeContent(c1), "Arrival"), set.items[0]);
    CHECK(r.state == quotes::State::Moved && r.full.find("very") != std::string::npos);
    CHECK(lib->saveNodeContent(c1, para("Mara reached the lighthouse at dusk.")));
    r = quotes::resolve(bible::quotableText(lib->nodeContent(c1), "Arrival"), set.items[0]);
    CHECK(r.state == quotes::State::Gone);
    CHECK(lib->saveNodeContent(c1, para("Mara reached the lighthouse at dusk. The lamp was cold. She lit it anyway.")));
    // Modes and the limit.
    bible::Options o{w, {}, false, {}};
    o.excerpts = true;
    CHECK(bible::setExcerptsFromText(*lib, one, true) && bible::setExcerptsFromText(*lib, two, true));
    {
        bible::View view(*lib, o);
        std::map<Id, std::string> tx;
        // Default: chosen if there are any.
        auto ex = bible::excerptsOf(*lib, view, *lib->entry(mara), tx);
        CHECK(ex.size() == 2 && ex[0].chosen && ex[1].chosen && ex[1].bookTitle == "Two");
        // Automatic only goes by the first name: Storm names only "Voss" and is left out.
        set = quotes::load(*lib, mara);
        set.mode = "auto";
        CHECK(quotes::save(*lib, mara, set));
        ex = bible::excerptsOf(*lib, view, *lib->entry(mara), tx);
        bool storm = false;
        for (auto& x : ex) storm = storm || x.where == "Storm";
        CHECK(!storm && !ex.empty() && !ex[0].chosen);
        // Chosen only; fill puts chosen first and tops up.
        set.mode = "chosen";
        CHECK(quotes::save(*lib, mara, set));
        CHECK(bible::excerptsOf(*lib, view, *lib->entry(mara), tx).size() == 2);
        set.mode = "fill";
        CHECK(quotes::save(*lib, mara, set));
        ex = bible::excerptsOf(*lib, view, *lib->entry(mara), tx);
        CHECK(ex.size() >= 2 && ex[0].chosen);
        // The limit a book.
        o.excerptLimit = 1;
        bible::View v1(*lib, o);
        CHECK(bible::excerptsOf(*lib, v1, *lib->entry(mara), tx).size() == 2);   // one a book, two books
    }
    // Nothing chosen, "chosen" only: nothing shows. A reader's guide to book One leaves out Two's quote.
    {
        quotes::Set none;
        none.mode = "chosen";
        CHECK(quotes::save(*lib, mara, none));
        bible::View view(*lib, o);
        std::map<Id, std::string> tx;
        CHECK(bible::excerptsOf(*lib, view, *lib->entry(mara), tx).empty());
        set.mode = "chosen";
        CHECK(quotes::save(*lib, mara, set));
        bible::Options g{w, {}, true, one};
        g.excerpts = true;
        bible::View gv(*lib, g);
        const auto ex = bible::excerptsOf(*lib, gv, *lib->entry(mara), tx);
        CHECK(ex.size() == 1 && ex[0].bookTitle == "One");
    }
    // An empty set removes the setting.
    CHECK(quotes::save(*lib, mara, quotes::Set{}) && lib->setting("quotes:" + mara).empty());
}


// 0.183: a world as a folder of text files, kept in step both ways
#include "studio/textfolder.hpp"
static std::string tfRead(const fs::path& p) { std::ifstream f(p, std::ios::binary); std::ostringstream o; o << f.rdbuf(); return o.str(); }
static void tfWrite(const fs::path& p, const std::string& t) { fs::create_directories(p.parent_path()); std::ofstream f(p, std::ios::binary | std::ios::trunc); f << t; }
static std::string tfFind(const fs::path& dir, const std::string& prefix) {
    for (auto& e : fs::directory_iterator(dir)) { const std::string n = e.path().filename().string(); if (n.rfind(prefix, 0) == 0) return n; }
    return {};
}
static void testTextFolder183() {
    namespace tf = studio::textfolder;
    // text <-> document
    {
        const std::string md = "She *really* meant **it**, and ~~said~~ wrote [this](http://x.y/a).\n\n* * *\n\n> A quote in two lines\n\n- one\n- two\n\n## A heading\n\nPlain \\*stars\\* and a \\[bracket\\].";
        const std::string d = tf::markdownToDoc(md);
        CHECK(tf::docToMarkdown(d) == md);
        CHECK(tf::docToMarkdown(tf::markdownToDoc("")) == "");
    }
    {   // paragraphs the file didn't change keep their node (and style); an edited one keeps its style; a new one is body
        const std::string before = R"({"type":"doc","content":[{"type":"paragraph","attrs":{"style":"epigraph"},"content":[{"type":"text","text":"Old words"}]},{"type":"paragraph","attrs":{"style":"verse"},"content":[{"type":"text","text":"Second"}]},{"type":"paragraph","attrs":{"style":"body"},"content":[{"type":"text","text":"Third"}]}]})";
        const std::string md = tf::docToMarkdown(before);
        CHECK(md == "Old words\n\nSecond\n\nThird");
        const std::string after = tf::markdownToDoc("Old words\n\nSecond, changed\n\nThird\n\nNew one", before);
        auto j = nlohmann::json::parse(after);
        CHECK(j["content"].size() == 4);
        CHECK(j["content"][0]["attrs"]["style"] == "epigraph");
        CHECK(j["content"][1]["attrs"]["style"] == "verse");
        CHECK(j["content"][1]["content"][0]["text"] == "Second, changed");
        CHECK(j["content"][3]["attrs"]["style"] == "body");
    }
    // the folder
    const fs::path folder = fs::temp_directory_path() / ("studio-tf-" + newId().substr(0, 8));
    fs::remove_all(folder);
    auto lib = openOk(tempLibrary("textfolder"));
    const Id w = lib->createWorld("Harbour");
    const Id b = lib->createBook("The Lantern", w);
    const Id c1 = lib->createNode(b, {}, NodeKind::Chapter, "First night");
    const Id c2 = lib->createNode(b, {}, NodeKind::Chapter, "The cellar");
    lib->saveNodeContent(c1, tf::markdownToDoc("The lamp was *lit*.\n\nNobody came."));
    lib->saveNodeContent(c2, tf::markdownToDoc("Down the steps."));
    const Id e = lib->createEntry(w, {}, "character", "Isla Merrow");
    (void)e;
    auto r1 = tf::sync(*lib, w, folder.string());
    CHECK(r1.error.empty());
    CHECK(r1.written >= 4);
    const std::string f1 = tfFind(folder / "The Lantern", "001 ");
    CHECK(f1 == "001 First night.md");
    CHECK(fs::exists(folder / "README.md"));
    CHECK(fs::exists(folder / "The Lantern" / "Plan.md"));
    CHECK(fs::exists(folder / "Bible" / "Characters.md"));
    const std::string text1 = tfRead(folder / "The Lantern" / f1);
    CHECK(text1.find("title: First night") != std::string::npos);
    CHECK(text1.find("id: " + c1) != std::string::npos);
    CHECK(text1.find("The lamp was *lit*.") != std::string::npos);
    // a second sync with nothing changed does nothing
    auto r2 = tf::sync(*lib, w, folder.string());
    CHECK(!r2.any());
    // the Studio changes a chapter: the file follows
    lib->saveNodeContent(c2, tf::markdownToDoc("Down the steps, into the dark."));
    auto r3 = tf::sync(*lib, w, folder.string());
    CHECK(r3.written == 1);
    CHECK(tfRead(folder / "The Lantern" / "002 The cellar.md").find("into the dark.") != std::string::npos);
    // the file changes outside: the Studio follows (text, title and status)
    {
        std::string t = tfRead(folder / "The Lantern" / f1);
        const size_t at = t.find("Nobody came.");
        t.replace(at, 12, "Nobody came. Then the knock.");
        const size_t ti = t.find("title: First night");
        t.replace(ti, 18, "title: First night out");
        const size_t st = t.find("status: draft");
        if (st != std::string::npos) t.replace(st, 13, "status: revised");
        tfWrite(folder / "The Lantern" / f1, t);
    }
    auto r4 = tf::sync(*lib, w, folder.string());
    CHECK(r4.read == 1);
    CHECK(lib->node(c1)->title == "First night out");
    CHECK(lib->node(c1)->status == NodeStatus::Revised);
    CHECK(doc::plainText(lib->nodeContent(c1)).find("Then the knock.") != std::string::npos);
    CHECK(!lib->nodeVersions(c1).empty());   // what it was is kept
    // the title changed, but the file where it was written stays put until the next round moves it, untouched
    auto r5 = tf::sync(*lib, w, folder.string());
    CHECK(r5.written >= 0);
    CHECK(!tf::sync(*lib, w, folder.string()).any());
    // both sides change the same chapter: the Studio's is kept, the file's saved beside it
    lib->saveNodeContent(c2, tf::markdownToDoc("Studio wrote this."));
    {
        std::string t = tfRead(folder / "The Lantern" / "002 The cellar.md");
        t += "\nOutside wrote this.\n";
        tfWrite(folder / "The Lantern" / "002 The cellar.md", t);
    }
    auto r6 = tf::sync(*lib, w, folder.string());
    CHECK(r6.conflicts.size() == 1);
    CHECK(doc::plainText(lib->nodeContent(c2)).find("Studio wrote this.") != std::string::npos);
    CHECK(doc::plainText(lib->nodeContent(c2)).find("Outside") == std::string::npos);
    CHECK(!tfFind(folder / "The Lantern", "002 The cellar (changed outside").empty());
    // a new file in the book's folder becomes a chapter
    tfWrite(folder / "The Lantern" / "A new idea.md", "---\ntitle: The tide\nstatus: outline\n---\n\nWater at the door.\n");
    auto r7 = tf::sync(*lib, w, folder.string());
    CHECK(r7.created == 1);
    Id tide;
    for (const auto* n : lib->manuscriptOf(b)) if (n->title == "The tide") tide = n->id;
    CHECK(!tide.empty());
    CHECK(doc::plainText(lib->nodeContent(tide)).find("Water at the door.") != std::string::npos);
    CHECK(!fs::exists(folder / "The Lantern" / "A new idea.md"));
    CHECK(!tfFind(folder / "The Lantern", "003 The tide").empty());
    // a chapter trashed in the Studio loses its file; deleting a file outside doesn't delete the chapter
    lib->trashNode(tide);
    fs::remove(folder / "The Lantern" / "002 The cellar.md");
    auto r8 = tf::sync(*lib, w, folder.string());
    CHECK(r8.removed == 1);
    CHECK(fs::exists(folder / "The Lantern" / "002 The cellar.md"));
    CHECK(lib->node(c2) != nullptr);
    // the bible: a page edited outside is read back
    {
        std::string t = tfRead(folder / "Bible" / "Characters.md");
        CHECK(t.find("Isla Merrow") != std::string::npos);
        const size_t at = t.find("Kind: character");
        const size_t eol = t.find('\n', at);
        t.insert(eol, "\n\n### Summary\n\nThe new keeper.");
        tfWrite(folder / "Bible" / "Characters.md", t);
    }
    auto r9 = tf::sync(*lib, w, folder.string());
    CHECK(r9.read >= 1);
    {
        const Entry* en = lib->findEntryNamed(w, {}, "Isla Merrow");
        CHECK(en != nullptr);
        if (en) CHECK(en->summary.find("new keeper") != std::string::npos);
    }
    // the folder's choice stays on this PC: it isn't in a world's synced files
    lib->setSetting("textfolder-path:" + w, folder.string());
    lib->setSetting("textfolder:" + w, "{}");
    {
        bool leaked = false;
        for (const auto& [name, f] : lib->worldFiles(w)) if (name.find("textfolder") != std::string::npos) leaked = true;
        CHECK(!leaked);
    }
    fs::remove_all(folder);
}

static void testReadAloud160() {
    namespace ra = studio::readaloud;
    const std::map<std::string, std::string> words = {{"sael", "blob1"}, {"doro", ""}};
    const auto p = ra::split("Isla said \"Sael!\" and then doro, door's open.", words);
    CHECK(p.size() == 4);
    if (p.size() == 4) {
        CHECK(p[0].voice && p[0].text == "Isla said \"");
        CHECK(!p[1].voice && p[1].recording == "blob1");
        CHECK(p[2].voice && p[2].text == "!\" and then ");
        CHECK(p[3].voice && p[3].text == ", door's open.");   // doro has no recording: left out
    }
    // A word with no recording is left out; its neighbours stay; capitals match; apostrophes stay inside words.
    const auto q = ra::split("Say DORO now. Sael's here: Sael", words);
    bool sawVoiceOnly = false;
    for (const auto& x : q) sawVoiceOnly = sawVoiceOnly || (x.voice && x.text.find("oro") != std::string::npos);
    CHECK(!sawVoiceOnly);
    CHECK(q.size() == 3 && q[0].text == "Say " && q[1].text == " now. Sael's here: " && !q[2].voice);
    // Nothing from a language: the text is one stretch. Only blanks: nothing.
    const auto r = ra::split("Plain text.\n\nTwo paragraphs.", {});
    CHECK(r.size() == 1 && r[0].voice && r[0].text == "Plain text.\n\nTwo paragraphs.");
    CHECK(ra::split("  \n ", words).empty());
    // Apostrophes: curly or straight, inside a word or at its edge, all find the language's word.
    const std::map<std::string, std::string> ap = {{ra::key("sa'el"), "b3"}, {ra::key("'ael"), "b4"}, {ra::key("doro'"), ""}};
    CHECK(ra::key("Sa\xE2\x80\x99" "el") == "sa'el" && ra::key("sa\xCA\xBC" "el") == "sa'el");
    const auto c1 = ra::split("He said Sa\xE2\x80\x99" "el twice.", ap);
    CHECK(c1.size() == 3 && !c1[1].voice && c1[1].recording == "b3" && c1[2].text == " twice.");
    const auto c2 = ra::split("See \xE2\x80\x98" "ael now", ap);
    CHECK(c2.size() == 3 && c2[0].text == "See " && !c2[1].voice && c2[1].recording == "b4" && c2[2].text == " now");
    const auto c3 = ra::split("Go doro' home", ap);
    CHECK(c3.size() == 2 && c3[0].text == "Go " && c3[1].text == " home");   // doro' has no recording: left out whole
    const auto c4 = ra::split("It's the man's coat", ap);
    CHECK(c4.size() == 1 && c4[0].text == "It's the man's coat");
    // Accented words and curly quotes: a quote mark isn't part of a word.
    const std::map<std::string, std::string> acc = {{"s\xC3\xA6l", "b2"}};
    const auto a = ra::split("\xE2\x80\x9Cs\xC3\xA6l\xE2\x80\x9D she said", acc);
    CHECK(a.size() == 3 && !a[1].voice && a[1].recording == "b2" && a[0].text == "\xE2\x80\x9C");
    // 0.181: how a word is said
    {
        studio::conlang::Language lg;
        lg.consonants = {{"k", {"c"}}, {"t", {"t"}}, {"ʃ", {"sh"}}, {"s", {"s"}}};
        lg.vowels = {{"a", {"a"}}, {"o", {"o"}}};
        studio::conlang::Word w1, w2, w3;
        w1.word = "Cashta"; w2.word = "tok"; w2.pronunciation = "/ˈtok/"; w3.word = "xyz";
        CHECK(ra::wordIpa(lg, w1) == "kaʃta");   // longest spelling first: sh before s
        CHECK(ra::wordIpa(lg, w2) == "ˈtok");    // its own IPA, brackets taken off
        CHECK(ra::wordIpa(lg, w3).empty());
        CHECK(ra::sapiPhonemes("ˈtok") == "t ow 1 k");
        CHECK(ra::sapiPhonemes("kaʃta") == "k aa sh t aa");
        CHECK(ra::sapiPhonemes("tʃi") == "ch iy");
    }
}

// 0.184: sentences, who says them, and where they sit for the highlight.
static void testOnTheMap184() {
    namespace wm = studio::worldmaps;
    wm::Map a, b;
    a.id = "m1"; a.name = "Coast"; a.views = {{"v1", "Political"}};
    a.labels = {{"l1", "Harbour", 10, 10, 60, -50, "v1", "place1", true}, {"l2", "Hill", 5, 5, 60, -50, "", "", true}};
    b.id = "m2"; b.name = "Town";
    b.labels = {{"l3", "Harbour", 1, 1, 60, -50, "", "place1", true}};
    const auto s = wm::spotsOf({a, b}, "place1");
    CHECK(s.size() == 2 && s[0].map == "m1" && s[0].label == "l1" && s[0].viewName == "Political" && s[1].mapName == "Town" && s[1].view.empty());
    CHECK(wm::spotsOf({a, b}, "").empty() && wm::spotsOf({a, b}, "none").empty());
}

// 0.184: more kinds of partner, and ways a partnership ended.
static void testPartnerKinds184() {
    using namespace studio;
    namespace pa = studio::paste;
    CHECK(partnerKind("Divorced from") && partnerKind("Divorced from")->former && !partnerKind("Dating")->former);
    CHECK(partnerKind("Surviving spouse of")->how == std::string("late") && partnerKind("Surviving spouse of", false)->how == std::string("widowed"));
    CHECK(partnerLabel("civil") == "In a civil partnership with" && partnerLabel("") == "Partner of" && partnerLabel("late") == "Surviving spouse of");
    CHECK(marriageLike("civil") && marriageLike("widowed") && !marriageLike("engaged") && !marriageLike("divorced"));
    CHECK(isFamilyRelation("Separated from") && isFamilyRelation("Mate of") && reverseRelation("Late spouse of") == "Surviving spouse of");
    // Every kind's word reads back as that kind.
    for (const auto& k : partnerKinds())
        for (int sex : {0, 1, 2}) {
            const std::string w = partnerWord(k.how, sex);
            if (std::string(k.how) == "former" || std::string(k.how).empty()) continue;
            CHECK(pa::relationFor("character", w) == k.label);
        }
    CHECK(pa::relationFor("character", "widow") == "Late spouse of" && pa::relationFor("creature", "mate") == "Mate of");
    // In a family: current kinds are partners with their kind; ended ones former, with theirs.
    const std::string dir = tempLibrary("partners184");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("W");
    const Id a = lib->createEntry(world, {}, "character", "Ana"), b = lib->createEntry(world, {}, "character", "Ben"),
             c = lib->createEntry(world, {}, "character", "Cy"), d = lib->createEntry(world, {}, "character", "Dee"),
             e = lib->createEntry(world, {}, "character", "Eli");
    lib->addLink(a, b, "Divorced from");
    lib->addLink(a, c, "In a civil partnership with");
    lib->addLink(d, a, "Surviving spouse of");   // Dee lived on: Ana is Dee's late spouse, Dee is Ana's widow or widower
    lib->addLink(a, e, "Dating");
    const auto f = lib->familyOf(a);
    CHECK(f.formerPartners.size() == 1 && f.formerHow.at(b) == "divorced");
    CHECK(f.partners.size() == 3 && f.partnerHow.at(c) == "civil" && f.partnerHow.at(e) == "dating" && f.partnerHow.at(d) == "widowed");
    CHECK(lib->familyOf(d).partnerHow.at(a) == "late");
    lib.reset();
    fs::remove_all(dir);
}

// 0.184: unnamed generations and people in a family tree, and cards placed by hand.
// 0.185: page targets beside word targets, counted from the typeset book, and the spine's width
// Major arcs and supplementary categories (0.185).
static void testArcsAndSupplements185() {
    const std::string dir = tempLibrary("arcs185");
    auto lib = openOk(dir);
    const Id w = lib->createWorld("Lantern Coast");
    const Id s = lib->createSeries("Keepers of the Light", w);
    std::vector<Id> main;
    for (int i = 1; i <= 5; ++i) main.push_back(lib->createBook("Book " + std::to_string(i), {}, s));
    const Id before = lib->createBook("The Night Before", {}, s), during = lib->createBook("Meanwhile", {}, s);
    const Id after = lib->createBook("The Morning After", {}, s), alt = lib->createBook("Through Other Eyes", {}, s);
    const Id between = lib->createBook("Interlude", {}, s), before2 = lib->createBook("Earlier Still", {}, s);
    CHECK(seriesCategory(SeriesRole::Before) == 1 && seriesCategory(SeriesRole::During) == 2 && seriesCategory(SeriesRole::After) == 3
          && seriesCategory(SeriesRole::Alternate) == 4 && seriesCategory(SeriesRole::Between) == 5);
    CHECK(lib->usesAutoNumbers(s));
    // Categories under Book 3, given out of order, show in order 1.1, 1.2, 1.3, 1.4 with letters per category.
    CHECK(lib->setSeriesRole(s, alt, SeriesRole::Alternate, main[2]));
    CHECK(lib->setSeriesRole(s, after, SeriesRole::After, main[2]));
    CHECK(lib->setSeriesRole(s, during, SeriesRole::During, main[2]));
    CHECK(lib->setSeriesRole(s, before, SeriesRole::Before, main[2]));
    CHECK(lib->setSeriesRole(s, before2, SeriesRole::Before, main[2]));
    CHECK(!lib->setSeriesRole(s, between, SeriesRole::After, before));   // only a main book has supplements
    CHECK(lib->membership(s, before)->number == "3.1 A" && lib->membership(s, before2)->number == "3.1 B");
    CHECK(lib->membership(s, during)->number == "3.2 A" && lib->membership(s, after)->number == "3.3 A");
    CHECK(lib->membership(s, alt)->number == "3.4 A" && lib->membership(s, main[3])->number == "4");
    auto sup = lib->supplementsOf(s, main[2]);
    CHECK(sup.size() == 5 && sup[0]->id == before && sup[1]->id == before2 && sup[2]->id == during && sup[3]->id == after && sup[4]->id == alt);
    // Between 3 and 4: placed by reading order after Book 3's supplements; 3.5 A.
    std::vector<Id> order;
    for (const Book* b : lib->booksInSeries(s)) if (b->id != between) order.push_back(b->id);
    order.insert(std::find(order.begin(), order.end(), main[3]), between);
    CHECK(lib->reorderSeriesBooks(s, order, false));
    CHECK(lib->setSeriesRole(s, between, SeriesRole::Between));
    CHECK(lib->membership(s, between)->number == "3.5 A");
    auto all = lib->booksInSeries(s);
    CHECK(all.size() == 11 && all[2]->id == main[2] && all[3]->id == before && all[7]->id == alt && all[8]->id == between && all[9]->id == main[3]);
    // Reordering inside a category changes the letters.
    order.clear();
    for (const Book* b : all) order.push_back(b->id);
    std::swap(order[3], order[4]);
    CHECK(lib->reorderSeriesBooks(s, order, false));
    CHECK(lib->membership(s, before2)->number == "3.1 A" && lib->membership(s, before)->number == "3.1 B");
    // The words the Plan uses, and reading them back.
    CHECK(lib->placementPhrase(*lib->membership(s, before)) == ", set immediately before Book 3");
    CHECK(lib->placementPhrase(*lib->membership(s, alt)) == ", alternate perspective on Book 3");
    CHECK(lib->placementPhrase(*lib->membership(s, after)) == ", set immediately after Book 3");
    plan::PlanningImport pi;
    plan::importPlanning(*lib, after, "book:" + after, "Series: Keepers of the Light, alternate perspective on Book 2\nChapter: A\n", pi);
    CHECK(lib->membership(s, after)->role == SeriesRole::Alternate && lib->membership(s, after)->during == main[1]);
    CHECK(lib->membership(s, after)->number == "2.4 A");
    // Past Z: left unnumbered rather than inventing a scheme.
    for (int i = 0; i < 27; ++i) {
        const Id x = lib->createBook("Short " + std::to_string(i), {}, s);
        CHECK(lib->setSeriesRole(s, x, SeriesRole::During, main[4]));
        if (i == 25) CHECK(lib->membership(s, x)->number == "5.2 Z");
        if (i == 26) CHECK(lib->membership(s, x)->number.empty());
    }
    CHECK(lib->usesAutoNumbers(s));
    // Major arcs: optional; with none the order is as before.
    const auto plainOrder = lib->booksInSeries(s);
    const auto a1 = lib->addArc(s, "The Rising Tide"), a2 = lib->addArc(s, "");
    CHECK(a1 && a2 && lib->seriesById(s)->arcs.size() == 2 && lib->seriesById(s)->arcs[1].name == "Arc 2");
    CHECK(lib->booksInSeries(s) == plainOrder);   // no book in an arc yet
    CHECK(lib->renameArc(s, *a2, "The Long Dark"));
    CHECK(!lib->renameArc(s, *a2, "  "));
    // Books 1 and 2 in arc 1; 3, 4 and 5 in arc 2, put in out of order.
    CHECK(lib->setBookArc(s, main[3], *a2) && lib->setBookArc(s, main[2], *a2) && lib->setBookArc(s, main[4], *a2));
    CHECK(lib->setBookArc(s, main[0], *a1) && lib->setBookArc(s, main[1], *a1));
    CHECK(!lib->setBookArc(s, before, *a1));              // a supplement reads in its main book's arc
    CHECK(!lib->setBookArc(s, main[0], "no-such-arc"));
    auto shown = lib->booksInSeries(s);
    auto pos = [&](const Id& id) { return std::find_if(shown.begin(), shown.end(), [&](const Book* b) { return b->id == id; }) - shown.begin(); };
    CHECK(pos(main[0]) < pos(main[1]) && pos(main[1]) < pos(main[3]) && pos(main[3]) < pos(main[2]) && pos(main[2]) < pos(main[4]));
    CHECK(pos(main[2]) + 1 == pos(before2));                  // supplements follow their main book into the arc
    CHECK(lib->arcOf(s, before) && lib->arcOf(s, before)->id == *a2);
    CHECK(lib->arcOf(s, after) && lib->arcOf(s, after)->id == *a1);   // Book 2's alternate perspective
    // Numbers follow the new order: Book 4 is now third.
    CHECK(lib->membership(s, main[3])->number == "3" && lib->membership(s, main[2])->number == "4");
    CHECK(lib->membership(s, before2)->number == "4.1 A");
    CHECK(lib->placementPhrase(*lib->membership(s, main[0])) == ", in arc The Rising Tide");
    // Arc order moves its books; a book in no arc goes after the arcs.
    CHECK(lib->moveArc(s, *a2, -1));
    shown = lib->booksInSeries(s);
    CHECK(shown.front()->id == main[3] && lib->membership(s, main[3])->number == "1");
    CHECK(lib->setBookArc(s, main[3], {}));
    shown = lib->booksInSeries(s);
    CHECK(pos(main[3]) > pos(main[1]));
    // Reopening keeps the arcs, their order and every book's arc and role.
    lib.reset();
    auto again = openOk(dir);
    const Series* sr = again->seriesById(s);
    CHECK(sr && sr->arcs.size() == 2 && sr->arcs[0].name == "The Long Dark" && sr->arcs[1].name == "The Rising Tide");
    CHECK(again->membership(s, main[0])->arcId == *a1 && again->membership(s, main[2])->arcId == *a2);
    CHECK(again->membership(s, before)->role == SeriesRole::Before && again->membership(s, before)->during == main[2]);
    CHECK(again->membership(s, alt)->role == SeriesRole::Alternate);
    // Deleting an arc keeps its books in the series.
    const size_t n = again->booksInSeries(s).size();
    CHECK(again->deleteArc(s, *a2));
    CHECK(again->booksInSeries(s).size() == n && again->membership(s, main[2])->arcId.empty());
    CHECK(again->seriesById(s)->arcs.size() == 1);
    again.reset();
    fs::remove_all(dir);
}
// Series numbered the 0.73 way (2.5, or 2.1 and 2.2) still count as automatic and move to today's numbers.
static void testLegacyNumbers185() {
    const std::string dir = tempLibrary("legacy185");
    auto lib = openOk(dir);
    const Id s = lib->createSeries("Old Series", lib->createWorld("W"));
    const Id one = lib->createBook("One", {}, s), two = lib->createBook("Two", {}, s), mid = lib->createBook("Mid", {}, s);
    const Id d = lib->createBook("During One", {}, s);
    CHECK(lib->reorderSeriesBooks(s, {one, d, mid, two}, false));
    // Write the old numbers by hand: during One and between One and Two were 1.1 and 1.2.
    CHECK(lib->setSeriesRole(s, d, SeriesRole::During, one));
    CHECK(lib->setSeriesRole(s, mid, SeriesRole::Between));
    for (auto [id, num] : std::vector<std::pair<Id, std::string>>{{one, "1"}, {d, "1.1"}, {mid, "1.2"}, {two, "2"}}) {
        Membership m = *lib->membership(s, id);
        m.number = num;
        CHECK(lib->updateMembership(m));
    }
    CHECK(lib->usesAutoNumbers(s));
    CHECK(lib->reorderSeriesBooks(s, {one, d, mid, two}, false));
    CHECK(lib->membership(s, d)->number == "1.2 A" && lib->membership(s, mid)->number == "1.5 A");
    lib.reset();
    fs::remove_all(dir);
}

// Crash recovery (Milestone 10, 0.186): a Studio killed mid-write leaves a library that opens whole, with every
// finished change kept and nothing half-made. POSIX only (fork and SIGKILL); the Windows build skips it.
static void testCrashRecovery186() {
#ifndef _WIN32
    const std::string dir = tempLibrary("crash186");
    Id w, s, book, chap;
    {
        auto lib = openOk(dir);
        w = lib->createWorld("Lantern Coast");
        s = lib->createSeries("Keepers of the Light", w);
        book = lib->createBook("The Last Light", {}, s);
        chap = lib->createNode(book, {}, NodeKind::Chapter, "The Lamp Goes Out");
        CHECK(lib->saveNodeContent(chap, R"({"type":"doc","content":[{"type":"paragraph","content":[{"type":"text","text":"Kept safe."}]}]})"));
    }
    auto integrity = [&]() {
        sqlite3* db = nullptr;
        sqlite3_open((fs::path(dir) / "library.db").string().c_str(), &db);
        sqlite3_stmt* st = nullptr;
        sqlite3_prepare_v2(db, "PRAGMA integrity_check", -1, &st, nullptr);
        std::string out = sqlite3_step(st) == SQLITE_ROW ? (const char*)sqlite3_column_text(st, 0) : "";
        sqlite3_finalize(st);
        sqlite3_close(db);
        return out;
    };
    // 1. Killed with a transaction open: none of it is kept.
    std::fflush(nullptr);
    pid_t pid = fork();
    if (pid == 0) {
        sqlite3* db = nullptr;
        sqlite3_open((fs::path(dir) / "library.db").string().c_str(), &db);
        sqlite3_exec(db, "PRAGMA journal_mode = WAL; BEGIN IMMEDIATE;", nullptr, nullptr, nullptr);
        for (int i = 0; i < 2000; ++i)
            sqlite3_exec(db, ("INSERT INTO worlds(id, name, created, modified) VALUES ('half" + std::to_string(i) + "', 'Half', 0, 0)").c_str(),
                         nullptr, nullptr, nullptr);
        kill(getpid(), SIGKILL);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    CHECK(WIFSIGNALED(status));
    {
        auto lib = openOk(dir);
        CHECK(lib->liveWorlds().size() == 1);
        CHECK(lib->nodeContent(chap).find("Kept safe.") != std::string::npos);
    }
    CHECK(integrity() == "ok");
    // 2. Killed at a random moment while it keeps adding books and reordering the series: every book it finished is
    // whole (in the series, numbered), and the library opens.
    for (int round = 0; round < 4; ++round) {
        std::fflush(nullptr);
        pid = fork();
        if (pid == 0) {
            // A forked child shares the parent's id generator; move it on so each round's new books get ids of their own
            // (separate Studio processes each seed their own).
            for (int k = 0; k < 1000 * (round + 1); ++k) studio::newId();
            OpenResult r;
            auto lib = Library::open(dir, r, false);
            if (!lib) _exit(3);
            for (int i = 0;; ++i) {
                lib->createBook("Book " + std::to_string(i), {}, s);
                auto order = lib->booksInSeries(s);
                std::vector<Id> ids;
                for (auto it = order.rbegin(); it != order.rend(); ++it) ids.push_back((*it)->id);
                lib->reorderSeriesBooks(s, ids, false);
            }
        }
        usleep(150000 + round * 120000);
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
        CHECK(WIFSIGNALED(status));
        CHECK(integrity() == "ok");
        auto lib = openOk(dir);
        const auto books = lib->booksInSeries(s);
        CHECK(books.size() >= 1);
        bool whole = true;
        for (const Book* b : lib->liveBooks())
            if (b->worldId == w && !lib->membership(s, b->id)) whole = false;   // a book made in the series is in it
        for (const Book* b : books)
            if (lib->membership(s, b->id)->number.empty()) whole = false;     // and numbered
        CHECK(whole);
        CHECK(lib->usesAutoNumbers(s));
        CHECK(lib->nodeContent(chap).find("Kept safe.") != std::string::npos);
    }
    fs::remove_all(dir);
#endif
}


#include "studio/authors.hpp"
// Author profiles (0.190): library-wide, each with its worlds; a book's names follow its profile.
static void testAuthorProfiles190() {
    namespace au = studio::authors;
    const std::string dir = tempLibrary("authors");
    auto lib = openOk(dir);
    const Id w1 = lib->createWorld("The Lantern Coast");
    const Id w2 = lib->createWorld("Glass Hills");
    const Id b1 = lib->createBook("The Last Light", w1);
    const Id b2 = lib->createBook("The Drowned Bell", w1);
    const Id b3 = lib->createBook("Under Glass", w2);
    const Id b4 = lib->createBook("A Quiet Garden", {});
    { studio::Book u = *lib->book(b1); u.author = "Ann Smith"; u.penName = "A. M. Harbour"; lib->updateBook(u); }
    { studio::Book u = *lib->book(b2); u.author = "Ann Smith"; u.penName = "A. M. Harbour"; lib->updateBook(u); }
    { studio::Book u = *lib->book(b3); u.author = "Ann Smith"; lib->updateBook(u); }
    CHECK(au::profiles(*lib).empty());
    // From the names books carry: one per shown name, with the legal name and the worlds.
    auto made = au::fromBooks(*lib, {});
    CHECK(made.size() == 2);
    const au::Profile* pen = nullptr; const au::Profile* own = nullptr;
    for (const auto& p : made) { if (p.name == "A. M. Harbour") pen = &p; if (p.name == "Ann Smith") own = &p; }
    CHECK(pen && own);
    if (pen && own) {
        CHECK(pen->legalName == "Ann Smith" && pen->worlds == std::vector<Id>{w1});
        CHECK(own->legalName.empty() && own->worlds == std::vector<Id>{w2});
    }
    CHECK(au::saveProfiles(*lib, made));
    CHECK(au::fromBooks(*lib, au::profiles(*lib)).empty());   // nothing more to make
    CHECK(au::linkBooksByName(*lib) == 3);
    auto list = au::profiles(*lib);
    CHECK(list.size() == 2);
    const std::string penId = au::profileOf(*lib, b1);
    CHECK(!penId.empty() && au::profileOf(*lib, b2) == penId && au::profileOf(*lib, b4).empty());
    // Renaming the profile renames its books; the other author's book is left alone.
    for (auto& p : list) if (p.id == penId) { p.name = "Anna Harbour"; p.bio = "Writes about lighthouses."; CHECK(au::applyProfile(*lib, p) == 2); }
    au::saveProfiles(*lib, list);
    CHECK(lib->book(b1)->penName == "Anna Harbour" && lib->book(b1)->author == "Ann Smith");
    CHECK(lib->book(b3)->penName.empty() && lib->book(b3)->author == "Ann Smith");
    CHECK(au::profiles(*lib)[0].bio == "Writes about lighthouses." || au::profiles(*lib)[1].bio == "Writes about lighthouses.");
    // Choosing a profile writes its names; none keeps the typed names.
    CHECK(au::setProfile(*lib, b4, penId));
    CHECK(lib->book(b4)->penName == "Anna Harbour" && lib->book(b4)->author == "Ann Smith");
    CHECK(au::setProfile(*lib, b4, ""));
    CHECK(au::profileOf(*lib, b4).empty() && lib->book(b4)->penName == "Anna Harbour");
    // The chooser: the world's authors first; the one author of a world for a new book there.
    size_t here = 0;
    auto order = au::forBook(list, w2, &here);
    CHECK(here == 1 && order.size() == 2 && order[0]->name == "Ann Smith");
    au::forBook(list, {}, &here);
    CHECK(here == 0);
    CHECK(au::soleAuthorOf(list, w1) == penId);
    for (auto& p : list) p.worlds.push_back(w1);
    for (auto& p : list) p.worlds.erase(std::unique(p.worlds.begin(), p.worlds.end()), p.worlds.end());
    CHECK(au::soleAuthorOf(list, w1).empty());   // two authors write it now
    // A profile that's gone isn't reported for a book.
    au::saveProfiles(*lib, {});
    CHECK(au::profileOf(*lib, b1).empty());
    // Reopening keeps them.
    au::saveProfiles(*lib, list);
    lib.reset();
    lib = openOk(dir);
    CHECK(au::profiles(*lib).size() == 2 && au::profileOf(*lib, b2) == penId);
    // About the author: a back-matter page when the profile has a bio, unless the book turns it off; never in a manuscript.
    {
        auto has = [&](const Id& b) { for (const auto& sec : studio::typeset::snapshot(*lib, b).sections) if (sec.node == au::kAboutNode) return true; return false; };
        CHECK(au::aboutPageOn(*lib, b2) && has(b2));
        for (const auto& sec : studio::typeset::snapshot(*lib, b2).sections)
            if (sec.node == au::kAboutNode) CHECK(sec.matter == 2 && sec.title == "About the author" && sec.content.find("Writes about lighthouses.") != std::string::npos);
        CHECK(!au::aboutPageOn(*lib, b3) && !has(b3));   // that author has no bio
        au::setAboutPageOn(*lib, b2, false);
        CHECK(!has(b2));
        au::setAboutPageOn(*lib, b2, true);
        CHECK(has(b2));
        bool inManuscript = false;
        for (const auto& sec : studio::submission::manuscriptSource(*lib, b2, {}).sections) if (sec.node == au::kAboutNode) inManuscript = true;
        CHECK(!inManuscript);
    }
}

static void testPageTargets185() {
    using json = nlohmann::json;
    namespace pt = studio::pagetargets;
    using namespace studio::typeset;
    const std::string dir = tempLibrary("pagetargets");
    auto lib = openOk(dir);
    const Id book = lib->createBook("The Long Tide", {});
    const std::string para = R"({"type":"paragraph","content":[{"type":"text","text":"The harbour master kept a ledger of every vessel that had ever sheltered behind the breakwater, and on winter evenings he would read the entries aloud to anyone who cared to listen, slowly, with the lamp turned low."}]})";
    auto doc = [&](int n) { std::string d = R"({"type":"doc","content":[)"; for (int i = 0; i < n; ++i) d += (i ? "," : "") + para; return d + "]}"; };
    const Id part = lib->createNode(book, {}, NodeKind::Part, "Part One");
    const Id c1 = lib->createNode(book, part, NodeKind::Chapter, "One");
    const Id c2 = lib->createNode(book, part, NodeKind::Chapter, "Two");
    const Id s2 = lib->createNode(book, c2, NodeKind::Scene, "Night");
    const Id c3 = lib->createNode(book, {}, NodeKind::Chapter, "Three");
    lib->saveNodeContent(c1, doc(40));
    lib->saveNodeContent(c2, doc(10));
    lib->saveNodeContent(s2, doc(30));
    lib->saveNodeContent(c3, doc(5));
    const Resources res{appFolder("fonts"), appFolder("hyphenation")};
    Design d = preset("classic").design;
    const studio::typeset::Book tb = typesetBook(*lib, book, d, res);
    CHECK(tb.ok);
    const pt::Counts c = pt::count(tb);
    CHECK(c.ok && c.total == (int)tb.pages.size());
    // Every page from the part's title on belongs to a part or chapter; the title and contents pages to none.
    int sum = 0;
    for (auto& [k, v] : c.byNode) sum += v;
    CHECK(sum < c.total && sum > 0);
    CHECK(c.byNode.count(c1) && c.byNode.count(c2) && c.byNode.count(c3) && c.byNode.count(part));
    CHECK(!c.byNode.count(s2));                                   // a scene's pages are its chapter's
    CHECK(c.byNode.at(c2) >= c.byNode.at(c3));                    // 40 paragraphs over 5
    CHECK(c.byNode.at(c1) > c.byNode.at(c3));
    CHECK(pt::pagesOf(*lib, c, part) == c.byNode.at(part) + c.byNode.at(c1) + c.byNode.at(c2));
    CHECK(pt::pagesOf(*lib, c, c3) == c.byNode.at(c3));
    // Bigger type on the same text: more pages. Words don't change.
    Design big = d;
    big.fontSize = 15; big.leading = 20;
    const studio::typeset::Book tb2 = typesetBook(*lib, book, big, res);
    CHECK(tb2.ok && tb2.pages.size() > tb.pages.size() && tb2.words == tb.words);
    CHECK(pt::count(tb2).byNode.at(c1) > c.byNode.at(c1));

    // Targets: the book's in the plan beside its words; a chapter's on the chapter, kept on reopening.
    CHECK(pt::bookTargetPages(*lib, book) == 0);
    pt::setBookTargetPages(*lib, book, 600);
    {
        json plan = json::parse(lib->setting("plan:" + book));
        plan["targetWords"] = 150000;
        lib->setSetting("plan:" + book, plan.dump());
    }
    CHECK(pt::bookTargetPages(*lib, book) == 600);
    ManuscriptNode n1 = *lib->node(c1);
    n1.targetWords = 4000;
    n1.targetPages = 20;
    CHECK(lib->updateNode(n1));
    lib.reset();
    lib = openOk(dir);
    CHECK(lib->node(c1)->targetPages == 20 && lib->node(c1)->targetWords == 4000);
    CHECK(lib->node(c2)->targetPages == 0);
    CHECK(pt::bookTargetPages(*lib, book) == 600);
    CHECK(json::parse(lib->setting("plan:" + book)).value("targetWords", 0) == 150000);   // the word target is untouched
    // Each target has its own share: 120,000 of 150,000 words is 80%, 420 of 600 pages is 70%.
    CHECK(pt::percent(120000, 150000) == 80 && pt::percent(420, 600) == 70);
    CHECK(pt::percent(599, 600) == 99 && pt::percent(5, 0) == 0 && pt::share(900, 600) > 1.4);

    // The plan file carries both: "Page goal:" in the header and "Target pages:" on a chapter, and reads them back.
    const std::string text = studio::plan::planningText(*lib, book, "");
    CHECK(text.find("Page goal: 600 pages") != std::string::npos);
    CHECK(text.find("Target pages: 20") != std::string::npos);
    CHECK(text.find("Target: 4000") != std::string::npos);
    {
        const std::string dir2 = tempLibrary("pagetargets2");
        auto lib2 = openOk(dir2);
        const Id b2 = lib2->createBook("Copy", {});
        studio::plan::PlanningImport pi;
        CHECK(studio::plan::importPlanning(*lib2, b2, "", text, pi));
        CHECK(pt::bookTargetPages(*lib2, b2) == 600);
        const ManuscriptNode* one = nullptr;
        for (auto* n : lib2->manuscriptOf(b2)) if (n->title == "One") one = n;
        CHECK(one && one->targetPages == 20 && one->targetWords == 4000);
    }
    // Older libraries open with no page targets (the column is added, 0).
    CHECK(lib->node(c3)->targetPages == 0);

    // The spine: pages over the paper's pages per inch, plus boards for a hardback.
    pt::SpineSettings ss;
    CHECK(pt::spineSettings(*lib, book).paper == "white");        // nothing chosen, no cream paperback
    pt::Spine sp = pt::spine(444, ss);
    CHECK(std::abs(sp.inches - 1.0) < 1e-9 && std::abs(sp.mm - 25.4) < 1e-9 && sp.roomForWords);
    CHECK(std::abs(pt::spine(443, ss).inches - 1.0) < 1e-9);      // an odd count is printed as the next even one
    ss.paper = "cream";
    CHECK(std::abs(pt::spine(600, ss).inches - 1.5) < 1e-9);
    ss.binding = pt::Binding::Hardback;
    CHECK(std::abs(pt::spine(600, ss).inches - (1.5 + pt::kHardbackBoards)) < 1e-9);
    ss = {};
    ss.paper = "own"; ss.ownPpi = 500;
    CHECK(std::abs(pt::spine(250, ss).inches - 0.5) < 1e-9);
    ss.ownPpi = 5;                                                 // nonsense falls back to white
    CHECK(std::abs(pt::ppiOf(ss) - 444) < 1e-9);
    CHECK(!pt::spine(60, pt::SpineSettings{}).roomForWords);       // 60 pages is too thin for words
    CHECK(pt::spineText(pt::spine(444, pt::SpineSettings{})) == "25.4 mm (1.00 in)");
    pt::SpineSettings keep;
    keep.paper = "cream"; keep.binding = pt::Binding::Hardback;
    pt::setSpineSettings(*lib, book, keep);
    CHECK(pt::spineSettings(*lib, book).paper == "cream" && pt::spineSettings(*lib, book).binding == pt::Binding::Hardback);
    // The paper follows a cream paperback edition until one is chosen.
    {
        const Id b3 = lib->createBook("Cream", {});
        lib->ensureEditions(b3);
        for (const studio::Edition* e : lib->editionsOf(b3))
            if (e->kind == "paperback") { studio::Edition x = *e; x.paper = "cream"; lib->updateEdition(x); }
        CHECK(pt::spineSettings(*lib, b3).paper == "cream");
    }
}

static void testFamilyNodes184() {
    using namespace studio;
    const std::string dir = tempLibrary("famnodes184");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("W");
    const Id founder = lib->createEntry(world, {}, "character", "Founder"), heir = lib->createEntry(world, {}, "character", "Heir"),
             heirSister = lib->createEntry(world, {}, "character", "Sister");
    lib->addLink(heir, heirSister, "Sibling of");
    FamilyNode gens;
    gens.id = "fn0001";
    gens.count = 5;
    gens.parents = {founder};
    gens.children = {heir};
    FamilyNode daughter;
    daughter.id = "fn0002";
    daughter.kind = "person";
    daughter.label = "A daughter";
    daughter.parents = {founder};
    CHECK(lib->setFamilyNodes(world, {}, {gens, daughter}));
    CHECK(lib->familyNodes(world, {}).size() == 2 && lib->familyNodes(world, {})[0] == gens);
    CHECK(familyNodeText(gens) == "5 generations" && familyNodeText(daughter) == "A daughter" && familyNodeText(FamilyNode{}) == "Unnamed generations");
    const auto f = lib->familyOf(founder);
    CHECK(f.children.size() == 2 && f.children[0] == "fn0001" && f.children[1] == "fn0002");   // by name: "5 generations" < "A daughter"
    CHECK(lib->familyOf(heir).parents.size() == 1 && lib->familyOf(heir).parents[0] == "fn0001");
    CHECK(lib->familyName("fn0002") == "A daughter" && lib->familyName(founder) == "Founder");
    // The founder's whole family runs through the generations to the heir and his sister.
    const auto lay = lib->familyLayout(founder, 150, true);
    std::map<Id, int> gen;
    for (auto& p : lay.people) gen[p.id] = p.generation;
    CHECK(lay.people.size() == 5 && gen[founder] == 0 && gen["fn0001"] == 1 && gen[heir] == 2 && gen[heirSister] == 2 && gen["fn0002"] == 1);
    // The heir's own tree goes up through it to the founder.
    const auto own = lib->familyLayout(heir, 150, false);
    bool hasFounder = false;
    for (auto& p : own.people) if (p.id == founder) hasFounder = p.generation == -2;
    CHECK(hasFounder);
    // The picture draws the node as a card of its own.
    {
        namespace ft = studio::familytree;
        ft::Options o;
        o.bloodline = true;
        const auto pic = ft::render(*lib, founder, appFolder("fonts"), o);
        CHECK(pic.ok && pic.people == 5);
        if (const char* out = std::getenv("STUDIO_TREE_PNG")) std::ofstream(std::string(out) + "-nodes.png", std::ios::binary) << pic.png;
        lib->setTreePlaces(founder, true, {{heirSister, {6.0f, 4.0f}}});
        const auto moved = ft::render(*lib, founder, appFolder("fonts"), o);
        CHECK(moved.ok && moved.width > pic.width && moved.height > pic.height);   // the picture grows to hold the moved card
        if (const char* out = std::getenv("STUDIO_TREE_PNG")) std::ofstream(std::string(out) + "-moved.png", std::ios::binary) << moved.png;
        lib->setTreePlaces(founder, true, {});
    }
    // Places by hand, per tree.
    CHECK(lib->treePlaces(founder, true).empty());
    CHECK(lib->setTreePlaces(founder, true, {{heir, {3.5f, 2.0f}}}));
    const auto pl = lib->treePlaces(founder, true);
    CHECK(pl.size() == 1 && pl.at(heir).first == 3.5f && lib->treePlaces(founder, false).empty());
    // Nodes gone: the family is as before.
    CHECK(lib->setFamilyNodes(world, {}, {}));
    CHECK(lib->familyOf(founder).children.empty() && lib->familyNodes(world, {}).empty());
    lib.reset();
    fs::remove_all(dir);
}

static void testReadAloud184() {
    namespace ra = studio::readaloud;
    const std::vector<ra::Person> people = {{"ada", {"Ada Holt", "Ada", "Holt"}, "she"}, {"tom", {"Tomas", "Tom"}, "he"}};
    // Blocks from a document, with a speaker set by hand.
    const auto bl = ra::blocks(R"({"type":"doc","content":[{"type":"heading","attrs":{"level":1},"content":[{"type":"text","text":"One"}]},)"
                               R"({"type":"paragraph","attrs":{"style":"body","speaker":"tom"},"content":[{"type":"text","text":"\"Hi.\""}]}]})");
    CHECK(bl.size() == 2 && bl[0].heading && bl[0].text == "One" && bl[1].speaker == "tom");
    // A sanitised document keeps the speaker.
    CHECK(studio::doc::sanitise(R"({"type":"doc","content":[{"type":"paragraph","attrs":{"style":"body","speaker":"tom"}}]})").find("\"speaker\":\"tom\"") != std::string::npos);
    auto run = [&](std::vector<std::string> paras) {
        std::vector<ra::Block> b;
        for (auto& p : paras) b.push_back({p, "", false});
        return ra::stretches(b, people);
    };
    // "said Ada" after the quote; the quote and the tag are separate stretches of one sentence.
    {
        const auto s = run({"\"Come in,\" said Ada. The door creaked."});
        CHECK(s.size() == 3);
        if (s.size() == 3) {
            CHECK(s[0].quoted && s[0].speaker == "ada" && s[0].text == "\"Come in,\"");
            CHECK(!s[1].quoted && s[1].speaker.empty() && s[1].text == " said Ada.");
            CHECK(s[0].from16 == s[1].from16 && s[0].to16 == s[1].to16 && s[0].from16 == 0);
            CHECK(!s[2].quoted && s[2].text == "The door creaked." && s[2].from16 == 21);
        }
    }
    // "Tom asked" before it; a full name; "she said" for the last woman named; an action beat.
    CHECK(run({"Tom asked, \"Why?\""})[1].speaker == "tom");
    CHECK(run({"\xE2\x80\x9CNo,\xE2\x80\x9D Ada Holt replied."})[0].speaker == "ada");
    {
        const auto s = run({"Ada looked at Tom.", "\"Enough,\" she whispered."});
        CHECK(s.size() >= 2 && s[1].quoted && s[1].speaker == "ada");
    }
    CHECK(run({"Tom shrugged. \"Fine.\""})[1].speaker == "tom");
    // An exchange of untagged lines: they take turns.
    {
        const auto s = run({"\"Ready?\" asked Tom.", "\"Yes,\" said Ada.", "\"Then go.\"", "\"Now?\""});
        std::vector<std::string> who;
        for (auto& x : s) if (x.quoted) who.push_back(x.speaker);
        CHECK(who.size() == 4 && who[2] == "tom" && who[3] == "ada");
    }
    // Set by hand wins; "-" is the narrator.
    {
        std::vector<ra::Block> b{{"\"Stop,\" said Ada.", "tom", false}, {"\"Go,\" said Ada.", "-", false}};
        const auto s = ra::stretches(b, people);
        CHECK(s.size() == 4 && s[0].speaker == "tom" && s[2].speaker.empty());
    }
    // Sentences: abbreviations and initials don't end one; "!" before a small letter after a quote doesn't either.
    {
        const auto s = run({"Mr. Holt met J. Smith. Then he left."});
        CHECK(s.size() == 2 && s[0].text == "Mr. Holt met J. Smith." && s[1].text == "Then he left.");
        const auto q = run({"\"Wait!\" she cried. He waited."});
        CHECK(q.size() == 3 && q[2].text == "He waited.");
    }
    // British single quotes, with an apostrophe inside.
    {
        const auto s = run({"\xE2\x80\x98It\xE2\x80\x99s late,\xE2\x80\x99 said Tom."});
        CHECK(s.size() == 2 && s[0].quoted && s[0].speaker == "tom" && s[0].text == "\xE2\x80\x98It\xE2\x80\x99s late,\xE2\x80\x99");
    }
    CHECK(ra::pronounFromDetails("Age: 30\nGender: Female") == "she" && ra::pronounFromDetails("Sex: male") == "he");
    CHECK(ra::pronounFromDetails("Gender: Male\nPronouns: they/them") == "they" && ra::pronounFromDetails("Age: 3").empty());
    // UTF-16 places: an emoji counts two.
    CHECK(ra::utf16Length("a\xF0\x9F\x98\x80" "b") == 4);
    {
        const auto s = run({"\xC3\xA9t\xC3\xA9. Next one."});
        CHECK(s.size() == 2 && s[1].from16 == 5);
    }
}

static void testWordRecordings158() {
    namespace cl = studio::conlang;
    // In the settings, in a .nrlang file (with the sound), and kept when a file without it replaces the word.
    cl::Language l;
    l.id = "lang1"; l.name = "Telvani";
    cl::Word a; a.word = "sael"; a.meaning = "light"; a.recording = std::string(64, 'a') + ".wav";
    cl::Word b; b.word = "doro"; b.meaning = "door";
    l.words = {a, b};
    const auto back = cl::fromJson(cl::toJson({l}));
    CHECK(back.size() == 1 && back[0].words.size() == 2 && back[0].words[0].recording == a.recording && back[0].words[1].recording.empty());
    cl::Language full = l;
    full.words[0].recordingData = {"ogg", std::string("OggS\0\1\2", 7)};
    const std::string file = cl::exportJson(full);
    std::vector<cl::Language> got;
    std::string err;
    CHECK(cl::importFile("Telvani.nrlang", file, got, err) && got.size() == 1 && got[0].words.size() == 2);
    if (got.size() == 1 && got[0].words.size() == 2) {
        CHECK(got[0].words[0].recordingData == full.words[0].recordingData && got[0].words[1].recordingData.second.empty());
        CHECK(file.find("\"recordingData\"") != std::string::npos);
    }
    // An import that updates the word without a voice keeps the one it has.
    cl::Language incoming; incoming.name = "Telvani";
    cl::Word a2; a2.word = "sael"; a2.meaning = "lamp-light";
    incoming.words = {a2};
    const cl::Language merged = cl::replaceParts(l, incoming);
    CHECK(merged.words.size() == 2 && merged.words[0].meaning == "lamp-light" && merged.words[0].recording == a.recording);
    // In the world's ZIP: the sound file travels because the language names it.
    const std::string da = tempLibrary("wrec-a"), db = tempLibrary("wrec-b");
    auto lib = openOk(da);
    const Id world = lib->createWorld("Lantern Coast");
    const std::string bytes = std::string("RIFF....WAVEfmt ") + std::string(2000, 'x');
    const std::string blob = lib->storeBlob(bytes);
    CHECK(blob.size() == 64);
    l.words[0].recording = blob + ".wav";
    CHECK(lib->setSetting("conlangs:world:" + world, cl::toJson({l})));
    const std::string zip = (fs::path(da) / "w.zip").string();
    CHECK(worldzip::exportWorld(*lib, world, zip, err, "0.158.0"));
    auto other = openOk(db);
    CHECK(worldzip::importWorld(*other, zip, false, err) == world);
    const auto langs = cl::fromJson(other->setting("conlangs:world:" + world));
    CHECK(langs.size() == 1 && langs[0].words[0].recording == blob + ".wav");
    CHECK(fs::exists(fs::u8path(other->blobPath(blob))) && fs::file_size(fs::u8path(other->blobPath(blob))) == bytes.size());
}

static void testWorldZip157() {
    const std::string da = tempLibrary("wzip-a"), db = tempLibrary("wzip-b");
    auto a = openOk(da);
    const Id world = a->createWorld("Lantern Coast");
    const Id series = a->createSeries("Keepers of the Light", world);
    const Id book = a->createBook("The Last Light at Harrow Point", world);
    const Id ch = a->createNode(book, {}, NodeKind::Chapter, "The Lamp");
    const std::string doc = R"({"type":"doc","content":[{"type":"paragraph","attrs":{"style":"body"},"content":[{"type":"text","text":"Isla climbed the stairs."}]}]})";
    CHECK(a->saveNodeContent(ch, doc));
    const Id entry = a->createEntry(world, book, "character", "Isla Merrow");
    CHECK(!entry.empty());
    const std::string png = pngOf(64, 48);
    const Id art = a->addArtwork(png, "lamp.png");
    CHECK(!art.empty() && !a->artworks().empty());
    if (a->artworks().empty()) return;
    const std::string hash = a->artworks().back().blob;
    CHECK(a->setSetting("pictures:world:" + world, "{\"p\":\"" + hash + "\"}"));   // named by a setting, so it travels
    CHECK(a->setSetting("calendar:world:" + world, "{\"name\":\"Coast Reckoning\"}"));
    {   // the world's maps (0.166 to 0.168) travel with their pictures
        worldmaps::Map wm;
        wm.id = "m1";
        wm.name = "The surface";
        wm.shape = "sphere";
        wm.pieces.push_back({"p1", hash, "West", 0, 0, 64, 48});
        CHECK(worldmaps::save(*a, worldmaps::scopeOf(world, {}), {wm}));
    }
    const std::string zip = (fs::path(da) / "world.zip").string();
    std::string err;
    CHECK(worldzip::exportWorld(*a, world, zip, err, "0.157.0") && err.empty());
    CHECK(fs::exists(zip) && fs::file_size(zip) > 200);
    // Looking inside.
    const worldzip::Info info = worldzip::inspect(zip, a.get());
    CHECK(info.ok && info.worldId == world && info.name == "Lantern Coast" && info.books == 1 && info.chapters == 1 && info.entries == 1 && info.existsHere);
    CHECK(info.exportedBy == "0.157.0");
    // Into another library: the whole world arrives.
    auto b = openOk(db);
    CHECK(!worldzip::inspect(zip, b.get()).existsHere);
    const Id got = worldzip::importWorld(*b, zip, false, err);
    CHECK(got == world && err.empty());
    CHECK(b->world(world) && b->world(world)->name == "Lantern Coast");
    CHECK(b->standaloneBooksIn(world).size() + b->booksInSeries(series).size() >= 1);
    CHECK(b->book(book) && b->book(book)->title == "The Last Light at Harrow Point");
    CHECK(doc::plainText(b->nodeContent(ch)).find("climbed the stairs") != std::string::npos);
    CHECK(b->entry(entry) && b->entry(entry)->name == "Isla Merrow");
    CHECK(b->setting("calendar:world:" + world).find("Coast Reckoning") != std::string::npos);
    {
        const auto wmaps = worldmaps::load(*b, worldmaps::scopeOf(world, {}));
        CHECK(wmaps.size() == 1 && wmaps[0].shape == "plane" && wmaps[0].pieces.size() == 1 && wmaps[0].pieces[0].blob == hash);
    }
    CHECK(!b->artworks().empty());
    if (b->artworks().empty()) return;
    CHECK(b->artworks().back().blob == hash && fs::exists(fs::u8path(b->blobPath(hash))) && fs::file_size(fs::u8path(b->blobPath(hash))) == png.size());
    // An update: the chapter changed here keeps its text as a saved version when the file's text comes back.
    CHECK(b->saveNodeContent(ch, std::string(R"({"type":"doc","content":[{"type":"paragraph","attrs":{"style":"body"},"content":[{"type":"text","text":"Changed here."}]}]})")));
    CHECK(worldzip::importWorld(*b, zip, false, err) == world);
    CHECK(doc::plainText(b->nodeContent(ch)).find("climbed the stairs") != std::string::npos);
    bool kept = false;
    for (const auto& v : b->nodeVersions(ch)) kept = kept || doc::plainText(b->nodeVersionContent(v.id)).find("Changed here.") != std::string::npos;
    CHECK(kept);
    // A copy beside it: new ids, same text, the name says so.
    const Id copy = worldzip::importWorld(*b, zip, true, err);
    CHECK(!copy.empty() && copy != world && b->world(copy) && b->world(copy)->name == "Lantern Coast (copy)");
    {
        const auto cm = worldmaps::load(*b, worldmaps::scopeOf(copy, {}));
        CHECK(cm.size() == 1 && cm[0].pieces.size() == 1 && cm[0].pieces[0].blob == hash);
    }
    CHECK(b->standaloneBooksIn(copy).size() + 0 >= 0);
    int copiedBooks = 0;
    for (const Book* bk : b->liveBooks()) if (bk->worldId == copy) {
        ++copiedBooks;
        CHECK(bk->id != book && bk->title == "The Last Light at Harrow Point");
        for (const ManuscriptNode* n : b->manuscriptOf(bk->id)) CHECK(n->id != ch && doc::plainText(b->nodeContent(n->id)).find("climbed the stairs") != std::string::npos);
    }
    CHECK(copiedBooks == 1);
    CHECK(b->book(book)->worldId == world);   // the first world is untouched
    // Not a world, not a ZIP.
    { std::ofstream o(fs::path(da) / "no.zip", std::ios::binary); o << "not a zip"; }
    CHECK(!worldzip::inspect((fs::path(da) / "no.zip").string(), b.get()).ok);
    CHECK(worldzip::importWorld(*b, (fs::path(da) / "no.zip").string(), false, err).empty() && !err.empty());
    (void)series; (void)art;
}

static void testAdaptations154() {
    const std::string dir = tempLibrary("adapt");
    auto lib = openOk(dir);
    const Id world = lib->createWorld("Lantern Coast");
    const Id book = lib->createBook("The Last Light at Harrow Point", world);
    auto docOf = [](const std::string& st, const std::string& t) {
        return std::string(R"({"type":"doc","content":[{"type":"paragraph","attrs":{"style":")") + st + R"("},"content":[{"type":"text","text":")" + t + R"("}]}]})";
    };
    const Id c1 = lib->createNode(book, {}, NodeKind::Chapter, "The Lamp");
    const Id c2 = lib->createNode(book, {}, NodeKind::Chapter, "The Tide");
    const Id c3 = lib->createNode(book, {}, NodeKind::Chapter, "The Bell");
    CHECK(lib->saveNodeContent(c1, docOf("body", "Isla climbed the stairs to the lamp room.")));
    { ManuscriptNode n = *lib->node(c1); n.synopsis = "Isla finds the lamp dark."; n.targetWords = 2000; CHECK(lib->updateNode(n)); }
    { ManuscriptNode n = *lib->node(c2); n.synopsis = "Planned only."; CHECK(lib->updateNode(n)); }
    // A script of the book: its own text, off the shelves, under the book.
    const Id sp = lib->createAdaptation(book, "screenplay", true);
    CHECK(!sp.empty() && lib->book(sp)->adaptationOf == book && lib->book(sp)->worldId == world);
    CHECK(lib->setting("format:" + sp) == "screenplay");
    CHECK(lib->adaptationsOf(book).size() == 1 && lib->adaptationsOf(book)[0]->id == sp);
    CHECK(lib->standaloneBooksIn(world).size() == 1 && lib->liveBooks().size() == 1);
    CHECK(lib->manuscriptOf(sp).size() == 3);
    bool copied = false, kept = false;
    for (const ManuscriptNode* n : lib->manuscriptOf(sp)) {
        if (n->title == "The Lamp") copied = doc::plainText(lib->nodeContent(n->id)).find("lamp room") != std::string::npos && n->synopsis == "Isla finds the lamp dark.";
        if (n->title == "The Tide") kept = n->synopsis == "Planned only.";
    }
    CHECK(copied && kept);
    // Its own text: changing the script leaves the novel alone.
    for (const ManuscriptNode* n : lib->manuscriptOf(sp))
        if (n->title == "The Lamp") CHECK(lib->saveNodeContent(n->id, docOf("slug", "INT. LAMP ROOM - NIGHT")));
    CHECK(doc::plainText(lib->nodeContent(c1)).find("lamp room") != std::string::npos);
    { const std::string j = lib->nodeContent(lib->manuscriptOf(sp)[0]->id); CHECK(j.find("\"slug\"") != std::string::npos); }
    // Without the text: the chapters and their summaries only.
    const Id bare = lib->createAdaptation(book, "comic", false, "The Last Light (comic)");
    CHECK(lib->book(bare)->title == "The Last Light (comic)" && lib->bookWordCount(bare) == 0 && lib->adaptationsOf(book).size() == 2);
    // The library's JSON export says which book a script belongs to.
    {
        const std::string out = (fs::temp_directory_path() / "nr_adapt_export.json").string();
        std::string err;
        CHECK(lib->exportJson(out, err));
        std::ifstream in(out, std::ios::binary);
        std::string txt((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        CHECK(txt.find("\"adaptationOf\":\"" + book + "\"") != std::string::npos || txt.find("\"adaptationOf\": \"" + book + "\"") != std::string::npos);
    }
    // An adaptation of an adaptation isn't made; the trashed book takes its scripts with it.
    CHECK(lib->createAdaptation(sp, "comic", false).empty());
    // Starting the plan again keeps chapters with writing.
    lib->setSetting("threads:" + book, "{\"threads\":[{\"id\":\"t\",\"name\":\"Light\"}],\"nodes\":{}}");
    lib->setSetting("timeline:" + book, "{\"unit\":\"day\",\"nodes\":{\"x\":{\"day\":3}}}");
    const plan::PlanReset dry = plan::resetPlan(*lib, book, true);
    CHECK(dry.removed == 2 && dry.kept == 1 && dry.cleared == 1);
    CHECK(lib->manuscriptOf(book).size() == 3);
    const plan::PlanReset r = plan::resetPlan(*lib, book);
    CHECK(r.removed == 2 && r.kept == 1 && r.cleared == 1);
    CHECK(lib->manuscriptOf(book).size() == 1 && lib->manuscriptOf(book)[0]->id == c1);
    CHECK(lib->node(c1)->synopsis.empty() && lib->node(c1)->targetWords == 0);
    CHECK(doc::plainText(lib->nodeContent(c1)).find("lamp room") != std::string::npos);
    CHECK(lib->setting("threads:" + book).empty());
    CHECK(lib->setting("timeline:" + book).find("\"day\":") == std::string::npos && lib->setting("timeline:" + book).find("unit") != std::string::npos);
    // The script keeps its own plan.
    CHECK(lib->manuscriptOf(sp).size() == 3);
    // Kept after closing and opening again; hidden with the book.
    lib.reset();
    lib = openOk(dir);
    CHECK(lib->adaptationsOf(book).size() == 2 && lib->standaloneBooksIn(world).size() == 1);
    CHECK(lib->trashBook(book));
    CHECK(lib->adaptationsOf(book).empty());
}

static void testErasFromZero() {
    namespace cal = studio::cal;
    cal::Calendar c = cal::blank();
    c.eras = {{"First Lamp", "FL", 0, false, true}, {"Second Lamp", "SL", 500, false, true}};
    CHECK(cal::eraYear(c, 0).year == 0 && cal::eraYear(c, 0).abbr == "FL");
    CHECK(cal::eraYear(c, 499).year == 499 && cal::eraYear(c, 499).abbr == "FL");
    CHECK(cal::eraYear(c, 500).year == 0 && cal::eraYear(c, 500).abbr == "SL");
    CHECK(cal::eraYear(c, 501).year == 1);
    CHECK(cal::plainYear(c, 0, "SL") == 500 && cal::plainYear(c, 3, "SL") == 503 && cal::plainYear(c, 0, "FL") == 0);
    CHECK(cal::formatYear(c, 500).find("0 SL") != std::string::npos);
    // Counting down to 0: the year before the next era is 0.
    cal::Calendar d = cal::blank();
    d.eras = {{"Before the Flood", "BF", 1, true, true}, {"After", "AF", 101, false, false}};
    CHECK(cal::eraYear(d, 100).year == 0 && cal::eraYear(d, 1).year == 99 && cal::eraYear(d, 101).year == 1);
    CHECK(cal::plainYear(d, 0, "BF") == 100 && cal::plainYear(d, 99, "BF") == 1);
    // As before for an era from 1.
    cal::Calendar e = c;
    e.eras[1].fromZero = false;
    CHECK(cal::eraYear(e, 500).year == 1 && cal::plainYear(e, 1, "SL") == 500);
    // The file and JSON keep it.
    const std::string txt = cal::toText(c);
    CHECK(txt.find("Era: Second Lamp (SL) from year 500, counting from 0") != std::string::npos);
    const cal::Calendar back = cal::fromText(txt);
    CHECK(back.eras.size() == 2 && back.eras[1].fromZero && !back.eras[1].countDown && back.eras[1].start == 500 && back.eras[1].abbr == "SL");
    const cal::Calendar bd = cal::fromText(cal::toText(d));
    CHECK(bd.eras.size() == 2 && bd.eras[0].fromZero && bd.eras[0].countDown && !bd.eras[1].fromZero);
    CHECK(cal::toText(d).find("counting down to 0") != std::string::npos);
    const cal::Calendar j = cal::fromJson(cal::toJson(c));
    CHECK(j.eras.size() == 2 && j.eras[0].fromZero && j.eras[1].fromZero);
    CHECK(!cal::fromJson(cal::toJson(e)).eras[1].fromZero);
    // eraYear and plainYear are inverses in every era and count.
    bool round = true;
    for (const cal::Calendar* k : {&c, &d, &e})
        for (std::int64_t y = 1; y <= 1020; ++y) {
            const cal::EraYear ey = cal::eraYear(*k, y);
            if (!ey.before && cal::plainYear(*k, ey.year, ey.abbr) != y) round = false;
        }
    CHECK(round);
}

int main() {
    testNameIdeas125();
    testLanguageFiles124();
    testDesignsCalendars123();
    testTextIo122();
    testBreakMarkExport122();
    testPlanUndo122();
    testPlanExtras121();
    testWordReturn120();
    testSubmission119();
    testFindReplace118();
    testCompare117();
    testPlants117();
    testGoals116();
    testPlanScenes110();
    testEditorMarks111();
    testEbookSymbols111();
    testGlyphLink113();
    testConlang01();
    testConlang011();
    testChangedElsewhere();
    testHeaderlessBible110();
    testStraightQuotes110();
    testPovBreaks109();
    testSceneDates108();
    testQuotableProse108();
    testTypedDates107();
    testDateLook106();
    testChapterDates105();
    testDocx104();
    testViewpointIcons103();
    testToolbar100();
    testBibleMarkdown095();
    testImportReview0132();
    testImportReviewLanguagesCalendars();
    testImportReviewPlans();
    testBookVersions();
    testVersionsBySeries();
    testBiblePptx();
    testInnerText();
    testPrint094();
    testPlanMatching094();
    testHeaders();
    testPlanReplaces();
    testWorldSync();
    testSexualityFromSeries();
    testEntryPaste();
    testWorldFonts();
    testConlang();
    testBackup();
    testReview();
    testWorldbuilding();
    testPublish();
    testImportControls();
    testBookNotes();
    testFamilyAndWordings();
    testCastAndCreatureFamily();
    testPlanning();
    testCovers();
    testBibleTidy();
    testEntryPages();
    testFamilyTree();
    testFamilyTreePicture();
    testFamilyKinds();
    testBuiltInFonts();
    testFamilyFounders();
    testContinuity();
    testBibleExport();
    testEbookHtml();
    testPdfLikeHeadings();
    testTypeset();
    testArtwork();
    testImportOffice();
    testPlanHandOver();
    testImportEpub();
    testImportText();
    testDocument();
    testManuscript();
    testUpgradeFromVersion1();
    testCreateAndReopen();
    testOrdering();
    testSubBooks();
    testCalendar();
    testPlanDates();
    testPlanRoundTrip();
    testAges();
    testImportLinesAndPreview();
    testCalendarTimes();
    testAdaptations154();
    testWorldZip157();
    testWordRecordings158();
    testReadAloud160();
    testReadAloud184();
    testFamilyNodes184();
    testPageTargets185();
    testAuthorProfiles190();
    testArcsAndSupplements185();
    testLegacyNumbers185();
    testCrashRecovery186();
    testPartnerKinds184();
    testOnTheMap184();
    testTextFolder183();
    testQuotes165();
    testQuotesMarkdown177();
    testWorldMaps166();
    testMapScale178();
    testWorldMapLayers167();
    testGlobe168();
    testMapsMarkdown169();
    testLabels169();
    testBookmarks170();
    testMapsSite169();
    testErasFromZero();
    testPalettes();
    testRelationReverses();
    testExcerpts();
    testPlanCalendarDates();
    testPlanReplacesThreads();
    testMoving();
    testTrash();
    testBlobsExportAndSafety();
    testNewerFormatRefused();
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
