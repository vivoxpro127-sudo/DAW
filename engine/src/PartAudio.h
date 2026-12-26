// The sound of one whole part, ready to play: either worked out by the program, or a recording.
#pragma once
#include "WavFile.h"

namespace wb {

// One channel of a recording, kept in the file's own whole numbers. Nothing is lost, and long songs with many stems fit in memory.
class HeldChannel {
public:
    void prepare(int bits, int64_t length);                         // 16 or 24: whole numbers. 32: the program's own full precision
    void put(int64_t at, const int32_t* values, int n);             // whole numbers of the prepared size
    void put(int64_t at, const float* values, int n);
    void read(int64_t from, int n, float* to) const;                // from and n must lie inside
    int64_t length() const { return size; }
    size_t bytes() const { return small.size() * 2 + middle.size() + full.size() * 4; }
    bool operator==(const HeldChannel&) const = default;
private:
    int bits = 0; int64_t size = 0; std::vector<int16_t> small; std::vector<uint8_t> middle; Samples full;
};

// The lowest and highest point in every short stretch, for drawing the waveform.
struct Outline { static constexpr int stretch = 256; struct Point { int16_t low, high; }; std::vector<Point> points; };

struct PartAudio {
    Samples left, right;                                            // a sound worked out by the program. Right is empty for one-channel sounds
    std::vector<HeldChannel> held;                                  // or a recording, with one or two channels
    Outline outline;                                                // of a recording
    double rate = kReferenceRate;
    Origin origin = Origin::calculated;
    double loudnessBefore = -70;                                    // measured before levelling

    int64_t length() const { return held.empty() ? (int64_t) left.size() : held[0].length(); }
    bool oneChannel() const { return held.empty() ? right.empty() : held.size() == 1; }
    const float* channel(int c) const { return c && !right.empty() ? right.data() : left.data(); }      // only for sounds worked out by the program
    // From and n must lie inside. Gives the place of the sound: "room" if it had to be unpacked there.
    const float* read(int c, int64_t from, int n, float* room) const { if (held.empty()) return channel(c) + from; held[c < (int) held.size() ? (size_t) c : 0].read(from, n, room); return room; }
    size_t bytes() const { size_t b = (left.size() + right.size()) * 4; for (auto& h : held) b += h.bytes(); return b; }
};

// ---- recordings: WAV, or FLAC, which holds the same numbers in less space ----
WavInfo readRecordingInfo(const std::filesystem::path&);            // throws WavError
std::shared_ptr<PartAudio> readRecording(const std::filesystem::path&, BuildControl* = nullptr);
double loudness(const PartAudio&);                                  // of the whole, in LUFS

} // namespace wb
