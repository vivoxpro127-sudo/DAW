#include "Learn.h"
#include "Fourier.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace wb {

namespace {

double middle(std::vector<double> v) { if (v.empty()) return 0; const auto q = (std::ptrdiff_t) (v.size() / 2); std::nth_element(v.begin(), v.begin() + q, v.end()); return v[(size_t) q]; }

// The strength of one exact tone at one moment, through a soft window, in both channels.
struct Probe {
    const PartAudio& a; const int64_t shift; std::vector<float> l, r;
    Probe(const PartAudio& audio, int64_t s) : a(audio), shift(s) {}
    bool load(double from, double to) { first = (int64_t) std::floor(from * a.rate); const int64_t end = (int64_t) std::ceil(to * a.rate); l.assign((size_t) (end - first), 0.f); r = l; const int64_t a0 = std::max<int64_t>(0, first - shift), a1 = std::min(a.length(), end - shift); if (a1 <= a0) return false; room.resize((size_t) (a1 - a0)); const auto off = (std::ptrdiff_t) (a0 + shift - first); { const float* x = a.read(0, a0, (int) (a1 - a0), room.data()); std::copy(x, x + (a1 - a0), l.begin() + off); } { const float* x = a.read(a.oneChannel() ? 0 : 1, a0, (int) (a1 - a0), room.data()); std::copy(x, x + (a1 - a0), r.begin() + off); } return true; }
    struct Answer { double lr, li, rr, ri; double power() const { return (lr * lr + li * li + rr * rr + ri * ri) / 2; } };
    Answer ask(double hz, double at, double span) const {
        const int n = (int) std::lround(span * a.rate); const int64_t from = (int64_t) std::llround(at * a.rate) - n / 2 - first; const double w = kTau * hz / a.rate, v = kTau / n; double c = std::cos(w * (double) (from + first)), s = -std::sin(w * (double) (from + first)); const double cw = std::cos(w), sw = -std::sin(w); double hc = std::cos(v * .5), hs = std::sin(v * .5); const double hcw = std::cos(v), hsw = std::sin(v); Answer q {}; double sum = 0;
        for (int i = 0; i < n; i++) { const double h = .5 - .5 * hc; sum += h; const int64_t k = from + i; if (k >= 0 && k < (int64_t) l.size()) { const double x = l[(size_t) k] * h, y = r[(size_t) k] * h; q.lr += x * c; q.li += x * s; q.rr += y * c; q.ri += y * s; } const double nc = c * cw - s * sw; s = c * sw + s * cw; c = nc; const double nh = hc * hcw - hs * hsw; hs = hc * hsw + hs * hcw; hc = nh; }
        const double g = 2 / std::max(1e-9, sum); q.lr *= g; q.li *= g; q.rr *= g; q.ri *= g; return q;
    }
private:
    std::vector<float> room; int64_t first = 0;
};

double hzOf(double key, double tuning) { return 440 * std::pow(2, (key + tuning / 100 - 69) / 12); }

} // namespace

double tuningOf(const PartAudio& a, int64_t shift, const std::vector<FoundNote>& notes) {
    // Two looks at the same tone a little apart: how far its wave has moved on tells its exact pitch.
    std::vector<size_t> order(notes.size()); std::iota(order.begin(), order.end(), 0); std::sort(order.begin(), order.end(), [&](size_t x, size_t y) { return notes[x].sure * std::min(1., notes[x].end - notes[x].start) > notes[y].sure * std::min(1., notes[y].end - notes[y].start); });
    std::vector<std::pair<double, double>> found; Probe p(a, shift);
    for (size_t k = 0; k < std::min<size_t>(150, order.size()); k++) {
        const auto& n = notes[order[k]]; const double from = n.start + .03, to = std::min(n.end, n.start + .5); if (to - from < .09) continue; if (!p.load(from - .02, to + .02)) continue;
        for (int h : { 1, 2, 3, 4 }) {
            const double span = (to - from) * .6, gap = .008, mid = (from + to) / 2; double best = 0, off = 0; for (int c = -50; c <= 50; c += 10) { const double w = p.ask(hzOf(n.key, c) * h, mid, span).power(); if (w > best) { best = w; off = c; } } if (best < 1e-9) continue;
            const double hz = hzOf(n.key, off) * h; const auto x = p.ask(hz, mid - gap / 2, span), y = p.ask(hz, mid + gap / 2, span); const double re = x.lr * y.lr + x.li * y.li + x.rr * y.rr + x.ri * y.ri, im = x.lr * y.li - x.li * y.lr + x.rr * y.ri - x.ri * y.rr; const double cents = off + 1200 * std::log2(std::max(.5, 1 + std::atan2(im, re) / (kTau * gap) / hz)); if (std::abs(cents) < 60) found.push_back({ cents, std::sqrt(best) * h });
        }
    }
    if (found.size() < 5) return 0; double best = 0, at = 0;         // where most of them agree, going round from +50 to -50
    for (double c = -50; c < 50; c += 1) { double s = 0; for (auto& [x, w] : found) { double d = std::fmod(std::abs(x - c), 100); d = std::min(d, 100 - d); s += w * std::exp(-d * d / 50); } if (s > best) { best = s; at = c; } } double s = 0, q = 0; for (auto& [x, w] : found) { double d = x - at; d -= std::round(d / 100) * 100; const double g = w * std::exp(-d * d / 50); s += g * d; q += g; } return clampTo(at + (q > 0 ? s / q : 0), -50, 50);
}

// ---------------------------------------------------------------- all notes at once

// In chords the tones of one note lie on top of those of others. So the stem's picture is taken as a sum: every note adds the same
// instrument at its own pitch and strength. What the instrument must be like, for the sum to come closest, is found step by step
// (non-negative matrix factorisation with the pitches known).
static bool fitTone(OwnTone& t, const PartAudio& a, int64_t shift, const std::vector<FoundNote>& notes, double tuning, BuildControl* control) {
    constexpr int T = OwnTone::tones, M = OwnTone::moments, P = OwnTone::places, E = 6; constexpr double fps = 100, stretch = 2; constexpr std::array<double, E> after { 0, .03, .07, .15, .35, .8 };
    const double rate = a.rate, length = (double) (a.length() + shift) / rate; int size = 1; while (size < rate * .0465 - 1) size *= 2; const int span = std::min(size, (int) std::lround(rate * .0465)), bins = (int) (std::min(rate * .47, 18000.) / rate * size); const Fourier<float> fourier(size); std::vector<float> window; for (int i = 0; i < span; i++) window.push_back((float) (.5 - .5 * std::cos(kTau * (i + .5) / span)));
    // the shape one steady tone has in the picture, a tone being up to two and a half bins wide on each side
    constexpr int fine = 16, reach = 3; std::array<std::array<float, reach * 2>, fine + 1> shape; for (int f = 0; f <= fine; f++) for (int k = 0; k < reach * 2; k++) { const double d = (k - reach + 1 - (double) f / fine) * span / size; double re = 0; for (int i = 0; i < 200; i++) re += (.5 - .5 * std::cos(kTau * (i + .5) / 200)) * std::cos(kTau * d * ((i + .5) / 200 - .5)); shape[(size_t) f][(size_t) k] = (float) std::max(1e-4, std::abs(re) / 100); }
    std::vector<double> worth((size_t) std::max(1., std::ceil(length / stretch)), 0); std::map<int, int> keys; for (auto& n : notes) keys[n.key]++; for (auto& n : notes) if (const auto k = (size_t) (n.start / stretch); k < worth.size()) worth[k] += n.sure * std::min(1., (n.end - n.start) * 4) / std::sqrt((double) keys[n.key]);
    std::vector<size_t> order(worth.size()); std::iota(order.begin(), order.end(), 0); std::stable_sort(order.begin(), order.end(), [&](size_t x, size_t y) { return worth[x] > worth[y]; }); if (order.size() > 28) order.resize(28); while (!order.empty() && worth[order.back()] <= 0) order.pop_back(); if (order.empty()) return false;
    struct Tone { int bin; const float* shape; int i; float up; float place; }; struct Sound { double start, end; int from, to; float loud; std::vector<Tone> tones; }; struct Piece { double begin; int frames; std::vector<float> seen, sum; std::vector<Sound> sounds; };
    std::vector<Piece> pieces(order.size()); const double fade = 1.1;
    inPieces(pieces.size(), [&](size_t q) {
        if (control && control->cancelled) throw BuildCancelled {}; Piece& p = pieces[q]; p.begin = (double) order[q] * stretch; p.frames = (int) (stretch * fps); p.seen.resize((size_t) (p.frames * bins)); std::vector<float> re((size_t) size), im((size_t) size), room((size_t) span);
        for (int f = 0; f < p.frames; f++) { const int64_t at = (int64_t) std::llround((p.begin + f / fps) * rate) - span / 2 - shift, a0 = std::max<int64_t>(0, at), a1 = std::min(a.length(), at + span); std::fill(re.begin(), re.end(), 0.f); std::fill(im.begin(), im.end(), 0.f); if (a1 > a0) for (int c = 0; c < 2; c++) { const float* x = a.read(a.oneChannel() ? 0 : c, a0, (int) (a1 - a0), room.data()); auto& to = c ? im : re; for (int64_t i = a0; i < a1; i++) to[(size_t) (i - at)] = x[i - a0] * window[(size_t) (i - at)]; }
            fourier.forward(re.data(), im.data()); float* o = &p.seen[(size_t) (f * bins)]; for (int i = 1; i < bins; i++) { const auto u = (size_t) i, v = (size_t) (size - i); o[i] = std::sqrt(re[u] * re[u] + im[u] * im[u] + re[v] * re[v] + im[v] * im[v]) * 2 / (float) span; } }
        for (auto& n : notes) { if (n.start > p.begin + stretch || n.end + fade < p.begin) continue; Sound s { n.start - p.begin, n.end - p.begin, 0, 0, .01f, {} }; s.from = std::max(0, (int) std::ceil((s.start - .02) * fps)); s.to = std::min(p.frames, (int) ((s.end + fade) * fps)); if (s.from >= s.to) continue; const double hz = hzOf(n.key, tuning); int i = 0;
            for (int h = 1; h <= 230; h++) { const double f = h * hz, b = f / rate * size; if (b >= bins - reach - 1 || f > 17000) break; while (i + 2 < T && OwnTone::overtone[(size_t) i + 1] <= h) i++; const double up = clampTo((double) (h - OwnTone::overtone[(size_t) i]) / (OwnTone::overtone[(size_t) i + 1] - OwnTone::overtone[(size_t) i]), 0, 1); const int k = (int) b; s.tones.push_back({ k - reach + 1, shape[(size_t) std::lround((b - k) * fine)].data(), i, (float) up, (float) OwnTone::placeOf(f) }); if (s.tones.back().bin < 0) s.tones.pop_back(); }
            p.sounds.push_back(std::move(s)); }
        p.sum.resize(p.seen.size());
    });
    // how much of the sound at a moment belongs to which of the instrument's moments, and how far it has started or faded
    struct When { int m; float next, on; int e; float later; bool fading; }; std::array<float, 65> opening; for (int i = 0; i <= 64; i++) { const double x = i / 64.; opening[(size_t) i] = (float) (x - std::sin(kTau * x) / kTau); }
    const auto when = [&](const Sound& s, int f) { const double at = f / fps - s.start, part = clampTo((at + .0232) / .0465, 0, 1); When w { 0, 0, opening[(size_t) std::lround(part * 64)], 0, 0, false }; const double in = std::max(0., std::min(at, s.end - s.start)); while (w.m + 2 < M && OwnTone::moment[(size_t) w.m + 1] <= in) w.m++; w.next = (float) clampTo((in - OwnTone::moment[(size_t) w.m]) / (OwnTone::moment[(size_t) w.m + 1] - OwnTone::moment[(size_t) w.m]), 0, 1); const double past = f / fps - s.end; if (past > 0) { w.fading = true; while (w.e + 2 < E && after[(size_t) w.e + 1] <= past) w.e++; w.later = (float) clampTo((past - after[(size_t) w.e]) / (after[(size_t) w.e + 1] - after[(size_t) w.e]), 0, 1); } return w; };
    std::array<std::array<float, M>, T> level; std::array<float, P> body; std::array<float, E> tail { 1, .6f, .3f, .1f, .03f, .003f }; std::vector<float> floor((size_t) bins, 1e-6f); body.fill(1); for (int i = 0; i < T; i++) level[(size_t) i].fill(1.f / (float) OwnTone::overtone[(size_t) i]);
    { double x = 0, y = 0; for (auto& p : pieces) { for (float v : p.seen) x += v; for (auto& s : p.sounds) y += (s.to - s.from) * 6.; } const float g = (float) (x / std::max(1., y)); for (auto& p : pieces) for (auto& s : p.sounds) s.loud = g; for (int i = 0; i < bins; i++) floor[(size_t) i] = g * 1e-3f; }
    struct Sums { std::array<std::array<double, M>, T> ln {}, ld {}; std::array<double, P> bn {}, bd {}; std::array<double, E> tn {}, td {}; std::vector<double> fn; double fd = 0; };
    // turn: what is being improved. 0: the overtones, 1: the strength of each note and how notes fade, 2: the body
    for (int round = 0; round < 40; round++) {
        const int turn = round % 4 == 3 ? 2 : round % 2; std::vector<Sums> sums(pieces.size());
        inPieces(pieces.size(), [&](size_t q) {
            if (control && control->cancelled) throw BuildCancelled {}; Piece& p = pieces[q]; Sums& z = sums[q]; z.fn.assign((size_t) bins, 0); for (int f = 0; f < p.frames; f++) std::copy(floor.begin(), floor.end(), p.sum.begin() + (std::ptrdiff_t) (f * bins));
            std::vector<float> amp; std::vector<When> times;
            const auto each = [&](Sound& s, auto&& visit) { times.clear(); for (int f = s.from; f < s.to; f++) times.push_back(when(s, f)); for (auto& o : s.tones) { const int bi = (int) o.place; const float bf = o.place - (float) bi, b = body[(size_t) bi] * (1 - bf) + body[(size_t) bi + 1] * bf; const auto &l0 = level[(size_t) o.i], &l1 = level[(size_t) o.i + 1]; std::array<float, M> l; for (int m = 0; m < M; m++) l[(size_t) m] = (l0[(size_t) m] * (1 - o.up) + l1[(size_t) m] * o.up) * b * s.loud; for (int f = s.from; f < s.to; f++) { const When& w = times[(size_t) (f - s.from)]; const float g = w.on * (w.fading ? tail[(size_t) w.e] * (1 - w.later) + tail[(size_t) w.e + 1] * w.later : 1) * (l[(size_t) w.m] * (1 - w.next) + l[(size_t) w.m + 1] * w.next); visit(o, w, f, g); } } };
            for (auto& s : p.sounds) each(s, [&](const Tone& o, const When&, int f, float g) { float* x = &p.sum[(size_t) (f * bins + o.bin)]; for (int k = 0; k < reach * 2; k++) x[k] += g * o.shape[k]; });
            for (size_t i = 0; i < p.sum.size(); i++) p.sum[i] = p.seen[i] / (p.sum[i] + 1e-9f);
            for (int f = 0; f < p.frames; f++) for (int i = 0; i < bins; i++) z.fn[(size_t) i] += p.sum[(size_t) (f * bins + i)]; z.fd = p.frames;
            for (auto& s : p.sounds) { double n = 0, d = 0; each(s, [&](const Tone& o, const When& w, int f, float g) { const float* x = &p.sum[(size_t) (f * bins + o.bin)]; float want = 0, have = 0; for (int k = 0; k < reach * 2; k++) { want += x[k] * o.shape[k]; have += o.shape[k]; } want *= g; have *= g; n += want; d += have;
                if (turn == 0) for (int u = 0; u < 2; u++) for (int v = 0; v < 2; v++) { const float share = (u ? o.up : 1 - o.up) * (v ? w.next : 1 - w.next); z.ln[(size_t) (o.i + u)][(size_t) (w.m + v)] += share * want; z.ld[(size_t) (o.i + u)][(size_t) (w.m + v)] += share * have; }
                if (turn == 1 && w.fading) for (int v = 0; v < 2; v++) { const float share = v ? w.later : 1 - w.later; z.tn[(size_t) (w.e + v)] += share * want; z.td[(size_t) (w.e + v)] += share * have; }
                if (turn == 2) { const int bi = (int) o.place; const float bf = o.place - (float) bi; z.bn[(size_t) bi] += (1 - bf) * want; z.bd[(size_t) bi] += (1 - bf) * have; z.bn[(size_t) bi + 1] += bf * want; z.bd[(size_t) bi + 1] += bf * have; } }); if (turn == 1 && d > 0) s.loud *= (float) clampTo(n / d, .1, 10); }
        });
        Sums all; all.fn.assign((size_t) bins, 0); for (auto& z : sums) { for (int i = 0; i < T; i++) for (int m = 0; m < M; m++) { all.ln[(size_t) i][(size_t) m] += z.ln[(size_t) i][(size_t) m]; all.ld[(size_t) i][(size_t) m] += z.ld[(size_t) i][(size_t) m]; } for (int k = 0; k < P; k++) { all.bn[(size_t) k] += z.bn[(size_t) k]; all.bd[(size_t) k] += z.bd[(size_t) k]; } for (int e = 0; e < E; e++) { all.tn[(size_t) e] += z.tn[(size_t) e]; all.td[(size_t) e] += z.td[(size_t) e]; } for (int i = 0; i < bins; i++) all.fn[(size_t) i] += z.fn[(size_t) i]; all.fd += z.fd; }
        const auto move = [](float& x, double n, double d, double least, double most) { if (d > 0) x = (float) clampTo(x * clampTo(n / d, .05, 20), least, most); };
        if (turn == 0) for (int i = 0; i < T; i++) for (int m = 0; m < M; m++) move(level[(size_t) i][(size_t) m], all.ln[(size_t) i][(size_t) m], all.ld[(size_t) i][(size_t) m], 1e-7, 1e4);
        if (turn == 1) for (int e = 1; e < E; e++) move(tail[(size_t) e], all.tn[(size_t) e], all.td[(size_t) e], 1e-5, 1);
        if (turn == 2) { for (int k = 0; k < P; k++) move(body[(size_t) k], all.bn[(size_t) k], all.bd[(size_t) k], 1e-4, 1e4); double mean = 0, w = 0; for (int k = 0; k < P; k++) if (all.bd[(size_t) k] > 0) { mean += std::log(body[(size_t) k]); w++; } if (w > 0) for (int k = 0; k < P; k++) if (all.bd[(size_t) k] > 0) body[(size_t) k] = (float) (body[(size_t) k] * std::exp(-mean / w)); }
        for (int i = 0; i < bins; i++) floor[(size_t) i] = (float) std::max(1e-9, floor[(size_t) i] * all.fn[(size_t) i] / all.fd);
        if (round == 39) {      // moments and overtones that hardly any note reached go on as their neighbours do
            for (int m = 0; m < M; m++) for (int i = 0; i < T; i++) { t.level[(size_t) i][(size_t) m] = (float) (20 * std::log10(level[(size_t) i][(size_t) m] + 1e-9)); }
        }
    }
    std::array<double, M> spent {}; for (auto& p : pieces) for (auto& s : p.sounds) for (int f = s.from; f < std::min(s.to, (int) (s.end * fps)); f++) { const auto w = when(s, f); spent[(size_t) w.m] += 1 - w.next; spent[(size_t) w.m + 1] += w.next; }
    for (int m = 1; m < M; m++) if (spent[(size_t) m] < 12) for (int i = 0; i < T; i++) { const auto now = (size_t) m, one = now - 1, two = now > 1 ? now - 2 : 0; t.level[(size_t) i][now] = t.level[(size_t) i][one] + std::clamp(t.level[(size_t) i][one] - t.level[(size_t) i][two], -8.f, 0.f); }
    for (int k = 0; k < P; k++) t.body[(size_t) k] = (float) (20 * std::log10(body[(size_t) k] + 1e-9)); float top = -1e9f; for (auto& o : t.level) for (float x : o) top = std::max(top, x); for (auto& o : t.level) for (float& x : o) x = std::round(std::max(-110.f, x - top) * 10) / 10; for (auto& x : t.body) x = std::round(x * 10) / 10;
    // how long until it is 30 dB down
    double gone = after[E - 1]; for (int e = 1; e < E; e++) if (tail[(size_t) e] < .0316) { const double x = 20 * std::log10(tail[(size_t) e - 1] + 1e-9), y = 20 * std::log10(tail[(size_t) e] + 1e-9); gone = after[(size_t) e - 1] + (after[(size_t) e] - after[(size_t) e - 1]) * clampTo((x + 30) / std::max(.1, x - y), 0, 1); break; } t.release = std::round(clampTo(gone, .02, 1.2) * 1000) / 1000; return true;
}

OwnTone learnTone(const PartAudio& a, int64_t shift, const std::vector<FoundNote>& notes, double tuning, BuildControl* control) {
    OwnTone t; constexpr int T = OwnTone::tones, M = OwnTone::moments; constexpr float unknown = 1e9f;
    for (int i = 0; i < T; i++) for (int m = 0; m < M; m++) t.level[(size_t) i][(size_t) m] = (float) (-20 * std::log10(OwnTone::overtone[(size_t) i]) - 3 * m); if (notes.empty()) return t;
    // notes worth listening to: sure, and with as little else going on as possible. Spread over all keys that are used
    struct Choice { size_t i; double worth; }; std::vector<Choice> list; std::map<int, int> used;
    for (size_t i = 0; i < notes.size(); i++) { const auto& n = notes[i]; double crowd = 0; for (size_t j = i; j-- > 0 && notes[j].start > n.start - 8;) if (notes[j].end > n.start + .02) crowd++; for (size_t j = i + 1; j < notes.size() && notes[j].start < n.start + .12; j++) crowd++; list.push_back({ i, n.sure * std::min(1., (n.end - n.start) / .25 + .3) / (1 + crowd * .5) + n.level * .01 }); }
    std::sort(list.begin(), list.end(), [](auto& x, auto& y) { return x.worth > y.worth; }); std::vector<size_t> chosen; for (auto& c : list) { if (chosen.size() >= 90) break; if (used[notes[c.i].key]++ < 14) chosen.push_back(c.i); }
    std::vector<std::vector<float>> seen(chosen.size(), std::vector<float>((size_t) (T * M), unknown)); std::vector<double> rough, wide; std::vector<double> fades; std::vector<std::array<double, 2>> looks(chosen.size());
    inPieces(chosen.size(), [&](size_t c) {
        if (control && control->cancelled) throw BuildCancelled {}; const auto& n = notes[chosen[c]]; const double hz = hzOf(n.key, tuning); Probe p(a, shift); if (!p.load(n.start - .1, std::min(n.end, n.start + 2.5) + .3)) return;
        std::vector<double> others; for (auto& o : notes) if (o.start < std::min(n.end, n.start + .4) && o.end > n.start - .05 && &o != &n) others.push_back(hzOf(o.key, tuning));
        for (int m = 0; m < M; m++) {
            // short looks at the beginning, where everything moves; longer ones later, which tell close tones of a chord apart
            const double span = clampTo(3 / hz, others.empty() ? .014 : m < 2 ? .02 : m < 4 ? .045 : .09, .1), at = n.start + OwnTone::moment[(size_t) m] + span * .35; if (m > 1 && at + span * .3 > n.end) break;
            for (int i = 0; i < T; i++) {
                const int lo = i < 15 ? OwnTone::overtone[(size_t) i] : (OwnTone::overtone[(size_t) i - 1] + OwnTone::overtone[(size_t) i]) / 2 + 1, hi = i < 15 ? lo : i + 1 < T ? (OwnTone::overtone[(size_t) i] + OwnTone::overtone[(size_t) i + 1]) / 2 : 230, every = std::max(1, (hi - lo + 1) / 5); std::vector<double> w;
                for (int h = lo; h <= hi; h += every) { const double f = h * hz; if (f > std::min(a.rate * .46, 17000.)) break; bool clear = true; for (double o : others) { const double q = f / o, near = std::abs(q - std::round(q)) * o; if (std::round(q) >= 1 && std::round(q) < 24 && near < 1.8 / span) { clear = false; break; } } if (clear) w.push_back(p.ask(f, at, span).power()); }
                if (!w.empty()) seen[c][(size_t) (i * M + m)] = (float) (10 * std::log10(middle(w) + 1e-13));
            }
        }
    });
    // each note is louder or softer than the usual one by some amount; take that out, then keep the middle of what all notes say
    std::vector<double> loud(chosen.size(), 0); std::array<std::array<double, M>, T> level {}; std::array<std::array<bool, M>, T> known {};
    for (size_t c = 0; c < chosen.size(); c++) { std::vector<double> v; for (int i = 0; i < 6; i++) for (int m = 0; m < 4; m++) if (seen[c][(size_t) (i * M + m)] < unknown) v.push_back(seen[c][(size_t) (i * M + m)]); loud[c] = v.empty() ? unknown : middle(v); }
    std::vector<double> pitch; for (size_t c : chosen) pitch.push_back(hzOf(notes[c].key, tuning)); const auto body = [&](size_t c, int i) { return t.bodyAt(OwnTone::overtone[(size_t) i] * pitch[c]); };
    for (int round = 0; round < 10; round++) {
        for (int i = 0; i < T; i++) for (int m = 0; m < M; m++) { std::vector<double> v; for (size_t c = 0; c < chosen.size(); c++) if (seen[c][(size_t) (i * M + m)] < unknown && loud[c] < unknown) v.push_back(seen[c][(size_t) (i * M + m)] - loud[c] - body(c, i)); known[(size_t) i][(size_t) m] = v.size() >= std::min<size_t>(3, std::max<size_t>(1, chosen.size() / 4)); if (!v.empty()) level[(size_t) i][(size_t) m] = middle(v); }
        for (size_t c = 0; c < chosen.size(); c++) { std::vector<double> v; for (int i = 0; i < 10; i++) for (int m = 0; m < 5; m++) if (seen[c][(size_t) (i * M + m)] < unknown && known[(size_t) i][(size_t) m]) v.push_back(seen[c][(size_t) (i * M + m)] - level[(size_t) i][(size_t) m] - body(c, i)); if (!v.empty()) loud[c] = middle(v); }
        // what is still wrong depends on how high the tone itself is: the body of the instrument, or the filter of a synth
        std::array<std::vector<double>, OwnTone::places> wrong; for (size_t c = 0; c < chosen.size(); c++) if (loud[c] < unknown) for (int i = 0; i < T; i++) for (int m = 0; m < 5; m++) if (const float x = seen[c][(size_t) (i * M + m)]; x < unknown && known[(size_t) i][(size_t) m]) wrong[(size_t) std::lround(OwnTone::placeOf(OwnTone::overtone[(size_t) i] * pitch[c]))].push_back(x - loud[c] - level[(size_t) i][(size_t) m] - body(c, i));
        for (size_t k = 0; k < wrong.size(); k++) if (const double n = (double) wrong[k].size(); n > 0) t.body[k] = (float) clampTo(t.body[k] + middle(std::move(wrong[k])) * .8 * n / (n + 12), -60, 30);
    }
    // what no note could tell is filled in from its neighbours: later moments go on as before, higher overtones fall off
    for (int m = 3; m-- > 0;) { std::vector<double> d; for (int i = 0; i < 12; i++) if (known[(size_t) i][(size_t) m] && known[(size_t) i][(size_t) m + 1]) d.push_back(level[(size_t) i][(size_t) m] - level[(size_t) i][(size_t) m + 1]); const double usual = d.empty() ? 0 : middle(d); for (int i = 0; i < T; i++) if (!known[(size_t) i][(size_t) m] && known[(size_t) i][(size_t) m + 1]) { level[(size_t) i][(size_t) m] = level[(size_t) i][(size_t) m + 1] + usual; known[(size_t) i][(size_t) m] = true; } }
    for (int i = 0; i < T; i++) for (int m = 1; m < M; m++) if (!known[(size_t) i][(size_t) m]) { auto& l = level[(size_t) i]; const double slope = m > 2 ? clampTo((l[(size_t) m - 1] - l[(size_t) m - 2]) / std::log2(OwnTone::moment[(size_t) m - 1] / std::max(.008, OwnTone::moment[(size_t) m - 2])), -12, 0) : 0; if (known[(size_t) i][(size_t) m - 1] || known[(size_t) i][0]) { l[(size_t) m] = l[(size_t) m - 1] + slope; known[(size_t) i][(size_t) m] = true; } }
    for (int m = 0; m < M; m++) { int last = -1; for (int i = 0; i < T; i++) { if (known[(size_t) i][(size_t) m]) { last = i; continue; } int next = i + 1; while (next < T && !known[(size_t) next][(size_t) m]) next++; const auto o = [](int k) { return std::log2((double) OwnTone::overtone[(size_t) k]); }; const auto l = [&](int k) { return level[(size_t) k][(size_t) m]; };
        level[(size_t) i][(size_t) m] = last >= 0 && next < T ? l(last) + (l(next) - l(last)) * (o(i) - o(last)) / (o(next) - o(last)) : last >= 0 ? l(last) - 12 * (o(i) - o(last)) : next < T ? l(next) + 3 : -6 * o(i); } }
    double top = -1e9; for (int i = 0; i < T; i++) for (int m = 0; m < M; m++) top = std::max(top, level[(size_t) i][(size_t) m]);
    for (int i = 0; i < T; i++) for (int m = 0; m < M; m++) t.level[(size_t) i][(size_t) m] = (float) std::round(std::max(-110., level[(size_t) i][(size_t) m] - top) * 10) / 10;
    for (auto& x : t.body) x = std::round(x * 10) / 10;
    // does it beat, as several slightly mistuned waves do? Is it wide? How fast does it fade?
    std::vector<double> beats, widths, falls; for (size_t c : chosen) {
        const auto& n = notes[c]; const double hz = hzOf(n.key, tuning), span = clampTo(3 / hz, .014, .06), last = std::min(n.end, n.start + .8); Probe p(a, shift); if (!p.load(n.start - .1, last + .4)) continue; bool alone = true; for (auto& o : notes) if (&o != &n && o.start < n.end + .1 && o.end > n.start) alone = false;
        double ll = 0, rr = 0, lr = 0; for (int h = 2; h <= 9; h++) { if (h * hz > a.rate * .45) break; std::vector<double> v; for (double at = n.start + .06; at + span / 2 < last; at += .012) { const auto q = p.ask(h * hz, at, span); v.push_back(std::sqrt(q.power())); ll += q.lr * q.lr + q.li * q.li; rr += q.rr * q.rr + q.ri * q.ri; lr += q.lr * q.rr + q.li * q.ri; }
            if (v.size() > 8 && alone) { double rel = 0; int k = 0; for (size_t i = 2; i + 2 < v.size(); i++) { const double around = (v[i - 2] + v[i - 1] + v[i] + v[i + 1] + v[i + 2]) / 5; if (around > 1e-6) { rel += std::abs(v[i] - around) / around; k++; } } if (k) beats.push_back(rel / k); } }
        if (ll + rr > 1e-10) widths.push_back(1 - clampTo(2 * lr / (ll + rr), 0, 1));
        if (alone) { const auto power = [&](double at) { double s = 0; for (int h = 1; h <= 5; h++) s += p.ask(h * hz, at, span).power(); return 10 * std::log10(s + 1e-13); }; const double x = power(n.end - .02), y = power(n.end + .06); if (x > -90) falls.push_back(clampTo((x - y) / .08, 20, 900)); }
    }
    const double beat = middle(beats), apart = middle(widths); t.width = std::round(clampTo(apart * 1.8, 0, 1) * 100) / 100; if (beat > .045 || apart > .12) { t.voices = beat > .1 || apart > .35 ? 7 : 5; t.detune = std::round(clampTo(6 + beat * 90, 6, 24)); }
    if (!falls.empty()) t.release = std::round(clampTo(29 / middle(falls), .02, .7) * 1000) / 1000;
    fitTone(t, a, shift, notes, tuning, control); return t;
}

// ---------------------------------------------------------------- the kit

// The stem is taken to be a sum of the same few hits, over and over, each a little louder or softer. The hits that explain it best are
// found by least squares. So a clap that always falls together with a kick still comes out on its own.
LearnedKit learnKit(const PartAudio& a, int64_t shift, std::vector<DrumHit> hits, BuildControl* control) {
    LearnedKit out; if (hits.empty()) return out; const double rate = a.rate; constexpr double lasts[kDrumKinds] { .55, .5, .5, .16, .5, 2.2, 1.1, .7 }; const int lead = (int) roundHalfUp(rate * OwnKit::lead);
    std::array<std::vector<size_t>, kDrumKinds> of; for (size_t i = 0; i < hits.size(); i++) of[(size_t) hits[i].kind].push_back(i);
    // a minute of the song at most, in stretches of two seconds that together hold enough hits of every kind
    const double stretch = 2; const int stretches = (int) std::ceil((double) (a.length() + shift) / rate / stretch); std::vector<std::array<int, kDrumKinds>> holds((size_t) std::max(1, stretches)); for (auto& h : hits) { const int s = (int) (h.at / stretch); if (s >= 0 && s < stretches) holds[(size_t) s][(size_t) h.kind]++; }
    std::vector<bool> taken(holds.size()); std::array<double, kDrumKinds> have {}; for (int r = 0; r < 32; r++) { double best = 0; int at = -1; for (size_t s = 0; s < holds.size(); s++) if (!taken[s]) { double w = 0; for (int k = 0; k < kDrumKinds; k++) if (!of[(size_t) k].empty()) w += holds[s][(size_t) k] / (3 + have[(size_t) k] * have[(size_t) k] * .5); if (w > best) { best = w; at = (int) s; } } if (at < 0) break; taken[(size_t) at] = true; for (int k = 0; k < kDrumKinds; k++) have[(size_t) k] += holds[(size_t) at][(size_t) k]; }
    struct Piece { int64_t from; int n; Samples l, r; std::vector<size_t> hits; }; std::vector<Piece> pieces; for (size_t s = 0; s < taken.size(); s++) if (taken[s]) { if (!pieces.empty() && std::abs((double) (pieces.back().from + pieces.back().n) - (double) s * stretch * rate) < 2) pieces.back().n = (int) ((double) (s + 1) * stretch * rate - (double) pieces.back().from); else pieces.push_back({ (int64_t) ((double) s * stretch * rate), (int) (stretch * rate), {}, {}, {} }); }
    std::vector<float> room; for (auto& p : pieces) { p.l.assign((size_t) p.n, 0.f); p.r = p.l; const int64_t a0 = std::max<int64_t>(0, p.from - shift), a1 = std::min(a.length(), p.from + p.n - shift); if (a1 > a0) { room.resize((size_t) (a1 - a0)); const auto off = (std::ptrdiff_t) (a0 + shift - p.from); const float* x = a.read(0, a0, (int) (a1 - a0), room.data()); std::copy(x, x + (a1 - a0), p.l.begin() + off); x = a.read(a.oneChannel() ? 0 : 1, a0, (int) (a1 - a0), room.data()); std::copy(x, x + (a1 - a0), p.r.begin() + off); } for (size_t i = 0; i < hits.size(); i++) if (hits[i].at * rate > (double) p.from - lasts[hits[i].kind] * rate && hits[i].at * rate < (double) (p.from + p.n)) p.hits.push_back(i); }
    std::vector<int64_t> place(hits.size()); std::vector<float> gain(hits.size()); for (size_t i = 0; i < hits.size(); i++) { place[i] = (int64_t) std::llround(hits[i].at * rate) - lead; gain[i] = (float) hits[i].level; }
    using Shape = std::array<Samples, kDrumKinds>; const auto blank = [&] { Shape s; for (int k = 0; k < kDrumKinds; k++) if (!of[(size_t) k].empty()) s[(size_t) k].assign((size_t) (lasts[k] * rate) + (size_t) lead, 0.f); return s; };
    // forward: the hits added up. back: how much each place of each hit is asked for
    const auto play = [&](const Shape& s, const Piece& p, Samples& o) { std::fill(o.begin(), o.end(), 0.f); for (size_t i : p.hits) { const auto& x = s[(size_t) hits[i].kind]; const int64_t at = place[i] - p.from; const int a0 = (int) std::max<int64_t>(0, -at), a1 = (int) std::min<int64_t>((int64_t) x.size(), p.n - at); const float g = gain[i]; float* q = o.data() + at; for (int k = a0; k < a1; k++) q[k] += x[(size_t) k] * g; } };
    const auto collect = [&](const Samples& e, const Piece& p, Shape& s) { for (size_t i : p.hits) { auto& x = s[(size_t) hits[i].kind]; const int64_t at = place[i] - p.from; const int a0 = (int) std::max<int64_t>(0, -at), a1 = (int) std::min<int64_t>((int64_t) x.size(), p.n - at); const float g = gain[i]; const float* q = e.data() + at; for (int k = a0; k < a1; k++) x[(size_t) k] += q[k] * g; } };
    const auto dot = [](const Shape& x, const Shape& y) { double s = 0; for (int k = 0; k < kDrumKinds; k++) for (size_t i = 0; i < x[(size_t) k].size(); i++) s += (double) x[(size_t) k][i] * y[(size_t) k][i]; return s; };
    std::array<double, kDrumKinds> weightOf {}; const auto solve = [&](Shape& s, int side, int rounds) {
        for (int k = 0; k < kDrumKinds; k++) weightOf[(size_t) k] = 0; for (auto& p : pieces) for (size_t i : p.hits) weightOf[(size_t) hits[i].kind] += gain[i] * gain[i];
        const auto apply = [&](const Shape& x) { Shape y = blank(); std::vector<Shape> parts(pieces.size()); inPieces(pieces.size(), [&](size_t i) { if (control && control->cancelled) throw BuildCancelled {}; Samples o((size_t) pieces[i].n); play(x, pieces[i], o); parts[i] = blank(); collect(o, pieces[i], parts[i]); }); for (auto& q : parts) for (int k = 0; k < kDrumKinds; k++) for (size_t i = 0; i < y[(size_t) k].size(); i++) y[(size_t) k][i] += q[(size_t) k][i]; for (int k = 0; k < kDrumKinds; k++) { const float hold = (float) (.02 * weightOf[(size_t) k] + .05); for (size_t i = 0; i < y[(size_t) k].size(); i++) y[(size_t) k][i] += x[(size_t) k][i] * hold; } return y; };
        Shape b = blank(); for (auto& p : pieces) collect(side ? p.r : p.l, p, b); Shape r = apply(s); for (int k = 0; k < kDrumKinds; k++) for (size_t i = 0; i < r[(size_t) k].size(); i++) r[(size_t) k][i] = b[(size_t) k][i] - r[(size_t) k][i];
        // steps towards the answer, each in a direction the earlier ones left out (conjugate gradients)
        const auto ease = [&](const Shape& x) { Shape y = x; for (int k = 0; k < kDrumKinds; k++) { const float w = (float) (1 / std::max(.05, weightOf[(size_t) k])); for (auto& v : y[(size_t) k]) v *= w; } return y; }; Shape z = ease(r), d = z; double rz = dot(r, z);
        for (int n = 0; n < rounds && rz > 1e-9; n++) { const Shape q = apply(d); const double dq = dot(d, q); if (dq <= 0) break; const float step = (float) (rz / dq); for (int k = 0; k < kDrumKinds; k++) for (size_t i = 0; i < s[(size_t) k].size(); i++) { s[(size_t) k][i] += d[(size_t) k][i] * step; r[(size_t) k][i] -= q[(size_t) k][i] * step; } z = ease(r); const double next = dot(r, z); const float more = (float) (next / rz); rz = next; for (int k = 0; k < kDrumKinds; k++) for (size_t i = 0; i < d[(size_t) k].size(); i++) d[(size_t) k][i] = z[(size_t) k][i] + d[(size_t) k][i] * more; }
    };
    Shape L = blank(), R = blank(); std::vector<double> match(hits.size(), 0);
    // how loud a covered hit was cannot be heard: it is as loud as others of its kind
    const auto guess = [&] { for (auto& v : of) { std::vector<double> g; for (size_t i : v) if (!hits[i].hidden) g.push_back(gain[i]); if (g.size() >= 3) { const float m = (float) middle(g); for (size_t i : v) if (hits[i].hidden) gain[i] = m; } } }; guess();
    for (int round = 0; round < 4; round++) {
        solve(L, 0, round ? 6 : 8); solve(R, 1, round ? 6 : 8); if (round == 3) break;
        // with the hits known better, each one's place and loudness can be known better too
        inPieces(pieces.size(), [&](size_t w) { auto& p = pieces[w]; Samples l((size_t) p.n), r((size_t) p.n); play(L, p, l); play(R, p, r); for (int i = 0; i < p.n; i++) { l[(size_t) i] = p.l[(size_t) i] - l[(size_t) i]; r[(size_t) i] = p.r[(size_t) i] - r[(size_t) i]; }
            for (size_t i : p.hits) { if (hits[i].hidden) continue; const auto &x = L[(size_t) hits[i].kind], &y = R[(size_t) hits[i].kind]; const int n = std::min((int) x.size(), (int) (rate * .06)); const int64_t at = place[i] - p.from; const int far = (int) (rate * (round ? .0015 : .006)); if (at - far < 0 || at + n + far >= p.n) continue; double best = -1e9, power = 1e-9; int by = 0; for (int k = 0; k < n; k++) power += (double) x[(size_t) k] * x[(size_t) k] + (double) y[(size_t) k] * y[(size_t) k];
                std::vector<float> ol((size_t) (n + 2 * far)), or_((size_t) (n + 2 * far)); for (int k = 0; k < n + 2 * far; k++) { const auto q = (size_t) (at - far + k); ol[(size_t) k] = l[q]; or_[(size_t) k] = r[q]; if (const int m = k - far; m >= 0 && m < (int) x.size()) { ol[(size_t) k] += x[(size_t) m] * gain[i]; or_[(size_t) k] += y[(size_t) m] * gain[i]; } }
                for (int d = -far; d <= far; d++) { float s = 0; const float *u = ol.data() + far + d, *v = or_.data() + far + d; for (int k = 0; k < n; k++) s += u[k] * x[(size_t) k] + v[k] * y[(size_t) k]; if (s > best) { best = s; by = d; } }
                double own = 1e-9; for (int k = 0; k < n; k++) { const auto q = (size_t) (far + by + k); own += (double) ol[q] * ol[q] + (double) or_[q] * or_[q]; } match[i] = std::max(0., best) / std::sqrt(own * power); place[i] += by; gain[i] = (float) clampTo(best / power, .04, 2.5); } }); guess();
    }
    out.hits = hits; double alike = 0, count = 0; for (int k = 0; k < kDrumKinds; k++) {
        const auto& v = of[(size_t) k]; if (v.empty()) continue; std::vector<double> m, g; for (size_t i : v) if (match[i] > 0) { m.push_back(match[i]); g.push_back(gain[i]); } if (m.empty()) continue; const double same = middle(m); alike += same * (double) std::min<size_t>(20, m.size()); count += (double) std::min<size_t>(20, m.size()); const double usual = std::max(.05, middle(g)); std::vector<OwnKit::Shot> shots;
        const auto finish = [&](Samples l, Samples r, double scale) { const size_t n = l.size(); double e = 0, most = 0; for (size_t i = 0; i < n; i++) most = std::max({ most, (double) std::abs(l[i]), (double) std::abs(r[i]) }); if (most < 1e-5) return; size_t end = n; const size_t w = (size_t) (rate * .01); while (end > w * 2) { e = 0; for (size_t i = end - w; i < end; i++) e = std::max({ e, (double) std::abs(l[i]), (double) std::abs(r[i]) }); if (e > most * .004) break; end -= w; } l.resize(end); r.resize(end); const size_t fade = std::min(end / 3, (size_t) (rate * .03)); for (size_t i = 0; i < fade; i++) { const float f = (float) i / (float) fade; l[end - 1 - i] *= f; r[end - 1 - i] *= f; } for (int i = 0; i < std::min<int>(lead / 2, (int) end); i++) { const float f = (float) i / (float) (lead / 2); l[(size_t) i] *= f; r[(size_t) i] *= f; } for (auto& x : l) x = (float) (x * scale); for (auto& x : r) x = (float) (x * scale); shots.push_back({ std::move(l), std::move(r) }); };
        if (same > .8 || v.size() < 3) finish(L[(size_t) k], R[(size_t) k], usual);
        else {      // played by hand: every hit is different. The clearest few are used in turn, with all other drums taken away from them
            std::vector<std::pair<double, size_t>> clear; for (size_t i : v) if (match[i] > 0 && gain[i] > usual * .7) { double crowd = 0; for (size_t j = 0; j < hits.size(); j++) if (j != i && std::abs(hits[j].at - hits[i].at) < .18) crowd += hits[j].level * (hits[j].at > hits[i].at + .02 ? 1.5 : 1); clear.push_back({ match[i] / (1 + crowd * .4), i }); } std::sort(clear.rbegin(), clear.rend());
            for (auto& [w, i] : clear) { if (shots.size() >= 4) break; for (auto& p : pieces) { const int64_t at = place[i] - p.from; const int n = (int) L[(size_t) k].size(); if (at < 0 || at + n > p.n) continue; Samples l((size_t) p.n), r((size_t) p.n); play(L, p, l); play(R, p, r); Samples x((size_t) n), y((size_t) n); for (int q = 0; q < n; q++) { const auto z = (size_t) (at + q); x[(size_t) q] = p.l[z] - l[z] + L[(size_t) k][(size_t) q] * gain[i]; y[(size_t) q] = p.r[z] - r[z] + R[(size_t) k][(size_t) q] * gain[i]; }
                    // after its first moment, what is left of other drums is held down to the shape of the usual hit
                    const int w2 = (int) (rate * .012); double held = 1; for (int q = 0; q < n; q += w2) { double e = 1e-12, u = 1e-12; for (int z = q; z < std::min(n, q + w2); z++) { e += (double) x[(size_t) z] * x[(size_t) z] + (double) y[(size_t) z] * y[(size_t) z]; u += ((double) L[(size_t) k][(size_t) z] * L[(size_t) k][(size_t) z] + (double) R[(size_t) k][(size_t) z] * R[(size_t) k][(size_t) z]) * gain[i] * gain[i]; } const double want = std::min(1., std::sqrt(u / e) * 1.9), g0 = q ? held : 1; held = q < (int) (rate * .03) ? 1 : want; for (int z = q; z < std::min(n, q + w2); z++) { const float f = (float) (g0 + (held - g0) * (z - q) / w2); x[(size_t) z] *= f; y[(size_t) z] *= f; } }
                    finish(std::move(x), std::move(y), usual / std::max(.05f, gain[i])); break; } }
            if (shots.empty()) finish(L[(size_t) k], R[(size_t) k], usual);
        }
        if (!shots.empty()) out.kit.shots[drumKinds[(size_t) k]] = std::move(shots);
        for (size_t i : v) { out.hits[i].at = std::max(0., (double) (place[i] + lead) / rate); out.hits[i].level = match[i] > 0 || hits[i].hidden ? clampTo(gain[i] / usual, .04, 1.3) : clampTo(hits[i].level, .04, 1.3); }
    }
    out.same = count > 0 ? alike / count : 0; return out;
}

} // namespace wb
