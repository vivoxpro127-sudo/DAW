#include "Convert.h"
#include "Studio.h"

#include <numeric>

namespace wb {
namespace {

double middle(std::vector<double> v) { if (v.empty()) return 0; const auto q = (std::ptrdiff_t) (v.size() / 2); std::nth_element(v.begin(), v.begin() + q, v.end()); return v[(size_t) q]; }
constexpr double kMidi[kDrumKinds] { 36, 38, 39, 42, 46, 49, 51, 45 };
std::string named(const std::string& s) { return "\xe2\x80\x9c" + s + "\xe2\x80\x9d"; }
std::string counted(size_t n, const char* one, const char* more) { std::string t = thousands((double) n); return t + " " + (n == 1 ? one : more); }

// How deep the stem dips after every kick, in dB: the middle of all kicks that have some room behind them.
double dipOf(const Course& c, const std::vector<double>& kicks) {
    const auto level = [&](double s) { const int t = (int) std::lround(s * Course::perSecond); double p = 0; if (t >= 0 && t < c.count()) for (int b = 0; b < Course::bands; b++) if (const int l = c.level[(size_t) t * Course::bands + (size_t) b]) p += std::pow(10., (l - 255) / 20.); return 10 * std::log10(p + 1e-9); };
    std::vector<double> v; for (size_t i = 0; i + 1 < kicks.size(); i++) { const double gap = kicks[i + 1] - kicks[i]; if (gap < .28 || gap > .9) continue; const double low = (level(kicks[i] + .03) + level(kicks[i] + .06)) / 2, high = (level(kicks[i] + gap * .7) + level(kicks[i] + gap * .85)) / 2; if (high > -45) v.push_back(high - low); } return v.size() < 16 ? 0 : clampTo(middle(v), 0, 14);
}
// Notes that came with the song are used as they are, and only the instrument is made
std::vector<FoundNote> foundOf(const Part& p, const Timing& t) { std::vector<FoundNote> v; for (auto& n : *p.notes) v.push_back({ t.seconds(n.start), t.seconds(n.start + n.length), (int) std::round(n.pitch), 26 * std::log10(std::max(1., n.strength) / 100), 1 }); return v; }
std::vector<DrumHit> hitsOf(const Part& p, const Timing& t) { std::vector<DrumHit> v; for (auto& n : *p.notes) { const Drum d = drumFor(n.pitch); int k = d == Drum::rim ? 1 : d == Drum::shaker ? 3 : -1; for (int i = 0; i < kDrumKinds; i++) if (drumKinds[(size_t) i] == d) k = i; if (k >= 0) v.push_back({ t.seconds(n.start), k, std::pow(n.strength / 110, 1.5), 1 }); } return v; }
// How much room there is around the sound: how slowly it dies away where notes end and nothing follows, compared with a dry sound.
double roomOf(const OwnTone& t) { return clampTo((t.release - .06) / .6, 0, 1); }

} // namespace

bool canConvert(const Song& s, const Part& p) { return s.hasStems() && p.stem() >= 0 && !p.spare && !p.ownSound() && !(p.isVoice() && p.notes) && p.role != Role::effects; }

void takeIn(Song& s, const Song& before, const Conversion& c) {
    const Song& r = c.song; const bool sameBars = s.timing == before.timing; if (sameBars) s.moveBars(r.timing); if (s.toFind & Song::findSpeed) s.guessedSpeed = r.guessedSpeed; if (s.toFind & Song::findKey) { s.key = r.key; s.guessedKey = r.guessedKey; } if (s.toFind & Song::findSections && sameBars) { s.sections = r.sections; s.guessedSections = r.guessedSections; } s.toFind = r.toFind;
    for (auto& p : r.parts) {
        Part* q = s.find(p.id); const Part* was = before.find(p.id); if (!q || !was || *was == p) continue; if (sameNotes(q->notes, was->notes)) q->notes = p.notes ? s.timing == r.timing ? p.notes : makeNotes(sameMoments(*p.notes, r.timing, s.timing)) : p.notes;
        q->playing = p.playing; q->own = p.own; q->ownKit = p.ownKit; if (q->space == was->space) q->space = p.space; if (q->pump == was->pump) q->pump = p.pump; if (q->effects == was->effects) q->effects = p.effects;
        for (size_t i = was->sources.size(); i < p.sources.size(); i++) q->sources.push_back(p.sources[i]); if (p.chosen >= (int) was->sources.size()) { q->chosen = (int) q->sources.size() - 1 - ((int) p.sources.size() - 1 - p.chosen); q->picks.clear(); }
    }
}

Timing exactly(const Timing& t, const std::vector<double>& moments, double seconds) {
    if (!t.steady() || moments.size() < 24) return t; double a = t.start(), b = t.step(); const auto near = [&](double s) { return std::round((s - a) / b); };
    // from the first minute outwards, so that a small error in speed cannot grow into a whole step
    for (double reach = std::min(45., seconds); ; reach = std::min(seconds, reach * 1.7)) {
        for (int round = 0; round < 4; round++) { double n = 0, x = 0, y = 0, xx = 0, xy = 0; const double within = round < 2 ? .03 : .015; for (double s : moments) if (s - moments[0] <= reach) { const double k = near(s); if (std::abs(s - a - b * k) > within) continue; n++; x += k; y += s; xx += k * k; xy += k * s; } const double d = n * xx - x * x; if (n < 12 || d <= 0) return t; b = (n * xy - x * y) / d; a = (y - b * x) / n; }
        if (reach >= seconds) break;
    }
    std::vector<double> off; for (double s : moments) off.push_back(std::abs(s - a - b * near(s))); if (middle(off) > .008) return t;
    // a machine's speed is a round number. If one is as good, that is the one
    double bpm = 15 / b; for (double grain : { 1., .5, .1, .01 }) { const double r = std::round(bpm / grain) * grain; if (std::abs(15 / r - b) / b * seconds < .008) { const double mid = seconds / 2, k = (mid - a) / b; a = mid - k * (15 / r); bpm = r; break; } }
    if (std::abs(a) < .004) a = 0; else while (a < 0) a += 60 / bpm * 4. * t.beats() / t.unit(); return Timing(a, { { 0, bpm, t.beats(), t.unit() } });
}

void join(std::vector<Note>& notes, const Timing& t, double closer) {
    std::sort(notes.begin(), notes.end(), [](auto& a, auto& b) { return a.pitch != b.pitch ? a.pitch < b.pitch : a.start < b.start; }); std::vector<Note> out;
    for (auto& n : notes) { if (!out.empty()) if (auto& l = out.back(); l.pitch == n.pitch && t.seconds(n.start) - t.seconds(l.start) < closer) { const double end = std::max(l.start + l.length, n.start + n.length); if (std::abs(n.start - std::round(n.start)) < std::abs(l.start - std::round(l.start))) l.start = n.start; l.length = end - l.start; l.strength = std::max(l.strength, n.strength); continue; } out.push_back(n); }
    notes = std::move(out); std::sort(notes.begin(), notes.end(), [](auto& a, auto& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
}

void tidy(std::vector<Note>& notes, const Timing& t, double within) {
    if (!t.steady() || notes.size() < 8) return; std::vector<double> off; for (auto& n : notes) off.push_back(std::abs(n.start - std::round(n.start)) * t.step()); if (middle(off) > within * .5) return;
    for (auto& n : notes) if (const double k = std::round(n.start), d = std::abs(n.start - k) * t.step(); d <= within) { const double end = n.start + n.length; n.start = k; n.length = std::max(.1, end - k); }
}

Conversion convert(const fs::path& folder, const Song& before, const std::vector<int>& only, const std::function<void(const std::string&)>& tell, BuildControl* control) {
    Conversion out { before, {}, 0 }; Song& s = out.song; const double rate = s.soundRate().perSecond; int done = 0, all = 0; const auto say = [&](const std::string& t) { done++; if (tell) tell(t + (all ? " (step " + std::to_string(std::min(done, all)) + " of " + std::to_string(all) + ")" : std::string())); }; const auto check = [&] { if (control && control->cancelled) throw BuildCancelled(); };
    std::vector<int> ids; for (auto& p : s.parts) if (only.empty() ? canConvert(s, p) : p.stem() >= 0 && std::find(only.begin(), only.end(), p.id) != only.end()) ids.push_back(p.id); if (ids.empty()) { s.toFind &= ~Song::findNotes; return out; }
    for (int id : ids) all += s.find(id)->isVoice() ? 1 : 2; if (s.toFind & (Song::findSpeed | Song::findKey | Song::findSections)) all++;
    std::map<int, std::shared_ptr<PartAudio>> audio; const auto load = [&](const Part& p) { auto& a = audio[p.id]; if (!a) a = readRecording(Library::recording(folder, p.sources[(size_t) p.stem()]), control); return a; };
    struct Heard { std::vector<FoundNote> notes; LearnedKit kit; double tuning = 0; OwnTone tone; }; std::map<int, Heard> heard; std::vector<double> moments, kicks;

    // the drums first: they tell the speed most exactly
    for (int id : ids) if (const Part& p = *s.find(id); p.isDrums()) {
        check(); say("Listening to " + named(p.name) + ": writing down every hit\xe2\x80\xa6"); const auto a = load(p); const auto shift = p.sources[(size_t) p.stem()].shift; auto hits = p.notes ? hitsOf(p, s.timing) : findDrums(*a, shift, s.seconds, control); if (hits.size() < 4) continue;
        say("Listening to " + named(p.name) + ": making a drum kit out of its own hits\xe2\x80\xa6"); heard[id].kit = learnKit(*a, shift, std::move(hits), control); for (auto& h : heard[id].kit.hits) if (h.level > .25) { moments.push_back(h.at); if (drumKinds[(size_t) h.kind] == Drum::kick) kicks.push_back(h.at); }
    }
    std::sort(moments.begin(), moments.end()); std::sort(kicks.begin(), kicks.end());

    if (const int find = s.toFind & (Song::findSpeed | Song::findKey | Song::findSections)) {
        check(); say("Finding the speed, the key and the sections\xe2\x80\xa6"); EarTask t; t.rate = rate; t.seconds = s.seconds; t.find = find; t.timing = s.timing;
        for (auto& p : s.parts) if (countsAsStem(p)) { EarStem e; e.part = p.id; e.role = p.role; e.name = p.name; e.audio = load(p); e.shift = p.sources[(size_t) p.stem()].shift; t.stems.push_back(std::move(e)); }
        if (!t.stems.empty()) { const auto f = listen(t, control); takeIn(s, f); }
    }
    s.toFind = 0;       // nothing else is looked for unasked
    if (s.guessedSpeed && !moments.empty()) if (const auto t = exactly(s.timing, moments, s.seconds); !(t == s.timing)) s.moveBars(t);

    for (int id : ids) if (const Part& p = *s.find(id); !p.isDrums()) {
        check(); const Hunt hunt = p.isVoice() ? Hunt::voice : p.role == Role::bass ? Hunt::bass : Hunt::tune; const auto a = load(p); const auto shift = p.sources[(size_t) p.stem()].shift; auto& h = heard[id];
        say("Listening to " + named(p.name) + ": writing down " + (p.isVoice() ? "the melody" : "its notes") + "\xe2\x80\xa6"); h.notes = p.notes ? foundOf(p, s.timing) : findNotes(*a, shift, s.seconds, hunt, control); if (h.notes.size() < 4) continue;
        h.tuning = tuningOf(*a, shift, h.notes); if (hunt != Hunt::voice) { say("Listening to " + named(p.name) + ": making an instrument that resembles it\xe2\x80\xa6"); h.tone = learnTone(*a, shift, h.notes, h.tuning, control); }
    }
    // stems of one song share one tuning. A part with few clear notes takes the one the others agree on
    std::vector<double> tunings; for (auto& [id, h] : heard) if (!s.find(id)->isDrums() && h.notes.size() > 30) tunings.push_back(h.tuning); const double tuning = middle(tunings);

    for (int id : ids) {
        check(); Part& p = *s.find(id); const auto f = heard.find(id); const int stem = p.stem(); const Source q = p.sources[(size_t) stem]; std::vector<Note> notes;
        if (f == heard.end() || (f->second.notes.size() < 4 && f->second.kit.hits.empty())) { out.messages.push_back(q.measured ? "No clear notes could be heard in " + named(p.name) + ", so it stays the recording it is." : named(p.name) + " is silent, so there was nothing to turn into notes."); continue; }
        Heard& h = f->second; const bool given = p.notes != nullptr; const auto steps = [&](double at) { return std::round(std::max(0., s.timing.steps(at)) * 1e4) / 1e4; };
        if (p.isDrums()) { for (auto& x : h.kit.hits) notes.push_back({ steps(x.at), 1, kMidi[x.kind], std::round(clampTo(110 * std::pow(x.level, 2 / 3.), 8, 127)), {}, 0 }); tidy(notes, s.timing, .009); }
        else { for (auto& x : h.notes) { const double from = steps(x.start); notes.push_back({ from, std::max(.1, std::round((s.timing.steps(x.end) - from) * 1e4) / 1e4), (double) x.key, std::round(clampTo(100 * std::pow(10, x.level / 26), 18, 127)), {}, 0 }); } if (!p.isVoice()) { if (!given) join(notes, s.timing, p.role == Role::bass ? .085 : .055); tidy(notes, s.timing, .03); } }
        const size_t count = notes.size(); if (!given) p.notes = makeNotes(std::move(notes)); out.parts++;
        if (p.isVoice()) { p.playing.tuning = std::round(tuning * 10) / 10; out.messages.push_back(p.name + ": stays the recording. Its melody was written down too, " + counted(count, "note", "notes") + "."); continue; }

        Source own = q; own.kind = Source::Kind::sound; own.file.clear(); own.fingerprint.clear(); own.label.clear(); own.shift = 0; const Course course = courseOf(*audio[id], q.shift, s.seconds, control); p.effects = {}; p.playing = {}; std::string made;
        if (p.isDrums() && !h.kit.kit.shots.empty()) {
            std::string name = cleanName(p.name); std::error_code e; for (int k = 2; fs::exists(folder / "Instruments" / pathFrom(name), e); k++) name = cleanName(p.name) + " " + std::to_string(k); Studio::writeKit(folder / "Instruments" / pathFrom(name), h.kit.kit, rate); p.ownKit = name; p.own = nullptr; own.sound = kOwnKit; p.playing.follow = h.kit.same > .85 ? 0 : .3; made = "a drum kit made of its own hits";
        } else {
            p.own = std::make_shared<const OwnTone>(h.tone); p.ownKit.clear(); own.sound = kOwnTone; p.playing.follow = .6; p.playing.tuning = std::round((h.notes.size() > 30 || tunings.empty() ? h.tuning : tuning) * 10) / 10; made = "an instrument made to resemble it";
            const double dip = dipOf(course, kicks); if (dip > 1.5) p.pump = std::round((1 - p.playing.follow) * dip * 2) / 2; p.space = std::round(roomOf(h.tone) * .3 * 50) / 50;
        }
        p.sources.push_back(own); p.chosen = (int) p.sources.size() - 1; p.picks.clear(); out.messages.push_back(p.name + ": " + (p.isDrums() ? counted(count, "hit", "hits") : counted(count, "note", "notes")) + ", played by " + made + ".");
    }
    return out;
}

} // namespace wb
