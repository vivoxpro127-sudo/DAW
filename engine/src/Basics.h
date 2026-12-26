// Small shared tools for the sound engine: the sample rate, repeatable random numbers and level sums.
#pragma once
#include "fdlibm.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <stdexcept>
#include <vector>

namespace wb {

using Samples = std::vector<float>;
constexpr double kPi = 3.141592653589793, kTau = kPi * 2;
constexpr double kReferenceRate = 48000;   // the rate the original sounds were designed at

inline double decibels(double d) { return fdlibm::pow(10, d / 20); }
inline double noteFrequency(double note) { return 440 * fdlibm::pow(2, (note - 69) / 12); }
inline double clampTo(double x, double lo, double hi) { return x < lo ? lo : x > hi ? hi : x; }
inline double roundHalfUp(double x) { return std::floor(x + 0.5); }

// The project's sample rate. Anything the original counted in samples at 48,000 is converted to time here,
// so sounds keep their length and tone at any rate. Nothing is ever converted between rates.
struct Rate {
    double perSecond = kReferenceRate;
    double scale() const { return perSecond / kReferenceRate; }
    bool isReference() const { return perSecond == kReferenceRate; }
    int count(double samplesAt48k) const { return isReference() ? (int) samplesAt48k : std::max(1, (int) roundHalfUp(samplesAt48k * scale())); }
    // A smoothing amount applied once per sample at 48,000, adjusted to act equally fast at this rate.
    double smoothing(double at48k) const { return isReference() ? at48k : 1 - fdlibm::pow(1 - at48k, 1 / scale()); }
};

// The original's own random numbers. The same starting number always gives the same sound.
class Random {
public:
    explicit Random(double startingNumber) {
        const double product = startingNumber * 2654435761.0;
        state = (uint32_t) (uint64_t) std::fmod(product, 4294967296.0);
        if (state == 0) state = 1;
    }
    double next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state / 4294967296.0; }
private:
    uint32_t state;
};

// Where a sound comes from. Used to check that a finished project holds no recordings.
enum class Origin { calculated, recording, unknown };

// Set while parts are built in the background, so an outdated build can stop early.
struct BuildControl {
    std::atomic<bool> cancelled { false };
    std::atomic<int> percent { 0 };
};
struct BuildCancelled {};

} // namespace wb
