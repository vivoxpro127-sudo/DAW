// The one kind of plug for everything in the mixer. Tone, pump, echo and compressors all connect this way, and so will
// later effects, instruments and plug-ins. Each block states its controls, its delay, its tail and where its sound comes from.
#pragma once
#include "Filters.h"

namespace wb {

struct ControlInfo { const char* id; const char* name; double low, high, start; };

// What a block may need to know about the moment it is working on.
struct Moment {
    const float* pump = nullptr;        // how far the pump is pressed, 0 to 1, one value per sample
};

class Block {
public:
    virtual ~Block() = default;
    virtual const char* id() const = 0;
    virtual const char* name() const = 0;
    virtual const std::vector<ControlInfo>& controls() const = 0;
    virtual Origin origin() const { return Origin::calculated; }

    // Safe from any thread. A moved control glides to its new value, so nothing clicks. "jump" skips the glide.
    void set(int control, double value, bool jump = false) { targets[(size_t) control].store((float) value, std::memory_order_relaxed); if (jump) jumps.store(true, std::memory_order_release); }
    double get(int control) const { return targets[(size_t) control].load(std::memory_order_relaxed); }

    virtual void process(float* left, float* right, int n, const Moment&) = 0;      // changes the sound in place
    virtual void reset() = 0;
    virtual int delay() const { return 0; }                                         // samples this block makes the sound late
    virtual int64_t tail() const { return 0; }                                      // samples it keeps sounding after its input stops

protected:
    static constexpr int maxControls = 8;
    std::atomic<float> targets[maxControls] {};
    std::atomic<bool> jumps { true };
};

// A value that glides to its target the way the browser's controls do (a fiftieth of a second).
class Glide {
public:
    Glide(Rate r = {}, double v = 0) : step(1 - fdlibm::exp(-1 / (.02 * r.perSecond))), now(v), target(v) {}
    void aim(double t) { target = t; }
    void jump(double t) { now = target = t; }
    bool moving() const { return now != target; }
    double next() { if (now == target) return now; now += (target - now) * step; if (std::abs(target - now) < 1e-6) now = target; return now; }
    double value() const { return now; }
private:
    double step, now, target;
};

// Tone: up to 10 dB darker or brighter above 2,400 Hz. Control 0: -1 to 1.
std::unique_ptr<Block> makeTone(Rate);
// Pump with the beat: dips on every kick and snare. Control 0: 0 to 14 dB.
std::unique_ptr<Block> makePumpDip(Rate);
// Left to right. Control 0: -1 to 1. Control 1: whether the sound has one channel.
std::unique_ptr<Block> makePosition(Rate);
// The effects of a part, all off at 0. Bass and middle: -1 to 1 each. Drive, punch and width: 0 to 1. Echo: 0 to 1, and the seconds between echoes.
std::unique_ptr<Block> makeBalance(Rate); std::unique_ptr<Block> makeDrive(Rate); std::unique_ptr<Block> makePunch(Rate); std::unique_ptr<Block> makeWidth(Rate); std::unique_ptr<Block> makeRepeats(Rate);
// Compressor: follows the method used by the Chrome browser, including the delay and boost it adds.
// Controls: threshold dB, ratio, knee dB, attack s, release s.
std::unique_ptr<Block> makeCompressor(Rate, double threshold, double ratio, double knee, double attack, double release);
// Echo: a room, given as the sound of one clap in it. Replaces the sound by its echo alone.
std::unique_ptr<Block> makeEcho(Rate, const Samples& left, const Samples& right);

} // namespace wb
