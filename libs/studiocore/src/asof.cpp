#include "studio/asof.hpp"

#include "studio/importmerge.hpp"

#include <algorithm>

namespace studio::asof {

namespace {
int indexOf(const std::vector<Id>& order, const Id& b) {
    for (size_t i = 0; i < order.size(); ++i) if (order[i] == b) return (int)i;
    return -1;
}
std::string trimmed(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}
// "Label: value" lines in order; other lines keep their place with no label.
struct Line { std::string label, value, raw; };
std::vector<Line> detailLines(const std::string& text) {
    std::vector<Line> out;
    size_t at = 0;
    while (at <= text.size()) {
        size_t nl = text.find('\n', at);
        if (nl == std::string::npos) nl = text.size();
        std::string l = text.substr(at, nl - at);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        at = nl + 1;
        const size_t c = l.find(':');
        if (c != std::string::npos && c > 0) out.push_back({trimmed(l.substr(0, c)), trimmed(l.substr(c + 1)), l});
        else if (!trimmed(l).empty()) out.push_back({{}, {}, l});
        if (nl == text.size()) break;
    }
    return out;
}
std::string joinLines(const std::vector<Line>& v) {
    std::string t;
    for (const Line& l : v) t += (t.empty() ? "" : "\n") + (l.label.empty() ? l.raw : l.label + ": " + l.value);
    return t;
}
std::string apply(const std::string& part, const std::string& now, const Entry::Version& v) {
    if (part == "details") {
        auto lines = detailLines(now);
        for (const Line& n : detailLines(v.text)) {
            if (n.label.empty()) { lines.push_back(n); continue; }
            auto it = std::find_if(lines.begin(), lines.end(), [&](const Line& l) { return merge::nameKey(l.label) == merge::nameKey(n.label); });
            if (it == lines.end()) lines.push_back(n);
            else if (v.replaces || it->value.empty()) it->value = n.value;
            else if (!n.value.empty()) it->value += "; " + n.value;
        }
        return joinLines(lines);
    }
    if (v.replaces) return v.text;
    if (trimmed(now).empty()) return v.text;
    if (trimmed(v.text).empty()) return now;
    return now + "\n\n" + v.text;
}
}  // namespace

std::string partIn(const Entry& e, const std::string& part, const std::string& general, const Id& book, const std::vector<Id>& order) {
    if (book.empty()) return general;
    const int k = indexOf(order, book);
    // The versions that apply, in reading order; at one book, "from" before "only".
    std::vector<const Entry::Version*> on;
    for (const auto& v : e.versions) {
        if (v.part != part) continue;
        const int i = indexOf(order, v.book);
        if (v.only ? v.book == book : (i >= 0 && k >= 0 && i <= k)) on.push_back(&v);
    }
    std::stable_sort(on.begin(), on.end(), [&](const Entry::Version* a, const Entry::Version* b) {
        const int ia = indexOf(order, a->book), ib = indexOf(order, b->book);
        if (ia != ib) return ia < ib;
        return !a->only && b->only;
    });
    std::string t = general;
    for (const Entry::Version* v : on) t = apply(part, t, *v);
    return t;
}

std::string generalText(const Entry& e, const std::string& part) {
    if (part == "summary") return e.summary;
    if (part == "details") return e.details;
    if (part.rfind("section:", 0) == 0) return e.section(part.substr(8));
    return {};
}

Entry entryIn(const Entry& e, const Id& book, const std::vector<Id>& order) {
    Entry r = e;
    if (book.empty()) return r;
    const int k = indexOf(order, book);
    auto later = [&](const Id& b) { const int i = indexOf(order, b); return i >= 0 && k >= 0 && i > k; };
    r.summary = partIn(e, "summary", e.summary, book, order);
    r.details = partIn(e, "details", e.details, book, order);
    for (auto& [title, text] : r.sections) text = partIn(e, "section:" + title, text, book, order);
    // Sections that only exist as versions (no general text kept on the page yet).
    for (const auto& v : e.versions)
        if (v.part.rfind("section:", 0) == 0) {
            const std::string title = v.part.substr(8);
            if (std::none_of(r.sections.begin(), r.sections.end(), [&](auto& s) { return s.first == title; })) {
                const std::string t = partIn(e, v.part, std::string(), book, order);
                if (!t.empty()) r.sections.emplace_back(title, t);
            }
        }
    r.versions.clear();
    // Spoilers from later books: the fact goes.
    if (later(e.revealedIn("summary"))) r.summary.clear();
    for (auto& [title, text] : r.sections) if (later(e.revealedIn("section:" + title))) text.clear();
    {
        std::string kept;
        for (const auto& line : detailLines(r.details))
            if (line.label.empty() || !later(e.revealedIn("detail:" + line.label))) kept += (kept.empty() ? "" : "\n") + (line.label.empty() ? line.raw : line.label + ": " + line.value);
        r.details = kept;
    }
    std::vector<std::pair<Id, std::string>> notes;
    for (const auto& n : e.bookNotes) if (!later(n.first)) notes.push_back(n);
    r.bookNotes = notes;
    return r;
}

std::vector<Step> timeline(const Entry& e, const std::string& part, const std::string& general, const std::vector<Id>& order) {
    std::vector<Step> out;
    std::string prev = general;
    for (const Id& b : order) {
        const std::string t = partIn(e, part, general, b, order);
        out.push_back({b, t, t != prev});
        prev = t;
    }
    return out;
}

std::vector<std::string> partsWithVersions(const Entry& e) {
    std::vector<std::string> out;
    auto has = [&](const std::string& p) { return std::any_of(e.versions.begin(), e.versions.end(), [&](auto& v) { return v.part == p; }); };
    if (has("summary")) out.push_back("summary");
    if (has("details")) out.push_back("details");
    for (const auto& [title, text] : e.sections) if (has("section:" + title)) out.push_back("section:" + title);
    for (const auto& v : e.versions)
        if (std::find(out.begin(), out.end(), v.part) == out.end()) out.push_back(v.part);
    return out;
}

std::string partLabel(const std::string& part) {
    if (part == "summary") return "Summary";
    if (part == "details") return "Details";
    if (part.rfind("section:", 0) == 0) return part.substr(8);
    return part;
}

std::vector<Labelled> labelledVersions(const Library& lib, const Entry& e, const std::string& part, const std::vector<Id>& order) {
    auto num = [&](const Id& b) { for (std::size_t i = 0; i < order.size(); ++i) if (order[i] == b) return (int)i + 1; return 0; };
    std::vector<const Entry::Version*> vs;
    for (const auto& v : e.versions)
        if (v.part == part && !v.text.empty() && num(v.book) > 0 && lib.book(v.book)) vs.push_back(&v);
    // By book; within a book, its own-only versions first, so they can join a run of the same words book after book.
    std::stable_sort(vs.begin(), vs.end(), [&](auto* a, auto* b) { return num(a->book) != num(b->book) ? num(a->book) < num(b->book) : a->only > b->only; });
    std::vector<Labelled> out;
    for (std::size_t i = 0; i < vs.size();) {
        const Entry::Version* v = vs[i];
        std::vector<int> books = {num(v->book)};
        std::size_t j = i + 1;
        // One book's alone, the same words in the next book's too: "In books 1 and 2".
        while (v->only && j < vs.size() && vs[j]->only && vs[j]->text == v->text && vs[j]->replaces == v->replaces && num(vs[j]->book) == books.back() + 1) {
            books.push_back(num(vs[j]->book));
            ++j;
        }
        std::string label;
        if (!v->only) label = "From book " + std::to_string(books[0]) + " on: " + lib.book(v->book)->title;
        else if (books.size() == 1) label = "In book " + std::to_string(books[0]) + ": " + lib.book(v->book)->title;
        else {
            label = "In books ";
            for (std::size_t k = 0; k < books.size(); ++k)
                label += (k == 0 ? "" : k + 1 == books.size() ? " and " : ", ") + std::to_string(books[k]);
        }
        label += v->replaces ? " (replaces)" : " (adds)";
        out.push_back({label, v->text, v->replaces});
        i = j;
    }
    return out;
}

}  // namespace studio::asof
