#pragma once
// Recording from the default microphone (waveIn), kept as 16-bit mono PCM and handed back as a WAV file's bytes.
// Unlike MCI's recorder it can say what went wrong (no microphone, access refused) and how loud the room is, so an app
// can show a level meter and notice a recording that is silent.
#include <windows.h>
#include <mmsystem.h>

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cjui {

class MicRecorder {
public:
    ~MicRecorder();
    // Starts recording. On a failure returns false and `err` says why. `redraw`, if given, is invalidated about ten
    // times a second while recording, so a level meter moves.
    bool start(std::wstring& err, HWND redraw = nullptr);
    // Ends the recording; the WAV file's bytes (empty if nothing was kept). `peak` is the loudest it got, 0 to 1.
    std::string stop(float* peak = nullptr);
    bool active() const { return active_; }
    float level() const { return level_; }   // the last moment's loudness, 0 to 1
    float seconds() const { return seconds_; }

private:
    void run(HWND redraw);
    std::atomic<bool> active_{false}, stopping_{false};
    std::atomic<float> level_{0}, peak_{0}, seconds_{0};
    std::thread thread_;
    HWAVEIN in_ = nullptr;
    HANDLE event_ = nullptr;
    std::mutex m_;
    std::vector<short> pcm_;
    DWORD rate_ = 44100;
    std::atomic<bool> ready_{false};
    std::atomic<MMRESULT> openResult_{MMSYSERR_NOERROR};
};

// The words for an error from waveIn, in the writer's terms.
std::wstring micErrorText(MMRESULT r);

}  // namespace cjui
