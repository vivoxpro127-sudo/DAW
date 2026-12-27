// Finds the hits in a drum stem: which drum, when, and how loud. A small network, taught for this program with invented beats,
// looks at a picture of the sound. The picture is drawn at the recording's own rate.
#pragma once
#include "Drums.h"
#include "PartAudio.h"

#include <array>

namespace wb {

constexpr int kDrumBands = 40, kDrumKinds = 8; constexpr double kDrumPicturesPerSecond = 100;
constexpr std::array<Drum, kDrumKinds> drumKinds { Drum::kick, Drum::snare, Drum::clap, Drum::hat, Drum::openHat, Drum::crash, Drum::ride, Drum::tom };
struct DrumPicture { int count = 0; std::vector<float> level; const float* at(int t) const { return level.data() + (size_t) t * kDrumBands * 2; } };      // rows of 40 bands seen slowly, then 40 seen quickly. 0 is silence, 1 the loudest moments
DrumPicture drawDrums(const PartAudio&, int64_t shift, double seconds, BuildControl* = nullptr);

struct HeardDrums { int count = 0; std::vector<float> sure; const float* at(int t) const { return sure.data() + (size_t) t * kDrumKinds; } };      // how sure it is that each kind of drum is hit
HeardDrums hearDrums(const DrumPicture&, BuildControl* = nullptr);

struct DrumHit { double at = 0; int kind = 0; double level = 0, sure = 0; bool hidden = false; };       // hidden: a louder drum at the same moment covers it. At: seconds. Kind: its place in drumKinds. Level: 0 to 1, against the loudest of its kind
std::vector<DrumHit> findDrums(const PartAudio&, int64_t shift, double seconds, BuildControl* = nullptr);

} // namespace wb
