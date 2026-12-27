// Listens to the stems: finds speed, bars, key and sections, checks whether the stems line up, and what they miss of the original mix.
// Works at the recordings' own sample rate. The results are suggestions, always shown as such, and can be corrected by hand.
#pragma once
#include "Detect.h"
#include "PartAudio.h"

namespace wb {

struct EarStem { int part = 0; Role role = Role::other; bool counts = true; std::string name; std::shared_ptr<const PartAudio> audio; int64_t shift = 0; double fileStart = -1; };      // counts: one of those that add up to the song
struct EarTask { std::vector<EarStem> stems; std::shared_ptr<const PartAudio> original; double rate = 0, seconds = 0; int find = Song::findAll; Timing timing; Notes drums; };

struct Findings {
    int found = 0;                                              // which of the Song::find... were looked for
    bool sureOfSpeed = false; Timing timing;
    Key key; double keyLead = 0;                                // how far ahead of the next likely key
    std::vector<Section> sections;

    // against the original mix
    struct Place { int part = 0; int64_t late = 0; double sure = 0; };       // late: this many samples behind the original. Sure: 0 to 1
    std::vector<Place> places;                                  // only stems that are out of place
    int unclear = 0;                                            // stems that could not be compared
    bool compared = false; double missing = -100, gain = 0;     // the loudness of what the stems leave out, compared to the original, and how much louder the original is, in dB
    struct Gap { double from = 0, to = 0, level = -100; }; std::vector<Gap> gaps;       // where most is missing

    int whole = 0; bool band = false;                           // this part holds what all the others hold together, so it is the finished song. Band: all but the voices
    struct Leak { int part = 0; double level = -100; }; std::vector<Leak> leaks;        // faint sound of the other parts in a stem's quiet moments, compared to its loud ones
    std::vector<std::pair<int, int>> twins;                     // stems that hold nearly the same sound
    std::vector<std::string> notes;                             // other things worth telling
};
Findings listen(const EarTask&, BuildControl* = nullptr);       // may take a while. Uses several processor cores; throws BuildCancelled

// Puts what was found into the song, as far as the song still asks for it (Song::toFind).
void takeIn(Song&, const Findings&);
// The same in plain words, for the message line.
std::string describe(const Song&, const Findings&);
std::string missingInWords(double missing);                     // "almost nothing", "a little"...

} // namespace wb
