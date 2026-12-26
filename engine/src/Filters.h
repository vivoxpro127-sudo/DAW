// Tone filters and noise.
#pragma once
#include "Basics.h"

namespace wb {

enum class FilterType { lowPass, highPass, bandPass, bell, highShelf, lowShelf };

struct ToneFilter { FilterType type; double frequency, q, gain = 0; };

// One second-order filter. Process one sample at a time, or a whole buffer.
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(FilterType, double frequency, double q, double gainDb, Rate);
    static Biquad design(FilterType, double frequency, double q, double gainDb, double rate);     // the textbook formulas
    double strengthAt(double hz, double rate) const;                                             // how much power of one tone gets through
    double next(double v) { const double y = b0 * v + z1; z1 = b1 * v - a1 * y + z2; z2 = b2 * v - a2 * y; return y; }
};

// A filter designed at 48,000 bends its response near the top of its range, and that is part of the sound. Run at another
// rate it would bend elsewhere: a snare at 96,000 would be brighter. This finds the settings that give the same response
// to every tone as at 48,000. (a1, a2) and (b0, b1, b2) are changed in place.
void matchReference(double& b0, double& b1, double& b2, double& a1, double& a2, Rate);

// The simplest smoothing filter, y += c * (x - y), with the same response at any rate.
struct Smoother {
    double b0 = 1, b1 = 0, a = 0, before = 0, y = 0;
    void set(double c, Rate);
    double next(double x) { y = b0 * x + b1 * before + a * y; before = x; return y; }
};

void filterWhole(float* x, int n, const ToneFilter&, Rate);

// White noise between -1 and 1. At 48,000 it is the original's noise exactly. At other rates it keeps the same
// strength per tone and the same upper limit, so snares and hats do not turn dull or hissy.
class Noise {
public:
    Noise(Random& r, Rate rate, int stream = 0);      // stream: a different number for each of several noises made side by side
    Noise(const Noise&) = delete;
    double next() { if (reference) return random.next() * 2 - 1; double v = own.next(); v = limited ? (v < .5 ? -strength : strength) : (v * 2 - 1) * 1.7320508075688772 * strength; if (limited) for (auto& f : limit) v = f.next(v); return v; }
    // At other rates noise uses its own random numbers (above 48,000 only their signs: once limited, its peaks are then like the original's). This moves the shared ones on as far as 48,000 would have,
    // so that every later note gets the same tuning and starting point at any rate.
    void keepInStep(int64_t drawsAt48k) { if (!reference) random.skip(drawsAt48k); }
private:
    Random& random; Random own;
    bool reference, limited;
    double strength;
    Biquad limit[4];
};

} // namespace wb
