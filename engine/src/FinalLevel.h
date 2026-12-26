// The last step for a finished song: an even loudness with no overshoots.
#pragma once
#include "PartEffects.h"
#include <deque>

namespace wb {

// Works on sound as it streams past, so playback and saving use the very same steps.
// The output is late by delay() samples; feed that many samples of silence at the end to get the rest.
class FinalLevel {
public:
    explicit FinalLevel(Rate, double ceilingDb = -1);
    void setGain(double g) { gain = g; }                   // decibels(target - measured loudness)
    void process(float* left, float* right, int n);
    void reset();
    int delay() const { return look; }
private:
    const int look; const double ceiling, attack, release;
    double gain = 1, env = 1;
    int64_t written = 0;
    std::vector<float> storeL, storeR;
    struct Peak { float need; int64_t at; };
    std::vector<Peak> queue; size_t head = 0, tail = 0;     // a fixed ring, so nothing is allocated while playing
};

// Whole-song version, giving exactly what the original's saved songs had.
void finalLevel(Samples& left, Samples& right, Rate, double target = -14, double ceilingDb = -1);

} // namespace wb
