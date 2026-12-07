// Writing Studio 0.124: a language as Markdown, in and out, and what replacing a language changes (studio/conlang.hpp).
#include "studio/conlang.hpp"
#include "studio/importmerge.hpp"
#include <ctime>

#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>

namespace studio::conlang {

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
// Values may hold the file's own marks: a backslash before |, ; and itself, and \n for a new line.
std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '\\' || c == '|' || c == ';') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else if (c == '\r') continue;
        else o += c;
    }
    return o;
}
std::string unesc(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            ++i;
            o += s[i] == 'n' ? '\n' : s[i];
        } else o += s[i];
    }
    return o;
}
// Splits at `sep` not after a backslash; each part unescaped and trimmed.
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) { cur += s[i]; cur += s[i + 1]; ++i; continue; }
        if (s[i] == sep) { out.push_back(trim(unesc(trim(cur)))); cur.clear(); continue; }
        cur += s[i];
    }
    out.push_back(trim(unesc(trim(cur))));
    return out;
}
std::string join(const std::vector<std::string>& v) {
    std::string o;
    for (size_t i = 0; i < v.size(); ++i) o += (i ? "; " : "") + esc(v[i]);
    return o;
}
// "Label: value" with the label in any case.
bool field(const std::string& line, const char* label, std::string& value) {
    const size_t c = line.find(':');
    if (c == std::string::npos || lower(trim(line.substr(0, c))) != lower(label)) return false;
    value = trim(line.substr(c + 1));
    return true;
}

std::string phonemeLine(const Phoneme& p) {
    std::string l = "- " + esc(p.ipa);
    if (!p.spellings.empty()) l += " | spellings: " + join(p.spellings);
    if (p.weight) l += " | weight: " + std::to_string(p.weight);
    if (!p.guides.empty()) l += " | guides: " + join(p.guides);
    return l + "\n";
}
Phoneme phonemeFrom(const std::string& body) {
    Phoneme p;
    // The parts at | (not after a backslash).
    std::vector<std::string> raw;
    std::string cur;
    for (size_t i = 0; i < body.size(); ++i) {
        if (body[i] == '\\' && i + 1 < body.size()) { cur += body[i]; cur += body[i + 1]; ++i; continue; }
        if (body[i] == '|') { raw.push_back(cur); cur.clear(); continue; }
        cur += body[i];
    }
    raw.push_back(cur);
    p.ipa = trim(unesc(trim(raw[0])));
    for (size_t k = 1; k < raw.size(); ++k) {
        std::string v;
        const std::string part = trim(raw[k]);
        if (field(part, "spellings", v)) p.spellings = split(v, ';');
        else if (field(part, "weight", v)) p.weight = std::clamp(std::atoi(v.c_str()), 0, 9);
        else if (field(part, "guides", v)) p.guides = split(v, ';');
    }
    return p;
}

}  // namespace

bool isLanguageMarkdown(const std::string& text) {
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        l = trim(l);
        if (l.rfind("\xEF\xBB\xBF", 0) == 0) l = trim(l.substr(3));
        if (l.empty()) continue;
        return lower(l).rfind("# language:", 0) == 0;
    }
    return false;
}

std::string exportMarkdown(const Language& l) {
    std::string o = "# Language: " + l.name + "\n\nFormat: NorthRay language\n" + merge::exportedLine((Time)std::time(nullptr)) + "\n";
    if (!l.parentName.empty()) o += "Descends from: " + l.parentName + "\n";
    if (!l.stress.empty()) o += "Stress: " + l.stress + "\n";
    if (!l.systems.empty()) o += "Spelling systems: " + join(l.systems) + "\n";
    if (!l.guides.empty()) o += "Pronunciation guides: " + join(l.guides) + "\n";
    if (l.guide) o += "Guide shown: " + std::to_string(l.guide) + "\n";
    if (!l.notes.empty()) o += "\n## Notes\n\n" + l.notes + "\n";
    if (!l.consonants.empty()) { o += "\n## Consonants\n\n"; for (auto& p : l.consonants) o += phonemeLine(p); }
    if (!l.vowels.empty()) { o += "\n## Vowels\n\n"; for (auto& p : l.vowels) o += phonemeLine(p); }
    if (!l.classes.empty()) { o += "\n## Sound classes\n\n"; for (auto& [k, v] : l.classes) o += "- " + esc(k) + ": " + esc(v) + "\n"; }
    if (!l.shapes.empty()) { o += "\n## Syllable shapes\n\n"; for (auto& x : l.shapes) o += "- " + esc(x) + "\n"; }
    if (!l.banned.empty()) { o += "\n## Not allowed\n\n"; for (auto& x : l.banned) o += "- " + esc(x) + "\n"; }
    if (!l.harmony.empty() || !l.harmonyLetters.empty()) {
        o += "\n## Vowel harmony\n\n";
        for (auto& x : l.harmony) o += "- " + esc(x) + "\n";
        for (auto& [k, v] : l.harmonyLetters) o += "Letter " + esc(k) + ": " + esc(v) + "\n";
    }
    for (const Paradigm& p : l.paradigms) {
        o += "\n## Table: " + esc(p.name) + "\n\nId: " + esc(p.id) + "\n";
        if (!p.part.empty()) o += "Part of speech: " + esc(p.part) + "\n";
        o += "Rows: " + join(p.rows) + "\nColumns: " + join(p.cols) + "\n";
        for (const std::string& r : p.rows) {
            std::vector<std::string> cells;
            for (const std::string& c : p.cols) {
                auto it = p.cells.find(r + "|" + c);
                cells.push_back(it == p.cells.end() ? std::string() : it->second);
            }
            o += "- " + esc(r) + ": " + join(cells) + "\n";
        }
    }
    if (!l.changes.empty()) { o += "\n## Sound changes\n\n"; for (auto& x : l.changes) o += "- " + esc(x) + "\n"; }
    bool anyWordVoice = false;
    for (const Word& w : l.words) anyWordVoice = anyWordVoice || !w.recording.empty() || !w.recordingData.second.empty();
    if (!l.recordings.empty() || !l.recordingData.empty() || anyWordVoice)
        o += "\n(Recordings of its sounds and words aren't in this file; export it as .nrlang to bring them.)\n";
    o += "\n## Words\n\n";
    for (const Word& w : l.words) {
        o += "- " + esc(w.word) + " | " + esc(w.meaning) + " | " + esc(w.part) + " | " + esc(w.pronunciation) + " | " + esc(w.notes) + "\n";
        for (auto& [cell, form] : w.forms) o += "  - Form " + esc(cell) + ": " + esc(form) + "\n";
        if (!w.from.empty()) o += "  - From: " + esc(w.from) + "\n";
        if (!w.history.empty()) o += "  - History: " + join(w.history) + "\n";
        if (!w.made.empty()) o += "  - Made: " + esc(w.made) + "\n";
    }
    return o;
}

bool readLanguageMarkdown(const std::string& text, Language& l, std::string& error) {
    enum Part { Head, Notes, Consonants, Vowels, Classes, Shapes, Banned, Harmony, Table, Changes, Words, Other } part = Head;
    std::istringstream in(text);
    Paradigm* table = nullptr;
    std::string notes;
    for (std::string raw; std::getline(in, raw);) {
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        std::string t = trim(raw);
        if (t.rfind("\xEF\xBB\xBF", 0) == 0) t = trim(t.substr(3));
        const bool sub = raw.size() > 2 && raw[0] == ' ' && trim(raw).rfind("- ", 0) == 0;   // a word's own lines
        std::string v;
        if (t.rfind("# ", 0) == 0 && field(t.substr(2), "language", v)) { l.name = v; part = Head; continue; }
        if (t.rfind("## ", 0) == 0) {
            const std::string h = trim(t.substr(3)), lh = lower(h);
            table = nullptr;
            if (lh == "notes") part = Notes;
            else if (lh == "consonants") part = Consonants;
            else if (lh == "vowels") part = Vowels;
            else if (lh == "sound classes" || lh == "classes") part = Classes;
            else if (lh == "syllable shapes" || lh == "shapes") part = Shapes;
            else if (lh == "not allowed" || lh == "banned") part = Banned;
            else if (lh == "vowel harmony" || lh == "harmony") part = Harmony;
            else if (lh == "sound changes" || lh == "changes") part = Changes;
            else if (lh == "words") part = Words;
            else if (field(h, "table", v)) {
                part = Table;
                l.paradigms.push_back({});
                table = &l.paradigms.back();
                table->name = unesc(v);
            } else part = Other;
            continue;
        }
        if (part == Notes) { notes += raw + "\n"; continue; }
        if (t.empty() || t[0] == '(') continue;
        const std::string item = t.rfind("- ", 0) == 0 ? trim(t.substr(2)) : std::string();
        switch (part) {
        case Head:
            if (field(t, "descends from", v)) l.parentName = v;
            else if (field(t, "stress", v)) l.stress = v;
            else if (field(t, "spelling systems", v)) l.systems = split(v, ';');
            else if (field(t, "pronunciation guides", v)) l.guides = split(v, ';');
            else if (field(t, "guide shown", v)) l.guide = std::max(0, std::atoi(v.c_str()));
            break;
        case Consonants: if (!item.empty()) l.consonants.push_back(phonemeFrom(item)); break;
        case Vowels: if (!item.empty()) l.vowels.push_back(phonemeFrom(item)); break;
        case Classes:
            if (!item.empty()) {
                const size_t c = item.find(':');
                if (c != std::string::npos) l.classes[trim(unesc(item.substr(0, c)))] = trim(unesc(item.substr(c + 1)));
            }
            break;
        case Shapes: if (!item.empty()) l.shapes.push_back(unesc(item)); break;
        case Banned: if (!item.empty()) l.banned.push_back(unesc(item)); break;
        case Changes: if (!item.empty()) l.changes.push_back(unesc(item)); break;
        case Harmony:
            if (!item.empty()) l.harmony.push_back(unesc(item));
            else if (lower(t).rfind("letter ", 0) == 0) {
                const size_t c = t.find(':');
                if (c != std::string::npos) l.harmonyLetters[trim(unesc(t.substr(7, c - 7)))] = trim(unesc(t.substr(c + 1)));
            }
            break;
        case Table:
            if (!table) break;
            if (field(t, "id", v)) table->id = unesc(v);
            else if (field(t, "part of speech", v)) table->part = unesc(v);
            else if (field(t, "rows", v)) table->rows = split(v, ';');
            else if (field(t, "columns", v)) table->cols = split(v, ';');
            else if (!item.empty()) {
                // "- row: cell; cell": the row name up to the first colon not after a backslash.
                size_t c = std::string::npos;
                for (size_t i = 0; i < item.size(); ++i) {
                    if (item[i] == '\\') { ++i; continue; }
                    if (item[i] == ':') { c = i; break; }
                }
                if (c == std::string::npos) break;
                const std::string row = trim(unesc(item.substr(0, c)));
                const auto cells = split(item.substr(c + 1), ';');
                for (size_t k = 0; k < cells.size() && k < table->cols.size(); ++k)
                    if (!cells[k].empty()) table->cells[row + "|" + table->cols[k]] = cells[k];
            }
            break;
        case Words:
            if (sub && !l.words.empty()) {
                Word& w = l.words.back();
                if (lower(item).rfind("form ", 0) == 0) {
                    size_t c = std::string::npos;
                    for (size_t i = 5; i < item.size(); ++i) {
                        if (item[i] == '\\') { ++i; continue; }
                        if (item[i] == ':') { c = i; break; }
                    }
                    if (c != std::string::npos) w.forms[trim(unesc(item.substr(5, c - 5)))] = trim(unesc(item.substr(c + 1)));
                } else if (field(item, "from", v)) w.from = unesc(v);
                else if (field(item, "history", v)) w.history = split(v, ';');
                else if (field(item, "made", v)) w.made = unesc(v);
            } else if (!item.empty()) {
                // "- word | meaning | part | pronunciation | notes"
                std::vector<std::string> cols;
                std::string cur;
                for (size_t i = 0; i < item.size(); ++i) {
                    if (item[i] == '\\' && i + 1 < item.size()) { cur += item[i]; cur += item[i + 1]; ++i; continue; }
                    if (item[i] == '|') { cols.push_back(trim(unesc(trim(cur)))); cur.clear(); continue; }
                    cur += item[i];
                }
                cols.push_back(trim(unesc(trim(cur))));
                cols.resize(5);
                if (!cols[0].empty() && l.words.size() < kMaxWords) l.words.push_back({cols[0], cols[1], cols[2], cols[3], cols[4]});
            }
            break;
        default: break;
        }
    }
    while (!notes.empty() && (notes.back() == '\n' || notes.back() == ' ')) notes.pop_back();
    while (!notes.empty() && notes.front() == '\n') notes.erase(0, 1);
    l.notes = notes;
    if (l.words.empty() && l.consonants.empty() && l.vowels.empty()) {
        error = "There were no words or sounds in the file.";
        return false;
    }
    return true;
}

std::vector<std::string> differences(const Language& a, const Language& b) {
    std::vector<std::string> out;
    auto ipas = [](const Language& l) {
        std::vector<std::string> v;
        for (auto& p : l.consonants) v.push_back(p.ipa);
        for (auto& p : l.vowels) v.push_back(p.ipa);
        return v;
    };
    auto list = [&](const std::string& what, const std::vector<std::string>& x, const std::vector<std::string>& y) {
        if (x == y) return;
        std::string line = what + ": " + std::to_string(x.size()) + " → " + std::to_string(y.size());
        std::string adds, drops;
        for (auto& s : y) if (std::find(x.begin(), x.end(), s) == x.end()) adds += (adds.empty() ? "" : ", ") + s;
        for (auto& s : x) if (std::find(y.begin(), y.end(), s) == y.end()) drops += (drops.empty() ? "" : ", ") + s;
        if (adds.size() > 120) adds = adds.substr(0, 117) + "...";
        if (drops.size() > 120) drops = drops.substr(0, 117) + "...";
        if (!adds.empty()) line += "; adds " + adds;
        if (!drops.empty()) line += "; leaves out " + drops;
        if (adds.empty() && drops.empty()) line += " (changed)";
        out.push_back(line);
    };
    if (a.name != b.name) out.push_back("Name: " + a.name + " → " + b.name);
    list("Sounds", ipas(a), ipas(b));
    if (ipas(a) == ipas(b) && (a.consonants != b.consonants || a.vowels != b.vowels)) out.push_back("Sounds: the same, with other spellings or weights");
    list("Spelling systems", a.systems, b.systems);
    std::vector<std::string> ca, cb;
    for (auto& [k, v] : a.classes) ca.push_back(k + " " + v);
    for (auto& [k, v] : b.classes) cb.push_back(k + " " + v);
    list("Sound classes", ca, cb);
    list("Syllable shapes", a.shapes, b.shapes);
    if (a.stress != b.stress) out.push_back("Stress: " + (a.stress.empty() ? std::string("none") : a.stress) + " → " + (b.stress.empty() ? std::string("none") : b.stress));
    list("Not allowed", a.banned, b.banned);
    if (a.harmony != b.harmony || a.harmonyLetters != b.harmonyLetters) out.push_back("Vowel harmony changes");
    std::vector<std::string> ta, tb;
    for (auto& p : a.paradigms) ta.push_back(p.name);
    for (auto& p : b.paradigms) tb.push_back(p.name);
    list("Tables", ta, tb);
    if (ta == tb && a.paradigms != b.paradigms) out.push_back("Tables: the same, with other endings");
    if (a.changes != b.changes) out.push_back("Sound changes: " + std::to_string(a.changes.size()) + " → " + std::to_string(b.changes.size()));
    // Words, by spelling (any case).
    std::map<std::string, const Word*> wa, wb;
    for (auto& w : a.words) wa[lower(w.word)] = &w;
    for (auto& w : b.words) wb[lower(w.word)] = &w;
    int added = 0, gone = 0, changed = 0;
    for (auto& [k, w] : wb) {
        auto it = wa.find(k);
        if (it == wa.end()) ++added;
        else if (!(*it->second == *w)) ++changed;
    }
    for (auto& [k, w] : wa) if (!wb.count(k)) ++gone;
    if (added || gone || changed)
        out.push_back("Words: " + std::to_string(a.words.size()) + " → " + std::to_string(b.words.size()) + " (" + std::to_string(added) + " added, " +
                      std::to_string(changed) + " changed, " + std::to_string(gone) + " left out)");
    if (a.notes != b.notes) out.push_back("Notes change");
    return out;
}

}  // namespace studio::conlang
