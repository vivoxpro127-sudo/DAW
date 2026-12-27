// The heart of the program: turns stems into notes and instruments, and leaves the rest to the listener.
// Drums, synths and the like: the repeating sounds are found, cut out of the stem, and played by notes; every synth gets a row of its own,
// and what the sounds do not explain stays as a quiet recording. Bass: its notes, played by an instrument that is made to resemble it.
// Afterwards the program listens to the result. Is it not close enough to the stem, then the stem simply stays the recording it is.
// Singing stays a recording too, because notes cannot hold words; its melody is written down beside it.
#pragma once
#include "Ear.h"
#include "Learn.h"
#include "Library.h"

namespace wb {

struct Conversion { Song song; std::vector<std::string> messages; int parts = 0; };
// only: these parts, or every stem that has no notes yet. Writes the drum sounds it makes into the project folder, but not the song itself.
Conversion convert(const fs::path& folder, const Song&, const std::vector<int>& only = {}, const std::function<void(const std::string&)>& say = {}, BuildControl* = nullptr);
bool canConvert(const Song&, const Part&);
// How alike the notes must sound to their stem, from 0 to 1, or the stem stays as it is. itself: how alike the stem is to its own repeat one loop later, 0 if not known.
// Notes that explain a stem come out above that; the drums of version 0.4.0, which were plainly wrong, came out at 93% of it
constexpr double kCloseEnough = .6, kCloseEnoughDrums = .7;
inline double closeEnough(bool drums, double itself) { return std::max(drums ? kCloseEnoughDrums : kCloseEnough, .95 * itself); }
// Puts the result into a song that may have been changed while the work went on. before: the song the work began with.
void takeIn(Song&, const Song& before, const Conversion&);

// ---- its steps, open to the tests ----
// A steady song's exact speed and start, from many moments that lie on its beats. Unchanged if they do not agree with it.
Timing exactly(const Timing&, const std::vector<double>& moments, double seconds);
// Puts notes that are a hair beside a sixteenth note exactly on it, if the song is steady and most of its notes are.
void join(std::vector<Note>&, const Timing&, double closer);       // one note that was heard as two of the same key, fewer than this many seconds apart, becomes one again. The start nearest to a beat counts
void tidy(std::vector<Note>&, const Timing&, double within);

} // namespace wb
