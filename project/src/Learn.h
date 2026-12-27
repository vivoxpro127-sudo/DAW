// Makes instruments and drum kits that resemble a stem, by listening to how the stem's own notes sound.
#pragma once
#include "DrumFinder.h"
#include "NoteFinder.h"
#include "OwnSound.h"

namespace wb {

double tuningOf(const PartAudio&, int64_t shift, const std::vector<FoundNote>&);       // how many cents the stem lies above the usual pitch, from -50 to 50
OwnTone learnTone(const PartAudio&, int64_t shift, const std::vector<FoundNote>&, double tuning, BuildControl* = nullptr);

struct LearnedKit { OwnKit kit; std::vector<DrumHit> hits; double same = 0; };          // hits: with exact moments and levels. Same: 0 to 1, how alike the hits of the stem are; close to 1 for drum machines
LearnedKit learnKit(const PartAudio&, int64_t shift, std::vector<DrumHit>, BuildControl* = nullptr);

} // namespace wb
