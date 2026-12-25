#include "ncap/control.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace ncap::control {

using nlohmann::json;

Request parse(const std::string& line) {
    Request r;
    if (line.size() > kMaxLine) {
        r.error = "The request is too long.";
        return r;
    }
    const json j = json::parse(line, nullptr, false);
    if (!j.is_object()) {
        r.error = "That isn't a JSON object.";
        return r;
    }
    if (auto it = j.find("id"); it != j.end() && it->is_number_integer()) r.id = it->get<std::int64_t>();
    if (auto it = j.find("hello"); it != j.end()) {
        r.kind = Request::Kind::Hello;
        if (it->is_string()) r.client = it->get<std::string>().substr(0, 80);
        return r;
    }
    if (auto it = j.find("get"); it != j.end()) {
        if (it->is_string() && it->get<std::string>() == "state") {
            r.kind = Request::Kind::GetState;
        } else {
            r.error = "Only the state can be asked for.";
        }
        return r;
    }
    const auto d = j.find("do");
    if (d == j.end() || !d->is_string()) {
        r.error = "Say what to do (\"do\").";
        return r;
    }
    if (!hotkeys::actionFromKey(d->get<std::string>(), r.action)) {
        r.error = "Capture doesn't know how to " + d->get<std::string>().substr(0, 40) + ".";
        return r;
    }
    if (auto it = j.find("target"); it != j.end() && it->is_string()) r.target = it->get<std::string>();
    if (r.target.size() > kMaxTarget) {
        r.error = "The name is too long.";
        return r;
    }
    if (hotkeys::needsTarget(r.action) && r.target.empty()) {
        r.error = "Say which one (\"target\").";
        return r;
    }
    r.kind = Request::Kind::Do;
    return r;
}

void LineReader::feed(const char* data, std::size_t n) {
    if (overflow_) return;
    buf_.append(data, n);
    // Only the part after the last newline can still be growing.
    const std::size_t lastNl = buf_.rfind('\n');
    const std::size_t tail = lastNl == std::string::npos ? buf_.size() : buf_.size() - lastNl - 1;
    if (tail > kMaxLine) overflow_ = true;
}

bool LineReader::next(std::string& line) {
    for (;;) {
        const std::size_t nl = buf_.find('\n');
        if (nl == std::string::npos) return false;
        line.assign(buf_, 0, nl);
        buf_.erase(0, nl + 1);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() > kMaxLine) {
            overflow_ = true;
            return false;
        }
        if (!line.empty()) return true;   // blank lines are skipped
    }
}

std::string stateJson(const State& s) {
    json audio = json::array();
    for (auto& a : s.audio) audio.push_back({{"name", a.name}, {"muted", a.muted}});
    return json{{"scene", s.scene},       {"program", s.program}, {"studio", s.studio},   {"streaming", s.streaming},
                {"recording", s.recording}, {"replay", s.replay},  {"drawing", s.drawing}, {"brb", s.brb},
                {"scenes", s.scenes},     {"audio", audio},       {"sounds", s.sounds},   {"sources", s.sources}}
        .dump(-1, ' ', false, json::error_handler_t::replace);
}

std::string reply(std::int64_t id, const std::string& error) {
    json j{{"id", id}, {"ok", error.empty()}};
    if (!error.empty()) j["error"] = error;
    return j.dump(-1, ' ', false, json::error_handler_t::replace);
}

std::string stateReply(std::int64_t id, const State& s) {
    return "{\"id\":" + std::to_string(id) + ",\"ok\":true,\"state\":" + stateJson(s) + "}";
}

std::string stateEvent(const State& s) { return "{\"event\":\"state\",\"state\":" + stateJson(s) + "}"; }

std::string helloReply(std::int64_t id, const std::string& appVersion) {
    return json{{"id", id}, {"ok", true}, {"app", "NorthRay Capture"}, {"version", appVersion}, {"protocol", kProtocol}}.dump();
}

}  // namespace ncap::control
