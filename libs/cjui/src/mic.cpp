#include "cjui/mic.hpp"

#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cjui {

std::wstring micErrorText(MMRESULT r) {
    if (r == MMSYSERR_NODRIVER || r == MMSYSERR_BADDEVICEID) return L"No microphone was found. Plug one in and check it's the Windows default.";
    if (r == MMSYSERR_ALLOCATED) return L"Another program is using the microphone.";
    if (r == MMSYSERR_NOMEM) return L"Windows is out of memory for the recording.";
    return L"Windows won't let this app use the microphone. Check Settings > Privacy & security > Microphone: allow apps to use it, including desktop apps.";
}

MicRecorder::~MicRecorder() { stop(); }

bool MicRecorder::start(std::wstring& err, HWND redraw) {
    if (active_) return true;
    if (waveInGetNumDevs() == 0) { err = micErrorText(MMSYSERR_NODRIVER); return false; }
    pcm_.clear();
    level_ = 0; peak_ = 0; seconds_ = 0;
    stopping_ = false;
    ready_ = false;
    openResult_ = MMSYSERR_NOERROR;
    if (thread_.joinable()) thread_.join();
    thread_ = std::thread([this, redraw] { run(redraw); });
    for (int i = 0; i < 200 && !ready_; ++i) Sleep(10);   // up to 2 seconds for it to open
    if (openResult_ != MMSYSERR_NOERROR || !active_) {
        err = micErrorText(openResult_);
        if (thread_.joinable()) thread_.join();
        return false;
    }
    return true;
}

void MicRecorder::run(HWND redraw) {
    WAVEFORMATEX fmt{};
    fmt.wFormatTag = WAVE_FORMAT_PCM;
    fmt.nChannels = 1;
    fmt.wBitsPerSample = 16;
    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    MMRESULT r = MMSYSERR_ERROR;
    for (DWORD rate : {44100u, 22050u, 16000u, 11025u}) {   // the first the microphone takes
        fmt.nSamplesPerSec = rate;
        fmt.nBlockAlign = fmt.nChannels * fmt.wBitsPerSample / 8;
        fmt.nAvgBytesPerSec = fmt.nSamplesPerSec * fmt.nBlockAlign;
        r = waveInOpen(&in_, WAVE_MAPPER, &fmt, (DWORD_PTR)event_, 0, CALLBACK_EVENT);
        if (r == MMSYSERR_NOERROR) { rate_ = rate; break; }
        if (r != WAVERR_BADFORMAT) break;
    }
    if (r != MMSYSERR_NOERROR) {
        openResult_ = r;
        ready_ = true;
        CloseHandle(event_);
        event_ = nullptr;
        return;
    }
    const size_t frames = rate_ / 10;   // 100 ms a buffer
    std::vector<std::vector<short>> bufs(6, std::vector<short>(frames));
    std::vector<WAVEHDR> hdrs(bufs.size());
    for (size_t i = 0; i < bufs.size(); ++i) {
        std::memset(&hdrs[i], 0, sizeof(WAVEHDR));
        hdrs[i].lpData = reinterpret_cast<LPSTR>(bufs[i].data());
        hdrs[i].dwBufferLength = (DWORD)(frames * sizeof(short));
        waveInPrepareHeader(in_, &hdrs[i], sizeof(WAVEHDR));
        waveInAddBuffer(in_, &hdrs[i], sizeof(WAVEHDR));
    }
    waveInStart(in_);
    active_ = true;
    ready_ = true;
    auto drain = [&](bool all) {
        for (size_t i = 0; i < hdrs.size(); ++i) {
            if (!(hdrs[i].dwFlags & WHDR_DONE)) continue;
            const size_t n = hdrs[i].dwBytesRecorded / sizeof(short);
            float pk = 0;
            for (size_t k = 0; k < n; ++k) pk = std::max(pk, std::fabs(bufs[i][k] / 32768.0f));
            {
                std::lock_guard<std::mutex> lk(m_);
                pcm_.insert(pcm_.end(), bufs[i].begin(), bufs[i].begin() + (long)n);
                seconds_ = (float)pcm_.size() / (float)rate_;
            }
            level_ = pk;
            peak_ = std::max(peak_.load(), pk);
            hdrs[i].dwFlags &= ~WHDR_DONE;
            if (!all) waveInAddBuffer(in_, &hdrs[i], sizeof(WAVEHDR));
        }
    };
    while (!stopping_) {
        WaitForSingleObject(event_, 100);
        drain(false);
        if (redraw) InvalidateRect(redraw, nullptr, FALSE);
    }
    waveInStop(in_);
    waveInReset(in_);   // returns every buffer, with what it holds
    drain(true);
    for (auto& h : hdrs) waveInUnprepareHeader(in_, &h, sizeof(WAVEHDR));
    waveInClose(in_);
    in_ = nullptr;
    CloseHandle(event_);
    event_ = nullptr;
    active_ = false;
}

std::string MicRecorder::stop(float* peak) {
    if (!thread_.joinable()) {
        if (peak) *peak = 0;
        return {};
    }
    stopping_ = true;
    thread_.join();
    if (peak) *peak = peak_;
    std::vector<short> data;
    {
        std::lock_guard<std::mutex> lk(m_);
        data.swap(pcm_);
    }
    if (data.empty()) return {};
    const uint32_t bytes = (uint32_t)(data.size() * sizeof(short));
    std::string wav(44, '\0');
    auto put32 = [&](size_t at, uint32_t v) { std::memcpy(&wav[at], &v, 4); };
    auto put16 = [&](size_t at, uint16_t v) { std::memcpy(&wav[at], &v, 2); };
    std::memcpy(&wav[0], "RIFF", 4);
    put32(4, 36 + bytes);
    std::memcpy(&wav[8], "WAVEfmt ", 8);
    put32(16, 16);
    put16(20, 1);
    put16(22, 1);
    put32(24, rate_);
    put32(28, rate_ * 2);
    put16(32, 2);
    put16(34, 16);
    std::memcpy(&wav[36], "data", 4);
    put32(40, bytes);
    wav.append(reinterpret_cast<const char*>(data.data()), bytes);
    return wav;
}

}  // namespace cjui
