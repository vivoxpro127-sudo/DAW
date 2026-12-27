// Finds the sounds a stem is made of, and where each of them plays. Music of this kind is built from blocks of 8 bars: things come in or
// go out where a block begins, and inside it the same one, two or four bars come again and again. So the repeats are laid on top of
// each other first, which leaves a clean loop for every block. Then each sound is learned once, as a picture of its strength over
// time and pitch, together with the sixteenth notes it plays on, such that all of them together make up the loops. At last every sound is cut
// out of the recording where it stands most alone. Nothing is judged hit by hit, so a kick is the same kick everywhere.
#pragma once
#include "OwnSound.h"
#include "Timing.h"

#include <functional>

namespace wb {

struct LoopSound {
    Samples left, right;                    // cut out of the stem; starts OwnKit::keyedLead seconds before the hit. At the loudness of level 1
    int row = 0;                            // sounds that come and go together belong to one row. -1: an effect, on its own
    int key = 60; bool pitched = false;     // the note it is heard at, if it has one
    std::vector<int> also;                  // the other notes in it, if it is a chord
    Drum kind = Drum::tom;                  // in a drum stem
    double size = 0;                        // how much of the stem it makes up, against the others
};
struct LoopHit { int step = 0, sound = 0; double level = 0; };                  // step: sixteenth notes from bar 1. Level: how loud, against the sound as it was cut out
struct Loops {
    std::vector<LoopSound> sounds; std::vector<LoopHit> hits; int rows = 0;
    Samples restLeft, restRight;            // what the stem holds and the sounds do not explain
    double alike = 0, itself = 0;           // how alike the sounds played together are to the stem, and the stem to itself one loop later: about the most that can be reached
    double explained = 0;
};
constexpr double kRepeats = .4;             // a stem that resembles itself less than this is not built from loops, and no sounds are looked for. The owner's drums and synths: .7 and more. Strummed strings, each stroke a little different: .46. A howl without a pattern: .32
bool canLoop(const Timing&, double seconds);                                    // long enough, and with the same number of beats in every bar
Loops findLoops(const PartAudio&, int64_t shift, const Timing&, double seconds, bool drums, const std::function<void(const std::string&)>& say = {}, BuildControl* = nullptr);

// How alike two recordings sound, 0 to 1: the part their pictures have in common, loudness counted the way ears do. Both start at the start of the song.
struct Likeness { int bands = 0; std::vector<float> level; int count() const { return bands ? (int) level.size() / bands : 0; } };
Likeness pictureOf(const float* left, const float* right, int64_t length, double rate, BuildControl* = nullptr);
Likeness pictureOf(const PartAudio&, int64_t shift, double seconds, BuildControl* = nullptr);
double alike(const Likeness&, const Likeness&, int later = 0);                  // later: the second one is read this many moments later
double momentsPerSecond(double rate);

} // namespace wb
