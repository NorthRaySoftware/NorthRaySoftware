#include "ncap/replay.hpp"

#include <algorithm>
#include <cstdio>

namespace ncap::replay {

int clampLength(int seconds) { return std::clamp(seconds, 5, 600); }

std::string lengthText(int seconds) {
    seconds = std::max(0, seconds);
    if (seconds < 60) return std::to_string(seconds) + " s";
    const int m = seconds / 60, s = seconds % 60;
    return std::to_string(m) + " min" + (s ? " " + std::to_string(s) + " s" : "");
}

std::uint64_t memoryEstimate(int videoKbps, int audioTracks, int audioKbps, int seconds) {
    const std::uint64_t kbps = (std::uint64_t)std::max(0, videoKbps) + (std::uint64_t)std::max(0, audioTracks) * (std::uint64_t)std::max(0, audioKbps);
    // Bits to bytes, plus one keyframe interval more than the length (a clip starts on a keyframe).
    return kbps * 1000 / 8 * (std::uint64_t)(std::max(0, seconds) + 2);
}

Buffer::Buffer(int lengthSeconds, std::uint64_t maxBytes) : keepUs_((std::int64_t)clampLength(lengthSeconds) * 1000000), maxBytes_(maxBytes) {}

void Buffer::setLength(int seconds) {
    keepUs_ = (std::int64_t)clampLength(seconds) * 1000000;
    trim();
}

void Buffer::clear() {
    q_.clear();
    bytes_ = 0;
    newestUs_ = 0;
}

namespace {
bool isKey(const media::Packet& p) { return p.stream == 0 && p.keyframe; }
}  // namespace

void Buffer::push(media::Packet p) {
    newestUs_ = std::max(newestUs_, p.pts);
    bytes_ += p.data.size();
    q_.push_back(std::move(p));
    trim();
}

// Drops the oldest keyframe interval while the next keyframe still leaves `length` seconds (or while
// the buffer is over its memory cap and there's a later keyframe to start from).
void Buffer::trim() {
    for (;;) {
        // The second keyframe from the front: where the buffer would start after dropping.
        std::size_t first = q_.size(), second = q_.size();
        for (std::size_t i = 0; i < q_.size(); ++i)
            if (isKey(q_[i])) {
                if (first == q_.size()) first = i;
                else {
                    second = i;
                    break;
                }
            }
        if (first == q_.size()) {
            // No keyframe at all (an encoder that hasn't made one yet): only the memory cap applies.
            while (!q_.empty() && bytes_ > maxBytes_) {
                bytes_ -= q_.front().data.size();
                q_.pop_front();
            }
            return;
        }
        if (second == q_.size()) {
            // No later keyframe: only what's before the first keyframe can go (it can't start a clip).
            while (first > 0 && q_.front().pts < q_[first].pts) {
                bytes_ -= q_.front().data.size();
                q_.pop_front();
                --first;
            }
            return;
        }
        const bool enoughAfter = newestUs_ - q_[second].pts >= keepUs_;
        if (!enoughAfter && bytes_ <= maxBytes_) return;
        // Drop everything before the second keyframe in the queue.
        for (std::size_t i = 0; i < second; ++i) {
            bytes_ -= q_.front().data.size();
            q_.pop_front();
        }
    }
}

double Buffer::seconds() const {
    for (const auto& p : q_)
        if (isKey(p)) return std::max(0.0, (double)(newestUs_ - p.pts) / 1e6);
    return 0;
}

Buffer::Clip Buffer::clip() const {
    Clip c;
    std::size_t key = q_.size();
    for (std::size_t i = 0; i < q_.size(); ++i)
        if (isKey(q_[i])) {
            key = i;
            break;
        }
    if (key == q_.size()) return c;
    const std::int64_t start = q_[key].pts;
    for (std::size_t i = 0; i < q_.size(); ++i) {
        const media::Packet& p = q_[i];
        if (p.stream == 0 ? i < key : p.pts < start) continue;
        media::Packet out = p;
        out.pts -= start;
        out.dts -= start;
        c.packets.push_back(std::move(out));
    }
    c.seconds = (double)(newestUs_ - start) / 1e6;
    return c;
}

bool writeClip(const Buffer::Clip& clip, mkv::Sink& sink, int width, int height, double fps, const std::vector<mkv::AudioTrack>& audio,
               std::string& error) {
    if (clip.packets.empty() || clip.packets.front().stream != 0 || !clip.packets.front().keyframe) {
        error = "There's nothing in the replay buffer yet.";
        return false;
    }
    const media::Packet& first = clip.packets.front();
    media::Bytes sps, pps;
    if (!media::findParameterSets(first.data.data(), first.data.size(), sps, pps)) {
        error = "The replay's first picture has no stream header.";
        return false;
    }
    mkv::Writer w;
    mkv::VideoTrack v;
    v.width = width;
    v.height = height;
    v.fps = fps;
    v.avcC = media::avcC(sps, pps);
    if (!w.begin(&sink, v, audio, "NorthRay Capture")) {
        error = "The replay file couldn't be written.";
        return false;
    }
    for (const media::Packet& p : clip.packets) {
        bool ok = true;
        if (p.stream == 0) ok = w.video(std::max<std::int64_t>(0, p.pts), p.keyframe, media::annexBToLengthPrefixed(p.data.data(), p.data.size(), true));
        else if (p.stream - 1 < (int)audio.size()) ok = w.audio(p.stream - 1, std::max<std::int64_t>(0, p.pts), p.data);
        if (!ok) {
            error = "Writing the replay failed (is the disk full?).";
            return false;
        }
    }
    if (!w.finish()) {
        error = "The replay file couldn't be finished.";
        return false;
    }
    return true;
}

}  // namespace ncap::replay
