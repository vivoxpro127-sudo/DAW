#include "NoteFinder.h"
#include "Attack.h"
#include "Taught.h"

#include <algorithm>
#include <cmath>

namespace wb {

namespace {

// How strongly a key's own tone sounds in one picture, in dB.
struct Levels {
    const TonePicture& p; explicit Levels(const TonePicture& picture) : p(picture) {}
    float tone(int t, int bin) const { if (bin < 0 || bin >= kTonesInPicture || t < 0 || t >= p.count) return -100; return 10 * std::log10(p.at(t)[bin] + 1e-10f); }
    float key(int t, int k) const { return std::max({ tone(t, k * 3 - 1), tone(t, k * 3), tone(t, k * 3 + 1) }); }
    float over(int from, int to, int k) const { double s = 0; int n = 0; for (int t = from; t < to; t++) { if (t < 0 || t >= p.count) continue; const float* r = p.at(t); float m = 0; for (int b = std::max(0, k * 3 - 1); b <= std::min(kTonesInPicture - 1, k * 3 + 1); b++) m = std::max(m, r[b]); s += m; n++; } return k * 3 - 1 >= kTonesInPicture || k < 0 || !n ? -100 : (float) (10 * std::log10(s / n + 1e-10)); }
};

} // namespace

std::vector<MaybeNote> maybeNotes(const TonePicture& p, const HeardNotes& h, Hunt hunt) {
    const int T = h.count; std::vector<MaybeNote> out; if (T < 8) return out;
    constexpr int shortest = 5, patience = 11; constexpr float floor = .22f, startFloor = .22f;
    // a sudden rise in how surely a key sounds counts as a start too
    std::vector<float> starts = h.starting; float top = 0, rise = 0; for (float x : starts) top = std::max(top, x);
    std::vector<float> rises(starts.size(), 0.f); for (int t = 2; t < T; t++) for (int k = 0; k < kKeys; k++) { const float now = h.soundingAt(t)[k], r = std::max(0.f, std::min(now - h.soundingAt(t - 1)[k], now - h.soundingAt(t - 2)[k])); rises[(size_t) t * kKeys + (size_t) k] = r; rise = std::max(rise, r); }
    if (rise > 0) for (size_t i = 0; i < starts.size(); i++) starts[i] = std::max(starts[i], rises[i] * top / rise);
    std::vector<float> left = h.sounding; const auto at = [](int t, int k) { return (size_t) t * kKeys + (size_t) k; };
    const auto take = [&](int from, int to, int k) { for (int t = from; t < to; t++) for (int q = std::max(0, k - 1); q <= std::min(kKeys - 1, k + 1); q++) left[at(t, q)] = 0; };
    for (int t = T - 2; t > 0; t--) for (int k = 0; k < kKeys; k++) {
        const float s = starts[at(t, k)]; if (s < startFloor || s <= starts[at(t - 1, k)] || s < starts[at(t + 1, k)]) continue;
        int e = t + 1, quiet = 0; while (e < T - 1 && quiet < patience) { quiet = left[at(e, k)] < floor ? quiet + 1 : 0; e++; } e -= quiet; if (e - t < shortest) continue; take(t, e, k); out.push_back({ t, e, k, {} });
    }
    // what still sounds without a clear start
    std::vector<std::pair<float, int>> rest; for (int t = 0; t < T; t++) for (int k = 0; k < kKeys; k++) if (left[at(t, k)] > .35f) rest.push_back({ left[at(t, k)], t * kKeys + k }); std::sort(rest.begin(), rest.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
    for (auto& [v, i] : rest) {
        const int m = i / kKeys, k = i % kKeys; if (left[at(m, k)] < .35f) continue; int e = m + 1, quiet = 0; while (e < T - 1 && quiet < patience) { quiet = left[at(e, k)] < floor ? quiet + 1 : 0; e++; } e -= quiet;
        int b = m - 1; quiet = 0; while (b > 0 && quiet < patience) { quiet = left[at(b, k)] < floor ? quiet + 1 : 0; b--; } b += quiet + 1; b = std::min(b, m); take(b, std::max(e, m + 1), k); if (e - b >= shortest) out.push_back({ b, e, k, {} });
    }
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.from != b.from ? a.from < b.from : a.key < b.key; });

    // ---- the clues ----
    const Levels level(p); std::vector<float> loudest((size_t) T, -100.f); for (int t = 0; t < T; t++) { float m = 0; const float* r = p.at(t); for (int b = 0; b < kTonesInPicture; b++) m = std::max(m, r[b]); loudest[(size_t) t] = 10 * std::log10(m + 1e-10f); }
    std::vector<float> sorted = loudest; std::nth_element(sorted.begin(), sorted.begin() + T * 95 / 100, sorted.end()); const float loud = sorted[(size_t) (T * 95 / 100)];
    const auto mean = [&](const std::vector<float>& v, int from, int to, int k) { if (k < 0 || k >= kKeys) return 0.f; double s = 0; int n = 0; for (int t = std::max(0, from); t < std::min(T, to); t++) { s += v[at(t, k)]; n++; } return n ? (float) (s / n) : 0.f; };
    const auto most = [&](const std::vector<float>& v, int from, int to, int k) { if (k < 0 || k >= kKeys) return 0.f; float m = 0; for (int t = std::max(0, from); t < std::min(T, to); t++) m = std::max(m, v[at(t, k)]); return m; };
    std::vector<float> sure(out.size()); for (size_t i = 0; i < out.size(); i++) sure[i] = mean(h.sounding, out[i].from, out[i].to, out[i].key);
    int longest = 0; for (auto& n : out) longest = std::max(longest, n.to - n.from);
    for (size_t i = 0; i < out.size(); i++) {
        auto& n = out[i]; const int a = n.from, b = n.to, k = n.key, body = std::min(b, a + 9); auto& c = n.clue; size_t at_ = 0; const auto add = [&](double v) { c[at_++] = (float) v; };
        const float own = level.over(a + 1, body, k); float all = -100; for (int t = a + 1; t < body; t++) all = std::max(all, loudest[(size_t) t]);
        add(std::log2(b - a)); add(sure[i]); add(most(h.sounding, a, b, k)); add(most(h.starting, a - 2, a + 3, k)); add(k);
        add(own - loud); add(own - all); add(all - loud); add(own - level.over(a - 5, a - 1, k));
        double comb = 0; for (int q : { 12, 19, 24, 28 }) comb += level.over(a + 1, body, k + q); add(comb / 4 - own);
        add(own - std::max(level.over(a + 1, body, k - 2), level.over(a + 1, body, k + 2)));
        for (int q : { 12, 19, 24, 28 }) add(mean(h.sounding, a, b, k - q));                     // is it an overtone of a lower note?
        for (int q : { 12, 19, 24, 28 }) add(std::clamp(level.over(a + 1, body, k - q) - own, -60.f, 60.f));
        add(most(h.starting, a - 2, a + 3, k - 12)); add(most(h.starting, a - 2, a + 3, k - 19)); add(most(h.starting, a - 2, a + 3, k - 24));
        add(mean(h.sounding, a, b, k + 12)); add(std::clamp(level.over(a + 1, body, k + 12) - own, -60.f, 60.f)); add(std::max(mean(h.sounding, a, b, k - 1), mean(h.sounding, a, b, k + 1)));
        int together = 0, surer = 0, lower = 0; for (size_t j = i; j-- > 0 && out[j].from > a - longest;) if (out[j].to > a) { together++; surer += sure[j] > sure[i]; lower += out[j].key < k; } for (size_t j = i + 1; j < out.size() && out[j].from < body; j++) { together++; surer += sure[j] > sure[i]; lower += out[j].key < k; } add(together); add(surer); add(lower);
    }
    (void) hunt; return out;
}

std::vector<std::array<float, kSecondClues>> secondLook(const std::vector<MaybeNote>& all, const std::vector<float>& p) {
    std::vector<std::array<float, kSecondClues>> out(all.size()); if (all.empty()) return out; int longest = 0, end = 0; std::array<double, kKeys> key {}; std::array<double, 12> tone {}; double sum = 0;
    std::array<std::vector<int>, kKeys> of; for (size_t i = 0; i < all.size(); i++) { auto& n = all[i]; longest = std::max(longest, n.to - n.from); end = std::max(end, n.to); of[(size_t) n.key].push_back((int) i); key[(size_t) n.key] += p[i]; tone[(size_t) n.key % 12] += p[i]; sum += p[i]; }
    const double topKey = std::max(1e-6, *std::max_element(key.begin(), key.end())), topTone = std::max(1e-6, *std::max_element(tone.begin(), tone.end()));
    // after how long the music comes back: the distance at which most notes find themselves again
    constexpr int farthest = 1750, nearest = 80; std::vector<double> back(farthest + 4, 0.); for (auto& v : of) for (size_t i = 0; i < v.size(); i++) for (size_t j = i + 1; j < v.size(); j++) { const int d = all[(size_t) v[j]].from - all[(size_t) v[i]].from; if (d > farthest) break; back[(size_t) d] += p[(size_t) v[i]] * p[(size_t) v[j]]; }
    int lag = 0; double best = 0; for (int d = nearest; d < farthest - 2; d++) { double s = 0; for (int k = -2; k <= 2; k++) s += back[(size_t) (d + k)]; s /= std::max(200, end - d); if (s > best) { best = s; lag = d; } } const double strength = lag ? best * std::max(200, end - lag) / std::max(1e-6, sum) : 0;
    const auto again = [&](int k, int from) { float m = -1; if (from < 0 || from > end) return m; m = 0; const auto& v = of[(size_t) k]; auto it = std::lower_bound(v.begin(), v.end(), from - 5, [&](int i, int t) { return all[(size_t) i].from < t; }); for (; it != v.end() && all[(size_t) *it].from <= from + 5; ++it) m = std::max(m, p[(size_t) *it]); return m; };
    for (size_t i = 0; i < all.size(); i++) {
        const auto& n = all[i]; auto& c = out[i]; c[0] = p[i]; std::array<float, 6> at {}; float together = 0; const int body = std::min(n.to, n.from + 6);
        const auto meet = [&](size_t j) { const auto& m = all[j]; const int d = n.key - m.key; together += p[j]; const int q = d == 12 ? 0 : d == 19 ? 1 : d == 24 ? 2 : d == 28 || d == 31 ? 3 : d == -12 ? 4 : std::abs(d) == 1 ? 5 : -1; if (q >= 0) at[(size_t) q] = std::max(at[(size_t) q], p[j]); };
        for (size_t j = i; j-- > 0 && all[j].from > n.from - longest;) if (all[j].to > n.from + 1) meet(j); for (size_t j = i + 1; j < all.size() && all[j].from < body; j++) meet(j);
        for (int q = 0; q < 6; q++) c[(size_t) q + 1] = at[(size_t) q]; c[7] = (float) (key[(size_t) n.key] / topKey); c[8] = (float) (tone[(size_t) n.key % 12] / topTone); c[9] = together;
        const float a = again(n.key, n.from - lag), b = again(n.key, n.from + lag); c[10] = !lag || (a < 0 && b < 0) ? 0 : a < 0 ? b : b < 0 ? a : (a + b) / 2; c[11] = (float) strength;
        const auto& v = of[(size_t) n.key]; const auto me = (size_t) (std::lower_bound(v.begin(), v.end(), (int) i) - v.begin()); c[12] = me ? (float) std::min(60, n.from - all[(size_t) v[me - 1]].to) : 60; c[13] = me ? p[(size_t) v[me - 1]] : 0;
    }
    return out;
}

double taught::askTrees(const Trees& t, const float* clues) {
    double sum = t.start; for (int i = 0; i < t.count; i++) { const Question* q = t.questions + t.questionsFrom[i]; int at = 0; while (at >= 0) at = clues[q[at].clue] <= q[at].edge ? q[at].low : q[at].high; sum += t.answers[t.answersFrom[i] - 1 - at]; }
    return 1 / (1 + std::exp(-sum));
}

std::vector<float> chances(const std::vector<MaybeNote>& all, Hunt hunt) {
    const bool low = hunt == Hunt::bass; const auto &one = low ? taught::bassFirst : taught::tuneFirst, &two = low ? taught::bassSecond : taught::tuneSecond;
    std::vector<float> first, out; for (auto& n : all) first.push_back((float) taught::askTrees(one, n.clue.data()));
    const auto second = secondLook(all, first); for (size_t i = 0; i < all.size(); i++) { std::array<float, kSecondClues + kClues> c; std::copy(second[i].begin(), second[i].end(), c.begin()); std::copy(all[i].clue.begin(), all[i].clue.end(), c.begin() + kSecondClues); out.push_back((float) taught::askTrees(two, c.data())); }
    return out;
}

std::vector<FoundNote> findNotes(const TonePicture& p, const HeardNotes& h, Hunt hunt) {
    const auto all = maybeNotes(p, h, hunt); const auto sure = chances(all, hunt); std::vector<size_t> order; const double least = hunt == Hunt::tune ? .5 : .4; for (size_t i = 0; i < all.size(); i++) if (sure[i] > least) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return sure[a] != sure[b] ? sure[a] > sure[b] : a < b; });
    std::vector<size_t> kept; for (size_t i : order) {      // the surest first. A bass or a singer starts one note at a time
        bool room = true; if (hunt != Hunt::tune) for (size_t j : kept) if (std::abs(all[i].from - all[j].from) < 5) { room = false; break; } if (room) kept.push_back(i);
    }
    std::sort(kept.begin(), kept.end(), [&](size_t a, size_t b) { return all[a].from != all[b].from ? all[a].from < all[b].from : all[a].key < all[b].key; });
    std::vector<FoundNote> out; for (size_t i : kept) {
        const auto& n = all[i]; double top = 0; for (int t = n.from + 1; t < std::min(p.count, std::min(n.to, n.from + 12)); t++) { double s = 0; const float* r = p.at(t); for (int q : { 0, 12, 19, 24, 28 }) { const int b = (n.key + q) * 3; if (b < kTonesInPicture - 1) s += std::max({ b ? r[b - 1] : 0.f, r[b], r[b + 1] }); } top = std::max(top, s); }
        out.push_back({ n.from / kPicturesPerSecond, n.to / kPicturesPerSecond, n.key + kLowestKey, 10 * std::log10(top + 1e-10), sure[i] });
    }
    if (hunt != Hunt::tune) for (size_t i = 0; i + 1 < out.size(); i++) out[i].end = std::min(out[i].end, out[i + 1].start);
    std::vector<double> l; for (auto& n : out) l.push_back(n.level); if (!l.empty()) { const auto q = (std::ptrdiff_t) (l.size() * 9 / 10); std::nth_element(l.begin(), l.begin() + q, l.end()); for (auto& n : out) n.level -= l[(size_t) q]; } return out;
}

std::vector<FoundNote> findNotes(const PartAudio& a, int64_t shift, double seconds, Hunt hunt, BuildControl* control) {
    const auto p = drawTones(a, shift, seconds, control); const auto h = hearNotes(p, control); auto notes = findNotes(p, h, hunt); if (notes.empty()) return notes;
    const Attacks attacks(a, shift, seconds, control); for (auto& n : notes) { const double at = std::max(0., attacks.near(n.start, .045, .03)); n.start = std::min(at, n.end - .02); } return notes;
}

} // namespace wb
