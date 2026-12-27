// Sounds a song brings along itself: an instrument or a drum kit made to resemble one of its stems, and the way that stem's
// loudness and tone move through the song. How they are made from a stem is in the project library (Learn.h).
#pragma once
#include "Drums.h"
#include "PartAudio.h"

#include <array>
#include <map>

namespace wb {

// ---- an instrument, worked out from the strength of its overtones over time ----
struct OwnTone {
    static constexpr int tones = 28, moments = 9;
    static constexpr std::array<int, tones> overtone { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 20, 24, 28, 32, 40, 48, 64, 80, 96, 128, 160, 200 };
    static constexpr std::array<double, moments> moment { 0, .015, .035, .07, .14, .28, .55, 1.1, 2.2 };        // seconds after the note starts
    std::array<std::array<float, moments>, tones> level {};     // dB
    static constexpr int places = 14;                           // on top of that, what the instrument's body does to every tone, by how high the tone itself is
    static double placeOf(double hz) { return clampTo(std::log2(hz / 60) / std::log2(16000 / 60.) * (places - 1), 0, places - 1.001); }
    std::array<float, places> body {};                          // dB, from 60 to 16,000 Hz
    double bodyAt(double hz) const { const double p = placeOf(hz); const int i = (int) p; return body[(size_t) i] + (body[(size_t) i + 1] - body[(size_t) i]) * (p - i); }
    double release = .08;                                       // seconds until it has all but faded once the note ends
    int voices = 1; double detune = 0, width = 0;               // copies of each note, slightly out of tune with each other, spread between left and right
    bool operator==(const OwnTone&) const = default;
};
struct ToneKnobs { double attack = 0, release = 0, thick = 0, bright = 0, octave = 0; bool operator==(const ToneKnobs&) const = default; };      // changes by hand, each from -1 to 1, 0 for as it is; octave: whole ones
// Adds every note to the canvas. Notes are in steps of this many seconds. tuning: cents above the usual pitch.
struct Canvas;
void playOwnTone(const Canvas&, const std::vector<Note>&, double stepSeconds, const OwnTone&, const ToneKnobs&, double tuning, Rate, BuildControl* = nullptr);

// ---- recorded sounds, played whole and at their own pitch: one hit or a few for each kind of drum, or one for every key ----
struct OwnKit {
    struct Shot { Samples left, right; };
    static constexpr double lead = .003, keyedLead = .03;       // each recording starts this many seconds before its hit
    std::map<Drum, std::vector<Shot>> shots;                    // at the loudness of a hit of strength 110
    std::map<int, std::vector<Shot>> keyed;                     // by key. Several sounds can share a key: a note's take says which. If there are any, the drums above are not used
};
void playOwnKit(const Canvas&, const std::vector<Note>&, double stepSeconds, const OwnKit&, const DrumKit& forOthers, Rate, BuildControl* = nullptr);

// ---- how a stem's loudness moves in every range of tones ----
struct Course {
    static constexpr int bands = 26; static constexpr double perSecond = 86;
    std::vector<uint8_t> level;                                 // rows of bands: half-dB steps, 0 for silence, 255 for the loudest
    int count() const { return (int) (level.size() / bands); }
    static double centre(int band);                             // Hz
};
Course courseOf(const PartAudio&, int64_t shift, double seconds, BuildControl* = nullptr);
// Moves the sound's loudness and tone towards the course. amount: 0 to 1.
void follow(PartAudio&, const Course&, double amount, BuildControl* = nullptr);

} // namespace wb
