#include "output/replay_buffer.hpp"

#include "output/file_sink.hpp"

#include "ncap/profiles.hpp"

#include <objbase.h>
#include <shlobj.h>

#include <ctime>

namespace ncap::output {

namespace {
std::wstring widenUtf8(const std::string& n) {
    const int len = MultiByteToWideChar(CP_UTF8, 0, n.data(), (int)n.size(), nullptr, 0);
    std::wstring w((size_t)std::max(0, len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, n.data(), (int)n.size(), w.data(), len);
    return w;
}
}  // namespace

bool ReplayBuffer::start(video::Engine& engine, audio::Mixer& mixer, const RecordSettings& s, int seconds, std::wstring& error) {
    if (running_) return true;
    if (!engine.running()) {
        error = L"Video capture isn't running, so there's nothing to keep.";
        return false;
    }
    if (saver_.joinable()) saver_.join();
    engine_ = &engine;
    mixer_ = &mixer;
    s_ = s;
    s_.timelapse = 0;
    if (s_.tracks.empty()) s_.tracks = {1};
    if (s_.tracks.size() > 6) s_.tracks.resize(6);
    video_ = std::make_unique<encode::VideoEncoder>();
    if (!video_->open(engine.gpu(), s_.video, error)) {
        video_.reset();
        return false;
    }
    audio_.clear();
    for (std::size_t i = 0; i < s_.tracks.size(); ++i) {
        auto a = std::make_unique<encode::AudioEncoder>();
        if (!a->open(s_.audioKbps, error)) {
            video_->close();
            video_.reset();
            audio_.clear();
            return false;
        }
        audio_.push_back(std::move(a));
    }
    {
        std::lock_guard<std::mutex> l(m_);
        buffer_.clear();
        buffer_.setLength(seconds);
        st_ = ReplayStatus{};
        st_.active = true;
        st_.encoder = video_->name();
        st_.hardware = video_->hardware();
    }
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    freq_ = f.QuadPart;
    t0_ = c.QuadPart;
    lastFrame_ = -1;
    stopping_ = false;
    running_ = true;
    taps_.clear();
    for (int track : s_.tracks) {
        auto tap = std::make_shared<audio::Tap>(track);
        taps_.push_back(tap);
        mixer.addTap(tap);
    }
    engine.setFrameSink("replay", [this](ID3D11Texture2D* canvas, LONGLONG qpc) { frame(canvas, qpc); });
    thread_ = std::thread([this] { run(); });
    return true;
}

void ReplayBuffer::frame(ID3D11Texture2D* canvas, LONGLONG qpc) {
    std::lock_guard<std::mutex> busy(frameM_);
    if (stopping_ || !video_) return;
    const std::int64_t index = (std::int64_t)((double)(qpc - t0_) * s_.video.fps / (double)freq_ + 0.5);
    if (index <= lastFrame_) return;
    lastFrame_ = index;
    video_->submit(canvas, index * 1000000 / s_.video.fps);
}

void ReplayBuffer::stop() {
    if (running_) {
        stopping_ = true;
        if (engine_) engine_->setFrameSink("replay", nullptr);
        if (thread_.joinable()) thread_.join();
        for (auto& t : taps_) mixer_->removeTap(t);
        taps_.clear();
        running_ = false;
    }
    if (saver_.joinable()) saver_.join();   // a save in progress finishes (it has its own copy)
}

void ReplayBuffer::setLength(int seconds) {
    std::lock_guard<std::mutex> l(m_);
    buffer_.setLength(seconds);
}

ReplayStatus ReplayBuffer::status() const {
    std::lock_guard<std::mutex> l(m_);
    ReplayStatus s = st_;
    s.seconds = buffer_.seconds();
    s.bytes = buffer_.bytes();
    s.saving = saving_.load();
    return s;
}

std::wstring ReplayBuffer::takeSaved(bool* ok, std::wstring* problem) {
    std::lock_guard<std::mutex> l(m_);
    std::wstring p;
    p.swap(saved_);
    if (ok) *ok = savedOk_;
    if (problem) *problem = savedProblem_;
    return p;
}

bool ReplayBuffer::save(std::wstring& error) {
    if (!running_) {
        error = L"The replay buffer isn't on.";
        return false;
    }
    if (saving_) {
        error = L"The last replay is still being saved.";
        return false;
    }
    replay::Buffer::Clip clip;
    {
        std::lock_guard<std::mutex> l(m_);
        clip = buffer_.clip();
    }
    if (clip.packets.empty()) {
        error = L"There's nothing in the replay buffer yet: give it a few seconds.";
        return false;
    }
    if (saver_.joinable()) saver_.join();
    const std::time_t now = std::time(nullptr);
    std::tm t{};
    localtime_s(&t, &now);
    SHCreateDirectoryExW(nullptr, s_.folder.c_str(), nullptr);
    const std::wstring base = s_.folder + L"\\" +
                              widenUtf8(profiles::recordingName(s_.profile, t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec)) +
                              L" replay";
    std::wstring path = base + L".mkv";
    for (int k = 2; GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES && k < 100; ++k) path = base + L" (" + std::to_wstring(k) + L").mkv";
    saving_ = true;
    saver_ = std::thread([this, c = std::move(clip), path]() mutable { write(std::move(c), path); });
    return true;
}

// Its own thread: the clip is a copy, so the buffer goes on filling meanwhile.
void ReplayBuffer::write(replay::Buffer::Clip clip, std::wstring path) {
    std::vector<mkv::AudioTrack> at;
    for (std::size_t k = 0; k < s_.tracks.size() && k < audio_.size(); ++k)
        at.push_back({k < s_.trackNames.size() ? s_.trackNames[k] : "Track " + std::to_string(s_.tracks[k]), audio::kRate, audio::kChannels,
                      audio_[k]->config()});
    const std::wstring part = path + L".part";
    std::string err;
    bool ok = false;
    {
        FileSink file(part);
        ok = file.ok() && replay::writeClip(clip, file, s_.video.width, s_.video.height, s_.video.fps, at, err);
        file.close();
        if (!file.ok()) ok = false;
    }
    std::wstring problem;
    if (ok && !MoveFileExW(part.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) ok = false;
    if (!ok) {
        DeleteFileW(part.c_str());
        problem = err.empty() ? L"The replay couldn't be written in " + s_.folder : widenUtf8(err);
    }
    std::lock_guard<std::mutex> l(m_);
    saved_ = path;
    savedOk_ = ok;
    savedProblem_ = problem;
    saving_ = false;
}

void ReplayBuffer::run() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    media::Interleaver il(1 + (int)s_.tracks.size());
    std::vector<float> block((size_t)1024 * audio::kChannels);
    std::vector<bool> anchored(s_.tracks.size(), false);
    auto takeAudio = [&](bool all) {
        for (std::size_t k = 0; k < taps_.size(); ++k) {
            auto& tap = *taps_[k];
            while (tap.ring.available() >= 1024 || (all && tap.ring.available() > 0)) {
                const std::size_t n = tap.ring.read(block.data(), 1024);
                if (!anchored[k]) {
                    anchored[k] = true;
                    const std::int64_t first = (std::int64_t)((double)(tap.firstQpc.load() - t0_) * 1e6 / (double)freq_);
                    audio_[k]->encode(block.data(), n, std::max<std::int64_t>(0, first));
                } else {
                    audio_[k]->encode(block.data(), n, 0);
                }
            }
            media::Packet p;
            while (audio_[k]->take(p, 1 + (int)k)) il.push(std::move(p));
        }
    };
    auto takeVideo = [&] {
        media::Packet p;
        // Kept as the encoder made them (Annex B, with the SPS and PPS on keyframes): a clip can
        // start at any keyframe and needs them for its header.
        while (video_->take(p)) il.push(std::move(p));
    };
    while (!stopping_) {
        Sleep(5);
        takeAudio(false);
        takeVideo();
        media::Packet p;
        std::lock_guard<std::mutex> l(m_);
        while (il.pop(p)) buffer_.push(std::move(p));
        const std::wstring encErr = video_->error();
        if (!encErr.empty()) st_.error = encErr;
    }
    if (engine_) engine_->setFrameSink("replay", nullptr);
    { std::lock_guard<std::mutex> wait(frameM_); }
    // A save may still need the audio encoders' settings, so they're kept until the saver is done.
    if (saver_.joinable()) saver_.join();
    video_->close();
    {
        std::lock_guard<std::mutex> l(m_);
        st_.active = false;
        buffer_.clear();
    }
    video_.reset();
    for (auto& a : audio_) a->finish();
    audio_.clear();
    CoUninitialize();
}

}  // namespace ncap::output
