#include "SmallNet.h"

#if (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__)
 #define WB_WIDE __attribute__((target("avx2")))
#endif

namespace wb {
namespace {

constexpr int kBlock = Sheet::block;

// out[i] = sum of weight[k] * in[k][i], for n values. in may be read up to n rounded up to a whole block.
template <class T> inline __attribute__((always_inline)) void sumBody(float* out, const float* const* in, const float* weight, int taps, int n, T) {
    for (int at = 0; at < n; at += kBlock) {
        float acc[kBlock] = {}; for (int k = 0; k < taps; k++) { const float w = weight[k]; const float* x = in[k] + at; for (int i = 0; i < kBlock; i++) acc[i] += w * x[i]; }
        const int m = std::min(kBlock, n - at); for (int i = 0; i < m; i++) out[at + i] = acc[i];
    }
}
void sumPlain(float* o, const float* const* in, const float* w, int taps, int n) { sumBody(o, in, w, taps, n, 0); }
#ifdef WB_WIDE
WB_WIDE void sumWide(float* o, const float* const* in, const float* w, int taps, int n) { sumBody(o, in, w, taps, n, 0); }
const auto sumRows = [] { __builtin_cpu_init(); return __builtin_cpu_supports("avx2") ? sumWide : sumPlain; }();
#else
const auto sumRows = sumPlain;
#endif

} // namespace

// The usual layer of such a network: every result is a weighted sum of its surroundings, in all layers.
void layer(Sheet& in, Sheet& out, const float* weight, const float* add, int tall, int wide) {
    std::vector<const float*> rows((size_t) (in.layers * tall * wide));
    for (int o = 0; o < out.layers; o++) for (int t = 0; t < out.rows; t++) {
        size_t k = 0; for (int l = 0; l < in.layers; l++) for (int a = 0; a < tall; a++) for (int b = 0; b < wide; b++) rows[k++] = in.row(l, t + a - tall / 2) + b - wide / 2;
        float* r = out.row(o, t); sumRows(r, rows.data(), weight + (size_t) o * k, (int) k, out.length); for (int i = 0; i < out.length; i++) r[i] += add[o];
    }
}
// The same for layers that take steps of three tones, one semitone at a time. The tones are sorted into three rows first.
void layerOfKeys(Sheet& in, Sheet& out, const float* weight, const float* add, int tall, int wide) {
    const int left = (wide - 3) / 2; Sheet sorted(in.layers * 3, in.rows, in.length / 3); for (int l = 0; l < in.layers; l++) for (int t = 0; t < in.rows; t++) { const float* r = in.row(l, t); for (int p = 0; p < 3; p++) { float* s = sorted.row(l * 3 + p, t); for (int i = 0; i < in.length / 3; i++) s[i] = r[i * 3 + p]; } }
    std::vector<const float*> rows((size_t) (in.layers * tall * wide));
    for (int o = 0; o < out.layers; o++) for (int t = 0; t < out.rows; t++) {
        size_t k = 0; for (int l = 0; l < in.layers; l++) for (int a = 0; a < tall; a++) for (int b = 0; b < wide; b++) { const int tone = b - left, p = ((tone % 3) + 3) % 3; rows[k++] = sorted.row(l * 3 + p, t + a - tall / 2) + (tone - p) / 3; }
        float* r = out.row(o, t); sumRows(r, rows.data(), weight + (size_t) o * k, (int) k, out.length); for (int i = 0; i < out.length; i++) r[i] += add[o];
    }
}
void onlyAboveZero(Sheet& s) { for (int l = 0; l < s.layers; l++) for (int t = 0; t < s.rows; t++) { float* r = s.row(l, t); for (int i = 0; i < s.length; i++) r[i] = std::max(0.f, r[i]); } }
void zeroToOne(Sheet& s) { for (int l = 0; l < s.layers; l++) for (int t = 0; t < s.rows; t++) { float* r = s.row(l, t); for (int i = 0; i < s.length; i++) r[i] = 1 / (1 + std::exp(-r[i])); } }

} // namespace wb
