#include "OwnSound.h"
#include "Fourier.h"
#include "Generators.h"

namespace wb {

// ---------------------------------------------------------------- the instrument

namespace {

constexpr int kTable = 8192;

// One wave of the instrument at each of its moments, for one key.
struct KeyTables { std::array<Samples, OwnTone::moments> wave; };

double levelOf(const OwnTone& t, int overtone, int moment) {        // between the overtones that are written down, a straight line
    const auto& o = OwnTone::overtone; const auto m = (size_t) moment; if (overtone >= o.back()) return t.level.back()[m] - 24 * std::log2((double) overtone / o.back());
    size_t i = 0; while (o[i + 1] <= overtone) i++; if (o[i] == overtone) return t.level[i][m]; const double f = std::log((double) overtone / o[i]) / std::log((double) o[i + 1] / o[i]); return t.level[i][m] * (1 - f) + t.level[i + 1][m] * f;
}

KeyTables tablesFor(const OwnTone& t, double hz, double bright, Rate rate) {
    static const Fourier<float> f(kTable); KeyTables k; const int most = std::min(kTable / 8, (int) (std::min(rate.perSecond * .455, 18500.) / hz));
    for (int m = 0; m < OwnTone::moments; m++) {
        std::vector<float> re((size_t) kTable, 0.f), im((size_t) kTable, 0.f);
        for (int h = 1; h <= most; h++) { const double db = levelOf(t, h, m) + t.bodyAt(h * hz) + bright * 6 * std::log2(std::max(.25, h * hz / 700)) * (h * hz > 700 || bright > 0 ? 1 : .3); im[(size_t) h] = (float) -decibels(std::max(-120., db)); }
        f.backward(re.data(), im.data()); k.wave[(size_t) m] = Samples(re.begin(), re.end()); k.wave[(size_t) m].push_back(re[0]);
    }
    return k;
}

} // namespace

void playOwnTone(const Canvas& out, const std::vector<Note>& notes, double step, const OwnTone& t, const ToneKnobs& knobs, double tuning, Rate rate, BuildControl* control) {
    const double SR = rate.perSecond; std::map<int, KeyTables> tables; Random random(17); constexpr auto& at = OwnTone::moment;
    const int voices = std::clamp(knobs.thick > .05 && t.voices < 5 ? (knobs.thick > .5 ? 7 : 5) : knobs.thick < -.5 ? 1 : t.voices, 1, 9); const double detune = voices == 1 ? 0 : std::max(4., t.detune) * std::pow(2.5, knobs.thick), width = voices == 1 ? 0 : clampTo(t.width + knobs.thick * .5, 0, 1);
    const double attack = knobs.attack > 0 ? .25 * knobs.attack * knobs.attack : 0, release = std::max(.012, t.release * std::pow(6, knobs.release));
    for (size_t q = 0; q < notes.size(); q++) {
        if (control) { if (control->cancelled) throw BuildCancelled(); if (q % 40 == 0) control->percent = (int) (100 * q / notes.size()); }
        const auto& n = notes[q]; const double pitch = n.pitch + knobs.octave * 12 + tuning / 100, hz = noteFrequency(pitch); if (hz < 10 || hz > SR * .4) continue;
        const int key = (int) roundHalfUp(pitch * 4); auto found = tables.find(key); if (found == tables.end()) found = tables.emplace(key, tablesFor(t, hz, knobs.bright, rate)).first; const auto& wave = found->second.wave;
        const int start = (int) roundHalfUp(n.start * step * SR), hold = std::max(rate.count(500), (int) roundHalfUp(n.length * step * SR)), N = std::min(out.length - start, hold + (int) (release * SR * 1.7)); if (start < 0 || N <= 0) continue;
        const double loud = std::pow(clampTo(n.strength / 110, .05, 1.2), 1.3) * .12 / std::sqrt((double) voices); const double fall = std::exp(-1 / (release * SR * .3));
        struct Voice { double place, step; float l, r; }; std::array<Voice, 9> v; for (int u = 0; u < voices; u++) { const double sp = voices > 1 ? (double) u / (voices - 1) * 2 - 1 : 0, pan = sp * width * (u % 2 ? 1 : -1); v[(size_t) u] = { voices > 1 ? random.next() * kTable : 0, hz * std::pow(2, sp * detune / 1200) / SR * kTable, (float) std::sqrt(1 - pan), (float) std::sqrt(1 + pan) }; }
        double env = 1; size_t m = 0; const int in = std::max(rate.count(24), (int) (attack * SR)); float *L = out.left + start, *R = out.right ? out.right + start : nullptr; constexpr int piece = 32;
        for (int i = 0; i < N; i += piece) {
            const double s = i / SR; while (m + 2 < at.size() && s >= at[m + 1]) m++; const float x = (float) clampTo((s - at[m]) / (at[m + 1] - at[m]), 0, 1); const float *a = wave[m].data(), *b = wave[m + 1].data(); const int e = std::min(piece, N - i);
            float l[piece] = {}, r[piece] = {};
            for (int u = 0; u < voices; u++) { auto& o = v[(size_t) u]; double p = o.place; for (int k = 0; k < e; k++) { const int j = (int) p; const float f = (float) (p - j), y0 = a[j] + (a[j + 1] - a[j]) * f, y1 = b[j] + (b[j + 1] - b[j]) * f, y = y0 + (y1 - y0) * x; l[k] += y * o.l; r[k] += y * o.r; p += o.step; if (p >= kTable) p -= kTable; } o.place = p; }
            for (int k = 0; k < e; k++) { if (i + k >= hold) env *= fall; const float g = (float) (loud * env * (i + k < in ? (i + k + 1.) / in : 1)); L[i + k] += l[k] * g; if (R) R[i + k] += r[k] * g; }
        }
    }
}

// ---------------------------------------------------------------- the kit

// The same sound this many semitones higher or lower, just as long and at the same rate: every tone in it is moved to its new place
static OwnKit::Shot moved(const OwnKit::Shot& s, double semitones, Rate rate) {
    const double up = std::pow(2, semitones / 12) - 1; int N = 2048; while (N < rate.perSecond * .035) N *= 2; const int hop = N / 4, length = (int) s.left.size(); const Fourier<float> fourier(N); OwnKit::Shot o { Samples((size_t) length, 0.f), Samples((size_t) length, 0.f) };
    std::vector<float> w((size_t) N), turn((size_t) N / 2 + 2, 0.f), size((size_t) N / 2 + 1); for (int i = 0; i < N; i++) w[(size_t) i] = (float) std::sqrt(.5 - .5 * fdlibm::cos(kTau * i / N)); std::vector<int> lead, before;
    for (int a = -N + hop, first = 1; a < length; a += hop, first = 0) {
        std::vector<float> re((size_t) N, 0.f), im = re, re2 = re, im2 = re; for (int i = 0; i < N; i++) if (a + i >= 0 && a + i < length) { re[(size_t) i] = s.left[(size_t) (a + i)] * w[(size_t) i]; im[(size_t) i] = s.right[(size_t) (a + i)] * w[(size_t) i]; } fourier.forward(re.data(), im.data());
        const auto mirror = [&](int k) { return (size_t) ((N - k) % N); }; for (int k = 0; k <= N / 2; k++) size[(size_t) k] = re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k] + re[mirror(k)] * re[mirror(k)] + im[mirror(k)] * im[mirror(k)];
        std::vector<int> peaks; for (int k = 2; k < N / 2 - 1; k++) { const float x = size[(size_t) k]; if (x > size[(size_t) k - 1] && x >= size[(size_t) k + 1] && x > size[(size_t) k - 2] && x >= size[(size_t) k + 2] && x > 1e-12f) peaks.push_back(k); }
        std::vector<float> now(turn.size(), 0.f); for (size_t j = 0; j < peaks.size(); j++) {
            const int k = peaks[j], from = j ? (peaks[j - 1] + k) / 2 + 1 : 1, to = j + 1 < peaks.size() ? (k + peaks[j + 1]) / 2 : N / 2 - 1; const double x = std::log(size[(size_t) k - 1] + 1e-20), y = std::log(size[(size_t) k] + 1e-20), z = std::log(size[(size_t) k + 1] + 1e-20), exact = k + clampTo(.5 * (x - z) / (x - 2 * y + z - 1e-12), -.5, .5), by = exact * up; const int whole = (int) std::lround(by);
            const double angle = first ? 0 : std::fmod(turn[(size_t) k] + kTau * by * hop / N, kTau); for (int i = from; i <= to; i++) now[(size_t) i] = (float) angle; const auto c = (float) fdlibm::cos(angle), d = (float) fdlibm::sin(angle);
            for (int i = from; i <= to; i++) { const int t = i + whole; if (t < 1 || t >= N / 2) continue; const auto p = (size_t) i, q = mirror(i), u = (size_t) t, v = mirror(t); re2[u] += re[p] * c - im[p] * d; im2[u] += re[p] * d + im[p] * c; re2[v] += re[q] * c + im[q] * d; im2[v] += im[q] * c - re[q] * d; }
        }
        turn = std::move(now); fourier.backward(re2.data(), im2.data()); for (int i = 0; i < N; i++) if (a + i >= 0 && a + i < length) { o.left[(size_t) (a + i)] += re2[(size_t) i] * w[(size_t) i] / (float) (2 * N); o.right[(size_t) (a + i)] += im2[(size_t) i] * w[(size_t) i] / (float) (2 * N); }
    }
    return o;
}

static void playKeys(const Canvas& out, const std::vector<Note>& notes, double step, const OwnKit& kit, Rate rate, BuildControl* control) {
    std::map<std::pair<int, int>, OwnKit::Shot> made; for (auto& n : notes) {
        if (control && control->cancelled) throw BuildCancelled(); const int key = (int) std::lround(n.pitch); auto f = kit.keyed.find(key); const OwnKit::Shot* s = nullptr; const auto pick = [&](const std::vector<OwnKit::Shot>& v) { return &v[(size_t) std::clamp(n.take, 0, (int) v.size() - 1)]; };
        if (f != kit.keyed.end()) s = pick(f->second); else { auto& m = made[{ key, n.take }]; if (m.left.empty()) { auto near = kit.keyed.begin(); for (auto i = kit.keyed.begin(); i != kit.keyed.end(); ++i) if (std::abs(i->first - key) < std::abs(near->first - key)) near = i; m = moved(*pick(near->second), key - near->first, rate); } s = &m; }       // a key without a sound of its own borrows its neighbour's, moved to the right pitch
        const int at = (int) roundHalfUp((n.start * step - OwnKit::keyedLead) * rate.perSecond), length = (int) s->left.size(); const auto g = (float) std::pow(n.strength / 110, 1.5); for (int i = std::max(0, -at); i < length && at + i < out.length; i++) { out.left[at + i] += s->left[(size_t) i] * g; out.right[at + i] += s->right[(size_t) i] * g; }
    }
}

void playOwnKit(const Canvas& out, const std::vector<Note>& notes, double step, const OwnKit& kit, const DrumKit& others, Rate rate, BuildControl* control) {
    if (!kit.keyed.empty()) return playKeys(out, notes, step, kit, rate, control);
    std::vector<Note> rest; std::map<Drum, size_t> turn; struct { bool on = false; int at = 0; const OwnKit::Shot* shot = nullptr; double gain = 0; } last;
    for (auto& n : notes) {
        if (control && control->cancelled) throw BuildCancelled(); const Drum d = drumFor(n.pitch); const auto f = kit.shots.find(d); if (f == kit.shots.end() || f->second.empty()) { rest.push_back(n); continue; }
        const auto& s = f->second[turn[d]++ % f->second.size()]; const int at = (int) roundHalfUp((n.start * step - OwnKit::lead) * rate.perSecond), length = (int) s.left.size(); const double g = std::pow(n.strength / 110, 1.5);
        if ((d == Drum::hat || d == Drum::openHat) && last.on) {        // a hi-hat closes when it is struck again
            const int fade = rate.count(300); const int end = std::min(out.length, last.at + (int) last.shot->left.size()); for (int i = std::max(0, at); i < end; i++) { const double q = std::max(0., 1 - (double) (i - at) / fade); const auto k = (size_t) (i - last.at); out.left[i] -= (float) (last.shot->left[k] * last.gain * (1 - q)); out.right[i] -= (float) (last.shot->right[k] * last.gain * (1 - q)); } last.on = false;
        }
        for (int i = std::max(0, -at); i < length && at + i < out.length; i++) { out.left[at + i] += (float) (s.left[(size_t) i] * g); out.right[at + i] += (float) (s.right[(size_t) i] * g); }
        if (d == Drum::openHat) last = { true, at, &s, g };
    }
    if (rest.empty()) return;       // a drum the stem never had is worked out, at a strength that fits the others
    double loudest = 0; for (auto& [d, v] : kit.shots) for (auto& s : v) for (float x : s.left) loudest = std::max(loudest, (double) std::abs(x)); Samples l((size_t) out.length, 0.f), r((size_t) out.length, 0.f); placeDrums({ l.data(), r.data(), out.length }, rest, step * rate.perSecond, others, rate, control);
    const float g = (float) (loudest > 0 ? loudest : 1); for (int i = 0; i < out.length; i++) { out.left[i] += l[(size_t) i] * g; out.right[i] += r[(size_t) i] * g; }
}

// ---------------------------------------------------------------- following a stem

double Course::centre(int b) { return 45 * std::pow(15500 / 45., b / (double) (bands - 1)); }

namespace {

// Takes a sound apart into short overlapping pieces, about 46 ms long and 11.6 ms apart at any rate.
struct Slicer {
    explicit Slicer(double rate) : size([&] { int n = 1; while (n < rate * .0465 - 1) n *= 2; return n; }()), span(std::min(size, (int) std::lround(rate * 4 / Course::perSecond))), fourier(size), window((size_t) span) {
        for (int i = 0; i < span; i++) window[(size_t) i] = (float) std::sqrt(.5 - .5 * fdlibm::cos(kTau * (i + .5) / span)); weight.assign((size_t) (size / 2 + 1), {}); 
        for (int i = 1; i <= size / 2; i++) { const double hz = i * rate / size; int b = 0; while (b < Course::bands - 2 && Course::centre(b + 1) < hz) b++; const double a = std::log(Course::centre(b)), c = std::log(Course::centre(b + 1)); weight[(size_t) i] = { b, (float) clampTo((std::log(hz) - a) / (c - a), 0, 1) }; }
    }
    const int size, span; const Fourier<float> fourier; Samples window; struct Between { int band; float up; }; std::vector<Between> weight;
    void powers(const float* re, const float* im, double* to) const { std::fill(to, to + Course::bands, 0.); for (int i = 1; i < size / 2; i++) { const auto u = (size_t) i, v = (size_t) (size - i); const double p = re[u] * re[u] + im[u] * im[u] + re[v] * re[v] + im[v] * im[v]; const auto& w = weight[u]; to[w.band] += p * (1 - w.up); to[w.band + 1] += p * w.up; } }
};
int64_t momentAt(int t, double rate) { return (int64_t) std::llround(t / Course::perSecond * rate); }

void slice(const PartAudio& a, int64_t shift, int t, const Slicer& s, std::vector<float>& re, std::vector<float>& im, std::vector<float>& room) {
    std::fill(re.begin(), re.end(), 0.f); std::fill(im.begin(), im.end(), 0.f); const int64_t from = momentAt(t, a.rate) - s.span / 2 - shift, a0 = std::max<int64_t>(0, from), a1 = std::min(a.length(), from + s.span); if (a1 <= a0) return; const int n = (int) (a1 - a0), off = (int) (a0 - from);
    for (int c = 0; c < 2; c++) { const float* x = a.read(a.oneChannel() ? 0 : c, a0, n, room.data()); auto& to = c ? im : re; for (int i = 0; i < n; i++) to[(size_t) (off + i)] = x[i] * s.window[(size_t) (off + i)]; }
}

} // namespace

Course courseOf(const PartAudio& a, int64_t shift, double seconds, BuildControl* control) {
    const Slicer s(a.rate); Course c; const int count = std::max(1, (int) std::ceil(seconds * Course::perSecond)); std::vector<double> p((size_t) count * Course::bands); std::vector<float> re((size_t) s.size), im((size_t) s.size), room((size_t) s.span); double top = 1e-12;
    for (int t = 0; t < count; t++) { if (control && control->cancelled) throw BuildCancelled(); slice(a, shift, t, s, re, im, room); s.fourier.forward(re.data(), im.data()); s.powers(re.data(), im.data(), &p[(size_t) t * Course::bands]); for (int b = 0; b < Course::bands; b++) top = std::max(top, p[(size_t) t * Course::bands + (size_t) b]); }
    c.level.resize(p.size()); for (size_t i = 0; i < p.size(); i++) c.level[i] = (uint8_t) clampTo(std::round(255 + 20 * std::log10(p[i] / top + 1e-14)), 0, 255); return c;
}

void follow(PartAudio& a, const Course& course, double amount, BuildControl* control) {
    const int count = course.count(); if (count < 2 || amount <= 0 || a.length() < 2) return; const Slicer s(a.rate); const auto n = a.length(); if (a.right.empty()) a.right = a.left;
    // both as they are, first: how loud each range is on the whole says how the two compare
    std::vector<double> mine((size_t) count * Course::bands); std::vector<float> re((size_t) s.size), im((size_t) s.size), room((size_t) s.span); for (int t = 0; t < count; t++) { if (control && control->cancelled) throw BuildCancelled(); slice(a, 0, t, s, re, im, room); s.fourier.forward(re.data(), im.data()); s.powers(re.data(), im.data(), &mine[(size_t) t * Course::bands]); }
    double sumMine = 1e-12, sumStem = 1e-12, top = 1e-12; const auto stem = [&](size_t i) { return course.level[i] ? std::pow(10., (course.level[i] - 255) / 20.) : 0.; }; for (size_t i = 0; i < mine.size(); i++) { sumMine += mine[i]; sumStem += stem(i); top = std::max(top, stem(i)); }
    const double even = sumStem / sumMine, floor = top * 1e-6; std::vector<float> gain(mine.size()); for (size_t i = 0; i < mine.size(); i++) gain[i] = (float) clampTo(10 * std::log10((stem(i) + floor) / (mine[i] * even + floor)), -36, 15);
    // quick to rise, a little slower to fall, so that nothing flutters
    for (int b = 0; b < Course::bands; b++) for (int t = 1; t < count; t++) { auto& x = gain[(size_t) t * Course::bands + (size_t) b]; const float before = gain[(size_t) (t - 1) * Course::bands + (size_t) b]; x = x > before ? before + (x - before) * .85f : before + (x - before) * .5f; }
    Samples L((size_t) n, 0.f), R((size_t) n, 0.f); std::vector<float> weight((size_t) n, 0.f);
    for (int t = 0; t < count; t++) {
        if (control && control->cancelled) throw BuildCancelled(); slice(a, 0, t, s, re, im, room); s.fourier.forward(re.data(), im.data()); const float* g = &gain[(size_t) t * Course::bands];
        for (int i = 1; i <= s.size / 2; i++) { const auto& w = s.weight[(size_t) i]; const float k = (float) std::exp((g[w.band] * (1 - w.up) + g[w.band + 1] * w.up) * amount * .11512925); const auto u = (size_t) i, v = (size_t) (s.size - i); re[u] *= k; im[u] *= k; if (u != v) { re[v] *= k; im[v] *= k; } }
        s.fourier.backward(re.data(), im.data()); const int64_t from = momentAt(t, a.rate) - s.span / 2; const float scale = 1.f / (float) s.size;
        for (int i = 0; i < s.span; i++) { const int64_t q = from + i; if (q < 0 || q >= n) continue; const float w = s.window[(size_t) i]; L[(size_t) q] += re[(size_t) i] * w * scale; R[(size_t) q] += im[(size_t) i] * w * scale; weight[(size_t) q] += w * w; }
    }
    for (size_t i = 0; i < (size_t) n; i++) { const float w = weight[i] > .05f ? 1 / weight[i] : 0; L[i] *= w; R[i] *= w; } a.left = std::move(L); a.right = std::move(R);
}

} // namespace wb
