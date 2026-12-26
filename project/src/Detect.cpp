#include "Detect.h"

#include <map>
#include <numeric>

namespace wb {
namespace {

double middle(std::vector<double> v) { if (v.empty()) return 0; const auto m = v.begin() + (std::ptrdiff_t) (v.size() / 2); std::nth_element(v.begin(), m, v.end()); return *m; }

// Numbers the beats, so that a missing one leaves a gap in the numbers and a doubled one disappears.
struct Numbered { std::vector<double> time; std::vector<int> number; };
Numbered numbered(std::vector<double> b) {
    std::erase_if(b, [](double x) { return !std::isfinite(x) || x < 0; }); std::sort(b.begin(), b.end()); Numbered o; if (b.size() < 2) return o;
    std::vector<double> gaps; for (size_t i = 1; i < b.size(); i++) gaps.push_back(b[i] - b[i - 1]); std::erase_if(gaps, [](double g) { return g < .1; }); const double usual = middle(gaps); if (usual <= 0) return o;       // no music has more than 600 beats a minute
    for (size_t i = 0; i < b.size(); i++) {
        if (o.time.empty()) { o.time.push_back(b[i]); o.number.push_back(0); continue; }
        std::vector<double> near; for (size_t k = i > 9 ? i - 9 : 1; k < std::min(b.size(), i + 9); k++) near.push_back(b[k] - b[k - 1]); double here = middle(near); if (here < usual * .6 || here > usual * 1.7) here = usual;
        const double gap = b[i] - o.time.back(); if (gap < here * .5) continue; o.number.push_back(o.number.back() + std::max(1, (int) std::lround(gap / here))); o.time.push_back(b[i]);
    }
    return o;
}

struct Line { double start = 0, beat = .5; double at(double n) const { return start + beat * n; } };
Line fit(const Numbered& b) {
    const size_t n = b.time.size(), half = n / 2; std::vector<double> v; for (size_t i = 0; i + half < n; i++) v.push_back((b.time[i + half] - b.time[i]) / (b.number[i + half] - b.number[i])); Line l; l.beat = middle(v);
    v.clear(); for (size_t i = 0; i < n; i++) v.push_back(b.time[i] - l.beat * b.number[i]); l.start = middle(v);
    for (int again = 0; again < 4; again++) {       // least squares, leaving out beats that are far off
        v.clear(); for (size_t i = 0; i < n; i++) v.push_back(std::abs(b.time[i] - l.at(b.number[i]))); const double far = std::max(.012, 3 * middle(v)); double w = 0, x = 0, y = 0, xx = 0, xy = 0;
        for (size_t i = 0; i < n; i++) if (std::abs(b.time[i] - l.at(b.number[i])) <= far) { const double q = b.number[i]; w++; x += q; y += b.time[i]; xx += q * q; xy += q * b.time[i]; } const double d = w * xx - x * x; if (d <= 0) break; l.beat = (w * xy - x * y) / d; l.start = (y - l.beat * x) / w;
    }
    return l;
}

// The beats with their small unevenness taken out: a short straight line through the beats around each one.
double smooth(const Numbered& b, double number, double reach) {
    const double lo = b.number.front(), hi = b.number.back(), centre = std::clamp(number, lo, hi); double w = 0, x = 0, y = 0, xx = 0, xy = 0;
    for (auto i = (size_t) (std::lower_bound(b.number.begin(), b.number.end(), (int) std::floor(centre - reach)) - b.number.begin()); i < b.number.size() && b.number[i] <= centre + reach; i++) { const double u = std::abs(b.number[i] - centre) / (reach + 1), q = u < 1 ? std::pow(1 - u * u * u, 3) : 0, a = b.number[i] - centre; w += q; x += q * a; y += q * b.time[i]; xx += q * a * a; xy += q * a * b.time[i]; }
    const double d = w * xx - x * x; if (w <= 0 || d <= 1e-9) return b.time[0]; const double slope = (w * xy - x * y) / d; return (y - slope * x) / w + slope * (number - centre);
}

Timing build(const Numbered& b, int first, int per) {
    if (b.time.size() < 8 || b.number.back() > 200000) return {}; per = std::max(1, per); Line l = fit(b); const int count = b.number.back();
    // is it one steady speed? The beats, averaged over a bar or two, must never leave the straight line.
    double worst = 0; { double sum = 0; size_t from = 0, to = 0; for (size_t i = 0; i < b.time.size(); i++) { while (to < b.time.size() && b.number[to] <= b.number[i] + 6) { sum += b.time[to] - l.at(b.number[to]); to++; } while (b.number[from] < b.number[i] - 6) { sum -= b.time[from] - l.at(b.number[from]); from++; } if (to - from >= 5) worst = std::max(worst, std::abs(sum / (double) (to - from))); } }
    const bool steady = worst < .016; std::vector<Tempo> c; double start = 0;
    if (steady) {
        for (double unit : { 1., 2., 10., 100. }) { const double bpm = std::round(60 / l.beat * unit) / unit, beat = 60 / bpm; if (std::abs(beat - l.beat) * count / 2 < (unit < 3 ? .012 : .006)) { l.start += (l.beat - beat) * count / 2; l.beat = beat; break; } }
        double at = first; while (l.at(at - per) > -.012) at -= per; while (l.at(at) < -.06) at += per; start = l.at(at); const double bpm = std::round(60 / l.beat * 1e6) / 1e6;
        if (start < -.012) { c = { { 0, 60 * per / (l.at(at + per)), per, 4 }, { 1, bpm, per, 4 } }; start = 0; } else { if (start < .012) start = 0; c = { { 0, bpm, per, 4 } }; }
        return Timing(std::round(start * 1e5) / 1e5, c);
    }
    const auto when = [&](double n) { return smooth(b, n, std::max(3, per)); }; double at = first; for (int guard = 0; guard < 100000 && when(at - per) > -.012; guard++) at -= per; while (when(at) < -.012) at += per;
    std::vector<double> lines; for (double n = at; n <= count + per; n += per) { const double t = when(n); if (lines.empty() || t > lines.back() + .1) lines.push_back(t); } if (lines.size() < 2) return {};
    start = std::max(0., lines[0]); double now = start;         // as few changes as possible, never more than 5 thousandths of a second beside the bar line
    for (size_t i = 0; i + 1 < lines.size();) {
        size_t end = i + 1; for (size_t e = i + 2; e < lines.size(); e++) { bool good = true; for (size_t k = i + 1; k < e && good; k++) good = std::abs(now + (lines[e] - now) * (double) (k - i) / (double) (e - i) - lines[k]) < .005; if (!good) break; end = e; }
        const double bpm = std::round(60. * per * (double) (end - i) / (lines[end] - now) * 1e4) / 1e4; c.push_back({ (int) i, bpm, per, 4 }); now += 60. * per * (double) (end - i) / bpm; i = end;
    }
    return Timing(std::round(start * 1e5) / 1e5, c);
}

} // namespace

Timing timingFromBeats(std::vector<double> beats, int first, int per) {
    std::sort(beats.begin(), beats.end()); const double mark = first >= 0 && first < (int) beats.size() ? beats[(size_t) first] : 0; const Numbered b = numbered(beats); if (b.time.size() < 8) return {};
    const auto near = std::min_element(b.time.begin(), b.time.end(), [&](double x, double y) { return std::abs(x - mark) < std::abs(y - mark); }) - b.time.begin(); return build(b, b.number[(size_t) near], per);
}

Timing timingFromBeats(const std::vector<double>& beats, const std::vector<double>& barStarts) {
    const Numbered b = numbered(beats); if (b.time.size() < 8) return {}; std::vector<int> at;
    for (double s : barStarts) { const auto near = std::min_element(b.time.begin(), b.time.end(), [&](double x, double y) { return std::abs(x - s) < std::abs(y - s); }) - b.time.begin(); if (std::abs(b.time[(size_t) near] - s) < .15) at.push_back(b.number[(size_t) near]); }
    std::map<int, int> sizes; for (size_t i = 1; i < at.size(); i++) if (const int d = at[i] - at[i - 1]; d >= 2 && d <= 7) sizes[d]++; int per = 4, most = 0; for (auto& [d, n] : sizes) if (n > most) { most = n; per = d; }
    std::vector<int> votes((size_t) per); for (int a : at) votes[(size_t) (a % per)]++; return build(b, (int) (std::max_element(votes.begin(), votes.end()) - votes.begin()), per);
}

double onTheBeat(const std::vector<Note>& notes) {
    double best = 0; for (double unit : { 1., .75 }) { double x = 0, y = 0; for (auto& n : notes) { x += std::cos(kTau * n.start * unit); y += std::sin(kTau * n.start * unit); } best = std::max(best, x / std::max<double>(1, (double) notes.size())); } return best;
}

} // namespace wb
