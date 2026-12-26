// Sounds and curves worked out once per song: the shared echo, and the dip that follows kick and snare.
#pragma once
#include "Drums.h"

namespace wb {

// A room made from fading noise. At 48,000 it is the original's room exactly.
Hit makeRoom(double seconds, int seed, Rate);

// How far the pump is pressed down, 0 to 1, for each kick and snare.
// The original worked it out 8,000 times a second and the browser drew straight lines between.
Samples pumpCurve(const std::vector<Note>& drums, double bpm, double seconds, double perSecond);

// The same curve worked out directly at any moment, so nothing needs stretching.
class Pump {
public:
    Pump() = default;
    Pump(const std::vector<Note>& drums, double bpm, Rate);
    static Pump likeTheBrowser(Samples curve, double curvePerSecond, Rate);     // only for comparing with the original
    void fill(int64_t from, float* out, int n) const;      // values for n samples starting at sample "from"
private:
    std::vector<int64_t> hits; int rise = 48, length = 0; std::vector<float> shape, browserCurve; double browserStep = 0;     // shape[0] is "rise" samples before the hit
};

} // namespace wb
