#include "Ear.h"
#include "Fourier.h"

#include <mutex>
#include <numeric>
#include <thread>

namespace wb {
namespace {

using Row = std::array<float, 12>;
constexpr int kBands = 24; constexpr double kFrames = 100;          // pictures of the sound a second

void stopIf(BuildControl* c) { if (c && c->cancelled) throw BuildCancelled {}; }
void together(size_t n, const std::function<void(size_t)>& work) {
    const size_t helpers = std::min<size_t>(n, (size_t) std::clamp((int) std::thread::hardware_concurrency() - 1, 1, 4)); std::atomic<size_t> next { 0 }; std::mutex lock; std::exception_ptr trouble; std::vector<std::thread> t;
    for (size_t k = 0; k < helpers; k++) t.emplace_back([&] { for (size_t i; (i = next++) < n;) try { work(i); } catch (...) { const std::lock_guard l(lock); if (!trouble) trouble = std::current_exception(); next = n; } });
    for (auto& x : t) x.join(); if (trouble) std::rethrow_exception(trouble);
}
float share(std::vector<float> v, double part) { if (v.empty()) return 0; const auto m = v.begin() + (std::ptrdiff_t) (part * (double) (v.size() - 1)); std::nth_element(v.begin(), m, v.end()); return *m; }
int sizeNear(double samples) { int n = 256; while (n < samples * .75) n *= 2; return n; }

// Reads both channels of a stretch that may lie partly outside the recording. The left goes into re, the right into im.
struct Reader {
    const PartAudio& a; int64_t shift; std::vector<float> room;
    void read(int64_t from, int n, float* re, float* im) {
        from -= shift; std::fill(re, re + n, 0.f); std::fill(im, im + n, 0.f); const int64_t a0 = std::max<int64_t>(0, from), a1 = std::min(a.length(), from + n); if (a1 <= a0) return; const int m = (int) (a1 - a0); room.resize((size_t) m);
        const float* l = a.read(0, a0, m, room.data()); std::copy(l, l + m, re + (a0 - from)); if (a.oneChannel()) std::copy(l, l + m, im + (a0 - from)); else { const float* r = a.read(1, a0, m, room.data()); std::copy(r, r + m, im + (a0 - from)); }
    }
};

struct Heard {
    std::vector<float> level, rise, low, high;      // for every picture: how loud (energy), and how much new sound starts, altogether, in the bass and in the treble
    std::vector<Row> tones, bass;                   // how strong each of the 12 notes is, in pictures of a sixth of a second
    std::vector<std::array<float, 4>> colour;       // energy in four wide bands, for telling sections apart
    double loud = 0;                                // energy of its loud moments
};
constexpr double kTones = 6;
constexpr double kLead = .0027;         // the pictures notice a sound this long after it starts, in seconds

Heard hear(const EarStem& s, double rate, double seconds, bool pitched, BuildControl* control) {
    Heard h; Reader in { *s.audio, s.shift, {} }; const int frames = (int) (seconds * kFrames) + 1; const int n = sizeNear(rate * .043); std::vector<float> window((size_t) n), re((size_t) n), im((size_t) n); for (int i = 0; i < n; i++) window[(size_t) i] = (float) (.5 - .5 * std::cos(kTau * (i + .5) / n));
    const Fourier<float> f(n); std::array<int, kBands + 1> edge {}; for (int b = 0; b <= kBands; b++) edge[(size_t) b] = std::clamp((int) std::lround(40 * std::pow(16000 / 40., (double) b / kBands) * n / rate), 1, n / 2 - 1); for (int b = 1; b <= kBands; b++) edge[(size_t) b] = std::max(edge[(size_t) b], edge[(size_t) b - 1] + 1);
    std::vector<std::array<float, kBands>> e((size_t) frames); h.level.resize((size_t) frames); h.colour.resize((size_t) frames);
    for (int t = 0; t < frames; t++) {
        if (t % 200 == 0) stopIf(control); in.read((int64_t) std::llround(t * rate / kFrames) - n / 2, n, re.data(), im.data()); float top = 0; for (int i = 0; i < n; i++) top = std::max({ top, std::abs(re[(size_t) i]), std::abs(im[(size_t) i]) }); auto& row = e[(size_t) t]; if (top < 1e-6f) { row.fill(0); h.colour[(size_t) t].fill(0); h.level[(size_t) t] = 0; continue; }
        for (int i = 0; i < n; i++) { re[(size_t) i] *= window[(size_t) i]; im[(size_t) i] *= window[(size_t) i]; } f.forward(re.data(), im.data()); float all = 0;
        for (int b = 0; b < kBands; b++) { float x = 0; for (int k = edge[(size_t) b]; k < edge[(size_t) b + 1]; k++) { const auto p = (size_t) k, q = (size_t) (n - k); x += re[p] * re[p] + im[p] * im[p] + re[q] * re[q] + im[q] * im[q]; } row[(size_t) b] = x; all += x; }      // both channels at once
        h.level[(size_t) t] = all; auto& c = h.colour[(size_t) t]; c.fill(0); for (int b = 0; b < kBands; b++) c[(size_t) (b * 4 / kBands)] += row[(size_t) b];
    }
    h.loud = share(h.level, .95); const float ref = (float) std::max(1e-9, h.loud / 300); h.rise.assign((size_t) frames, 0); h.low = h.high = h.rise;
    std::vector<std::array<float, kBands>>& y = e; for (auto& row : y) for (auto& x : row) x = std::log10(1 + x / ref);
    for (int t = 2; t < frames; t++) for (int b = 0; b < kBands; b++) { const float d = std::max(0.f, y[(size_t) t][(size_t) b] - std::max(y[(size_t) t - 2][(size_t) b], b ? y[(size_t) t - 2][(size_t) b - 1] * .9f : 0.f)); h.rise[(size_t) t] += d; if (b < 6) h.low[(size_t) t] += d; else if (b > 13) h.high[(size_t) t] += d; }
    if (!pitched) return h;

    const int big = sizeNear(rate * .34); const Fourier<float> g(big); std::vector<float> w((size_t) big), r((size_t) big), m((size_t) big), p((size_t) big / 2); for (int i = 0; i < big; i++) w[(size_t) i] = (float) (.5 - .5 * std::cos(kTau * (i + .5) / big)); const int count = (int) (seconds * kTones) + 1; h.tones.resize((size_t) count); h.bass.resize((size_t) count);
    struct Peak { int t; double note, size; }; std::vector<Peak> peaks; const int lo = std::max(2, (int) (45 * big / rate)), hi = std::min(big / 2 - 2, (int) (2200 * big / rate));
    for (int t = 0; t < count; t++) {
        if (t % 50 == 0) stopIf(control); in.read((int64_t) std::llround(t * rate / kTones) - big / 2, big, r.data(), m.data()); for (int i = 0; i < big; i++) { r[(size_t) i] *= w[(size_t) i]; m[(size_t) i] *= w[(size_t) i]; } g.forward(r.data(), m.data()); float top = 0;
        for (int k = 1; k < big / 2; k++) { const auto a = (size_t) k, b = (size_t) (big - k); p[a] = r[a] * r[a] + m[a] * m[a] + r[b] * r[b] + m[b] * m[b]; if (k >= lo && k < hi) top = std::max(top, p[a]); }
        if (top < h.loud * 1e-3) continue;
        for (int k = lo; k < hi; k++) { const float x = p[(size_t) k]; if (x < top * 1e-3f || x < p[(size_t) k - 1] || x <= p[(size_t) k + 1]) continue; const double a = std::log(p[(size_t) k - 1] + 1e-20), b = std::log(x), c = std::log(p[(size_t) k + 1] + 1e-20), at = k + .5 * (a - c) / (a - 2 * b + c); peaks.push_back({ t, 69 + 12 * std::log2(at * rate / big / 440), std::pow((double) x, .25) }); }
    }
    double x = 0, z = 0; for (auto& q : peaks) if (q.note > 45) { x += q.size * std::cos(kTau * q.note); z += q.size * std::sin(kTau * q.note); } const double off = std::atan2(z, x) / kTau;         // songs are not always tuned to 440
    for (auto& q : peaks) { const double note = q.note - off; const int near = (int) std::lround(note); const double d = note - near; const float v = (float) (q.size * std::exp(-d * d * 18)); const auto c = (size_t) (((near % 12) + 12) % 12); h.tones[(size_t) q.t][c] += v; if (note < 52) h.bass[(size_t) q.t][c] += v; }
    return h;
}

// ---- beats ----
std::vector<float> evenOut(const std::vector<float>& v, int around, int wide) {       // takes away the local average, and makes quiet stretches count as much as loud ones
    const int n = (int) v.size(); std::vector<double> sum((size_t) n + 1, 0), square((size_t) n + 1, 0); std::vector<float> o((size_t) n); for (int i = 0; i < n; i++) sum[(size_t) i + 1] = sum[(size_t) i] + v[(size_t) i];
    for (int i = 0; i < n; i++) { const int a = std::max(0, i - around), b = std::min(n, i + around + 1); o[(size_t) i] = std::max(0.f, v[(size_t) i] - (float) ((sum[(size_t) b] - sum[(size_t) a]) / (b - a))); } for (int i = 0; i < n; i++) square[(size_t) i + 1] = square[(size_t) i] + (double) o[(size_t) i] * o[(size_t) i];
    const double all = std::sqrt(square.back() / std::max(1, n)) + 1e-9; for (int i = 0; i < n; i++) { const int a = std::max(0, i - wide), b = std::min(n, i + wide + 1); o[(size_t) i] /= (float) std::max(all * .3, std::sqrt((square[(size_t) b] - square[(size_t) a]) / (b - a))); } return o;
}

struct Pulse { std::vector<double> beats; double clear = 0, even = 0; };      // clear: how regular the pulse is. even: how well one steady speed explains it
Pulse findBeats(const std::vector<float>& o, BuildControl* control) {
    const int n = (int) o.size(), wide = 1024, step = 100; Pulse out; if (n < 600) return out; constexpr int speeds = 260; std::array<double, speeds> lag {}; for (int i = 0; i < speeds; i++) lag[(size_t) i] = kFrames * 60 / (46 * std::pow(2, i / 108.));      // 46 to 240 beats a minute
    const Fourier<float> f(wide * 2); std::vector<std::array<float, speeds>> table; std::vector<float> re((size_t) wide * 2), im((size_t) wide * 2);
    for (int at = -wide / 2; at < n - wide / 2; at += step) {
        stopIf(control); std::fill(re.begin(), re.end(), 0.f); std::fill(im.begin(), im.end(), 0.f); for (int i = 0; i < wide; i++) if (at + i >= 0 && at + i < n) re[(size_t) i] = o[(size_t) (at + i)] * (float) std::sin(kPi * (i + .5) / wide);
        f.forward(re.data(), im.data()); for (int i = 0; i < wide * 2; i++) { re[(size_t) i] = re[(size_t) i] * re[(size_t) i] + im[(size_t) i] * im[(size_t) i]; im[(size_t) i] = 0; } f.forward(re.data(), im.data()); const float whole = re[0] + 1e-9f; std::array<float, speeds> row {};
        const auto ac = [&](double x) { const int k = (int) x; const double u = x - k; return k + 1 < wide ? (re[(size_t) k] * (1 - u) + re[(size_t) k + 1] * u) / whole * wide / (wide - x * .8) : 0.; };
        for (int i = 0; i < speeds; i++) { const double T = lag[(size_t) i]; double v = 0, w = 0; for (int k = 1; k <= 4 && T * k < wide * .7; k++) { v += ac(T * k) / k; w += 1. / k; } const double off = std::log2(6000 / T / 115) / .9; row[(size_t) i] = (float) (v / w * std::exp(-.5 * off * off)); }
        table.push_back(row);
    }
    // the main speed, then a path that stays near it but may wander or change
    std::array<double, speeds> total {}; for (auto& r : table) for (int i = 0; i < speeds; i++) total[(size_t) i] += r[(size_t) i]; const int main = (int) (std::max_element(total.begin(), total.end()) - total.begin()); out.clear = total[(size_t) main] / (double) table.size();
    const int count = (int) table.size(); std::vector<std::array<int16_t, speeds>> back((size_t) count); std::array<double, speeds> now {}, then {};
    for (int t = 0; t < count; t++) { double best = 0; for (float x : table[(size_t) t]) best = std::max(best, (double) x); for (int i = 0; i < speeds; i++) { double top = -1e18; int from = i; if (t == 0) top = 0; else for (int k = 0; k < speeds; k++) { const int d = std::abs(i - k); const double v = then[(size_t) k] - std::min(2.5, d * .06); if (v > top) { top = v; from = k; } } back[(size_t) t][(size_t) i] = (int16_t) from; const double away = std::abs(i - main) / 108.; now[(size_t) i] = top + (best > 1e-6 ? table[(size_t) t][(size_t) i] / best : 0) - .5 * std::min(1., away * away * 8); } then = now; }
    std::vector<int> path((size_t) count); path.back() = (int) (std::max_element(now.begin(), now.end()) - now.begin()); for (int t = count - 1; t > 0; t--) path[(size_t) t - 1] = back[(size_t) t][(size_t) path[(size_t) t]];
    const auto period = [&](int i) { const double x = std::clamp((double) i / step, 0., count - 1.); const int a = (int) x, b = std::min(count - 1, a + 1); return lag[(size_t) path[(size_t) a]] * (1 - (x - a)) + lag[(size_t) path[(size_t) b]] * (x - a); };
    // the chain of beats that hits most starts of notes while keeping to that speed
    std::vector<double> score((size_t) n); std::vector<int> from((size_t) n, -1); for (int i = 0; i < n; i++) { const double T = period(i); double top = 0; int best = -1; const int a = std::max(0, i - (int) (T * 1.9)), b = i - (int) (T * .55); for (int k = a; k <= b; k++) { const double q = std::log((i - k) / T), v = score[(size_t) k] - 130 * q * q; if (v > top) { top = v; best = k; } } score[(size_t) i] = o[(size_t) i] + top; from[(size_t) i] = best; }
    const int last = (int) period(n - 1); int at = n - 1; for (int i = std::max(0, n - 1 - last); i < n; i++) if (score[(size_t) i] > score[(size_t) at]) at = i;
    std::vector<int> chain; for (; at >= 0; at = from[(size_t) at]) chain.push_back(at); std::reverse(chain.begin(), chain.end());
    // Most songs keep one exact speed. If an even row of beats hits nearly as much as the wandering one, it is the better answer: it cannot lose its way in a quiet stretch.
    if (chain.size() > 24) {
        std::vector<float> soft((size_t) n); for (int i = 0; i < n; i++) soft[(size_t) i] = std::max({ o[(size_t) i], i ? o[(size_t) i - 1] * .8f : 0, i + 1 < n ? o[(size_t) i + 1] * .8f : 0 }); double wander = 0; for (int i : chain) wander += soft[(size_t) i]; wander /= (double) chain.size();
        std::vector<double> gaps; for (size_t i = 1; i < chain.size(); i++) gaps.push_back(chain[i] - chain[i - 1]); std::nth_element(gaps.begin(), gaps.begin() + (std::ptrdiff_t) (gaps.size() / 2), gaps.end()); const double usual = gaps[gaps.size() / 2], fine = usual / n * .8; double best = 0, T = 0, start = 0;
        for (double t = usual * .965; t < usual * 1.035; t += fine) { if ((int) ((t - usual * .965) / fine) % 64 == 0) stopIf(control); for (double p = 0; p < t; p += 1) { double s = 0; int c = 0; for (double x = p; x < n - 1; x += t, c++) s += soft[(size_t) (x + .5)]; if (s / c > best) { best = s / c; T = t; start = p; } } }
        out.even = best / wander; if (out.even > .68) { chain.clear(); for (double x = start; x < n - 1; x += T) { int k = (int) (x + .5); for (int j = std::max(0, k - 2); j <= std::min(n - 1, k + 2); j++) if (o[(size_t) j] > o[(size_t) k] * 1.2f) k = j; chain.push_back(k); } }
    }
    for (int i : chain) { double x = i; int k = i; for (int j = std::max(1, i - 2); j <= std::min(n - 2, i + 2); j++) if (o[(size_t) j] > o[(size_t) k]) k = j; if (k > 0 && k < n - 1 && o[(size_t) k] > .3) { const double a = o[(size_t) k - 1], b = o[(size_t) k], c = o[(size_t) k + 1], d = a - 2 * b + c; x = k + (d < -1e-9 ? .5 * (a - c) / d : 0); } else if (k == 0 || o[(size_t) k] <= .3) x = i; out.beats.push_back(x / kFrames); }
    return out;
}

float dot(const Row& a, const Row& b) { float x = 0, y = 0, z = 0; for (size_t i = 0; i < 12; i++) { x += a[i] * b[i]; y += a[i] * a[i]; z += b[i] * b[i]; } return y > 0 && z > 0 ? x / std::sqrt(y * z) : 0; }


// ---- bars ----
void even(std::vector<double>& v) { if (v.empty()) return; const double m = std::accumulate(v.begin(), v.end(), 0.) / (double) v.size(); double q = 0; for (double x : v) q += (x - m) * (x - m); q = std::sqrt(q / (double) v.size()); for (double& x : v) x = q > 1e-9 ? std::clamp((x - m) / q, -3., 3.) : 0; }
Row between(const std::vector<Row>& t, double from, double to) { Row r {}; const int a = std::max(0, (int) std::lround(from * kTones)), b = std::min((int) t.size(), std::max((int) std::lround(from * kTones) + 1, (int) std::lround(to * kTones))); for (int i = a; i < b; i++) for (size_t k = 0; k < 12; k++) r[k] += t[(size_t) i][k]; return r; }
double near(const std::vector<float>& v, double time, int around) { const int c = (int) std::lround(time * kFrames); float m = 0; for (int i = std::max(0, c - around); i <= std::min((int) v.size() - 1, c + around); i++) m = std::max(m, v[(size_t) i]); return m; }

struct Whole { std::vector<float> level, drumLow, drumHigh, bassRise; std::vector<Row> tones, bass; std::vector<std::array<float, 4>> colour; };

struct Bars { int per = 4, first = 0; double lead = 0; };
Bars findBars(const std::vector<double>& beat, const Whole& w) {
    const int n = (int) beat.size(); Bars out; if (n < 24) return out; std::vector<double> kick, snare, bass, chord, change; const auto at = [&](int i) { return i < 0 ? beat[0] : i < n ? beat[(size_t) i] : beat.back(); };
    const auto level = [&](double a, double b) { double s = 1e-9; int c = 0; for (int i = std::max(0, (int) (a * kFrames)); i < std::min((int) w.level.size(), (int) (b * kFrames)); i++, c++) s += w.level[(size_t) i]; return std::log10(s / std::max(1, c) + 1e-9); };
    for (int i = 0; i < n; i++) { kick.push_back(near(w.drumLow, at(i), 4)); snare.push_back(near(w.drumHigh, at(i), 4)); bass.push_back(near(w.bassRise, at(i), 5)); chord.push_back(i < 1 ? 0 : 1 - dot(between(w.tones, at(i), at(i + 2)), between(w.tones, at(i - 2), at(i)))); change.push_back(i < 4 || i > n - 5 ? 0 : std::abs(level(at(i), at(i + 4)) - level(at(i - 4), at(i)))); }
    for (auto* v : { &kick, &snare, &bass, &chord, &change }) even(*v); double alike[2] {};      // do bars of 3 or of 4 beats repeat better?
    for (int k = 0; k < 2; k++) { const int m = k ? 3 : 4; for (int lag : { m, m * 2 }) { double s = 0; int c = 0; for (int i = 0; i + lag < n; i++, c++) for (auto* v : { &kick, &snare, &bass, &chord }) s += (*v)[(size_t) i] * (*v)[(size_t) (i + lag)]; alike[k] += s / std::max(1, c) / 4; } }
    double best[2] {}; int where[2] {}; for (int k = 0; k < 2; k++) { const int m = k ? 3 : 4; best[k] = -1e9; for (int f = 0; f < m; f++) { double on = 0, other = 0; int a = 0, b = 0; for (int i = 0; i < n; i++) { const auto q = (size_t) i; const double v = 1.2 * chord[q] + .7 * bass[q] + .5 * kick[q] - .5 * snare[q] + .6 * change[q]; if (i % m == f) { on += v; a++; } else { other += v; b++; } } const double v = on / a - other / b; if (v > best[k]) { best[k] = v; where[k] = f; } } }
    const int k = alike[1] + .25 * best[1] > alike[0] + .25 * best[0] + .12 ? 1 : 0; out.per = k ? 3 : 4; out.first = where[k]; out.lead = best[k]; return out;
}

// ---- key ----
void findKey(const Whole& w, Key& key, double& lead) {
    static const double major[12] = { 5, 2, 3.5, 2, 4.5, 4, 2, 4.5, 2, 3.5, 2.2, 3.5 }, minor[12] = { 5, 2, 3.5, 4.5, 2, 4, 2, 4.5, 3.5, 2, 3.4, 2.6 }; std::array<double, 12> t {}, b {};
    for (auto& r : w.tones) { float s = 0; for (float x : r) s += x; if (s > 0) for (size_t i = 0; i < 12; i++) t[i] += r[i] / std::sqrt(s); } for (auto& r : w.bass) { float s = 0; for (float x : r) s += x; if (s > 0) for (size_t i = 0; i < 12; i++) b[i] += r[i] / s; }
    const auto alike = [](const std::array<double, 12>& v, const double* p, int tonic) { double mv = 0, mp = 0, a = 0, x = 0, y = 0; for (int i = 0; i < 12; i++) { mv += v[(size_t) i] / 12; mp += p[i] / 12; } for (int i = 0; i < 12; i++) { const double d = v[(size_t) ((i + tonic) % 12)] - mv, e = p[i] - mp; a += d * e; x += d * d; y += e * e; } return x > 0 ? a / std::sqrt(x * y) : 0; };
    if (std::accumulate(t.begin(), t.end(), 0.) <= 0) return;
    { const auto was = t; for (size_t i = 0; i < 12; i++) t[i] = std::max(0., was[i] - .32 * was[(i + 5) % 12]); }           // every tone also sounds faintly a fifth higher, which would point to the wrong key
    const double low = std::accumulate(b.begin(), b.end(), 0.); double best = -9, next = -9; Key found;
    for (int k = 0; k < 24; k++) { const int tonic = k / 2; const double* p = k % 2 ? minor : major; const double v = alike(t, p, tonic) + .35 * alike(b, p, tonic) + (low > 0 ? .5 * b[(size_t) tonic] / low + .15 * b[(size_t) ((tonic + 7) % 12)] / low : 0); if (v > best) { next = best; best = v; found = { tonic, k % 2 == 1 }; } else next = std::max(next, v); }
    key = found; lead = best - next;
}

// ---- sections ----
std::vector<Section> findSections(const EarTask& task, const std::vector<Heard>& heard, const Whole& w, const Timing& time) {
    const int bars = std::max(1, time.barAt(task.seconds - .05) + 1); if (bars < 12) return { { 0, "Start" } }; const int first = 0; std::vector<std::vector<double>> f((size_t) bars); std::vector<double> voice((size_t) bars, 0), power((size_t) bars, 0), drummed((size_t) bars, 0); int counted = 0; bool sung = false; for (auto& s : task.stems) if (s.counts) counted++;
    const auto levelOf = [&](const std::vector<float>& v, double loud, int b) { const int a = std::max(0, (int) (time.secondsOfBar(b) * kFrames)), c = std::min((int) v.size(), (int) (time.secondsOfBar(b + 1) * kFrames)); double s = 0; for (int i = a; i < c; i++) s += v[(size_t) i]; return std::clamp(10 * std::log10(s / std::max(1, c - a) / std::max(1e-12, loud) + 1e-9), -36., 0.) / 12; };
    double loud = share(w.level, .95);
    for (int b = 0; b < bars; b++) {
        auto& v = f[(size_t) b]; for (size_t i = 0; i < heard.size(); i++) if (task.stems[i].counts) { const double x = heard[i].loud > loud * 1e-5 ? levelOf(heard[i].level, heard[i].loud, b) : -3; v.push_back(x * 1.6 / std::sqrt(counted)); if (task.stems[i].role == Role::voice) { sung = true; voice[(size_t) b] = std::max(voice[(size_t) b], x > -1.7 ? 1. : 0.); } if (task.stems[i].role == Role::drums && x > -1.7) drummed[(size_t) b] = 1; }
        for (size_t i = 0; i < heard.size(); i++) if (task.stems[i].counts && heard[i].loud > loud * 1e-5) { double busy = 0; const int a = std::max(0, (int) (time.secondsOfBar(b) * kFrames)), c = std::min((int) heard[i].rise.size(), (int) (time.secondsOfBar(b + 1) * kFrames)); for (int t = a; t < c; t++) busy += heard[i].rise[(size_t) t]; v.push_back(2.2 * busy / std::max(1, c - a) / std::max(.01f, 2 * share(heard[i].rise, .9)) / std::sqrt(counted)); }
        power[(size_t) b] = levelOf(w.level, loud, b); v.push_back(power[(size_t) b]); Row r = between(w.tones, time.secondsOfBar(b), time.secondsOfBar(b + 1)); float s = 1e-9f; for (float x : r) s = std::max(s, x); for (float x : r) v.push_back(x / s * .35);
        std::array<double, 4> c {}; double all = 1e-12; for (int i = std::max(0, (int) (time.secondsOfBar(b) * kFrames)); i < std::min((int) w.colour.size(), (int) (time.secondsOfBar(b + 1) * kFrames)); i++) for (size_t k = 0; k < 4; k++) { c[k] += w.colour[(size_t) i][k]; all += w.colour[(size_t) i][k]; } for (double x : c) v.push_back(std::sqrt(x / all) * .8);
    }
    const size_t width = f[0].size(); const auto mean = [&](int a, int b) { std::vector<double> m(width, 0); a = std::clamp(a, 0, bars - 1); b = std::clamp(b, a + 1, bars); for (int i = a; i < b; i++) for (size_t k = 0; k < width; k++) m[k] += f[(size_t) i][k] / (b - a); return m; };
    const auto apart = [&](const std::vector<double>& a, const std::vector<double>& b) { double s = 0; for (size_t k = 0; k < width; k++) s += (a[k] - b[k]) * (a[k] - b[k]); return std::sqrt(s); };
    // Do the chords of the last bars come again in the next ones? Inside a section they usually do. Halves of a bar are compared.
    std::vector<Row> half; for (int b = 0; b < bars; b++) { const double a = time.secondsOfBar(b), c = time.secondsOfBar(b + 1); half.push_back(between(w.tones, a, (a + c) / 2)); half.push_back(between(w.tones, (a + c) / 2, c)); } const auto differ = [&](int b, int size) { double s = 0; int c = 0; for (int k = 0; k < size * 2; k++) if (b * 2 - size * 2 + k >= 0 && b * 2 + k < bars * 2) { s += 1 - dot(half[(size_t) (b * 2 - size * 2 + k)], half[(size_t) (b * 2 + k)]); c++; } return c ? s / c : 0; };
    std::vector<double> chords((size_t) bars + 1, 0), hit((size_t) bars + 1, 0); for (int b = 2; b < bars - 1; b++) { chords[(size_t) b] = std::min(differ(b, 4), 1.3 * differ(b, 2)) + .6 * differ(b, 8); hit[(size_t) b] = near(w.drumHigh, time.secondsOfBar(b), 5); } even(chords); even(hit);
    std::vector<double> news((size_t) bars + 1, 0); for (int b = 2; b < bars - 1; b++) news[(size_t) b] = .45 * apart(mean(b - 4, b), mean(b, b + 4)) + .35 * apart(mean(b - 8, b), mean(b, b + 8)) + .2 * apart(mean(b - 1, b), mean(b, b + 1));
    std::vector<double> sorted(news.begin() + 2, news.end() - 2); std::sort(sorted.begin(), sorted.end()); const double usual = sorted[sorted.size() / 2], high = std::max(usual + .05, sorted[(size_t) ((double) sorted.size() * .93)]); for (auto& x : news) x = (x - usual) / (high - usual); for (size_t b = 0; b < news.size(); b++) news[b] += .3 * std::clamp(chords[b], -1., 2.) + .1 * std::clamp(hit[b], -1., 2.);
    // singing that starts or stops is a good place for a border too
    if (sung) for (int b = 2; b < bars - 2; b++) { const auto count = [&](int a, int c) { double s = 0; for (int i = std::max(0, a); i < std::min(bars, c); i++) s += voice[(size_t) i]; return s / std::max(1, std::min(bars, c) - std::max(0, a)); }; news[(size_t) b] += .5 * std::abs(count(b, b + 3) - count(b - 3, b)); }
    double usualNews = share(std::vector<float>(news.begin() + 2, news.end() - 2), .5f), highNews = std::max(usualNews + .3, (double) share(std::vector<float>(news.begin() + 2, news.end() - 2), .92)); for (auto& x : news) x = (x - usualNews) / (highNews - usualNews);
    // the best set of borders: where much changes, and preferably 4, 8 or 16 bars apart
    std::vector<double> top((size_t) bars + 1, -1e9); std::vector<int> back((size_t) bars + 1, 0); top[(size_t) first] = 0;
    for (int b = 1; b <= bars; b++) for (int a = std::max(0, b - 32); a < b; a++) { if (top[(size_t) a] < -1e8) continue; const int l = b - a; double v = l % 8 == 0 ? .3 : l % 4 == 0 ? .15 : l % 2 == 0 ? -.15 : -.35; if (b == bars) v = 0; if (l < 4) v -= a == 0 || b == bars ? .2 : 1; if (l > 8) v -= .02 * (l - 8); v += top[(size_t) a] + (b < bars ? news[(size_t) b] - .5 : 0); if (v > top[(size_t) b]) { top[(size_t) b] = v; back[(size_t) b] = a; } }
    std::vector<int> cut; for (int b = bars; b > 0; b = back[(size_t) b]) cut.push_back(back[(size_t) b]); std::reverse(cut.begin(), cut.end());
    // a bar or two is no section, and long songs move in steps of 8 bars. Of the borders around a piece that is too short, the weaker one goes
    const bool isLong = bars > 96; const auto weaker = [&](size_t a, size_t b) { return a == 0 ? b : b >= cut.size() ? a : news[(size_t) cut[a]] < news[(size_t) cut[b]] ? a : b; };
    for (bool again = true; again && cut.size() > 1;) { again = false; size_t k = 0; int least = 1 << 30; for (size_t i = 0; i < cut.size(); i++) { const int l = (i + 1 < cut.size() ? cut[i + 1] : bars) - cut[i]; if (l < least) { least = l; k = i; } } if (least < (isLong ? 8 : 4) && !(k == 0 && !isLong && least > 1)) { cut.erase(cut.begin() + (long) weaker(k, k + 1)); again = true; } }
    // long songs that change little would still fall into dozens of sections: only the clearest borders stay
    while (cut.size() > (size_t) std::max(12, bars / 14)) cut.erase(std::min_element(cut.begin() + 1, cut.end(), [&](int a, int b) { return news[(size_t) a] < news[(size_t) b]; }));
    const int n = (int) cut.size(); struct Piece { int a, b, group = -1; double sung = 0, power = 0, beats = 0; std::vector<double> m; }; std::vector<Piece> p;
    for (int i = 0; i < n; i++) { Piece q { cut[(size_t) i], i + 1 < n ? cut[(size_t) i + 1] : bars, -1, 0, 0, 0, {} }; q.m = mean(q.a, q.b); for (int b = q.a; b < q.b; b++) { q.sung += voice[(size_t) b] / (q.b - q.a); q.power += power[(size_t) b] / (q.b - q.a); q.beats += drummed[(size_t) b] / (q.b - q.a); } p.push_back(q); }
    const auto chordsApart = [&](int a, int c) { double s = 0; int m = 0; for (int k = 0; k < 8 && std::max(a, c) * 2 + k < bars * 2; k++, m++) s += 1 - dot(half[(size_t) (a * 2 + k)], half[(size_t) (c * 2 + k)]); return m ? .9 * s / m : 0; };
    int groups = 0; const double alike = (high - usual) * .3 + usual * .55; for (int i = 0; i < n; i++) { double best = alike; for (int k = 0; k < i; k++) if (const double d = apart(p[(size_t) i].m, p[(size_t) k].m) + chordsApart(p[(size_t) i].a, p[(size_t) k].a); d < best && (p[(size_t) i].sung > .4) == (p[(size_t) k].sung > .4)) { best = d; p[(size_t) i].group = p[(size_t) k].group; } if (p[(size_t) i].group < 0) p[(size_t) i].group = groups++; }
    std::vector<std::string> name((size_t) n); const bool voices = sung && std::any_of(p.begin(), p.end(), [](auto& q) { return q.sung > .4; });
    if (voices) {
        int from = 0, to = n - 1; while (from < n && p[(size_t) from].sung <= .4 && !(isLong && from)) name[(size_t) from++] = "Intro"; while (to > from && p[(size_t) to].sung <= .4 && !(isLong && to < n - 1)) name[(size_t) to--] = "Outro";
        std::map<int, std::pair<double, int>> g; for (int i = from; i <= to; i++) if (p[(size_t) i].sung > .4) { g[p[(size_t) i].group].first += p[(size_t) i].power; g[p[(size_t) i].group].second++; } int chorus = -1; double most = -1e9; if (g.size() > 1) for (auto& [k, v] : g) { const double x = v.first / v.second + (v.second > 1 ? .12 : 0) - (k == p[(size_t) from].group ? .1 : 0); if (x > most) { most = x; chorus = k; } }
        int choruses = 0; if (chorus < 0 && isLong) for (int i = from; i <= to; i++) name[(size_t) i] = p[(size_t) i].beats < .3 ? "Break" : "Part"; else for (int i = from; i <= to; i++) { auto& q = p[(size_t) i]; if (q.sung <= .4) name[(size_t) i] = q.b - q.a <= 4 || (isLong && q.beats < .3) ? "Break" : "Instrumental"; else if (q.group == chorus || (choruses && chorus >= 0 && q.power > most - .02 && g[q.group].second < 2)) { name[(size_t) i] = "Chorus"; choruses++; } else if (choruses >= 2 && g[q.group].second == 1) name[(size_t) i] = "Bridge"; else if (i < to && q.b - q.a <= 4 && p[(size_t) i + 1].group == chorus && i > from) name[(size_t) i] = "Pre-chorus"; else name[(size_t) i] = "Verse"; }
    } else for (int i = 0; i < n; i++) name[(size_t) i] = i == 0 && p[0].power < -.35 ? "Intro" : i == n - 1 && i && p.back().power < -.35 ? "Outro" : std::string("Part ") + (char) ('A' + p[(size_t) i].group % 26);
    std::vector<Section> out; std::map<std::string, int> all, seen; for (auto& x : name) all[x]++; for (int i = 0; i < n; i++) { std::string t = name[(size_t) i]; if ((t == "Verse" || t == "Chorus" || (isLong && (t == "Instrumental" || t == "Break" || t == "Part"))) && all[t] > 1) t += " " + std::to_string(++seen[t]); if (!out.empty() && out.back().name == t && (t == "Intro" || t == "Outro")) continue; out.push_back({ p[(size_t) i].a, t }); } return out;
}

// ---- against the original mix ----
struct Lag { int64_t late = 0; double sure = 0; };
Lag lagOf(const EarStem& s, const PartAudio& original, const Heard& h, const std::vector<float>& originalRise, double rate, BuildControl* control) {
    const int size = sizeNear(rate * 5.4), half = size / 2; const Fourier<float> f(size); std::vector<int> spots; const int gap = (int) (half / rate * kFrames); std::vector<double> sum((size_t) h.level.size() + 1, 0); for (size_t i = 0; i < h.level.size(); i++) sum[i + 1] = sum[i] + h.level[i];
    std::vector<std::pair<double, int>> loud; for (int i = 0; i + gap < (int) h.level.size(); i += gap / 2) loud.push_back({ sum[(size_t) (i + gap)] - sum[(size_t) i], i }); std::sort(loud.rbegin(), loud.rend()); const double enough = loud.empty() ? 0 : loud[0].first * .02;
    for (auto& [e, i] : loud) { if (e <= enough || spots.size() >= 7) break; if (std::all_of(spots.begin(), spots.end(), [&](int k) { return std::abs(k - i) >= gap * 2; })) spots.push_back(i); } if (spots.empty()) return {};
    Reader stem { *s.audio, s.shift, {} }, mix { original, 0, {} };
    const auto look = [&](int64_t about) {
        std::vector<double> total((size_t) size, 0); std::vector<float> a((size_t) size), b((size_t) size), c((size_t) size), d((size_t) size);
        for (int spot : spots) {
            stopIf(control); const auto from = (int64_t) (spot * rate / kFrames); std::fill(a.begin(), a.end(), 0.f); std::fill(b.begin(), b.end(), 0.f); stem.read(from, half, a.data(), b.data()); for (int i = 0; i < half; i++) { const float w = (float) std::sin(kPi * (i + .5) / half); a[(size_t) i] *= w; b[(size_t) i] *= w; } mix.read(from - about - half / 2, size, c.data(), d.data());
            f.forward(a.data(), b.data()); f.forward(c.data(), d.data()); double power = 0; for (int i = 0; i < size; i++) { const auto k = (size_t) i; const float x = c[k] * a[k] + d[k] * b[k], y = d[k] * a[k] - c[k] * b[k], m = std::pow(x * x + y * y + 1e-24f, .35f); c[k] = x / m; d[k] = y / m; power += c[k] * c[k] + d[k] * d[k]; }
            f.backward(c.data(), d.data()); const double q = 1 / std::sqrt(power * size + 1e-30) ; for (int i = 0; i < size; i++) total[(size_t) i] += c[(size_t) i] * q;
        }
        // place i means: the stem's sound is found i - half/2 samples after where the mix was read
        double top = 0, all = 0; for (int i = 0; i <= half; i++) { top = std::max(top, std::abs(total[(size_t) i])); all += total[(size_t) i] * total[(size_t) i]; } Lag l; l.sure = top / std::sqrt(all / half + 1e-30); int64_t best = 1 << 30; for (int i = 1; i < half; i++) if (std::abs(total[(size_t) i]) >= top * .975) { const int64_t late = half / 2 - i + about; if (std::abs(late) < std::abs(best)) best = late; } l.late = best; return l;
    };
    Lag l = look(0); if (l.sure > 25) return l;
    // perhaps it is further away: compare where sounds start over the whole song, then look closely there
    const int n = sizeNear((double) (h.rise.size() + originalRise.size()) * 1.35); const Fourier<float> g(n); std::vector<float> a((size_t) n, 0), b((size_t) n, 0), c((size_t) n, 0), d((size_t) n, 0); const auto x = evenOut(h.rise, 30, 400), y = evenOut(originalRise, 30, 400); std::copy(x.begin(), x.end(), a.begin()); std::copy(y.begin(), y.end(), c.begin()); g.forward(a.data(), b.data()); g.forward(c.data(), d.data());
    for (int i = 0; i < n; i++) { const auto k = (size_t) i; const float re = a[k] * c[k] + b[k] * d[k], im = b[k] * c[k] - a[k] * d[k]; a[k] = re; b[k] = im; } g.backward(a.data(), b.data()); const int at = (int) (std::max_element(a.begin(), a.end()) - a.begin()); const Lag m = look((int64_t) ((at > n / 2 ? at - n : at) * rate / kFrames)); return m.sure > l.sure * 1.3 ? m : l;
}

// Does this stem fit the original better where the shifts put it than at "before"? The other stems are taken away first.
bool closer(const std::vector<EarStem>& st, size_t i, const std::vector<int64_t>& shift, int64_t before, const PartAudio& original, const Heard& h, double rate) {
    const int n = 1 << 14; std::vector<float> a((size_t) n), b(a), x(a), y(a); std::vector<double> l((size_t) n), r(l); double fits = 0, did = 0, all = 0; std::vector<std::pair<float, int>> loud; const int gap = (int) (n / rate * kFrames) + 1; for (int k = 0; k + gap < (int) h.level.size(); k += gap) loud.push_back({ h.level[(size_t) (k + gap / 3)], k }); std::sort(loud.rbegin(), loud.rend()); if (loud.size() > 12) loud.resize(12);
    for (auto& [e, k] : loud) {
        const auto from = (int64_t) (k * rate / kFrames); Reader mix { original, 0, {} }; mix.read(from, n, a.data(), b.data()); std::copy(a.begin(), a.end(), l.begin()); std::copy(b.begin(), b.end(), r.begin());
        for (size_t j = 0; j < st.size(); j++) if (j != i && st[j].counts && st[j].audio) { Reader o { *st[j].audio, shift[j], {} }; o.read(from, n, x.data(), y.data()); for (size_t t = 0; t < (size_t) n; t++) { l[t] -= x[t]; r[t] -= y[t]; } }
        for (const bool now : { true, false }) { Reader s { *st[i].audio, now ? shift[i] : before, {} }; s.read(from, n, x.data(), y.data()); double p = 0; for (size_t t = 0; t < (size_t) n; t++) { p += l[t] * x[t] + r[t] * y[t]; if (now) all += (double) x[t] * x[t] + (double) y[t] * y[t]; } (now ? fits : did) += p; }
    }
    return fits > did + all * 2e-5;
}
// How alike a stem's quiet moments and everything else at that moment are, from -1 to 1. Sound of its own gives about 0.
double overheard(const std::vector<EarStem>& st, size_t i, const std::vector<int64_t>& shift, const std::vector<int>& quiet, const std::vector<std::pair<int, int>>& twins, double rate) {
    const auto twin = [&](size_t j) { return std::any_of(twins.begin(), twins.end(), [&](auto& t) { return (t.first == st[i].part && t.second == st[j].part) || (t.first == st[j].part && t.second == st[i].part); }); };
    const int n = (int) (rate * .12); std::vector<float> a((size_t) n), b(a), x(a), y(a), l(a), r(a); double sum = 0; int count = 0; const size_t by = std::max<size_t>(1, quiet.size() / 60);
    for (size_t k = by / 2; k < quiet.size(); k += by) {
        const auto from = (int64_t) (quiet[k] * rate / kFrames); Reader s { *st[i].audio, shift[i], {} }; s.read(from, n, a.data(), b.data()); std::fill(l.begin(), l.end(), 0.f); std::fill(r.begin(), r.end(), 0.f);
        for (size_t j = 0; j < st.size(); j++) if (j != i && !twin(j) && st[j].counts && st[j].audio) { Reader o { *st[j].audio, shift[j], {} }; o.read(from, n, x.data(), y.data()); for (size_t t = 0; t < (size_t) n; t++) { l[t] += x[t]; r[t] += y[t]; } }
        double p = 0, q = 0, o = 0; for (size_t t = 0; t < (size_t) n; t++) { p += a[t] * l[t] + b[t] * r[t]; q += a[t] * a[t] + b[t] * b[t]; o += l[t] * l[t] + r[t] * r[t]; } if (q > 0 && o > 0) { sum += p / std::sqrt(q * o); count++; }
    }
    return count ? sum / count : 0;
}

// Is one of the stems really the finished song? Then it holds, at the loudest places, what all the others hold together, and
// something of nearly each of them: one may be out of line. The same without the voices is the band in one file. A stem that merely doubles another is neither.
std::pair<int, bool> wholeAmong(const std::vector<EarStem>& st, const std::vector<int64_t>& shift, const std::vector<Heard>& heard, const std::vector<float>& level, double least, double rate, BuildControl* control) {
    std::vector<size_t> in; for (size_t i = 0; i < st.size(); i++) if (st[i].counts && st[i].audio && heard[i].loud > least) in.push_back(i); if (in.size() < 3) return { -1, false };
    const int size = sizeNear(rate * 2.7), half = size / 2; const Fourier<float> f(size); const int gap = (int) (half / rate * kFrames) + 1; std::vector<std::pair<double, int>> loud; for (int k = 0; k + gap < (int) level.size(); k += gap) { double e = 0; for (int t = k; t < k + gap; t++) e += level[(size_t) t]; loud.push_back({ e, k }); } std::sort(loud.rbegin(), loud.rend());
    std::vector<int> spots; for (auto& [e, k] : loud) { if (e <= 0 || spots.size() >= 8) break; if (std::all_of(spots.begin(), spots.end(), [&](int x) { return std::abs(x - k) >= gap * 3; })) spots.push_back(k); }
    const auto voice = [&](size_t i) { return st[i].role == Role::voice || st[i].role == Role::backing; }; const auto n = (size_t) size, h = (size_t) half; int found = -1; bool band = false; double best = .6;
    using Both = std::array<std::vector<float>, 2>; const auto empty = [&](size_t m) { return Both { std::vector<float>(m), std::vector<float>(m) }; };
    std::vector<Both> every, unsung; bool anyVoice = false; Both x = empty(n);          // all of them together at each place, and the same without the voices
    for (int spot : spots) { stopIf(control); Both a = empty(n), b = empty(n); for (size_t j : in) { Reader { *st[j].audio, shift[j], {} }.read((int64_t) (spot * rate / kFrames) - half / 2, size, x[0].data(), x[1].data()); anyVoice = anyVoice || voice(j); for (int c = 0; c < 2; c++) for (size_t t = 0; t < n; t++) { a[c][t] += x[c][t]; if (!voice(j)) b[c][t] += x[c][t]; } } every.push_back(std::move(a)); unsung.push_back(std::move(b)); }
    for (size_t i : in) {
        // the finished song is not far from everything else together in loudness, even after mastering
        double own = 0, rest = 0; for (int k : spots) for (int t = k; t < k + gap; t++) { const float o = (size_t) t < heard[i].level.size() ? heard[i].level[(size_t) t] : 0; own += o; rest += level[(size_t) t] - o; } if (own < rest * .05 || own > rest * 100) continue;
        // how much later or earlier it is than the others: the same everywhere in the song
        std::vector<Both> mine, all, bare; std::vector<double> match(h + 1);
        for (size_t s = 0; s < spots.size(); s++) {
            stopIf(control); const auto from = (int64_t) (spots[s] * rate / kFrames); Both me = empty(n), sum = every[s], quiet = unsung[s]; Reader { *st[i].audio, shift[i], {} }.read(from, half, me[0].data(), me[1].data());
            Reader { *st[i].audio, shift[i], {} }.read(from - half / 2, size, x[0].data(), x[1].data()); for (int c = 0; c < 2; c++) for (size_t t = 0; t < n; t++) { sum[c][t] -= x[c][t]; if (!voice(i)) quiet[c][t] -= x[c][t]; }
            Both p = me, q = sum; f.forward(p[0].data(), p[1].data()); f.forward(q[0].data(), q[1].data()); for (size_t k = 0; k < n; k++) { const float re = q[0][k] * p[0][k] + q[1][k] * p[1][k], im = q[1][k] * p[0][k] - q[0][k] * p[1][k]; q[0][k] = re; q[1][k] = im; } f.backward(q[0].data(), q[1].data()); for (size_t t = 0; t <= h; t++) match[t] += q[0][t];
            mine.push_back(std::move(me)); all.push_back(std::move(sum)); bare.push_back(std::move(quiet));
        }
        const auto at = (size_t) (std::max_element(match.begin(), match.end(), [](double a, double b) { return std::abs(a) < std::abs(b); }) - match.begin());
        const auto alike = [&](const std::vector<Both>& o) { double w = 0, a = 0, b = 0; for (size_t s = 0; s < spots.size(); s++) for (int c = 0; c < 2; c++) for (size_t t = 0; t < h; t++) { const double u = mine[s][c][t], v = o[s][c][t + at]; w += u * v; a += u * u; b += v * v; } return a > 0 && b > 0 ? w / std::sqrt(a * b) : 0.; };
        const double fits = alike(all), without = anyVoice ? alike(bare) : 0, most = std::max(fits, without); if (most <= best) continue; const bool noVoice = without > fits + .005;
        // how much of every other stem is in it: the shares that together come nearest to it
        std::vector<size_t> others; for (size_t j : in) if (j != i && !(noVoice && voice(j))) others.push_back(j); const size_t m = others.size(); if (m < 2) continue; std::vector<double> A(m * m), B(m), E(m);
        for (size_t s = 0; s < spots.size(); s++) {
            stopIf(control); const auto from = (int64_t) (spots[s] * rate / kFrames) - half / 2 + (int64_t) at; std::vector<Both> o; for (size_t j : others) { o.push_back(empty(h)); Reader { *st[j].audio, shift[j], {} }.read(from, half, o.back()[0].data(), o.back()[1].data()); }
            for (size_t a = 0; a < m; a++) for (int c = 0; c < 2; c++) { double w = 0; for (size_t t = 0; t < h; t++) w += o[a][c][t] * mine[s][c][t]; B[a] += w; for (size_t b = a; b < m; b++) { double v = 0; for (size_t t = 0; t < h; t += 2) v += o[a][c][t] * o[b][c][t]; A[a * m + b] += v * 2; } }
        }
        double total = 0; for (size_t a = 0; a < m; a++) { E[a] = A[a * m + a]; total += E[a]; for (size_t b = 0; b < a; b++) A[a * m + b] = A[b * m + a]; } if (total <= 0) continue; for (size_t a = 0; a < m; a++) A[a * m + a] += E[a] * .01 + total * 1e-6;
        for (size_t a = 0; a < m; a++) for (size_t r = a + 1; r < m; r++) { const double g = A[r * m + a] / A[a * m + a]; for (size_t b = a; b < m; b++) A[r * m + b] -= g * A[a * m + b]; B[r] -= g * B[a]; } for (size_t a = m; a-- > 0;) { for (size_t b = a + 1; b < m; b++) B[a] -= A[a * m + b] * B[b]; B[a] /= A[a * m + a]; }
        const double top = *std::max_element(B.begin(), B.end()); double held = 0; int parts = 0, audible = 0; for (size_t a = 0; a < m; a++) { const bool in = B[a] > top * .2, heard = E[a] > total * .003; if (in) held += E[a]; audible += heard; parts += in && heard; }
        if (held > total * .85 && parts > 1 && parts * 3 >= audible * 2) { best = most; found = (int) i; band = noVoice; }
    }
    return { found, band };
}

} // namespace

Findings listen(const EarTask& task, BuildControl* control) {
    Findings out; out.found = task.find; const double rate = task.rate; auto st = task.stems; auto mixed = task.original; if (st.empty() || task.seconds < 2) return out; std::vector<Heard> heard(st.size()); Heard original;
    const auto pitched = [](Role r) { return r != Role::drums && r != Role::percussion && r != Role::effects; }; std::atomic<size_t> done { 0 };
    together(st.size() + (task.original ? 1 : 0), [&](size_t i) { if (i < st.size()) { if (st[i].audio) heard[i] = hear(st[i], rate, task.seconds, st[i].counts && pitched(st[i].role), control); } else { EarStem o; o.audio = task.original; original = hear(o, rate, task.seconds, false, control); } if (control) control->percent = (int) (70 * ++done / (st.size() + 1)); });

    // everything together. A stem that is much quieter than the others weighs less.
    Whole w; const size_t frames = (size_t) (task.seconds * kFrames) + 1, tones = (size_t) (task.seconds * kTones) + 1; w.level.assign(frames, 0); w.drumLow = w.drumHigh = w.bassRise = w.level; w.colour.assign(frames, {}); w.tones.assign(tones, {}); w.bass = w.tones; std::vector<float> pulse(frames, 0); double top = 1e-12; bool drums = false, bass = false; for (size_t i = 0; i < st.size(); i++) if (st[i].counts) { top = std::max(top, heard[i].loud); if (heard[i].loud > 0) { drums = drums || st[i].role == Role::drums; bass = bass || st[i].role == Role::bass; } }
    for (size_t i = 0; i < st.size(); i++) if (st[i].counts && heard[i].loud > top * 1e-6) {
        const auto& h = heard[i]; const Role r = st[i].role; const double weight = std::pow(h.loud / top, .2) * (r == Role::drums ? 1 : r == Role::percussion ? .6 : r == Role::bass ? .5 : r == Role::voice || r == Role::backing || r == Role::effects ? .12 : .35); const float big = std::max(1e-6f, share(h.rise, .985));
        for (size_t t = 0; t < std::min(frames, h.level.size()); t++) { pulse[t] += (float) weight * std::min(1.5f, h.rise[t] / big); w.level[t] += h.level[t]; for (size_t k = 0; k < 4; k++) w.colour[t][k] += h.colour[t][k]; if (drums ? r == Role::drums : true) { w.drumLow[t] += h.low[t]; w.drumHigh[t] += h.high[t]; } if (bass ? r == Role::bass : true) w.bassRise[t] += h.low[t]; }
        const double tone = std::pow(h.loud / top, .25) * (r == Role::voice || r == Role::backing ? .6 : r == Role::other ? 1 : 1); for (size_t t = 0; t < std::min(tones, h.tones.size()); t++) for (size_t k = 0; k < 12; k++) { w.tones[t][k] += (float) tone * h.tones[t][k]; if (r == Role::bass || !bass) w.bass[t][k] += h.bass[t][k] + (r == Role::bass ? .3f * h.tones[t][k] : 0); }
    }
    stopIf(control); out.timing = task.timing; out.sureOfSpeed = true;
    if (task.find & Song::findSpeed) {
        const Pulse p = findBeats(evenOut(pulse, 25, 500), control); const Bars b = findBars(p.beats, w); std::vector<double> beats = p.beats; for (auto& x : beats) x = std::max(0., x - kLead); const Timing t = timingFromBeats(beats, b.first, b.per); out.sureOfSpeed = p.clear > .12 && beats.size() > 24; if (beats.size() > 24) out.timing = t;
    }
    if (control) control->percent = 80; if (task.find & Song::findKey) findKey(w, out.key, out.keyLead); if (task.find & Song::findSections) out.sections = findSections(task, heard, w, out.timing);
    if (!(task.find & Song::findPlaces)) return out;

    std::vector<Findings::Place> places(st.size()); std::vector<int64_t> shift; for (auto& s : st) shift.push_back(s.shift);
    // A finished song among the stems would spoil every comparison. It is told, and the stems are compared with it instead.
    if (const auto [k, band] = wholeAmong(st, shift, heard, w.level, top * 1e-6, rate, control); k >= 0) {
        auto& s = st[(size_t) k]; const auto& h = heard[(size_t) k]; out.whole = s.part; out.band = band; s.counts = false; for (size_t t = 0; t < std::min(frames, h.level.size()); t++) w.level[t] = std::max(0.f, w.level[t] - h.level[t]);
        top = 1e-12; for (size_t i = 0; i < st.size(); i++) if (st[i].counts) top = std::max(top, heard[i].loud); if (!mixed && !band) { mixed = s.audio; original = h; }
    }
    if (mixed) {
        out.compared = true; together(st.size(), [&](size_t i) { if (st[i].audio && heard[i].loud > top * 1e-6) { const Lag l = lagOf(st[i], *mixed, heard[i], original.rise, rate, control); places[i] = { st[i].part, l.late, l.sure > 12 ? std::min(1., l.sure / 40) : 0 }; } });
        for (size_t i = 0; i < st.size(); i++) { if (!places[i].part) continue; if (places[i].sure <= 0) out.unclear++; else shift[i] -= places[i].late; }
        // Only what really brings a stem closer to the original counts. This settles doubts of a sample or two.
        std::vector<size_t> doubt; for (size_t i = 0; i < st.size(); i++) if (places[i].part && places[i].late && places[i].sure > 0) doubt.push_back(i); std::stable_sort(doubt.begin(), doubt.end(), [&](size_t p, size_t q) { return std::abs(places[p].late) < std::abs(places[q].late); });
        for (size_t i : doubt) { stopIf(control); if (closer(st, i, shift, st[i].shift, *mixed, heard[i], rate)) out.places.push_back(places[i]); else shift[i] = st[i].shift; }
        std::stable_sort(out.places.begin(), out.places.end(), [&](auto& p, auto& q) { const auto at = [&](int part) { for (size_t i = 0; i < st.size(); i++) if (st[i].part == part) return i; return st.size(); }; return at(p.part) < at(q.part); });
        // what the stems leave out
        const int block = 1 << 14; const auto blocks = (int64_t) std::ceil(task.seconds * rate / block); std::vector<double> eo((size_t) blocks), er((size_t) blocks), os((size_t) blocks), ss((size_t) blocks); std::vector<Reader> in; for (size_t i = 0; i < st.size(); i++) if (st[i].counts && st[i].audio) in.push_back({ *st[i].audio, shift[i], {} }); Reader mix { *mixed, 0, {} }; std::vector<float> a((size_t) block), b((size_t) block), c((size_t) block), d((size_t) block), x((size_t) block), y((size_t) block);
        for (int64_t k = 0; k < blocks; k++) { if (k % 16 == 0) stopIf(control); mix.read(k * block, block, a.data(), b.data()); std::fill(c.begin(), c.end(), 0.f); std::fill(d.begin(), d.end(), 0.f); for (auto& r : in) { r.read(k * block, block, x.data(), y.data()); for (size_t i = 0; i < (size_t) block; i++) { c[i] += x[i]; d[i] += y[i]; } } for (size_t i = 0; i < (size_t) block; i++) { const float p = a[i] - c[i], q = b[i] - d[i]; eo[(size_t) k] += a[i] * a[i] + b[i] * b[i]; er[(size_t) k] += p * p + q * q; os[(size_t) k] += a[i] * c[i] + b[i] * d[i]; ss[(size_t) k] += c[i] * c[i] + d[i] * d[i]; } }
        const auto sum = [](auto& v) { return std::accumulate(v.begin(), v.end(), 0.); }; const double O = sum(eo), S = sum(ss), X = sum(os); double R = sum(er); if (O > 0) { const double g = S > 0 ? X / S : 1; if (g > 0 && std::abs(20 * std::log10(g)) > .2 && O - g * X < R * .7) { out.gain = 20 * std::log10(g); for (size_t k = 0; k < er.size(); k++) er[k] = std::max(0., eo[k] - 2 * g * os[k] + g * g * ss[k]); R = sum(er); } out.missing = 10 * std::log10(R / O + 1e-10);
            const double usual = O / (double) blocks; const int join = std::max(1, (int) (4 * rate / block)); std::vector<Findings::Gap> gaps; for (int64_t k = 0; k < blocks; k += join) { double e = 0; int64_t m = std::min<int64_t>(blocks, k + join); for (int64_t i = k; i < m; i++) e += er[(size_t) i]; const double l = 10 * std::log10(e / (double) (m - k) / usual + 1e-10); if (l < std::max(-30., out.missing + 4)) continue; const double from = (double) (k * block) / rate, to = std::min(task.seconds, (double) (m * block) / rate); if (!gaps.empty() && std::abs(gaps.back().to - from) < .01) { gaps.back().to = to; gaps.back().level = std::max(gaps.back().level, l); } else gaps.push_back({ from, to, l }); } std::sort(gaps.begin(), gaps.end(), [](auto& p, auto& q) { return p.level > q.level; }); if (gaps.size() > 4) gaps.resize(4); out.gaps = gaps; }
    } else { double first = 1e18; bool all = true; for (auto& s : st) { all = all && s.fileStart >= 0; first = std::min(first, s.fileStart); } if (all) for (auto& s : st) if (const auto late = (int64_t) std::llround((first - s.fileStart) * rate) - s.shift; s.fileStart - first < 3600 && std::abs(late) > 0 && s.fileStart != first) out.places.push_back({ s.part, late, 1 }); }
    if (control) control->percent = 95;

    for (size_t i = 0; i < st.size(); i++) for (size_t k = i + 1; k < st.size(); k++) if (st[i].counts && st[k].counts && st[i].role == st[k].role && heard[i].loud > top * 1e-6 && heard[k].loud > top * 1e-6) {
        const size_t t = (size_t) (std::max_element(heard[i].level.begin(), heard[i].level.end()) - heard[i].level.begin()); const int n = (int) (rate * 2); std::vector<float> a((size_t) n), b((size_t) n), c((size_t) n), d((size_t) n); Reader x { *st[i].audio, shift[i], {} }, y { *st[k].audio, shift[k], {} }; double p = 0, q = 0, r = 0; for (int go : { 0, -8, 8, 20 }) { const auto from = (int64_t) (((double) t / kFrames + go - 1) * rate); x.read(from, n, a.data(), b.data()); y.read(from, n, c.data(), d.data()); for (size_t j = 0; j < (size_t) n; j++) { p += a[j] * c[j] + b[j] * d[j]; q += a[j] * a[j] + b[j] * b[j]; r += c[j] * c[j] + d[j] * d[j]; } } if (p > .85 * std::sqrt(q * r)) out.twins.push_back({ st[i].part, st[k].part }); }
    // faint sound of the other parts where a stem should be quiet. A second stem with the same sound is not one of the others.
    for (size_t i = 0; i < st.size(); i++) if (st[i].counts && heard[i].loud > top * 1e-6) { const auto& h = heard[i]; std::vector<float> quiet, u, v; std::vector<int> where; for (size_t t = 0; t < h.level.size(); t++) { const float rest = w.level[t] - h.level[t]; if (h.level[t] < h.loud * 3e-3 && h.level[t] > h.loud * 1e-8 && rest > top * .02) { quiet.push_back(h.level[t]); where.push_back((int) t); u.push_back(std::log(h.level[t])); v.push_back(std::log(rest)); } } if (quiet.size() < 400) continue; double mu = 0, mv = 0, a = 0, b = 0, c = 0; for (size_t t = 0; t < u.size(); t++) { mu += u[t]; mv += v[t]; } mu /= (double) u.size(); mv /= (double) u.size(); for (size_t t = 0; t < u.size(); t++) { a += (u[t] - mu) * (v[t] - mv); b += (u[t] - mu) * (u[t] - mu); c += (v[t] - mv) * (v[t] - mv); } if (a / std::sqrt(b * c + 1e-12) > .35 && overheard(st, i, shift, where, out.twins, rate) > .2) out.leaks.push_back({ st[i].part, 10 * std::log10(share(quiet, .5) / h.loud) }); }
    if (control) control->percent = 100; return out;
}

void takeIn(Song& s, const Findings& f) {
    const int now = s.toFind & f.found;
    if (now & Song::findSpeed) { s.moveBars(f.timing); s.guessedSpeed = true; }
    if (now & Song::findKey) { if (f.key.known()) { s.key = f.key; s.guessedKey = true; } }
    if ((now & Song::findSections) && !f.sections.empty()) {
        s.sections.clear(); for (auto& x : f.sections) { const int b = f.timing == s.timing || x.bar <= 0 ? x.bar : s.nearestBar(f.timing.secondsOfBar(x.bar)); if (s.sections.empty() || b > s.sections.back().bar) s.sections.push_back({ b, x.name }); }
        s.guessedSections = true;
    }
    s.toFind &= ~f.found;
}

std::string missingInWords(double m) { return m < -45 ? "nothing that can be heard" : m < -32 ? "almost nothing" : m < -22 ? "a little" : m < -14 ? "a noticeable part" : "a large part"; }

std::string describe(const Song& s, const Findings& f) {
    std::string t; const auto number = [](double v, int digits) { char b[32]; std::snprintf(b, sizeof b, "%.*f", std::abs(v - std::round(v)) < .005 ? 0 : digits, v); return std::string(b); };
    if (f.found & Song::findSpeed) {
        t += "Worked out from the sound: " + std::string(s.timing.steady() ? "" : "about ") + number(s.timing.feltSpeed(), s.timing.steady() ? 2 : 0) + " beats a minute" + (s.timing.steady() ? "" : ", drifting a little") + ", " + std::to_string(s.timing.at(0).beats) + "/" + std::to_string(s.timing.at(0).unit);
        if ((f.found & Song::findKey) && s.key.known()) t += ", " + s.key.name(); if ((f.found & Song::findSections) && !s.sections.empty()) t += ", " + std::to_string(s.sections.size()) + " sections";
        t += f.sureOfSpeed ? ". Please check it with the click." : ". The speed is hard to hear in this song, so please check it with the click.";
    } else if ((f.found & Song::findKey) && s.key.known()) t += "Worked out from the sound: " + s.key.name() + ".";
    else if ((f.found & Song::findSections) && !s.sections.empty()) t += "Worked out from the sound: " + std::to_string(s.sections.size()) + " sections.";
    if (f.whole && !f.band) { const Part* p = s.find(f.whole); t += (t.empty() ? "" : " ") + std::string("\xe2\x80\x9c") + (p ? p->name : "One stem") + "\xe2\x80\x9d sounds like the finished song, so everything plays twice. Open \xe2\x80\x9c" "Compare with the original mix\xe2\x80\x9d to use it as the original mix."; }
    else if (f.whole) { const Part* p = s.find(f.whole); t += (t.empty() ? "" : " ") + std::string("\xe2\x80\x9c") + (p ? p->name : "One stem") + "\xe2\x80\x9d sounds like the whole band in one file, so the band plays twice. Open \xe2\x80\x9c" "Compare with the original mix\xe2\x80\x9d to put that right."; }
    else if (!f.places.empty()) t += (t.empty() ? "" : " ") + std::to_string(f.places.size()) + (f.places.size() == 1 ? " stem does" : " stems do") + " not line up with the original mix. Open \xe2\x80\x9c" "Compare with the original mix\xe2\x80\x9d to put that right.";
    else if (f.compared && f.missing > -32) t += (t.empty() ? "" : " ") + std::string("Added together, the stems leave out ") + missingInWords(f.missing) + " of the original mix. \xe2\x80\x9c" "Compare with the original mix\xe2\x80\x9d shows where.";
    return t;
}

} // namespace wb
