#include "Filters.h"

namespace wb {

void Biquad::set(FilterType type, double f, double q, double g, double rate) {
    const double w = kTau * f / rate, c = fdlibm::cos(w), s = fdlibm::sin(w), al = s / (2 * q), A = fdlibm::pow(10, g / 40);
    double a0 = 1;
    switch (type) {
        case FilterType::lowPass:  b0 = (1 - c) / 2; b1 = 1 - c; b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
        case FilterType::highPass: b0 = (1 + c) / 2; b1 = -(1 + c); b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
        case FilterType::bandPass: b0 = al; b1 = 0; b2 = -al; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
        case FilterType::bell:     b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; break;
        default: {
            const double r = 2 * std::sqrt(A) * al, k = type == FilterType::highShelf ? 1 : -1;
            b0 = A * ((A + 1) + k * (A - 1) * c + r); b1 = -2 * k * A * ((A - 1) + k * (A + 1) * c); b2 = A * ((A + 1) + k * (A - 1) * c - r);
            a0 = (A + 1) - k * (A - 1) * c + r; a1 = 2 * k * ((A - 1) - k * (A + 1) * c); a2 = (A + 1) - k * (A - 1) * c - r;
        }
    }
    b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
}

void filterWhole(float* x, int n, const ToneFilter& t, Rate rate) {
    Biquad f;
    f.set(t.type, t.frequency, t.q, t.gain, rate.perSecond);
    for (int i = 0; i < n; i++) x[i] = (float) f.next(x[i]);
}

Noise::Noise(Random& r, Rate rate) : random(r), reference(rate.isReference()), limited(rate.perSecond > 50000), strength(std::sqrt(rate.scale())) {
    // an even 8th-order low-pass just under 24,000 Hz, the top of the original's range
    constexpr double q[] = { .50979558, .60134489, .89997622, 2.5629154 };
    if (limited) for (int i = 0; i < 4; i++) limit[i].set(FilterType::lowPass, 23200, q[i], 0, rate.perSecond);
}

} // namespace wb
