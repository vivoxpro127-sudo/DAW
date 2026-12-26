// Works out speed, bars, key and sections from the sound itself. Everything here is a suggestion that can be corrected by hand.
#pragma once
#include "Song.h"

namespace wb {

// Bars from a list of beats, in seconds. first: the number of a beat that starts a bar. Gives one steady speed if the beats allow it,
// or a slightly different speed in every bar if the playing drifts. Missing and doubled beats are put right.
Timing timingFromBeats(std::vector<double> beats, int first, int beatsPerBar);
// The same from beats and bar starts that another program found.
Timing timingFromBeats(const std::vector<double>& beats, const std::vector<double>& barStarts);

// How well notes sit on the beats of this timing: near 0 for notes that ignore it, near 1 for notes exactly on it.
double onTheBeat(const std::vector<Note>&);

} // namespace wb
