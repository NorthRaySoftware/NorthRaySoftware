// NorthRay Capture: the replay buffer (0.30). Portable and unit-tested.
//
// While the replay buffer is on, Capture encodes the canvas and the recording tracks as it does for
// a recording, but keeps the packets in memory instead of writing a file: always the last `length`
// seconds, starting at a keyframe (a clip can only start on one). Save replay takes what's there
// and writes it as an ordinary MKV, its times starting at zero, while the buffer carries on.
//
// Memory: about bitrate × length (12 Mb/s for 30 s is 45 MB). A cap stops a mistaken setting
// from filling the PC's memory; when it's reached, the oldest seconds go first.
#pragma once

#include "ncap/media.hpp"
#include "ncap/mkv.hpp"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace ncap::replay {

// The lengths offered, in seconds, and the one to start with.
inline constexpr int kLengths[] = {15, 30, 60, 120, 300};
inline constexpr int kDefaultLength = 30;
int clampLength(int seconds);   // to 5 .. 600
// "30 s", "1 min", "2 min 30 s"
std::string lengthText(int seconds);
// What the buffer will hold in memory for a video bitrate, the audio tracks and a length (bytes).
std::uint64_t memoryEstimate(int videoKbps, int audioTracks, int audioKbps, int seconds);

// Packets as encoders hand them out (video: Annex B with its SPS and PPS on keyframes), pushed in
// decode-time order (from a media::Interleaver).
class Buffer {
public:
    explicit Buffer(int lengthSeconds = kDefaultLength, std::uint64_t maxBytes = 1500ull * 1024 * 1024);
    void setLength(int seconds);
    void push(media::Packet p);
    void clear();

    // The newest time pushed, and how many seconds a clip saved now would last.
    double seconds() const;
    std::uint64_t bytes() const { return bytes_; }
    std::size_t packets() const { return q_.size(); }

    // What Save replay writes: from the first keyframe, sound from the same moment, every time made
    // relative to that keyframe. Empty when there's no keyframe yet.
    struct Clip {
        std::vector<media::Packet> packets;
        double seconds = 0;
    };
    Clip clip() const;

private:
    void trim();
    std::deque<media::Packet> q_;
    std::int64_t keepUs_;
    std::uint64_t maxBytes_, bytes_ = 0;
    std::int64_t newestUs_ = 0;
};

// Writes a clip as a Matroska file: video track 1 (H.264), then the audio tracks. False with a
// reason when the clip is empty or its keyframe has no SPS and PPS.
bool writeClip(const Buffer::Clip& clip, mkv::Sink& sink, int width, int height, double fps, const std::vector<mkv::AudioTrack>& audio,
               std::string& error);

}  // namespace ncap::replay
