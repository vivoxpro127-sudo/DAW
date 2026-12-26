#include "Block.h"

namespace wb {
namespace {

class Tone final : public Block {
public:
    explicit Tone(Rate r) : rate(r), amount(r) {}
    const char* id() const override { return "tone"; }
    const char* name() const override { return "Tone"; }
    const std::vector<ControlInfo>& controls() const override { static const std::vector<ControlInfo> c { { "tone", "Tone", -1, 1, 0 } }; return c; }
    void reset() override { for (auto& f : side) f.z1 = f.z2 = 0; }

    void process(float* L, float* R, int n, const Moment&) override {
        const double wanted = targets[0].load(std::memory_order_relaxed);
        if (jumps.exchange(false, std::memory_order_acquire)) { amount.jump(wanted); update(); } else amount.aim(wanted);
        if (!amount.moving() && amount.value() == 0) { reset(); return; }          // flat: the sound passes untouched, to the last bit
        for (int i = 0; i < n;) {
            const int m = amount.moving() ? std::min(16, n - i) : n - i;
            if (amount.moving()) { for (int k = 0; k < m; k++) amount.next(); update(); }
            for (int k = 0; k < m; k++) L[i + k] = (float) side[0].next(L[i + k]);
            for (int k = 0; k < m; k++) R[i + k] = (float) side[1].next(R[i + k]);
            i += m;
        }
        for (auto& f : side) { if (std::abs(f.z1) < 1e-20) f.z1 = 0; if (std::abs(f.z2) < 1e-20) f.z2 = 0; }
    }
private:
    void update() { for (auto& f : side) f.set(FilterType::highShelf, 2400, std::sqrt(.5), amount.value() * 10, rate); }
    const Rate rate; Glide amount; Biquad side[2];
};

class PumpDip final : public Block {
public:
    explicit PumpDip(Rate r) : depth(r) {}
    const char* id() const override { return "pump"; }
    const char* name() const override { return "Pump with the beat"; }
    const std::vector<ControlInfo>& controls() const override { static const std::vector<ControlInfo> c { { "pump", "Pump with the beat", 0, 14, 0 } }; return c; }
    void reset() override {}
    void process(float* L, float* R, int n, const Moment& m) override {
        const float asked = targets[0].load(std::memory_order_relaxed);
        if (asked != last) { last = asked; wanted = decibels(-(double) asked) - 1; }
        if (jumps.exchange(false, std::memory_order_acquire)) depth.jump(wanted); else depth.aim(wanted);
        if (!m.pump || (!depth.moving() && depth.value() == 0)) { for (int i = 0; i < n && depth.moving(); i++) depth.next(); return; }
        for (int i = 0; i < n; i++) { const float g = (float) (1 + m.pump[i] * (float) depth.next()); L[i] *= g; R[i] *= g; }
    }
private:
    Glide depth; float last = 0; double wanted = 0;
};

// Moving a stereo sound to one side folds the far side into the near one, so nothing in it is lost. This is the browser's
// method. A one-channel sound keeps the same strength everywhere. In the middle, the sound passes untouched.
class Position final : public Block {
public:
    explicit Position(Rate r) : place(r) {}
    const char* id() const override { return "position"; }
    const char* name() const override { return "Left to right"; }
    const std::vector<ControlInfo>& controls() const override { static const std::vector<ControlInfo> c { { "position", "Left to right", -1, 1, 0 }, { "oneChannel", "One channel", 0, 1, 0 } }; return c; }
    void reset() override {}
    void process(float* L, float* R, int n, const Moment&) override {
        const double wanted = targets[0].load(std::memory_order_relaxed); const bool one = targets[1].load(std::memory_order_relaxed) > .5f;
        if (jumps.exchange(false, std::memory_order_acquire)) place.jump(wanted); else place.aim(wanted);
        if (!place.moving() && place.value() == 0) return;
        Way now = way(place.value(), one);
        for (int i = 0; i < n;) {
            const int m = place.moving() ? std::min(16, n - i) : n - i; const Way from = now;
            if (place.moving()) { for (int k = 0; k < m; k++) place.next(); now = way(place.value(), one); }
            for (int k = 0; k < m; k++) {
                const float t = (float) (k + 1) / (float) m, l = L[i + k], r = R[i + k]; const auto mix = [t](float a, float b) { return a + (b - a) * t; };
                L[i + k] = l * mix(from.ll, now.ll) + r * mix(from.rl, now.rl); R[i + k] = l * mix(from.lr, now.lr) + r * mix(from.rr, now.rr);
            }
            i += m;
        }
    }
private:
    struct Way { float ll, rl, lr, rr; };                   // how much of left goes to the left, right to the left, and so on
    static Way way(double p, bool one) {
        if (one) { const double a = (p + 1) * kPi / 4, k = std::sqrt(2.); return { (float) (fdlibm::cos(a) * k), 0, 0, (float) (fdlibm::sin(a) * k) }; }
        const double a = (p <= 0 ? p + 1 : p) * kPi / 2, c = fdlibm::cos(a), s = fdlibm::sin(a);
        return p <= 0 ? Way { 1, (float) c, 0, (float) s } : Way { (float) c, 0, (float) s, 1 };
    }
    Glide place;
};

} // namespace
std::unique_ptr<Block> makePosition(Rate r) { return std::make_unique<Position>(r); }
std::unique_ptr<Block> makeTone(Rate r) { return std::make_unique<Tone>(r); }
std::unique_ptr<Block> makePumpDip(Rate r) { return std::make_unique<PumpDip>(r); }
} // namespace wb
