#include "Convert.h"
#include "Fingerprint.h"
#include "Loops.h"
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

// ---- rows made out of the sounds found in a stem ----

const char* drumName(Drum d) { static const char* const names[] { "Kick", "Snare", "Clap", "Rim", "Hi-hat", "Open hi-hat", "Crash", "Ride", "Shaker", "Percussion" }; return names[(int) d]; }
// Every drum gets a key of its own: the usual ones for its kind first, then keys the usual kits leave free
int keyFor(Drum d, const std::vector<KitSound>& taken) {
    static const std::vector<int> usual[] { { 36, 35 }, { 38, 40 }, { 39 }, { 37 }, { 42, 44 }, { 46 }, { 49, 57, 55, 52 }, { 51, 59, 53 }, { 70, 82, 69, 54 }, { 45, 47, 48, 50, 43, 41 } }; const auto free = [&](int k) { return std::none_of(taken.begin(), taken.end(), [&](auto& t) { return t.key == k; }); };
    for (int k : usual[(int) d]) if (free(k)) return k; for (int k = 60; k < 128; k++) if (free(k) && drumFor(k) == Drum::tom) return k; for (int k = 0; k < 128; k++) if (free(k)) return k; return 127;
}
std::string keyName(int k) { static const char* const names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return names[k % 12] + std::to_string(k / 12 - 1); }

// One row: its sounds, scaled so that the loudest hit of each has strength 110, and the notes that play them. which: of all the sounds, the ones in this row
void fillRow(Part& p, const Song& s, const Loops& l, const std::vector<size_t>& which, const fs::path& folder, bool drums) {
    OwnKit kit; std::vector<Note> notes; std::map<int, int> number; std::map<size_t, std::pair<size_t, float>> at; std::vector<double> length(l.sounds.size(), 1); p.kitSounds.clear(); const double rate = s.soundRate().perSecond, step = s.step();
    for (size_t i : which) {
        const auto& x = l.sounds[i]; KitSound k; double loudest = 0; for (auto& h : l.hits) if (h.sound == (int) i) loudest = std::max(loudest, h.level); if (loudest <= 0) continue;
        if (drums) { k.key = keyFor(x.kind, p.kitSounds); k.as = keyFor(x.kind, {}); const int n = ++number[(int) x.kind]; k.name = drumName(x.kind) + (n > 1 ? " " + std::to_string(n) : std::string()); }
        else if (p.role == Role::effects) { const int n = (int) p.kitSounds.size(); k.key = std::min(127, 48 + n); k.as = k.key; k.name = "Effect " + std::to_string(n + 1); }
        else { k.key = k.as = x.key; k.take = number[x.key]++; k.also = x.also; std::vector<int> all = x.also; all.push_back(x.key); std::sort(all.begin(), all.end()); for (int a : all) k.name += (k.name.empty() ? "" : " ") + keyName(a); }
        OwnKit::Shot shot { x.left, x.right }; for (auto* c : { &shot.left, &shot.right }) for (auto& v : *c) v *= (float) loudest; auto& v = kit.keyed[k.key]; v.resize(std::max(v.size(), (size_t) k.take + 1)); v[(size_t) k.take] = std::move(shot);
        // how long it is clearly heard: the length of its notes
        const int piece = std::max(1, (int) (rate * .02)); std::vector<double> loud; for (size_t a = 0; a + (size_t) piece <= x.left.size(); a += (size_t) piece) { double e = 0; for (size_t j = a; j < a + (size_t) piece; j++) e += (double) x.left[j] * x.left[j] + (double) x.right[j] * x.right[j]; loud.push_back(e); } const double top = loud.empty() ? 0 : *std::max_element(loud.begin(), loud.end()); size_t last = 0; for (size_t j = 0; j < loud.size(); j++) if (loud[j] > top * .03) last = j; if (!drums) length[i] = std::max(1., std::round(((double) (last + 1) * piece / rate - OwnKit::keyedLead) / step));
        at[i] = { p.kitSounds.size(), (float) loudest }; p.kitSounds.push_back(k);
    }
    for (auto& h : l.hits) if (const auto f = at.find((size_t) h.sound); f != at.end()) { const auto& k = p.kitSounds[f->second.first]; Note n { (double) h.step, length[(size_t) h.sound], (double) k.key, std::round(clampTo(110 * std::pow(h.level / f->second.second, 2 / 3.), 1, 127)), {}, 0 }; n.take = k.take; notes.push_back(std::move(n)); }
    std::map<std::pair<int, int>, size_t> before; for (size_t i = 0; i < notes.size(); i++) { auto& b = before[{ (int) notes[i].pitch, notes[i].take }]; if (b) notes[b - 1].length = std::min(notes[b - 1].length, notes[i].start - notes[b - 1].start); b = i + 1; }       // on the screen a note ends where the same one starts again
    p.notes = makeNotes(std::move(notes)); p.own = nullptr; p.playing = {}; p.effects = {}; p.pump = p.space = p.tone = 0;
    std::error_code e; const std::string base = cleanName(p.name); std::string name = base; for (int k = 2; fs::exists(folder / "Instruments" / pathFrom(name), e); k++) name = base + " " + std::to_string(k); Studio::writeKit(folder / "Instruments" / pathFrom(name), kit, rate, p.kitSounds); p.ownKit = name;
}
// The row's sound, as loud as it is in the stem
Source playedBy(const Song& s, const Part& p, const fs::path& folder, BuildControl* control) {
    Source q; q.sound = kOwnKit; q.ownLevel = q.measured = true; Part x = p; x.sources = { q }; x.chosen = 0; x.picks.clear(); q.loudness = Studio::make(recipeOf(s, x, folder), control)->loudnessBefore; return q;
}
// What is left of the stem, as a recording in the project folder. Nothing if there is hardly anything
bool keepRest(Part& p, const Song& s, Loops& l, const Part& stem, const fs::path& folder) {
    PartAudio a; a.rate = s.soundRate().perSecond; a.left = std::move(l.restLeft); a.right = std::move(l.restRight); const double loud = loudness(a); if (loud < -65) return false; Source q; q.kind = Source::Kind::recording; q.ownLevel = q.measured = true; q.loudness = loud;
    const std::string base = cleanName(stem.name) + " - the rest made by Song Workbench"; q.file = base + ".wav"; std::error_code e; for (int k = 2; fs::exists(Library::recording(folder, q), e); k++) q.file = base + " " + std::to_string(k) + ".wav"; const fs::path to = Library::recording(folder, q); fs::create_directories(to.parent_path(), e);
    const auto was = readRecordingInfo(Library::recording(folder, stem.sources[(size_t) stem.stem()])); WavWriter w(to, a.rate, was.bits <= 16 && !was.decimals ? Depth::bits16 : Depth::bits24, (int64_t) a.left.size()); w.write(a.left.data(), a.right.data(), (int) a.left.size()); w.close(); q.fingerprint = fingerprint(to); p.sources = { q }; p.chosen = 0; return true;
}
constexpr uint32_t kRowColours[] { 0xff35d6f5, 0xffb79bff, 0xff7be04a, 0xffff9a3d, 0xff4d8dff, 0xffff7a59, 0xff3fd6a4, 0xffffa6e8 };

// Everything found in one stem becomes rows. A drum stem's own row plays its sounds; from any other stem several rows are made, and its own row stays behind, switched off. Gives a sentence for the owner
std::string rowsFrom(Song& s, int id, Loops l, const fs::path& folder, BuildControl* control) {
    const Part stem = *s.find(id); const bool drums = stem.isDrums(); std::vector<Part> made; std::string line = stem.name + ": "; std::vector<std::vector<size_t>> rows((size_t) l.rows + 1); for (size_t i = 0; i < l.sounds.size(); i++) rows[l.sounds[i].row < 0 ? (size_t) l.rows : (size_t) l.sounds[i].row].push_back(i);
    const auto taken = [&](const std::string& n) { const auto same = [&](auto& p) { return lower(p.name) == lower(n); }; return std::any_of(s.parts.begin(), s.parts.end(), same) || std::any_of(made.begin(), made.end(), same); }; const auto fresh = [&](std::string n) { if (!taken(n)) return n; n = stem.name + " " + lower(n); std::string o = n; for (int k = 2; taken(o); k++) o = n + " " + std::to_string(k); return o; };
    int next = s.newId(); const auto blank = [&](const std::string& name, Role r) { Part p; p.id = next++; p.from = id; p.name = name; p.role = r; p.label.clear(); return p; };
    if (drums) { Part& p = *s.find(id); std::vector<size_t> all; for (auto& r : rows) all.insert(all.end(), r.begin(), r.end()); std::sort(all.begin(), all.end()); fillRow(p, s, l, all, folder, true); p.sources.push_back(playedBy(s, p, folder, control)); p.chosen = (int) p.sources.size() - 1; p.picks.clear(); line += counted(p.notes->size(), "hit", "hits") + " on " + counted(p.kitSounds.size(), "sound", "sounds") + " cut out of the stem"; }
    else {
        const bool plain = stem.role == Role::other || stem.role == Role::synth || stem.role == Role::keys; int number = 0; size_t notes = 0, sounds = 0;
        for (size_t i = 0; i < rows.size(); i++) if (!rows[i].empty()) {
            const bool effects = i + 1 == rows.size() && l.rows > 0; Part p = blank({}, effects ? Role::effects : plain ? Role::synth : stem.role); if (effects) p.name = fresh("Effects"); else { do p.name = (plain ? "Synth" : stem.name) + " " + std::to_string(++number); while (taken(p.name)); p.colour = kRowColours[(size_t) (number - 1) % std::size(kRowColours)]; }
            fillRow(p, s, l, rows[i], folder, false); if (p.notes->empty()) continue; p.sources = { playedBy(s, p, folder, control) }; notes += p.notes->size(); sounds += p.kitSounds.size(); made.push_back(std::move(p));
        }
        line += counted(notes, "note", "notes") + " in " + counted(made.size(), "row", "rows") + ", played by " + counted(sounds, "sound", "sounds") + " cut out of the stem";
    }
    const double alike = l.alike; Part rest = blank(stem.name + ", the rest", drums ? stem.role : Role::other); if (keepRest(rest, s, l, stem, folder)) { rest.spare = true; rest.colour = 0xff8a94a6; made.push_back(std::move(rest)); line += ". What they do not explain is in \xe2\x80\x9c" + stem.name + ", the rest\xe2\x80\x9d"; }
    if (!drums) s.find(id)->muted = true; const auto here = std::find_if(s.parts.begin(), s.parts.end(), [&](auto& p) { return p.id == id; }); s.parts.insert(drums ? here + 1 : here, made.begin(), made.end()); return line + ". " + std::to_string((int) std::lround(alike * 100)) + "% like the stem.";
}
// How alike the part sounds to its stem, played by the sound that is chosen now
double alikeNow(const Song& s, const Part& p, const PartAudio& stem, const fs::path& folder, BuildControl* control) {
    const auto a = Studio::make(recipeOf(s, p, folder), control); const Likeness x = pictureOf(stem, p.sources[(size_t) p.stem()].shift, s.seconds, control); Likeness y = pictureOf(*a, 0, s.seconds, control); const auto g = (float) std::pow(decibels(p.source().match() * 2), .3); for (auto& v : y.level) v *= g; return alike(x, y);
}

} // namespace

bool canConvert(const Song& s, const Part& p) { return s.hasStems() && p.stem() >= 0 && !p.spare && !p.band && !p.ownSound() && std::none_of(s.parts.begin(), s.parts.end(), [&](auto& q) { return q.from == p.id; }) && !(p.isVoice() && p.notes) && p.role != Role::effects; }

void takeIn(Song& s, const Song& before, const Conversion& c) {
    const Song& r = c.song; const bool sameBars = s.timing == before.timing; if (sameBars) s.moveBars(r.timing); if (s.toFind & Song::findSpeed) s.guessedSpeed = r.guessedSpeed; if (s.toFind & Song::findKey) { s.key = r.key; s.guessedKey = r.guessedKey; } if (s.toFind & Song::findSections && sameBars) { s.sections = r.sections; s.guessedSections = r.guessedSections; } s.toFind = r.toFind;
    for (auto& p : r.parts) {
        const Part* was = before.find(p.id); if (!was) continue; Part* q = s.find(p.id); if (!q || *was == p) continue; if (q->muted == was->muted) q->muted = p.muted; q->kitSounds = p.kitSounds; if (sameNotes(q->notes, was->notes)) q->notes = p.notes ? s.timing == r.timing ? p.notes : makeNotes(sameMoments(*p.notes, r.timing, s.timing)) : p.notes;
        q->playing = p.playing; q->own = p.own; q->ownKit = p.ownKit; if (q->space == was->space) q->space = p.space; if (q->pump == was->pump) q->pump = p.pump; if (q->effects == was->effects) q->effects = p.effects;
        for (size_t i = was->sources.size(); i < p.sources.size(); i++) q->sources.push_back(p.sources[i]); if (p.chosen >= (int) was->sources.size()) { q->chosen = (int) q->sources.size() - 1 - ((int) p.sources.size() - 1 - p.chosen); q->picks.clear(); }
    }
    // rows that were made out of a stem come in where they belong: beside it
    for (size_t i = 0; i < r.parts.size(); i++) if (!before.find(r.parts[i].id) && r.parts[i].from) {
        Part p = r.parts[i]; const auto home = std::find_if(s.parts.begin(), s.parts.end(), [&](auto& q) { return q.id == p.from; }); if (home == s.parts.end()) continue; if (p.notes && !(s.timing == r.timing)) p.notes = makeNotes(sameMoments(*p.notes, r.timing, s.timing)); if (s.find(p.id)) p.id = s.newId();
        const auto homeIn = std::find_if(r.parts.begin(), r.parts.end(), [&](auto& q) { return q.id == p.from; }); auto to = home; if ((size_t) (homeIn - r.parts.begin()) < i) { to++; while (to != s.parts.end() && to->from == p.from) to++; } s.parts.insert(to, std::move(p));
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
    for (int id : ids) all += s.find(id)->isVoice() || (s.find(id)->role != Role::bass && !s.find(id)->isDrums()) ? 1 : 2; if (s.toFind & (Song::findSpeed | Song::findKey | Song::findSections)) all++;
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

    // drums, synths and the like: the sounds that repeat, cut out of the stem itself
    std::map<int, bool> rowed; std::map<int, double> itself; for (int id : ids) if (const Part& p = *s.find(id); !p.isVoice() && p.role != Role::bass && !p.notes && p.source().measured && canLoop(s.timing, s.seconds)) {
        check(); if (!p.isDrums()) done++; const std::string name = p.name; const int now = done; const auto a = load(p); auto l = findLoops(*a, p.sources[(size_t) p.stem()].shift, s.timing, s.seconds, p.isDrums(), [&](const std::string& t) { done = now - 1; say("Listening to " + named(name) + ": " + t + "\xe2\x80\xa6"); }, control); done = now;
        itself[id] = l.itself; if (l.sounds.empty() || l.alike < closeEnough(p.isDrums(), l.itself)) continue; audio.erase(id); out.messages.push_back(rowsFrom(s, id, std::move(l), folder, control)); rowed[id] = true; out.parts++;
    }

    for (int id : ids) if (const Part& p = *s.find(id); !p.isDrums() && !rowed.count(id)) {
        check(); const Hunt hunt = p.isVoice() ? Hunt::voice : p.role == Role::bass ? Hunt::bass : Hunt::tune; const auto a = load(p); const auto shift = p.sources[(size_t) p.stem()].shift; auto& h = heard[id];
        say("Listening to " + named(p.name) + ": writing down " + (p.isVoice() ? "the melody" : "its notes") + "\xe2\x80\xa6"); h.notes = p.notes ? foundOf(p, s.timing) : findNotes(*a, shift, s.seconds, hunt, control); if (h.notes.size() < 4) continue;
        h.tuning = tuningOf(*a, shift, h.notes); if (hunt != Hunt::voice) { say("Listening to " + named(p.name) + ": making an instrument that resembles it\xe2\x80\xa6"); h.tone = learnTone(*a, shift, h.notes, h.tuning, control); }
    }
    // stems of one song share one tuning. A part with few clear notes takes the one the others agree on
    std::vector<double> tunings; for (auto& [id, h] : heard) if (!s.find(id)->isDrums() && h.notes.size() > 30) tunings.push_back(h.tuning); const double tuning = middle(tunings);

    for (int id : ids) if (!rowed.count(id)) {
        check(); Part& p = *s.find(id); const Part asBefore = p; const auto f = heard.find(id); const int stem = p.stem(); const Source q = p.sources[(size_t) stem]; std::vector<Note> notes;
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
        p.sources.push_back(own); p.chosen = (int) p.sources.size() - 1; p.picks.clear();
        // is it close enough? Notes that came with the song are taken as they are
        const double close = given ? 1 : alikeNow(s, p, *audio[id], folder, control); if (close < closeEnough(p.isDrums(), itself.count(id) ? itself[id] : 0)) { p = asBefore; out.parts--; out.messages.push_back(p.name + ": stays the recording it is. The notes the program wrote down came only " + std::to_string((int) std::lround(close * 100)) + "% close to it, and that is not enough."); continue; }
        out.messages.push_back(p.name + ": " + (p.isDrums() ? counted(count, "hit", "hits") : counted(count, "note", "notes")) + ", played by " + made + ".");
    }
    return out;
}

} // namespace wb
