#include "Drums.h"

#include <map>

namespace wb {

Drum drumFor(double number) {
    switch ((int) number) {
        case 35: case 36: return Drum::kick;
        case 38: case 40: return Drum::snare;
        case 39: return Drum::clap;
        case 37: return Drum::rim;
        case 42: case 44: return Drum::hat;
        case 46: return Drum::openHat;
        case 49: case 52: case 55: case 57: return Drum::crash;
        case 51: case 53: case 59: return Drum::ride;
        case 54: case 69: case 70: case 82: return Drum::shaker;
        default: return Drum::tom;
    }
}

namespace {

// The metal of a cymbal: six square waves. At 48,000 their upper overtones fold back down into hearing range, and
// that clash is part of the sound. At other rates the folding would differ, so the same tones are added up directly.
class Metal {
public:
    Metal(const double (&f)[6], const double (&start)[6], Rate rate) : reference(rate.isReference()) {
        for (int k = 0; k < 6; k++) { place[k] = start[k]; step[k] = f[k] * 4.1 / rate.perSecond; }
        if (reference) return;
        for (int k = 0; k < 6; k++) for (int h = 1; h < 260; h += 2) {
            double hz = std::fmod(h * f[k] * 4.1, kReferenceRate), sign = 1;
            if (hz > kReferenceRate / 2) { hz = kReferenceRate - hz; sign = -1; }
            if (hz > rate.perSecond * .495 || hz > 23900) continue;
            // the original steps on before its first reading, hence the one-step head start
            const double a = kTau * std::fmod(h * (start[k] + f[k] * 4.1 / kReferenceRate), 1.0), w = kTau * hz / rate.perSecond;
            tones.push_back({ 4 / (kPi * h) * fdlibm::sin(a), 4 / (kPi * h) * fdlibm::cos(a) * sign, fdlibm::cos(w), fdlibm::sin(w) });
        }
    }
    double next() {
        double m = 0;
        if (reference) { for (int k = 0; k < 6; k++) { place[k] += step[k]; place[k] -= (int) place[k]; m += place[k] < .5 ? 1 : -1; } return m; }
        for (auto& t : tones) { m += t.s; const double s = t.s * t.cw + t.c * t.sw; t.c = t.c * t.cw - t.s * t.sw; t.s = s; }
        return m;
    }
private:
    struct Tone { double s, c, cw, sw; };
    bool reference;
    double place[6], step[6];
    std::vector<Tone> tones;
};

} // namespace

Hit makeHit(Drum kind, const DrumKit& K, int seed, Rate rate, double noteNumber) {
    const double SR = rate.perSecond;
    Random r(seed + 7);
    // A tom's note number sets its pitch. The original played one tom faster or slower, so higher toms were also
    // shorter. Here each is calculated at its own pitch, with its times shortened to match.
    const double faster = kind == Drum::tom ? fdlibm::pow(2, (noteNumber - 45) / 12) : 1;
    const double seconds = [&] { switch (kind) {
        case Drum::kick: case Drum::snare: return .55; case Drum::clap: return .4; case Drum::hat: return .14; case Drum::openHat: return .5;
        case Drum::crash: return 2.4; case Drum::ride: return 1.3; case Drum::tom: return .6; default: return .12; } }();
    const int n = kind == Drum::tom ? (int) ((int) (seconds * SR) / faster) : (int) (seconds * SR);
    Hit hit { Samples((size_t) n), Samples((size_t) n) };
    float *L = hit.left.data(), *R = hit.right.data();
    Noise w(r, rate), w2(r, rate, 1);                          // separate streams for left and right
    const auto both = [&](std::initializer_list<ToneFilter> list) { for (float* x : { L, R }) for (auto& t : list) filterWhole(x, n, t, rate); };

    if (kind == Drum::kick) {
        const auto& k = K.kick; double p = 0;
        for (int i = 0; i < n; i++) {
            const double t = i / SR, f = k.low + (k.top - k.low) * fdlibm::exp(-t / k.bend) + 900 * fdlibm::exp(-t / .0016);
            p += kTau * f / SR;
            L[i] = (float) (fdlibm::tanh((fdlibm::sin(p) * fdlibm::exp(-std::max(0.0, t - k.hold) / k.decay)) * (1 + k.drive)) / (1 + k.drive * .35) * (t < .0008 ? t / .0008 : 1));
        }
        Samples c((size_t) n);
        const int click = std::min(n, rate.count(1400));
        for (int i = 0; i < click; i++) c[(size_t) i] = (float) (w.next() * fdlibm::exp(-i / SR / .0035));
        filterWhole(c.data(), n, { FilterType::bandPass, k.clickTone, .8 }, rate);
        for (int i = 0; i < click; i++) L[i] = (float) (L[i] + c[(size_t) i] * k.click);
        hit.right = hit.left; R = hit.right.data();
        both({ { FilterType::highPass, 32, .7 } });
    } else if (kind == Drum::snare) {
        const auto& s = K.snare; double p = 0, q = 0;
        Samples a((size_t) n), b((size_t) n);
        for (int i = 0; i < n; i++) {
            const double t = i / SR;
            p += kTau * s.pitch * (1 + .7 * fdlibm::exp(-t / .009)) / SR; q += kTau * s.pitch * 1.78 * (1 + .4 * fdlibm::exp(-t / .006)) / SR;
            const double body = (fdlibm::sin(p) + .45 * fdlibm::sin(q)) * fdlibm::exp(-t / s.body);
            const double e = (s.gate != 0 && t > s.gate ? fdlibm::exp(-(t - s.gate) / .018) : 1) * (.75 * fdlibm::exp(-t / s.decay) + .25 * fdlibm::exp(-t / (s.decay * 2.4)));
            a[(size_t) i] = (float) (w.next() * e); b[(size_t) i] = (float) (w2.next() * e * .55 + a[(size_t) i] * .65);
            L[i] = R[i] = (float) (body * s.bodyLevel);
        }
        for (auto* x : { &a, &b }) for (const ToneFilter& t : { ToneFilter { FilterType::highPass, s.low, .7 }, ToneFilter { FilterType::bell, 2100, .8, 4 }, ToneFilter { FilterType::bell, 5200, .8, 5 }, ToneFilter { FilterType::lowPass, s.high, .7 } }) filterWhole(x->data(), n, t, rate);
        for (int i = 0; i < n; i++) { L[i] = (float) (fdlibm::tanh((L[i] + a[(size_t) i] * s.noiseLevel) * 1.7) * .7); R[i] = (float) (fdlibm::tanh((R[i] + b[(size_t) i] * s.noiseLevel) * 1.7) * .7); }
        if (s.clap != 0) { const Hit c = makeHit(Drum::clap, K, seed + 3, rate); for (size_t i = 0; i < c.left.size(); i++) { L[i] = (float) (L[i] + c.left[i] * s.clap); R[i] = (float) (R[i] + c.right[i] * s.clap); } }
    } else if (kind == Drum::clap) {
        for (int i = 0; i < n; i++) {
            const double t = i / SR; double e = 0;
            for (double o : { 0.0, .011, .021 }) if (t >= o) e = std::max(e, fdlibm::exp(-(t - o) / .006));
            if (t > .029) e = std::max(e, .8 * fdlibm::exp(-(t - .029) / .085));
            L[i] = (float) (w.next() * e); R[i] = (float) (w2.next() * e * .5 + L[i] * .6);
        }
        both({ { FilterType::highPass, 700, .7 }, { FilterType::bell, 1350, 1, 9 }, { FilterType::lowPass, 11000, .7 } });
    } else if (kind == Drum::hat || kind == Drum::openHat || kind == Drum::crash || kind == Drum::ride) {
        const auto& h = K.hat; const bool crash = kind == Drum::crash;
        const double dec = kind == Drum::hat ? h.decay : kind == Drum::openHat ? h.open : crash ? .62 : .42;
        double fs[6] = { 205.3, 304.4, 369.6, 522.7, 540, 800 }, ph[6];
        for (auto& f : fs) f = f * h.tune * (crash ? 1.13 : 1);
        for (auto& p : ph) p = r.next();
        Metal metal(fs, ph, rate);
        for (int i = 0; i < n; i++) {
            const double t = i / SR, m = metal.next(), e = fdlibm::exp(-t / dec) * (crash ? .75 + .5 * fdlibm::exp(-t / .03) : 1) * std::min(1.0, t / .0004), z = m / 6 * h.metal;
            L[i] = (float) ((z + w.next() * h.noise) * e); R[i] = (float) ((z + w2.next() * h.noise) * e);
        }
        both({ { FilterType::highPass, crash ? 3200 : h.low, .8 }, { FilterType::highPass, crash ? 2400 : h.low * .8, .7 }, { FilterType::bell, 9500, .7, 3 } });
    } else if (kind == Drum::tom) {
        double p = 0;
        for (int i = 0; i < n; i++) {
            const double t = i / SR * faster; p += kTau * (98 * faster) * (1 + .9 * fdlibm::exp(-t / .035)) / SR;
            L[i] = R[i] = (float) (fdlibm::tanh(fdlibm::sin(p) * 1.6 * fdlibm::exp(-t / .16)) + w.next() * .12 * fdlibm::exp(-t / .02));
        }
    } else {
        for (int i = 0; i < n; i++) {
            const double t = i / SR;
            L[i] = R[i] = (float) (kind == Drum::rim ? (fdlibm::sin(kTau * 1720 * t) + .6 * fdlibm::sin(kTau * 480 * t)) * fdlibm::exp(-t / .009) : w.next() * std::min(1.0, t / .012) * fdlibm::exp(-t / .028));
        }
        if (kind == Drum::shaker) both({ { FilterType::highPass, 5500, .7 } });
    }
    double m = 0;
    // the loudest moment, looked for equally often at every rate: looking more often would find more of them
    if (rate.isReference()) for (int i = 0; i < n; i++) m = std::max({ m, (double) std::abs(L[i]), (double) std::abs(R[i]) });
    else for (double at = 0; at < n; at += rate.scale()) m = std::max({ m, (double) std::abs(L[(size_t) at]), (double) std::abs(R[(size_t) at]) });
    const double g = 1 / (m != 0 ? m : 1), fade = kind == Drum::tom ? 300 * rate.scale() / faster : rate.count(300);
    for (int i = 0; i < n; i++) { const double f = g * (i > n - fade ? (n - i) / fade : 1); L[i] = (float) (L[i] * f); R[i] = (float) (R[i] * f); }
    return hit;
}

void placeDrums(const Canvas& out, const std::vector<Note>& notes, double step, const DrumKit& K, Rate rate, BuildControl* control) {
    struct Type { double level; char letter; };
    const auto type = [&](Drum d) -> Type { switch (d) {
        case Drum::kick: return { .95, 'k' }; case Drum::snare: return { K.snareLevel, 's' }; case Drum::clap: return { .6, 'c' }; case Drum::hat: return { K.hatLevel, 'h' };
        case Drum::openHat: return { .28, 'o' }; case Drum::crash: return { .34, 'c' }; case Drum::ride: return { .25, 'r' }; case Drum::tom: return { .7, 't' };
        case Drum::rim: return { .4, 'r' }; default: return { .2, 's' }; } };
    std::map<int, Hit> bank;
    struct { bool on = false; int at = 0, length = 0; const Hit* hit = nullptr; double gl = 0, gr = 0; } last;
    float *L = out.left, *R = out.right;
    int c = 0, tomSeed = -1;
    for (auto& note : notes) {
        if (control && control->cancelled) throw BuildCancelled();
        const Drum k = drumFor(note.pitch);
        const auto [level, letter] = type(k);
        const int a = (int) roundHalfUp(note.start * step), variation = k == Drum::hat || k == Drum::snare ? c % 3 : 0;
        // the original made one tom, on the first tom note, and used it for all of them
        if (k == Drum::tom && tomSeed < 0) tomSeed = letter * 31 + (c % 3) * 5;
        const int key = (int) k * 1000 + (k == Drum::tom ? 500 + (int) note.pitch : variation);
        auto found = bank.find(key);
        if (found == bank.end()) found = bank.emplace(key, makeHit(k, K, k == Drum::tom ? tomSeed : letter * 31 + (c % 3) * 5, rate, note.pitch)).first;
        const Hit& hit = found->second;
        const double g = fdlibm::pow(note.strength / 110, 1.5) * level, pan = k == Drum::hat || k == Drum::openHat ? .12 : k == Drum::crash ? -.2 : 0;
        const int N = std::min((int) hit.left.size(), out.length - a);
        // a closed hat cuts an open one short, like a real hi-hat
        if ((k == Drum::hat || k == Drum::openHat) && last.on) {
            const int f = rate.count(480), end = last.at + last.length;
            for (int i = a; i < end && i < out.length; i++) { const double q = std::max(0.0, 1 - (double) (i - a) / f); const size_t t = (size_t) (i - last.at); L[i] = (float) (L[i] - last.hit->left[t] * last.gl * (1 - q)); R[i] = (float) (R[i] - last.hit->right[t] * last.gr * (1 - q)); }
            last.on = false;
        }
        const double gl = g * (1 - pan), gr = g * (1 + pan);
        for (int i = std::max(0, -a); i < N; i++) { L[a + i] = (float) (L[a + i] + hit.left[(size_t) i] * gl); R[a + i] = (float) (R[a + i] + hit.right[(size_t) i] * gr); }
        if (k == Drum::openHat) last = { true, a, N, &hit, gl, gr };
        c++;
    }
}

} // namespace wb
