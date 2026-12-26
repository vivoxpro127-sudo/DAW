#include "MixRules.h"

namespace wb {

bool heard(const Song& s, const Part& p, const Listening& l) {
    if (l.solo && s.find(l.solo)) return p.id == l.solo;
    return !p.muted && !(l.compare && s.hasOriginal && p.role != Role::voice);
}
bool originalHeard(const Song& s, const Listening& l) { return l.compare && s.hasOriginal && !(l.solo && s.find(l.solo)); }

StripSettings plainStrip(const Part& p, bool on) {
    StripSettings s; s.volume = p.volume; s.tone = p.tone; s.space = p.space; s.pump = p.pump; s.heard = on;
    if (p.isRecording() && p.source().measured) s.volume += kPartLoudness - p.source().loudness;
    return s;
}
StripSettings stripFor(const Song& s, const Part& p, const Listening& l) { return plainStrip(p, heard(s, p, l)); }

std::vector<Note> pumpNotes(const Song& s) {
    std::vector<Note> all; for (auto& p : s.parts) if (p.isDrums() && p.notes && !p.muted) all.insert(all.end(), p.notes->begin(), p.notes->end());
    std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.start < b.start; }); return all;
}

double estimateBandLoudness(const Song& s) {
    double power = 0; for (auto& p : s.parts) if (!p.muted && p.role != Role::voice && (!p.notes || !p.notes->empty())) power += decibels(2 * plainStrip(p, true).volume);
    return power > 0 ? kPartLoudness + 10 * std::log10(power) : kPartLoudness;
}

} // namespace wb
