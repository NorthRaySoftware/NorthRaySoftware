#include "studio/asof.hpp"

#include "studio/importmerge.hpp"

#include <algorithm>

namespace studio::asof {

namespace {
int indexOf(const Shelf& sh, const Id& b) {
    const std::vector<Id>& order = sh.order;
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

std::string partIn(const Entry& e, const std::string& part, const std::string& general, const Id& book, const Shelf& order) {
    if (book.empty()) return general;
    const int k = indexOf(order, book);
    // The versions that apply, in reading order; at one book, "from" before "only".
    std::vector<const Entry::Version*> on;
    for (const auto& v : e.versions) {
        if (v.part != part) continue;
        const int i = indexOf(order, v.book);
        // "From that book on" carries through its own series only (0.147).
        if (v.only ? v.book == book : (i >= 0 && k >= 0 && i <= k && order.groupOf(v.book) == order.groupOf(book))) on.push_back(&v);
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

Entry entryIn(const Entry& e, const Id& book, const Shelf& order) {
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

std::vector<Step> timeline(const Entry& e, const std::string& part, const std::string& general, const Shelf& order) {
    std::vector<Step> out;
    std::string prev = general;
    for (const Id& b : order.order) {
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

std::string Shelf::seriesLabel(const Id& book) const {
    auto s = seriesName.find(book);
    if (s == seriesName.end() || s->second.empty()) return {};
    auto n = number.find(book);
    return s->second + (n == number.end() || n->second.empty() ? std::string() : " " + n->second);
}

Shelf shelfOf(const Library& lib, const Id& world, const Id& book) {
    Shelf sh;
    if (world.empty()) {
        if (!book.empty()) { sh.order.push_back(book); sh.group[book] = ""; sh.seriesName[book] = ""; }
        return sh;
    }
    for (const Series* s : lib.seriesIn(world)) {
        int place = 0;
        for (const Book* b : lib.booksInSeries(s->id)) {
            ++place;
            if (std::find(sh.order.begin(), sh.order.end(), b->id) != sh.order.end()) continue;   // in an earlier series too
            sh.order.push_back(b->id);
            sh.group[b->id] = s->id;
            sh.seriesName[b->id] = s->name;
            const Membership* m = lib.membership(s->id, b->id);
            sh.number[b->id] = m && !m->number.empty() ? m->number : std::to_string(place);
        }
    }
    for (const Book* b : lib.standaloneBooksIn(world))
        if (std::find(sh.order.begin(), sh.order.end(), b->id) == sh.order.end()) {
            sh.order.push_back(b->id);
            sh.group[b->id] = "";   // the books in no series go together, in reading order, as one shelf of their own
            sh.seriesName[b->id] = "";
        }
    return sh;
}

std::vector<Labelled> labelledVersions(const Library& lib, const Entry& e, const std::string& part, const Shelf& order) {
    auto num = [&](const Id& b) { for (std::size_t i = 0; i < order.order.size(); ++i) if (order.order[i] == b) return (int)i + 1; return 0; };
    std::vector<const Entry::Version*> vs;
    for (const auto& v : e.versions)
        if (v.part == part && !v.text.empty() && num(v.book) > 0 && lib.book(v.book)) vs.push_back(&v);
    // By book; within a book, its own-only versions first, so they can join a run of the same words book after book.
    std::stable_sort(vs.begin(), vs.end(), [&](auto* a, auto* b) { return num(a->book) != num(b->book) ? num(a->book) < num(b->book) : a->only > b->only; });
    const bool series = order.knowsSeries();
    std::vector<Labelled> out;
    for (std::size_t i = 0; i < vs.size();) {
        const Entry::Version* v = vs[i];
        std::vector<const Entry::Version*> run = {v};
        std::size_t j = i + 1;
        // One book's alone, the same words in the next book's too: "In books 1 and 2" (in the same series, 0.147).
        while (v->only && j < vs.size() && vs[j]->only && vs[j]->text == v->text && vs[j]->replaces == v->replaces &&
               num(vs[j]->book) == num(run.back()->book) + 1 && order.groupOf(vs[j]->book) == order.groupOf(v->book)) {
            run.push_back(vs[j]);
            ++j;
        }
        const std::string title = lib.book(v->book)->title;
        std::string label;
        if (series) {
            const std::string sl = order.seriesLabel(v->book);
            if (sl.empty()) {   // a book in no series: by its title alone
                if (!v->only) label = "From " + title + " on";
                else {
                    label = "In ";
                    for (std::size_t k = 0; k < run.size(); ++k)
                        label += (k == 0 ? "" : k + 1 == run.size() ? " and " : ", ") + lib.book(run[k]->book)->title;
                }
            }
            else if (!v->only) label = "From " + sl + " on: " + title;
            else if (run.size() == 1) label = "In " + sl + ": " + title;
            else {
                auto nm = order.seriesName.find(v->book);
                label = "In " + (nm == order.seriesName.end() ? std::string() : nm->second) + " ";
                for (std::size_t k = 0; k < run.size(); ++k) {
                    auto n = order.number.find(run[k]->book);
                    label += (k == 0 ? "" : k + 1 == run.size() ? " and " : ", ") + (n == order.number.end() ? std::string("?") : n->second);
                }
            }
        } else {
            std::vector<int> books;
            for (auto* x : run) books.push_back(num(x->book));
            if (!v->only) label = "From book " + std::to_string(books[0]) + " on: " + title;
            else if (books.size() == 1) label = "In book " + std::to_string(books[0]) + ": " + title;
            else {
                label = "In books ";
                for (std::size_t k = 0; k < books.size(); ++k)
                    label += (k == 0 ? "" : k + 1 == books.size() ? " and " : ", ") + std::to_string(books[k]);
            }
        }
        label += v->replaces ? " (replaces)" : " (adds)";
        out.push_back({label, v->text, v->replaces});
        i = j;
    }
    return out;
}

}  // namespace studio::asof
