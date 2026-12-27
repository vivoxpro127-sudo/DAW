// The effects of a single part. Each leaves the sound untouched, to the last bit, while its control stands at zero, and none makes it
// late. Each works by how loud the part is at the moment, not by fixed levels, so turning a part up or down never changes its character.
#include "Block.h"

namespace wb {
namespace {

inline void quiet(double& v) { if (std::abs(v) < 1e-20) v = 0; }

// Bass and middle, beside the existing tone control for the top.
class Balance final : public Block {
public:
    explicit Balance(Rate r) : rate(r), low(r), mid(r) {}
    const char* id() const override { return "balance"; } const char* name() const override { return "Bass and middle"; }
    const std::vector<ControlInfo>& controls() const override { static const std::vector<ControlInfo> c { { "low", "Bass", -1, 1, 0 }, { "mid", "Middle", -1, 1, 0 } }; return c; }
    void reset() override { for (auto& f : side) f.z1 = f.z2 = 0; }
    void process(float* L, float* R, int n, const Moment&) override {
        const double a = targets[0].load(std::memory_order_relaxed), b = targets[1].load(std::memory_order_relaxed); if (jumps.exchange(false, std::memory_order_acquire)) { low.jump(a); mid.jump(b); update(); } else { low.aim(a); mid.aim(b); }
        const auto moving = [&] { return low.moving() || mid.moving(); }; if (!moving() && low.value() == 0 && mid.value() == 0) { reset(); return; }
        for (int i = 0; i < n;) { const int m = moving() ? std::min(16, n - i) : n - i; if (moving()) { for (int k = 0; k < m; k++) { low.next(); mid.next(); } update(); } for (int k = 0; k < m; k++) { L[i + k] = (float) side[1].next(side[0].next(L[i + k])); R[i + k] = (float) side[3].next(side[2].next(R[i + k])); } i += m; }
        for (auto& f : side) { quiet(f.z1); quiet(f.z2); }
    }
private:
    void update() { for (int c = 0; c < 4; c += 2) { side[c].set(FilterType::lowShelf, 150, std::sqrt(.5), low.value() * 10, rate); side[c + 1].set(FilterType::bell, 850, .7, mid.value() * 9, rate); } }
    const Rate rate; Glide low, mid; Biquad side[4];
};

// How loud the sound has been lately: rises within a twentieth of a second, falls within a second and a half.
struct Lately { double up, down, v = 0; explicit Lately(Rate r) : up(1 - fdlibm::exp(-1 / (.03 * r.perSecond))), down(1 - fdlibm::exp(-1 / (1.5 * r.perSecond))) {} double next(double x) { v += (x - v) * (x > v ? up : down); return v; } };

class Drive final : public Block {
public:
    explicit Drive(Rate r) : amount(r), level(r) {}
    const char* id() const override { return "drive"; } const char* name() const override { return "Drive"; }
    const std::vector<ControlInfo>& controls() const override { static const std::vector<ControlInfo> c { { "drive", "Drive", 0, 1, 0 } }; return c; }
    void reset() override { level.v = 0; }
    void process(float* L, float* R, int n, const Moment&) override {
        const double wanted = targets[0].load(std::memory_order_relaxed); if (jumps.exchange(false, std::memory_order_acquire)) amount.jump(wanted); else amount.aim(wanted); if (!amount.moving() && amount.value() == 0) { reset(); return; }
        for (int i = 0; i < n; i++) {
            const double a = amount.next(), e = level.next(std::max(std::abs(L[i]), std::abs(R[i]))) + 1e-5, push = .6 + 5 * a * a, back = e / (push / (1 + push * .55)), mix = std::min(1., a * 4);
            const auto bend = [&](double x) { const double u = x / e * push; return u / (1 + std::abs(u) * (u > 0 ? .55 : .7)) * back; }; L[i] = (float) (L[i] + (bend(L[i]) - L[i]) * mix); R[i] = (float) (R[i] + (bend(R[i]) - R[i]) * mix);
        }
        quiet(level.v);
    }
private:
    Glide amount; Lately level;
};

// Holds back whatever stands out from the average, but lets the first moment of every hit through.
class Punch final : public Block {
public:
    explicit Punch(Rate r) : amount(r), late(r), rise(1 - fdlibm::exp(-1 / (.012 * r.perSecond))), fall(1 - fdlibm::exp(-1 / (.09 * r.perSecond))) {}
    const char* id() const override { return "punch"; } const char* name() const override { return "Punch"; }
    const std::vector<ControlInfo>& controls() const override { static const std::vector<ControlInfo> c { { "punch", "Punch", 0, 1, 0 } }; return c; }
    void reset() override { now = held = 0; late.v = 0; }
    void process(float* L, float* R, int n, const Moment&) override {
        const double wanted = targets[0].load(std::memory_order_relaxed); if (jumps.exchange(false, std::memory_order_acquire)) amount.jump(wanted); else amount.aim(wanted); if (!amount.moving() && amount.value() == 0) { reset(); return; }
        for (int i = 0; i < n; i++) {
            const double a = amount.next(), x = std::max(std::abs(L[i]), std::abs(R[i])), usual = late.next(x) * .35 + 1e-6; now += (x - now) * (x > now ? rise : fall);
            const double over = 20 * std::log10((now + 1e-7) / usual), cut = over > 0 ? -over * .7 * a : std::min(6., -over * .25) * a; held += (cut - held) * rise; const float g = (float) std::exp((held + 3.5 * a) * .11512925); L[i] *= g; R[i] *= g;
        }
        quiet(now); quiet(late.v); quiet(held);
    }
private:
    Glide amount; Lately late; const double rise, fall; double now = 0, held = 0;
};

// Widens a sound with two short delays of its middle, added on one side and taken away on the other. Heard on one speaker they cancel out.
class Width final : public Block {
public:
    explicit Width(Rate r) : amount(r), near(r.count(48000 * .0091)), far(r.count(48000 * .0149)) { size = 1; while (size < far + 2) size *= 2; line.assign((size_t) size, 0.f); smooth = 1 - fdlibm::exp(-kTau * 180 / r.perSecond); }
    const char* id() const override { return "width"; } const char* name() const override { return "Width"; }
    const std::vector<ControlInfo>& controls() const override { static const std::vector<ControlInfo> c { { "width", "Width", 0, 1, 0 } }; return c; }
    void reset() override { if (used) { std::fill(line.begin(), line.end(), 0.f); used = false; } at = 0; low = 0; }
    int64_t tail() const override { return far; }
    void process(float* L, float* R, int n, const Moment&) override {
        const double wanted = targets[0].load(std::memory_order_relaxed); if (jumps.exchange(false, std::memory_order_acquire)) amount.jump(wanted); else amount.aim(wanted); if (!amount.moving() && amount.value() == 0) { reset(); return; } used = true;
        // two short delays of the middle, one added and one taken away: they cancel in one channel what they add in the other. Nothing moves by itself, so it sounds the same every time
        for (int i = 0; i < n; i++) { const double m = (L[i] + R[i]) * .5; low += (m - low) * smooth; line[(size_t) at] = (float) (m - low); const float side = (float) (amount.next() * .75) * (line[(size_t) ((at - near) & (size - 1))] - line[(size_t) ((at - far) & (size - 1))]); L[i] += side; R[i] -= side; at = (at + 1) & (size - 1); }
        quiet(low);
    }
private:
    Glide amount; const int near, far; int size, at = 0; Samples line; double smooth, low = 0; bool used = false;
};

// Repeats in time with the beat, from side to side, each softer and darker than the one before.
class Repeats final : public Block {
public:
    explicit Repeats(Rate r) : amount(r), rate(r.perSecond), cross(r.count(1440)) { size = 1; while (size < rate * 2.1) size *= 2; line.assign((size_t) size * 2, 0.f); dull = 1 - fdlibm::exp(-kTau * 4200 / rate); thin = 1 - fdlibm::exp(-kTau * 220 / rate); }
    const char* id() const override { return "echo"; } const char* name() const override { return "Echo"; }
    const std::vector<ControlInfo>& controls() const override { static const std::vector<ControlInfo> c { { "echo", "Echo", 0, 1, 0 }, { "seconds", "Time between echoes", .02, 2, .375 } }; return c; }
    void reset() override { if (used) { std::fill(line.begin(), line.end(), 0.f); used = false; } at = 0; for (double* v : { d, d + 1, t, t + 1 }) *v = 0; gone = 0; }
    int64_t tail() const override { return (int64_t) (rate * 4); }
    void process(float* L, float* R, int n, const Moment&) override {
        const double wanted = targets[0].load(std::memory_order_relaxed); const int gap = std::clamp((int) std::lround(targets[1].load(std::memory_order_relaxed) * rate), 32, size - 2); if (jumps.exchange(false, std::memory_order_acquire)) { amount.jump(wanted); now = before = gap; mix = cross; } else amount.aim(wanted);
        if (!amount.moving() && amount.value() == 0) { reset(); now = before = gap; mix = cross; return; } used = true; if (gap != now && mix >= cross) { before = now; now = gap; mix = 0; }
        for (int i = 0; i < n; i++) {
            const auto read = [&](int back, int c) { return line[(size_t) (((at - back) & (size - 1)) * 2 + c)]; }; float e[2]; for (int c = 0; c < 2; c++) { e[c] = read(now, c); if (mix < cross) { const float f = (float) mix / (float) cross; e[c] = e[c] * f + read(before, c) * (1 - f); } } if (mix < cross) mix++;
            const double in = (L[i] + R[i]) * .5; float w[2]; for (int c = 0; c < 2; c++) { const double x = (c ? 0 : in) + e[1 - c] * .55; d[c] += (x - d[c]) * dull; t[c] += (d[c] - t[c]) * thin; w[c] = (float) (d[c] - t[c]); } line[(size_t) at * 2] = w[0]; line[(size_t) at * 2 + 1] = w[1]; at = (at + 1) & (size - 1); const float a = (float) (amount.next() * .8); L[i] += e[0] * a; R[i] += e[1] * a;
        }
        for (double* v : { d, d + 1, t, t + 1 }) quiet(*v);
    }
private:
    Glide amount; const double rate; const int cross; int size, at = 0, now = 0, before = 0, mix = 0, gone = 0; Samples line; double d[2] {}, t[2] {}, dull, thin; bool used = false;
};

} // namespace
std::unique_ptr<Block> makeBalance(Rate r) { return std::make_unique<Balance>(r); }
std::unique_ptr<Block> makeDrive(Rate r) { return std::make_unique<Drive>(r); }
std::unique_ptr<Block> makePunch(Rate r) { return std::make_unique<Punch>(r); }
std::unique_ptr<Block> makeWidth(Rate r) { return std::make_unique<Width>(r); }
std::unique_ptr<Block> makeRepeats(Rate r) { return std::make_unique<Repeats>(r); }
} // namespace wb
