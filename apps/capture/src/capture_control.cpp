// NorthRay Capture: the control pipe in the window (0.34), for NorthRay's Stream Deck plug-in. See core/control.hpp
// for the lines, and control_server.hpp for the pipe. Off until the person turns it on (Settings › Hotkeys).
#include "capture_window.hpp"

#include "log.hpp"
#include "version.hpp"
#include "ncap/control.hpp"

#include <shellapi.h>

#include <filesystem>

using cjui::Align;
using cjui::Font;
using cjui::narrow;
using cjui::widen;

namespace ncap {

void CaptureWindow::startControl() {
    if (!settings_.controlOn || control_.running()) return;
    std::string err;
    if (control_.start(hwnd(), WM_APP_CONTROL, err)) {
        log::info("Control pipe on: the Stream Deck plug-in and other apps on this PC can control Capture");
        controlSent_.reset();
    } else {
        log::warn("Control pipe: " + err);
        flash(L"The Stream Deck connection couldn't start: " + widen(err) + L".", 8);
    }
}

void CaptureWindow::stopControl() {
    if (!control_.running()) return;
    control_.stop();
    log::info("Control pipe off");
}

control::State CaptureWindow::controlState() {
    control::State st;
    if (const Scene* sc = scenes_.scene(scenes_.current())) st.scene = sc->name;
    if (const Scene* sc = scenes_.scene(programScene())) {
        st.program = sc->name;
        for (auto& it : sc->items)
            if (const Source* s = scenes_.source(it.source); s && st.sources.size() < 100) st.sources.push_back(s->name);
    }
    st.studio = settings_.studioMode;
    st.streaming = streamer_.active();
    st.recording = recorder_.active();
    st.replay = replay_.active();
    st.drawing = drawMode_;
    st.brb = brbOn();
    for (auto& sc : scenes_.scenes())
        if (st.scenes.size() < 200) st.scenes.push_back(sc.name);
    for (auto& s : scenes_.sources()) {
        if (hasSound(s) && st.audio.size() < 100) st.audio.push_back({s.name, audioMuted(s)});
        if (s.kind == SourceKind::Soundboard)
            for (auto& snd : soundboardSounds(s))
                if (st.sounds.size() < 100) st.sounds.push_back(snd.name);
    }
    return st;
}

void CaptureWindow::controlMessages() {
    for (auto& in : control_.take()) {
        const control::Request r = control::parse(in.line);
        switch (r.kind) {
            case control::Request::Kind::Hello:
                log::info("Control pipe: " + (r.client.empty() ? std::string("an app") : r.client) + " connected");
                control_.send(in.client, control::helloReply(r.id, CJ_VERSION_STR));
                break;
            case control::Request::Kind::GetState:
                control_.send(in.client, control::stateReply(r.id, controlState()));
                break;
            case control::Request::Kind::Do: {
                const std::wstring problem = runAction(r.action, r.target);
                log::info("Stream Deck: " + hotkeys::describe(r.action, r.target) + (problem.empty() ? "" : " (not done)"));
                if (!problem.empty()) flash(L"Stream Deck: " + problem, 5);
                control_.send(in.client, control::reply(r.id, narrow(problem)));
                break;
            }
            case control::Request::Kind::Bad:
                control_.send(in.client, control::reply(r.id, r.error));
                break;
        }
    }
    controlTick();   // what was asked may have changed the state: say so straight away
    invalidate();
}

// From the window's timers: the state to everyone connected, when it has changed.
void CaptureWindow::controlTick() {
    if (!control_.running() || control_.clients() == 0) return;
    control::State st = controlState();
    if (controlSent_ && *controlSent_ == st) return;
    control_.broadcast(control::stateEvent(st));
    controlSent_ = std::move(st);
}

// Hands NorthRay's plug-in (installed beside Capture) to the Stream Deck app, which asks the person before it adds it.
void CaptureWindow::installStreamDeckPlugin() {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const std::filesystem::path file = std::filesystem::path(exe).parent_path() / L"NorthRay-Capture.streamDeckPlugin";
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        flash(L"The plug-in isn't beside Capture. Installing Capture again puts it back.", 8);
        return;
    }
    const auto r = reinterpret_cast<INT_PTR>(ShellExecuteW(hwnd(), L"open", file.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    if (r <= 32) {
        log::warn("Opening the Stream Deck plug-in failed (" + std::to_string(r) + ")");
        flash(r == SE_ERR_NOASSOC ? L"Install Elgato's Stream Deck app first, then try again."
                                  : L"Windows couldn't open the plug-in for the Stream Deck app.", 8);
        return;
    }
    log::info("Handed the Stream Deck plug-in to the Stream Deck app");
    if (!settings_.controlOn) flash(L"Turn on \u201cStream Deck and other apps on this PC\u201d too, so the plug-in can reach Capture.", 8);
}

float CaptureWindow::drawControlSetting(float x, float y, float colW) {
    const float y0 = y;
    gfx_.text(L"Stream Deck and other apps on this PC", {x, y, colW - 80, 22}, Font::BodyStrong, pal_.ink, {Align::Left, false, true});
    float h = 24;
    h += gfx_.text(L"Lets NorthRay's Stream Deck plug-in switch scenes, start and stop, mute, save replays and more, and show what's on. "
                   L"Only programs you run on this PC can connect; nothing from the network.",
                   {x, y + 24, colW - 80, 80}, Font::Small, pal_.inkMuted);
    accessible("hk:control", L"Stream Deck and other apps on this PC", cjui::AccRole::CheckBox, settings_.controlOn ? 1 : 0);
    toggle("hk:control", x + colW - 52, y + 4, settings_.controlOn, [this] {
        settings_.controlOn = !settings_.controlOn;
        settings_.save(settingsPath_);
        if (settings_.controlOn) startControl();
        else stopControl();
    });
    y += std::max(h, 34.0f) + 6;
    button("hk:sdplugin", {x, y, 260, 32}, L"Install the Stream Deck plug-in…", [this] { installStreamDeckPlugin(); });
    y += 40;
    if (settings_.controlOn && control_.running()) {
        const int n = control_.clients();
        y += gfx_.text(n == 0 ? std::wstring(L"Waiting for the plug-in.") : n == 1 ? std::wstring(L"1 app connected.") : std::to_wstring(n) + L" apps connected.",
                       {x, y, colW - 80, 20}, Font::Small, n ? pal_.ribbon : pal_.inkMuted) + 6;
    }
    return y - y0 + 10;
}

}  // namespace ncap
