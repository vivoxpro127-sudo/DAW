#include "Loops.h"
#include "DrumFinder.h"
#include "Fourier.h"
#include "NoteModel.h"

#include <numeric>
#include <random>

namespace wb {
namespace {

using Row = std::vector<float>;
inline float dot(const float* a, const float* b, int n) { float s[8] = {}; int i = 0; for (; i + 8 <= n; i += 8) for (int k = 0; k < 8; k++) s[k] += a[i + k] * b[i + k]; float t = 0; for (; i < n; i++) t += a[i] * b[i]; for (float x : s) t += x; return t; }
inline void add(float* to, const float* a, float g, int n) { for (int i = 0; i < n; i++) to[i] += a[i] * g; }
double sumOf(const float* a, int n) { double s = 0; for (int i = 0; i < n; i++) s += a[i]; return s; }
float at(std::vector<float>& v, double part) { if (v.empty()) return 0; const auto k = (std::ptrdiff_t) clampTo(std::floor(part * (double) (v.size() - 1) + .5), 0, (double) v.size() - 1); std::nth_element(v.begin(), v.begin() + k, v.end()); return v[(size_t) k]; }        // the value below which this part of all lie
double shared(const float* a, const float* b, size_t n) { double lo = 0, hi = 0; for (size_t i = 0; i < n; i++) { lo += std::min(a[i], b[i]); hi += std::max(a[i], b[i]); } return hi > 0 ? lo / hi : 1; }
int sizeFor(double rate, int at44) { int n = at44; while (n * 44100. / at44 < rate * .72) n *= 2; return n; }
Row window(int n) { Row w((size_t) n); for (int i = 0; i < n; i++) w[(size_t) i] = (float) (.5 - .5 * fdlibm::cos(kTau * i / (n - 1))); return w; }
Row rootWindow(int n) { Row w((size_t) n); for (int i = 0; i < n; i++) w[(size_t) i] = (float) std::sqrt(.5 - .5 * fdlibm::cos(kTau * i / n)); return w; }

struct Stereo { Samples l, r; int64_t size() const { return (int64_t) l.size(); } };
struct Cancel { BuildControl* c; void operator()() const { if (c && c->cancelled) throw BuildCancelled(); } };

// ---------------------------------------------------------------- the picture

// Which strength belongs to which band. Drums: 56 bands, fine in time. Tones: one band for every key, and the tones that stand out on top.
struct Look {
    bool drums; double rate, frame; int q, N, pre, free, L, cutN, F, all; float scaleBands = 0, scaleTones = 0, share = 0;
    std::vector<std::pair<int, float>> parts; std::vector<int> begin;        // for each band: bins and weights
    std::vector<int> toneBin; std::vector<float> toneUp; Row win; Fourier<float> fourier;
    static constexpr int lowKey = 28, highKey = 124, lowTone = 36, highTone = 110, thirds = (highTone - lowTone + 1) * 3;

    Look(bool d, double r, double step) : drums(d), rate(r), q(std::max(2, (int) std::lround(step / (d ? .00647 : .0115)))), N(sizeFor(r, d ? 2048 : 4096)), win(window(N)), fourier(N) {
        frame = step / q; pre = d ? 3 : 2; free = std::max(6, (int) std::lround((d ? .1035 : .115) / frame)); L = (int) std::lround((d ? .5175 : 1.552) / frame) + pre; cutN = sizeFor(r, d ? 1024 : 2048); const double bin = r / N; begin.push_back(0);
        const auto band = [&](double a, double b, bool between) { int n = 0; for (int k = std::max(0, (int) std::ceil(a / bin)); k <= N / 2 && k * bin < b; k++) { parts.push_back({ k, 1.f }); n++; } if (n < (between ? 2 : 1)) { parts.resize(parts.size() - (size_t) n); const double mid = between ? std::sqrt(a * b) : (a + b) / 2; if (between) { const int j = std::min(N / 2 - 1, (int) (mid / bin)); const float up = (float) (mid / bin - j); parts.push_back({ j, 1 - up }); parts.push_back({ j + 1, up }); } else parts.push_back({ std::min(N / 2, (int) std::lround(mid / bin)), 1.f }); } begin.push_back((int) parts.size()); };
        if (d) { const auto e = edges(); for (size_t i = 0; i + 1 < e.size(); i++) band(e[i], e[i + 1], false); F = all = (int) e.size() - 1; }
        else {
            for (int k = lowKey; k <= highKey; k++) { const double hz = 440 * std::pow(2, (k - 69) / 12.); band(hz * std::pow(2, -1 / 24.), std::min(hz * std::pow(2, 1 / 24.), r / 2), true); } F = highKey - lowKey + 1; all = F + thirds / 3;
            for (int i = 0; i < thirds; i++) { const double p = 440 * std::pow(2, (lowTone - 69 + (i - 1) / 3.) / 12) / bin; toneBin.push_back((int) p); toneUp.push_back((float) (p - (int) p)); }
        }
    }
    std::vector<double> edges() const { std::vector<double> e; for (int i = 0; i < 12; i++) e.push_back(20 + 410 * i / 11.); const double top = std::min(17000., rate / 2.05); for (int i = 1; i < 46; i++) e.push_back(430 * std::pow(top / 430, i / 45.)); return e; }
    // Which band a fine frequency belongs to, between two of them
    double place(double hz) const {
        if (!drums) return clampTo(69 + 12 * std::log2(std::max(hz, 20.) / 440) - lowKey, 0, F - 1.001);
        const auto e = edges(); const auto mid = [&](int i) { return .5 * std::log(std::max(e[(size_t) i], 1.) * std::max(e[(size_t) i + 1], 1.)); }; const double x = std::log(std::max(hz, 15.)); if (x <= mid(0)) return 0; for (int i = 0; i + 1 < F; i++) if (x < mid(i + 1)) return i + (x - mid(i)) / (mid(i + 1) - mid(i)); return F - 1.001;
    }
    // strengths at these places of the song, one row each. The first time it also learns how loud the loudest is
    std::vector<float> draw(const Stereo& s, const std::vector<int64_t>& where, bool bandsOnly, const Cancel& check) const {
        const int width = bandsOnly ? F : F + (drums ? 0 : thirds / 3); std::vector<float> out(where.size() * (size_t) width); const size_t piece = 256;
        inPieces((where.size() + piece - 1) / piece, [&](size_t p) {
            check(); std::vector<float> re((size_t) N), im((size_t) N); Row a((size_t) N / 2 + 1), fine((size_t) (drums ? 1 : thirds)), smooth(fine.size());
            for (size_t i = p * piece; i < std::min(where.size(), (p + 1) * piece); i += 2) {
                for (int c = 0; c < 2; c++) { auto& to = c ? im : re; std::fill(to.begin(), to.end(), 0.f); if (i + (size_t) c >= where.size()) continue; const int64_t from = where[i + (size_t) c] - N / 2; for (int64_t k = std::max<int64_t>(0, -from); k < N && from + k < s.size(); k++) to[(size_t) k] = (s.l[(size_t) (from + k)] + s.r[(size_t) (from + k)]) * .5f * win[(size_t) k]; }
                fourier.forward(re.data(), im.data());
                for (int c = 0; c < 2 && i + (size_t) c < where.size(); c++) {
                    for (int k = 0; k <= N / 2; k++) { const auto u = (size_t) k, v = (size_t) ((N - k) % N); const float x = c ? im[u] + im[v] : re[u] + re[v], y = c ? re[v] - re[u] : im[u] - im[v]; a[u] = (x * x + y * y) * .25f; }
                    float* row = &out[(i + (size_t) c) * (size_t) width]; for (int b = 0; b < F; b++) { float t = 0; for (int k = begin[(size_t) b]; k < begin[(size_t) b + 1]; k++) t += a[(size_t) parts[(size_t) k].first] * parts[(size_t) k].second; row[b] = std::sqrt(t); } if (width == F) continue;
                    for (int k = 0; k < thirds; k++) { const auto j = (size_t) toneBin[(size_t) k]; fine[(size_t) k] = std::sqrt(a[j]) * (1 - toneUp[(size_t) k]) + std::sqrt(a[j + 1]) * toneUp[(size_t) k]; }
                    for (int k = 0; k < thirds; k++) { float t = 0; for (int j = -12; j <= 12; j++) { int m = k + j; if (m < 0) m = -m - 1; if (m >= thirds) m = 2 * thirds - 1 - m; t += fine[(size_t) m]; } smooth[(size_t) k] = std::max(0.f, fine[(size_t) k] - 1.5f * t / 25); }
                    for (int k = 0; k < thirds / 3; k++) row[F + k] = std::max({ smooth[(size_t) k * 3], smooth[(size_t) k * 3 + 1], smooth[(size_t) k * 3 + 2] });
                }
            }
        });
        return out;
    }
    void scale(std::vector<float>& v, int width, bool learn) {
        const size_t n = v.size() / (size_t) width; if (learn) { scaleBands = scaleTones = 1e-9f; for (size_t i = 0; i < n; i++) for (int b = 0; b < width; b++) { auto& m = b < F ? scaleBands : scaleTones; m = std::max(m, v[i * (size_t) width + (size_t) b]); } }
        inPieces(16, [&](size_t p) { for (size_t i = n * p / 16; i < n * (p + 1) / 16; i++) for (int b = 0; b < width; b++) { auto& x = v[i * (size_t) width + (size_t) b]; x = std::pow(x / (b < F ? scaleBands : scaleTones), .8f); } });
        if (width == F) return; if (learn) { double a = 0, b = 0; for (size_t i = 0; i < n; i++) { a += sumOf(&v[i * (size_t) width], F); b += sumOf(&v[i * (size_t) width + (size_t) F], width - F); } share = (float) (a / std::max(b, 1e-9)); } for (size_t i = 0; i < n; i++) for (int b = F; b < width; b++) v[i * (size_t) width + (size_t) b] *= share;
    }
};

// ---------------------------------------------------------------- sounds and where they play

// The picture is the sum of the sounds, each at its places and levels. Learning makes both fit better and better.
struct Net {
    int T, F, strong, L, N, K = 0, free; const std::vector<float>& V; std::vector<int> idx; std::vector<float> W, h; Cancel check;        // idx: for every place, the picture's row at every moment of a sound that starts there; T for none
    float* w(int k, int l) { return &W[((size_t) k * (size_t) L + (size_t) l) * (size_t) F]; } const float* w(int k, int l) const { return &W[((size_t) k * (size_t) L + (size_t) l) * (size_t) F]; }
    float& lev(int n, int k) { return h[(size_t) n * (size_t) K + (size_t) k]; } float lev(int n, int k) const { return h[(size_t) n * (size_t) K + (size_t) k]; }
    int row(int n, int l) const { return idx[(size_t) n * (size_t) L + (size_t) l]; }
    std::vector<float> model(float least = 0) const {
        const int pieces = 4; std::vector<std::vector<float>> part((size_t) pieces); inPieces((size_t) pieces, [&](size_t p) { check(); auto& M = part[p]; M.assign((size_t) (T + 1) * (size_t) F, 0.f); for (int n = N * (int) p / pieces; n < N * ((int) p + 1) / pieces; n++) for (int k = 0; k < K; k++) if (const float g = lev(n, k); g > least) for (int l = 0; l < L; l++) if (const int t = row(n, l); t < T) add(&M[(size_t) t * (size_t) F], w(k, l), g, F); });
        auto& M = part[0]; inPieces(8, [&](size_t p) { const size_t a = M.size() * p / 8, b = M.size() * (p + 1) / 8; for (int j = 1; j < pieces; j++) for (size_t i = a; i < b; i++) M[i] += part[(size_t) j][i]; }); M.resize((size_t) T * (size_t) F); return std::move(M);
    }
    std::vector<float> ratio() const { auto M = model(); inPieces(8, [&](size_t p) { for (size_t i = M.size() * p / 8; i < M.size() * (p + 1) / 8; i++) M[i] = V[i] / (M[i] + 1e-5f); }); M.resize(M.size() + (size_t) F, 0.f); return M; }
    double fit() const { const auto M = model(); return shared(M.data(), V.data(), M.size()); }
    double size(int k, int frames, int width) const { double s = 0; for (int l = 0; l < std::min(frames, L); l++) s += sumOf(w(k, l), width); return s; }
    double uses(int k) const { double s = 0; for (int n = 0; n < N; n++) s += lev(n, k); return s; }
    void step(float sparse, bool learn, float least = 0) {
        std::vector<float> each((size_t) K * (size_t) L), whole((size_t) K); for (int k = 0; k < K; k++) for (int l = 0; l < L; l++) whole[(size_t) k] += each[(size_t) k * (size_t) L + (size_t) l] = (float) sumOf(w(k, l), F);
        auto sorted = whole; const float extra = sparse * at(sorted, .5) + 1e-9f;
        { const auto Q = ratio(); inPieces(16, [&](size_t p) { check(); for (int n = N * (int) p / 16; n < N * ((int) p + 1) / 16; n++) for (int k = 0; k < K; k++) if (auto& g = lev(n, k); g > 0) { float up = 0, down = extra; for (int l = 0; l < L; l++) if (const int t = row(n, l); t < T) { up += dot(&Q[(size_t) t * (size_t) F], w(k, l), F); down += each[(size_t) k * (size_t) L + (size_t) l]; } g *= up / down; if (g < least) g = 0; } }); }
        if (!learn) return; const auto Q = ratio();
        inPieces((size_t) K, [&](size_t p) {
            check(); const int k = (int) p; std::vector<float> up((size_t) L * (size_t) F, 0.f), down((size_t) L, 1e-5f); for (int n = 0; n < N; n++) if (const float g = lev(n, k); g > 0) for (int l = 0; l < L; l++) if (const int t = row(n, l); t < T) { add(&up[(size_t) l * (size_t) F], &Q[(size_t) t * (size_t) F], g, F); down[(size_t) l] += g; }
            for (int l = 0; l < L; l++) for (int f = 0; f < F; f++) w(k, l)[f] *= up[(size_t) l * (size_t) F + (size_t) f] / down[(size_t) l]; fade(k);
            std::vector<float> v; for (int n = 0; n < N; n++) v.push_back(lev(n, k)); const auto j = (std::ptrdiff_t) std::min(N - 1, std::max(2, N / 300) - 1); std::nth_element(v.begin(), v.begin() + j, v.end(), std::greater<>()); const float edge = v[(size_t) j] * .3f; double s = 0; int c = 0; for (int n = 0; n < N; n++) if (lev(n, k) > edge) { s += lev(n, k); c++; }
            const float g = (float) std::max(1e-6, s / std::max(c, 1)); for (int n = 0; n < N; n++) lev(n, k) /= g; for (int l = 0; l < L; l++) for (int f = 0; f < F; f++) w(k, l)[f] *= g;
        });
    }
    void fade(int k) { for (int l = free; l < L; l++) for (int f = 0; f < F; f++) { const float m = std::max({ w(k, l - 1)[f], w(k, l - 2)[f], w(k, l - 3)[f] }) * 1.02f; if (w(k, l)[f] > m) w(k, l)[f] = m; } }        // after its first moments a sound may swell slowly, but nothing new may begin in it
    // Only what is loud enough, and a fair share of its moment, counts as a note
    void clearly(double share) {
        const auto M = model(); const int early = std::min(25, L); std::vector<double> e((size_t) K); for (int k = 0; k < K; k++) e[(size_t) k] = size(k, early, F); std::vector<float> each((size_t) T + 1, 0.f); for (int t = 0; t < T; t++) each[(size_t) t] = (float) sumOf(&M[(size_t) t * (size_t) F], F);
        std::vector<float> v; v.reserve(h.size()); for (int n = 0; n < N; n++) for (int k = 0; k < K; k++) v.push_back((float) (lev(n, k) * e[(size_t) k])); const double least = .02 * at(v, .995);
        std::vector<Mark> marks; for (int k = 0; k < K; k++) marks.push_back(mark(k, free)); for (int n = 0; n < N; n++) { double all = 1e-6; for (int l = 0; l < early; l++) all += each[(size_t) row(n, l)]; for (int k = 0; k < K; k++) { const float g = lev(n, k); const double x = g * e[(size_t) k]; if (g <= .2f || x <= least * .3) { lev(n, k) = 0; continue; } if (x / all > share) continue;
                // a small sound beside a big one still counts if it is well heard at its own pitch, and nothing else explains what is there
                double mine = 0, there = 1e-9, needed = 0; for (auto& [l, f] : marks[(size_t) k].at) if (const int t = row(n, l); t < T) { const size_t i = (size_t) t * (size_t) F + (size_t) f; const float own = g * w(k, l)[f]; mine += own; there += M[i]; needed += std::clamp(V[i] - (M[i] - own), 0.f, own); } if (mine < .15 * there || needed < .6 * mine) lev(n, k) = 0; } }
    }
    void keep(const std::vector<int>& which) { std::vector<float> w2, h2((size_t) N * which.size()); w2.reserve(which.size() * (size_t) L * (size_t) F); for (int k : which) w2.insert(w2.end(), w(k, 0), w(k, 0) + (size_t) L * (size_t) F); for (int n = 0; n < N; n++) for (size_t j = 0; j < which.size(); j++) h2[(size_t) n * which.size() + j] = lev(n, which[j]); W = std::move(w2); h = std::move(h2); K = (int) which.size(); }
    std::vector<int> order(const std::vector<double>& by) const { std::vector<int> o((size_t) K); std::iota(o.begin(), o.end(), 0); std::stable_sort(o.begin(), o.end(), [&](int a, int b) { return by[(size_t) a] > by[(size_t) b]; }); return o; }

    // ---- first guess: groups of alike beginnings ----
    void begin(int sounds, bool quiet, std::mt19937& random) {        // quiet: hi-hats are far quieter than kicks. If the loud places are few, the quiet ones count too
        const int span = free, D = span * F; std::vector<float> fresh((size_t) N * (size_t) D); std::vector<float> loud((size_t) N); const auto see = [&](int n, int l) { const int t = row(n, l); return t < T ? &V[(size_t) t * (size_t) F] : nullptr; };
        for (int n = 0; n < N; n++) { const float* b = see(n, 0); float* to = &fresh[(size_t) n * (size_t) D]; for (int l = 0; l < span; l++) if (const float* x = see(n, l + 1)) for (int f = 0; f < F; f++) to[l * F + f] = std::max(0.f, x[f] - (b ? b[f] * .9f : 0)); loud[(size_t) n] = std::sqrt(dot(to, to, D)); for (int i = 0; i < D; i++) to[i] /= loud[(size_t) n] + 1e-6f; }
        auto sorted = loud; const float top = at(sorted, .95); std::vector<int> g; for (float least : { .12f, .03f }) { g.clear(); for (int n = 0; n < N; n++) if (loud[(size_t) n] > least * top) g.push_back(n); if (!quiet || (int) g.size() >= 2 * sounds) break; } if (g.empty()) g.push_back(0); K = std::min(sounds, (int) g.size()); const auto G = g.size();
        std::vector<float> C((size_t) K * (size_t) D), away(G, 1.f), best; const auto shape = [&](size_t i) { return &fresh[(size_t) g[i] * (size_t) D]; }; const auto distance = [&](const float* c) { std::vector<float> d(G); inPieces(8, [&](size_t p) { for (size_t i = G * p / 8; i < G * (p + 1) / 8; i++) d[i] = 1 - dot(shape(i), c, D); }); return d; };
        for (int k = 0; k < K; k++) {       // each new one far from those there are, the best of a few tries
            size_t pick = 0; if (k == 0) { for (size_t i = 0; i < G; i++) if (loud[(size_t) g[i]] > loud[(size_t) g[pick]]) pick = i; best = distance(shape(pick)); }
            else { std::vector<double> p(G); double sum = 0; for (size_t i = 0; i < G; i++) { const double d = std::max(0.f, away[i]); p[i] = sum += d * d * std::sqrt(loud[(size_t) g[i]]); } double least2 = 1e300; for (int t = 0; t < 6; t++) { const double x = random() / 4294967296. * sum; const size_t i = std::min(G - 1, (size_t) (std::lower_bound(p.begin(), p.end(), x) - p.begin())); auto d = distance(shape(i)); double s = 0; for (size_t j = 0; j < G; j++) { d[j] = std::min(d[j], away[j]); const double y = std::max(0.f, d[j]); s += y * y * std::sqrt(loud[(size_t) g[j]]); } if (s < least2) { least2 = s; pick = i; best = d; } } }
            away = best; std::copy(shape(pick), shape(pick) + D, &C[(size_t) k * (size_t) D]);
        }
        std::vector<int> group(G); for (int round = 0; round < 12; round++) {
            check(); inPieces(8, [&](size_t p) { for (size_t i = G * p / 8; i < G * (p + 1) / 8; i++) { float m = -1; for (int k = 0; k < K; k++) if (const float d = dot(shape(i), &C[(size_t) k * (size_t) D], D); d > m) { m = d; group[i] = k; } } });
            inPieces((size_t) K, [&](size_t k) { std::vector<const float*> in; for (size_t i = 0; i < G; i++) if (group[i] == (int) k) in.push_back(shape(i)); if (in.empty()) return; float* c = &C[k * (size_t) D]; std::vector<float> v; for (int i = 0; i < D; i++) { v.clear(); for (auto* x : in) v.push_back(x[i]); c[i] = at(v, .5); } const float e = std::sqrt(dot(c, c, D)) + 1e-9f; for (int i = 0; i < D; i++) c[i] /= e; });
        }
        h.assign((size_t) N * (size_t) K, .02f); W.assign((size_t) K * (size_t) L * (size_t) F, 1e-5f); for (size_t i = 0; i < G; i++) lev(g[i], group[i]) = 1;
        inPieces((size_t) K, [&](size_t k) { std::vector<float> v; for (int l = 0; l < L; l++) for (int f = 0; f < F; f++) { v.clear(); for (size_t i = 0; i < G; i++) if (group[i] == (int) k) { const float *x = see(g[i], l), *b = see(g[i], 0); v.push_back(std::max(0.f, (x ? x[f] : 0) - (b ? b[f] * .5f : 0))); } w((int) k, l)[f] += at(v, .4); } });
    }
    // Sounds that ended up doing nothing get a new job: the largest group of alike things that nothing explains yet
    void revive(int most, std::mt19937& random) {
        std::vector<double> use((size_t) K); for (int k = 0; k < K; k++) use[(size_t) k] = uses(k) * size(k, L, F); std::vector<float> sorted(use.begin(), use.end()); const double least = .1 * at(sorted, .5); std::vector<int> dead; for (int k = 0; k < K; k++) { int c = 0; for (int n = 0; n < N; n++) c += lev(n, k) > .3f; if (use[(size_t) k] < least || c < 2) dead.push_back(k); }
        if ((int) dead.size() > most) dead.resize((size_t) most); if (dead.empty()) return; for (int k : dead) for (int n = 0; n < N; n++) lev(n, k) = 0;
        auto R = model(); for (size_t i = 0; i < R.size(); i++) R[i] = std::max(0.f, V[i] - R[i]); const int span = std::min(12, L - 1), D = span * F;
        for (int k : dead) {
            check(); std::vector<float> q((size_t) N * (size_t) D, 0.f), e((size_t) N); const auto see = [&](int n, int l) { const int t = row(n, l); return t < T ? &R[(size_t) t * (size_t) F] : nullptr; };
            inPieces(8, [&](size_t p) { for (int n = N * (int) p / 8; n < N * ((int) p + 1) / 8; n++) { float* to = &q[(size_t) n * (size_t) D]; const float* b = see(n, 0); for (int l = 0; l < span; l++) if (const float* x = see(n, l + 1)) for (int f = 0; f < F; f++) to[l * F + f] = std::max(0.f, x[f] - (b ? b[f] : 0)); e[(size_t) n] = std::sqrt(dot(to, to, D)); } });
            std::vector<int> g((size_t) N); std::iota(g.begin(), g.end(), 0); std::stable_sort(g.begin(), g.end(), [&](int a, int b) { return e[(size_t) a] > e[(size_t) b]; }); g.resize((size_t) std::min(N, std::max(30, N / 3))); double sum = 0; std::vector<double> p; for (int n : g) p.push_back(sum += e[(size_t) n]); if (sum < 1e-6) return;
            const auto near = [&](const std::vector<float>& c) { std::vector<float> a(g.size()); inPieces(8, [&](size_t pp) { for (size_t i = g.size() * pp / 8; i < g.size() * (pp + 1) / 8; i++) a[i] = dot(&q[(size_t) g[i] * (size_t) D], c.data(), D) / (e[(size_t) g[i]] + 1e-9f); }); return a; };
            double best = -1; std::vector<float> bestNear, bestC; for (int t = 0; t < 8; t++) {
                const size_t s = std::min(g.size() - 1, (size_t) (std::lower_bound(p.begin(), p.end(), random() / 4294967296. * sum) - p.begin())); std::vector<float> c(&q[(size_t) g[s] * (size_t) D], &q[(size_t) g[s] * (size_t) D] + D); { const float m = std::sqrt(dot(c.data(), c.data(), D)) + 1e-9f; for (auto& x : c) x /= m; }
                for (int r = 0; r < 4; r++) { auto a = near(c); auto o = a; std::sort(o.begin(), o.end(), std::greater<>()); const float edge = std::max(.55f, o[std::min<size_t>(o.size() - 1, 19)] * .8f); std::vector<float> d((size_t) D, 0.f); bool any = false; for (size_t i = 0; i < g.size(); i++) if (a[i] > edge) { add(d.data(), &q[(size_t) g[i] * (size_t) D], 1, D); any = true; } if (any) c = d; const float m = std::sqrt(dot(c.data(), c.data(), D)) + 1e-9f; for (auto& x : c) x /= m; }
                auto a = near(c); double v = 0; for (size_t i = 0; i < g.size(); i++) v += std::max(0.f, a[i] - .3f) * e[(size_t) g[i]]; if (v > best) { best = v; bestNear = a; bestC = c; }
            }
            auto o = bestNear; std::sort(o.begin(), o.end(), std::greater<>()); const float edge = std::max(.5f, o[std::min<size_t>(o.size() - 1, 5)]); std::vector<int> in; std::vector<float> levels; for (size_t i = 0; i < g.size(); i++) if (bestNear[i] >= edge) { in.push_back(g[i]); levels.push_back(dot(&q[(size_t) g[i] * (size_t) D], bestC.data(), D)); } if (in.empty()) in.push_back(g[0]); const float mid = levels.empty() ? 1 : at(levels, .5) + 1e-9f;
            std::vector<float> v; for (int l = 0; l < L; l++) for (int f = 0; f < F; f++) { v.clear(); for (int n : in) { const float* x = see(n, l); v.push_back(x ? x[f] : 0); } w(k, l)[f] = at(v, .4) + 1e-5f; }
            for (int n = 0; n < N; n++) { const float a = dot(&q[(size_t) n * (size_t) D], bestC.data(), D); lev(n, k) = a / (e[(size_t) n] + 1e-9f) > .35f ? std::min(2.f, a / mid) : .01f; }
            for (int n = 0; n < N; n++) if (lev(n, k) > .05f) for (int l = 0; l < L; l++) if (const int t = row(n, l); t < T) { float* r = &R[(size_t) t * (size_t) F]; const float* x = w(k, l); const float m = lev(n, k); for (int f = 0; f < F; f++) r[f] = std::max(0.f, r[f] - m * x[f]); }
        }
    }

    // ---- two sounds in one are taken apart, equal ones become one ----
    int split() {
        std::vector<double> big((size_t) K), use((size_t) K); for (int k = 0; k < K; k++) { big[(size_t) k] = size(k, 30, strong); use[(size_t) k] = big[(size_t) k] * uses(k); } const auto from = order(use), what = order(big); int done = 0; const int span = std::min(30, L);
        const auto silent = [&](int k) { for (int n = 0; n < N; n++) if (lev(n, k) > 0) return false; return true; };
        for (int a : from) for (int b : what) {
            if (a == b || big[(size_t) b] > .9 * big[(size_t) a] || silent(a) || silent(b)) continue; float top = 0; for (int l = 0; l < span; l++) for (int f = 0; f < strong; f++) top = std::max(top, w(b, l)[f]);
            std::vector<float> v; for (int l = 0; l < span; l++) for (int f = 0; f < strong; f++) if (w(b, l)[f] > .3f * top) v.push_back(w(a, l)[f] / w(b, l)[f]); if (v.size() < 5) continue; const float c = at(v, .22); if (c < .6f) continue;
            const float m = std::min(c * 1.15f, 1.2f); double left = 0; for (int l = 0; l < span; l++) for (int f = 0; f < strong; f++) left += std::max(0.f, w(a, l)[f] - m * w(b, l)[f]); if (left < .12 * big[(size_t) a]) continue;
            for (int l = 0; l < L; l++) for (int f = 0; f < F; f++) w(a, l)[f] = std::max(0.f, w(a, l)[f] - m * w(b, l)[f]) + 1e-6f; for (int n = 0; n < N; n++) lev(n, b) += lev(n, a) * m; big[(size_t) a] = left; done++; break;
        }
        return done;
    }
    void merge(double near) {
        std::vector<double> use((size_t) K); for (int k = 0; k < K; k++) use[(size_t) k] = size(k, 30, strong) * uses(k); std::vector<int> stay; const int span = std::min(40, L);
        for (int a : order(use)) {
            float top = 0; for (int n = 0; n < N; n++) top = std::max(top, lev(n, a)); if (top <= .2f) continue; bool gone = false;
            for (int b : stay) {
                double ab = 0, aa = 1e-12, bb = 1e-12; for (int l = 0; l < span; l++) { ab += dot(w(a, l), w(b, l), strong); aa += dot(w(a, l), w(a, l), strong); bb += dot(w(b, l), w(b, l), strong); } if (ab / std::sqrt(aa * bb) <= near) continue;
                const auto g = (float) (size(a, 30, strong) / size(b, 30, strong)); const double x = use[(size_t) a], y = use[(size_t) b]; for (int n = 0; n < N; n++) lev(n, b) += lev(n, a) * g; for (int l = 0; l < L; l++) for (int f = 0; f < F; f++) w(b, l)[f] = (float) ((w(b, l)[f] * y + w(a, l)[f] / g * x) / (x + y)); use[(size_t) b] += x; gone = true; break;
            }
            if (!gone) stay.push_back(a);
        }
        keep(stay);
    }
    void glue(double same) {        // what always plays together is one sound
        for (;;) {
            double best = 0; int a = 0, b = 0; std::vector<int> total((size_t) K); for (int k = 0; k < K; k++) for (int n = 0; n < N; n++) total[(size_t) k] += lev(n, k) > .2f;
            for (int i = 0; i < K; i++) for (int j = i + 1; j < K; j++) { int both = 0; for (int n = 0; n < N; n++) both += lev(n, i) > .2f && lev(n, j) > .2f; const double v = both / (double) std::max(1, total[(size_t) i] + total[(size_t) j] - both); if (v > best) { best = v; a = i; b = j; } }
            if (best < same) return; if (uses(a) * size(a, 30, strong) < uses(b) * size(b, 30, strong)) std::swap(a, b);
            std::vector<float> r; for (int n = 0; n < N; n++) if (lev(n, a) > .2f && lev(n, b) > .2f) r.push_back(lev(n, b) / lev(n, a)); const float g = at(r, .5); for (int l = 0; l < L; l++) for (int f = 0; f < F; f++) w(a, l)[f] += w(b, l)[f] * g; for (int n = 0; n < N; n++) if (lev(n, a) <= .2f) lev(n, a) = 0; std::vector<int> stay; for (int k = 0; k < K; k++) if (k != b) stay.push_back(k); keep(stay);
        }
    }
    void polish(double share) { for (int i = 0; i < 4; i++) step(.02f, true); clearly(share); for (int i = 0; i < 10; i++) step(.02f, true); drop(); }
    // The clearest moments and tones of a sound. How much of them is there, at a place, if it plays at this level?
    struct Mark { std::vector<std::pair<int, int>> at; double weight = 0; };
    Mark mark(int k, int span) const { Mark m; span = std::min(span, L); float top = 0; for (int l = 0; l < span; l++) for (int f = 0; f < F; f++) top = std::max(top, w(k, l)[f]); for (int l = 0; l < span; l++) for (int f = 0; f < F; f++) if (w(k, l)[f] > .25f * top) { m.at.push_back({ l, f }); m.weight += w(k, l)[f]; } return m; }
    double present(const std::vector<float>& of, int n, int k, float level, const Mark& m) const { double t = 0; for (auto& [l, f] : m.at) if (const int r = row(n, l); r < T) t += std::min(of[(size_t) r * (size_t) F + (size_t) f], level * w(k, l)[f]); return t / (level * m.weight + 1e-12); }
    // With the sounds known, places are open again where a sound might be: a note that was dropped early on, when its sound was not yet clear, gets another chance
    void lookAgain(double share, int span) {
        inPieces((size_t) K, [&](size_t k) { const Mark m = mark((int) k, span); for (int n = 0; n < N; n++) if (auto& g = lev(n, (int) k); g == 0 && present(V, n, (int) k, .6f, m) > .8) g = .1f; }); check();
        for (int i = 0; i < 14; i++) step(.05f, false, i < 4 ? 0 : .01f); clearly(share / 2); for (int i = 0; i < 6; i++) step(.02f, false); clearly(share); for (int i = 0; i < 8; i++) step(.02f, true); drop();
    }
    void drop() { for (auto& x : h) if (x < .12f) x = 0; }
};

// ---------------------------------------------------------------- blocks and their loops

struct Block { int bar = 0, bars = 0, loop = 0; std::vector<float> picture; };       // loop: in bars. As long as the block itself if nothing in it repeats, 0 if it is silent

// Things come in and go out at the start of a block. Where do the blocks start? Nearly always at bar 1, 9, 17…, but not if the song begins with a short pickup
int firstBlock(const std::vector<float>& V, int bars, size_t bar, const std::vector<double>& energy, double top) {
    std::array<double, 8> sum {}; std::array<int, 8> count {}; for (int b = 4; b + 4 <= bars; b++) { if (energy[(size_t) b] < .03 * top && energy[(size_t) b - 1] < .03 * top) continue; std::vector<float> x(bar, 0.f), y(bar, 0.f); for (int k = 0; k < 4; k++) { add(x.data(), &V[(size_t) (b - 4 + k) * bar], 1, (int) bar); add(y.data(), &V[(size_t) (b + k) * bar], 1, (int) bar); } sum[(size_t) b % 8] += 1 - shared(x.data(), y.data(), bar); count[(size_t) b % 8]++; }
    for (size_t i = 0; i < 8; i++) sum[i] /= std::max(1, count[i]); const auto best = (size_t) (std::max_element(sum.begin(), sum.end()) - sum.begin()); return count[best] >= 3 && sum[best] > sum[0] * 1.15 ? (int) best : 0;
}

std::vector<Block> blocksOf(const std::vector<float>& V, int bars, int frames, int F, int strong) {
    const size_t bar = (size_t) frames * (size_t) F; std::vector<double> energy((size_t) bars); for (int b = 0; b < bars; b++) for (int t = 0; t < frames; t++) energy[(size_t) b] += sumOf(&V[(size_t) b * bar + (size_t) t * (size_t) F], strong);
    std::vector<float> sorted(energy.begin(), energy.end()); const double top = at(sorted, .95); std::vector<Block> all; const int first = firstBlock(V, bars, bar, energy, top); if (first) all.push_back({ 0, first, 0, {} }); for (int b = first; b < bars; b += 8) all.push_back({ b, std::min(8, bars - b), 0, {} });
    inPieces(all.size(), [&](size_t i) {
        Block& o = all[i]; const int n = o.bars; double loudest = 0; for (int b = 0; b < n; b++) loudest = std::max(loudest, energy[(size_t) (o.bar + b)]); if (loudest < .03 * top) return; const auto see = [&](int b) { return &V[(size_t) (o.bar + b) * bar]; };
        const auto middle = [&](const std::vector<int>& from, std::vector<float>& to) { to.resize(bar); std::vector<float> v(from.size()); const size_t m = from.size(); for (size_t x = 0; x < bar; x++) { for (size_t k = 0; k < m; k++) { const float y = see(from[k])[x]; size_t j = k; for (; j > 0 && v[j - 1] > y; j--) v[j] = v[j - 1]; v[j] = y; } to[x] = m % 2 ? v[m / 2] : (v[m / 2 - 1] + v[m / 2]) * .5f; } };
        std::array<double, 3> score {}; std::vector<float> guess; for (int j = 0; j < 3; j++) { const int p = 1 << j; double s = 0; int c = 0; for (int b = 0; b < n; b++) { std::vector<int> others; for (int k = b % p; k < n; k += p) if (k != b) others.push_back(k); if (others.empty()) continue; middle(others, guess); s += shared(see(b), guess.data(), bar); c++; } score[(size_t) j] = c ? s / c : 0; }
        const double best = *std::max_element(score.begin(), score.end()); if (best < .5 || n < 8) { o.loop = n; o.picture.assign(see(0), see(0) + bar * (size_t) n); return; }
        for (int j = 0; j < 3 && !o.loop; j++) if (score[(size_t) j] >= best - .015) o.loop = 1 << j; for (int b = 0; b < o.loop; b++) { std::vector<int> from; for (int k = b; k < n; k += o.loop) from.push_back(k); middle(from, guess); o.picture.insert(o.picture.end(), guess.begin(), guess.end()); }
    });
    return all;
}

// ---------------------------------------------------------------- back to sound

// The sound with every band made louder or softer. gain: for every bin
void shape(Stereo& s, const std::vector<float>& gain, const Fourier<float>& fourier, const Row& w) {
    const int N = (int) w.size(); Stereo o { Samples(s.l.size(), 0.f), Samples(s.l.size(), 0.f) }; std::vector<float> re((size_t) N), im((size_t) N); const float even = 1 / (2.f * (float) N);
    for (int64_t a = -N + N / 4; a < s.size(); a += N / 4) {
        for (int i = 0; i < N; i++) { const int64_t k = a + i; const bool in = k >= 0 && k < s.size(); re[(size_t) i] = in ? s.l[(size_t) k] * w[(size_t) i] : 0; im[(size_t) i] = in ? s.r[(size_t) k] * w[(size_t) i] : 0; }
        fourier.forward(re.data(), im.data()); for (int k = 0; k <= N / 2; k++) { const float g = gain[(size_t) k]; re[(size_t) k] *= g; im[(size_t) k] *= g; if (k && k < N / 2) { re[(size_t) (N - k)] *= g; im[(size_t) (N - k)] *= g; } } fourier.backward(re.data(), im.data());
        for (int i = 0; i < N; i++) if (const int64_t k = a + i; k >= 0 && k < s.size()) { o.l[(size_t) k] += re[(size_t) i] * w[(size_t) i] * even; o.r[(size_t) k] += im[(size_t) i] * w[(size_t) i] * even; }
    }
    s = std::move(o);
}

struct Player {     // every note's sound, added up
    const std::vector<int64_t>& where; int q; int64_t lead;
    void add(Stereo& to, const Stereo& s, int step, float g) const { const int64_t p = where[(size_t) step * (size_t) q] - lead; for (int64_t i = std::max<int64_t>(0, -p); i < s.size() && p + i < to.size(); i++) { to.l[(size_t) (p + i)] += s.l[(size_t) i] * g; to.r[(size_t) (p + i)] += s.r[(size_t) i] * g; } }
};

// ---------------------------------------------------------------- what is it?

// The keys a sound is heard at, the clearest first: the ones whose overtones stand out the most. clear: it has a pitch at all
std::pair<std::vector<int>, bool> keysOf(const Net& net, int k) {
    const int low = Look::lowKey, n = net.strong; std::vector<double> m((size_t) n, 0.); std::vector<double> loud; double top = 0; for (int l = 0; l < net.L; l++) { loud.push_back(sumOf(net.w(k, l), n)); top = std::max(top, loud.back()); } int last = 7; for (int l = 0; l < net.L; l++) if (loud[(size_t) l] > .2 * top) last = std::max(last, l);
    for (int l = 1; l <= std::min(last, net.L - 1); l++) for (int f = 0; f < n; f++) m[(size_t) f] += net.w(k, l)[f]; const double most = *std::max_element(m.begin(), m.end()) + 1e-9; std::vector<double> s((size_t) n), out; for (int f = 0; f < n; f++) { double around = 0; for (int j = -6; j <= 6; j++) around += m[(size_t) std::clamp(f + j, 0, n - 1)] / 13; s[(size_t) f] = std::max(0., m[(size_t) f] - around) / most; }
    constexpr std::array<std::pair<int, double>, 6> tones { { { 0, 1 }, { 12, .8 }, { 19, .6 }, { 24, .5 }, { 28, .4 }, { 31, .3 } } }; double sum = 1e-9, square = 0; for (double x : s) { sum += x; square += x * x; } const bool clear = square / (sum * sum) * n > 5; std::vector<int> keys; double first = 0; for (int round = 0; round < 5; round++) {
        double best = -1; int key = 0; for (int i = 0; i < n - 12; i++) { double v = 0; for (auto& [up, g] : tones) if (i + up < n) v += s[(size_t) (i + up)] * g; if (s[(size_t) i] <= (round ? .25 : .12)) v *= round ? 0 : .55; if (v > best) { best = v; key = i; } }
        if (round == 0) first = best; else if (best < .45 * first || !clear) break; keys.push_back(low + key); for (auto& [up, g] : tones) for (int j = -1; j <= 1; j++) if (key + up + j >= 0 && key + up + j < n) s[(size_t) (key + up + j)] *= j ? .5 : .1;       // what belongs to this tone cannot be another one
    }
    return { keys, clear };
}

// Which drum each sound is: the network that knows drums listens to every one of them by itself
std::vector<Drum> kindsOf(const std::vector<Stereo>& sounds, double rate, BuildControl* control) {
    std::vector<Drum> out(sounds.size(), Drum::tom); if (sounds.empty()) return out; const double apart = .8; PartAudio a; a.rate = rate; a.left.assign((size_t) ((double) sounds.size() * apart * rate + rate), 0.f); a.right = a.left; const auto begin = [&](size_t i) { return .4 + (double) i * apart; };
    std::vector<double> low(sounds.size()), high(sounds.size()), half(sounds.size()); for (size_t i = 0; i < sounds.size(); i++) {
        const auto& s = sounds[i]; if (!s.size()) continue; float top = 1e-9f; for (float x : s.l) top = std::max(top, std::abs(x)); for (float x : s.r) top = std::max(top, std::abs(x)); const auto from = (size_t) (begin(i) * rate); for (int64_t k = 0; k < std::min<int64_t>(s.size(), (int64_t) (.7 * rate)); k++) { a.left[from + (size_t) k] = s.l[(size_t) k] / top * .7f; a.right[from + (size_t) k] = s.r[(size_t) k] / top * .7f; }
        // how much of it lies low and high, and how soon it is gone
        const int N = sizeFor(rate, 8192); const Fourier<float> f(N); std::vector<float> re((size_t) N, 0.f), im((size_t) N, 0.f); for (int64_t k = 0; k < std::min<int64_t>(N, s.size()); k++) re[(size_t) k] = s.l[(size_t) k] + s.r[(size_t) k]; f.forward(re.data(), im.data()); double all = 1e-20; for (int k = 1; k < N / 2; k++) { const double e = (double) re[(size_t) k] * re[(size_t) k] + (double) im[(size_t) k] * im[(size_t) k], hz = k * rate / N; all += e; if (hz < 160) low[i] += e; if (hz > 4000) high[i] += e; } low[i] /= all; high[i] /= all;
        double e = 1e-20, t = 0; for (int64_t k = 0; k < s.size(); k++) e += (double) s.l[(size_t) k] * s.l[(size_t) k] + (double) s.r[(size_t) k] * s.r[(size_t) k]; for (int64_t k = 0; k < s.size(); k++) { t += (double) s.l[(size_t) k] * s.l[(size_t) k] + (double) s.r[(size_t) k] * s.r[(size_t) k]; if (t > .8 * e) { half[i] = (double) k / rate; break; } }
    }
    const auto heard = hearDrums(drawDrums(a, 0, (double) a.left.size() / rate, control), control);
    for (size_t i = 0; i < sounds.size(); i++) {
        if (low[i] > .5) { out[i] = Drum::kick; continue; } const int from = (int) std::floor(begin(i) * kDrumPicturesPerSecond); double best = -1; for (int t = std::max(0, from - 2); t < std::min(heard.count, from + 8); t++) for (int k = 0; k < kDrumKinds; k++) { const Drum d = drumKinds[(size_t) k]; if (d == Drum::kick && low[i] < .2) continue; if ((d == Drum::hat || d == Drum::openHat || d == Drum::ride || d == Drum::crash) && high[i] < .25) continue; if (heard.at(t)[k] > best) { best = heard.at(t)[k]; out[i] = d; } }
        if (out[i] == Drum::hat && half[i] > .14) out[i] = Drum::openHat; if (best < .1) out[i] = high[i] > .5 ? (half[i] > .14 ? Drum::openHat : Drum::shaker) : low[i] > .2 ? Drum::tom : Drum::rim;
    }
    return out;
}
} // namespace

// ---------------------------------------------------------------- likeness

double momentsPerSecond(double rate) { return rate / (sizeFor(rate, 2048) / 4); }

Likeness pictureOf(const float* l, const float* r, int64_t length, double rate, BuildControl* control) {
    const Cancel check { control }; const int N = sizeFor(rate, 2048), H = N / 4; const double bin = rate / N; std::vector<double> e; for (double x = 30; x < 400; x += 43) e.push_back(x); for (int i = 0; i < 56; i++) e.push_back(400 * std::pow(40, i / 55.)); Likeness p; p.bands = (int) e.size() - 1; std::vector<std::pair<int, int>> bins; for (int i = 0; i < p.bands; i++) { int a = (int) std::ceil(e[(size_t) i] / bin), b = (int) std::ceil(e[(size_t) i + 1] / bin); if (b <= a) { a = (int) std::lround((e[(size_t) i] + e[(size_t) i + 1]) / 2 / bin); b = a + 1; } bins.push_back({ std::min(a, N / 2), std::min(b, N / 2 + 1) }); }
    const int count = (int) std::max<int64_t>(0, (length - N) / H); p.level.assign((size_t) count * (size_t) p.bands, 0.f); const Fourier<float> fourier(N); const Row w = window(N); const int piece = 256;
    inPieces((size_t) ((count + piece - 1) / piece), [&](size_t j) {
        check(); std::vector<float> re((size_t) N), im((size_t) N);
        for (int t = (int) j * piece; t < std::min(count, ((int) j + 1) * piece); t += 2) {
            for (int c = 0; c < 2; c++) for (int i = 0; i < N; i++) { const int64_t k = (int64_t) (t + c) * H + i; (c ? im : re)[(size_t) i] = k < length ? (l[k] + r[k]) * .5f * w[(size_t) i] : 0; } fourier.forward(re.data(), im.data());
            for (int c = 0; c < 2 && t + c < count; c++) for (int b = 0; b < p.bands; b++) { float s = 0; for (int k = bins[(size_t) b].first; k < bins[(size_t) b].second; k++) { const auto u = (size_t) k, v = (size_t) ((N - k) % N); const float x = c ? im[u] + im[v] : re[u] + re[v], y = c ? re[v] - re[u] : im[u] - im[v]; s += (x * x + y * y) * .25f; } p.level[(size_t) (t + c) * (size_t) p.bands + (size_t) b] = std::pow(s, .3f); }
        }
    });
    return p;
}

static Stereo wholeOf(const PartAudio& a, int64_t shift, double seconds) {
    const auto n = (int64_t) std::ceil(seconds * a.rate); Stereo s { Samples((size_t) n, 0.f), Samples((size_t) n, 0.f) }; std::vector<float> room(1 << 16); const int64_t from = std::max<int64_t>(0, -shift), to = std::min(a.length(), n - shift);
    for (int64_t p = from; p < to; p += (int64_t) room.size()) { const int k = (int) std::min<int64_t>((int64_t) room.size(), to - p); for (int c = 0; c < 2; c++) { const float* x = a.read(a.oneChannel() ? 0 : c, p, k, room.data()); std::copy(x, x + k, (c ? s.r : s.l).begin() + (std::ptrdiff_t) (p + shift)); } } return s;
}
Likeness pictureOf(const PartAudio& a, int64_t shift, double seconds, BuildControl* control) { const Stereo s = wholeOf(a, shift, seconds); return pictureOf(s.l.data(), s.r.data(), s.size(), a.rate, control); }
double alike(const Likeness& a, const Likeness& b, int later) { const int n = std::min(a.count(), b.count() - later); return n <= 0 || a.bands != b.bands ? 0 : shared(a.level.data(), &b.level[(size_t) later * (size_t) b.bands], (size_t) n * (size_t) a.bands); }

// ---------------------------------------------------------------- the whole way

bool canLoop(const Timing& t, double seconds) { const double per = t.changes()[0].steps(); if (per != std::round(per) || per < 4 || per > 32) return false; for (auto& c : t.changes()) if (c.steps() != per) return false; return t.barAt(seconds - .001) + 1 >= 8; }

Loops findLoops(const PartAudio& audio, int64_t shift, const Timing& timing, double seconds, bool drums, const std::function<void(const std::string&)>& say, BuildControl* control) {
    const Cancel check { control }; Loops out; if (!canLoop(timing, seconds)) return out; const auto tell = [&](const char* t) { check(); if (say) say(t); }; const double rate = audio.rate; const Stereo stem = wholeOf(audio, shift, seconds); std::mt19937 random(7);
    Look look(drums, rate, timing.step()); const int per = (int) timing.changes()[0].steps(), q = look.q, bars = timing.barAt(seconds - .001) + 1, frames = per * q, F = look.all, strong = look.F, T = bars * frames, L = look.L, places = bars * per; std::vector<int64_t> where((size_t) T); for (int i = 0; i < T; i++) where[(size_t) i] = (int64_t) std::llround(timing.seconds(i / (double) q) * rate);
    tell("finding the loops"); auto V = look.draw(stem, where, false, check); { float top = 0; for (float x : V) top = std::max(top, x); if (top < 1e-4f) return out; } look.scale(V, F, true); const auto blocks = blocksOf(V, bars, frames, F, strong);
    // a stem that hardly resembles itself one loop later has no pattern to learn
    const auto a = pictureOf(stem.l.data(), stem.r.data(), stem.size(), rate, control); { std::map<int, int> loops; for (auto& x : blocks) if (x.loop && x.loop < x.bars) loops[x.loop] += x.bars; int usual = 2, most = 0; for (auto& [l, n] : loops) if (n > most) { most = n; usual = l; } out.itself = alike(a, a, (int) std::lround(usual * per * timing.step() * momentsPerSecond(rate))); } if (out.itself < kRepeats) return out;

    // all loops one after the other, each biting its own tail
    std::vector<float> C; std::vector<int> idx; std::vector<std::pair<int, int>> starts; int base = 0;       // starts: block, step in its loop
    for (auto& b : blocks) if (b.loop) base += b.loop * frames; const int total = base; base = 0;
    for (size_t i = 0; i < blocks.size(); i++) { const auto& b = blocks[i]; if (!b.loop) continue; const int len = b.loop * frames; for (int s = 0; s < b.loop * per; s++) { starts.push_back({ (int) i, s }); for (int l = 0; l < L; l++) { const int t = s * q - look.pre + l; idx.push_back(b.loop < b.bars ? base + ((t % len) + len) % len : t >= 0 && t < len ? base + t : total); } } C.insert(C.end(), b.picture.begin(), b.picture.end()); base += len; }
    if (starts.size() < 16) return out; tell("learning its sounds");
    Net net { total, F, strong, L, (int) starts.size(), 0, look.free, C, std::move(idx), {}, {}, check }; const double share = .03; net.begin(drums ? 28 : 48, drums, random);
    for (int i = 0; i < 36; i++) { net.step(.05f, true, i < 8 ? 0 : .004f); if (i == 8 || i == 16 || i == 24) net.revive(6, random); }
    for (int r = 0; r < 3; r++) { net.clearly(share * (r + 1) / 3); for (int i = 0; i < 12; i++) net.step(.02f, true); if (r < 2) { net.revive(6, random); for (int i = 0; i < 6; i++) net.step(.02f, true, i ? .004f : 0); } } net.drop();
    const double near = drums ? .955 : .9; for (int r = 0; r < 4; r++) { const int n = net.split(); net.merge(near); net.polish(share); if (!n) break; }
    for (double same : { .9, .8, .8 }) { net.glue(same); net.polish(share); net.merge(std::min(.98, near + .04)); } for (int i = 0; i < 2; i++) { net.lookAgain(share, 8 + look.pre); net.merge(std::min(.98, near + .04)); } out.explained = net.fit(); const int K = net.K; if (!K) return out;

    // ---- the loops over the whole song ----
    tell("writing down where they play"); std::vector<float> H((size_t) places * (size_t) K, 0.f); const auto hit = [&](int s, int k) -> float& { return H[(size_t) s * (size_t) K + (size_t) k]; };
    { size_t n = 0; for (auto& b : blocks) { if (!b.loop) continue; for (int bar = 0; bar < b.bars; bar++) for (int s = 0; s < per; s++) for (int k = 0; k < K; k++) hit((b.bar + bar) * per + s, k) = net.lev((int) n + (bar % b.loop) * per + s, k); n += (size_t) (b.loop * per); } }
    std::vector<float> usual((size_t) K, 1.f);
    for (int k = 0; k < K; k++) {       // nearly equal levels are equal: a machine has few
        std::vector<std::pair<float, int>> v; for (int s = 0; s < places; s++) { if (hit(s, k) <= .2f) hit(s, k) = 0; else v.push_back({ std::log(hit(s, k)), s }); } std::sort(v.begin(), v.end());
        bool first = true; while (!v.empty()) { size_t best = 0, most = 0; for (size_t a = 0, b = 0; a < v.size(); a++) { while (b < v.size() && v[b].first <= v[a].first + .32f) b++; if (b - a > most) { most = b - a; best = a; } } const float mid = v[best + most / 2].first; if (first) usual[(size_t) k] = std::exp(mid); first = false; std::vector<std::pair<float, int>> left; for (auto& x : v) if (std::abs(x.first - mid) < .22f) hit(x.second, k) = std::exp(mid); else left.push_back(x); v = std::move(left); }
    }
    std::vector<int> rows((size_t) places * (size_t) L); for (int s = 0; s < places; s++) for (int l = 0; l < L; l++) { const int t = s * q - look.pre + l; rows[(size_t) s * (size_t) L + (size_t) l] = t >= 0 && t < T ? t : T; } Net song { T, F, strong, L, places, K, look.free, V, std::move(rows), net.W, H, check };
    {
        // a loop's note is left out where the stem is silent, and something that is not in the loop is added where it clearly stands out
        std::vector<Net::Mark> main; for (int k = 0; k < K; k++) main.push_back(song.mark(k, 8 + look.pre)); const auto part = [&](const std::vector<float>& of, int s, int k, float level) { return song.present(of, s, k, level, main[(size_t) k]); };
        // Where something louder covers a sound, its level cannot be read. If its usual level fits what is heard there, that is the one
        inPieces((size_t) K, [&](size_t kk) {
            const int k = (int) kk; const float u = usual[kk]; for (int s = 0; s < places; s++) if (auto& g = song.lev(s, k); g > 0 && g < .8f * u && part(V, s, k, u) > .85) g = u;
            // and a drum that plays on nearly every second, fourth or eighth sixteenth of a block does so where it cannot be heard clearly too
            if (drums) for (auto& b : blocks) if (b.loop) for (int every : { 2, 4, 8 }) if (per % every == 0) for (int from = 0; from < every; from++) { std::vector<int> gaps; int there = 0, all = 0; for (int s = b.bar * per + from; s < std::min(places, (b.bar + b.bars) * per); s += every) { all++; if (song.lev(s, k) > 0) there++; else gaps.push_back(s); } if (all >= 8 && there >= .7 * all) for (int s : gaps) if (part(V, s, k, u) > .85) song.lev(s, k) = u; }
        }); check();
        inPieces((size_t) K, [&](size_t k) { for (int s = 0; s < places; s++) if (auto& g = song.lev(s, (int) k); g > 0 && part(V, s, (int) k, g) < .42) g = 0; }); check();
        auto R = song.model(); for (size_t i = 0; i < R.size(); i++) R[i] = std::max(0.f, V[i] - R[i]); struct Extra { double much; int s, k; float level; }; std::vector<std::vector<Extra>> found((size_t) K);
        inPieces((size_t) K, [&](size_t p) { check(); const int k = (int) p; const double e = song.size(k, 25, F); std::vector<float> v; for (int s = 0; s < places; s++) if (song.lev(s, k) == 0) { v.clear(); for (auto& [l, f] : main[p].at) if (const int r = song.row(s, l); r < T) v.push_back(R[(size_t) r * (size_t) F + (size_t) f] / song.w(k, l)[f]); if (v.size() * 2 < main[p].at.size()) continue; if (const float g = std::min(1.5f, at(v, .35)); g > .4f && part(R, s, k, g) > .75) found[p].push_back({ g * e, s, k, g }); } });
        std::vector<Extra> all; for (auto& f : found) all.insert(all.end(), f.begin(), f.end()); std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.much > b.much; });
        for (auto& x : all) if (part(R, x.s, x.k, x.level) > .75) { song.lev(x.s, x.k) = x.level; for (int l = 0; l < L; l++) if (const int r = song.row(x.s, l); r < T) for (int f = 0; f < F; f++) { auto& y = R[(size_t) r * (size_t) F + (size_t) f]; y = std::max(0.f, y - x.level * song.w(x.k, l)[f]); } }
    }

    // ---- cut out ----
    tell("cutting them out of the stem"); const auto M = [&] { const auto all = song.model(); std::vector<float> m((size_t) T * (size_t) strong); for (int t = 0; t < T; t++) std::copy_n(&all[(size_t) t * (size_t) F], strong, &m[(size_t) t * (size_t) strong]); return m; }(); const auto seen = [&](int t, int f) { return V[(size_t) t * (size_t) F + (size_t) f]; }; const auto made = [&](int t, int f) { return M[(size_t) t * (size_t) strong + (size_t) f] + 1e-4f; };
    const int cN = look.cutN; const Fourier<float> fourier(cN); const Row soft = rootWindow(cN); std::vector<int> binLow; std::vector<float> binUp; for (int k = 0; k <= cN / 2; k++) { const double p = look.place(k * rate / cN); binLow.push_back(std::min((int) p, strong - 2)); binUp.push_back((float) (p - binLow.back())); }
    const auto lead = (int64_t) std::lround(look.pre * look.frame * rate); const Player player { where, q, lead }; std::vector<Stereo> cut((size_t) K); std::vector<std::vector<int>> plays((size_t) K); for (int s = 0; s < places; s++) for (int k = 0; k < K; k++) if (song.lev(s, k) > .2f) plays[(size_t) k].push_back(s);
    inPieces((size_t) K, [&](size_t kk) {
        check(); const int k = (int) kk; if (plays[kk].empty()) return; std::vector<double> env; double top = 0; for (int l = 0; l < L; l++) { env.push_back(sumOf(song.w(k, l), strong)); top = std::max(top, env.back()); } int last = 4; for (int l = 0; l < L; l++) if (env[(size_t) l] > top * .015) last = l; const int len = std::min(last + 2, L), early = std::min(len, 45); float loudest = 0; for (int s : plays[kk]) loudest = std::max(loudest, song.lev(s, k));
        std::vector<std::pair<double, int>> pure; for (int s : plays[kk]) if (song.lev(s, k) > .45f * loudest) { double own = 0, all = 1e-9; for (int l = 0; l < early; l++) if (const int t = song.row(s, l); t < T) for (int f = 0; f < strong; f++) { own += std::min(song.lev(s, k) * song.w(k, l)[f], seen(t, f)); all += std::max(seen(t, f), made(t, f)); } pure.push_back({ -own / all, s }); } std::stable_sort(pure.begin(), pure.end()); if (pure.size() > 16) pure.resize(16);
        const auto size = (int64_t) ((len + 2) * look.frame * rate); std::vector<Stereo> pieces; std::vector<float> re((size_t) cN), im((size_t) cN), mask((size_t) strong); const float even = 1 / (2.f * (float) cN);
        for (auto& [_, s] : pure) {
            Stereo o { Samples((size_t) size, 0.f), Samples((size_t) size, 0.f) }; const int64_t from = where[(size_t) (s * q)] - lead; const float g = song.lev(s, k), loud = 1 / std::pow(g, 1.25f);
            for (int64_t a = -cN / 2; a < size; a += cN / 4) {
                const int l = (int) std::lround((double) (a + cN / 2) / rate / look.frame), t = s * q - look.pre + l; if (l < 0 || l >= len || t < 0 || t >= T) continue; for (int f = 0; f < strong; f++) mask[(size_t) f] = std::pow(std::min(1.f, g * song.w(k, l)[f] / std::max(seen(t, f), made(t, f))), 1.2f);
                for (int i = 0; i < cN; i++) { const int64_t p = from + a + i; const bool in = a + i >= 0 && p >= 0 && p < stem.size(); re[(size_t) i] = in ? stem.l[(size_t) p] * soft[(size_t) i] : 0; im[(size_t) i] = in ? stem.r[(size_t) p] * soft[(size_t) i] : 0; }
                fourier.forward(re.data(), im.data()); for (int b = 0; b <= cN / 2; b++) { const auto j = (size_t) binLow[(size_t) b]; const float m = mask[j] * (1 - binUp[(size_t) b]) + mask[j + 1] * binUp[(size_t) b]; re[(size_t) b] *= m; im[(size_t) b] *= m; if (b && b < cN / 2) { re[(size_t) (cN - b)] *= m; im[(size_t) (cN - b)] *= m; } } fourier.backward(re.data(), im.data());
                for (int i = 0; i < cN; i++) if (const int64_t p = a + i; p >= 0 && p < size) { o.l[(size_t) p] += re[(size_t) i] * soft[(size_t) i] * even * loud; o.r[(size_t) p] += im[(size_t) i] * soft[(size_t) i] * even * loud; }
            }
            pieces.push_back(std::move(o));
        }
        // examples that agree with the purest one, wave for wave, are averaged. Otherwise the purest one alone is it
        const int pad = (int) (.004 * rate), n = (int) std::min<int64_t>(size, (int64_t) (.2 * rate)) - 2 * pad; const auto mono = [&](const Stereo& s) { std::vector<float> m((size_t) (n + 2 * pad)); for (size_t i = 0; i < m.size(); i++) m[i] = s.l[i] + s.r[i]; return m; }; Stereo sum = pieces[0]; int count = 1;
        if (n > pad) { const auto a = mono(pieces[0]); const float aa = dot(&a[(size_t) pad], &a[(size_t) pad], n); for (size_t j = 1; j < pieces.size(); j++) { const auto b = mono(pieces[j]); float best = 0; int by = 0; for (int d = 0; d <= 2 * pad; d++) { const float bb = dot(&b[(size_t) d], &b[(size_t) d], n), v = dot(&a[(size_t) pad], &b[(size_t) d], n) / std::sqrt(aa * bb + 1e-20f); if (v > best) { best = v; by = d - pad; } } if (best < .75f) continue; for (int64_t i = std::max(0, -by); i < size && i + by < size; i++) { sum.l[(size_t) i] += pieces[j].l[(size_t) (i + by)]; sum.r[(size_t) i] += pieces[j].r[(size_t) (i + by)]; } count++; } }
        const auto fade = std::min<int64_t>(size, (int64_t) (.012 * rate)); for (int64_t i = 0; i < size; i++) { const float g = (float) ((i >= size - fade ? (double) (size - i) / (double) fade : 1) / count); sum.l[(size_t) i] *= g; sum.r[(size_t) i] *= g; } cut[kk] = std::move(sum);
    });

    // ---- listen back: play it all, compare with the stem, and correct loudness and colour of every sound ----
    tell("listening back"); Stereo whole; const auto play = [&](const std::vector<Stereo>& with) { Stereo y { Samples((size_t) stem.size(), 0.f), Samples((size_t) stem.size(), 0.f) }; for (int k = 0; k < K; k++) for (int s : plays[(size_t) k]) player.add(y, with[(size_t) k], s, std::pow(song.lev(s, k), 1.25f)); return y; };
    constexpr int G = 9; std::vector<std::array<double, G>> gain((size_t) K); for (auto& g : gain) g.fill(1); auto now = cut; const auto edge = [&](int g) { return strong * g / G; }; std::vector<double> bandOf; for (int b = 0; b <= cN / 2; b++) bandOf.push_back(binLow[(size_t) b] + binUp[(size_t) b]);
    for (int round = 0; round < 4; round++) {
        whole = play(now); auto Y = look.draw(whole, where, true, check); look.scale(Y, strong, false);
        inPieces((size_t) K, [&](size_t kk) {
            check(); const int k = (int) kk; if (plays[kk].empty()) return; std::array<double, G> want {}, have {}; std::map<int, std::vector<float>> own; for (int s : plays[kk]) for (int l = 0; l < L; l++) if (const int t = song.row(s, l); t < T) { auto& o = own[t]; if (o.empty()) o.assign((size_t) strong, 0.f); add(o.data(), song.w(k, l), song.lev(s, k), strong); }
            for (auto& [t, o] : own) for (int g = 0; g < G; g++) for (int f = edge(g); f < edge(g + 1); f++) { const double p = o[(size_t) f] / made(t, f), pp = p * p; want[(size_t) g] += pp * seen(t, f); have[(size_t) g] += pp * Y[(size_t) t * (size_t) strong + (size_t) f]; }
            for (size_t g = 0; g < G; g++) if (want[g] > 1e-4 && have[g] > 1e-4) gain[kk][g] = clampTo(gain[kk][g] * clampTo(std::pow(want[g] / have[g], 1.25), .5, 2), .2, 5);
            std::vector<float> bins; for (double b : bandOf) { double x = 0; for (int g = 0; g < G; g++) { const double mid = (edge(g) + edge(g + 1)) / 2. - .5; if (b <= mid || g == G - 1) { if (g == 0 || b > mid) x = std::log(gain[kk][(size_t) g]); else { const double before = (edge(g - 1) + edge(g)) / 2. - .5; x = std::log(gain[kk][(size_t) g - 1]) + (std::log(gain[kk][(size_t) g]) - std::log(gain[kk][(size_t) g - 1])) * (b - before) / (mid - before); } break; } } bins.push_back((float) std::exp(x)); }
            now[kk] = cut[kk]; shape(now[kk], bins, fourier, soft);
        });
    }
    whole = play(now);

    // ---- how good is it, and what is left ----
    tell("comparing with the stem"); const auto b = pictureOf(whole.l.data(), whole.r.data(), whole.size(), rate, control); out.alike = alike(a, b);
    {
        const int N = sizeFor(rate, 4096); const Fourier<float> f(N); const Row w = rootWindow(N); std::vector<int> e; for (int i = 0; i < 24; i++) e.push_back(i); for (int i = 0; i < 60; i++) if (const int x = (int) (24 * std::pow((N / 2 + 1) / 24., i / 59.)); x > e.back()) e.push_back(x); if (e.back() < N / 2 + 1) e.push_back(N / 2 + 1); out.restLeft.assign(stem.l.size(), 0.f); out.restRight = out.restLeft; const float even = 1 / (2.f * (float) N);
        // four turns, so that pieces worked on at the same time never touch the same samples
        const auto count = (size_t) ((stem.size() + N) / (N / 4) + 1); for (size_t turn = 0; turn < 4; turn++) { check(); inPieces(16, [&](size_t p) { std::vector<float> re((size_t) N), im((size_t) N), re2((size_t) N), im2((size_t) N), g((size_t) N / 2 + 1); for (size_t j = turn + 4 * (count * p / 64); j < std::min(count, 4 * (count * (p + 1) / 64) + (p == 15 ? count : 0)); j += 4) {
            const int64_t at = (int64_t) j * (N / 4) - N + N / 4; for (int i = 0; i < N; i++) { const int64_t k = at + i; const bool in = k >= 0 && k < stem.size(); const float v = w[(size_t) i]; re[(size_t) i] = in ? stem.l[(size_t) k] * v : 0; im[(size_t) i] = in ? stem.r[(size_t) k] * v : 0; re2[(size_t) i] = in ? whole.l[(size_t) k] * v : 0; im2[(size_t) i] = in ? whole.r[(size_t) k] * v : 0; } f.forward(re.data(), im.data()); f.forward(re2.data(), im2.data());
            float before = 0, middle = -1; for (size_t b2 = 0; b2 + 1 < e.size(); b2++) { double x = 0, y = 0; for (int k = e[b2]; k < e[b2 + 1]; k++) { const auto u = (size_t) k, v = (size_t) ((N - k) % N); x += re[u] * re[u] + im[u] * im[u] + re[v] * re[v] + im[v] * im[v]; y += re2[u] * re2[u] + im2[u] * im2[u] + re2[v] * re2[v] + im2[v] * im2[v]; } const float part = (float) clampTo(1 - std::sqrt(y / (x + 1e-12)), 0, 1), mid = (float) (e[b2] + e[b2 + 1] - 1) / 2; for (int k = std::max(0, (int) std::ceil(middle)); k <= (int) mid; k++) g[(size_t) k] = middle < 0 ? part : before + (part - before) * ((float) k - middle) / std::max(1e-6f, mid - middle); before = part; middle = mid; } for (int k = (int) middle + 1; k <= N / 2; k++) g[(size_t) k] = before;
            for (int k = 0; k <= N / 2; k++) { const float v = g[(size_t) k]; re[(size_t) k] *= v; im[(size_t) k] *= v; if (k && k < N / 2) { re[(size_t) (N - k)] *= v; im[(size_t) (N - k)] *= v; } } f.backward(re.data(), im.data()); for (int i = 0; i < N; i++) if (const int64_t k = at + i; k >= 0 && k < stem.size()) { out.restLeft[(size_t) k] += re[(size_t) i] * w[(size_t) i] * even; out.restRight[(size_t) k] += im[(size_t) i] * w[(size_t) i] * even; }
        } }); }
    }

    // ---- which sounds belong together, what they are, and what they are called ----
    const int B = (int) blocks.size(); std::vector<double> size((size_t) K); std::vector<std::vector<double>> when((size_t) K, std::vector<double>((size_t) B)), count = when; std::vector<double> often((size_t) K), tonal((size_t) K);
    for (int k = 0; k < K; k++) { double e = 0; for (int64_t i = 0; i < now[(size_t) k].size(); i++) e += (double) now[(size_t) k].l[(size_t) i] * now[(size_t) k].l[(size_t) i] + (double) now[(size_t) k].r[(size_t) i] * now[(size_t) k].r[(size_t) i]; for (int s : plays[(size_t) k]) { size[(size_t) k] += std::pow(song.lev(s, k), 2.5) * e; for (int j = 0; j < B; j++) if (s / per >= blocks[(size_t) j].bar && s / per < blocks[(size_t) j].bar + blocks[(size_t) j].bars) count[(size_t) k][(size_t) j]++; } std::vector<float> v; for (double x : count[(size_t) k]) if (x > 0) v.push_back((float) x); double mean = 0; for (float x : v) mean += x / (double) v.size(); often[(size_t) k] = mean; const double usual = at(v, .6); for (int j = 0; j < B; j++) when[(size_t) k][(size_t) j] = usual > 0 ? std::min(1., count[(size_t) k][(size_t) j] / usual) : 0; if (!drums) { double tones = 0, all = 1e-9; for (int l = 0; l < L; l++) { const double x = sumOf(song.w(k, l), strong), y = sumOf(song.w(k, l) + strong, F - strong); tones += y; all += x + y; } tonal[(size_t) k] = tones / all; } }
    double everything = 1e-30; for (double x : size) everything += x; std::vector<int> rowOf((size_t) K, drums ? 0 : -1);
    if (!drums) {
        const auto together = [&](int i, int j) { double lo = 0, hi = 1e-9; for (int b2 = 0; b2 < B; b2++) { const double x = when[(size_t) i][(size_t) b2], y = when[(size_t) j][(size_t) b2]; lo += std::min(x, y); hi += std::max(x, y); } return lo / hi; }; const auto apart = [&](const std::vector<int>& g, const std::vector<int>& p) { double s = 0, w = 1e-30; for (int i : g) for (int j : p) { const double m = std::sqrt(size[(size_t) i] * size[(size_t) j]); s += m * together(i, j); w += m; } return s / w; };
        std::vector<float> v; for (int k = 0; k < K; k++) if (size[(size_t) k] > 0) v.push_back((float) tonal[(size_t) k]); const double usual = at(v, .5); std::vector<std::vector<int>> groups; std::vector<int> loose; for (int k = 0; k < K; k++) if (size[(size_t) k] > 0) { if (often[(size_t) k] < 5) loose.push_back(k); else groups.push_back({ k }); }        // what comes only now and then is an effect
        for (;;) { double best = 0; size_t x = 0, y = 0; for (size_t i = 0; i < groups.size(); i++) for (size_t j = i + 1; j < groups.size(); j++) if (const double m = apart(groups[i], groups[j]); m > best) { best = m; x = i; y = j; } if (best < .45) break; groups[x].insert(groups[x].end(), groups[y].begin(), groups[y].end()); groups.erase(groups.begin() + (std::ptrdiff_t) y); }
        const auto of = [&](const std::vector<int>& g) { double t = 0; for (int k : g) t += size[(size_t) k]; return t; }; const auto toneOf = [&](const std::vector<int>& g) { double t = 0; for (int k : g) t += size[(size_t) k] * tonal[(size_t) k]; return t / of(g); };
        for (size_t i = groups.size(); i-- > 0;) if (of(groups[i]) < .01 * everything || groups[i].size() < 2 || toneOf(groups[i]) < .5 * usual) { loose.insert(loose.end(), groups[i].begin(), groups[i].end()); groups.erase(groups.begin() + (std::ptrdiff_t) i); }
        std::vector<std::pair<int, size_t>> joins; for (int k : loose) { double best = .6; size_t to = groups.size(); for (size_t i = 0; i < groups.size(); i++) if (const double m = apart(groups[i], { k }); m > best && tonal[(size_t) k] > .3) { best = m; to = i; } if (to < groups.size()) joins.push_back({ k, to }); } for (auto& [k, to] : joins) groups[to].push_back(k);
        std::stable_sort(groups.begin(), groups.end(), [&](auto& g, auto& p) { return of(g) > of(p); }); for (size_t i = 0; i < groups.size(); i++) for (int k : groups[i]) rowOf[(size_t) k] = (int) i; out.rows = (int) groups.size();
    } else out.rows = 1;

    auto kinds = drums ? kindsOf(now, rate, control) : std::vector<Drum>((size_t) K);
    // What plays on beats 2 and 4 and hardly anywhere else is the snare or the clap, however bright it is
    if (drums && per % 4 == 0) for (int k = 0; k < K; k++) { int on = 0; for (int s : plays[(size_t) k]) on += s % per == per / 4 || s % per == per * 3 / 4; auto& d = kinds[(size_t) k]; if (plays[(size_t) k].size() >= 8 && on > .85 * (double) plays[(size_t) k].size() && d != Drum::kick && d != Drum::snare && d != Drum::clap) d = Drum::snare; }
    std::vector<int> number((size_t) K, -1); const auto space = (int64_t) std::lround(OwnKit::keyedLead * rate) - lead; std::vector<int> by((size_t) K); std::iota(by.begin(), by.end(), 0); std::stable_sort(by.begin(), by.end(), [&](int i, int j) { return size[(size_t) i] > size[(size_t) j]; });
    for (int k : by) if (size[(size_t) k] > 1e-7 * everything) { LoopSound s; s.row = rowOf[(size_t) k]; s.size = size[(size_t) k] / everything; s.kind = kinds[(size_t) k]; if (!drums) { const auto [keys, clear] = keysOf(song, k); s.key = keys[0]; s.also.assign(keys.begin() + 1, keys.end()); s.pitched = clear; } auto& c = now[(size_t) k]; if (space > 0) { c.l.insert(c.l.begin(), (size_t) space, 0.f); c.r.insert(c.r.begin(), (size_t) space, 0.f); } s.left = std::move(c.l); s.right = std::move(c.r); number[(size_t) k] = (int) out.sounds.size(); out.sounds.push_back(std::move(s)); }
    for (int s = 0; s < places; s++) for (int k = 0; k < K; k++) if (number[(size_t) k] >= 0 && song.lev(s, k) > .2f) out.hits.push_back({ s, number[(size_t) k], std::pow((double) song.lev(s, k), 1.25) });
    return out;
}

} // namespace wb
