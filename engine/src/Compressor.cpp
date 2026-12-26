// The whole-song compressors. The steps follow Blink's DynamicsCompressor (part of the Chrome browser), because the
// original's sound depends on details the public standard leaves out: a 6 ms delay, a boost worked out from the settings,
// and a release that speeds up when more is being held back.
//
// Based on third_party/blink/renderer/platform/audio/dynamics_compressor.cc
// Copyright (C) 2011 Google Inc. All rights reserved. The licence is in engine/thirdparty/chromium/LICENSE.txt.
#include "Block.h"

namespace wb {
namespace {

float toDecibels(float v) { return 20 * (float) fdlibm::log10(v); }
float toLinear(float d) { return (float) fdlibm::exp((double) (0.05f * d) * 2.302585092994046); }

class Compressor final : public Block {
public:
    Compressor(Rate r, double threshold, double ratio, double knee, double attack, double release) : rate((float) r.perSecond), late((unsigned) (.006f * rate)) {
        const double v[] = { threshold, ratio, knee, attack, release };
        for (int i = 0; i < 5; i++) targets[i] = (float) v[i];
        for (auto& s : store) s.assign(late + 1, 0.f);
        reset();
    }
    const char* id() const override { return "compressor"; }
    const char* name() const override { return "Compressor"; }
    const std::vector<ControlInfo>& controls() const override {
        static const std::vector<ControlInfo> c { { "threshold", "Starts at", -100, 0, -24 }, { "ratio", "Strength", 1, 20, 12 }, { "knee", "Softness", 0, 40, 30 }, { "attack", "Reacts in", 0, 1, .003 }, { "release", "Lets go in", 0, 1, .25 } };
        return c;
    }
    int delay() const override { return (int) late; }
    void reset() override { detector = 0; gain = 1; deepest = -1; inDivision = 0; at = 0; for (auto& s : store) std::fill(s.begin(), s.end(), 0.f); }

    void process(float* L, float* R, int n, const Moment&) override {
        for (int i = 0; i < n; i++) {
            if (inDivision == 0) startDivision();
            const float l = L[i], r = R[i];
            const float in = std::max(std::abs(l), std::abs(r));
            store[0][at] = l; store[1][at] = r;

            // follow how much the curve wants to hold back
            float attenuation = 1, letGo = quietRelease;
            if (in > .0001f && in >= startLinear) {
                attenuation = curve(in, k) / in;
                const float held = std::max(2.f, -toDecibels(attenuation));
                if (held > 2.f) letGo = toLinear(held / (.0025f * rate)) - 1;
            }
            detector += (attenuation - detector) * (attenuation > detector ? letGo : 1.f);
            detector = std::min(1.f, detector);

            if (slew < 1) gain += (wanted - gain) * slew;
            else gain = std::min(1.f, gain * slew);

            const float total = boost * (float) fdlibm::sin((double) (halfPi * gain));
            at = at == late ? 0 : at + 1;           // now points at the oldest stored sample
            L[i] = store[0][at] * total; R[i] = store[1][at] * total;
            if (++inDivision == 32) { inDivision = 0; if (std::abs(detector) < 1.2e-38f) detector = 0; if (std::abs(gain) < 1.2e-38f) gain = 0; }
        }
    }

private:
    static constexpr float halfPi = 1.570796326794896619f;

    // every 32 samples: how fast to move, and which way
    void startDivision() {
        const float now[] = { targets[0], targets[1], targets[2], targets[3], targets[4] };
        if (!std::equal(now, now + 5, used)) { std::copy(now, now + 5, used); newSettings(); }
        wanted = (float) fdlibm::asin(detector) / halfPi;
        const bool releasing = wanted > gain;
        float gap = wanted == 0 ? (releasing ? -1.f : 1.f) : toDecibels(gain / wanted);
        if (releasing) {
            deepest = -1;
            if (!std::isfinite(gap)) gap = -1;
            const float x = .25f * (std::clamp(gap, -12.f, 0.f) + 12), x2 = x * x;
            slew = toLinear(5 / (poly[0] + poly[1] * x + poly[2] * x2 + poly[3] * (x2 * x) + poly[4] * (x2 * x2)));
        } else {
            if (!std::isfinite(gap)) gap = 1;
            if (deepest == -1 || deepest < gap) deepest = gap;
            slew = 1 - (float) fdlibm::pow(.25f / std::max(.5f, deepest), 1 / attackSamples);
        }
    }

    void newSettings() {
        threshold = used[0]; slope = 1 / used[1];
        startLinear = toLinear(threshold);
        k = kneeStrength(slope, used[2]);
        kneeEndDb = threshold + used[2]; kneeEnd = toLinear(kneeEndDb); kneeEndOut = toDecibels(kneePart(kneeEnd, k));
        boost = (float) fdlibm::pow(1 / curve(1, k), .6f);
        attackSamples = std::max(.001f, used[3]) * rate;
        quietRelease = toLinear(2.f / (.0025f * rate)) - 1;
        // a smooth curve through four release speeds
        constexpr float z1 = .09f, z2 = .16f, z3 = .42f, z4 = .98f;
        constexpr float base[] = {
            .9999999999999998f * z1 + 1.8432219684323923e-16f * z2 - 1.9373394351676423e-16f * z3 + 8.824516011816245e-18f * z4,
            -1.5788320352845888f * z1 + 2.3305837032074286f * z2 - .9141194204840429f * z3 + .1623677525612032f * z4,
            .5334142869106424f * z1 - 1.272736789213631f * z2 + .9258856042207512f * z3 - .18656310191776226f * z4,
            .08783463138207234f * z1 - .1694162967925622f * z2 + .08588057951595272f * z3 - .00429891410546283f * z4,
            -.042416883008123074f * z1 + .1115693827987602f * z2 - .09764676325265872f * z3 + .028494263462021576f * z4 };
        for (int i = 0; i < 5; i++) poly[i] = rate * used[4] * base[i];
    }

    float kneePart(float x, float kk) const { return x < startLinear ? x : startLinear + (1 - (float) fdlibm::exp((double) (-kk * (x - startLinear)))) / kk; }
    float curve(float x, float kk) const { return x < kneeEnd ? kneePart(x, kk) : toLinear(kneeEndOut + slope * (toDecibels(x) - kneeEndDb)); }
    float kneeStrength(float wantedSlope, float kneeDb) const {
        const float x = toLinear(threshold + kneeDb);
        float x2 = 1, db2 = 0; const float db1 = threshold + kneeDb;
        if (!(x < startLinear)) { x2 = (float) (x * 1.001); db2 = toDecibels(x2); }
        float low = .1f, high = 10000, kk = 5, s = 1;
        for (int i = 0; i < 15; i++) {
            if (!(x < startLinear)) s = (toDecibels(kneePart(x2, kk)) - toDecibels(kneePart(x, kk))) / (db2 - db1);
            (s < wantedSlope ? high : low) = kk;
            kk = std::sqrt(low * high);
        }
        return kk;
    }

    const float rate; const unsigned late;
    Samples store[2]; unsigned at = 0;
    float used[5] = { -1000, 0, 0, 0, 0 };
    float threshold = 0, slope = 1, startLinear = 1, k = 1, kneeEndDb = 0, kneeEnd = 1, kneeEndOut = 0, boost = 1, attackSamples = 1, quietRelease = 0, poly[5] {};
    float detector = 0, gain = 1, deepest = -1, slew = 0, wanted = 0;
    int inDivision = 0;
};

} // namespace
std::unique_ptr<Block> makeCompressor(Rate r, double t, double ratio, double knee, double a, double rel) { return std::make_unique<Compressor>(r, t, ratio, knee, a, rel); }
} // namespace wb
