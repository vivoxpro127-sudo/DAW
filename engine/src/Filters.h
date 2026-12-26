// Tone filters and noise.
#pragma once
#include "Basics.h"

namespace wb {

enum class FilterType { lowPass, highPass, bandPass, bell, highShelf, lowShelf };

struct ToneFilter { FilterType type; double frequency, q, gain = 0; };

// One second-order filter. Process one sample at a time, or a whole buffer.
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(FilterType, double frequency, double q, double gainDb, double rate);
    double next(double v) { const double y = b0 * v + z1; z1 = b1 * v - a1 * y + z2; z2 = b2 * v - a2 * y; return y; }
};
void filterWhole(float* x, int n, const ToneFilter&, Rate);

// White noise between -1 and 1. At 48,000 it is the original's noise exactly. At other rates it keeps the same
// strength per tone and the same upper limit, so snares and hats do not turn dull or hissy.
class Noise {
public:
    Noise(Random& r, Rate rate);
    double next() { double v = random.next() * 2 - 1; if (reference) return v; v *= strength; if (limited) for (auto& f : limit) v = f.next(v); return v; }
private:
    Random& random;
    bool reference, limited;
    double strength;
    Biquad limit[4];
};

} // namespace wb
