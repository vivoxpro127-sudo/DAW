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
    void update() { for (auto& f : side) f.set(FilterType::highShelf, 2400, std::sqrt(.5), amount.value() * 10, rate.perSecond); }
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

} // namespace
std::unique_ptr<Block> makeTone(Rate r) { return std::make_unique<Tone>(r); }
std::unique_ptr<Block> makePumpDip(Rate r) { return std::make_unique<PumpDip>(r); }
} // namespace wb
