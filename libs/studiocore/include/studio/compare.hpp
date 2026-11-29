// Writing Studio 0.117: two characters (or any two entries) side by side. Their details ("Label: value" lines) line up by
// label, in the order the first has them and then the second's others, each row saying whether the two agree.
#pragma once

#include <string>
#include <vector>

namespace studio::compare {

struct Row {
    std::string label, a, b;
    bool same = false;   // both have it and it says the same (case and spacing aside)
};
// "Hair: brown" lines, in order (blank lines and lines without a label left out; a label twice keeps the first).
std::vector<std::pair<std::string, std::string>> detailLines(const std::string& details);
std::vector<Row> details(const std::string& a, const std::string& b, bool skipEmpty = true);

}  // namespace studio::compare
