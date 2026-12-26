#include "Generators.h"

namespace wb {
namespace {

// Rounds the corner of a saw or pulse wave so it does not buzz. p: place in the wave, d: step per sample.
double corner(double p, double d) {
    if (p < d) { p /= d; return p + p - p * p - 1; }
    if (p > 1 - d) { p = (p - 1) / d; return p * p + p + p + 1; }
    return 0;
}

// At other rates: the moving filter's settings that give the same response to every tone as at 48,000.
class Shape {
public:
    Shape(double resist, Rate r) : k(resist), rate(r) {}
    void at(double fc, double& g, double& kk, double& m0, double& m1, double& m2) const {
        const double h = fdlibm::tan(kPi * fc / kReferenceRate), t0 = 1 + h * (h + k), top = h * h / t0;
        double b0 = top, b1 = 2 * top, b2 = top, a1 = 2 * (h * h - 1) / t0, a2 = (1 - h * k + h * h) / t0;
        matchReference(b0, b1, b2, a1, a2, rate);
        const double high = 1 - a1 + a2; g = std::sqrt((1 + a1 + a2) / high);
        const double whole = 4 / high; kk = (whole - 1 - g * g) / g;
        m0 = whole * (b0 - b1 + b2) / 4; m2 = (whole * b1 - m0 * a1 * whole) / (2 * g * g); m1 = (whole * b0 - m0 * whole - m2 * g * g) / g;
    }
private:
    const double k; const Rate rate;
};

// Several waves per note, a filter that opens and closes, and a rise-and-fall shape.
class LayeredSynthGenerator final : public NoteGenerator {
public:
    LayeredSynthGenerator(const LayeredSynth& s, Rate r, Placement p) : P(s), rate(r), placement(p) {}

    void add(const Canvas& out, const NoteEvent& e, Random& random) override {
        const double SR = rate.perSecond;
        const int release = (int) (P.release * SR * 1.6), N = std::min(out.length - e.start, e.length + release);
        if (N <= 0) return;
        struct Osc { Wave wave; double p, d, l, r, w, wobble; };
        std::vector<Osc> os;
        const int U = P.voices;
        for (auto& layer : P.layers) {
            const bool sine = layer.wave == Wave::sine;
            for (int u = 0; u < (sine ? 1 : U); u++) {
                const double sp = U > 1 && !sine ? (double) u / (U - 1) * 2 - 1 : 0;
                const double f = noteFrequency(e.pitch + layer.octave * 12) * fdlibm::pow(2, (sp * P.detune + (random.next() - .5) * 3) / 1200);
                const int side = placement == Placement::balanced ? std::min(u, U - 1 - u) : u;
                const double pan = sp * P.spread * (side % 2 ? 1 : -1), g = layer.level / std::sqrt((double) (sine ? 1 : U));
                if (f < kReferenceRate * .45 && f < SR * .45)
                    os.push_back({ layer.wave, random.next(), f / SR, g * std::sqrt((1 - pan) / 2) * 1.414, g * std::sqrt((1 + pan) / 2) * 1.414, layer.width, layer.widthWobble });
            }
        }
        const double fenv = P.sweep, base = P.cutoff * fdlibm::pow(2, (e.pitch - 60) / 12 * P.keyFollow) * fdlibm::pow(2, (e.strength - .75) * P.strengthFollow);
        const double k = 1 / P.resonance, vg = fdlibm::pow(e.strength, 1.3);
        const double S = P.sustain, aS = std::max(1.0, P.attack * SR), dK = fdlibm::exp(-1 / (P.decay * SR)), rK = fdlibm::exp(-1 / (P.release * SR * .33));
        const double fa = std::max(1.0, P.sweepAttack * SR), fd = 1 / (P.sweepDecay * SR), vib = P.vibrato, lfo0 = random.next() * kTau, nz = P.noise, dr = P.drive;
        Noise hiss(random, rate);
        if (nz != 0) hiss.keepInStep(std::min(e.roomAt48k, e.lengthAt48k + (int) (P.release * kReferenceRate * 1.6)));
        Shape shape(k, rate); double m0 = 0, m1 = 0, m2 = 1;
        const int refresh = rate.count(16);
        const bool stereo = out.right != nullptr, shaped = !rate.isReference();
        const double wide = std::max(1.0, rate.scale());       // corners are rounded over the same time at any rate
        double env = 0, de = 1, g = 0, a1 = 0, a2 = 0, a3 = 0, x1 = 0, x2 = 0, x3 = 0, x4 = 0, y1 = 0, y2 = 0, y3 = 0, y4 = 0, pit = 1;
        float *L = out.left + e.start, *R = stereo ? out.right + e.start : nullptr;
        for (int i = 0; i < N; i++) {
            if (i % refresh == 0) {
                const double fe = (i < fa ? i / fa : fdlibm::exp(-(i - fa) * fd)) * (1 - P.sweepHold) + P.sweepHold * std::min(1.0, i / fa);
                const double fc = clampTo(base * fdlibm::pow(2, fenv * fe), 40, 19000);
                double kk = k;
                if (rate.isReference()) g = fdlibm::tan(kPi * fc / SR); else shape.at(fc, g, kk, m0, m1, m2);
                a1 = 1 / (1 + g * (g + kk)); a2 = g * a1; a3 = g * a2;
                const double tt = i / SR;
                pit = vib != 0 ? 1 + vib * .0006 * std::min(1.0, tt / .5) * fdlibm::sin(kTau * 5.3 * tt + lfo0) : 1;
                for (size_t q = 0; q < os.size(); q++) if (os[q].wobble != 0) os[q].w = .5 + os[q].wobble * .42 * fdlibm::sin(kTau * .7 * tt + lfo0 + (double) q);
            }
            double l = 0, r = 0;
            for (auto& o : os) {
                const double d = o.d * pit;
                const double c = d * wide;
                double p = o.p + d, s;
                if (p >= 1) p -= 1;
                o.p = p;
                if (o.wave == Wave::saw) s = p + p - 1 - corner(p, c);
                else if (o.wave == Wave::pulse) { double p2 = p + 1 - o.w; if (p2 >= 1) p2 -= 1; s = (p + p - 1 - corner(p, c)) - (p2 + p2 - 1 - corner(p2, c)); }
                else if (o.wave == Wave::triangle) s = 1 - 4 * std::abs(p - .5);
                else s = fdlibm::sin(kTau * p);
                l += s * o.l; r += s * o.r;
            }
            if (nz != 0) { const double v = hiss.next() * .5 * nz; l += v; r += v; }
            // two filters in a row
            const auto filter = [&](double in, double& s1, double& s2, double& s3, double& s4) {
                double v3 = in - s2, v1 = a1 * s1 + a2 * v3; const double v2 = s2 + a2 * s1 + a3 * v3; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
                if (!shaped) { v3 = v2 - s4; v1 = a1 * s3 + a2 * v3; const double y = s4 + a2 * s3 + a3 * v3; s3 = 2 * v1 - s3; s4 = 2 * y - s4; return y; }
                const double between = m0 * in + m1 * v1 + m2 * v2;
                v3 = between - s4; v1 = a1 * s3 + a2 * v3; const double y = s4 + a2 * s3 + a3 * v3; s3 = 2 * v1 - s3; s4 = 2 * y - s4;
                return m0 * between + m1 * v1 + m2 * y;
            };
            if (dr != 0) l = fdlibm::tanh(l * (1 + dr));
            l = filter(l, x1, x2, x3, x4);
            if (stereo) { if (dr != 0) r = fdlibm::tanh(r * (1 + dr)); r = filter(r, y1, y2, y3, y4); }
            if (i < e.length) { if (i < aS) env = i / aS; else { de *= dK; env = S + (1 - S) * de; } } else env *= rK;
            const double q = env * vg;
            L[i] = (float) (L[i] + l * q);
            if (stereo) R[i] = (float) (R[i] + r * q);
        }
    }
private:
    const LayeredSynth P; const Rate rate; const Placement placement;
};

// A burst of noise going round a loop that slowly loses its high tones, like a plucked string.
class PluckedStringGenerator final : public NoteGenerator {
public:
    PluckedStringGenerator(const PluckedString& s, Rate r) : P(s), rate(r) { if (!rate.isReference()) designLoss(); }

    void add(const Canvas& out, const NoteEvent& e, Random& random) override {
        const double SR = rate.perSecond, f = noteFrequency(e.pitch), damp = P.damping;
        const int release = (int) (P.release * SR * 3), N = std::min(out.length - e.start, e.length + release);
        if (N <= 0) return;
        const int two = P.doubled ? 2 : 1;
        for (int c = 0; c < two; c++) {
            const double pitch = f * fdlibm::pow(2, (c ? P.second : 0) / 1200);
            int loop; double left;                                         // whole samples in the loop, and the part of a sample left over
            if (rate.isReference()) {
                const double D = SR / pitch; const int M = (int) std::floor(D - .5 - damp * .5);
                left = D - M - damp * .5; loop = M + (int) std::floor(left); left -= std::floor(left);
                if (loop < 4 || loop > 4000) return;
            } else {
                // the same time round the loop as at 48,000, less the delay of the loss weights below
                const double D = (kReferenceRate / pitch + damp * .5) * rate.scale() - (double) (loss.size() - 1);
                loop = (int) std::floor(D - .5); left = D - loop;
                if (loop < 4) return;
            }
            const double ap = (1 - left) / (1 + left);
            ring.resize((size_t) loop); burst.resize((size_t) loop);
            const double br = clampTo(P.pick * (.55 + .6 * e.strength), .05, 1);
            Noise noise(random, rate);
            if (rate.isReference()) { double lp = 0; for (int i = 0; i < loop; i++) { lp += br * (noise.next() - lp); burst[(size_t) i] = (float) lp; } }
            else {
                Smoother soften; soften.set(br, rate);
                for (int i = 0; i < 64; i++) noise.next();      // let the noise's own limit settle
                for (int i = 0; i < loop; i++) burst[(size_t) i] = (float) soften.next(noise.next());
                const double D = kReferenceRate / pitch; const int M = (int) std::floor(D - .5 - damp * .5); noise.keepInStep(M + (int) std::floor(D - M - damp * .5));
            }
            const int pp = std::max(1, (int) roundHalfUp(loop * P.position));
            double mx = 0;
            for (int i = 0; i < loop; i++) { ring[(size_t) i] = (float) (burst[(size_t) i] - burst[(size_t) ((i + loop - pp) % loop)] * .9); mx = std::max(mx, (double) std::abs(ring[(size_t) i])); }
            for (int i = 0; i < loop; i++) ring[(size_t) i] = (float) (ring[(size_t) i] / (mx != 0 ? mx : 1));
            const double rho = fdlibm::pow(10, -3 / (f * P.ring * fdlibm::pow(2, (55 - e.pitch) / 24)));
            const double pan = two > 1 ? (c ? .75 : .25) : .5, gl = std::sqrt(1 - pan) * 1.414, gr = std::sqrt(pan) * 1.414, vg = fdlibm::pow(e.strength, 1.1), rk = fdlibm::exp(-1 / (P.release * SR));
            const double fadeIn = .02 / rate.scale();
            int ix = 0;
            double z = 0, apx = 0, apy = 0, env = 1, on = 0;
            float *L = out.left + e.start, *R = out.right ? out.right + e.start : nullptr;
            const size_t half = loss.size() ? loss.size() - 1 : 0;
            std::vector<double> past(half * 2 + 1, 0.0);
            for (int i = 0; i < N; i++) {
                const double y = ring[(size_t) ix];
                double w;
                if (rate.isReference()) { w = (y * (1 - damp) + z * damp) * rho; z = y; }
                else {
                    for (size_t k = past.size() - 1; k > 0; k--) past[k] = past[k - 1];
                    past[0] = y; w = past[half] * loss[0];
                    for (size_t k = 1; k <= half; k++) w += loss[k] * (past[half - k] + past[half + k]);
                    w *= rho;
                }
                const double o = ap * w + apx - ap * apy; apx = w; apy = o;
                ring[(size_t) ix] = (float) o; if (++ix >= loop) ix = 0;
                if (i > e.length) env *= rk;
                if (on < 1) on += fadeIn;
                const double s = y * env * on * vg;
                L[i] = (float) (L[i] + s * gl);
                if (R) R[i] = (float) (R[i] + s * gr);
            }
        }
    }
private:
    // At 48,000 each trip round the loop averages neighbouring samples, which dulls the string a little.
    // At other rates that would dull it by a different amount, so find weights with the same effect on every tone.
    void designLoss() {
        const int half = (int) std::ceil(2 * rate.scale()) + 1, points = 400;
        const double d = P.damping;
        const auto wanted = [&](double hz) { const double c = fdlibm::cos(kTau * std::min(hz, kReferenceRate / 2) / kReferenceRate); return std::sqrt(1 - 2 * d * (1 - d) * (1 - c)); };
        // least squares for the weights, with the lowest tones mattering most and the very lowest kept exact
        std::vector<std::vector<double>> A((size_t) half, std::vector<double>((size_t) half + 1, 0.0));
        for (int q = 0; q < points; q++) {
            const double x = (q + .5) / points, hz = x * x * rate.perSecond / 2, w = kTau * hz / rate.perSecond, importance = x / (1e-5 + (1 - wanted(hz)) * (1 - wanted(hz)));
            std::vector<double> row((size_t) half);
            for (int k = 1; k <= half; k++) row[(size_t) k - 1] = 2 * (1 - fdlibm::cos(k * w));       // sums to one at the lowest tone by design
            for (int a = 0; a < half; a++) { for (int b = 0; b < half; b++) A[(size_t) a][(size_t) b] += importance * row[(size_t) a] * row[(size_t) b]; A[(size_t) a][(size_t) half] += importance * row[(size_t) a] * (1 - wanted(hz)); }
        }
        for (int a = 0; a < half; a++) A[(size_t) a][(size_t) a] += 1e-9 * A[(size_t) a][(size_t) a];
        for (int a = 0; a < half; a++) {
            int best = a; for (int b = a + 1; b < half; b++) if (std::abs(A[(size_t) b][(size_t) a]) > std::abs(A[(size_t) best][(size_t) a])) best = b;
            std::swap(A[(size_t) a], A[(size_t) best]);
            for (int b = 0; b < half; b++) if (b != a) { const double m = A[(size_t) b][(size_t) a] / A[(size_t) a][(size_t) a]; for (int c = a; c <= half; c++) A[(size_t) b][(size_t) c] -= m * A[(size_t) a][(size_t) c]; }
        }
        loss.assign((size_t) half + 1, 0.0);
        double sum = 0;
        for (int k = 1; k <= half; k++) { loss[(size_t) k] = A[(size_t) k - 1][(size_t) half] / A[(size_t) k - 1][(size_t) k - 1]; sum += 2 * loss[(size_t) k]; }
        loss[0] = 1 - sum;
        // the loop must never grow: if any tone would, ease the weights towards doing nothing
        double top = 0; for (int q = 0; q <= 4000; q++) { double a = loss[0]; for (int k = 1; k <= half; k++) a += 2 * loss[(size_t) k] * fdlibm::cos(k * kPi * q / 4000); top = std::max(top, std::abs(a)); }
        if (top > 1) for (auto& v : loss) v /= top;
    }

    const PluckedString P; const Rate rate;
    Samples ring, burst;
    std::vector<double> loss;       // middle weight, then the weights either side
};

// One tone bending another very quickly: electric piano and bells.
class BellToneGenerator final : public NoteGenerator {
public:
    BellToneGenerator(const BellTone& s, Rate r) : P(s), rate(r) {}
    void add(const Canvas& out, const NoteEvent& e, Random&) override {
        const double SR = rate.perSecond, f = noteFrequency(e.pitch), rise = rate.isReference() ? 60 : 60 * rate.scale();
        const int release = (int) (P.release * SR * 2), N = std::min(out.length - e.start, e.length + release);
        // at 48,000 a very high bending tone folds back down into hearing range, and is heard there. Keep it there.
        double bend = f * P.ratio, flip = 1;
        if (!rate.isReference()) { bend = std::fmod(bend, kReferenceRate); if (bend > kReferenceRate / 2) { bend = kReferenceRate - bend; flip = -1; } }
        const double I = P.depth * fdlibm::pow(e.strength, 1.5), r2 = P.ratio, w = kTau * f / SR, wb = kTau * bend / SR, rk = fdlibm::exp(-1 / (P.release * SR * .5)), T = P.ring * fdlibm::pow(2, (60 - e.pitch) / 30);
        double env = 1;
        float *L = out.left + e.start, *R = out.right ? out.right + e.start : nullptr;
        for (int i = 0; i < N; i++) {
            const double t = i / SR;
            if (i > e.length) env *= rk;
            const double a = std::min(1.0, i / rise) * fdlibm::exp(-t / T) * env * e.strength;
            const double body = fdlibm::sin(w * i + I * .8 * fdlibm::exp(-t / (T * .5)) * fdlibm::sin(w * i));
            const double tine = fdlibm::sin(w * i * 1.0009 + I * fdlibm::exp(-t / .12) * .5 * (rate.isReference() ? fdlibm::sin(w * r2 * i) : flip * fdlibm::sin(wb * i))) * .5;
            const double s = (body + tine) * a, tr = P.tremolo ? .22 * fdlibm::sin(kTau * 4.6 * (e.start + i) / SR) : 0;
            L[i] = (float) (L[i] + s * (1 - tr));
            if (R) R[i] = (float) (R[i] + s * (1 + tr));
        }
    }
private:
    const BellTone P; const Rate rate;
};

class OrganGenerator final : public NoteGenerator {
public:
    OrganGenerator(const Organ& s, Rate r) : P(s), rate(r) {}
    void add(const Canvas& out, const NoteEvent& e, Random& random) override {
        const double SR = rate.perSecond, f = noteFrequency(e.pitch), k = rate.isReference() ? 1 : rate.scale(), rise = 240 * k, fall = 700 * k;
        const int N = std::min(out.length - e.start, e.length + rate.count(2400));
        random.next();      // not used, but the original draws it, and every later note depends on that
        float *L = out.left + e.start, *R = out.right ? out.right + e.start : nullptr;
        for (auto& [h, g] : P.bars) {
            if (f * h > 16000) continue;
            const double w = kTau * f * h / SR, p = random.next() * kTau;
            for (int i = 0; i < N; i++) {
                const double env = std::min(1.0, i / rise) * (i > e.length ? fdlibm::exp(-(i - e.length) / fall) : 1), v = .0008 * fdlibm::sin(kTau * 6.1 * (e.start + i) / SR);
                const double s = fdlibm::sin(w * i + p + v * 9) * g * env * e.strength;
                L[i] = (float) (L[i] + s);
                if (R) R[i] = (float) (R[i] + s);
            }
        }
    }
private:
    const Organ P; const Rate rate;
};

} // namespace

std::unique_ptr<NoteGenerator> makeGenerator(const Recipe& r, Rate rate, Placement placement) {
    switch (r.generator) {
        case Generator::layeredSynth:  return std::make_unique<LayeredSynthGenerator>(r.synth, rate, placement);
        case Generator::pluckedString: return std::make_unique<PluckedStringGenerator>(r.string, rate);
        case Generator::bellTone:      return std::make_unique<BellToneGenerator>(r.bell, rate);
        case Generator::organ:         return std::make_unique<OrganGenerator>(r.organ, rate);
        case Generator::drumKit:       break;       // drums place whole hits instead: see Drums.h
    }
    return nullptr;
}

} // namespace wb
