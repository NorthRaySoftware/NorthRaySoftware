// Writing Studio 0.123: Typesetting designs as text (studio/designtext.hpp).
#include "studio/designtext.hpp"

#include "studio/artwork.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <sstream>

namespace studio::typeset {

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}
std::string lower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
std::string num(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%g", std::round(v * 1000) / 1000);
    return b;
}
bool yes(const std::string& v, bool& out) {
    const std::string l = lower(trim(v));
    if (l == "yes" || l == "on" || l == "true") { out = true; return true; }
    if (l == "no" || l == "off" || l == "false") { out = false; return true; }
    return false;
}
// The first number in a value ("11.5 pt" -> 11.5).
bool number(const std::string& v, double& out) {
    size_t i = 0;
    while (i < v.size() && !std::isdigit((unsigned char)v[i]) && v[i] != '.') ++i;
    if (i == v.size()) return false;
    char* end = nullptr;
    out = std::strtod(v.c_str() + i, &end);
    return end != v.c_str() + i;
}
// "top 0.75 in, bottom 0.85 in, ..." -> the number after `word`.
bool numberAfter(const std::string& v, const std::string& word, double& out) {
    const std::string l = lower(v);
    const size_t at = l.find(word);
    return at != std::string::npos && number(v.substr(at + word.size()), out);
}
// A quoted value keeps its spaces: "Era separator: \" | \"".
std::string unquote(std::string v) {
    v = trim(v);
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') return v.substr(1, v.size() - 2);
    return v;
}
std::string quoted(const std::string& v) { return "\"" + v + "\""; }

std::string lookText(const dates::PartLook& p) {
    std::string s = p.bold && p.italic ? "bold italic" : p.bold ? "bold" : p.italic ? "italic" : "roman";
    s += p.caps == "small" ? ", small capitals" : p.caps == "upper" ? ", capitals" : "";
    return s;
}
dates::PartLook lookFrom(const std::string& v) {
    dates::PartLook p;
    const std::string l = lower(v);
    p.bold = l.find("bold") != std::string::npos;
    p.italic = l.find("italic") != std::string::npos;
    p.caps = l.find("small cap") != std::string::npos ? "small" : l.find("capitals") != std::string::npos ? "upper" : "as";
    return p;
}

// Every line of the file: its label, how it's written, and how it's read (false: the value isn't allowed).
struct Field {
    const char* label;
    std::function<std::string(const Design&, const dates::Format&)> write;
    std::function<bool(Design&, dates::Format&, const std::string&)> read;
};

std::vector<Field> fields(const std::vector<FontFamilyInfo>& fonts) {
    auto flag = [](const char* label, bool Design::*m) {
        return Field{label, [m](const Design& d, const dates::Format&) { return std::string(d.*m ? "yes" : "no"); },
                     [m](Design& d, dates::Format&, const std::string& v) { bool b; if (!yes(v, b)) return false; d.*m = b; return true; }};
    };
    auto oneOf = [](const char* label, std::string Design::*m, std::vector<std::string> ok) {
        return Field{label, [m](const Design& d, const dates::Format&) { return d.*m; },
                     [m, ok](Design& d, dates::Format&, const std::string& v) {
                         for (const auto& o : ok) if (lower(trim(v)) == o) { d.*m = o; return true; }
                         return false;
                     }};
    };
    auto dateOneOf = [](const char* label, std::string dates::Format::*m, std::vector<std::string> ok) {
        return Field{label, [m](const Design&, const dates::Format& f) { return f.*m; },
                     [m, ok](Design&, dates::Format& f, const std::string& v) {
                         for (const auto& o : ok) if (lower(trim(v)) == o) { f.*m = o; return true; }
                         return false;
                     }};
    };
    std::vector<Field> f;
    f.push_back({"Trim", [](const Design& d, const dates::Format&) { return d.trim.empty() ? std::string("the book's own") : d.trim; },
                 [](Design& d, dates::Format&, const std::string& v) {
                     const std::string l = lower(trim(v));
                     if (l.empty() || l == "the book's own" || l == "the book’s own") { d.trim.clear(); return true; }
                     for (const TrimSize& t : trimSizes())
                         if (l == lower(t.id) || l == lower(t.label)) { d.trim = t.id; return true; }
                     if (l == "a4") { d.trim = "a4"; return true; }
                     return false;
                 }});
    f.push_back({"Typeface", [fonts](const Design& d, const dates::Format&) {
                     for (const auto& x : fonts) if (x.id == d.font) return x.name;
                     return d.font;
                 },
                 [fonts](Design& d, dates::Format&, const std::string& v) {
                     const std::string l = lower(trim(v));
                     for (const auto& x : fonts) if (l == lower(x.id) || l == lower(x.name)) { d.font = x.id; return true; }
                     return false;
                 }});
    f.push_back({"Size", [](const Design& d, const dates::Format&) { return num(d.fontSize) + " pt"; },
                 [](Design& d, dates::Format&, const std::string& v) { double x; if (!number(v, x) || x < 6 || x > 30) return false; d.fontSize = x; return true; }});
    f.push_back({"Line spacing", [](const Design& d, const dates::Format&) { return num(d.leading) + " pt"; },
                 [](Design& d, dates::Format&, const std::string& v) { double x; if (!number(v, x) || x < 6 || x > 60) return false; d.leading = x; return true; }});
    f.push_back({"Margins", [](const Design& d, const dates::Format&) {
                     return "top " + num(d.marginTop) + " in, bottom " + num(d.marginBottom) + " in, inside " + num(d.marginInside) + " in, outside " +
                            num(d.marginOutside) + " in";
                 },
                 [](Design& d, dates::Format&, const std::string& v) {
                     double t = d.marginTop, b = d.marginBottom, i = d.marginInside, o = d.marginOutside;
                     bool any = numberAfter(v, "top", t) | numberAfter(v, "bottom", b) | numberAfter(v, "inside", i) | numberAfter(v, "outside", o);
                     for (double x : {t, b, i, o}) if (x < 0 || x > 3) return false;
                     if (!any) return false;
                     d.marginTop = t; d.marginBottom = b; d.marginInside = i; d.marginOutside = o;
                     return true;
                 }});
    f.push_back({"Indent", [](const Design& d, const dates::Format&) { return num(d.indentEm) + " em"; },
                 [](Design& d, dates::Format&, const std::string& v) { double x; if (!number(v, x) || x > 10) return false; d.indentEm = x; return true; }});
    f.push_back(flag("Justified", &Design::justify));
    f.push_back(flag("Hyphenation", &Design::hyphenate));
    f.push_back(flag("Title page", &Design::titlePage));
    f.push_back(flag("Copyright page", &Design::copyrightPage));
    f.push_back(flag("Contents page", &Design::contents));
    f.push_back(flag("First words in small capitals", &Design::leadIn));
    f.push_back(flag("Drop cap", &Design::dropCap));
    f.push_back(oneOf("Chapter openings", &Design::chapterStyle, {"title", "number", "numeral"}));
    f.push_back(flag("Chapters on right-hand pages", &Design::chaptersOnRecto));
    f.push_back(flag("Front matter in roman numerals", &Design::frontRoman));
    f.push_back(flag("Running heads", &Design::runningHeads));
    f.push_back({"Chapter sink", [](const Design& d, const dates::Format&) { return std::to_string(d.chapterSinkLines) + " lines"; },
                 [](Design& d, dates::Format&, const std::string& v) { double x; if (!number(v, x) || x > 20) return false; d.chapterSinkLines = (int)x; return true; }});
    f.push_back({"Scene break", [](const Design& d, const dates::Format&) { return quoted(d.sceneBreak); },
                 [](Design& d, dates::Format&, const std::string& v) { d.sceneBreak = unquote(v); return !d.sceneBreak.empty(); }});
    f.push_back(flag("Viewpoint marks on scene breaks", &Design::povBreaks));
    f.push_back(flag("Comic script", &Design::comicScript));
    f.push_back(flag("Screenplay", &Design::screenplay));
    f.push_back(flag("Viewpoint icons", &Design::povIcon));
    f.push_back(oneOf("Viewpoint icon shows", &Design::povShow, {"portrait", "symbol", "initials"}));
    f.push_back(oneOf("Viewpoint icon place", &Design::povPlace, {"above", "before", "beside"}));
    f.push_back(oneOf("Viewpoint icon colour", &Design::povColour, {"full", "single", "text"}));
    f.push_back(oneOf("Key of viewpoints", &Design::povKey, {"none", "front", "back"}));
    f.push_back(flag("Chapter dates", &Design::chapterDates));
    std::vector<std::string> styles;
    for (const auto& [id, label] : dates::styles()) styles.push_back(id);
    f.push_back(dateOneOf("Date style", &dates::Format::style, styles));
    f.push_back({"Date pattern", [](const Design&, const dates::Format& x) { return x.pattern; },
                 [](Design&, dates::Format& x, const std::string& v) { if (trim(v).empty()) return false; x.pattern = trim(v); return true; }});
    f.push_back(dateOneOf("Date era", &dates::Format::era, {"none", "short", "full"}));
    f.push_back(dateOneOf("Era place", &dates::Format::eraPlace, {"after", "before"}));
    f.push_back({"Era separator", [](const Design&, const dates::Format& x) { return quoted(x.eraSeparator); },
                 [](Design&, dates::Format& x, const std::string& v) { x.eraSeparator = unquote(v); return true; }});
    f.push_back(dateOneOf("Time of day", &dates::Format::time, {"hidden", "appended", "line"}));
    f.push_back({"Date look", [](const Design&, const dates::Format& x) { return lookText(x.look.date); },
                 [](Design&, dates::Format& x, const std::string& v) { x.look.date = lookFrom(v); return true; }});
    f.push_back({"Era look", [](const Design&, const dates::Format& x) { return lookText(x.look.era); },
                 [](Design&, dates::Format& x, const std::string& v) { x.look.era = lookFrom(v); return true; }});
    f.push_back({"Time look", [](const Design&, const dates::Format& x) { return lookText(x.look.time); },
                 [](Design&, dates::Format& x, const std::string& v) { x.look.time = lookFrom(v); return true; }});
    f.push_back({"Date alignment", [](const Design&, const dates::Format& x) { return x.look.align; },
                 [](Design&, dates::Format& x, const std::string& v) {
                     std::string l = lower(trim(v));
                     if (l == "centre" || l == "centred" || l == "centered") l = "center";
                     if (l != "left" && l != "center" && l != "right") return false;
                     x.look.align = l;
                     return true;
                 }});
    f.push_back({"Date position", [](const Design&, const dates::Format& x) { return x.look.position; },
                 [](Design&, dates::Format& x, const std::string& v) {
                     const std::string l = lower(trim(v));
                     if (l != "under" && l != "header" && l != "above") return false;
                     x.look.position = l;
                     return true;
                 }});
    f.push_back({"Scene dates", [](const Design&, const dates::Format& x) { return std::string(x.look.sceneDates ? "yes" : "no"); },
                 [](Design&, dates::Format& x, const std::string& v) { bool b; if (!yes(v, b)) return false; x.look.sceneDates = b; return true; }});
    return f;
}

}  // namespace

std::string designText(const Design& d, const dates::Format& df, const std::string& bookTitle, const std::vector<FontFamilyInfo>& fonts) {
    std::string out = "Typesetting design: " + bookTitle + "\n";
    for (const Field& f : fields(fonts)) out += std::string(f.label) + ": " + f.write(d, df) + "\n";
    if (!d.sceneBreakBlob.empty()) out += "(The scene break is a picture in this book; pictures don't travel in this file.)\n";
    return out;
}

DesignRead readDesignText(const std::string& text, const Design& base, const dates::Format& baseDates, const std::vector<FontFamilyInfo>& fonts) {
    DesignRead r;
    r.design = base;
    r.dates = baseDates;
    const auto all = fields(fonts);
    std::istringstream in(text);
    for (std::string raw; std::getline(in, raw);) {
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        std::string l = trim(raw);
        if (l.rfind("\xEF\xBB\xBF", 0) == 0) l = l.substr(3);
        while (!l.empty() && (l[0] == '#' || l[0] == '-' || l[0] == '*')) l = trim(l.substr(1));
        if (l.empty() || l[0] == '(') continue;
        const size_t colon = l.find(':');
        if (colon == std::string::npos) { r.unread.push_back(l); continue; }
        const std::string label = lower(trim(l.substr(0, colon))), value = l.substr(colon + 1);
        if (label == "typesetting design" || label == "design") { r.recognised = true; continue; }
        const Field* f = nullptr;
        for (const Field& x : all) if (lower(x.label) == label) f = &x;
        if (!f) { r.unread.push_back(l); continue; }
        r.recognised = true;
        Design d = r.design;
        dates::Format df = r.dates;
        if (!f->read(d, df, value)) { r.unread.push_back(l); continue; }
        r.design = d;
        r.dates = df;
    }
    // A picture scene break gives way to a written one the file names.
    if (r.design.sceneBreak != base.sceneBreak) r.design.sceneBreakBlob.clear();
    for (const Field& f : all) {
        const std::string a = f.write(base, baseDates), b = f.write(r.design, r.dates);
        if (a != b) r.changes.push_back(std::string(f.label) + ": " + a + " → " + b);
    }
    return r;
}

}  // namespace studio::typeset
