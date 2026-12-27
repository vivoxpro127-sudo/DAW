#include "NoteModel.h"
#include "../thirdparty/basic-pitch/Numbers.h"
#include "Fourier.h"
#include "SmallNet.h"

#include <array>
#include <functional>
#include <mutex>
#include <thread>

namespace wb {

void inPieces(size_t n, const std::function<void(size_t)>& work) {
    const size_t helpers = std::min<size_t>(n, (size_t) std::clamp((int) std::thread::hardware_concurrency() - 1, 1, 4)); std::atomic<size_t> next { 0 }; std::mutex lock; std::exception_ptr trouble; std::vector<std::thread> t;
    for (size_t k = 0; k < helpers; k++) t.emplace_back([&] { for (size_t i; (i = next++) < n;) try { work(i); } catch (...) { const std::lock_guard l(lock); if (!trouble) trouble = std::current_exception(); next = n; } });
    for (auto& x : t) x.join();
    if (trouble) std::rethrow_exception(trouble);
}

// ---------------------------------------------------------------- the picture

// Each tone is listened to through a soft window that lasts 51.4 of its waves. A long stretch of sound is taken apart once;
// every tone then only needs the few frequencies around it.
TonePicture drawTones(const PartAudio& a, int64_t shift, double seconds, BuildControl* control) {
    const double rate = a.rate, Q = 1 / (std::pow(2, 1 / 36.) - 1), reach = Q / 27.5 / 2; TonePicture out; out.count = std::max(1, (int) std::ceil(seconds * kPicturesPerSecond)); out.power.assign((size_t) out.count * kTonesInPicture, 0.f);
    int size = 1; while (size < rate * 5) size *= 2;
    const double length = size / rate, step = length - 2 * reach - .02; const Fourier<float> whole(size);
    struct Tone { int centre, half, points; std::vector<float> weight; }; std::vector<Tone> tones; std::array<std::unique_ptr<Fourier<float>>, 24> small;
    for (int k = 0; k < kTonesInPicture; k++) {
        const double f = 27.5 * std::pow(2, k / 36.), lasts = Q / f; Tone t { (int) std::lround(f * length), (int) std::ceil(6 * length / lasts), 2, {} }; if (f > rate * .49) { t.half = 0; tones.push_back(t); continue; }
        int bits = 1; while (t.points <= 2 * t.half + 1) { t.points *= 2; bits++; } if (!small[(size_t) bits]) small[(size_t) bits] = std::make_unique<Fourier<float>>(t.points);
        for (int i = -t.half; i <= t.half; i++) { const double x = ((t.centre + i) / length - f) * lasts, s = std::abs(x) < 1e-9 ? 1 : std::abs(std::abs(x) - 1) < 1e-9 ? .5 : std::sin(kPi * x) / (kPi * x * (1 - x * x)); t.weight.push_back((float) (s * std::sqrt(std::ceil(Q * 22050 / f)) / size)); }
        tones.push_back(std::move(t));
    }
    const int pieces = std::max(1, (int) std::ceil(seconds / step));
    inPieces((size_t) pieces, [&](size_t piece) {
        if (control && control->cancelled) throw BuildCancelled {};
        const double begin = (double) piece * step, from = begin - reach - .01; const int64_t first = (int64_t) std::floor(from * rate); const double origin = (double) first / rate;
        std::vector<float> re((size_t) size), im((size_t) size), room((size_t) size), x, y; const int64_t a0 = std::max<int64_t>(0, first - shift), a1 = std::min(a.length(), first - shift + size); if (a1 <= a0) return;
        const int m = (int) (a1 - a0); const auto at = (std::ptrdiff_t) (a0 - (first - shift)); { const float* l = a.read(0, a0, m, room.data()); std::copy(l, l + m, re.begin() + at); } { const float* r = a.read(a.oneChannel() ? 0 : 1, a0, m, room.data()); std::copy(r, r + m, im.begin() + at); }
        float top = 0; for (int i = 0; i < size; i++) top = std::max({ top, std::abs(re[(size_t) i]), std::abs(im[(size_t) i]) }); if (top < 1e-6f) return;
        whole.forward(re.data(), im.data());
        const int t0 = (int) std::ceil(begin * kPicturesPerSecond), t1 = std::min(out.count, (int) std::ceil((begin + step) * kPicturesPerSecond));
        for (int k = 0; k < kTonesInPicture; k++) {
            const auto& t = tones[(size_t) k]; if (!t.half) continue;
            for (int side = 0; side < 2; side++) {          // both channels were taken apart in one go: left as the real part, right as the imaginary part
                x.assign((size_t) t.points, 0); y.assign((size_t) t.points, 0);
                for (int i = -t.half; i <= t.half; i++) {
                    const int p = t.centre + i; if (p < 1 || p >= size / 2) continue; const auto u = (size_t) p, v = (size_t) (size - p), to = (size_t) ((i + t.points) % t.points); const float w = t.weight[(size_t) (i + t.half)] * .5f;
                    if (side == 0) { x[to] = (re[u] + re[v]) * w; y[to] = (im[u] - im[v]) * w; } else { x[to] = (im[u] + im[v]) * w; y[to] = (re[v] - re[u]) * w; }
                }
                int bits = 0; while ((1 << bits) < t.points) bits++;
                small[(size_t) bits]->backward(x.data(), y.data()); const int mask = t.points - 1;
                for (int n = t0; n < t1; n++) {
                    const double place = (n / kPicturesPerSecond - origin) / length * t.points; const int j = (int) std::floor(place); const float f = (float) (place - j);
                    const auto between = [&](const std::vector<float>& s) { const float b = s[(size_t) ((j - 1) & mask)], c = s[(size_t) (j & mask)], d = s[(size_t) ((j + 1) & mask)], e = s[(size_t) ((j + 2) & mask)]; return c + f * .5f * (d - b + f * (2 * b - 5 * c + 4 * d - e + f * (3 * (c - d) + e - b))); };
                    const float u = between(x), v = between(y); out.power[(size_t) n * kTonesInPicture + (size_t) k] += (u * u + v * v) * .5f;
                }
            }
        }
    });
    return out;
}

// ---------------------------------------------------------------- the network

using namespace basicPitch;

HeardNotes hearNotes(const TonePicture& p, BuildControl* control) {
    constexpr int wide = 172, edge = 15, step = wide - 2 * edge;                                // two seconds at a time, as it was taught
    static constexpr std::array<int, 8> overtones { -36, 0, 36, 57, 72, 84, 93, 101 };          // half the pitch, the pitch itself, twice... seven times
    HeardNotes h; h.count = p.count; h.sounding.assign((size_t) p.count * kKeys, 0.f); h.starting = h.sounding; h.line.assign((size_t) p.count * kTonesOfKeys, 0.f);
    inPieces((size_t) ((p.count + step - 1) / step), [&](size_t piece) {
        if (control && control->cancelled) throw BuildCancelled {};
        const int from = (int) piece * step - edge; std::vector<float> level((size_t) wide * kTonesInPicture); float low = 1e9f, high = -1e9f;
        for (int t = 0; t < wide; t++) { const int s = from + t; const float* r = s >= 0 && s < p.count ? p.at(s) : nullptr; float* o = level.data() + (size_t) t * kTonesInPicture; for (int k = 0; k < kTonesInPicture; k++) { o[k] = 10 * std::log10((r ? r[k] : 0) + 1e-10f); low = std::min(low, o[k]); high = std::max(high, o[k]); } }
        if (high < -60) return;                                 // silence
        for (auto& x : level) x = (x - low) / std::max(1e-6f, high - low) * pictureTimes + pictureAdd;
        Sheet tones(8, wide, kTonesOfKeys); for (int l = 0; l < 8; l++) for (int t = 0; t < wide; t++) { const float* r = level.data() + (size_t) t * kTonesInPicture; float* o = tones.row(l, t); for (int k = 0; k < kTonesOfKeys; k++) { const int s = k + overtones[(size_t) l]; o[k] = s >= 0 && s < kTonesInPicture ? r[s] : 0; } }
        Sheet a(8, wide, kTonesOfKeys), line(1, wide, kTonesOfKeys); layer(tones, a, lineA, lineAAdd, 3, 39); onlyAboveZero(a); layer(a, line, lineB, lineBAdd, 5, 5); zeroToOne(line);
        Sheet b(32, wide, kKeys), notes(1, wide, kKeys); layerOfKeys(line, b, notesA, notesAAdd, 7, 7); onlyAboveZero(b); layer(b, notes, notesB, notesBAdd, 7, 3); zeroToOne(notes);
        Sheet c(32, wide, kKeys), both(33, wide, kKeys), starts(1, wide, kKeys); layerOfKeys(tones, c, startsA, startsAAdd, 5, 5); onlyAboveZero(c);
        for (int t = 0; t < wide; t++) { std::copy_n(notes.row(0, t), kKeys, both.row(0, t)); for (int l = 0; l < 32; l++) std::copy_n(c.row(l, t), kKeys, both.row(l + 1, t)); } layer(both, starts, startsB, startsBAdd, 3, 3); zeroToOne(starts);
        for (int t = edge; t < wide - edge && from + t < p.count; t++) { const auto n = (size_t) (from + t); std::copy_n(notes.row(0, t), kKeys, h.sounding.data() + n * kKeys); std::copy_n(starts.row(0, t), kKeys, h.starting.data() + n * kKeys); std::copy_n(line.row(0, t), kTonesOfKeys, h.line.data() + n * kTonesOfKeys); }
    });
    return h;
}

} // namespace wb
