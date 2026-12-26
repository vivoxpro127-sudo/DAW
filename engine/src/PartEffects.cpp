#include "PartEffects.h"

namespace wb {

void evenOut(float* L, float* R, int n, const EvenOut& s, Rate rate) {
    double e = 0;
    const double a = fdlibm::exp(-1 / (s.attack * rate.perSecond)), r = fdlibm::exp(-1 / (s.release * rate.perSecond));
    const double t = decibels(s.threshold), k = 1 - 1 / s.ratio, m = decibels(s.makeUp);
    for (int i = 0; i < n; i++) {
        const double p = std::max(std::abs((double) L[i]), std::abs((double) R[i]));
        e = p > e ? a * e + (1 - a) * p : r * e + (1 - r) * p;
        const double g = (e > t ? fdlibm::pow(t / e, k) : 1) * m;
        L[i] = (float) (L[i] * g);
        if (R != L) R[i] = (float) (R[i] * g);
    }
}

void drive(float* L, float* R, int n, double amount) {
    const double g = 1 + amount * 6, o = 1 / fdlibm::tanh(g * .5) * .5;
    for (int i = 0; i < n; i++) L[i] = (float) (fdlibm::tanh(L[i] * g) * o);
    if (R != L) for (int i = 0; i < n; i++) R[i] = (float) (fdlibm::tanh(R[i] * g) * o);
}

void chorus(float* L, float* R, int n, ChorusKind kind, Rate rate) {
    // delay times and depth in thousandths of a second, wobbles per second, dry and wet amounts
    struct Setting { int voices; double t[3], d, r, d2, r2, dry, wet; };
    Setting K;
    switch (kind) {
        case ChorusKind::eighties:      K = { 2, { 3.3, 3.3, 0 }, 1.7, .55, 0, 0, .72, .72 }; break;
        case ChorusKind::stringMachine: K = { 3, { 6, 7.3, 8.6 }, 2.1, .62, .32, 5.9, .25, .55 }; break;
        case ChorusKind::pedal:         K = { 2, { 7.5, 9.5, 0 }, 2.3, .8, 0, 0, .8, .62 }; break;
        case ChorusKind::wide:          K = { 2, { 11, 15, 0 }, .8, .23, 0, 0, .9, .3 }; break;
        default: return;
    }
    const double SR = rate.perSecond;
    int m = 4096;
    while (m < 4096 * rate.scale()) m *= 2;
    const int mask = m - 1, refresh = rate.count(16), T = K.voices;
    Samples B1(m), B2(m);
    double dl[3] = {};
    // Reading between two samples softens the highest tones, and that softness is part of the sound. At high rates,
    // read two points as far apart in time as they are at 48,000. A smooth curve finds points between samples.
    const double apart = rate.scale(); const bool spaced = apart > 1.5;
    const auto at = [&](const Samples& b, double q) {
        const int j = (int) q; const double f = q - j; const auto x = [&](int k) { return (double) b[(size_t) ((j + k) & mask)]; };
        if (f == 0) return x(0);
        const double p = x(-1), a = x(0), c = x(1), d = x(2); return a + f * ((c - p) / 2 + f * (p - 2.5 * a + 2 * c - d / 2 + f * ((d - p) / 2 + 1.5 * (a - c))));
    };
    for (int i = 0; i < n; i++) {
        B1[i & mask] = L[i]; B2[i & mask] = R[i];
        if (i % refresh == 0) for (int k = 0; k < T; k++) {
            const double p = (double) k / T * kTau;
            dl[k] = (K.t[k] + K.d * fdlibm::sin(kTau * K.r * i / SR + p) + K.d2 * fdlibm::sin(kTau * K.r2 * i / SR + p * 1.3)) * SR / 1000;
        }
        double l = 0, r = 0;
        for (int k = 0; k < T; k++) {
            double u, v;
            if (spaced) {
                const double steps = std::ceil(dl[k] / apart), f = steps - dl[k] / apart, early = i - steps * apart + m * 16.0, late = early + apart;
                u = at(B1, early) * (1 - f) + at(B1, late) * f; v = at(B2, early) * (1 - f) + at(B2, late) * f;
            } else {
                const double q = i - dl[k] + 65536; const int j = (int) q; const double f = q - j;
                u = B1[(size_t) (j & mask)] * (1 - f) + B1[(size_t) ((j + 1) & mask)] * f; v = B2[(size_t) (j & mask)] * (1 - f) + B2[(size_t) ((j + 1) & mask)] * f;
            }
            const double a = T == 2 ? k : k / 2.0;
            l += u * (1 - a * .85); r += v * (.15 + a * .85);
        }
        L[i] = (float) (L[i] * K.dry + l * K.wet); R[i] = (float) (R[i] * K.dry + r * K.wet);
    }
}

double loudness(const float* L, const float* R, int n, Rate rate, const std::vector<Span>* spans) {
    Samples a, b;
    const auto gather = [&](const float* x, Samples& o) {
        if (!spans) { o.assign(x, x + n); return; }
        size_t total = 0; for (auto& s : *spans) total += (size_t) (s.to - s.from);
        o.reserve(total); for (auto& s : *spans) o.insert(o.end(), x + s.from, x + s.to);
    };
    const auto weigh = [&](Samples& x) {
        filterWhole(x.data(), (int) x.size(), { FilterType::highShelf, 1682, .707, 4 }, rate);
        filterWhole(x.data(), (int) x.size(), { FilterType::highPass, 38, .5 }, rate);
    };
    gather(L, a); weigh(a);
    if (R == L) b = a; else { gather(R, b); weigh(b); }
    const int H = (int) (rate.perSecond * .1), blocks = (int) (a.size() / (size_t) H);
    std::vector<double> p((size_t) blocks), m;
    for (int k = 0; k < blocks; k++) { double s = 0; for (int i = k * H; i < (k + 1) * H; i++) s += (double) a[i] * a[i] + (double) b[i] * b[i]; p[k] = s / H; }
    for (int k = 0; k + 4 <= blocks; k++) m.push_back((p[k] + p[k + 1] + p[k + 2] + p[k + 3]) / 4);
    const auto level = [](double v) { return -.691 + 10 * fdlibm::log10(v + 1e-12); };
    const auto keepAbove = [&](double t) { std::vector<double> g; for (double v : m) if (level(v) > t) g.push_back(v); m.swap(g); };
    const auto average = [&] { double s = 0; for (double v : m) s += v; return s / (double) m.size(); };
    keepAbove(-70);
    if (m.empty()) return -70;
    keepAbove(level(average()) - 10);
    return level(average());
}

} // namespace wb
