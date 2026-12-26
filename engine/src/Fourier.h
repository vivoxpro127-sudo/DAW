// Splits a sound into its separate tones, and joins them again.
#pragma once
#include "Basics.h"

namespace wb {

// A plain Fourier transform of a power-of-two length, real and imaginary parts kept apart.
template <class T> class Fourier {
public:
    explicit Fourier(int size) : n(size), order((size_t) size), c((size_t) size), s((size_t) size) {
        int bits = 0; while ((1 << bits) < n) bits++;
        for (int i = 0; i < n; i++) { int r = 0; for (int b = 0; b < bits; b++) if (i & (1 << b)) r |= 1 << (bits - 1 - b); order[(size_t) i] = r; }
        // one run of turning values per stage, so each stage reads straight through
        for (int half = 1; half < n; half *= 2) for (int k = 0; k < half; k++) { c[(size_t) (half + k)] = (T) fdlibm::cos(kPi * k / half); s[(size_t) (half + k)] = (T) -fdlibm::sin(kPi * k / half); }
    }
    void forward(T* re, T* im) const {
        for (int i = 0; i < n; i++) { const int j = order[(size_t) i]; if (j > i) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
        for (int half = 1; half < n; half *= 2) {
            const T *wr = c.data() + half, *wi = s.data() + half;
            for (int b = 0; b < n; b += half * 2) {
                T *ar = re + b, *ai = im + b, *br = ar + half, *bi = ai + half;
                for (int k = 0; k < half; k++) { const T xr = br[k] * wr[k] - bi[k] * wi[k], xi = br[k] * wi[k] + bi[k] * wr[k]; br[k] = ar[k] - xr; bi[k] = ai[k] - xi; ar[k] += xr; ai[k] += xi; }
            }
        }
    }
    void backward(T* re, T* im) const { forward(im, re); }       // without dividing by n
private:
    int n; std::vector<int> order; std::vector<T> c, s;
};

} // namespace wb
