// Drum kits: each hit is calculated once per kit, then placed on every note.
#pragma once
#include "Generators.h"

namespace wb {

enum class Drum { kick, snare, clap, rim, hat, openHat, crash, ride, shaker, tom };

struct Note { double start, length, pitch, strength; std::string word {}; uint32_t tag = 0; int take = 0; };   // start and length in quarter-beats. take: which of several sounds on the same key

Drum drumFor(double noteNumber);
struct Hit { Samples left, right; };
Hit makeHit(Drum, const DrumKit&, int seed, Rate, double noteNumber = 45);
// notes must be in order of start. step: samples per quarter-beat
void placeDrums(const Canvas&, const std::vector<Note>&, double step, const DrumKit&, Rate, BuildControl* = nullptr);

} // namespace wb
