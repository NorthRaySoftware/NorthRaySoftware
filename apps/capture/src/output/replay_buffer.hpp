// NorthRay Capture: the replay buffer (0.30). Encodes the canvas and the recording tracks like a
// recording, but keeps the last N seconds in memory (core/replay); Save replay writes them as an
// MKV beside the recordings, on its own thread, while the buffer carries on.
#pragma once

#include "output/recorder.hpp"

#include "ncap/replay.hpp"

namespace ncap::output {

struct ReplayStatus {
    bool active = false;
    double seconds = 0;          // what a clip saved now would hold
    std::uint64_t bytes = 0;     // memory in use
    bool saving = false;
    std::wstring encoder;
    bool hardware = false;
    std::wstring error;          // why it stopped
};

class ReplayBuffer {
public:
    ~ReplayBuffer() { stop(); }
    // `s.timelapse` is ignored. The length is `seconds`.
    bool start(video::Engine& engine, audio::Mixer& mixer, const RecordSettings& s, int seconds, std::wstring& error);
    void stop();
    bool active() const { return running_.load(); }
    void setLength(int seconds);
    // Starts writing what's in the buffer now. False with a reason (nothing yet, or one still saving).
    bool save(std::wstring& error);
    ReplayStatus status() const;
    // Once, when a save has finished: the file ("" if none), whether it worked, and why not.
    std::wstring takeSaved(bool* ok, std::wstring* problem);

private:
    void run();
    void frame(ID3D11Texture2D* canvas, LONGLONG qpc);
    void write(replay::Buffer::Clip clip, std::wstring path);

    video::Engine* engine_ = nullptr;
    audio::Mixer* mixer_ = nullptr;
    RecordSettings s_;
    std::unique_ptr<encode::VideoEncoder> video_;
    std::vector<std::unique_ptr<encode::AudioEncoder>> audio_;
    std::vector<std::shared_ptr<audio::Tap>> taps_;
    std::thread thread_, saver_;
    std::atomic<bool> running_{false}, stopping_{false}, saving_{false};
    LONGLONG t0_ = 0, freq_ = 1;
    std::int64_t lastFrame_ = -1;
    std::mutex frameM_;
    mutable std::mutex m_;   // the buffer and the status
    replay::Buffer buffer_;
    ReplayStatus st_;
    std::wstring saved_, savedProblem_;
    bool savedOk_ = false;
};

}  // namespace ncap::output
