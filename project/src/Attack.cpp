#include "Attack.h"
#include "Fourier.h"
#include "NoteModel.h"

#include <algorithm>
#include <cmath>

namespace wb {

Attacks::Attacks(const PartAudio& a, int64_t shift, double seconds, BuildControl* control) {
    const double rate = a.rate; const int count = std::max(1, (int) std::ceil(seconds * perSecond)), span = (int) std::lround(.0075 * rate); int size = 64; while (size < span) size *= 2; const Fourier<float> f(size);
    std::vector<float> window; for (int i = 0; i < span; i++) window.push_back((float) (.5 - .5 * std::cos(kTau * (i + .5) / span)));
    constexpr int bands = 7; const double edges[bands + 1] = { 30, 220, 500, 1100, 2400, 5000, 9500, 16000 }; int from[bands + 1]; for (int b = 0; b <= bands; b++) from[b] = std::clamp((int) std::lround(edges[b] / rate * size), 1, size / 2);
    std::vector<float> level((size_t) count * bands, 0.f); const int piece = 4000;
    inPieces((size_t) ((count + piece - 1) / piece), [&](size_t p) {
        if (control && control->cancelled) throw BuildCancelled {}; std::vector<float> re((size_t) size), im((size_t) size), room((size_t) span);
        for (int t = (int) p * piece; t < std::min(count, (int) (p + 1) * piece); t++) {
            const int64_t at = (int64_t) std::llround(t / perSecond * rate) - span / 2 - shift, a0 = std::max<int64_t>(0, at), a1 = std::min(a.length(), at + span); if (a1 - a0 < 2) continue; std::fill(re.begin(), re.end(), 0.f); std::fill(im.begin(), im.end(), 0.f); const int n = (int) (a1 - a0), off = (int) (a0 - at);
            for (int c = 0; c < (a.oneChannel() ? 1 : 2); c++) { const float* x = a.read(c, a0, n, room.data()); auto& to = c ? im : re; for (int i = 0; i < n; i++) to[(size_t) (off + i)] = x[i] * window[(size_t) (off + i)]; }
            f.forward(re.data(), im.data()); for (int b = 0; b < bands; b++) { float s = 0; for (int i = from[b]; i < std::max(from[b] + 1, from[b + 1]); i++) { const auto u = (size_t) i, v = (size_t) (size - i); s += re[u] * re[u] + im[u] * im[u] + re[v] * re[v] + im[v] * im[v]; } level[(size_t) t * bands + (size_t) b] = s; }
        }
    });
    // the loudness of each band against its own loud moments; what counts is how fast it rises
    std::array<float, bands> top {}; for (int b = 0; b < bands; b++) { std::vector<float> v; for (int t = 0; t < count; t += 4) v.push_back(level[(size_t) t * bands + (size_t) b]); const auto q = (std::ptrdiff_t) (v.size() * 98 / 100); std::nth_element(v.begin(), v.begin() + q, v.end()); top[(size_t) b] = std::max(1e-12f, v[(size_t) q]); }
    for (int t = 0; t < count; t++) for (int b = 0; b < bands; b++) { auto& x = level[(size_t) t * bands + (size_t) b]; x = std::log(1 + 300 * x / top[(size_t) b]); }
    rise.assign((size_t) count, 0.f); for (int t = 3; t < count - 1; t++) { float s = 0; for (int b = 0; b < bands; b++) { const auto v = [&](int k) { return level[(size_t) (t + k) * bands + (size_t) b]; }; s += std::max(0.f, (v(1) + v(0)) * .5f - (v(-2) + v(-3)) * .5f); } rise[(size_t) t] = s; }
    std::vector<float> v = rise; const auto q = (std::ptrdiff_t) (v.size() * 9 / 10); std::nth_element(v.begin(), v.begin() + q, v.end()); usual = v[(size_t) q];
}

double Attacks::near(double s, double before, double after) const {
    const int a = std::max(1, (int) std::ceil((s - before) * perSecond)), b = std::min((int) rise.size() - 2, (int) std::floor((s + after) * perSecond)); float best = 0; int at = -1;
    for (int i = a; i <= b; i++) { const auto k = (size_t) i; if (rise[k] < rise[k - 1] || rise[k] < rise[k + 1]) continue; const float far = (float) std::abs(i / perSecond - s) / (float) std::max(before, after), v = rise[k] * (1 - .5f * far); if (v > best) { best = v; at = i; } }
    if (at < 0 || rise[(size_t) at] < std::max(.35f, usual * .6f)) return s;
    const float l = rise[(size_t) at - 1], c = rise[(size_t) at], r = rise[(size_t) at + 1], d = l - 2 * c + r; return (at + (d < -1e-6f ? std::clamp(.5f * (l - r) / d, -.5f, .5f) : 0.f)) / perSecond;
}

} // namespace wb
