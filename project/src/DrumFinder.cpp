#include "DrumFinder.h"
#include "Attack.h"
#include "Fourier.h"
#include "NoteModel.h"
#include "SmallNet.h"
#include "Taught.h"

#include <algorithm>
#include <cmath>

namespace wb {

// Two looks at every hundredth of a second: a longer one that tells low tones apart, and a short one that is exact in time.
DrumPicture drawDrums(const PartAudio& a, int64_t shift, double seconds, BuildControl* control) {
    const double rate = a.rate; DrumPicture out; out.count = std::max(1, (int) std::ceil(seconds * kDrumPicturesPerSecond)); out.level.assign((size_t) out.count * kDrumBands * 2, 0.f); const int64_t whole = a.length();
    struct Look { int size, span; Fourier<float> f; std::vector<float> window; std::vector<std::vector<std::pair<int, float>>> bands; };
    const auto look = [&](double lasts) {
        const int span = (int) std::lround(lasts * rate); int size = 1; while (size < span) size *= 2; Look l { size, span, Fourier<float>(size), {}, {} }; double sum = 0; for (int i = 0; i < span; i++) { l.window.push_back((float) (.5 - .5 * std::cos(kTau * (i + .5) / span))); sum += l.window.back(); }
        const auto edge = [](int k) { return 35 * std::pow(16000 / 35., k / (double) (kDrumBands + 1)); }; const double scale = rate / size * lasts / (sum * sum);        // the same at every rate
        for (int b = 0; b < kDrumBands; b++) { std::vector<std::pair<int, float>> v; const double lo = edge(b), mid = edge(b + 1), hi = std::max(edge(b + 2), mid + 1 / lasts), low = std::min(lo, mid - 1 / lasts); for (int i = 1; i < size / 2; i++) { const double f = i * rate / size, w = f < mid ? (f - low) / (mid - low) : (hi - f) / (hi - mid); if (w > 0) v.push_back({ i, (float) (w * scale) }); } l.bands.push_back(std::move(v)); }
        return l;
    };
    const Look looks[2] { look(.046), look(.012) }; const int piece = 500;
    inPieces((size_t) ((out.count + piece - 1) / piece), [&](size_t p) {
        if (control && control->cancelled) throw BuildCancelled {}; std::vector<float> re, im, room;
        for (int t = (int) p * piece; t < std::min(out.count, (int) (p + 1) * piece); t++) for (int k = 0; k < 2; k++) {
            const auto& l = looks[k]; const int64_t from = (int64_t) std::llround(t / kDrumPicturesPerSecond * rate) - l.span / 2 - shift, a0 = std::max<int64_t>(0, from), a1 = std::min(whole, from + l.span); if (a1 - a0 < 2) continue;
            re.assign((size_t) l.size, 0.f); im.assign((size_t) l.size, 0.f); room.resize((size_t) l.span); const int n = (int) (a1 - a0), off = (int) (a0 - from);
            { const float* x = a.read(0, a0, n, room.data()); for (int i = 0; i < n; i++) re[(size_t) (off + i)] = x[i] * l.window[(size_t) (off + i)]; } { const float* x = a.read(a.oneChannel() ? 0 : 1, a0, n, room.data()); for (int i = 0; i < n; i++) im[(size_t) (off + i)] = x[i] * l.window[(size_t) (off + i)]; }
            l.f.forward(re.data(), im.data()); float* o = out.level.data() + (size_t) t * kDrumBands * 2 + (size_t) k * kDrumBands;     // both channels at once: what the two halves hold together is the power of both
            for (int b = 0; b < kDrumBands; b++) { float s = 0; for (auto& [i, w] : l.bands[(size_t) b]) { const auto u = (size_t) i, v = (size_t) (l.size - i); s += (re[u] * re[u] + im[u] * im[u] + re[v] * re[v] + im[v] * im[v]) * w; } o[b] = s; }
        }
    });
    // in dB below the loudest moments, 80 dB from bottom to top
    std::vector<float> sums; for (int t = 0; t < out.count; t++) { float s = 0; for (int b = 0; b < kDrumBands; b++) s = std::max(s, out.at(t)[b]); if (s > 1e-9f) sums.push_back(s); } if (sums.empty()) return out;
    const size_t q = sums.size() * 97 / 100; std::nth_element(sums.begin(), sums.begin() + (std::ptrdiff_t) q, sums.end()); const float top = 10 * std::log10(sums[q]); for (auto& x : out.level) x = std::clamp((10 * std::log10(x + 1e-12f) - top) / 80 + 1, 0.f, 1.3f);
    return out;
}

// Rows run along time here, one for every band. After two rounds of joining bands in pairs, what is left of them is taken together.
HeardDrums hearDrums(const DrumPicture& p, BuildControl* control) {
    using namespace taught; constexpr int piece = 1000, edge = 16; HeardDrums h; h.count = p.count; h.sure.assign((size_t) p.count * kDrumKinds, 0.f);
    const auto halve = [](Sheet& s) { Sheet o(s.layers, s.rows / 2, s.length); for (int l = 0; l < s.layers; l++) for (int r = 0; r < o.rows; r++) { const float *a = s.row(l, r * 2), *b = s.row(l, r * 2 + 1); float* q = o.row(l, r); for (int i = 0; i < s.length; i++) q[i] = std::max(a[i], b[i]); } return o; };
    inPieces((size_t) ((p.count + piece - 1) / piece), [&](size_t k) {
        if (control && control->cancelled) throw BuildCancelled {}; const int from = (int) k * piece - edge, n = piece + 2 * edge;
        Sheet in(2, kDrumBands, n); for (int t = std::max(0, -from); t < n && from + t < p.count; t++) for (int l = 0; l < 2; l++) for (int b = 0; b < kDrumBands; b++) in.row(l, b)[t] = p.at(from + t)[l * kDrumBands + b];
        Sheet a(12, 40, n); layer(in, a, drumA, drumAAdd, 5, 3); onlyAboveZero(a); a = halve(a); Sheet b(20, 20, n); layer(a, b, drumB, drumBAdd, 5, 3); onlyAboveZero(b); b = halve(b); Sheet c(24, 10, n); layer(b, c, drumC, drumCAdd, 3, 3); onlyAboveZero(c);
        Sheet all(240, 1, n); for (int l = 0; l < 24; l++) for (int r = 0; r < 10; r++) std::copy_n(c.row(l, r), n, all.row(l * 10 + r, 0));
        Sheet d(40, 1, n), e(40, 1, n), f(40, 1, n), o(kDrumKinds, 1, n); layer(all, d, drumD, drumDAdd, 1, 1); onlyAboveZero(d); layer(d, e, drumE, drumEAdd, 1, 7); onlyAboveZero(e); layer(e, f, drumF, drumFAdd, 1, 7); onlyAboveZero(f); layer(f, o, drumG, drumGAdd, 1, 1); zeroToOne(o);
        for (int t = edge; t < n - edge && from + t < p.count; t++) for (int q = 0; q < kDrumKinds; q++) h.sure[(size_t) (from + t) * kDrumKinds + (size_t) q] = o.row(q, 0)[t];
    });
    return h;
}

std::vector<DrumHit> findDrums(const PartAudio& a, int64_t shift, double seconds, BuildControl* control) {
    const auto p = drawDrums(a, shift, seconds, control); const auto h = hearDrums(p, control); std::vector<DrumHit> out; if (h.count < 3) return out; const Attacks attacks(a, shift, seconds, control);
    // where each kind of drum is loudest, as a stretch of bands
    constexpr int low[kDrumKinds] { 0, 8, 17, 28, 28, 24, 26, 4 }, high[kDrumKinds] { 9, 28, 33, 40, 40, 40, 40, 16 };
    for (int k = 0; k < kDrumKinds; k++) {
        std::vector<DrumHit> found; int last = -100;
        for (int t = 1; t + 1 < h.count; t++) {
            const float v = h.at(t)[k]; if (v < taught::drumSure[k] || v < h.at(t - 1)[k] || v <= h.at(t + 1)[k]) continue;
            float level = 0; for (int q = t; q <= std::min(p.count - 1, t + 3); q++) { float s = 0; for (int b = low[k]; b < high[k]; b++) s += std::pow(10.f, (p.at(q)[kDrumBands + b] - 1) * 8); level = std::max(level, s); }
            DrumHit hit { t / kDrumPicturesPerSecond, k, 10 * std::log10(level + 1e-9), v }; if (t - last < 4 && !found.empty()) { if (v > found.back().sure) found.back() = hit; } else found.push_back(hit); last = t;
        }
        if (found.empty()) continue; std::vector<double> l; for (auto& x : found) l.push_back(x.level); const auto q = (std::ptrdiff_t) (l.size() * 8 / 10); std::nth_element(l.begin(), l.begin() + q, l.end()); const double top = l[(size_t) q];
        for (auto& x : found) { x.level = std::clamp(std::pow(10., (x.level - top) / 20), .05, 1.25); x.at = std::max(0., attacks.near(x.at, .02, .02)); out.push_back(x); }
    }
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.at != b.at ? a.at < b.at : a.kind < b.kind; });
    // drums that sound alike are easily taken for each other: of two at the same moment, the surer one was hit. The one heard more often in this song has the better claim
    constexpr int family[kDrumKinds] { 0, 1, 1, 2, 2, 3, 2, 4 }; std::array<double, kDrumKinds> often {}; for (auto& x : out) often[(size_t) x.kind]++; std::vector<bool> gone(out.size(), false); const auto claim = [&](const DrumHit& x) { return x.sure * std::pow(often[(size_t) x.kind], .25); };
    for (size_t i = 0; i < out.size(); i++) for (size_t j = i + 1; j < out.size() && out[j].at - out[i].at < .022; j++) if (!gone[i] && !gone[j] && out[i].kind != out[j].kind && family[out[i].kind] == family[out[j].kind]) gone[claim(out[i]) < claim(out[j]) ? i : j] = true;
    size_t k = 0; for (size_t i = 0; i < out.size(); i++) if (!gone[i]) out[k++] = out[i]; out.resize(k);
    // Hats and rides are heard everywhere, so a hit of another drum is easily taken for one of them too. Hats that sound alone show what they are like:
    // where the highest tones have already gone while a hat would still ring, there was none. Under a snare it cannot be told; there it goes by how it was with the hits around it
    const auto shine = [&](double at) { const float* x = p.at(std::clamp((int) std::lround(at * kDrumPicturesPerSecond), 0, p.count - 1)) + kDrumBands; double s = 0; for (int b = 34; b < kDrumBands; b++) s += std::pow(10., (x[b] - 1) * 8); return 10 * std::log10(s + 1e-9); };
    const auto first = [&](double at) { return std::max({ shine(at), shine(at + .01), shine(at + .02) }); }; const auto thin = [](int kind) { return kind == 3 || kind == 4 || kind == 6; }; const auto lowest = [](std::vector<double> v, double part) { std::sort(v.begin(), v.end()); return v[(size_t) (part * (double) (v.size() - 1))]; };
    std::vector<double> firsts, laters; std::vector<size_t> beside; std::vector<bool> shared(out.size(), false); for (size_t i = 0; i < out.size(); i++) if (thin(out[i].kind)) { bool alone = true; for (size_t j = i; j-- > 0 && out[i].at - out[j].at < .3;) if (!thin(out[j].kind) && (out[i].at - out[j].at < .03 || out[j].kind != 0)) alone = false; for (size_t j = i + 1; j < out.size() && out[j].at - out[i].at < .07; j++) if (out[j].kind != out[i].kind) alone = false; for (size_t j = 0; j < out.size(); j++) if (std::abs(out[j].at - out[i].at) < .025 && !thin(out[j].kind)) shared[i] = true; if (alone) { firsts.push_back(first(out[i].at)); laters.push_back(shine(out[i].at + .05)); } if (shared[i]) beside.push_back(i); }
    if (firsts.size() >= 6 && !beside.empty()) {
        const double now = lowest(firsts, .5), later = lowest(laters, .5), least = lowest(laters, .1); std::vector<std::pair<double, bool>> told; std::vector<size_t> hidden; gone.assign(out.size(), false);
        for (size_t i : beside) { const double f = first(out[i].at), l = shine(out[i].at + .05); if (l > later + 9 || f > now + 9) hidden.push_back(i); else { gone[i] = l < least - 6; told.push_back({ out[i].at, !gone[i] }); } }
        for (size_t i : hidden) { out[i].hidden = true; if (told.size() < 4) continue; auto near = told; std::nth_element(near.begin(), near.begin() + 3, near.end(), [&](auto& x, auto& y) { return std::abs(x.first - out[i].at) < std::abs(y.first - out[i].at); }); int real = 0; for (int n = 0; n < 4; n++) real += near[(size_t) n].second; gone[i] = real < 2; }
        k = 0; for (size_t i = 0; i < out.size(); i++) if (!gone[i]) { shared[k] = shared[i]; out[k++] = out[i]; } out.resize(k);
    }
    // hats that clearly come in two lengths are two drums: the short one is the closed hat, the long one the open hat
    std::vector<std::pair<double, size_t>> falls; std::vector<size_t> drowned; const auto level = [&](double at) { const float* x = p.at(std::clamp((int) std::lround(at * kDrumPicturesPerSecond), 0, p.count - 1)) + kDrumBands; double s = 0; for (int b = 30; b < kDrumBands; b++) s += std::pow(10., (x[b] - 1) * 8); return 10 * std::log10(s + 1e-9); };
    for (size_t i = 0; i < out.size(); i++) if (!out[i].hidden && (out[i].kind == 3 || out[i].kind == 4)) { double next = 1; for (size_t j = i + 1; j < out.size(); j++) if (out[j].at - out[i].at > .03) { next = out[j].at - out[i].at; break; } const double at = out[i].at, over = std::min(.07, next - .03); if (over < .03) continue; const double then = level(at + over); if (then < std::min(level(at - .03), level(at - .04)) + 4) drowned.push_back(i); else falls.push_back({ (std::max({ level(at), level(at + .01), level(at + .02) }) - then) / over * .09, i }); }
    std::sort(falls.begin(), falls.end()); const size_t n = falls.size(), few = std::max<size_t>(4, n / 50); size_t cut = 0; double best = 4.2;
    if (n >= few * 2) {     // the split after which each half is most alike and the halves are furthest apart, with hardly any hats in between
        std::vector<double> sum(n + 1, 0), square(n + 1, 0); for (size_t i = 0; i < n; i++) { const double x = std::min(26., falls[i].first); sum[i + 1] = sum[i] + x; square[i + 1] = square[i] + x * x; } const auto spread = [&](size_t a, size_t b) { const double c = (double) (b - a), m = (sum[b] - sum[a]) / c; return std::pair { m, std::max(.4, (square[b] - square[a]) / c - m * m) }; };
        for (size_t i = few; i + few <= n; i++) { const auto [low, v] = spread(0, i); const auto [fast, w] = spread(i, n); const double apart = (fast - low) / std::sqrt((v + w) / 2); const double x = (falls[i - 1].first + falls[i].first) / 2; const auto at = [&](double y) { return std::lower_bound(falls.begin(), falls.end(), std::pair { y, (size_t) 0 }) - falls.begin(); };
            if (apart > best && (double) (at(x + 1.25) - at(x - 1.25)) < .12 * (double) std::min(i, n - i) && falls[i / 2].first < 15.5 && std::min(26., falls[i + (n - i) / 2].first) > falls[i / 2].first + 8) { best = apart; cut = i; } }
    }
    if (cut) { for (size_t i = 0; i < n; i++) out[falls[i].second].kind = i < cut ? 4 : 3; for (size_t i : drowned) out[i].kind = 3; }
    return out;
}

} // namespace wb
