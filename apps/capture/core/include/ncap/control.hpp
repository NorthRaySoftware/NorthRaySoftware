// NorthRay Capture: the local control channel (0.34), for NorthRay's Stream Deck plug-in and anything else on this PC
// that the person lets in. Lines of JSON over a named pipe that only this Windows user, on this PC, can open
// (\\.\pipe\NorthRayCapture.control), and only while Settings › Hotkeys › "Stream Deck and other apps" is on.
//
//   → {"id": 1, "do": "scene", "target": "Gaming"}         what a hotkey can do (hotkeys::Action keys)
//   ← {"id": 1, "ok": true}   or   {"id": 1, "ok": false, "error": "There's no scene called Gaming."}
//   → {"id": 2, "get": "state"}
//   ← {"id": 2, "ok": true, "state": {...}}
//   ← {"event": "state", "state": {...}}                    sent to everyone whenever the state changes
//   → {"id": 3, "hello": "NorthRay Stream Deck", "version": 1}
//   ← {"id": 3, "ok": true, "app": "NorthRay Capture", "version": "0.34.0", "protocol": 1}
//
// Portable and unit-tested; the window (capture_control.cpp) runs the pipe and does what's asked on its own thread.
#pragma once

#include "ncap/hotkeys.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace ncap::control {

constexpr int kProtocol = 1;
constexpr std::size_t kMaxLine = 16 * 1024;      // a longer line is refused and the client let go
constexpr std::size_t kMaxTarget = 200;
constexpr int kMaxClients = 8;
constexpr const wchar_t* kPipeName = L"\\\\.\\pipe\\NorthRayCapture.control";

struct Request {
    enum class Kind { Do, GetState, Hello, Bad } kind = Kind::Bad;
    std::int64_t id = 0;           // echoed in the reply (0 when there wasn't one)
    hotkeys::Action action = hotkeys::Action::Scene;
    std::string target;
    std::string client;            // Hello: who's asking, for the log
    std::string error;             // Bad: why
};
Request parse(const std::string& line);

// Splits what arrives into lines (\n, an optional \r before it dropped). `overflow` once a line grows past kMaxLine.
class LineReader {
public:
    void feed(const char* data, std::size_t n);
    bool next(std::string& line);
    bool overflow() const { return overflow_; }

private:
    std::string buf_;
    bool overflow_ = false;
};

// What the plug-in shows on its keys.
struct State {
    std::string scene;            // the current scene (the preview's in studio mode)
    std::string program;          // the scene that's live
    bool studio = false;
    bool streaming = false, recording = false, replay = false, drawing = false, brb = false;
    std::vector<std::string> scenes;
    struct Audio {
        std::string name;
        bool muted = false;
        bool operator==(const Audio&) const = default;
    };
    std::vector<Audio> audio;
    std::vector<std::string> sounds;    // soundboard sounds
    std::vector<std::string> sources;   // sources in the live scene, for show/hide
    bool operator==(const State&) const = default;
};
std::string stateJson(const State& s);                         // the "state" object
std::string reply(std::int64_t id, const std::string& error);  // ok when error is empty
std::string stateReply(std::int64_t id, const State& s);
std::string stateEvent(const State& s);
std::string helloReply(std::int64_t id, const std::string& appVersion);

}  // namespace ncap::control
