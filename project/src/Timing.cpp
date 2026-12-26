#include "Timing.h"

#include <map>

namespace wb {

Timing::Timing(double start, std::vector<Tempo> c) {
    auto t = std::make_shared<Table>(); start = t->start = std::isfinite(start) ? std::max(0., start) : 0;
    std::erase_if(c, [](auto& x) { return !(x.bpm > 0) || x.beats < 1 || x.unit < 1; }); if (c.empty()) c.push_back({});
    std::stable_sort(c.begin(), c.end(), [](auto& a, auto& b) { return a.bar < b.bar; }); if (c.front().bar != 0) { auto first = c.front(); for (auto& x : c) if (x.bar <= 0) first = x; std::erase_if(c, [](auto& x) { return x.bar <= 0; }); first.bar = 0; c.insert(c.begin(), first); }
    for (auto& x : c) { if (!t->changes.empty() && t->changes.back().bar == x.bar) { t->changes.back() = x; continue; } if (!t->changes.empty() && t->changes.back().bpm == x.bpm && t->changes.back().beats == x.beats && t->changes.back().unit == x.unit) continue; t->changes.push_back(x); }
    double step = 0, second = start; std::map<double, double> used;
    for (size_t i = 0; i < t->changes.size(); i++) {
        const auto& x = t->changes[i]; t->step.push_back(step); t->second.push_back(second); if (i + 1 == t->changes.size()) { used[x.bpm] += 8 * x.steps(); break; }
        const double n = (t->changes[i + 1].bar - x.bar) * x.steps(); step += n; second += n * (60 / x.bpm / 4); used[x.bpm] += n;
    }
    // the main speed: the one used most, or if every bar differs a little, the average
    double most = 0, all = 0; for (auto& [bpm, n] : used) { all += n; if (n > most) { most = n; t->main = bpm; } }
    if (t->changes.size() > 1 && most < all * .5 && second > start) t->main = roundHalfUp(step * 15 / (second - start) * 100) / 100;
    table = std::move(t);
}

size_t Timing::entry(double step) const { const auto& s = table->step; const auto i = (size_t) (std::upper_bound(s.begin(), s.end(), step) - s.begin()); return i ? i - 1 : 0; }

double Timing::seconds(double step) const {
    if (plain()) return step * this->step();
    const size_t i = entry(step); return table->second[i] + (step - table->step[i]) * (60 / table->changes[i].bpm / 4);
}
double Timing::steps(double at) const {
    if (plain()) return at / step();
    const auto& s = table->second; auto i = (size_t) (std::upper_bound(s.begin(), s.end(), at) - s.begin()); if (i) i--;
    return table->step[i] + (at - s[i]) / (60 / table->changes[i].bpm / 4);
}
const Tempo& Timing::at(int bar) const { const auto& c = table->changes; size_t i = c.size() - 1; while (i > 0 && c[i].bar > bar) i--; return c[i]; }
double Timing::stepOfBar(int bar) const { const auto& c = table->changes; size_t i = c.size() - 1; while (i > 0 && c[i].bar > bar) i--; return table->step[i] + (bar - c[i].bar) * c[i].steps(); }
int Timing::barOfStep(double step) const { const size_t i = entry(step + 1e-9); return table->changes[i].bar + (int) std::floor((step - table->step[i]) / table->changes[i].steps() + 1e-9); }

Timing Timing::withBpm(double bpm) const { return Timing(bpm, beats(), unit(), start()); }
Timing Timing::withStart(double s) const { return Timing(s, table->changes); }

Timing Timing::withMeter(int b, int u) const {
    if (steady()) return Timing(table->changes[0].bpm, b, u, start());
    // every new bar gets the speed that keeps its two ends in place
    std::vector<Tempo> c; const double size = 16. * b / u, end = table->step.back() + 4 * table->changes.back().steps();
    for (int k = 0; k * size < end; k++) c.push_back({ k, size * 15 / (seconds((k + 1) * size) - seconds(k * size)), b, u });
    return Timing(start(), std::move(c));
}

Timing Timing::withBarAt(int bar, double at) const {
    if (bar <= 0) return withStart(at);
    if (steady()) { const double length = (at - start()) / bar; return length > .05 ? Timing(table->changes[0].steps() * 15 / length, beats(), unit(), start()) : *this; }
    const double before = secondsOfBar(bar - 1), after = secondsOfBar(bar + 1); if (at <= before + .05 || at >= after - .05) return *this;
    std::vector<Tempo> c = table->changes; const Tempo a = this->at(bar - 1), b = this->at(bar), next = this->at(bar + 1); std::erase_if(c, [&](auto& x) { return x.bar == bar - 1 || x.bar == bar || x.bar == bar + 1; });
    c.push_back({ bar - 1, a.steps() * 15 / (at - before), a.beats, a.unit }); c.push_back({ bar, b.steps() * 15 / (after - at), b.beats, b.unit }); c.push_back({ bar + 1, next.bpm, next.beats, next.unit });
    return Timing(start(), std::move(c));
}

} // namespace wb
