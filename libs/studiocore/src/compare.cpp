// Writing Studio 0.117: two entries side by side (studio/compare.hpp).
#include "studio/compare.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace studio::compare {

namespace {
std::string trim(const std::string& s) {
    std::size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}
std::string fold(const std::string& s) {
    std::string out;
    bool space = false;
    for (char c : trim(s)) {
        if (std::isspace((unsigned char)c)) { space = true; continue; }
        if (space && !out.empty()) out += ' ';
        space = false;
        out += (char)std::tolower((unsigned char)c);
    }
    return out;
}
}  // namespace

std::vector<std::pair<std::string, std::string>> detailLines(const std::string& details) {
    std::vector<std::pair<std::string, std::string>> out;
    std::set<std::string> seen;
    std::size_t i = 0;
    while (i <= details.size()) {
        std::size_t e = details.find('\n', i);
        if (e == std::string::npos) e = details.size();
        const std::string line = details.substr(i, e - i);
        i = e + 1;
        const std::size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        const std::string label = trim(line.substr(0, colon)), value = trim(line.substr(colon + 1));
        if (label.empty() || label.size() > 60 || !seen.insert(fold(label)).second) continue;
        out.push_back({label, value});
        if (e == details.size()) break;
    }
    return out;
}

std::vector<Row> details(const std::string& a, const std::string& b, bool skipEmpty) {
    const auto la = detailLines(a), lb = detailLines(b);
    std::vector<Row> out;
    std::set<std::string> done;
    auto valueIn = [](const std::vector<std::pair<std::string, std::string>>& l, const std::string& key) {
        for (auto& [k, v] : l)
            if (fold(k) == key) return v;
        return std::string();
    };
    auto add = [&](const std::string& label) {
        const std::string key = fold(label);
        if (!done.insert(key).second) return;
        Row r{label, valueIn(la, key), valueIn(lb, key)};
        if (skipEmpty && r.a.empty() && r.b.empty()) return;
        r.same = !r.a.empty() && fold(r.a) == fold(r.b);
        out.push_back(r);
    };
    for (auto& [k, v] : la) add(k);
    for (auto& [k, v] : lb) add(k);
    return out;
}

}  // namespace studio::compare
