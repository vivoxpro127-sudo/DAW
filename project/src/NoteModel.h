// Hears which notes sound at every moment. A small network by Spotify (Basic Pitch, Apache licence 2.0) looks at a picture of the
// sound: the strength of 309 tones, three to a semitone. Its makers draw that picture from a copy of the sound at 22,050 samples
// a second. Here it is drawn from the recording itself, at its own rate, so nothing is ever converted.
#pragma once
#include "PartAudio.h"

#include <functional>

namespace wb {

constexpr int kTonesInPicture = 309, kKeys = 88, kTonesOfKeys = kKeys * 3, kLowestKey = 21;        // from the lowest A of a piano
constexpr double kPicturesPerSecond = 22050 / 256.;                                                 // what the network was taught with

struct TonePicture {
    int count = 0;
    std::vector<float> power;                                   // count rows of 309
    const float* at(int t) const { return power.data() + (size_t) t * kTonesInPicture; }
};
// Moments are counted from the start of the song; shift: the recording starts this many samples later.
TonePicture drawTones(const PartAudio&, int64_t shift, double seconds, BuildControl* = nullptr);

struct HeardNotes {
    int count = 0;
    std::vector<float> sounding, starting, line;                // count rows: how sure it is that a key sounds (88) or starts (88), and where exactly the pitch lies (264)
    const float* soundingAt(int t) const { return sounding.data() + (size_t) t * kKeys; }
    const float* startingAt(int t) const { return starting.data() + (size_t) t * kKeys; }
    const float* lineAt(int t) const { return line.data() + (size_t) t * kTonesOfKeys; }
};
HeardNotes hearNotes(const TonePicture&, BuildControl* = nullptr);

// Runs a job in several pieces at once, on the cores this computer can spare.
void inPieces(size_t count, const std::function<void(size_t)>&);

} // namespace wb
