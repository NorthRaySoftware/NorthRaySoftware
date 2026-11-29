// Writing Studio 0.116: goals with a deadline, the writing heatmap and the revision checklist (studio/goals.hpp).
#include "studio/goals.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace studio::goals {

namespace {

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm), and back.
long long toDays(int y, int m, int d) {
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}
void fromDays(long long z, int& y, int& m, int& d) {
    z += 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    d = (int)(doy - (153 * mp + 2) / 5 + 1);
    m = (int)(mp < 10 ? mp + 3 : mp - 9);
    y = (int)(yoe + era * 400 + (m <= 2));
}
int monthDays(int y, int m) {
    static const int n[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : n[m - 1];
}
bool split(const std::string& day, int& y, int& m, int& d) {
    if (day.size() != 10 || day[4] != '-' || day[7] != '-') return false;
    for (int i : {0, 1, 2, 3, 5, 6, 8, 9})
        if (!std::isdigit((unsigned char)day[(size_t)i])) return false;
    y = std::stoi(day.substr(0, 4)), m = std::stoi(day.substr(5, 2)), d = std::stoi(day.substr(8, 2));
    return y >= 1900 && y <= 3000 && m >= 1 && m <= 12 && d >= 1 && d <= monthDays(y, m);
}
std::string join(int y, int m, int d) {
    char b[16];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d", y, m, d);
    return b;
}
const char* kMonths[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
int monthNamed(std::string w) {   // "mar", "March", "sept": a month's name or the start of one (three letters or more)
    for (auto& c : w) c = (char)std::tolower((unsigned char)c);
    if (w.size() < 3) return 0;
    for (int i = 0; i < 12; ++i) {
        std::string n = kMonths[i];
        for (auto& c : n) c = (char)std::tolower((unsigned char)c);
        if (n.rfind(w, 0) == 0) return i + 1;
    }
    return 0;
}

}  // namespace

bool validDay(const std::string& day) {
    int y, m, d;
    return split(day, y, m, d);
}

std::string addDays(const std::string& day, int n) {
    int y, m, d;
    if (!split(day, y, m, d)) return day;
    fromDays(toDays(y, m, d) + n, y, m, d);
    return join(y, m, d);
}

int daysBetween(const std::string& from, const std::string& to) {
    int y1, m1, d1, y2, m2, d2;
    if (!split(from, y1, m1, d1) || !split(to, y2, m2, d2)) return 0;
    return (int)(toDays(y2, m2, d2) - toDays(y1, m1, d1));
}

int weekday(const std::string& day) {
    int y, m, d;
    if (!split(day, y, m, d)) return 0;
    const long long z = toDays(y, m, d);   // 1970-01-01 was a Thursday (3)
    return (int)(((z % 7) + 7 + 3) % 7);
}

bool parseDay(const std::string& textIn, const std::string& today, std::string& out) {
    // Words and numbers, whatever separates them.
    std::vector<std::string> parts;
    std::string cur;
    for (char c : textIn) {
        if (std::isalnum((unsigned char)c)) cur += c;
        else if (!cur.empty()) parts.push_back(cur), cur.clear();
    }
    if (!cur.empty()) parts.push_back(cur);
    auto isNum = [](const std::string& s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit((unsigned char)c); }); };
    int ty = 0, tm = 0, td = 0;
    split(today, ty, tm, td);
    int y = 0, m = 0, d = 0;
    if (parts.size() == 3 && isNum(parts[0]) && isNum(parts[1]) && isNum(parts[2])) {
        if (parts[0].size() == 4) y = std::stoi(parts[0]), m = std::stoi(parts[1]), d = std::stoi(parts[2]);   // 2027-03-31
        else d = std::stoi(parts[0]), m = std::stoi(parts[1]), y = std::stoi(parts[2]);                       // 31/03/2027 (day first)
        if (y < 100 && parts[2].size() <= 2) y += 2000;
    } else if (parts.size() >= 2 && parts.size() <= 3) {
        // "31 March 2027", "March 31 2027", "31 Mar", "Mar 31".
        int num1 = 0, num2 = 0, month = 0, nums = 0;
        for (auto& p : parts) {
            if (isNum(p)) (nums++ == 0 ? num1 : num2) = std::stoi(p);
            else if (!month) month = monthNamed(p);
            else return false;
        }
        if (!month || nums < 1) return false;
        m = month;
        d = num1;
        if (nums == 2) y = num2;
        if (y && y < 100) y += 2000;
        if (!y) {   // no year: this year, or next if that day is already gone
            y = ty ? ty : 2026;
            if (d >= 1 && d <= monthDays(y, m) && today.size() == 10 && join(y, m, d) < today) ++y;
        }
    } else {
        return false;
    }
    if (m < 1 || m > 12 || y < 1900 || y > 3000 || d < 1 || d > monthDays(y, m)) return false;
    out = join(y, m, d);
    return true;
}

std::string dayWords(const std::string& day) {
    int y, m, d;
    if (!split(day, y, m, d)) return day;
    return std::to_string(d) + " " + kMonths[m - 1] + " " + std::to_string(y);
}

Deadline plan(std::int64_t words, std::int64_t target, const std::string& today, const std::string& by,
              const std::map<std::string, std::int64_t>& written) {
    Deadline p;
    p.target = target;
    p.words = words;
    if (target <= 0 || !validDay(by) || !validDay(today)) return p;
    p.set = true;
    p.left = std::max<std::int64_t>(0, target - words);
    p.done = p.left == 0;
    p.daysLeft = daysBetween(today, by) + 1;   // today counts
    p.passed = !p.done && p.daysLeft <= 0;
    std::int64_t recent = 0;
    for (int i = 0; i < 14; ++i)
        if (auto it = written.find(addDays(today, -i)); it != written.end()) recent += std::max<std::int64_t>(0, it->second);
    p.recentPerDay = recent / 14.0;
    if (p.done) {
        p.onTrack = true;
        return p;
    }
    if (p.daysLeft > 0) p.perDay = (p.left + p.daysLeft - 1) / p.daysLeft;
    p.onTrack = p.daysLeft > 0 && p.recentPerDay + 1e-9 >= (double)p.perDay;
    if (p.recentPerDay > 0) {
        const int need = (int)std::ceil((double)p.left / p.recentPerDay);
        if (need < 365 * 20) p.projected = addDays(today, need - 1);
    }
    return p;
}

Heat heat(const std::map<std::string, std::int64_t>& written, const std::string& today, int weeks) {
    Heat h;
    if (!validDay(today) || weeks < 1) return h;
    h.weeks = weeks;
    // From the Monday `weeks - 1` weeks before this week's Monday, to this week's Sunday.
    const std::string monday = addDays(today, -weekday(today));
    const std::string first = addDays(monday, -7 * (weeks - 1));
    std::vector<std::int64_t> nonzero;
    for (int i = 0; i < weeks * 7; ++i) {
        HeatDay d;
        d.day = addDays(first, i);
        d.future = d.day > today;
        if (!d.future)
            if (auto it = written.find(d.day); it != written.end()) d.words = std::max<std::int64_t>(0, it->second);
        if (d.words > 0) {
            nonzero.push_back(d.words);
            ++h.daysWritten;
            h.total += d.words;
            if (d.words > h.best) h.best = d.words, h.bestDay = d.day;
        }
        h.days.push_back(d);
    }
    // Shades by quarters of the days written.
    std::sort(nonzero.begin(), nonzero.end());
    auto q = [&](double f) { return nonzero.empty() ? 0 : nonzero[(size_t)std::min<double>((double)nonzero.size() - 1, std::floor(f * (double)nonzero.size()))]; };
    const std::int64_t q1 = q(0.25), q2 = q(0.5), q3 = q(0.75);
    for (auto& d : h.days) {
        if (d.words <= 0) continue;
        d.level = d.words > q3 ? 4 : d.words > q2 ? 3 : d.words > q1 ? 2 : 1;
    }
    // Streaks: the longest in the year shown, and the one running now (to today, or yesterday if today's still empty).
    int run = 0;
    for (auto& d : h.days) {
        if (d.future) break;
        run = d.words > 0 ? run + 1 : 0;
        h.longestStreak = std::max(h.longestStreak, run);
    }
    auto has = [&](const std::string& day) {
        auto it = written.find(day);
        return it != written.end() && it->second > 0;
    };
    std::string d = has(today) ? today : addDays(today, -1);
    while (has(d) && h.currentStreak < 4000) ++h.currentStreak, d = addDays(d, -1);
    return h;
}

std::vector<Item> suggestedList() {
    return {{"opening", "The opening pulls the reader in"},
            {"viewpoint", "One viewpoint, held steadily"},
            {"goal", "Every scene has a goal and a change"},
            {"dialogue", "Dialogue: tags, voices, nothing said twice"},
            {"continuity", "Continuity: names, places, times, details"},
            {"pacing", "Pacing: nothing drags, nothing rushed"},
            {"ending", "The ending pulls into the next chapter"},
            {"polish", "Spelling, repeated words, typos"}};
}

std::vector<Item> parseList(const std::string& text) {
    std::vector<Item> out;
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_array()) return out;
    std::set<std::string> ids;
    for (auto& e : j) {
        if (!e.is_object()) continue;
        Item i{e.value("id", ""), e.value("text", "")};
        if (i.id.empty() || i.text.empty() || i.id.size() > 40 || i.text.size() > 300 || !ids.insert(i.id).second) continue;
        out.push_back(i);
        if (out.size() >= 40) break;
    }
    return out;
}

std::string listJson(const std::vector<Item>& items) {
    nlohmann::json j = nlohmann::json::array();
    for (auto& i : items) j.push_back({{"id", i.id}, {"text", i.text}});
    return j.dump();
}

std::string newItemId(const std::vector<Item>& items) {
    for (int n = 1;; ++n) {
        const std::string id = "i" + std::to_string(n);
        if (std::none_of(items.begin(), items.end(), [&](const Item& i) { return i.id == id; })) return id;
    }
}

std::set<std::string> parseTicks(const std::string& text) {
    std::set<std::string> out;
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_array()) return out;
    for (auto& e : j)
        if (e.is_string() && e.get<std::string>().size() <= 40) out.insert(e.get<std::string>());
    return out;
}

std::string ticksJson(const std::set<std::string>& ticks) {
    nlohmann::json j = nlohmann::json::array();
    for (auto& t : ticks) j.push_back(t);
    return j.dump();
}

int ticked(const std::vector<Item>& items, const std::set<std::string>& ticks) {
    int n = 0;
    for (auto& i : items) n += ticks.count(i.id) ? 1 : 0;
    return n;
}

}  // namespace studio::goals
