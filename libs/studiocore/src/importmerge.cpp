#include "studio/importmerge.hpp"

#include <cctype>
#include <cstdio>
#include <ctime>
#include <set>

namespace studio::merge {

std::string stamp(Time t) {
    std::time_t tt = (std::time_t)t;
    std::tm g{};
#ifdef _WIN32
    gmtime_s(&g, &tt);
#else
    gmtime_r(&tt, &g);
#endif
    char b[40];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d %02d:%02d UTC", g.tm_year + 1900, g.tm_mon + 1, g.tm_mday, g.tm_hour, g.tm_min);
    return b;
}

std::string exportedLine(Time t) { return "Exported: " + stamp(t); }

namespace {
// Days from 1970-01-01 to a date (proleptic Gregorian), so no time zone gets in the way.
long long daysFromCivil(int y, unsigned m, unsigned d) {
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}
std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
}  // namespace

Time exportedAt(const std::string& text) {
    size_t at = 0;
    for (int line = 0; line < 40 && at < text.size(); ++line) {
        size_t nl = text.find('\n', at);
        if (nl == std::string::npos) nl = text.size();
        const std::string l = lower(text.substr(at, nl - at));
        at = nl + 1;
        size_t p = l.find("exported");
        while (p != std::string::npos) {
            size_t q = p + 8;
            while (q < l.size() && (l[q] == ':' || l[q] == ' ' || l[q] == '\t')) ++q;
            int y = 0, mo = 0, d = 0, h = 0, mi = 0;
            if (std::sscanf(l.c_str() + q, "%4d-%2d-%2d %2d:%2d", &y, &mo, &d, &h, &mi) >= 3 && y > 1970 && mo >= 1 && mo <= 12 && d >= 1 && d <= 31)
                return (Time)(daysFromCivil(y, (unsigned)mo, (unsigned)d) * 86400 + h * 3600 + mi * 60);
            p = l.find("exported", p + 8);
        }
    }
    return 0;
}

static std::set<std::string> words(const std::string& t) {
    std::set<std::string> out;
    std::string cur;
    for (char ch : t + " ") {
        const unsigned char c = (unsigned char)ch;
        if (std::isalnum(c) || c >= 0x80) cur += (char)std::tolower(c);
        else {
            if (cur.size() >= 3) out.insert(cur);
            cur.clear();
        }
    }
    return out;
}

double similarity(const std::string& a, const std::string& b) {
    const auto x = words(a), y = words(b);
    if (x.empty() || y.empty()) return 0;
    size_t both = 0;
    for (const auto& w : x) both += y.count(w);
    return (double)both / (double)(x.size() + y.size() - both);
}

int wordCount(const std::string& text) { return (int)words(text).size(); }

std::string nameKey(const std::string& n) {
    std::string out;
    bool sp = false;
    for (size_t i = 0; i < n.size(); ++i) {
        if (n.compare(i, 3, "\xE2\x80\x99") == 0 || n.compare(i, 3, "\xE2\x80\x98") == 0) { out += '\''; i += 2; sp = false; continue; }
        const unsigned char c = (unsigned char)n[i];
        if (c == ' ' || c == '\t') { if (!sp && !out.empty()) out += ' '; sp = true; continue; }
        out += (char)std::tolower(c);
        sp = false;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

}  // namespace studio::merge
