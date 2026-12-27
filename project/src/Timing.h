// How time runs in a song: where the first bar starts, how fast it goes, and how many beats a bar has.
// Notes are placed in steps, a quarter of a beat each (a sixteenth note), counted from the start of bar 1.
// A steady song has one speed. A recording that drifts can have a slightly different speed in every bar.
#pragma once
#include "Basics.h"

#include <memory>
#include <vector>

namespace wb {

// From this bar on (the first bar is 0). Speed counts quarter notes, as note files do.
struct Tempo { int bar = 0; double bpm = 120; int beats = 4, unit = 4; bool operator==(const Tempo&) const = default; double steps() const { return 16. * beats / unit; } };

class Timing {
public:
    Timing(double bpm = 120, int beats = 4, int unit = 4, double start = 0) : Timing(start, { { 0, bpm, beats, unit } }) {}
    Timing(double start, std::vector<Tempo> changes);           // sorted and tidied: bar 0 always has an entry, equal neighbours are joined

    double start() const { return table->start; }               // seconds from the start of the recordings to bar 1
    const std::vector<Tempo>& changes() const { return table->changes; }
    double bpm() const { return table->main; }                  // the speed most of the song uses
    int beats() const { return at(0).beats; } int unit() const { return at(0).unit; }
    bool steady() const { return table->changes.size() == 1; }
    bool plain() const { return steady() && start() == 0; }     // steps and seconds are then simply in proportion
    double step() const { return 60 / bpm() / 4; }              // seconds, at the main speed

    double seconds(double step) const;
    double steps(double seconds) const;
    double stepOfBar(int bar) const; double secondsOfBar(int bar) const { return seconds(stepOfBar(bar)); }
    int barOfStep(double step) const; int barAt(double seconds) const { return barOfStep(steps(seconds) + 1e-6); }     // below 0 before bar 1
    const Tempo& at(int bar) const;
    double firstStep() const { return plain() ? 0 : steps(0); } // where the recordings start; below 0 if bar 1 comes later

    // The felt beat: a quarter note, or three eighths in 6/8 and its relatives. In steps.
    static double beatSteps(int beats, int unit) { return unit == 8 && beats % 3 == 0 && beats > 3 ? 6 : 16. / unit; }
    double feltSpeed(int bar = 0) const { const auto& t = at(bar); return t.bpm * 4 / beatSteps(t.beats, t.unit); }

    // ---- corrections by hand. Each returns the changed timing ----
    Timing withBpm(double bpm) const;                           // steady, at this speed
    Timing withMeter(int beats, int unit) const;                // the bars are counted anew; the beats stay where they are
    Timing withStart(double seconds) const;                     // everything moves along
    // A bar line belongs here. In a steady song the speed changes to fit; in a drifting one only the bars beside it stretch.
    Timing withBarAt(int bar, double seconds) const;
    Timing withBarOneAt(double seconds) const;                  // the song's first bar starts here. In a drifting song the beats stay where they are
    Timing withBarsMoved(double steps) const;                   // every bar line moves along the beats, for when the count starts on the wrong one
    Timing withSpeedTimes(double) const;                        // 2 or .5: the same beats, counted twice as fast or half as fast

    bool operator==(const Timing& o) const { return table == o.table || (table->start == o.table->start && table->changes == o.table->changes); }
private:
    struct Table { double start = 0, main = 120; std::vector<Tempo> changes; std::vector<double> step, second; };     // step and second: where each change begins
    size_t entry(double step) const;
    Timing countedFrom(double step) const;                      // bars laid anew from this step on, with every beat kept in place
    std::shared_ptr<const Table> table;
};

} // namespace wb
