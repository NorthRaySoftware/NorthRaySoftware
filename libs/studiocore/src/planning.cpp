// Writing Studio: structures, plot threads and outlines as plain text. See studio/planning.hpp.
#include "studio/planning.hpp"
#include "studio/importmerge.hpp"
#include "studio/calendar.hpp"
#include "studio/chapter_dates.hpp"
#include "studio/goals.hpp"
#include "studio/plants.hpp"
#include "studio/review.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstring>
#include <functional>
#include <random>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include <sstream>

namespace studio::plan {

using nlohmann::json;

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

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : text) {
        if (c == '\r') continue;
        if (c == '\n') { out.push_back(cur); cur.clear(); }
        else cur += c;
    }
    out.push_back(cur);
    // A byte-order mark at the start.
    if (!out.empty() && out[0].rfind("\xEF\xBB\xBF", 0) == 0) out[0] = out[0].substr(3);
    return out;
}

// "Label: value" with a label among `names` (any case); the value is trimmed. The label may be bold (**Label:**).
bool field(const std::string& line, std::initializer_list<const char*> names, std::string& value) {
    std::string l = trim(line);
    if (l.rfind("**", 0) == 0) {
        l = l.substr(2);
        const size_t e = l.find("**");
        if (e != std::string::npos) l.erase(e, 2);
    }
    const size_t colon = l.find(':');
    if (colon == std::string::npos || colon == 0) return false;
    const std::string key = lower(trim(l.substr(0, colon)));
    for (const char* n : names)
        if (key == n) { value = trim(l.substr(colon + 1)); return true; }
    return false;
}

std::vector<std::string> splitList(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == ',' || c == ';') { if (!trim(cur).empty()) out.push_back(trim(cur)); cur.clear(); }
        else cur += c;
    }
    if (!trim(cur).empty()) out.push_back(trim(cur));
    return out;
}

std::string slug(const std::string& name) {
    std::string out;
    for (char c : name) {
        if (std::isalnum((unsigned char)c)) out += (char)std::tolower((unsigned char)c);
        else if (!out.empty() && out.back() != '-') out += '-';
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out.empty() ? "beat" : out;
}

std::string unique(const std::string& base, const std::set<std::string>& taken) {
    if (!taken.count(base)) return base;
    for (int i = 2;; ++i) {
        const std::string s = base + "-" + std::to_string(i);
        if (!taken.count(s)) return s;
    }
}

bool allDigits(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit((unsigned char)c); });
}

std::string percent(double at) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%g%%", std::round(at * 1000) / 10);
    return buf;
}

json parseObj(const std::string& s) {
    json j = json::parse(s, nullptr, false);
    return j.is_object() ? j : json::object();
}

Structure fromJson(const json& j) {
    Structure s;
    s.id = j.value("id", "");
    s.name = j.value("name", "");
    s.about = j.value("about", "");
    s.own = true;
    if (j.contains("beats") && j["beats"].is_array())
        for (auto& b : j["beats"])
            if (b.is_object()) s.beats.push_back({b.value("id", ""), b.value("name", ""), b.value("at", 0.0), b.value("about", "")});
    return s;
}

json toJson(const Structure& s) {
    json beats = json::array();
    for (auto& b : s.beats) beats.push_back({{"id", b.id}, {"name", b.name}, {"at", b.at}, {"about", b.about}});
    return {{"id", s.id}, {"name", s.name}, {"about", s.about}, {"beats", beats}};
}

// Chapters of the story in reading order (not front or back matter): numbered 1, 2, 3...
std::vector<const ManuscriptNode*> storyChapters(const Library& lib, const Id& book) {
    std::vector<const ManuscriptNode*> out;
    for (const ManuscriptNode* n : lib.manuscriptOf(book))
        if (n->kind == NodeKind::Chapter && n->matter == 0) out.push_back(n);
    return out;
}

const char* units[] = {"day", "week", "month", "year"};

}  // namespace

// ------------------------------------------------------------------ structures

const std::vector<Structure>& builtInStructures() {
    static const std::vector<Structure> all = [] {
        std::vector<Structure> t = {
            {"three-act", "Three acts", "The classic shape: set up a world and a want, complicate it until everything is at stake, then resolve it.",
             {{"setup", "Setup", 0.0, "Who we're with, what they want, and the world they want it in."},
              {"inciting", "Inciting incident", 0.12, "Something happens that the hero can't ignore. The story begins to move."},
              {"turn1", "First turning point", 0.25, "A decision that can't be undone carries the hero into the new situation of the middle."},
              {"midpoint", "Midpoint", 0.5, "A reversal or revelation: the goal or the stakes change, and the hero stops reacting and starts acting."},
              {"turn2", "Second turning point", 0.75, "The worst moment: what the hero relied on fails, and a last, costly choice is made."},
              {"climax", "Climax", 0.88, "The final confrontation, where the want and the need meet."},
              {"resolution", "Resolution", 0.97, "The new normal. What changed, and what it cost."}}},
            {"four-act", "Four acts", "The middle split in two at the midpoint, so each quarter has its own job: set up, react, act, resolve.",
             {{"setup", "Act one: setup", 0.0, "The hero's world and want; ends when they're pushed into the story."},
              {"reaction", "Act two: reaction", 0.25, "The hero responds to the new situation, mostly on the back foot."},
              {"midpoint", "Midpoint", 0.5, "A discovery or reversal that turns the hero from reacting to acting."},
              {"action", "Act three: action", 0.5, "The hero takes the fight to the problem; it gets harder and costs more."},
              {"crisis", "Crisis", 0.75, "Everything falls apart, and the last act begins with a choice."},
              {"resolution", "Act four: resolution", 0.75, "The climax, and the world after it."}}},
            {"fifteen", "Fifteen beats", "A detailed beat sheet popularised for screenwriting (Blake Snyder's Save the Cat!) and widely used for novels.",
             {{"opening", "Opening image", 0.0, "A snapshot of the hero's life before: the 'before' picture."},
              {"theme", "Theme stated", 0.05, "Someone hints at what the hero must learn, though they don't see it yet."},
              {"setup", "Setup", 0.06, "The hero's world, flaws and the things that need fixing."},
              {"catalyst", "Catalyst", 0.1, "The event that knocks life off course."},
              {"debate", "Debate", 0.15, "Doubt: should the hero go? Can they?"},
              {"break2", "Break into two", 0.2, "The hero chooses to step into the new world."},
              {"bstory", "B story", 0.22, "A second thread, often a relationship, that carries the theme."},
              {"fun", "Fun and games", 0.3, "The promise of the premise: the new world explored."},
              {"midpoint", "Midpoint", 0.5, "A false victory or false defeat; the stakes rise."},
              {"closein", "Bad guys close in", 0.55, "Pressure from outside and doubt from within."},
              {"lost", "All is lost", 0.75, "The low point; something (or someone) is lost."},
              {"dark", "Dark night of the soul", 0.78, "The hero sits with the loss, and finds the lesson."},
              {"break3", "Break into three", 0.8, "The answer, from the A and B stories together."},
              {"finale", "Finale", 0.85, "The hero puts the lesson to work and wins (or loses well)."},
              {"final", "Final image", 1.0, "The 'after' picture, mirroring the opening."}}},
            {"hero", "The hero's journey", "Twelve stages of the mythic journey, after Joseph Campbell as set out for writers by Christopher Vogler.",
             {{"ordinary", "Ordinary world", 0.0, "Home, before the adventure."},
              {"call", "Call to adventure", 0.08, "A problem or challenge appears."},
              {"refusal", "Refusal of the call", 0.12, "Fear or duty holds the hero back."},
              {"mentor", "Meeting the mentor", 0.17, "Advice, a gift or training."},
              {"threshold", "Crossing the threshold", 0.25, "Into the special world; no way back."},
              {"tests", "Tests, allies, enemies", 0.35, "Learning the rules of the new world, and who's who."},
              {"approach", "Approach to the inmost cave", 0.45, "Preparing for the central ordeal."},
              {"ordeal", "The ordeal", 0.5, "A brush with death, real or figurative."},
              {"reward", "Reward", 0.6, "The prize claimed: an object, a truth, a reconciliation."},
              {"road", "The road back", 0.75, "Consequences follow; the way home is dangerous."},
              {"resurrection", "Resurrection", 0.88, "A final test where everything learned is used."},
              {"elixir", "Return with the elixir", 0.97, "Home again, changed, bringing something back."}}},
            {"story-circle", "Story circle", "Eight steps round a circle, from comfort to change and back (after Dan Harmon, from Campbell).",
             {{"you", "You", 0.0, "A character in their zone of comfort."},
              {"need", "Need", 0.12, "They want something."},
              {"go", "Go", 0.25, "They enter an unfamiliar situation."},
              {"search", "Search", 0.37, "They adapt to it, and struggle."},
              {"find", "Find", 0.5, "They get what they wanted."},
              {"take", "Take", 0.62, "They pay a heavy price for it."},
              {"return", "Return", 0.75, "They go back to the familiar."},
              {"change", "Change", 0.88, "Having changed."}}},
            {"seven", "Seven points", "Work from the end backwards: the resolution mirrors the hook, with turns and pinches between (after Dan Wells).",
             {{"hook", "Hook", 0.0, "The starting state, the opposite of the resolution."},
              {"turn1", "Plot turn 1", 0.15, "The call to adventure: the world changes."},
              {"pinch1", "Pinch 1", 0.35, "Pressure: the antagonist shows its strength; the hero must act."},
              {"midpoint", "Midpoint", 0.5, "The hero moves from reaction to action."},
              {"pinch2", "Pinch 2", 0.65, "Things go wrong; the plan fails, the jaws of defeat."},
              {"turn2", "Plot turn 2", 0.85, "The hero finds the last piece needed to win."},
              {"resolution", "Resolution", 1.0, "The climax and the end state."}}},
            {"fichtean", "Fichtean curve", "Straight into trouble: a run of rising crises, each worse than the last, to a climax near the end (after John Gardner).",
             {{"crisis1", "First crisis", 0.0, "Open in the middle of a problem; backstory comes later, in passing."},
              {"crisis2", "Second crisis", 0.2, "A harder problem, often born of the first one's solution."},
              {"crisis3", "Third crisis", 0.4, "The stakes climb; what the hero learns along the way is revealed."},
              {"crisis4", "Fourth crisis", 0.6, "The pressure is nearly unbearable."},
              {"climax", "Climax", 0.8, "The biggest crisis, and the turning point of the whole story."},
              {"falling", "Falling action", 0.92, "A short close: the consequences settle."}}},
            {"five-act", "Five acts", "Gustav Freytag's pyramid, from classical drama: rising to a peak and falling to a close.",
             {{"exposition", "Exposition", 0.0, "The situation, the people and the conflict to come."},
              {"rising", "Rising action", 0.2, "Complications build."},
              {"climax", "Climax", 0.5, "The turning point, at the top of the pyramid."},
              {"falling", "Falling action", 0.7, "Consequences unwind."},
              {"denouement", "Dénouement", 0.9, "The knots are untied; the end."}}},
            {"kishotenketsu", "Kishōtenketsu", "Four parts from East Asian storytelling, built on contrast rather than conflict; also used for four-panel comics.",
             {{"ki", "Ki (introduction)", 0.0, "Characters and setting."},
              {"sho", "Shō (development)", 0.25, "The situation develops, without a major change."},
              {"ten", "Ten (twist)", 0.5, "Something unexpected appears, seemingly unconnected."},
              {"ketsu", "Ketsu (reconciliation)", 0.75, "The parts come together and make a new sense."}}},
            {"mystery", "Mystery", "The shape of a whodunit: a crime, an investigation with false leads, and a reveal that was fair all along.",
             {{"crime", "The crime", 0.0, "The body, the theft, the disappearance: the question the book will answer."},
              {"detective", "The detective commits", 0.1, "Someone takes the case, and has a reason to see it through."},
              {"clues", "Clues and suspects", 0.2, "The suspects, their secrets, and the first clues (the real one hidden among them)."},
              {"twist", "A false solution", 0.5, "A suspect seems guilty, or a second crime upends the theory."},
              {"danger", "The detective in danger", 0.75, "The culprit pushes back; the stakes become personal."},
              {"reveal", "The reveal", 0.88, "The truth, explained from the clues the reader already had."},
              {"aftermath", "Aftermath", 0.97, "Justice, or its failure, and what it cost."}}},
            {"romance", "Romance", "The beats of a love story: meeting, resisting, falling, breaking apart and choosing each other.",
             {{"apart", "Apart", 0.0, "Each lead's life, and what's missing from it."},
              {"meet", "The meeting", 0.08, "They meet; something sparks, or grates."},
              {"resist", "Resisting", 0.2, "Reasons this can't work, inside and out."},
              {"falling", "Falling", 0.35, "Time together; the walls come down."},
              {"together", "Together", 0.5, "A kiss, a night, a promise: they're in it now."},
              {"doubt", "Doubt", 0.65, "The old wound or the outside pressure returns."},
              {"breakup", "The break", 0.75, "It falls apart, and it seems for good."},
              {"grand", "The grand gesture", 0.88, "One of them risks everything to show they've changed."},
              {"ever", "Together, for good", 0.97, "The happy ending (or the hopeful one)."}}},
        };
        return t;
    }();
    return all;
}

std::vector<Structure> ownStructures(const Library& lib, const std::string& scope) {
    std::vector<Structure> out;
    const json j = json::parse(lib.setting("structures:" + scope), nullptr, false);
    if (!j.is_array()) return out;
    for (auto& s : j)
        if (s.is_object()) {
            Structure st = fromJson(s);
            if (!st.id.empty() && !st.name.empty()) out.push_back(std::move(st));
        }
    return out;
}

bool setOwnStructures(Library& lib, const std::string& scope, const std::vector<Structure>& list) {
    json j = json::array();
    for (auto& s : list) j.push_back(toJson(s));
    return lib.setSetting("structures:" + scope, j.dump());
}

const Structure* findStructure(const std::vector<Structure>& all, const std::string& id) {
    for (auto& s : all) if (s.id == id) return &s;
    return nullptr;
}

std::vector<Structure> allStructures(const Library& lib, const std::string& scope) {
    std::vector<Structure> out = builtInStructures();
    for (auto& s : ownStructures(lib, scope)) out.push_back(std::move(s));
    return out;
}

std::string structureText(const Structure& s) {
    std::string out = "Structure: " + s.name + "\n";
    if (!s.about.empty()) out += "About: " + s.about + "\n";
    for (auto& b : s.beats) {
        out += percent(b.at) + " " + b.name;
        if (!b.about.empty()) out += ": " + b.about;
        out += "\n";
    }
    return out;
}

std::vector<Structure> parseStructures(const std::string& text, std::vector<std::string>* skipped) {
    std::vector<Structure> out;
    std::vector<std::vector<bool>> placed;   // per structure, per beat: had a percentage
    std::set<std::string> takenIds;
    for (const auto& b : builtInStructures()) takenIds.insert(b.id);
    auto finish = [&] {
        if (out.empty()) return;
        Structure& s = out.back();
        // Beats without a percentage are spread evenly between their neighbours.
        auto& p = placed.back();
        const size_t n = s.beats.size();
        for (size_t i = 0; i < n; ++i) {
            if (p[i]) continue;
            size_t j = i;
            while (j < n && !p[j]) ++j;
            const double from = i == 0 ? 0.0 : s.beats[i - 1].at;
            const double to = j < n ? s.beats[j].at : 1.0;
            const double count = double(j - i);
            for (size_t k = i; k < j; ++k) {
                const double step = double(k - i);
                s.beats[k].at = i == 0 ? from + (to - from) * step / count : from + (to - from) * (step + 1) / (count + 1);
                p[k] = true;
            }
            i = j - 1;
        }
        std::stable_sort(s.beats.begin(), s.beats.end(), [](const Beat& a, const Beat& b) { return a.at < b.at; });
        std::set<std::string> beatIds;
        for (auto& b : s.beats) { b.id = unique(slug(b.name), beatIds); beatIds.insert(b.id); }
        if (s.name.empty()) s.name = "My structure";
        s.id = unique("own-" + slug(s.name), takenIds);
        takenIds.insert(s.id);
    };
    for (const std::string& raw : lines(text)) {
        std::string l = trim(raw);
        if (l.empty() || l.rfind("//", 0) == 0) continue;
        while (!l.empty() && (l[0] == '#' || l[0] == '-' || l[0] == '*' || l[0] == '>')) l = trim(l.substr(1));   // headings, bullets
        std::string v;
        if (field(l, {"structure", "template"}, v)) {
            finish();
            Structure s;
            s.name = v;
            s.own = true;
            out.push_back(s);
            placed.emplace_back();
            continue;
        }
        if (out.empty()) {   // beats before any "Structure:" line start one
            out.push_back(Structure{});
            out.back().own = true;
            placed.emplace_back();
        }
        Structure& s = out.back();
        if (field(l, {"about", "description"}, v)) { s.about = v; continue; }
        if (field(l, {"beat"}, v)) l = v;
        // An optional percentage (or a fraction 0..1 with a point), then the name, then ": about" or "| about".
        bool has = false;
        double at = 0;
        size_t i = 0;
        while (i < l.size() && (std::isdigit((unsigned char)l[i]) || l[i] == '.')) ++i;
        if (i > 0) {
            const std::string num = l.substr(0, i);
            size_t k = i;
            const bool pc = k < l.size() && l[k] == '%';
            if (pc) ++k;
            if (k == l.size() || std::isspace((unsigned char)l[k]) || l[k] == ':' || l[k] == '|') {
                try { at = std::stod(num); has = true; } catch (...) {}
                if (has) {
                    if (pc || at > 1.0) at /= 100.0;
                    at = std::clamp(at, 0.0, 1.0);
                    l = trim(l.substr(k));
                    if (!l.empty() && (l[0] == ':' || l[0] == '|')) l = trim(l.substr(1));
                }
            }
        }
        size_t cut = l.find('|');
        if (cut == std::string::npos) cut = l.find(':');
        Beat b;
        b.name = trim(cut == std::string::npos ? l : l.substr(0, cut));
        b.about = cut == std::string::npos ? "" : trim(l.substr(cut + 1));
        b.at = at;
        if (b.name.empty()) { if (skipped) skipped->push_back(raw); continue; }
        s.beats.push_back(b);
        placed.back().push_back(has);
    }
    finish();
    // Drop structures with no beats.
    out.erase(std::remove_if(out.begin(), out.end(), [](const Structure& s) { return s.beats.empty(); }), out.end());
    return out;
}

BookStructure bookStructure(const Library& lib, const Id& book) {
    BookStructure out;
    const json j = parseObj(lib.setting("structure:" + book));
    out.templateId = j.value("template", "");
    if (j.contains("beats") && j["beats"].is_object())
        for (auto& [beat, v] : j["beats"].items()) {
            std::vector<Id> ids;
            if (v.is_string() && !v.get<std::string>().empty()) ids.push_back(v.get<std::string>());
            else if (v.is_array())
                for (auto& x : v) if (x.is_string() && !x.get<std::string>().empty()) ids.push_back(x.get<std::string>());
            if (!ids.empty()) out.beats[beat] = ids;
        }
    if (j.contains("notes") && j["notes"].is_object())
        for (auto& [beat, v] : j["notes"].items())
            if (v.is_string() && !v.get<std::string>().empty()) out.notes[beat] = v.get<std::string>();
    return out;
}

bool setBookStructure(Library& lib, const Id& book, const BookStructure& s) {
    json beats = json::object(), notes = json::object();
    for (auto& [k, v] : s.beats) if (!v.empty()) beats[k] = v;
    for (auto& [k, v] : s.notes) if (!v.empty()) notes[k] = v;
    json j = {{"template", s.templateId}, {"beats", beats}};
    if (!notes.empty()) j["notes"] = notes;
    return lib.setSetting("structure:" + book, j.dump());
}

// ------------------------------------------------------------------ plot threads

const Thread* Threads::find(const std::string& id) const {
    for (auto& t : threads) if (t.id == id) return &t;
    return nullptr;
}

const Thread* Threads::named(const std::string& name) const {
    const std::string n = lower(trim(name));
    for (auto& t : threads) if (lower(trim(t.name)) == n) return &t;
    return nullptr;
}

bool Threads::has(const Id& node, const std::string& thread) const {
    auto it = nodes.find(node);
    return it != nodes.end() && std::find(it->second.begin(), it->second.end(), thread) != it->second.end();
}

Threads threadsOf(const Library& lib, const Id& book) {
    Threads out;
    const json j = parseObj(lib.setting("threads:" + book));
    if (j.contains("threads") && j["threads"].is_array())
        for (auto& t : j["threads"])
            if (t.is_object() && !t.value("id", "").empty())
                out.threads.push_back({t.value("id", ""), t.value("name", ""), t.value("colour", ""), t.value("about", "")});
    if (j.contains("nodes") && j["nodes"].is_object())
        for (auto& [node, v] : j["nodes"].items()) {
            if (!v.is_array()) continue;
            std::vector<std::string> ids;
            for (auto& x : v)
                if (x.is_string() && out.find(x.get<std::string>())) ids.push_back(x.get<std::string>());
            if (!ids.empty()) out.nodes[node] = ids;
        }
    for (size_t i = 0; i < out.threads.size(); ++i)
        if (out.threads[i].colour.empty()) out.threads[i].colour = threadColour(i);
    return out;
}

bool setThreads(Library& lib, const Id& book, const Threads& t) {
    json threads = json::array(), nodes = json::object();
    for (auto& x : t.threads) threads.push_back({{"id", x.id}, {"name", x.name}, {"colour", x.colour}, {"about", x.about}});
    for (auto& [node, ids] : t.nodes) {
        std::vector<std::string> keep;
        for (auto& id : ids) if (t.find(id) && std::find(keep.begin(), keep.end(), id) == keep.end()) keep.push_back(id);
        if (!keep.empty()) nodes[node] = keep;
    }
    return lib.setSetting("threads:" + book, json{{"threads", threads}, {"nodes", nodes}}.dump());
}

std::string newThreadId(const Threads& t) {
    for (int i = (int)t.threads.size() + 1;; ++i) {
        const std::string id = "t" + std::to_string(i);
        if (!t.find(id)) return id;
    }
}

std::string threadColour(size_t n) {
    static const char* palette[] = {"#D9534F", "#2E86C1", "#28A745", "#E08E0B", "#8E44AD", "#16A085", "#D35490", "#7F8C3D", "#5D6D7E", "#C0703A"};
    return palette[n % (sizeof palette / sizeof *palette)];
}

std::string threadsText(const Library& lib, const Id& book, const Threads& t) {
    const auto chapters = storyChapters(lib, book);
    std::map<Id, int> number;
    for (size_t i = 0; i < chapters.size(); ++i) number[chapters[i]->id] = (int)i + 1;
    std::string out;
    for (auto& th : t.threads) {
        if (!out.empty()) out += "\n";
        out += "Thread: " + th.name + "\n";
        if (!th.colour.empty()) out += "Colour: " + th.colour + "\n";
        if (!th.about.empty()) out += "About: " + th.about + "\n";
        std::vector<int> nums;
        std::vector<std::string> titles;
        for (const ManuscriptNode* n : lib.manuscriptOf(book)) {
            if (!t.has(n->id, th.id)) continue;
            auto it = number.find(n->id);
            if (it != number.end()) nums.push_back(it->second);
            else titles.push_back(n->title);
        }
        std::vector<std::string> parts;
        for (size_t i = 0; i < nums.size();) {
            size_t j = i;
            while (j + 1 < nums.size() && nums[j + 1] == nums[j] + 1) ++j;
            parts.push_back(j > i + 1 ? std::to_string(nums[i]) + "-" + std::to_string(nums[j]) : std::to_string(nums[i]));
            if (j == i + 1) parts.push_back(std::to_string(nums[j]));
            i = j + 1;
        }
        for (auto& s : titles) parts.push_back(s);
        if (!parts.empty()) {
            out += "Chapters: ";
            for (size_t i = 0; i < parts.size(); ++i) out += (i ? ", " : "") + parts[i];
            out += "\n";
        }
    }
    return out;
}

namespace {
// Chapter numbers, ranges or titles to nodes; titles not found go to `unknown`.
std::vector<Id> resolveChapters(const Library& lib, const Id& book, const std::string& list, std::vector<std::string>& unknown) {
    const auto chapters = storyChapters(lib, book);
    std::vector<Id> out;
    for (const std::string& item : splitList(list)) {
        std::string a = item, b;
        const size_t dash = item.find('-');
        if (dash != std::string::npos) { a = trim(item.substr(0, dash)); b = trim(item.substr(dash + 1)); }
        if (allDigits(a) && (b.empty() || allDigits(b)) && (dash == std::string::npos || !b.empty())) {
            int from = std::stoi(a), to = b.empty() ? from : std::stoi(b);
            if (to < from) std::swap(from, to);
            bool any = false;
            for (int k = from; k <= to; ++k)
                if (k >= 1 && k <= (int)chapters.size()) { out.push_back(chapters[k - 1]->id); any = true; }
            if (!any) unknown.push_back(item);
            continue;
        }
        const std::string want = lower(item);
        bool found = false;
        for (const ManuscriptNode* n : lib.manuscriptOf(book))
            if (lower(trim(n->title)) == want) { out.push_back(n->id); found = true; break; }
        if (!found) unknown.push_back(item);
    }
    return out;
}

void tag(Threads& t, const Id& node, const std::string& thread) {
    auto& v = t.nodes[node];
    if (std::find(v.begin(), v.end(), thread) == v.end()) v.push_back(thread);
}
}  // namespace

bool importThreads(Library& lib, const Id& book, const std::string& text, ThreadImport& out, bool chapterLists) {
    Threads t = threadsOf(lib, book);
    std::string current;   // id of the thread being read
    std::set<std::string> described;   // threads whose description this text has started (it replaces the old one)
    for (const std::string& raw : lines(text)) {
        std::string l = trim(raw);
        while (!l.empty() && (l[0] == '#' || l[0] == '-' || l[0] == '*')) l = trim(l.substr(1));
        if (l.empty()) continue;
        std::string v;
        if (field(l, {"thread", "plot thread", "subplot"}, v)) {
            if (v.empty()) { current.clear(); continue; }
            if (const Thread* had = t.named(v)) { current = had->id; ++out.updated; }
            else {
                Thread n{newThreadId(t), v, threadColour(t.threads.size()), ""};
                t.threads.push_back(n);
                current = n.id;
                ++out.added;
            }
            continue;
        }
        if (current.empty()) continue;
        Thread* th = nullptr;
        for (auto& x : t.threads) if (x.id == current) th = &x;
        if (!th) continue;
        if (field(l, {"colour", "color"}, v)) {
            if (!v.empty() && v[0] != '#') v = "#" + v;
            if (v.size() == 7) th->colour = v;
        } else if (field(l, {"about", "description", "notes"}, v)) {
            if (described.insert(current).second) th->about.clear();
            if (lower(trim(v)) != lower(trim(th->about))) th->about = th->about.empty() ? v : th->about + "\n" + v;
        } else if (field(l, {"chapters", "scenes", "in"}, v)) {
            if (!chapterLists) continue;
            for (const Id& n : resolveChapters(lib, book, v, out.unknown)) {
                if (!t.has(n, current)) ++out.tagged;
                tag(t, n, current);
            }
        } else {
            if (described.insert(current).second) th->about.clear();
            // A line repeating the description (as older copies of a plan have) isn't added twice.
            bool repeat = false;
            for (const std::string& had : lines(th->about)) repeat = repeat || lower(trim(had)) == lower(trim(l));
            if (!repeat) th->about = th->about.empty() ? l : th->about + "\n" + l;
        }
    }
    return setThreads(lib, book, t);
}

// ------------------------------------------------------------------ places and story events

std::map<Id, Id> nodePlaces(const Library& lib, const Id& book) {
    std::map<Id, Id> out;
    const json j = parseObj(lib.setting("nodeplaces:" + book));
    for (auto& [node, v] : j.items())
        if (v.is_string() && !v.get<std::string>().empty()) out[node] = v.get<std::string>();
    return out;
}

bool setNodePlace(Library& lib, const Id& book, const Id& node, const Id& place) {
    json j = parseObj(lib.setting("nodeplaces:" + book));
    if (place.empty()) j.erase(node);
    else j[node] = place;
    return lib.setSetting("nodeplaces:" + book, j.dump());
}

std::map<Id, std::string> nodeNotes(const Library& lib, const Id& book) {
    std::map<Id, std::string> out;
    const json j = parseObj(lib.setting("nodenotes:" + book));
    for (auto& [node, v] : j.items())
        if (v.is_string() && !v.get<std::string>().empty()) out[node] = v.get<std::string>();
    return out;
}

std::string nodeNote(const Library& lib, const Id& book, const Id& node) {
    const json j = parseObj(lib.setting("nodenotes:" + book));
    auto it = j.find(node);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

bool setNodeNote(Library& lib, const Id& book, const Id& node, const std::string& text) {
    json j = parseObj(lib.setting("nodenotes:" + book));
    if (trim(text).empty()) j.erase(node);
    else j[node] = text;
    return lib.setSetting("nodenotes:" + book, j.empty() ? std::string() : j.dump());
}

std::map<Id, std::vector<Id>> nodeCast(const Library& lib, const Id& book) {
    std::map<Id, std::vector<Id>> out;
    const json j = parseObj(lib.setting("nodecast:" + book));
    for (auto& [node, v] : j.items()) {
        if (!v.is_array()) continue;
        std::vector<Id> ids;
        for (auto& x : v)
            if (x.is_string() && !x.get<std::string>().empty() && std::find(ids.begin(), ids.end(), x.get<std::string>()) == ids.end())
                ids.push_back(x.get<std::string>());
        if (!ids.empty()) out[node] = std::move(ids);
    }
    return out;
}

bool setNodeCast(Library& lib, const Id& book, const Id& node, const std::vector<Id>& cast) {
    json j = parseObj(lib.setting("nodecast:" + book));
    json arr = json::array();
    for (const Id& id : cast)
        if (!id.empty() && std::find(arr.begin(), arr.end(), id) == arr.end() && arr.size() < 200) arr.push_back(id);
    if (arr.empty()) j.erase(node);
    else j[node] = arr;
    return lib.setSetting("nodecast:" + book, j.dump());
}

std::vector<Id> castOf(const Library& lib, const Id& book, const Id& node) {
    const auto all = nodeCast(lib, book);
    std::vector<Id> out;
    auto add = [&](const Id& n) {
        if (auto it = all.find(n); it != all.end())
            for (const Id& id : it->second) {
                const Entry* e = lib.entry(id);
                if (e && !e->deleted && std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id);
            }
    };
    add(node);
    // Its scenes, in order, and theirs.
    std::function<void(const Id&)> down = [&](const Id& parent) {
        for (const ManuscriptNode* c : lib.childrenOf(book, parent)) { add(c->id); down(c->id); }
    };
    down(node);
    return out;
}

std::map<Id, double> timelineEvents(const Library& lib, const Id& book) {
    std::map<Id, double> out;
    const json j = parseObj(lib.setting("timeline:" + book));
    if (j.contains("events") && j["events"].is_object())
        for (auto& [id, v] : j["events"].items())
            if (v.is_object() && v.contains("day") && v["day"].is_number()) out[id] = v["day"].get<double>();
    return out;
}

bool setTimelineEvent(Library& lib, const Id& book, const Id& entry, std::optional<double> day) {
    json j = parseObj(lib.setting("timeline:" + book));
    if (!j.contains("events") || !j["events"].is_object()) j["events"] = json::object();
    if (day) {
        // Keep its time of day (0.80).
        if (!j["events"].contains(entry) || !j["events"][entry].is_object()) j["events"][entry] = json::object();
        j["events"][entry]["day"] = *day;
    }
    else j["events"].erase(entry);
    return lib.setSetting("timeline:" + book, j.dump());
}

// A chapter's number in its title: "Chapter 12", "Chapter 12: Ashes", "Ch. 12", "12", "12. Ashes", "12: Ashes"; 0 if none.
int titleNumber(const std::string& title) {
    std::string t = lower(trim(title));
    for (const char* w : {"chapter", "chap.", "chap", "ch."}) {
        const std::string ws = w;
        if (t.rfind(ws, 0) == 0 && (t.size() == ws.size() || !std::isalpha((unsigned char)t[ws.size()]))) {
            t = trim(t.substr(ws.size()));
            break;
        }
    }
    size_t e = 0;
    while (e < t.size() && std::isdigit((unsigned char)t[e])) ++e;
    if (e == 0 || e > 6) return 0;
    if (e < t.size() && std::isalnum((unsigned char)t[e])) return 0;   // "12th", "3rd"
    return std::stoi(t.substr(0, e));
}

// A title without a leading "Chapter 12:" or "12." and in lower case ("Ashes and Embers"); "" if it's only a number.
std::string titleCore(const std::string& title) {
    std::string t = trim(title);
    if (titleNumber(t) > 0) {
        std::string l = lower(t);
        size_t i = 0;
        for (const char* w : {"chapter", "chap.", "chap", "ch."}) {
            const std::string ws = w;
            if (l.rfind(ws, 0) == 0) { i = ws.size(); break; }
        }
        while (i < t.size() && !std::isdigit((unsigned char)t[i])) ++i;
        while (i < t.size() && std::isdigit((unsigned char)t[i])) ++i;
        while (i < t.size() && (t[i] == ':' || t[i] == '.' || t[i] == '-' || t[i] == ' ' || t[i] == ',' || (unsigned char)t[i] == 0xE2)) {
            if ((unsigned char)t[i] == 0xE2 && i + 2 < t.size()) i += 3;   // an en or em dash
            else ++i;
        }
        t = t.substr(std::min(i, t.size()));
    }
    return lower(trim(t));
}

// What a title is matched by (0.62): its core with any marks or symbols around it taken off ("1. 🗡 Steel and Snow" and
// "Steel and Snow" are both "steel and snow"), or "#13" when it's only a number ("13. Chapter 13", "Chapter 13").
// A title's punctuation and spacing made plain (0.94): curly and straight apostrophes and quotation marks are one
// (and left out, so "Readers' Guide" is "Reader's Guide"), dashes are hyphens, and any run of spaces (non-breaking,
// thin, tabs) is one space. Only for matching; titles themselves are never changed.
std::string plainPunctuation(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        unsigned cp = c;
        size_t len = 1;
        if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) { len = 2; cp = ((c & 0x1Fu) << 6) | (s[i + 1] & 0x3F); }
        else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) { len = 3; cp = ((c & 0x0Fu) << 12) | ((s[i + 1] & 0x3Fu) << 6) | (s[i + 2] & 0x3F); }
        else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) len = 4;
        const bool quote = cp == '\'' || cp == '"' || cp == '`' || cp == 0x00B4 || cp == 0x02BC || cp == 0x00AB || cp == 0x00BB ||
                           (cp >= 0x2018 && cp <= 0x201F) || cp == 0x2032 || cp == 0x2033 || cp == 0x2039 || cp == 0x203A;
        const bool dash = (cp >= 0x2010 && cp <= 0x2015) || cp == 0x2212;
        const bool space = cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n' || cp == 0x00A0 || (cp >= 0x2000 && cp <= 0x200B) ||
                           cp == 0x202F || cp == 0x205F || cp == 0x3000;
        if (quote) {}
        else if (dash) o += '-';
        else if (space) { if (!o.empty() && o.back() != ' ') o += ' '; }
        else o.append(s, i, len);
        i += len;
    }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    if (!o.empty() && o.front() == ' ') o.erase(0, 1);
    return o;
}

std::string matchKey(const std::string& title) {
    std::string t = plainPunctuation(title);
    for (int round = 0; round < 3; ++round) {
        const int num = titleNumber(t);
        std::string core = titleCore(t);
        // Leading and trailing marks: punctuation, and symbols such as emoji, dingbats, arrows and the like.
        auto symbolAt = [&](size_t i, size_t& len) {
            const unsigned char c = (unsigned char)core[i];
            if (c < 0x80) { len = 1; return !std::isalnum(c); }
            unsigned cp = 0;
            if ((c & 0xE0) == 0xC0 && i + 1 < core.size()) { len = 2; cp = ((c & 0x1Fu) << 6) | (core[i + 1] & 0x3F); }
            else if ((c & 0xF0) == 0xE0 && i + 2 < core.size()) { len = 3; cp = ((c & 0x0Fu) << 12) | ((core[i + 1] & 0x3Fu) << 6) | (core[i + 2] & 0x3F); }
            else if ((c & 0xF8) == 0xF0 && i + 3 < core.size()) {
                len = 4;
                cp = ((c & 0x07u) << 18) | ((core[i + 1] & 0x3Fu) << 12) | ((core[i + 2] & 0x3Fu) << 6) | (core[i + 3] & 0x3F);
            } else { len = 1; return true; }
            return (cp >= 0x2000 && cp <= 0x2BFF) || (cp >= 0x1F000 && cp <= 0x1FAFF) || (cp >= 0xE000 && cp <= 0xF8FF) ||
                   (cp >= 0xFE00 && cp <= 0xFE0F) || cp == 0x00B7 || cp == 0x00A0 || (cp >= 0x3000 && cp <= 0x303F);
        };
        size_t a = 0, len = 0;
        while (a < core.size() && symbolAt(a, len)) a += len;
        core = core.substr(a);
        // Trailing: walk forward, remembering where the last letter or digit ended.
        size_t end = 0;
        for (size_t i = 0; i < core.size();) {
            const bool sym = symbolAt(i, len);
            i += len;
            if (!sym) end = i;
        }
        core = core.substr(0, end);
        std::string squeezed;
        for (char c : core) if (!(c == ' ' && (squeezed.empty() || squeezed.back() == ' '))) squeezed += c;
        while (!squeezed.empty() && squeezed.back() == ' ') squeezed.pop_back();
        if (squeezed.empty()) return num > 0 ? "#" + std::to_string(num) : std::string();
        if (squeezed == lower(trim(t))) return squeezed;
        t = squeezed;   // again, for "13. Chapter 13"
    }
    return lower(trim(t));
}

// A line that starts a numbered chapter: "Chapter 3", "Chapter 3: Ashes", "Chapter 12 - The Wall" (not "Chapter 3 ends
// with…", which is a sentence).
bool numberedChapter(const std::string& line) {
    const std::string l = lower(trim(line));
    if (l.rfind("chapter ", 0) != 0) return false;
    size_t i = 8;
    while (i < l.size() && l[i] == ' ') ++i;
    const size_t d = i;
    while (i < l.size() && std::isdigit((unsigned char)l[i])) ++i;
    if (i == d || i - d > 4) return false;
    while (i < l.size() && l[i] == ' ') ++i;
    return i == l.size() || l[i] == ':' || l[i] == '.' || l[i] == '-' || (unsigned char)l[i] == 0xE2;
}

// ------------------------------------------------------------------ outlines

// Goals, the revision checklist and set-ups in a plan (0.121); defined at the end.
static std::string extrasHeaderText(const Library& lib, const Id& book);
static std::string revisionDoneLine(const Library& lib, const Id& book, const Id& node);
static bool isSetupLine(const std::string& line);
static bool isSetupField(const std::string& line);

std::vector<OutlineItem> parseOutline(const std::string& text, std::string* structure) {
    const auto ls = lines(text);
    // Heading levels in use, for markdown outlines.
    std::set<int> levels;
    auto headingLevel = [](const std::string& l) {
        int n = 0;
        while (n < (int)l.size() && l[n] == '#') ++n;
        return n > 0 && n < (int)l.size() && l[n] == ' ' ? n : 0;
    };
    for (auto& raw : ls) if (int h = headingLevel(trim(raw))) levels.insert(h);
    std::vector<int> lv(levels.begin(), levels.end());
    auto kindOfLevel = [&](int h) {
        const int i = int(std::find(lv.begin(), lv.end(), h) - lv.begin());
        if (lv.size() >= 3) return i == 0 ? NodeKind::Part : i == 1 ? NodeKind::Chapter : NodeKind::Scene;
        if (lv.size() == 2) return i == 0 ? NodeKind::Chapter : NodeKind::Scene;
        return NodeKind::Chapter;
    };

    std::vector<OutlineItem> out;
    bool blank = false;
    bool endOfPart = false;   // "End of part": the next chapter stands outside any part (0.85)
    for (const std::string& raw : ls) {
        std::string l = trim(raw);
        if (l.empty()) { blank = true; continue; }
        {
            std::string k = lower(l);
            while (!k.empty() && (k.back() == '.' || k.back() == ':')) k.pop_back();
            if (k == "end of part" || k == "end of the part" || k == "(end of part)" || k == "no part") { endOfPart = true; blank = false; continue; }
        }
        std::string v;
        std::optional<NodeKind> starts;
        std::string title;
        if (int h = headingLevel(l)) {
            std::string rest = trim(l.substr(h));
            // "## Chapter: The Forge" in a heading counts by its word.
            if (field(rest, {"part"}, v)) starts = NodeKind::Part, title = v;
            else if (field(rest, {"chapter"}, v)) starts = NodeKind::Chapter, title = v;
            else if (field(rest, {"scene"}, v)) starts = NodeKind::Scene, title = v;
            else starts = kindOfLevel(h), title = rest;
        } else if (field(l, {"part"}, v)) starts = NodeKind::Part, title = v;
        else if (field(l, {"chapter"}, v)) starts = NodeKind::Chapter, title = v;
        else if (numberedChapter(l)) starts = NodeKind::Chapter, title = l;   // "Chapter 3: Ashes", "Chapter 12" (0.54)
        else if (field(l, {"scene"}, v)) starts = NodeKind::Scene, title = v;
        if (starts) {
            OutlineItem it;
            it.kind = *starts;
            it.title = title;
            if (*starts == NodeKind::Chapter) { it.outsidePart = endOfPart; endOfPart = false; }
            else if (*starts == NodeKind::Part) endOfPart = false;
            out.push_back(it);
            blank = false;
            continue;
        }
        if (field(l, {"book structure", "structure used"}, v)) { if (structure) *structure = v; continue; }
        if (out.empty()) continue;   // text before the first part or chapter
        OutlineItem& it = out.back();
        if (field(l, {"viewpoint", "pov", "point of view"}, v)) it.viewpoint = v;
        else if (field(l, {"status"}, v)) it.status = v;
        else if (field(l, {"target pages", "pages", "page target"}, v)) {
            std::string digits;
            for (char c : v) if (std::isdigit((unsigned char)c)) digits += c; else if (c != ',' && c != ' ' && c != '.') break;
            if (!digits.empty() && digits.size() < 7) it.targetPages = std::stoll(digits);
        } else if (field(l, {"target", "words", "target words"}, v)) {
            std::string digits;
            for (char c : v) if (std::isdigit((unsigned char)c)) digits += c; else if (c != ',' && c != ' ' && c != '.') break;
            if (!digits.empty() && digits.size() < 10) it.target = std::stoll(digits);
        } else if (field(l, {"threads", "thread", "plot threads"}, v)) {
            for (auto& s : splitList(v)) it.threads.push_back(s);
        } else if (field(l, {"beat", "beats"}, v)) {
            for (auto& x : splitList(v)) it.beats.push_back(x);
        } else if (field(l, {"when"}, v)) it.when = v;
        else if (field(l, {"time", "time of day"}, v)) {
            // A clock time (0.75) or a named time of day (0.80), worked out against the book's calendar on import;
            // anything else is still words for when it happens.
            it.time = v;
        }
        else if (field(l, {"place", "where", "setting", "location"}, v)) it.place = v;
        else if (it.kind == NodeKind::Scene && field(l, {"position", "scene number"}, v) && !v.empty() && std::isdigit((unsigned char)v[0]))
            it.position = std::atoi(v.c_str());   // its place in the chapter's text (0.110)
        else if (field(l, {"notes", "note"}, v)) {
            // Notes (0.90): a line each paragraph.
            if (!v.empty()) it.notes += (it.notes.empty() ? "" : "\n\n") + v;
        }
        else if (it.kind != NodeKind::Scene && field(l, {"matter"}, v) &&
                 (lower(v) == "front" || lower(v) == "back" || lower(v) == "story" || lower(v) == "front matter" || lower(v) == "back matter")) {
            it.matter = lower(v).rfind("front", 0) == 0 ? 1 : lower(v).rfind("back", 0) == 0 ? 2 : 0;
            // Front and back matter are always chapters (0.94). In a plan of headings, "# Reader's Guide" at the parts'
            // level with "Matter: back" is that chapter, standing outside any part, never a part of its own.
            if (it.kind == NodeKind::Part) {
                if (it.matter == 0) it.matter = -1;
                else { it.kind = NodeKind::Chapter; it.outsidePart = true; }
            }
        }
        else if (field(l, {"revision done", "revised for", "revision"}, v)) { it.revisionDone = v; it.hasRevisionDone = true; }   // (0.121)
        else if (field(l, {"characters", "characters present", "present", "cast", "who", "who's there", "in it", "creatures"}, v)) {
            for (auto& x : splitList(v)) it.cast.push_back(x);
        } else {
            if (field(l, {"synopsis", "summary"}, v)) l = v;
            if (l.empty()) continue;
            if (!it.synopsis.empty()) it.synopsis += blank ? "\n\n" : "\n";
            it.synopsis += l;
        }
        blank = false;
    }
    return out;
}

std::string outlineText(const Library& lib, const Id& book) {
    const Threads th = threadsOf(lib, book);
    const json tl = parseObj(lib.setting("timeline:" + book));
    std::string unit = tl.value("unit", "day");
    if (unit != "week" && unit != "month" && unit != "year") unit = "day";
    // The structure it follows, and which beats each chapter carries.
    const BookStructure bs = bookStructure(lib, book);
    const auto all = allStructures(lib, structureScope(lib, book));
    const Structure* st = findStructure(all, bs.templateId);
    std::map<Id, std::vector<std::string>> beatsOf;
    if (st)
        for (auto& b : st->beats) {
            auto it = bs.beats.find(b.id);
            if (it != bs.beats.end()) for (auto& n : it->second) beatsOf[n].push_back(b.name);
        }
    const auto places = nodePlaces(lib, book);
    const auto casts = nodeCast(lib, book);
    const auto notes = nodeNotes(lib, book);
    // The world's calendar, when the timeline is in its dates (0.75).
    const cal::Calendar calendar = cal::calendarOfBook(lib, book);
    const cal::StorySpan span = cal::storySpan(lib, book);
    const bool inDates = span.on && !calendar.empty();
    std::string out;
    // What sort of book it is, and its place in each series (0.76).
    if (const Book* b = lib.book(book)) {
        if (const auto t = lib.bookType(b->type)) out += "Book type: " + t->name + "\n";
        for (const Series* sr : lib.seriesOfBook(book))
            if (const Membership* m = lib.membership(sr->id, book)) {
                std::string line = "Series: " + sr->name;
                if (!m->number.empty()) line += ", Book " + m->number;
                line += lib.placementPhrase(*m);
                out += line + "\n";
            }
    }
    out += extrasHeaderText(lib, book);   // goal, deadline, checklist (0.121)
    if (st) {
        out += "Book structure: " + st->name + "\n";
        // Each beat's notes (0.85), a line each.
        for (auto& b : st->beats)
            if (auto nt = bs.notes.find(b.id); nt != bs.notes.end() && !trim(nt->second).empty())
                for (auto& l : lines(nt->second))
                    if (!trim(l).empty()) out += "Beat note: " + b.name + ": " + trim(l) + "\n";
    }
    bool inPart = false;
    for (const ManuscriptNode* n : lib.manuscriptOf(book)) {
        if (!out.empty()) out += "\n";
        // A chapter at the top level after a part stands outside it (0.85).
        if (n->kind == NodeKind::Part) inPart = true;
        else if (n->kind == NodeKind::Chapter && n->parentId.empty() && inPart) { out += "End of part\n\n"; inPart = false; }
        out += std::string(n->kind == NodeKind::Part ? "Part: " : n->kind == NodeKind::Chapter ? "Chapter: " : "Scene: ") + n->title + "\n";
        if (!n->povId.empty())
            if (const Entry* e = lib.entry(n->povId)) out += "Viewpoint: " + e->name + "\n";
        if (n->kind != NodeKind::Part) out += std::string("Status: ") + label(n->status) + "\n";
        if (n->targetWords > 0) out += "Target: " + std::to_string(n->targetWords) + "\n";
        if (n->targetPages > 0 && n->kind != NodeKind::Part) out += "Target pages: " + std::to_string(n->targetPages) + "\n";
        if (n->kind == NodeKind::Chapter && n->matter == 1) out += "Matter: front\n";
        if (n->kind == NodeKind::Chapter && n->matter == 2) out += "Matter: back\n";
        if (auto pl = places.find(n->id); pl != places.end())
            if (const Entry* e = lib.entry(pl->second); e && !e->deleted) out += "Place: " + e->name + "\n";
        if (auto cs = casts.find(n->id); cs != casts.end()) {
            std::string names;
            for (const Id& id : cs->second)
                if (const Entry* e = lib.entry(id); e && !e->deleted) names += (names.empty() ? "" : ", ") + e->name;
            if (!names.empty()) out += "Characters: " + names + "\n";
        }
        auto it = th.nodes.find(n->id);
        if (it != th.nodes.end()) {
            std::string names;
            for (auto& id : it->second)
                if (const Thread* t = th.find(id)) names += (names.empty() ? "" : ", ") + t->name;
            if (!names.empty()) out += "Threads: " + names + "\n";
        }
        if (auto b = beatsOf.find(n->id); b != beatsOf.end()) {
            std::string names;
            for (auto& x : b->second) names += (names.empty() ? "" : ", ") + x;
            out += "Beat: " + names + "\n";
        }
        if (tl.contains("nodes") && tl["nodes"].is_object() && tl["nodes"].contains(n->id)) {
            const json& v = tl["nodes"][n->id];
            std::string when;
            if (v.contains("day") && v["day"].is_number()) {
                if (inDates) {
                    when = cal::formatDate(calendar, cal::fromDay(calendar, span.start + (std::int64_t)std::floor(v["day"].get<double>())));
                } else {
                    char buf[32];
                    std::snprintf(buf, sizeof buf, "%g", v["day"].get<double>());
                    std::string u = unit;
                    u[0] = (char)std::toupper((unsigned char)u[0]);
                    when = u + " " + buf;
                }
            }
            const std::string words = v.value("when", "");
            if (!words.empty()) when += (when.empty() ? "" : inDates ? "; " : ", ") + words;   // a date may hold a comma
            if (!when.empty()) out += "When: " + when + "\n";
            if (v.contains("time") && v["time"].is_number_integer() && v["time"].get<int>() >= 0)
                out += "Time: " + cal::formatTime(calendar, v["time"].get<int>()) + "\n";
            else if (v.contains("part") && v["part"].is_string() && !v["part"].get<std::string>().empty())
                out += "Time: " + lower(v["part"].get<std::string>()) + "\n";
        }
        if (auto nt = notes.find(n->id); nt != notes.end())
            for (auto& l : lines(nt->second))
                if (!trim(l).empty()) out += "Notes: " + trim(l) + "\n";
        if (n->kind == NodeKind::Chapter) out += revisionDoneLine(lib, book, n->id);   // (0.121)
        if (!n->synopsis.empty()) out += n->synopsis + "\n";
        // A chapter whose scenes are made by scene breaks (0.110): each scene with its position, so a plan can name,
        // date and give a viewpoint to scenes already written.
        if (n->kind == NodeKind::Chapter) {
            bool pages = false;
            for (const ManuscriptNode* c : lib.childrenOf(book, n->id)) if (c->kind == NodeKind::Scene && !c->deleted) pages = true;
            if (!pages)
                for (const dates::Scene& sc : dates::scenesOf(lib, *n)) {
                    out += "\nScene: " + (sc.name.empty() ? "Scene " + std::to_string(sc.number) : sc.name) + "\n";
                    out += "Position: " + std::to_string(sc.number) + "\n";
                    if (!sc.pov.empty())
                        if (const Entry* e = lib.entry(sc.pov); e && !e->deleted) out += "Viewpoint: " + e->name + "\n";
                    if (sc.dated) {
                        if (inDates) out += "When: " + cal::formatDate(calendar, cal::fromDay(calendar, span.start + (std::int64_t)std::floor(sc.day))) + "\n";
                        else {
                            char buf[32];
                            std::snprintf(buf, sizeof buf, "%g", sc.day);
                            std::string u = unit;
                            u[0] = (char)std::toupper((unsigned char)u[0]);
                            out += "When: " + u + " " + buf + "\n";
                        }
                        if (sc.time.minutes >= 0) out += "Time: " + cal::formatTime(calendar, sc.time.minutes) + "\n";
                        else if (!sc.time.part.empty()) out += "Time: " + lower(sc.time.part) + "\n";
                    }
                }
        }
    }
    return out;
}

namespace {
// A plan's scene for a chapter whose scenes are made by scene breaks (0.110): its number in the text, by "Position:",
// else by name, else by a "Scene 3" title, else the next one not yet taken; 0 when the text has no room for it.
int sceneInText(const std::vector<dates::Scene>& scenes, const OutlineItem& it, std::set<int>& taken) {
    auto free = [&](int k) { return k >= 1 && k <= (int)scenes.size() && !taken.count(k); };
    int k = 0;
    if (it.position > 0 && free(it.position)) k = it.position;
    if (!k)
        for (const auto& sc : scenes)
            if (!sc.name.empty() && lower(trim(sc.name)) == lower(trim(it.title)) && free(sc.number)) { k = sc.number; break; }
    if (!k) {
        const std::string t = lower(trim(it.title));
        if (t.rfind("scene ", 0) == 0 && t.size() > 6 && t.find_first_not_of("0123456789", 6) == std::string::npos && free(std::atoi(t.c_str() + 6)))
            k = std::atoi(t.c_str() + 6);
    }
    if (!k)
        for (const auto& sc : scenes) if (free(sc.number)) { k = sc.number; break; }
    if (k) taken.insert(k);
    return k;
}
bool isDefaultSceneTitle(const std::string& title) {
    const std::string t = lower(trim(title));
    return t.rfind("scene ", 0) == 0 && t.size() > 6 && t.find_first_not_of("0123456789", 6) == std::string::npos;
}
}  // namespace

namespace {
// How a plan's parts, chapters and scenes are matched to the book's (0.54, 0.62; shared by the import and its preview
// in 0.94). By title, or by its key ("1. 🗡 Steel and Snow" is "Steel and Snow"; "Reader’s Guide" is "Reader's Guide";
// "13. Chapter 13" is "Chapter 13"), the copy with most written first; else a chapter by its number among the story's
// chapters, when its title names no other chapter.
struct PlanMatcher {
    // Copies, not pointers into the library: the import makes parts and chapters as it goes, and the library's list of
    // them can move in memory when it grows (0.94; before, a big book's later chapters could fail to match).
    struct Had { Id id; std::string title; int matter = 0; };
    std::vector<Had> partsHad, chaptersHad, storyChapters;   // titles match any chapter; numbers count the story's
    std::set<Id> used;
    std::map<Id, std::int64_t> words;   // words in each, with everything inside it: among copies, the one with writing wins
    PlanMatcher(const Library& lib, const Id& book) {
        const auto all = lib.manuscriptOf(book);
        for (const ManuscriptNode* n : all) {
            if (n->kind == NodeKind::Part) partsHad.push_back({n->id, n->title, 0});
            else if (n->kind == NodeKind::Chapter) {
                chaptersHad.push_back({n->id, n->title, n->matter});
                if (n->matter == 0) storyChapters.push_back(chaptersHad.back());
            }
        }
        for (auto it = all.rbegin(); it != all.rend(); ++it) {
            words[(*it)->id] += (*it)->wordCount;
            if (!(*it)->parentId.empty()) words[(*it)->parentId] += words[(*it)->id];
        }
    }
    static std::vector<Had> copies(const std::vector<const ManuscriptNode*>& nodes) {
        std::vector<Had> v;
        for (const ManuscriptNode* n : nodes) v.push_back({n->id, n->title, n->matter});
        return v;
    }
    Id match(const std::vector<Had>& pool, const std::string& title, bool byNumber) {
        const std::vector<Had>& numbered = &pool == &chaptersHad ? storyChapters : pool;
        const std::string want = lower(trim(title)), key = matchKey(title);
        const Had* best = nullptr;
        bool bestExact = false;
        for (const Had& n : pool) {
            if (used.count(n.id)) continue;
            const bool exact = lower(trim(n.title)) == want;
            if (!exact && (key.empty() || matchKey(n.title) != key)) continue;
            if (!best || words[n.id] > words[best->id] || (words[n.id] == words[best->id] && exact && !bestExact)) { best = &n; bestExact = exact; }
        }
        if (best) return best->id;
        if (byNumber)
            if (const int num = titleNumber(title); num > 0 && num <= (int)numbered.size() && !used.count(numbered[(size_t)num - 1].id)) {
                // By number only when the title names no other chapter of the book.
                bool namesAnother = false;
                const std::string core = key.empty() || key[0] == '#' ? std::string() : key;
                if (!core.empty())
                    for (const Had& n : pool) namesAnother = namesAnother || matchKey(n.title) == core;
                if (!namesAnother) return numbered[(size_t)num - 1].id;
            }
        return {};
    }
    // A part in the plan that the book has as front or back matter (0.94): "# Reader's Guide" in a plan of headings
    // without a Matter: line, when the book has no part of that name. It's that chapter, so no part is made for it.
    bool isMatterChapter(const OutlineItem& it) {
        if (it.kind != NodeKind::Part) return false;
        const std::string want = lower(trim(it.title)), key = matchKey(it.title);
        auto same = [&](const Had& n) { return !used.count(n.id) && (lower(trim(n.title)) == want || (!key.empty() && matchKey(n.title) == key)); };
        for (const Had& n : partsHad) if (same(n)) return false;
        for (const Had& n : chaptersHad) if (n.matter != 0 && same(n)) return true;
        return false;
    }
};
}  // namespace

bool importOutline(Library& lib, const Id& book, const std::string& text, OutlineImport& out, const std::string& scopeIn, const PlanMerge* merge) {
    const Book* b = lib.book(book);
    if (!b) return false;
    const bool mergeOn = merge && merge->on;
    std::string structureName;
    const auto items = parseOutline(text, &structureName);
    // The structure the book follows: named here, or the one it has.
    const std::string scope = scopeIn.empty() ? structureScope(lib, book) : scopeIn;
    const auto structures = allStructures(lib, scope);
    BookStructure bs = bookStructure(lib, book);
    bool bsChanged = false;
    if (!structureName.empty()) {
        const Structure* found = nullptr;
        for (auto& x : structures) if (lower(x.name) == lower(structureName) || x.id == structureName) { found = &x; break; }
        if (found) {
            if (bs.templateId != found->id) { bs = BookStructure{}; bs.templateId = found->id; }
            out.structure = found->name;
            bsChanged = true;
        } else out.unknownStructure = true;
    }
    // An outline with no "Book structure:" line replaces the book's structure with none (0.83), as blank details clear.
    if (!mergeOn && structureName.empty() && !items.empty() && !bs.templateId.empty()) {
        const Structure* had = findStructure(structures, bs.templateId);
        out.removedStructure = had ? had->name : bs.templateId;
        bs = BookStructure{};
        bsChanged = true;
    }
    const Structure* st = findStructure(structures, bs.templateId);
    // "Beat note: Midpoint: …" lines (0.85): each beat's notes, replacing the beat's notes when given.
    if (st) {
        std::map<std::string, std::string> notes;
        for (const std::string& raw : lines(text)) {
            std::string v;
            if (!field(trim(raw), {"beat note", "beat notes"}, v)) continue;
            const size_t colon = v.find(':');
            if (colon == std::string::npos) continue;
            const std::string beat = lower(trim(v.substr(0, colon))), note = trim(v.substr(colon + 1));
            for (auto& b : st->beats)
                if (lower(b.name) == beat || lower(b.id) == beat) {
                    std::string& n = notes[b.id];
                    if (!note.empty()) n += (n.empty() ? "" : "\n") + note;
                    break;
                }
        }
        for (auto& [id, n] : notes) {
            if (n.empty()) bs.notes.erase(id);
            else bs.notes[id] = n;
            bsChanged = true;
        }
    }
    if (items.empty()) {
        if (bsChanged) setBookStructure(lib, book, bs);
        return bsChanged;
    }
    const auto people = lib.entriesOf(b->worldId, b->worldId.empty() ? book : Id{});
    auto person = [&](const std::string& name) -> Id {
        const std::string n = lower(trim(name));
        for (const Entry* e : people) if (lower(e->name) == n) return e->id;
        for (const Entry* e : people) for (auto& a : e->aliases) if (lower(trim(a)) == n) return e->id;
        // A first name alone: "Tom" for "Tom Smith", if only one fits.
        Id one;
        int count = 0;
        for (const Entry* e : people) {
            const std::string en = lower(e->name);
            if (e->kind == "character" && en.rfind(n + " ", 0) == 0) { one = e->id; ++count; }
        }
        return count == 1 ? one : Id{};
    };
    auto placeNamed = [&](const std::string& name) -> Id {
        const std::string n = lower(trim(name));
        for (const Entry* e : people)
            if ((e->kind == "place" || e->kind == "realm") && lower(e->name) == n) return e->id;
        for (const Entry* e : people)
            if (e->kind == "place" || e->kind == "realm")
                for (auto& a : e->aliases) if (lower(trim(a)) == n) return e->id;
        return {};
    };
    Threads th = threadsOf(lib, book);
    json tl = parseObj(lib.setting("timeline:" + book));
    const cal::Calendar calendar = cal::calendarOfBook(lib, book);   // dates in "When:" lines (0.75)
    if (!tl.contains("nodes") || !tl["nodes"].is_object()) tl["nodes"] = json::object();
    const bool hadUnit = tl.contains("unit");
    PlanMatcher matcher(lib, book);
    auto matchIn = [&](const std::vector<PlanMatcher::Had>& pool, const std::string& title, bool byNumber) -> Id {
        return matcher.match(pool, title, byNumber);
    };
    const auto& partsHad = matcher.partsHad;
    const auto& chaptersHad = matcher.chaptersHad;
    auto& used = matcher.used;
    auto& words = matcher.words;
    // The plan replaces the book's plan (0.62): its threads, beats, places, who's there and times are set afresh from it.
    const auto before = lib.manuscriptOf(book);
    if (!mergeOn) {
        for (const ManuscriptNode* n : before) th.nodes.erase(n->id);
        bs.beats.clear();
        bsChanged = true;
    }
    int skipRank = -1;                // the one import: a new item left out leaves out what's inside it too
    std::map<int, Id> lastOfRank;     // the one import: the plan's previous part, chapter or scene (new ones go after it)
    auto rank = [](NodeKind k) { return k == NodeKind::Part ? 0 : k == NodeKind::Chapter ? 1 : 2; };
    size_t idx = (size_t)-1;
    std::vector<std::pair<Id, Id>> placed;   // each planned node and its parent, in the plan's order
    std::map<Id, std::set<int>> inTextTaken;   // scenes in the text already given a plan's scene (0.110)
    std::map<Id, int> inTextCount, newIntoWritten;
    Id part, chapter;
    for (const OutlineItem& planned : items) {
        ++idx;
        OutlineItem it = planned;
        if (matcher.isMatterChapter(it)) { it.kind = NodeKind::Chapter; it.outsidePart = true; }
        if (mergeOn) {
            if (skipRank >= 0 && rank(it.kind) > skipRank) continue;
            skipRank = -1;
        }
        const bool keepIt = !mergeOn || idx >= merge->keep.size() || merge->keep[idx];
        Id parent;
        if (it.kind == NodeKind::Chapter && it.outsidePart) { part.clear(); chapter.clear(); }
        if (it.kind == NodeKind::Chapter) parent = part;
        else if (it.kind == NodeKind::Scene) parent = !chapter.empty() ? chapter : part;
        // A scene of a chapter whose scenes are made by scene breaks (0.110): it goes onto the scene in the text.
        if (it.kind == NodeKind::Scene && !chapter.empty() && parent == chapter) {
            const ManuscriptNode* ch = lib.node(chapter);
            bool pages = false;
            for (const ManuscriptNode* c : lib.childrenOf(book, chapter)) if (c->kind == NodeKind::Scene && !c->deleted) pages = true;
            const auto scenes = ch && !pages ? dates::scenesOf(lib, *ch) : std::vector<dates::Scene>{};
            if (!scenes.empty()) {
                auto& taken = inTextTaken[chapter];
                const int k = sceneInText(scenes, it, taken);
                if (!keepIt) continue;
                if (!k) {
                    out.scenesNotAdded.push_back(ch->title + ": " + it.title);
                    continue;
                }
                dates::SceneSet set;
                set.name = isDefaultSceneTitle(it.title) ? std::string() : trim(it.title);
                if (k > 1) {
                    set.pov = it.viewpoint.empty() ? std::string() : person(it.viewpoint);
                    if (!it.viewpoint.empty() && set.pov->empty() &&
                        std::find(out.unknownViewpoints.begin(), out.unknownViewpoints.end(), it.viewpoint) == out.unknownViewpoints.end())
                        out.unknownViewpoints.push_back(it.viewpoint);
                    set.setDate = true;
                    const cal::StorySpan sp = cal::storySpan(lib, book);
                    std::string when = trim(it.when);
                    if (const size_t semi = when.find(';'); semi != std::string::npos) when = trim(when.substr(0, semi));
                    if (!when.empty() && !calendar.empty() && sp.on)
                        if (const auto d = cal::parseDate(calendar, when)) { set.dated = true; set.day = (double)(cal::toDay(calendar, *d) - sp.start); ++out.datesRead; }
                    if (!set.dated && lower(when).rfind("day ", 0) == 0) {
                        try { set.day = std::stod(when.substr(4)); set.dated = true; } catch (...) {}
                    }
                    if (set.dated && !it.time.empty())
                        if (const auto t = cal::parseTimeOfDay(calendar.empty() ? cal::gregorian() : calendar, it.time)) set.time = *t;
                }
                dates::setScene(lib, *ch, k, set);
                ++inTextCount[chapter];
                continue;
            }
        }
        Id id;
        bool renamed = false;
        if (mergeOn)
            if (auto f = merge->into.find(idx); f != merge->into.end())
                if (const ManuscriptNode* n = lib.node(f->second); n && !n->deleted) { id = n->id; renamed = true; }
        if (id.empty()) {
            if (it.kind == NodeKind::Part) id = matchIn(partsHad, it.title, false);
            else if (it.kind == NodeKind::Chapter) id = matchIn(chaptersHad, it.title, true);
            else if (!parent.empty()) id = matchIn(PlanMatcher::copies(lib.childrenOf(book, parent)), it.title, false);
        }
        if (!keepIt) {
            // Left alone: a match still holds the scenes after it; a new one is left out with them.
            if (id.empty()) { skipRank = rank(it.kind); continue; }
            used.insert(id);
            if (it.kind == NodeKind::Part) { part = id; chapter.clear(); lastOfRank.erase(1); lastOfRank.erase(2); }
            else if (it.kind == NodeKind::Chapter) { chapter = id; lastOfRank.erase(2); }
            lastOfRank[rank(it.kind)] = id;
            continue;
        }
        const bool isNew = id.empty();
        if (isNew) {
            if (mergeOn) {
                // After the plan's previous one of its kind, in the same part or chapter as that one when the plan
                // names none (a plan of chapters for a book in parts).
                Id after;
                if (auto f = lastOfRank.find(rank(it.kind)); f != lastOfRank.end())
                    if (const ManuscriptNode* prev = lib.node(f->second)) {
                        if (parent.empty() || prev->parentId == parent) { parent = prev->parentId; after = prev->id; }
                    }
                id = lib.createNode(book, parent, it.kind, it.title, after);
            } else id = lib.createNode(book, parent, it.kind, it.title);
            if (id.empty()) id = lib.createNode(book, {}, it.kind, it.title);
            if (id.empty()) continue;
            out.made.push_back(id);
            if (it.kind == NodeKind::Part) ++out.parts;
            else if (it.kind == NodeKind::Chapter) ++out.chapters;
            else {
                ++out.scenes;
                if (!parent.empty() && words[parent] > 0) ++newIntoWritten[parent];   // a new scene page in a chapter with writing (0.110)
            }
        } else {
            used.insert(id);
            out.updated.push_back(id);
            if (it.kind == NodeKind::Part) ++out.updatedParts;
            else if (it.kind == NodeKind::Chapter) ++out.updatedChapters;
            else ++out.updatedScenes;
        }
        if (it.kind == NodeKind::Part) { part = id; chapter.clear(); }
        else if (it.kind == NodeKind::Chapter) chapter = id;
        placed.push_back({id, parent});
        if (it.kind == NodeKind::Part) { lastOfRank.erase(1); lastOfRank.erase(2); }
        else if (it.kind == NodeKind::Chapter) lastOfRank.erase(2);
        lastOfRank[rank(it.kind)] = id;
        if (mergeOn) used.insert(id);
        ManuscriptNode n = *lib.node(id);
        if (renamed && !trim(it.title).empty()) n.title = it.title;   // a rename chosen in the review
        // The plan's say replaces what was there (0.62); only the status (how far the writing has got) and the title
        // (the manuscript's) stay when the plan doesn't give them. A new one starts as an outline.
        if (!mergeOn || !trim(it.synopsis).empty()) n.synopsis = it.synopsis;
        if (!it.status.empty())
            if (auto s = nodeStatusFrom(lower(trim(it.status)))) n.status = *s;
        if (isNew) {
            if (it.kind == NodeKind::Part) n.status = NodeStatus::Draft;
            else if (it.status.empty()) n.status = NodeStatus::Outline;
        }
        if (!mergeOn || it.target > 0) n.targetWords = it.target;
        if (!mergeOn || it.targetPages > 0) n.targetPages = it.targetPages;
        if (it.kind == NodeKind::Chapter && it.matter >= 0) n.matter = it.matter;
        if (!mergeOn || !it.viewpoint.empty()) n.povId.clear();
        if (!it.viewpoint.empty()) {
            n.povId = person(it.viewpoint);
            if (n.povId.empty() && std::find(out.unknownViewpoints.begin(), out.unknownViewpoints.end(), it.viewpoint) == out.unknownViewpoints.end())
                out.unknownViewpoints.push_back(it.viewpoint);
        }
        lib.updateNode(n);
        if (!mergeOn || !it.place.empty()) setNodePlace(lib, book, id, {});
        if (!mergeOn || !it.cast.empty()) setNodeCast(lib, book, id, {});
        if (!mergeOn || !trim(it.notes).empty()) setNodeNote(lib, book, id, it.notes);
        if (!mergeOn || !it.when.empty() || !it.time.empty()) tl["nodes"].erase(id);
        if (mergeOn && !it.threads.empty()) th.nodes.erase(id);
        if (mergeOn && !it.beats.empty())
            for (auto& [beatId, v] : bs.beats) v.erase(std::remove(v.begin(), v.end(), id), v.end());
        if (!it.place.empty()) {
            const Id pl = placeNamed(it.place);
            if (!pl.empty()) setNodePlace(lib, book, id, pl);
            else if (std::find(out.unknownPlaces.begin(), out.unknownPlaces.end(), it.place) == out.unknownPlaces.end())
                out.unknownPlaces.push_back(it.place);
        }
        if (!it.cast.empty()) {
            // Who's present: characters or creatures by name, other name or a first name only one has.
            std::vector<Id> cast;
            for (const std::string& name : it.cast) {
                Id who = person(name);
                if (const Entry* e = who.empty() ? nullptr : lib.entry(who); e && e->kind != "character" && e->kind != "creature") who.clear();
                if (who.empty()) {
                    if (std::find(out.unknownCast.begin(), out.unknownCast.end(), name) == out.unknownCast.end()) out.unknownCast.push_back(name);
                    continue;
                }
                if (std::find(cast.begin(), cast.end(), who) == cast.end()) cast.push_back(who);
            }
            if (!cast.empty()) setNodeCast(lib, book, id, cast);
        }
        for (const std::string& name : it.threads) {
            const Thread* t = th.named(name);
            if (!t) {
                th.threads.push_back({newThreadId(th), name, threadColour(th.threads.size()), ""});
                t = &th.threads.back();
                ++out.threads;
            }
            tag(th, id, t->id);
        }
        for (const std::string& name : it.beats) {
            const Beat* beat = nullptr;
            if (st) for (auto& x : st->beats) if (lower(x.name) == lower(name) || x.id == name) { beat = &x; break; }
            if (!beat) {
                if (std::find(out.unknownBeats.begin(), out.unknownBeats.end(), name) == out.unknownBeats.end()) out.unknownBeats.push_back(name);
                continue;
            }
            auto& v = bs.beats[beat->id];
            if (std::find(v.begin(), v.end(), id) == v.end()) { v.push_back(id); ++out.beats; bsChanged = true; }
        }
        if (!it.when.empty() || !it.time.empty()) {
            // "Day 3", "Week 2, the storm", a date in the world's calendar (0.75), or just words.
            json v = json::object();
            std::string rest = it.when;
            if (!calendar.empty() && !rest.empty()) {
                // The longest start of it (up to a ";" or the end) that reads as a date.
                std::vector<size_t> cuts{rest.size()};
                for (size_t k = 0; k < rest.size(); ++k) if (rest[k] == ';' || rest[k] == ',') cuts.push_back(k);
                std::sort(cuts.rbegin(), cuts.rend());
                for (size_t cut : cuts) {
                    if (const auto d = cal::parseDate(calendar, rest.substr(0, cut))) {
                        const std::int64_t abs = cal::toDay(calendar, *d);
                        if (!tl.value("calendar", false)) {
                            tl["calendar"] = true;
                            if (!tl.contains("start") || !tl["start"].is_number()) tl["start"] = abs;
                            tl["unit"] = "day";
                        }
                        const std::int64_t start = (std::int64_t)std::floor(tl["start"].get<double>());
                        v["day"] = (double)(abs - start);
                        v["date"] = trim(rest.substr(0, cut));   // as written, to be read again if the calendar changes (0.82)
                        ++out.datesRead;
                        rest = trim(cut < rest.size() ? rest.substr(cut + 1) : std::string());
                        break;
                    }
                }
            }
            if (!it.time.empty()) {
                const auto t = cal::parseTimeOfDay(calendar.empty() ? cal::gregorian() : calendar, it.time);
                if (t && t->minutes >= 0) v["time"] = t->minutes;
                else if (t) v["part"] = t->part;
                else rest = rest.empty() ? it.time : rest + ", " + it.time;   // not a time: words for when
            }
            const std::string lw = lower(rest);
            for (const char* u : units) {
                if (v.contains("day")) break;
                const std::string un = u;
                if (lw.rfind(un + " ", 0) != 0) continue;
                size_t k = un.size() + 1;
                size_t e = k;
                while (e < rest.size() && (std::isdigit((unsigned char)rest[e]) || rest[e] == '.' || rest[e] == '-')) ++e;
                if (e == k) break;
                try {
                    v["day"] = std::stod(rest.substr(k, e - k));
                    if (!hadUnit) tl["unit"] = un;
                    rest = trim(rest.substr(e));
                    if (!rest.empty() && (rest[0] == ',' || rest[0] == ';')) rest = trim(rest.substr(1));
                } catch (...) {}
                break;
            }
            if (!rest.empty()) v["when"] = rest;
            // Words that look like a date but weren't read as one (no calendar yet, or one that doesn't know them) are
            // kept as words and said in the import's note (0.82); a calendar saved later reads them again.
            if (!v.contains("day") && !it.when.empty()) {
                bool digit = false, mark = false;
                for (size_t k = 0; k < it.when.size(); ++k) {
                    const unsigned char ch = (unsigned char)it.when[k];
                    if (std::isdigit(ch)) digit = true;
                    else if ((ch == '/' || ch == '-' || ch == '.') && k > 0 && std::isdigit((unsigned char)it.when[k - 1])) mark = true;
                    else if (std::isalpha(ch)) mark = true;
                }
                if (digit && mark) out.unreadDates.push_back(it.title + ": " + it.when);
            }
            if (!v.empty()) tl["nodes"][id] = v;
        }
    }
    for (auto& [cid, n] : inTextCount)
        if (const ManuscriptNode* c = lib.node(cid)) out.scenesInText.push_back(c->title + ": " + std::to_string(n) + (n == 1 ? " scene" : " scenes"));
    for (auto& [cid, n] : newIntoWritten)
        if (const ManuscriptNode* c = lib.node(cid)) out.scenesIntoWritten.push_back(c->title + ": " + std::to_string(n) + (n == 1 ? " new scene" : " new scenes"));
    // In the plan's order (0.62): each under its part or chapter, one after another. The one import moves nothing.
    std::map<Id, int> next;
    if (!mergeOn)
    for (auto& [id, parent] : placed) {
        const ManuscriptNode* n = lib.node(id);
        if (!n) continue;
        int& at = next[parent];
        lib.moveNode(id, parent, at);
        ++at;
    }
    // What the plan doesn't have: empty ones go to the Trash (restorable); anything with writing stays, and is named.
    std::set<Id> planned;
    for (auto& [id, parent] : placed) planned.insert(id);
    for (const ManuscriptNode* n : mergeOn ? std::vector<const ManuscriptNode*>{} : lib.manuscriptOf(book)) {
        if (planned.count(n->id)) continue;
        bool holdsPlanned = false, inTrashedAlready = false;
        for (const ManuscriptNode* m : lib.manuscriptOf(book))
            for (const ManuscriptNode* p = lib.node(m->parentId); p && !holdsPlanned; p = lib.node(p->parentId))
                if (p->id == n->id && planned.count(m->id)) holdsPlanned = true;
        for (const ManuscriptNode* p = lib.node(n->parentId); p; p = lib.node(p->parentId)) if (p->deleted) inTrashedAlready = true;
        if (inTrashedAlready || n->deleted) continue;
        if (words[n->id] == 0 && !holdsPlanned) {
            if (lib.trashNode(n->id)) { ++out.trashed; tl["nodes"].erase(n->id); }
        } else if (n->kind != NodeKind::Part && words[n->id] > 0) {
            out.keptWithWriting.push_back(n->title.empty() ? std::string("(untitled)") : n->title);
        }
    }
    setThreads(lib, book, th);
    lib.setSetting("timeline:" + book, tl.dump());
    if (bsChanged) setBookStructure(lib, book, bs);
    return !out.made.empty() || !out.updated.empty() || bsChanged;
}

// ------------------------------------------------------------------ all of it

PlanFit planFit(const Library& lib, const Id& book, const std::string& text) {
    PlanFit f;
    std::set<std::string> titles, keys;
    for (const ManuscriptNode* n : lib.manuscriptOf(book))
        if (n->kind == NodeKind::Chapter && !n->deleted) {
            ++f.bookChapters;
            titles.insert(lower(trim(n->title)));
            keys.insert(matchKey(n->title));
        }
    // What the import will make (0.94): matched the same way, in the same order, so the list is what will happen.
    PlanMatcher matcher(lib, book);
    Id chapterNow;
    std::map<Id, std::set<int>> taken;
    std::map<Id, int> inText, intoWritten;
    std::vector<Id> order;
    for (const OutlineItem& planned : parseOutline(withoutSetups(text))) {
        OutlineItem it = planned;
        if (matcher.isMatterChapter(it)) it.kind = NodeKind::Chapter;
        if (it.kind == NodeKind::Scene) {
            // Scenes (0.110): onto the scenes in a chapter's text, or new scene pages (said when the chapter has writing).
            const ManuscriptNode* ch = chapterNow.empty() ? nullptr : lib.node(chapterNow);
            if (!ch) continue;
            bool pages = false;
            for (const ManuscriptNode* c : lib.childrenOf(book, ch->id)) if (c->kind == NodeKind::Scene && !c->deleted) pages = true;
            if (pages) {
                if (matcher.match(PlanMatcher::copies(lib.childrenOf(book, ch->id)), it.title, false).empty() && matcher.words[ch->id] > 0) {
                    if (!intoWritten.count(ch->id)) order.push_back(ch->id);
                    ++intoWritten[ch->id];
                }
                continue;
            }
            const auto scenes = dates::scenesOf(lib, *ch);
            if (!scenes.empty()) {
                if (sceneInText(scenes, it, taken[ch->id])) { if (!inText.count(ch->id) && !intoWritten.count(ch->id)) order.push_back(ch->id); ++inText[ch->id]; }
                else f.scenesNotAdded.push_back(ch->title + ": " + it.title);
            } else if (matcher.words[ch->id] > 0) {
                if (!intoWritten.count(ch->id) && !inText.count(ch->id)) order.push_back(ch->id);
                ++intoWritten[ch->id];
            }
            continue;
        }
        const Id id = it.kind == NodeKind::Part ? matcher.match(matcher.partsHad, it.title, false) : matcher.match(matcher.chaptersHad, it.title, true);
        if (it.kind == NodeKind::Chapter) chapterNow = id;
        else chapterNow.clear();
        if (id.empty()) (it.kind == NodeKind::Part ? f.newParts : f.newChapters).push_back(it.title);
        else matcher.used.insert(id);
        if (it.kind != NodeKind::Chapter) continue;
        ++f.planned;
        const std::string k = matchKey(it.title);
        if (titles.count(lower(trim(it.title))) || (!k.empty() && k[0] != '#' && keys.count(k))) ++f.matched;
    }
    for (const Id& cid : order)
        if (const ManuscriptNode* c = lib.node(cid)) {
            if (auto n = inText.find(cid); n != inText.end())
                f.scenesInText.push_back(c->title + ": " + std::to_string(n->second) + (n->second == 1 ? " scene" : " scenes"));
            if (auto n = intoWritten.find(cid); n != intoWritten.end())
                f.scenesIntoWritten.push_back(c->title + ": " + std::to_string(n->second) + (n->second == 1 ? " new scene" : " new scenes"));
        }
    return f;
}

std::string structureScope(const Library& lib, const Id& book) {
    const Book* b = lib.book(book);
    if (!b) return {};
    return b->worldId.empty() ? "book:" + book : "world:" + b->worldId;
}

bool PlanningImport::any() const {
    return !outline.made.empty() || !outline.updated.empty() || !outline.structure.empty() || threads.added || threads.updated || threads.tagged || structuresAdded || structuresReplaced || bookTypeSet || placements ||
           !removedThreads.empty() || !outline.removedStructure.empty() || extras.any();
}

PlanParts splitPlan(const std::string& text) {
    // Each line goes to the part it belongs to, by the last heading word seen.
    enum Part { Outline, Structures, ThreadsPart, Setups } part = Outline;
    PlanParts o;
    for (const std::string& raw : lines(text)) {
        std::string l = trim(raw);
        while (!l.empty() && (l[0] == '#' || l[0] == '-' || l[0] == '*' || l[0] == '>')) l = trim(l.substr(1));
        std::string v;
        if (isSetupLine(l)) part = Setups;   // (0.121) its Chapter: line stays with it
        else if (part == Setups && isSetupField(l)) {}
        else if (field(l, {"structure", "template"}, v)) part = Structures;
        else if (field(l, {"thread", "plot thread", "subplot"}, v)) part = ThreadsPart;
        else if (field(l, {"part", "chapter", "scene", "book structure", "structure used", "book type", "type of book", "series"}, v)) part = Outline;
        else if (part != Outline && raw.size() > 0 && raw[0] == '#' && trim(raw).find(':') == std::string::npos) part = Outline;   // a plain heading
        (part == Structures ? o.structures : part == ThreadsPart ? o.threads : part == Setups ? o.setups : o.outline) += raw + "\n";
    }
    return o;
}

bool importPlanning(Library& lib, const Id& book, const std::string& scope, const std::string& text, PlanningImport& out, const PlanMerge* merge) {
    // "Book type:" and "Series:" lines (0.76), before the outline starts.
    for (const std::string& raw : lines(text)) {
        std::string l = trim(raw);
        while (!l.empty() && (l[0] == '#' || l[0] == '-' || l[0] == '*' || l[0] == '>')) l = trim(l.substr(1));
        std::string v;
        if (field(l, {"part", "chapter", "scene"}, v) || numberedChapter(l)) break;
        if (field(l, {"book type", "type of book"}, v)) {
            const std::string want = lower(trim(v));
            for (const BookType& t : lib.bookTypes())
                if (lower(t.name) == want || t.id == want || lower(t.name).rfind(want + " ", 0) == 0) {
                    if (const Book* b = lib.book(book); b && b->type != t.id) {
                        Book n = *b;
                        n.type = t.id;
                        lib.updateBook(n);
                    }
                    out.bookTypeSet = true;
                    break;
                }
        } else if (field(l, {"series"}, v)) {
            // "The Alvora Chronicles, Book 2.5, set during The Envoy of Telvana" (or "set between books").
            std::vector<std::string> bits = splitList(v);
            if (bits.empty()) continue;
            const Book* b = lib.book(book);
            const Series* sr = nullptr;
            for (const Series* x : b ? lib.seriesOfBook(book) : std::vector<const Series*>{})
                if (lower(x->name) == lower(bits[0])) sr = x;
            if (!sr) {
                if (b) for (const Series* x : lib.seriesIn(b->worldId)) if (lower(x->name) == lower(bits[0])) sr = x;
                if (sr && !lib.addBookToSeries(book, sr->id)) sr = nullptr;
            }
            if (!sr) { out.unknownSeries.push_back(bits[0]); continue; }
            const Membership* m = lib.membership(sr->id, book);
            if (!m) continue;
            Membership next = *m;
            SeriesRole role = SeriesRole::Main;
            Id during;
            std::string arcName;
            // "set during <title>", "set immediately before/after <title>", "alternate perspective on <title>" (0.185).
            static const std::pair<const char*, SeriesRole> anchoredWords[] = {
                {"set during ", SeriesRole::During}, {"set immediately before ", SeriesRole::Before},
                {"set immediately after ", SeriesRole::After}, {"alternate perspective on ", SeriesRole::Alternate},
                {"alternate perspective of ", SeriesRole::Alternate}};
            for (size_t i = 1; i < bits.size(); ++i) {
                const std::string lb = lower(bits[i]);
                if (lb.rfind("book ", 0) == 0) { next.number = trim(bits[i].substr(5)); continue; }
                if (lb.rfind("set between", 0) == 0) { role = SeriesRole::Between; continue; }
                if (lb.rfind("in arc ", 0) == 0) { arcName = trim(bits[i].substr(7)); continue; }
                for (auto& [words, r] : anchoredWords) {
                    const size_t n = std::strlen(words);
                    if (lb.rfind(words, 0) != 0) continue;
                    const std::string title = lower(trim(bits[i].substr(n)));
                    Id host;
                    for (const Book* x : lib.booksInSeries(sr->id)) if (lower(x->title) == title && x->id != book) host = x->id;
                    if (!host.empty()) { role = r; during = host; }
                    else out.unknownSeries.push_back(trim(bits[i].substr(n)));
                    break;
                }
            }
            if (!lib.setSeriesRole(sr->id, book, role, during) && role != SeriesRole::Main)
                lib.setSeriesRole(sr->id, book, SeriesRole::Between, {});   // its main book isn't a main book here
            if (!arcName.empty() && !seriesAnchored(lib.membership(sr->id, book)->role)) {
                Id arc;
                for (auto& a : sr->arcs) if (lower(a.name) == lower(arcName)) arc = a.id;
                if (arc.empty()) if (auto made = lib.addArc(sr->id, arcName)) arc = *made;
                if (!arc.empty()) lib.setBookArc(sr->id, book, arc);
            }
            next = *lib.membership(sr->id, book);
            for (size_t i = 1; i < bits.size(); ++i)
                if (lower(bits[i]).rfind("book ", 0) == 0) next.number = trim(bits[i].substr(5));
            lib.updateMembership(next);
            ++out.placements;
        }
    }
    const PlanParts split = splitPlan(text);
    const std::string &outline = split.outline, &structures = split.structures, &threads = split.threads;
    if (!trim(structures).empty()) {
        auto own = ownStructures(lib, scope);
        for (Structure& s : parseStructures(structures)) {
            bool replaced = false;
            for (auto& o : own)
                if (lower(o.name) == lower(s.name)) { s.id = o.id; o = s; replaced = true; break; }
            if (replaced) ++out.structuresReplaced;
            else {
                std::set<std::string> taken;
                for (auto& b : builtInStructures()) taken.insert(b.id);
                for (auto& o : own) taken.insert(o.id);
                s.id = unique("own-" + slug(s.name), taken);
                own.push_back(s);
                ++out.structuresAdded;
            }
        }
        setOwnStructures(lib, scope, own);
    }
    std::set<std::string> had;   // threads the book had before (the outline's new ones aren't "updated")
    for (auto& t : threadsOf(lib, book).threads) had.insert(lower(trim(t.name)));
    bool outlineTags = false;
    if (!trim(outline).empty()) {
        for (auto& it : parseOutline(outline)) outlineTags = outlineTags || !it.threads.empty();
        importOutline(lib, book, outline, out.outline, scope, merge);
    }
    if (!trim(threads).empty()) {
        // A thread's "Chapters:" list only when the outline didn't say which threads each chapter has: its numbers are
        // the book's chapters as they were when it was written out.
        importThreads(lib, book, threads, out.threads, !outlineTags);
        out.threads.updated = 0;
        for (const std::string& l : lines(threads)) {
            std::string v, t = trim(l);
            while (!t.empty() && (t[0] == '#' || t[0] == '-' || t[0] == '*')) t = trim(t.substr(1));
            if (field(t, {"thread", "plot thread", "subplot"}, v) && had.count(lower(v))) ++out.threads.updated;
        }
    }
    // A plan with an outline replaces the book's plan (0.83): threads it doesn't list go, with their tags.
    if (!(merge && merge->on) && !trim(outline).empty() && !parseOutline(outline).empty()) {
        std::set<std::string> listed;
        for (auto& it : parseOutline(outline)) for (auto& t : it.threads) listed.insert(lower(trim(t)));
        for (const std::string& l : lines(threads)) {
            std::string v, t = trim(l);
            while (!t.empty() && (t[0] == '#' || t[0] == '-' || t[0] == '*')) t = trim(t.substr(1));
            if (field(t, {"thread", "plot thread", "subplot"}, v)) listed.insert(lower(trim(v)));
        }
        Threads th = threadsOf(lib, book);
        std::set<std::string> gone;
        std::vector<Thread> keep;
        for (auto& t : th.threads) {
            if (listed.count(lower(trim(t.name)))) keep.push_back(t);
            else { gone.insert(t.id); out.removedThreads.push_back(t.name); }
        }
        if (!gone.empty()) {
            th.threads = keep;
            for (auto it = th.nodes.begin(); it != th.nodes.end();) {
                auto& v = it->second;
                v.erase(std::remove_if(v.begin(), v.end(), [&](const std::string& id) { return gone.count(id) > 0; }), v.end());
                it = v.empty() ? th.nodes.erase(it) : std::next(it);
            }
            setThreads(lib, book, th);
        }
    }
    // The goal, deadline, revision checklist and set-ups (0.121), once the outline's chapters are there.
    importExtras(lib, book, text, out.extras, false, &out.undo);
    return out.any();
}

std::string planningText(const Library& lib, const Id& book, const std::string& scope) {
    std::string out = outlineText(lib, book);
    if (const std::string su = setupsText(lib, book, false); !su.empty()) out += (out.empty() ? "" : "\n") + su;   // (0.121)
    const Threads th = threadsOf(lib, book);
    if (!th.threads.empty()) out += (out.empty() ? "" : "\n") + threadsText(lib, book, th);
    const BookStructure bs = bookStructure(lib, book);
    for (const Structure& s : ownStructures(lib, scope))
        if (s.id == bs.templateId) out += (out.empty() ? "" : "\n") + structureText(s);
    return out;
}

std::string planningMarkdown(const Library& lib, const Id& book, const std::string& scope) {
    // The outline's parts, chapters and scenes as headings (0.95): "# Part: …", "## Chapter: …", "### Scene: …", which
    // parseOutline reads by their word. Everything else is as planningText writes it.
    std::string outline;
    {
        std::istringstream in(outlineText(lib, book));
        for (std::string l; std::getline(in, l);) {
            if (l.rfind("Part: ", 0) == 0) l = "# " + l;
            else if (l.rfind("Chapter: ", 0) == 0) l = "## " + l;
            else if (l.rfind("Scene: ", 0) == 0) l = "### " + l;
            outline += l + "\n";
        }
    }
    std::string out = outline;
    if (const std::string su = setupsText(lib, book, true); !su.empty()) out += (out.empty() ? "" : "\n") + su;   // (0.121)
    const Threads th = threadsOf(lib, book);
    if (!th.threads.empty()) out += (out.empty() ? "" : "\n") + threadsText(lib, book, th);
    const BookStructure bs = bookStructure(lib, book);
    for (const Structure& s : ownStructures(lib, scope))
        if (s.id == bs.templateId) out += (out.empty() ? "" : "\n") + structureText(s);
    return out;
}

// ------------------------------------------------- goals, the revision checklist and set-ups (0.121)

namespace {

std::string newCommentId() {
    static std::mt19937_64 rng{std::random_device{}()};
    const char* hex = "0123456789abcdef";
    std::string out;
    for (int i = 0; i < 16; ++i) out += hex[rng() & 15];
    return out;
}

std::string withCommas(std::int64_t n) {
    std::string d = std::to_string(n), o;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i && (d.size() - i) % 3 == 0) o += ',';
        o += d[i];
    }
    return o;
}

// A list in a field: split at semicolons if it has any, else at commas.
std::vector<std::string> listOfItems(const std::string& v) {
    std::vector<std::string> out;
    const char sep = v.find(';') != std::string::npos ? ';' : ',';
    std::string cur;
    for (char c : v + std::string(1, sep)) {
        if (c == sep) { if (!trim(cur).empty()) out.push_back(trim(cur)); cur.clear(); }
        else cur += c;
    }
    return out;
}
std::string joinItems(const std::vector<std::string>& items) {
    bool comma = false;
    for (auto& i : items) comma = comma || i.find(',') != std::string::npos;
    std::string o;
    for (auto& i : items) o += (o.empty() ? "" : comma ? "; " : ", ") + i;
    return o;
}
std::string itemKey(const std::string& s) { return lower(trim(plainPunctuation(s))); }

std::vector<goals::Item> checklistOf(const Library& lib, const Id& book) {
    const std::string s = lib.setting("revision:list:" + book);
    return s.empty() ? goals::suggestedList() : goals::parseList(s);
}

// The chapter a node is in (itself, or the chapter holding a scene page).
const ManuscriptNode* chapterOf(const Library& lib, const ManuscriptNode* n) {
    while (n && n->kind == NodeKind::Scene && !n->parentId.empty()) n = lib.node(n->parentId);
    return n;
}

// A chapter by its title, matched as plans match them.
const ManuscriptNode* chapterTitled(const Library& lib, const Id& book, const std::string& title) {
    const std::string t = lower(trim(title)), p = itemKey(title), k = matchKey(title);
    const ManuscriptNode* byKey = nullptr;
    for (const ManuscriptNode* n : lib.manuscriptOf(book)) {
        if (n->kind != NodeKind::Chapter) continue;
        if (lower(trim(n->title)) == t || itemKey(n->title) == p) return n;
        if (!byKey && !k.empty() && matchKey(n->title) == k) byKey = n;
    }
    return byKey;
}

// The chapter and its scene pages, where words may be.
std::vector<Id> withScenePages(const Library& lib, const Id& book, const Id& chapter) {
    std::vector<Id> out{chapter};
    std::function<void(const Id&)> kids = [&](const Id& id) {
        for (const ManuscriptNode* c : lib.childrenOf(book, id)) { out.push_back(c->id); kids(c->id); }
    };
    kids(chapter);
    return out;
}

std::string squeezeWords(const std::string& s) {
    std::string o;
    bool sp = false;
    for (char c : lower(plainPunctuation(s))) {
        if (std::isspace((unsigned char)c)) { sp = !o.empty(); continue; }
        if (sp) o += ' ';
        sp = false;
        o += c;
    }
    return o;
}

struct SetupBlock {
    std::string name, chapter, words;
    std::vector<std::pair<std::string, std::string>> payoffs;   // chapter, words
};

std::vector<SetupBlock> parseSetups(const std::string& text) {
    std::vector<SetupBlock> out;
    bool in = false;
    for (const std::string& raw : lines(text)) {
        std::string l = trim(raw);
        while (!l.empty() && (l[0] == '#' || l[0] == '-' || l[0] == '*' || l[0] == '>')) l = trim(l.substr(1));
        std::string v;
        if (field(l, {"set-up", "setup", "set up"}, v)) { out.push_back({}); out.back().name = v; in = true; continue; }
        if (!in) continue;
        if (field(l, {"chapter", "in chapter"}, v)) out.back().chapter = v;
        else if (field(l, {"words", "quote", "the words"}, v)) {
            if (v.size() >= 2 && (v.front() == '"' || v.front() == '\'')) v = v.substr(1, v.size() - 2);
            out.back().words = v;
        } else if (field(l, {"pay-off", "payoff", "pays off", "pay off"}, v)) {
            const size_t bar = v.find('|');
            std::string ch = bar == std::string::npos ? std::string() : trim(v.substr(0, bar));
            std::string w = bar == std::string::npos ? trim(v) : trim(v.substr(bar + 1));
            if (w.size() >= 2 && (w.front() == '"' || w.front() == '\'')) w = w.substr(1, w.size() - 2);
            out.back().payoffs.push_back({ch, w});
        } else if (field(l, {"part", "scene", "thread", "plot thread", "subplot", "structure", "template"}, v)) in = false;
    }
    return out;
}

}  // namespace

static bool isSetupLine(const std::string& line) {
    std::string v;
    return field(line, {"set-up", "setup", "set up"}, v);
}
static bool isSetupField(const std::string& line) {
    std::string v;
    return field(line, {"chapter", "in chapter", "words", "quote", "the words", "pay-off", "payoff", "pays off", "pay off"}, v);
}

bool ExtrasImport::any() const {
    return goalSet || pageGoalSet || deadlineSet || !checklistAdded.empty() || chaptersTicked || !setupsAdded.empty() || !payoffsAdded.empty();
}

std::string withoutSetups(const std::string& text) {
    std::string out;
    bool in = false;
    for (const std::string& raw : lines(text)) {
        std::string l = trim(raw);
        while (!l.empty() && (l[0] == '#' || l[0] == '-' || l[0] == '*' || l[0] == '>')) l = trim(l.substr(1));
        std::string v;
        if (isSetupLine(l)) in = true;
        else if (in && !isSetupField(l) && !l.empty() && field(l, {"part", "scene", "thread", "plot thread", "subplot", "structure", "template"}, v))
            in = false;
        if (!in) out += raw + "\n";
    }
    return out;
}

static std::string extrasHeaderText(const Library& lib, const Id& book) {
    std::string out;
    const json p = parseObj(lib.setting("plan:" + book));
    const std::int64_t goal = p.is_object() ? p.value("targetWords", (std::int64_t)0) : 0;
    if (goal > 0) out += "Goal: " + withCommas(goal) + " words\n";
    const std::int64_t pageGoal = p.is_object() ? p.value("targetPages", (std::int64_t)0) : 0;
    if (pageGoal > 0) out += "Page goal: " + withCommas(pageGoal) + " pages\n";
    const std::string by = p.is_object() && p.contains("deadline") && p["deadline"].is_string() ? p["deadline"].get<std::string>() : std::string();
    if (goals::validDay(by)) out += "Finish by: " + goals::dayWords(by) + "\n";
    // The checklist when it's the book's own, or when chapters have ticks.
    bool ticks = false;
    for (const ManuscriptNode* n : lib.manuscriptOf(book))
        if (!goals::parseTicks(lib.setting("revision:ticks:" + n->id)).empty()) { ticks = true; break; }
    if (!lib.setting("revision:list:" + book).empty() || ticks) {
        std::vector<std::string> names;
        for (const auto& it : checklistOf(lib, book)) names.push_back(it.text);
        if (!names.empty()) out += "Revision checklist: " + joinItems(names) + "\n";
    }
    return out;
}

static std::string revisionDoneLine(const Library& lib, const Id& book, const Id& node) {
    const std::set<std::string> ticks = goals::parseTicks(lib.setting("revision:ticks:" + node));
    if (ticks.empty()) return {};
    std::vector<std::string> names;
    for (const auto& it : checklistOf(lib, book)) if (ticks.count(it.id)) names.push_back(it.text);
    return names.empty() ? std::string() : "Revision done: " + joinItems(names) + "\n";
}

std::string setupsText(const Library& lib, const Id& book, bool markdown) {
    const plants::Marks marks = plants::parse(lib.setting("plants:" + book));
    if (marks.empty()) return {};
    std::string out;
    auto where = [&](const Comment* c) {
        const ManuscriptNode* ch = chapterOf(lib, lib.node(c->nodeId));
        return ch ? ch->title : std::string();
    };
    const auto all = lib.commentsInBook(book);
    for (const Comment* c : all) {
        auto m = marks.find(c->id);
        if (m == marks.end() || m->second.role != "setup") continue;
        out += (out.empty() ? "" : "\n") + std::string(markdown ? "## " : "") + "Set-up: " + m->second.name + "\n";
        out += "Chapter: " + where(c) + "\n";
        out += "Words: " + c->quote + "\n";
        for (const Comment* p : all) {
            auto pm = marks.find(p->id);
            if (pm != marks.end() && pm->second.role == "payoff" && pm->second.of == c->id) out += "Pay-off: " + where(p) + " | " + p->quote + "\n";
        }
    }
    return out;
}

bool importExtras(Library& lib, const Id& book, const std::string& text, ExtrasImport& out, bool dryRun, ExtrasUndo* undo) {
    if (!lib.book(book)) return false;
    auto keep = [&](const std::string& setting) {
        if (undo && !dryRun && !undo->settings.count(setting)) undo->settings[setting] = lib.setting(setting);
    };
    auto keepNode = [&](const Id& id) {
        if (undo && !dryRun && !undo->nodes.count(id)) undo->nodes[id] = lib.nodeContent(id);
    };
    // ---- The header: up to the first part or chapter.
    std::string goalLine, byLine, listLine, pageGoalLine;
    bool hasGoal = false, hasBy = false, hasList = false, hasPageGoal = false;
    for (const std::string& raw : lines(text)) {
        std::string l = trim(raw);
        while (!l.empty() && (l[0] == '#' || l[0] == '-' || l[0] == '*' || l[0] == '>')) l = trim(l.substr(1));
        std::string v;
        if (field(l, {"part", "chapter", "scene", "set-up", "setup", "thread"}, v) || numberedChapter(l)) break;
        if (field(l, {"page goal", "pages goal", "goal pages", "target pages", "page target"}, v)) { pageGoalLine = v; hasPageGoal = true; }
        else if (field(l, {"goal", "word goal", "length goal", "goal length"}, v)) { goalLine = v; hasGoal = true; }
        else if (field(l, {"finish by", "deadline", "finish date"}, v)) { byLine = v; hasBy = true; }
        else if (field(l, {"revision checklist", "checklist", "revision list"}, v)) { listLine = v; hasList = true; }
    }
    json plan = parseObj(lib.setting("plan:" + book));
    if (!plan.is_object()) plan = json::object();
    bool planChanged = false;
    if (hasGoal) {
        std::string digits;
        bool k = false;
        for (char c : goalLine) {
            if (std::isdigit((unsigned char)c)) digits += c;
            else if ((c == 'k' || c == 'K') && !digits.empty()) { k = true; break; }
            else if (c == '.' && !digits.empty()) break;
            else if (c != ',' && c != ' ' && !digits.empty()) break;
        }
        std::int64_t g = digits.empty() ? 0 : std::strtoll(digits.c_str(), nullptr, 10) * (k ? 1000 : 1);
        if (g != plan.value("targetWords", (std::int64_t)0)) {
            out.goalSet = true;
            out.goal = g;
            plan["targetWords"] = g;
            planChanged = true;
        }
    }
    if (hasPageGoal) {
        std::string digits;
        for (char c : pageGoalLine) {
            if (std::isdigit((unsigned char)c)) digits += c;
            else if (c != ',' && c != ' ' && !digits.empty()) break;
        }
        const std::int64_t g = digits.empty() || digits.size() > 6 ? 0 : std::strtoll(digits.c_str(), nullptr, 10);
        if (g != plan.value("targetPages", (std::int64_t)0)) {
            out.pageGoalSet = true;
            out.pageGoal = g;
            plan["targetPages"] = g;
            planChanged = true;
        }
    }
    if (hasBy) {
        std::string day;
        const std::string today = Library::localDay(now());
        if (trim(byLine).empty() || lower(trim(byLine)) == "none") day.clear();
        else if (!goals::parseDay(byLine, today, day)) { out.unreadDeadline = byLine; hasBy = false; }
        const std::string was = plan.contains("deadline") && plan["deadline"].is_string() ? plan["deadline"].get<std::string>() : std::string();
        if (hasBy && day != was) {
            out.deadlineSet = true;
            out.deadline = day;
            plan["deadline"] = day;
            planChanged = true;
        }
    }
    if (planChanged && !dryRun) {
        keep("plan:" + book);
        lib.setSetting("plan:" + book, plan.dump());
    }
    // ---- The checklist: the file's items added to the book's (none taken away).
    std::vector<goals::Item> list = checklistOf(lib, book);
    if (hasList) {
        bool added = false;
        for (const std::string& name : listOfItems(listLine)) {
            bool have = false;
            for (auto& it : list) have = have || itemKey(it.text) == itemKey(name);
            if (have) continue;
            list.push_back({goals::newItemId(list), name});
            out.checklistAdded.push_back(name);
            added = true;
        }
        if (added && !dryRun) {
            keep("revision:list:" + book);
            lib.setSetting("revision:list:" + book, goals::listJson(list));
        }
    }
    // ---- Each chapter's ticks.
    const std::vector<OutlineItem> outline = parseOutline(withoutSetups(text));
    std::set<Id> ticked;
    for (const OutlineItem& it : outline) {
        if (it.kind != NodeKind::Chapter || !it.hasRevisionDone) continue;
        const ManuscriptNode* n = chapterTitled(lib, book, it.title);
        if (!n) {
            if (!dryRun) out.unknownChapters.push_back(it.title);
            continue;   // (a chapter the plan adds is there by the time this runs for real)
        }
        std::set<std::string> want;
        for (const std::string& name : listOfItems(it.revisionDone)) {
            std::string id;
            for (auto& x : list) if (itemKey(x.text) == itemKey(name)) id = x.id;
            if (id.empty()) out.unknownTicks.push_back(it.title + ": " + name);
            else want.insert(id);
        }
        ticked.insert(n->id);
        if (want == goals::parseTicks(lib.setting("revision:ticks:" + n->id))) continue;
        ++out.chaptersTicked;
        if (!dryRun) {
            keep("revision:ticks:" + n->id);
            lib.setSetting("revision:ticks:" + n->id, goals::ticksJson(want));
        }
    }
    // With a checklist line, a chapter the plan lists without a Revision done: line has nothing ticked.
    if (hasList)
        for (const OutlineItem& it : outline) {
            if (it.kind != NodeKind::Chapter || it.hasRevisionDone) continue;
            const ManuscriptNode* n = chapterTitled(lib, book, it.title);
            if (!n || ticked.count(n->id) || goals::parseTicks(lib.setting("revision:ticks:" + n->id)).empty()) continue;
            ++out.chaptersTicked;
            if (!dryRun) {
                keep("revision:ticks:" + n->id);
                lib.setSetting("revision:ticks:" + n->id, std::string());
            }
        }
    // ---- Set-ups and pay-offs.
    const std::vector<SetupBlock> blocks = parseSetups(text);
    if (!blocks.empty()) {
        plants::Marks marks = plants::parse(lib.setting("plants:" + book));
        const plants::Marks before = marks;
        std::set<std::string> named;
        // Marks the words in a chapter (or a scene page of it); returns the node, or "" with why.
        auto place = [&](const std::string& chapter, const std::string& words, const std::string& id, std::string& why) -> Id {
            if (trim(words).empty()) { why = "no Words: line"; return {}; }
            const ManuscriptNode* ch = chapterTitled(lib, book, chapter);
            if (!ch) { why = chapter.empty() ? "no chapter given" : "no chapter called “" + chapter + "”"; return {}; }
            for (const Id& node : withScenePages(lib, book, ch->id)) {
                std::string doc = lib.nodeContent(node);
                if (!review::markWords(doc, words, id)) continue;
                if (dryRun) return node;
                keepNode(node);
                if (!lib.saveNodeContent(node, doc)) { why = lib.lastError(); return {}; }
                return node;
            }
            why = "“" + words + "” isn't in “" + ch->title + "”";
            return {};
        };
        auto makeComment = [&](const Id& node, const std::string& id, const std::string& words, const std::string& body) {
            if (dryRun) return true;
            if (!lib.addComment(node, id, words)) return false;
            lib.updateComment(id, body);
            if (undo) undo->comments.push_back(id);
            return true;
        };
        for (const SetupBlock& b : blocks) {
            if (trim(b.name).empty()) continue;
            named.insert(lower(trim(b.name)));
            std::string setupId;
            for (auto& [id, m] : marks)
                if (m.role == "setup" && lower(trim(m.name)) == lower(trim(b.name)) && lib.comment(id)) setupId = id;
            if (!setupId.empty()) out.setupsAlready.push_back(b.name);
            else {
                const std::string id = newCommentId();
                std::string why;
                const Id node = place(b.chapter, b.words, id, why);
                if (node.empty()) {
                    out.notFound.push_back("Set-up “" + b.name + "”: " + why + " (its pay-offs aren't added either)");
                    continue;
                }
                if (!makeComment(node, id, b.words, "Set-up: " + b.name)) { out.notFound.push_back("Set-up “" + b.name + "”: " + lib.lastError()); continue; }
                marks[id] = {"setup", trim(b.name), ""};
                setupId = id;
                out.setupsAdded.push_back(b.name);
            }
            // Its pay-offs: those not there already (the same words), added.
            for (const auto& [chapter, words] : b.payoffs) {
                bool have = false;
                for (auto& [id, m] : marks)
                    if (m.role == "payoff" && m.of == setupId)
                        if (const Comment* c = lib.comment(id); c && squeezeWords(c->quote) == squeezeWords(words)) have = true;
                if (have) continue;
                const std::string id = newCommentId();
                std::string why;
                const Id node = place(chapter, words, id, why);
                if (node.empty()) { out.notFound.push_back("Pay-off of “" + b.name + "”: " + why); continue; }
                if (!makeComment(node, id, words, "Pays off: " + trim(b.name))) { out.notFound.push_back("Pay-off of “" + b.name + "”: " + lib.lastError()); continue; }
                marks[id] = {"payoff", "", setupId};
                out.payoffsAdded.push_back(b.name + " (" + chapter + ")");
            }
        }
        for (auto& [id, m] : before)
            if (m.role == "setup" && !named.count(lower(trim(m.name))) && lib.comment(id)) out.notInFile.push_back(m.name);
        if (!dryRun && marks.size() != before.size()) {
            keep("plants:" + book);
            lib.setSetting("plants:" + book, plants::toJson(marks));
        }
    }
    return out.any();
}

void undoExtras(Library& lib, const ExtrasUndo& undo) {
    for (const std::string& id : undo.comments) lib.removeComment(id, false);
    for (const auto& [id, doc] : undo.nodes) lib.saveNodeContent(id, doc);
    for (const auto& [k, v] : undo.settings) lib.setSetting(k, v);
}

}  // namespace studio::plan

namespace studio::plan {

std::vector<PlanItemReview> reviewPlan(const Library& lib, const Id& book, const std::string& text, std::int64_t exported) {
    std::vector<PlanItemReview> out;
    const auto items = parseOutline(splitPlan(text).outline);
    PlanMatcher matcher(lib, book);
    std::map<Id, std::set<int>> taken;
    Id part, chapter;
    bool chapterNew = false, partNew = false;
    auto edited = [&](const Id& id) {
        const ManuscriptNode* n = lib.node(id);
        return exported == 0 || (n && n->modified > exported + 60);
    };
    size_t idx = (size_t)-1;
    for (const OutlineItem& planned : items) {
        ++idx;
        OutlineItem it = planned;
        if (matcher.isMatterChapter(it)) { it.kind = NodeKind::Chapter; it.outsidePart = true; }
        PlanItemReview r;
        r.item = idx;
        r.kind = it.kind;
        r.title = it.title;
        if (it.kind == NodeKind::Chapter && it.outsidePart) { part.clear(); partNew = false; }
        if (it.kind == NodeKind::Scene) {
            const ManuscriptNode* ch = chapter.empty() ? nullptr : lib.node(chapter);
            r.chapter = ch ? ch->title : std::string();
            if (!ch) {
                r.action = PlanItemReview::InNew;
                out.push_back(r);
                continue;
            }
            bool pages = false;
            for (const ManuscriptNode* c : lib.childrenOf(book, ch->id)) if (c->kind == NodeKind::Scene && !c->deleted) pages = true;
            const auto scenes = pages ? std::vector<dates::Scene>{} : dates::scenesOf(lib, *ch);
            if (!scenes.empty()) {
                r.action = sceneInText(scenes, it, taken[ch->id]) ? PlanItemReview::InText : PlanItemReview::NoRoom;
                r.existing = ch->id;
                r.editedSince = r.action == PlanItemReview::InText && edited(ch->id);
                out.push_back(r);
                continue;
            }
            const Id id = matcher.match(PlanMatcher::copies(lib.childrenOf(book, ch->id)), it.title, false);
            if (!id.empty()) {
                matcher.used.insert(id);
                r.action = PlanItemReview::Replace;
                r.existing = id;
                r.existingTitle = lib.node(id)->title;
                r.editedSince = edited(id);
            }
            out.push_back(r);
            continue;
        }
        const Id id = it.kind == NodeKind::Part ? matcher.match(matcher.partsHad, it.title, false) : matcher.match(matcher.chaptersHad, it.title, true);
        if (it.kind == NodeKind::Part) { part = id; partNew = id.empty(); chapter.clear(); chapterNew = false; }
        else { chapter = id; chapterNew = id.empty(); }
        (void)partNew;
        (void)chapterNew;
        if (!id.empty()) {
            matcher.used.insert(id);
            r.action = PlanItemReview::Replace;
            r.existing = id;
            r.existingTitle = lib.node(id)->title;
            r.editedSince = edited(id);
        }
        out.push_back(r);
    }
    // Renames: a new chapter or part whose synopsis is mostly one that no item matched, of its kind. Best pairs first.
    struct Pair { double like; size_t at; Id id; };
    std::vector<Pair> pairs;
    for (size_t k = 0; k < out.size(); ++k) {
        const PlanItemReview& r = out[k];
        if (r.action != PlanItemReview::New || r.kind == NodeKind::Scene) continue;
        const std::string& syn = items[r.item].synopsis;
        if (merge::wordCount(syn) < 6) continue;
        for (const ManuscriptNode* n : lib.manuscriptOf(book)) {
            if (n->deleted || n->kind != r.kind || matcher.used.count(n->id) || merge::wordCount(n->synopsis) < 6) continue;
            const double like = merge::similarity(syn, n->synopsis);
            if (like >= 0.5) pairs.push_back({like, k, n->id});
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& a, const Pair& b) { return a.like > b.like; });
    std::set<Id> renamed;
    for (const Pair& p : pairs) {
        PlanItemReview& r = out[p.at];
        if (r.action != PlanItemReview::New || renamed.count(p.id)) continue;
        renamed.insert(p.id);
        r.action = PlanItemReview::Rename;
        r.existing = p.id;
        r.existingTitle = lib.node(p.id)->title;
        r.likeness = p.like;
        r.editedSince = edited(p.id);
    }
    return out;
}

// ------------------------------------------------------------------ 0.154: starting the plan again

PlanReset resetPlan(Library& lib, const Id& book, bool dryRun) {
    PlanReset r;
    const auto all = lib.manuscriptOf(book);
    std::map<Id, std::vector<const ManuscriptNode*>> kids;
    for (const ManuscriptNode* n : all) kids[n->parentId].push_back(n);
    // Text anywhere in a node or beneath it.
    std::map<Id, bool> hasText;
    std::function<bool(const ManuscriptNode*)> text = [&](const ManuscriptNode* n) {
        bool t = n->wordCount > 0;
        for (const ManuscriptNode* c : kids[n->id]) t = text(c) || t;
        return hasText[n->id] = t;
    };
    for (const ManuscriptNode* n : kids[""]) text(n);
    std::vector<Id> toTrash;
    std::vector<ManuscriptNode> toClear;
    std::function<void(const ManuscriptNode*)> walk = [&](const ManuscriptNode* n) {
        if (n->matter != 0 && n->kind == NodeKind::Chapter) return;   // front and back matter aren't plan
        if (!hasText[n->id]) { toTrash.push_back(n->id); ++r.removed; return; }
        ManuscriptNode c = *n;
        c.synopsis.clear(); c.povId.clear(); c.targetWords = 0; c.status = NodeStatus::Draft;
        if (!n->synopsis.empty() || !n->povId.empty() || n->targetWords != 0 || n->status != NodeStatus::Draft) toClear.push_back(c);
        ++r.kept;
        for (const ManuscriptNode* k : kids[n->id]) walk(k);
    };
    for (const ManuscriptNode* n : kids[""]) walk(n);
    r.cleared = (int)toClear.size();
    if (dryRun) return r;
    for (const ManuscriptNode& c : toClear) lib.updateNode(c);
    for (const Id& id : toTrash) lib.trashNode(id);
    // What the plan was: threads, structure and its notes, who and where, and where chapters sit on the timeline.
    for (const char* k : {"threads:", "structure:", "nodeplaces:", "nodenotes:", "nodecast:"})
        if (!lib.setting(k + book).empty()) lib.setSetting(k + book, "");
    json tl = parseObj(lib.setting("timeline:" + book));
    if (tl.is_object() && (tl.contains("nodes") || tl.contains("events"))) {
        tl.erase("nodes"); tl.erase("events");
        lib.setSetting("timeline:" + book, tl.dump());
    }
    return r;
}

}  // namespace studio::plan
