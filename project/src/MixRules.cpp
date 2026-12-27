#include "MixRules.h"

namespace wb {

bool heard(const Song& s, const Part& p, const Listening& l) {
    if (l.missing && s.hasOriginal) return countsAsStem(p);
    if (l.solo && s.find(l.solo)) return p.id == l.solo;
    if (l.stems) { if (p.from || p.band) return false; if (p.stem() >= 0) return !p.muted || std::any_of(s.parts.begin(), s.parts.end(), [&](auto& q) { return q.from == p.id && !q.muted; }); }
    else if (s.insteadOf(p)) return false;
    return !p.muted && !(l.compare && s.hasOriginal && (s.originalIsWhole || !p.isVoice()));
}
bool originalHeard(const Song& s, const Listening& l) { return s.hasOriginal && (l.missing || (l.compare && !(l.solo && s.find(l.solo)))); }
bool countsAsStem(const Part& p) { return !p.spare && std::any_of(p.sources.begin(), p.sources.end(), [](auto& q) { return q.kind == Source::Kind::recording && q.ownLevel; }); }

std::string standIn(const Part& p) {
    if (!p.isRecording()) return p.source().sound;
    for (auto& q : p.sources) if (q.kind == Source::Kind::sound) return q.sound;
    return p.isVoice() ? "voice-guide" : styles()[0].soundFor(p.role);
}

Part asStem(Part p) {
    const auto stem = [&](int k) { return p.sources[(size_t) k].kind == Source::Kind::recording && p.sources[(size_t) k].ownLevel; };
    if (!stem(p.chosen)) for (int i = 0; i < (int) p.sources.size(); i++) if (stem(i)) { p.chosen = i; break; }
    if (std::any_of(p.picks.begin(), p.picks.end(), [&](auto& q) { return !stem(q.source); })) p.picks.clear();
    return p;
}

Part asBareStem(Part p) { if (p.stem() < 0) return p; p = asStem(std::move(p)); p.effects = {}; p.space = p.tone = p.pump = p.position = 0; return p; }

StripSettings plainStrip(const Part& p, bool on) {
    StripSettings s; s.volume = p.volume; s.tone = p.tone; s.space = p.space; s.pump = p.pump; s.position = p.position; s.heard = on;
    const auto& e = p.effects; s.drive = e.drive; s.low = e.low; s.mid = e.mid; s.punch = e.punch; s.width = e.width; s.echo = e.echo;
    s.volume += p.source().match(); return s;
}
StripSettings stripFor(const Song& s, const Part& p, const Listening& l) {
    if (l.missing && s.hasOriginal) { StripSettings t; t.heard = heard(s, p, l); t.upsideDown = true; return t; }
    return withEcho(s, plainStrip(p, heard(s, p, l)), p);
}
StripSettings withEcho(const Song& s, StripSettings t, const Part& p) { t.echoSeconds = clampTo(p.effects.echoSteps * s.step(), .02, 2); return t; }

Takes takesFor(const Song& s, const Part& p, const std::function<std::shared_ptr<const PartAudio>(int)>& audio) {
    const auto take = [&](int k) { const auto& q = p.sources[(size_t) k]; Take t; t.audio = audio(k); t.shift = q.shift; t.gain = k == p.chosen ? 1 : (float) decibels(q.match() - p.source().match()); return t; };
    Takes all; if (p.picks.empty()) { if (auto t = take(p.chosen); t.audio) all.push_back(std::move(t)); return all; }
    const auto border = [&](int bar) { return (int64_t) roundHalfUp(s.timing.secondsOfBar(bar) * s.soundRate().perSecond); };
    int64_t from = Take::kAlways; int source = p.chosen;
    for (size_t i = 0; i <= p.picks.size(); i++) {
        const int64_t to = i < p.picks.size() ? border(p.picks[i].bar) : -Take::kAlways;
        if (to > from && (to > 0 || i == p.picks.size())) { auto t = take(source); t.from = from; t.to = to; if (t.audio) all.push_back(std::move(t)); from = to; }
        if (i < p.picks.size()) source = p.picks[i].source;
    }
    return all;
}

std::vector<Note> pumpNotes(const Song& s) {
    std::vector<Note> all; for (auto& p : s.parts) if (p.isDrums() && p.notes && !p.muted && !s.insteadOf(p)) all.insert(all.end(), p.notes->begin(), p.notes->end());
    std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.start < b.start; }); return s.evenNotes(all);
}

double estimateBandLoudness(const Song& s) {
    double power = 0; for (auto& p : s.parts) if (!p.muted && !s.insteadOf(p) && !p.isVoice() && (!p.notes || !p.notes->empty())) power += decibels(2 * (plainStrip(p, true).volume + (p.isRecording() && p.source().ownLevel ? p.source().loudness - kPartLoudness : 0)));
    return power > 0 ? kPartLoudness + 10 * std::log10(power) : kPartLoudness;
}

} // namespace wb
