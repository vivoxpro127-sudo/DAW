#include "Filters.h"

namespace wb {

Biquad Biquad::design(FilterType type, double f, double q, double g, double rate) {
    Biquad o; auto &[b0, b1, b2, a1, a2, z1, z2] = o; (void) z1; (void) z2;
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
    return o;
}

void Biquad::set(FilterType type, double f, double q, double g, Rate rate) {
    const Biquad d = design(type, f, q, g, kReferenceRate);
    const auto use = [&](const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; };
    if (rate.isReference()) { use(d); return; }
    // For low filters the textbook formulas are already exact at any rate. For high ones the matched version is far
    // closer. Take whichever is nearer to how the filter behaves at 48,000.
    const Biquad plain = design(type, f, q, g, rate.perSecond);
    Biquad matched = d; matchReference(matched.b0, matched.b1, matched.b2, matched.a1, matched.a2, rate);
    double worstPlain = 0, worstMatched = 0;
    for (double hz = 20; hz < std::min(20000.0, rate.perSecond * .45); hz *= 1.15) {
        const double wanted = d.strengthAt(hz, kReferenceRate) + 1e-4, p = (plain.strengthAt(hz, rate.perSecond) + 1e-4) / wanted, m = (matched.strengthAt(hz, rate.perSecond) + 1e-4) / wanted;
        worstPlain = std::max(worstPlain, std::max(p, 1 / p)); worstMatched = std::max(worstMatched, std::max(m, 1 / m));
    }
    use(worstMatched < worstPlain ? matched : plain);
}

double Biquad::strengthAt(double hz, double rate) const {
    // written with half angles, which stays exact for very low tones
    const double s = fdlibm::sin(kPi * hz / rate), h = 4 * s * s;
    const auto of = [h](double p, double q, double r) { const double whole = p + q + r; return whole * whole - h * (p * q + q * r + 4 * p * r) + h * h * p * r; };
    return of(b0, b1, b2) / of(1, a1, a2);
}

// The ringing part (a1, a2) moved so that it rings at the same pitch and fades equally fast.
static void movePoles(double& a1, double& a2, double scale) {
    const double d = a1 * a1 - 4 * a2;
    if (d >= 0) {
        const double r = std::sqrt(d), p1 = (-a1 + r) / 2, p2 = (-a1 - r) / 2;
        if (p1 >= 0 && p2 >= 0) { const double m = p1 > 0 ? fdlibm::pow(p1, 1 / scale) : 0, n = p2 > 0 ? fdlibm::pow(p2, 1 / scale) : 0; a1 = -(m + n); a2 = m * n; return; }
    }
    const double r = std::sqrt(std::max(1e-12, std::abs(a2))), turn = d >= 0 ? kPi : kPi / 2 - fdlibm::asin(clampTo(-a1 / (2 * r), -1, 1));
    const double m = fdlibm::pow(r, 1 / scale); a1 = -2 * m * fdlibm::cos(turn / scale); a2 = m * m;
}

void matchReference(double& b0, double& b1, double& b2, double& a1, double& a2, Rate rate) {
    const double x0 = b0, x1 = b1, x2 = b2, y1 = a1, y2 = a2, scale = rate.scale(), size = std::abs(b0) + std::abs(b1) + std::abs(b2);
    movePoles(a1, a2, scale);
    const double top = std::min(22500.0, rate.perSecond * .49);
    const auto strength = [](double p, double q, double r, double c, double c2) { return p * p + q * q + r * r + 2 * (p * q + q * r) * c + 2 * p * r * c2; };
    // what stops very low tones completely must still do so
    const bool noBass = std::abs(x0 + x1 + x2) < 1e-9 * size, steep = noBass && std::abs(x0 - x2) < 1e-9 * size;
    double A[3][4] = {}, sum = 0, total = 0;
    constexpr int points = 40;
    for (int i = 0; i < points; i++) {
        const double hz = top * (i + .5) / points, w = kTau * hz / kReferenceRate, v = kTau * hz / rate.perSecond;
        const double cw = fdlibm::cos(w), cv = fdlibm::cos(v), cw2 = 2 * cw * cw - 1, cv2 = 2 * cv * cv - 1;
        const double wanted = strength(x0, x1, x2, cw, cw2) / strength(1, y1, y2, cw, cw2), below = strength(1, a1, a2, cv, cv2), t = wanted * below;
        const double care = 1 / (t + 1e-2 * below), row[3] = { noBass ? 0.0 : 1.0, cv - (noBass ? 1 : 0), cv2 - (noBass ? 1 : 0) };
        if (steep) { const double h = 4 * (1 - cv) * (1 - cv); sum += care * care * h * t; total += care * care * h * h; continue; }
        for (int a = 0; a < 3; a++) { for (int b = 0; b < 3; b++) A[a][b] += care * care * row[a] * row[b]; A[a][3] += care * care * row[a] * t; }
    }
    if (steep) { b0 = std::sqrt(sum / total); b1 = -2 * b0; b2 = b0; return; }
    if (noBass) A[0][0] = 1;
    for (int a = 0; a < 3; a++) { int best = a; for (int b = a + 1; b < 3; b++) if (std::abs(A[b][a]) > std::abs(A[best][a])) best = b; for (int c = 0; c < 4; c++) std::swap(A[a][c], A[best][c]); for (int b = 0; b < 3; b++) if (b != a) { const double m = A[b][a] / A[a][a]; for (int c = a; c < 4; c++) A[b][c] -= m * A[a][c]; } }
    double B[3]; for (int a = 0; a < 3; a++) B[a] = A[a][3] / A[a][a];
    if (noBass) B[0] = -B[1] - B[2];
    const double low = std::sqrt(std::max(0.0, B[0] + B[1] + B[2])), high = std::sqrt(std::max(0.0, B[0] - B[1] + B[2])), half = (low + high) / 2;
    b1 = (low - high) / 2; b0 = (half + std::sqrt(std::max(0.0, half * half - 2 * B[2]))) / 2; b2 = b0 != 0 ? B[2] / (2 * b0) : 0;
    if (half * half < 2 * B[2]) b2 = half - b0;
    if (x0 + x1 + x2 < 0) { b0 = -b0; b1 = -b1; b2 = -b2; }
}

void Smoother::set(double c, Rate rate) {
    if (rate.isReference()) { b0 = c; b1 = 0; a = 1 - c; return; }
    // same fading time, same strength for the lowest tones, and the same strength at 15,000 Hz
    const double hz = std::min(15000.0, rate.perSecond * .4), p = 1 - c, w = fdlibm::cos(kTau * hz / kReferenceRate), v = fdlibm::cos(kTau * hz / rate.perSecond);
    a = p > 0 ? fdlibm::pow(p, 1 / rate.scale()) : 0;
    const double s = 1 - a, wanted = c * c / (1 + p * p - 2 * p * w) * (1 + a * a - 2 * a * v), product = clampTo((s * s - wanted) / (2 * (1 - v)), -4, s * s / 4);
    b0 = (s + std::sqrt(s * s - 4 * product)) / 2; b1 = s - b0;
}

void filterWhole(float* x, int n, const ToneFilter& t, Rate rate) {
    Biquad f;
    f.set(t.type, t.frequency, t.q, t.gain, rate);
    for (int i = 0; i < n; i++) x[i] = (float) f.next(x[i]);
}

Noise::Noise(Random& r, Rate rate, int stream) : random(r), own(rate.isReference() ? 1 : roundHalfUp(Random(r).next() * 1e9) + 1 + stream * 7919), reference(rate.isReference()), limited(rate.perSecond > 50000), strength(std::sqrt(rate.scale() / 3)) {
    // an even 8th-order low-pass just under 24,000 Hz, the top of the original's range
    constexpr double q[] = { .50979558, .60134489, .89997622, 2.5629154 };
    if (limited) for (int i = 0; i < 4; i++) limit[i] = Biquad::design(FilterType::lowPass, 23200, q[i], 0, rate.perSecond);
}

} // namespace wb
