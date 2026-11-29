// Writing Studio 0.117: set-ups and pay-offs (studio/plants.hpp).
#include "studio/plants.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace studio::plants {

Marks parse(const std::string& text) {
    Marks out;
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) return out;
    for (auto& [id, v] : j.items()) {
        if (!v.is_object() || id.empty() || id.size() > 40) continue;
        Mark m{v.value("role", ""), v.value("name", ""), v.value("of", "")};
        if (m.role != "setup" && m.role != "payoff") continue;
        if (m.role == "payoff" && m.of.empty()) continue;
        out[id] = m;
    }
    return out;
}

std::string toJson(const Marks& marks) {
    nlohmann::json j = nlohmann::json::object();
    for (auto& [id, m] : marks) {
        nlohmann::json e{{"role", m.role}};
        if (m.role == "setup") e["name"] = m.name;
        else e["of"] = m.of;
        j[id] = e;
    }
    return j.dump();
}

std::vector<Thread> threads(const Marks& marks, const Places& places) {
    auto at = [&](const std::string& id) {
        auto it = places.find(id);
        return it == places.end() ? -1 : it->second;
    };
    std::vector<Thread> setups, orphans;
    std::map<std::string, std::vector<std::string>> payoffsOf;
    for (auto& [id, m] : marks)
        if (m.role == "payoff" && at(id) >= 0) payoffsOf[m.of].push_back(id);
    for (auto& [id, list] : payoffsOf) std::sort(list.begin(), list.end(), [&](auto& a, auto& b) { return at(a) < at(b); });
    for (auto& [id, m] : marks) {
        if (m.role != "setup" || at(id) < 0) continue;
        Thread t;
        t.setup = id;
        t.name = m.name;
        t.payoffs = payoffsOf[id];
        t.paid = !t.payoffs.empty();
        for (auto& p : t.payoffs) t.early = t.early || at(p) < at(id);
        setups.push_back(t);
    }
    for (auto& [of, list] : payoffsOf) {
        auto it = marks.find(of);
        if (it != marks.end() && it->second.role == "setup" && at(of) >= 0) continue;
        for (auto& p : list) {
            Thread t;
            t.setupGone = true;
            t.payoffs = {p};
            t.paid = true;
            t.name = it != marks.end() ? it->second.name : std::string();
            orphans.push_back(t);
        }
    }
    auto rank = [](const Thread& t) { return !t.paid ? 0 : t.early ? 1 : 2; };
    std::stable_sort(setups.begin(), setups.end(), [&](const Thread& a, const Thread& b) {
        if (rank(a) != rank(b)) return rank(a) < rank(b);
        return at(a.setup) < at(b.setup);
    });
    std::sort(orphans.begin(), orphans.end(), [&](const Thread& a, const Thread& b) { return at(a.payoffs[0]) < at(b.payoffs[0]); });
    setups.insert(setups.end(), orphans.begin(), orphans.end());
    return setups;
}

}  // namespace studio::plants
