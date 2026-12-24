// NorthRay Capture's window: the replay buffer (0.30).
//
// On: the canvas and the recording tracks are encoded as for a recording, and the last N seconds
// (Settings › Streaming › Replay length) stay in memory. Save replay writes them as an MKV beside
// the recordings, named "<profile> <date> replay.mkv", with an MP4 copy when recordings get one.
// It can start and stop with the stream. A hotkey saves it from inside a game.
#include "capture_window.hpp"

#include "log.hpp"

#include "cjui/dialog.hpp"

#include <mfapi.h>

#include <algorithm>

namespace ncap {

using cjui::Align;
using cjui::Color;
using cjui::Font;
using cjui::narrow;
using cjui::Rect;
using cjui::widen;

void CaptureWindow::startReplay() {
    if (replay_.active()) return;
    const output::RecordSettings rs = recordSettings();
    MFStartup(MF_VERSION, MFSTARTUP_LITE);   // balanced when the buffer stops
    std::wstring error;
    if (!replay_.start(engine_, mixer_, rs, settings_.replaySeconds, error)) {
        MFShutdown();
        log::error("The replay buffer couldn't start: " + narrow(error));
        cjui::messageBox(hwnd(), error, L"The replay buffer couldn’t start", MB_OK | MB_ICONWARNING);
        return;
    }
    mfForReplay_ = true;
    const output::ReplayStatus st = replay_.status();
    log::info("Replay buffer on: " + std::to_string(settings_.replaySeconds) + " s with " + narrow(st.encoder) + (st.hardware ? " (hardware)" : " (software)"));
    flash(L"Replay buffer on: Save replay keeps the last " + widen(replay::lengthText(settings_.replaySeconds)) + L".", 4);
    invalidate();
}

void CaptureWindow::stopReplay() {
    if (!replay_.active()) return;
    replay_.stop();
    if (mfForReplay_) {
        MFShutdown();
        mfForReplay_ = false;
    }
    log::info("Replay buffer off");
    replayTick();
    invalidate();
}

void CaptureWindow::saveReplay() {
    if (!replay_.active()) {
        flash(L"Turn the replay buffer on first (in Controls), then Save replay keeps the moments before you press it.", 5);
        return;
    }
    std::wstring error;
    if (!replay_.save(error)) {
        flash(error, 4);
        return;
    }
    flash(L"Saving the replay\u2026", 2);
    invalidate();
}

void CaptureWindow::replayTick() {
    // A buffer that stopped by itself (the encoder failed).
    if (replay_.active() && !replay_.status().error.empty()) {
        const std::wstring why = replay_.status().error;
        stopReplay();
        flash(L"The replay buffer stopped: " + why, 8);
    }
    bool ok = false;
    std::wstring problem;
    const std::wstring file = replay_.takeSaved(&ok, &problem);
    if (file.empty()) return;
    if (ok) {
        log::info("Replay saved: " + narrow(file));
        flash(L"Saved the replay: " + file + (settings_.recordMp4 ? L" Making an MP4 copy\u2026" : L""), 8);
        if (settings_.recordMp4) mp4Copy_.start(file, {});
    } else {
        log::error("Replay couldn't be saved: " + narrow(problem));
        flash(L"The replay couldn't be saved: " + problem, 10);
    }
    invalidate();
}

float CaptureWindow::drawReplayControls(float x, float y, float w, float bottom) {
    if (y + 34 > bottom) return y;
    const Color teal = pal_.ribbon;
    if (!replay_.active()) {
        const Rect r{x, y, w, 34};
        accessible("ctl:replay", L"Start the replay buffer", cjui::AccRole::Button);
        addHit("ctl:replay", r, [this] { startReplay(); });
        tooltip("ctl:replay", withHotkey(L"Keeps the last " + widen(replay::lengthText(settings_.replaySeconds)) +
                                             L" in memory, so Save replay can keep a moment after it happens. Change the length in Settings › Streaming.",
                                         hotkeys::Action::ToggleReplay));
        const float hv = hoverAmount("ctl:replay");
        gfx_.fillRounded(r, 8, pal_.ink.withAlpha((pal_.dark ? 0.07f : 0.05f) + 0.05f * hv));
        gfx_.strokeRounded(r, 8, pal_.rule.mix(pal_.ink, 0.3f * hv), 1);
        gfx_.text(L"Replay buffer", {r.x + 12, r.y, r.w - 24, r.h}, Font::Body, pal_.ink, {Align::Left, false, true, true});
        if (w > 220) gfx_.text(L"Off", {r.x, r.y, r.w - 12, r.h}, Font::Small, pal_.inkFaint, {Align::Right, false, false, true});
        if (focused("ctl:replay")) focusRing(r);
        return y + 40;
    }
    // On: Save replay, with how much it would keep, and a stop button beside it.
    const output::ReplayStatus st = replay_.status();
    const Rect save{x, y, w - 46, 40}, stop{x + w - 40, y, 40, 40};
    const std::wstring kept = widen(replay::lengthText((int)std::min<double>(st.seconds, settings_.replaySeconds)));
    accessible("ctl:replaysave", L"Save replay, the last " + kept, cjui::AccRole::Button);
    addHit("ctl:replaysave", save, [this] { saveReplay(); });
    tooltip("ctl:replaysave", withHotkey(L"Saves the last " + widen(replay::lengthText(settings_.replaySeconds)) + L" as a file beside your recordings.",
                                         hotkeys::Action::SaveReplay));
    float hv = hoverAmount("ctl:replaysave");
    gfx_.fillRounded(save, 8, teal.withAlpha(0.18f + 0.1f * hv));
    gfx_.strokeRounded(save, 8, teal, 1);
    gfx_.text(st.saving ? L"Saving the replay\u2026" : L"Save replay", {save.x + 12, save.y, save.w - 24, save.h}, Font::BodyStrong, pal_.ink,
              {Align::Left, false, true, true});
    if (w > 240 && !st.saving) gfx_.text(kept, {save.x, save.y, save.w - 12, save.h}, Font::Small, pal_.inkMuted, {Align::Right, false, false, true});
    if (focused("ctl:replaysave")) focusRing(save);
    accessible("ctl:replaystop", L"Turn off the replay buffer", cjui::AccRole::Button);
    addHit("ctl:replaystop", stop, [this] { stopReplay(); });
    tooltip("ctl:replaystop", withHotkey(L"Turn off the replay buffer (what's in it is let go).", hotkeys::Action::ToggleReplay));
    hv = hoverAmount("ctl:replaystop");
    gfx_.fillRounded(stop, 8, pal_.ink.withAlpha((pal_.dark ? 0.07f : 0.05f) + 0.06f * hv));
    gfx_.strokeRounded(stop, 8, pal_.rule.mix(pal_.ink, 0.3f * hv), 1);
    gfx_.fillRounded({stop.x + 14, stop.y + 14, 12, 12}, 2, pal_.inkMuted.mix(pal_.ink, hv));
    if (focused("ctl:replaystop")) focusRing(stop);
    return y + 46;
}

}  // namespace ncap
