// Writing Studio 0.116: goals with a deadline, the writing heatmap, and the revision checklist per chapter. Portable,
// unit-tested sums; the app shows them in Review › Goals and Review › Revision.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace studio::goals {

// ---------------------------------------------------------------- days ("YYYY-MM-DD", as Library::localDay)

bool validDay(const std::string& day);
std::string addDays(const std::string& day, int n);
int daysBetween(const std::string& from, const std::string& to);   // to - from
int weekday(const std::string& day);                                // 0 Monday .. 6 Sunday
// A date typed by the writer: "2027-03-31", "31/03/2027", "31 March 2027", "March 31 2027", "31 Mar" (this year, or
// next if that's already past `today`). False when it isn't one.
bool parseDay(const std::string& text, const std::string& today, std::string& out);
std::string dayWords(const std::string& day);   // "31 March 2027"

// ---------------------------------------------------------------- a goal with a deadline

// A book's target words by a date. `written` is the book's words written per day (Library::wordsWritten).
struct Deadline {
    bool set = false;            // a target and a date are both there
    bool done = false;           // the target is reached
    bool passed = false;         // the date has gone by without it
    std::int64_t target = 0, words = 0, left = 0;
    int daysLeft = 0;            // counting today
    std::int64_t perDay = 0;     // words a day needed from today (rounded up)
    double recentPerDay = 0;     // the last 14 days' average (days written or not)
    bool onTrack = false;        // recent pace meets what's needed
    std::string projected;       // the day it would be reached at the recent pace ("" if never at this pace)
};
Deadline plan(std::int64_t words, std::int64_t target, const std::string& today, const std::string& by,
              const std::map<std::string, std::int64_t>& written);

// ---------------------------------------------------------------- the heatmap

// A year of days (whole weeks, Monday first, ending with this week), each with its words and a shade 0..4 (0 none;
// 1 to 4 by quarters of the days written, so a few huge days don't wash the rest out).
struct HeatDay {
    std::string day;
    std::int64_t words = 0;
    int level = 0;
    bool future = false;   // after today, in this week
};
struct Heat {
    std::vector<HeatDay> days;   // weeks × 7, oldest first
    int weeks = 0;
    int daysWritten = 0;
    std::int64_t total = 0, best = 0;
    std::string bestDay;
    int longestStreak = 0, currentStreak = 0;
};
Heat heat(const std::map<std::string, std::int64_t>& written, const std::string& today, int weeks = 53);

// ---------------------------------------------------------------- the revision checklist

struct Item {
    std::string id, text;
};
std::vector<Item> suggestedList();
std::vector<Item> parseList(const std::string& json);   // empty for none or not a list
std::string listJson(const std::vector<Item>& items);
std::string newItemId(const std::vector<Item>& items);
std::set<std::string> parseTicks(const std::string& json);
std::string ticksJson(const std::set<std::string>& ticks);
// How many of the list's items are ticked (ticks for items no longer on the list don't count).
int ticked(const std::vector<Item>& items, const std::set<std::string>& ticks);

}  // namespace studio::goals
