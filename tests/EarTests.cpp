// Listening: speed, bars, key and sections of made-up songs whose answers are known, and checking stems against the original mix.
#include "Check.h"
#include "Ear.h"
#include "Studio.h"

using namespace wb;
Song smallSong();

namespace {
// Intro, verse, chorus, verse, chorus, with other chords, busier drums and bass, and singing in the right places.
Song band(double bpm, int beats, bool drift, double start, Key key, int style, uint32_t seed) {
    Random q(seed); for (int i = 0; i < 5; i++) q.next(); Song s; const int bars = 40, per = beats * 4; std::vector<Tempo> c; double walk = 0; for (int i = 0; i < bars + 4; i++) { walk = walk * .9 + (q.next() - .5) * .02; c.push_back({ i, bpm * (1 + (drift ? walk : 0)), beats, 4 }); if (!drift) break; } s.timing = Timing(start, c); s.key = key;
    const auto chord = [&](int degree) { static const int maj[] = { 0, 2, 4, 5, 7, 9, 11 }, min[] = { 0, 2, 3, 5, 7, 8, 10 }; std::vector<int> v; for (int k : { 0, 2, 4 }) { const int d = degree + k; v.push_back(key.tonic + (key.minor ? min : maj)[d % 7] + 12 * (d / 7)); } return v; }; const int verse[] = { 0, 5, 3, 4 }, chorus[] = { 3, 4, 0, 0 };
    std::vector<Note> drums, bass, keys, voice; for (int b = 0; b < bars; b++) {
        const int part = b / 8; const bool loud = part == 2 || part == 4; const double at = b * per; const auto ch = chord((loud ? chorus : verse)[b % 4]); for (int n : ch) keys.push_back({ at, per - .5, 60. + n % 12, loud ? 100. : 75 }); if (part == 0) continue;
        for (int k = 0; k < beats; k++) { const bool back = beats == 3 ? k > 0 : k % 2 == 1; drums.push_back({ at + k * 4, .5, back ? beats == 3 ? 42. : 38. : 36., 105 }); drums.push_back({ at + k * 4 + 2, .5, 42, 70 }); if (loud) drums.push_back({ at + k * 4 + 1, .5, 42, 60 }); }
        for (int k = 0; k < per; k += loud ? 2 : 4) bass.push_back({ at + k, loud ? 1.8 : 3.5, 36. + ch[0] % 12, 95 }); for (int k = 0; k < per; k += 2) if (q.next() < .6) voice.push_back({ at + k, 1.8, 67. + ch[(size_t) (q.next() * 2.99)] % 12, loud ? 110. : 80 }); }
    const auto add = [&](const char* name, Role r, std::vector<Note> n) { for (auto& x : n) x.start += (q.next() - .5) * .14; Part p; p.id = s.newId(); p.name = name; p.role = r; p.source().sound = r == Role::voice ? "voice-guide" : styles()[(size_t) style].soundFor(r); p.notes = makeNotes(n); s.parts.push_back(p); }; add("Drums", Role::drums, drums); add("Bass", Role::bass, bass); add("Keys", Role::keys, keys); add("Vocals", Role::voice, voice);
    s.seconds = s.timing.secondsOfBar(bars) + 1; return s;
}
EarTask taskOf(const Song& s, Studio& studio) { EarTask t; t.rate = 48000; t.seconds = s.seconds; std::vector<AudioRecipe> all; for (auto& p : s.parts) all.push_back(recipeOf(s, p, {})); studio.want(all); for (size_t i = 0; i < s.parts.size(); i++) { const auto a = studio.waitFor(all[i]); CHECK(a.audio != nullptr); t.stems.push_back({ s.parts[i].id, s.parts[i].role, true, s.parts[i].name, a.audio }); } return t; }
double offBars(const Timing& truth, const Timing& found, int bars) { double worst = 0; for (int i = 1; i < bars - 1; i++) { const double t = truth.secondsOfBar(i); worst = std::max(worst, std::abs(found.secondsOfBar((int) std::lround(found.steps(t) / found.changes()[0].steps())) - t)); } return worst; }
void tryBand(const Song& s) {
    Studio studio(2); const EarTask t = taskOf(s, studio); const Findings f = listen(t); const double off = offBars(s.timing, f.timing, 40); std::string names; for (auto& x : f.sections) names += std::to_string(x.bar) + " " + x.name + ", ";
    std::printf("    %.2f, %d beats, %d speeds, bar lines within %.0f ms, %s, %s\n", f.timing.bpm(), f.timing.beats(), (int) f.timing.changes().size(), off * 1000, f.key.name().c_str(), names.c_str());
    CHECK_NEAR(f.timing.bpm() / s.timing.bpm(), 1, .01); CHECK(f.timing.beats() == s.timing.beats()); CHECK(off < .025); CHECK(f.key == s.key); CHECK(f.sureOfSpeed); CHECK(f.timing.steady() == s.timing.steady()); int found = 0; for (int b : { 8, 16, 24, 32 }) for (auto& x : f.sections) if (std::abs(x.bar - b) <= 1) { found++; break; } CHECK(found >= 3); CHECK(!f.sections.empty() && f.sections[0].bar == 0 && f.sections.size() < 9);
}
std::shared_ptr<PartAudio> moved(const PartAudio& a, int64_t by, double gain = 1) { auto o = std::make_shared<PartAudio>(); o->rate = a.rate; const auto n = a.length(); o->left.assign((size_t) n, 0); o->right = o->left; for (int64_t i = 0; i < n; i++) if (i - by >= 0 && i - by < n) { o->left[(size_t) i] = (float) (a.channel(0)[i - by] * gain); o->right[(size_t) i] = (float) (a.channel(1)[i - by] * gain); } return o; }
}

TEST("Listening: a steady song in four") { tryBand(band(131, 4, false, 0, { 0, true }, 0, 3)); }
TEST("Listening: a waltz that starts late") { tryBand(band(104.5, 3, false, 1.37, { 7, false }, 1, 4)); }
TEST("Listening: a band whose speed drifts") { tryBand(band(92, 4, true, .6, { 9, true }, 3, 5)); }

TEST("Listening: stems out of line, missing sound, leaks and doubles") {
    Studio studio(2); const Song s = band(120, 4, false, 0, { 0, true }, 0, 8); EarTask t = taskOf(s, studio); t.find = Song::findPlaces; auto mix = std::make_shared<PartAudio>(); mix->rate = 48000; const auto n = (size_t) (s.seconds * 48000); mix->left.assign(n, 0); mix->right = mix->left;
    for (auto& x : t.stems) for (size_t i = 0; i < std::min(n, (size_t) x.audio->length()); i++) { mix->left[i] += x.audio->channel(0)[i]; mix->right[i] += x.audio->channel(1)[i]; } t.original = mix; const auto stems = t.stems;
    Findings f = listen(t); CHECK(f.compared && f.places.empty() && f.unclear == 0 && f.twins.empty() && f.leaks.empty() && f.gaps.empty()); CHECK(f.missing < -90); CHECK(f.gain == 0);
    // one a few samples late, one three seconds early, and one nudged by hand by exactly what it is out
    t.stems[0].audio = moved(*stems[0].audio, 137); t.stems[1].audio = moved(*stems[1].audio, -144000); t.stems[3].audio = moved(*stems[3].audio, 960); t.stems[3].shift = -960; f = listen(t); std::map<int, int64_t> late; for (auto& p : f.places) { late[p.part] = p.late; CHECK(p.sure > .3); } CHECK(late.size() == 2 && late[t.stems[0].part] == 137 && late[t.stems[1].part] == -144000); CHECK(f.missing < -20);         // compared as if they were in line
    // a stem left out, all stems quieter than the mix, and the same stem twice
    t.stems = { stems[0], stems[1], stems[2] }; f = listen(t); CHECK(f.missing > -20 && f.missing < -3); CHECK(!f.gaps.empty() && f.gaps[0].from >= 12); t.stems = stems; for (auto& x : t.stems) x.audio = moved(*x.audio, 0, .5); f = listen(t); CHECK_NEAR(f.gain, 6.02, .01); CHECK(f.missing < -80); CHECK(f.places.empty());
    t.stems = stems; t.stems.push_back(stems[2]); t.stems.back().part = 99; t.stems.back().audio = moved(*stems[2].audio, 0, .9); f = listen(t); CHECK(f.twins == (std::vector<std::pair<int, int>> { { stems[2].part, 99 } })); CHECK(f.leaks.empty());
    // drums that can be heard faintly in the vocals
    t.stems = stems; t.original = nullptr; auto leaky = moved(*stems[3].audio, 0); for (size_t i = 0; i < leaky->left.size() && i < (size_t) stems[0].audio->length(); i++) { leaky->left[i] += stems[0].audio->channel(0)[i] * .01f; leaky->right[i] += stems[0].audio->channel(1)[i] * .01f; } t.stems[3].audio = leaky; f = listen(t); CHECK(f.leaks.size() == 1 && f.leaks[0].part == stems[3].part && f.leaks[0].level < -30); CHECK(!f.compared);
    // plain tones that all fade at the same moments: nothing is out of line, and nothing leaks. One moved by a single sample is noticed.
    { EarTask u; u.rate = 48000; u.seconds = 24; u.find = Song::findPlaces; const size_t m = 48000 * 24; std::vector<std::shared_ptr<PartAudio>> tone; for (int k = 0; k < 8; k++) { auto x = std::make_shared<PartAudio>(); x->rate = 48000; x->left.resize(m); double turn = 0; uint32_t q = (uint32_t) k * 7919 + 1; for (size_t i = 0; i < m; i++) { const size_t every = k == 7 ? 24000 : 48000u * (1u + (unsigned) k % 3); const double fade = std::exp(-(double) (i % every) / (k == 7 ? 3000 : 15000)); q = q * 1664525 + 1013904223; turn += 2 * kPi * (90 + 61.7 * k) * std::pow(2, (int[]) { 0, 3, 7, 5 }[i / every % 4] / 12.) / 48000; x->left[i] = (float) ((k == 7 ? (double) q / 4294967296. - .5 : std::sin(turn) * .25) * fade * .3); } x->right = x->left; tone.push_back(x); EarStem e; e.part = k + 1; e.role = k == 7 ? Role::drums : k == 0 ? Role::bass : Role::synth; e.audio = x; u.stems.push_back(e); }
        auto all = std::make_shared<PartAudio>(); all->rate = 48000; all->left.assign(m, 0); for (auto& x : tone) for (size_t i = 0; i < m; i++) all->left[i] += x->left[i]; all->right = all->left; u.original = all; f = listen(u); for (auto& p : f.places) std::printf("    part %d said to be %d late\n", p.part, (int) p.late); CHECK(f.places.empty() && f.leaks.empty() && f.missing < -90);
        u.stems[7].audio = moved(*tone[7], 1); f = listen(u); CHECK(f.places.size() == 1 && f.places[0].part == 8 && f.places[0].late == 1); CHECK(f.missing < -90); }
    // recordings that say when they were started, and stopping early
    t.stems = stems; for (auto& x : t.stems) x.fileStart = 3600; t.stems[1].fileStart = 3600.5; f = listen(t); CHECK(f.places.size() == 1 && f.places[0].late == -24000); BuildControl stop; stop.cancelled = true; bool stopped = false; try { listen(t, &stop); } catch (const BuildCancelled&) { stopped = true; } CHECK(stopped); EarTask none; CHECK(listen(none).places.empty());
}

TEST("Listening: the finished song among the stems") {
    Studio studio(2); const Song s = band(120, 4, false, 0, { 0, true }, 0, 8); EarTask t = taskOf(s, studio); t.find = Song::findPlaces; const auto stems = t.stems; const auto n = (size_t) (s.seconds * 48000);
    const auto together = [&](double voices) { auto m = std::make_shared<PartAudio>(); m->rate = 48000; m->left.assign(n, 0); m->right = m->left; for (auto& x : stems) { const float g = x.role == Role::voice ? (float) voices : 1.f; for (size_t i = 0; i < std::min(n, (size_t) x.audio->length()); i++) { m->left[i] += x.audio->channel(0)[i] * g; m->right[i] += x.audio->channel(1)[i] * g; } } return m; };
    const auto with = [&](std::shared_ptr<PartAudio> a, Role r = Role::other) { EarTask u = t; u.stems.push_back(stems[0]); auto& e = u.stems.back(); e.part = 99; e.role = r; e.audio = a; return listen(u); }; const auto mix = together(1);
    Findings f = listen(t); CHECK(f.whole == 0 && !f.compared); f = with(mix); CHECK(f.whole == 99 && !f.band && f.places.empty() && f.twins.empty() && f.leaks.empty()); CHECK(f.compared && f.missing < -90);         // and the stems are compared with it already
    f = with(moved(*mix, 1105, .4), Role::voice); CHECK(f.whole == 99); auto loud = moved(*mix, 0, 4); for (auto* c : { &loud->left, &loud->right }) for (auto& x : *c) x = std::tanh(x); f = with(loud); CHECK(f.whole == 99 && !f.band);        // later and softer, or mastered hard
    f = with(together(0)); CHECK(f.whole == 99 && f.band && !f.compared); CHECK(describe(s, f).find("band plays twice") != std::string::npos);
    // no false alarms: a doubled stem, one very loud stem, two of the stems in one file, and very leaky stems
    CHECK(with(moved(*stems[1].audio, 0, .8), stems[1].role).whole == 0); { EarTask u = t; for (size_t i = 0; i < stems.size(); i++) { u.stems = stems; u.stems[i].audio = moved(*stems[i].audio, 0, 5); CHECK(listen(u).whole == 0); } } { auto two = moved(*stems[1].audio, 0); for (size_t i = 0; i < n && i < two->left.size() && i < (size_t) stems[2].audio->length(); i++) { two->left[i] += stems[2].audio->channel(0)[i]; two->right[i] += stems[2].audio->channel(1)[i]; } CHECK(with(two).whole == 0); }
    { EarTask u = t; for (size_t i = 0; i < stems.size(); i++) { auto x = moved(*stems[i].audio, 0); for (size_t k = 0; k < x->left.size() && k < n; k++) { x->left[k] += mix->left[k] * .1f; x->right[k] += mix->right[k] * .1f; } u.stems[i].audio = x; } CHECK(listen(u).whole == 0); }
}
