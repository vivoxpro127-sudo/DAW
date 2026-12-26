#include "Room.h"

namespace wb {

Hit makeRoom(double sec, int seed, Rate rate) {
    const double SR = rate.perSecond;
    const int n = (int) (sec * 1.6 * SR);
    Random r(seed);
    Hit room { Samples((size_t) n), Samples((size_t) n) };
    for (Samples* side : { &room.left, &room.right }) {
        float* x = side->data();
        Noise noise(r, rate);
        double lp = 0, e = 0; Smoother soften;
        for (int i = 0; i < n; i++) {
            const double t = i / SR, c = .16 + .6 * fdlibm::exp(-t / (sec * .35));
            if (rate.isReference()) lp += c * (noise.next() - lp); else { if (i % 64 == 0) soften.set(c, rate); lp = soften.next(noise.next()); }
            x[i] = (float) (t < .012 ? 0 : lp * fdlibm::pow(10, -3 * t / sec) * std::min(1.0, (t - .012) / .01));
        }
        noise.keepInStep((int) (sec * 1.6 * kReferenceRate));
        filterWhole(x, n, { FilterType::highPass, 260, .7 }, rate);
        for (int i = 0; i < n; i++) e += (double) x[i] * x[i];
        // the same strength for every tone at every rate
        const double g = 1 / std::sqrt(rate.isReference() ? e : e * rate.scale());
        for (int i = 0; i < n; i++) x[i] = (float) (x[i] * g);
    }
    return room;
}

namespace {
double pumpShape(double i, double perSecond, double rise) {
    const double t = i / perSecond;
    return i < 0 ? 1 + i / rise : t < .035 ? 1 : fdlibm::exp(-(t - .035) / .075);
}
bool pumps(const Note& n) { const Drum k = drumFor(n.pitch); return k == Drum::kick || k == Drum::snare; }
}

Samples pumpCurve(const std::vector<Note>& drums, double bpm, double seconds, double rate) {
    const int n = (int) std::ceil(seconds * rate), m = (int) (.34 * rate);
    const double step = 60 / bpm / 4 * rate;
    Samples y((size_t) n);
    for (auto& note : drums) if (pumps(note)) {
        const int a = (int) roundHalfUp(note.start * step);
        for (int i = -8; i < m; i++) { const double v = pumpShape(i, rate, 8); const int j = a + i; if (j >= 0 && j < n && v > y[(size_t) j]) y[(size_t) j] = (float) v; }
    }
    return y;
}

Pump::Pump(const std::vector<Note>& drums, double bpm, Rate rate) {
    const double SR = rate.perSecond, step = 60 / bpm / 4 * SR;
    rise = rate.count(48);                                  // one thousandth of a second, as in the original
    length = (int) (.34 * SR);
    for (int i = -rise; i < length; i++) shape.push_back((float) pumpShape(i, SR, rise));
    for (auto& n : drums) if (pumps(n)) hits.push_back((int64_t) roundHalfUp(n.start * step));
    std::sort(hits.begin(), hits.end());
}

Pump Pump::likeTheBrowser(Samples curve, double perSecond, Rate rate) { Pump p; p.browserCurve = std::move(curve); p.browserStep = perSecond / rate.perSecond; return p; }

void Pump::fill(int64_t from, float* out, int n) const {
    std::fill(out, out + n, 0.f);
    if (!browserCurve.empty()) {
        for (int i = 0; i < n; i++) {
            const double at = (double) (from + i) * browserStep; if (at < 0 || at >= (double) browserCurve.size()) continue;
            const size_t j = (size_t) at, k = std::min(j + 1, browserCurve.size() - 1);
            out[i] = (float) ((1 - (at - (double) j)) * browserCurve[j] + (at - (double) j) * browserCurve[k]);
        }
        return;
    }
    for (auto h = std::lower_bound(hits.begin(), hits.end(), from - length); h != hits.end() && *h - rise < from + n; ++h) {
        const int64_t start = *h - rise, a = std::max(from, start), b = std::min(from + n, *h + length);
        for (int64_t i = a; i < b; i++) out[i - from] = std::max(out[i - from], shape[(size_t) (i - start)]);
    }
}

} // namespace wb
