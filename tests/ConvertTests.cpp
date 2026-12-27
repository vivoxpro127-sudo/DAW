// Turning stems into notes and instruments: the notes, the drum hits, the instruments and effects made from them, and what is kept.
#include "Check.h"
#include "Convert.h"
#include "Desk.h"
#include "Export.h"
#include "Import.h"
#include "Loops.h"
#include "SongFile.h"

using namespace wb;
Song smallSong();

namespace {
struct Folder { fs::path p; Folder() { static int n = 0; p = fs::temp_directory_path() / ("workbench-convert-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(++n)); fs::create_directories(p); } ~Folder() { std::error_code e; fs::remove_all(p, e); } };
double level(const Samples& x, size_t from, size_t to) { double s = 0; for (size_t i = from; i < std::min(to, x.size()); i++) s += (double) x[i] * x[i]; return 10 * std::log10(s / (double) (to - from) + 1e-30); }

// How far what was heard is from what was expected, in dB. What is heard comes a little later: the mixer's own delay, and up to 31 samples to line itself up
double apart(const Samples& heard, const Mixer& m, const Samples& expected, size_t from, size_t to) { double best = 1e9; for (size_t w = 0; w < 32; w++) { const size_t late = (size_t) m.delay() + (size_t) std::lround(m.rate().perSecond * .005) + w; double d = 0, all = 0; for (size_t i = from; i < to && i + late < heard.size(); i++) { const double x = (double) heard[i + late] - (double) expected[i]; d += x * x; all += (double) expected[i] * expected[i]; } best = std::min(best, 10 * std::log10(d / all + 1e-30)); } return best; }
void both(const PartAudio& a, Samples& l, Samples& r) { l.resize((size_t) a.length()); r = l; std::vector<float> room((size_t) a.length()); for (int c = 0; c < 2; c++) { const float* x = a.read(a.oneChannel() ? 0 : c, 0, (int) a.length(), room.data()); std::copy(x, x + a.length(), (c ? r : l).begin()); } }
// A made-up song of 16 bars (the snare comes in at bar 9), saved the way the stem notebook saves it: one WAV for each stem, and the band in one file
Song played(double rate) {
    Song s; s.title = "Copper Lanes"; s.rate = rate; s.timing = Timing(.4, { { 0, 124, 4, 4 } }); std::vector<Note> drums, bass, keys; const int roots[] = { 9, 5, 0, 7 };
    for (int b = 0; b < 16; b++) { const double at = b * 16; const int root = roots[b % 4]; for (int k = 0; k < 4; k++) { drums.push_back({ at + k * 4, .5, 36, 112 }); if (k % 2 && b >= 8) drums.push_back({ at + k * 4, .5, 38, 100 }); drums.push_back({ at + k * 4 + 2, .5, 42, 80 }); } for (int k = 0; k < 16; k += 4) bass.push_back({ at + k, 3, 36. + root, 95 }); for (int n : { 0, root == 9 ? 3 : 4, 7 }) { keys.push_back({ at, 7, 60. + (root + n) % 12, 85 }); keys.push_back({ at + 8, 7, 60. + (root + n) % 12, 85 }); } }
    const auto add = [&](const char* name, Role r, const char* sound, std::vector<Note> n) { Part p; p.id = s.newId(); p.name = name; p.role = r; p.source().sound = sound; p.notes = makeNotes(std::move(n)); s.parts.push_back(p); }; add("drums", Role::drums, "drums-house", drums); add("bass", Role::bass, "bass-synth", bass); add("other", Role::other, "key-electric", keys); s.seconds = s.timing.secondsOfBar(16) + .5; return s;
}
void saveStems(const Song& s, const fs::path& to) {
    fs::create_directories(to); Studio studio(2); std::vector<Samples> sum; for (auto& p : s.parts) { const auto a = studio.waitFor(recipeOf(s, p, {})).audio; const auto n = std::min<int64_t>(a->length(), (int64_t) (s.seconds * s.rate)); Samples l((size_t) n), r((size_t) n); for (int64_t i = 0; i < n; i++) { l[(size_t) i] = a->channel(0)[i] * .6f; r[(size_t) i] = a->channel(1)[i] * .6f; } if (sum.empty()) sum = { l, r }; else for (size_t i = 0; i < std::min(l.size(), sum[0].size()); i++) { sum[0][i] += l[i]; sum[1][i] += r[i]; } WavWriter w(to / (p.name + ".wav"), s.rate, Depth::bits16, n); w.write(l.data(), r.data(), (int) n); w.close(); }
    WavWriter w(to / "instrumental.wav", s.rate, Depth::bits16, (int64_t) sum[0].size()); w.write(sum[0].data(), sum[1].data(), (int) sum[0].size()); w.close();
}
// How many of the true notes were found, and how many were made up. Same key, start within 50 ms
struct Score { int right = 0, truth = 0, found = 0; double both() const { return truth + found ? 2. * right / (truth + found) : 0; } };
Drum drumLike(double pitch) { const Drum d = drumFor(pitch); return d == Drum::clap ? Drum::snare : d; }        // they are easily taken for each other
Score score(const Song& a, const Part& p, const Song& b, const Part& q, bool drums) {
    Score s; s.truth = (int) p.notes->size(); s.found = (int) q.notes->size(); std::vector<bool> used(q.notes->size()); for (auto& n : *p.notes) for (size_t i = 0; i < q.notes->size(); i++) { const auto& m = (*q.notes)[i]; if (!used[i] && (drums ? drumLike(m.pitch) == drumLike(n.pitch) : m.pitch == n.pitch) && std::abs(a.timing.seconds(n.start) - b.timing.seconds(m.start)) < .05) { used[i] = true; s.right++; break; } } return s;
}
// Every note of these parts, written out in full as another instrument would play them
std::vector<Note> allNotes(const Song& s, const std::function<bool(const Part&)>& which) { std::vector<Note> v; for (auto& p : s.parts) if (p.notes && which(p)) for (auto& n : writtenOut(*p.notes, p.kitSounds, true)) v.push_back(n); return v; }
void convertAt(double rate) {
    Folder f; const Song truth = played(rate); saveStems(truth, f.p / "Copper Lanes" / "stems"); const Library lib(f.p / "songs", {}); auto o = importSong(lib, lookAt({ f.p / "Copper Lanes" }), ""); CHECK_SAME(o.song.title, "Copper Lanes"); CHECK(o.song.rate == rate && o.song.parts.size() == 4); CHECK(o.song.toFind & Song::findNotes);
    // the whole band in one file has a row of its own, switched off, and plays instead of the others, never with them
    { const Part& b = o.song.parts.back(); CHECK(b.band && b.muted && b.spare && b.name == "Instrumental" && !canConvert(o.song, b)); Song x = o.song; CHECK(!x.insteadOf(x.parts[0])); x.parts.back().muted = false; for (size_t i = 0; i < 3; i++) CHECK(x.insteadOf(x.parts[i]) == &x.parts.back() && !heard(x, x.parts[i], {})); CHECK(heard(x, x.parts.back(), {})); x.parts[0].role = Role::voice; CHECK(heard(x, x.parts[0], {})); }
    std::vector<std::string> said; const auto c = convert(o.folder, o.song, {}, [&](const std::string& t) { said.push_back(t); }); const Song& s = c.song; CHECK(c.parts == 3 && !s.toFind && said.size() >= 6); CHECK_NEAR(s.timing.bpm(), 124, .02); CHECK(s.timing.steady()); for (auto& p : s.parts) CHECK(!canConvert(s, p)); std::string line; for (auto& m : c.messages) line += "\n      " + m;
    const auto named = [&](const Song& in, const char* n) -> const Part& { for (auto& p : in.parts) if (lower(p.name) == n) return p; throw std::runtime_error(std::string("no part called ") + n); }; const Part &drums = named(s, "drums"), &bass = named(s, "bass"), &other = named(s, "other");
    for (const Part* q : { &drums, &bass }) CHECK(q->converted() && q->playsSounds() && q->source().sound == (q->isDrums() ? kOwnKit : kOwnTone) && q->source().ownLevel && q->stem() == 0 && !q->muted); CHECK(drums.kitSounds.size() >= 3 && drums.kitSounds.size() <= 6);
    // the chords became a row of their own, and their stem waits beside it, switched off
    CHECK(other.isRecording() && other.muted && !other.notes); int rows = 0; for (auto& p : s.parts) if (p.from == other.id && p.notes) { rows++; CHECK(p.playsSounds() && !p.kitSounds.empty() && !p.muted && s.find(p.from) == &other); } CHECK(rows >= 1 && rows <= 2);
    for (auto& [name, id] : { std::pair { "drums", drums.id }, std::pair { "bass", bass.id }, std::pair { "other", other.id } }) {
        const Part& p = named(truth, name); Part q; q.notes = makeNotes(allNotes(s, [&](auto& x) { return x.id == id || x.from == id; })); const Score r = score(truth, p, s, q, p.isDrums()); line += "\n      " + p.name + " " + std::to_string(r.right) + " of " + std::to_string(r.truth) + ", found " + std::to_string(r.found); CHECK(r.both() > .85); CHECK(r.right > r.truth * (p.isDrums() ? .85 : .9));        // a hi-hat that always comes in the tail of a snare is heard as part of that snare
    }
    // the parts made from a stem are together about as loud as the stem, and sound like it
    Studio studio(2); for (const Part* stem : { &drums, &bass, &other }) {
        MixPlan m; m.rate = s.soundRate(); m.seconds = s.seconds; m.compressors = false; m.tail = 0; for (auto& p : s.parts) if (p.id == stem->id ? !p.muted : p.from == stem->id) { const auto now = studio.waitFor(recipeOf(s, p, o.folder)); CHECK(now.audio && now.note.empty() && now.trouble.empty()); if (!now.audio) continue; Take t; t.audio = now.audio; m.parts.push_back({ { t }, plainStrip(p, true) }); }
        const Rendered a = renderMix(m); const auto x = studio.waitFor(recipeOf(s, *stem, stem->stem(), o.folder)).audio; Samples l, r; both(*x, l, r); const double d = level(a.left, 0, a.left.size()) - level(l, 0, l.size()), same = alike(pictureOf(l.data(), r.data(), (int64_t) l.size(), rate), pictureOf(a.left.data(), a.right.data(), (int64_t) a.left.size(), rate)); char t[80]; std::snprintf(t, sizeof t, "\n      %s: %.1f dB from its stem, %.2f alike", stem->name.c_str(), d, same); line += t; CHECK(std::abs(d) < 3); CHECK(same > kCloseEnough);
    }
    std::printf("    %.0f: %s\n", rate, line.c_str());
    // one press away: the stem itself instead of what was made from it, and everything as it was afterwards
    Song x = s; Part& back = *x.find(other.id); back.muted = false; for (auto& p : x.parts) if (p.from == other.id) CHECK(x.insteadOf(p) == &back && !heard(x, p, {})); CHECK(heard(x, back, {})); CHECK(heard(x, *x.find(drums.id), {})); { Listening stems; stems.stems = true; for (auto& p : s.parts) CHECK(heard(s, p, stems) == (p.stem() >= 0 && !p.from && !p.band)); }
}
}

TEST("Converting: stems become notes and instruments at 44,100") { convertAt(44100); }
TEST("Converting: stems become notes and instruments at 48,000") { convertAt(48000); }

TEST("Converting: changes made while it works are kept, and given notes are used") {
    Song before = smallSong(); before.toFind = Song::findSpeed | Song::findKey | Song::findNotes; for (auto& p : before.parts) { p.notes = nullptr; p.source() = {}; p.source().kind = Source::Kind::recording; p.source().file = p.name + ".wav"; p.source().ownLevel = true; p.picks.clear(); p.space = 0; }
    Conversion c; c.song = before; c.song.toFind = 0; c.song.timing = Timing(.5, { { 0, 100, 4, 4 } }); c.song.guessedSpeed = true; auto& done = c.song.parts[0]; done.notes = makeNotes({ { 8, 2, 60, 100 } }); done.own = std::make_shared<const OwnTone>(); done.playing.follow = .6; done.space = .2; { Source q; q.sound = kOwnTone; q.ownLevel = true; done.sources.push_back(q); done.chosen = 1; }
    Song now = before; now.parts[0].volume = -5; now.parts[0].name = "Mine"; now.parts[0].tone = .3; takeIn(now, before, c); const auto& p = now.parts[0]; CHECK(p.volume == -5 && p.name == "Mine" && p.tone == .3 && p.space == .2 && p.chosen == 1 && p.playing.follow == .6 && p.notes->size() == 1 && now.timing == c.song.timing && !now.toFind && now.guessedSpeed);
    // the bars were corrected by hand meanwhile: they stay, and the notes keep their moments
    now = before; now.timing = Timing(0, { { 0, 120, 4, 4 } }); now.toFind &= ~Song::findSpeed; now.parts[0].space = .5; takeIn(now, before, c); CHECK(now.timing == Timing(0, { { 0, 120, 4, 4 } }) && now.parts[0].space == .5); CHECK_NEAR(now.timing.seconds((*now.parts[0].notes)[0].start), c.song.timing.seconds(8), 1e-6);
    // the finished song, taken for a stem and turned into an instrument, can still become the original mix
    { Song x = before; takeIn(x, before, c); const int id = x.parts[0].id; const auto file = x.parts[0].sources[0].file; const size_t n = x.parts.size(); CHECK(x.parts[0].playsSounds() && x.useAsOriginal(id) && x.hasOriginal && x.original.file == file && x.parts.size() == n - 1 && !x.find(id)); }
    // a part was removed, and another got a second recording
    now = before; now.parts.erase(now.parts.begin() + 1); now.parts[0].sources.push_back(now.parts[0].sources[0]); takeIn(now, before, c); CHECK(now.parts[0].sources.size() == 3 && now.parts[0].chosen == 2 && now.parts[0].source().sound == kOwnTone);
}

// A stem that never repeats itself: something that howls up and down, through noise
TEST("Converting: a stem whose notes cannot be written down well stays exactly what it is") {
    Folder f; const Song truth = played(44100); saveStems(truth, f.p / "Copper Lanes"); { Random q(5); const int n = (int) (truth.seconds * 44100); Samples l((size_t) n), r((size_t) n); double hz = 500, to = 900, turn = 0, low = 0, loud = .5, aim = .5; for (int i = 0; i < n; i++) { if (i % 7919 == 0) { to = 200 * std::pow(2, q.next() * 3.5); aim = q.next(); } hz += (to - hz) * 3e-4; loud += (aim - loud) * 2e-4; turn += hz / 44100; low += (q.next() - .5 - low) * .2; l[(size_t) i] = (float) (loud * (.25 * std::sin(kTau * turn) + .5 * low)); r[(size_t) i] = (float) (loud * (.25 * std::sin(kTau * turn) - .4 * low)); }
        WavWriter w(f.p / "Copper Lanes" / "other.wav", 44100, Depth::bits16, n); w.write(l.data(), r.data(), n); w.close(); }
    const Library lib(f.p / "songs", {}); auto o = importSong(lib, lookAt({ f.p / "Copper Lanes" }), ""); const auto c = convert(o.folder, o.song); const Part* p = nullptr; for (auto& x : c.song.parts) if (lower(x.name) == "other") p = &x; CHECK(p != nullptr); if (!p) return; const Part* before = o.song.find(p->id); CHECK(*p == *before && p->isRecording() && !p->muted && !p->notes);
    CHECK(std::none_of(c.song.parts.begin(), c.song.parts.end(), [&](auto& x) { return x.from == p->id; })); CHECK(c.parts == 2); bool told = false; for (auto& m : c.messages) { std::printf("    %s\n", m.c_str()); told = told || (m.find("ther") != std::string::npos && m.find("stays the recording it is") != std::string::npos); } CHECK(told);
}

TEST("Rows made out of a stem: they move along with it, go with it, and every sound has a row") {
    Song s = smallSong(); s.rate = 48000; s.timing = Timing(.5, { { 0, 120, 4, 4 } }); s.parts.resize(3); for (auto& p : s.parts) { p.sources.assign(1, Source {}); p.source().kind = Source::Kind::recording; p.source().file = p.name + ".wav"; p.source().ownLevel = true; p.notes = nullptr; p.chosen = 0; p.picks.clear(); } const int id = s.parts[1].id;
    Part row; row.id = s.newId(); row.name = "Synth 1"; row.role = Role::synth; row.from = id; row.source().sound = kOwnKit; row.ownKit = "Synth 1"; row.kitSounds = { { 60, 0, 60, "C4 E4", { 64 } }, { 60, 1, 60, "C4", {} } }; row.notes = makeNotes({ { 4, 2, 60, 100 }, { 8, 2, 60, 90 } }); s.parts.push_back(row); Part rest; rest.id = s.newId(); rest.name = "The rest"; rest.from = id; rest.sources[0] = s.parts[1].source(); s.parts.push_back(rest); s.parts[1].muted = true;
    Song x = s; x.moveStem(id, 480); CHECK(x.find(id)->source().shift == 480 && x.find(rest.id)->source().shift == 480 && x.parts[0].source().shift == s.parts[0].source().shift); CHECK_NEAR(x.timing.seconds((*x.find(row.id)->notes)[0].start), s.timing.seconds(4) + .01, 1e-9); CHECK_NEAR((*x.find(row.id)->notes)[1].length, 2, 1e-9); x.moveStem(id, -480); CHECK(x.find(id)->source().shift == 0); CHECK_NEAR((*x.find(row.id)->notes)[0].start, 4, 1e-9);
    x = s; CHECK(x.useAsOriginal(id)); CHECK(x.parts.size() == 2 && x.hasOriginal && !x.find(row.id) && !x.find(rest.id)); x = s; x.removePart(id); CHECK(x.parts.size() == 4 && x.find(row.id)->from == 0);
    // written out in full for another instrument, and the rows of a drum kit from the highest to the bass drum
    CHECK(writtenOut(*row.notes, row.kitSounds, false).size() == 4); Part d; d.role = Role::drums; d.kitSounds = { { 36, 0, 36, "Kick", {} }, { 42, 0, 42, "Hi-hat", {} }, { 35, 0, 36, "Kick 2", {} }, { 38, 0, 38, "Snare", {} } }; const auto rows = soundRows(d, true); CHECK(rows.size() == 4 && rows[0].name == "Hi-hat" && rows[1].name == "Snare" && rows[2].name == "Kick" && rows[3].name == "Kick 2"); CHECK(soundRow(rows, { 0, 1, 35, 100 }) == 3 && soundRow(rows, { 0, 1, 50, 100 }) == -1);
    d.kitSounds.clear(); d.notes = makeNotes({ { 0, 1, 51, 100 } }); CHECK(soundRows(d, false).size() == 1 && soundRows(d, true).size() == 8 && soundRow(soundRows(d, true), { 0, 1, 40, 100 }) == 6);
}

TEST("Converting: exact speed from many moments, and tidy notes") {
    std::vector<double> at; Random q(3); for (int i = 0; i < 400; i++) at.push_back(.73 + i * 60 / 127.5 / 2 + (q.next() - .5) * .006); const Timing t = exactly(Timing(.75, { { 0, 127.31, 4, 4 } }), at, at.back()); CHECK_NEAR(t.bpm(), 127.5, 1e-9); CHECK_NEAR(t.seconds(4), .73 + 60 / 127.5, .004);
    for (auto& x : at) x += (q.next() - .5) * .4; const Timing loose(.75, { { 0, 127.31, 4, 4 } }); CHECK(exactly(loose, at, at.back()) == loose);         // nothing that lies on beats: nothing is changed
    std::vector<Note> n; for (int i = 0; i < 20; i++) n.push_back({ i + (i % 3 - 1) * .06, .9, 60, 100 }); tidy(n, Timing(120), .03); for (int i = 0; i < 20; i++) CHECK(n[(size_t) i].start == i); n = { { 3.62, .5, 33, 85 }, { 4.12, .06, 33, 89 }, { 8, 1, 33, 90 }, { 8.4, 1, 45, 90 } }; join(n, Timing(145), .085); CHECK(n.size() == 3 && n[0].start == 4.12 && n[0].strength == 89 && n[1].length == 1); n.clear(); for (int i = 0; i < 20; i++) n.push_back({ i + .4, .9, 60, 100 }); tidy(n, Timing(120), .03); CHECK(n[3].start == 3.4);
}

TEST("Instruments: made from a stem, they keep its tuning and its tone") {
    // a tone whose overtones fall by 9 dB each octave, 23 cents too high
    auto a = std::make_shared<PartAudio>(); a->rate = 44100; a->left.assign(44100 * 20, 0); std::vector<FoundNote> notes; for (int i = 0; i < 40; i++) { const int key = 45 + (i * 7) % 24; const double at = .1 + i * .48, hz = 440 * std::pow(2, (key - 69 + .23) / 12); notes.push_back({ at, at + .4, key, 0, 1 }); for (int k = 0; k < 44100 * .44; k++) { const double t = k / 44100., g = std::min(1., t / .004) * (t > .4 ? std::max(0., 1 - (t - .4) / .04) : 1); double x = 0; for (int h = 1; h <= 20 && h * hz < 18000; h++) x += std::sin(kTau * h * hz * t + h) * std::pow(h, -1.5); a->left[(size_t) (at * 44100) + (size_t) k] += (float) (x * g * .1); } } a->right = a->left;
    const double cents = tuningOf(*a, 0, notes); CHECK_NEAR(cents, 23, 1.5); const OwnTone t = learnTone(*a, 0, notes, cents); CHECK(t.voices == 1); const auto at = [&](int i, double hz) { return t.level[(size_t) i][4] + t.bodyAt(hz * OwnTone::overtone[(size_t) i]); }; for (int i : { 1, 3, 7 }) CHECK_NEAR(at(i, 200) - at(0, 200), -30 * std::log10(OwnTone::overtone[(size_t) i]), 3); CHECK(t.release < .3);
}

TEST("Effects: at rest they change nothing, and playing equals saving with all of them") {
    Song s = smallSong(); s.compressors = false; s.finish = false; s.seconds = std::min(s.seconds, 6.); for (auto& p : s.parts) p.muted = &p != &s.parts[1]; Folder f; Studio studio(2); const auto& p = s.parts[1]; const auto audio = studio.waitFor(recipeOf(s, p, f.p)).audio;
    const auto mix = [&](StripSettings t, double gain = 1) { MixPlan m; m.rate = s.soundRate(); m.seconds = s.seconds; m.compressors = false; m.tail = 0; Take k; k.audio = audio; k.gain = (float) gain; m.parts = { { { k }, t } }; return renderMix(m); }; StripSettings none; none.heard = true; const auto plain = mix(none); StripSettings t = none; t.echoSeconds = .3; const auto rest = mix(t); CHECK(plain.left == rest.left && plain.right == rest.right);
    struct Way { const char* name; double StripSettings::* value; double by; }; for (const Way& w : { Way { "drive", &StripSettings::drive, .7 }, Way { "bass", &StripSettings::low, .6 }, Way { "middle", &StripSettings::mid, -.8 }, Way { "punch", &StripSettings::punch, .8 }, Way { "width", &StripSettings::width, .7 }, Way { "echo", &StripSettings::echo, .5 } }) {
        StripSettings x = none; x.echoSeconds = .3; x.*w.value = w.by; const auto a = mix(x), b = mix(x, .25); double far = 0, off = 0, most = 0; for (size_t i = 0; i < a.left.size(); i++) { far = std::max(far, (double) std::abs(a.left[i] - plain.left[i])); most = std::max(most, (double) std::abs(a.left[i])); off = std::max(off, std::abs((double) b.left[i] * 4 - (double) a.left[i])); } if (far < 1e-3) fail(__FILE__, __LINE__, "%s does nothing", w.name); if (most > 4 || !(most > 0)) fail(__FILE__, __LINE__, "%s is far too loud: %g", w.name, most); if (std::string(w.name) != "drive" && off > 4e-3) fail(__FILE__, __LINE__, "%s depends on the level: %g", w.name, off);
    }
    auto& e = s.parts[1].effects; e.drive = .4; e.low = .3; e.mid = -.2; e.punch = .5; e.width = .4; e.echo = .3; e.echoSteps = 2; Desk d(studio); d.open(s, f.p); for (int i = 0; i < 3000 && (d.tick(), d.waiting()); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5)); Samples l(48000 * 5), r(48000 * 5); d.play(); for (size_t i = 0; i < l.size(); i += 480) d.mixer().process(l.data() + i, r.data() + i, 480);
    const auto saved = mix(stripFor(s, s.parts[1])); const double off = apart(l, d.mixer(), saved.left, 4800, 48000 * 4); std::printf("    %.1f dB apart\n", off); CHECK(off < -70);
}

// Everything heard now, straight from the desk
std::vector<Samples> listen(Desk& d, int length) { std::vector<Samples> out(2, Samples((size_t) length)); d.play(); for (size_t i = 0; i < out[0].size(); i += 441) d.mixer().process(out[0].data() + i, out[1].data() + i, 441); d.pause(); return out; }

TEST("Instruments: kept in the project, on another computer too, and the stems stay one press away") {
    Folder f; const Song truth = played(44100); saveStems(truth, f.p / "Copper Lanes"); const Library lib(f.p / "songs", {}); auto o = importSong(lib, lookAt({ f.p / "Copper Lanes" }), ""); Song s = convert(o.folder, o.song).song; const auto find = [](Song& in, Role r, bool made) -> Part& { for (auto& p : in.parts) if (p.role == r && (p.from != 0) == made && !p.band) return p; throw std::runtime_error("a part is missing"); };
    { auto& e = find(s, Role::bass, false); e.effects = { .1, .2, -.3, .4, .5, .6, 5 }; e.playing.knobs = { .1, -.2, .3, -.4, 1 }; e.playing.tuning = 12.5; } lib.save(o.folder, s); const Song back = lib.open(o.folder).song; CHECK(back.parts == s.parts); Studio studio(2); const int bass = find(s, Role::bass, false).id, drums = find(s, Role::drums, false).id, other = find(s, Role::other, false).id;
    const fs::path zip = f.p / "packed.zip"; packProject(s, o.folder, zip); const Library elsewhere(f.p / "elsewhere", {}); const auto there = elsewhere.add({ "", zip, {}, {} }); for (auto& m : there.messages) std::printf("    %s\n", m.c_str()); CHECK(there.messages.empty() && there.song.parts == s.parts); for (size_t i = 0; i < s.parts.size(); i++) { const auto a = studio.waitFor(recipeOf(s, s.parts[i], o.folder)), b = studio.waitFor(recipeOf(there.song, there.song.parts[i], there.folder)); CHECK(a.audio && b.audio && b.note.empty() && a.audio->length() == b.audio->length()); Samples al, ar, bl, br; both(*a.audio, al, ar); both(*b.audio, bl, br); CHECK(al == bl && ar == br); }
    // a kit whose files are gone is replaced, and that is told
    Song lost = s; lost.find(drums)->ownKit = "nowhere"; const auto gone = studio.waitFor(recipeOf(lost, *lost.find(drums), o.folder)); CHECK(gone.audio && !gone.note.empty());
    // the rows of the synths play like any other instrument, also with a built-in sound instead of their own
    for (auto& p : s.parts) if (p.from == other && p.notes) { Song x = s; Part& q = *x.find(p.id); Source built; built.sound = "key-electric"; q.sources.push_back(built); q.chosen = (int) q.sources.size() - 1; const auto a = studio.waitFor(recipeOf(x, q, o.folder)); CHECK(a.audio && a.note.empty()); }
    Desk d(studio); d.open(s, o.folder); const auto wait = [&] { for (int i = 0; i < 4000 && (d.tick(), d.waiting()); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5)); }; wait(); const auto a = d.state(bass).takes; CHECK(a.size() == 1); d.setStems(true); wait(); const auto b = d.state(bass).takes; CHECK(b.size() == 1 && b[0].audio != a[0].audio);
    // the stems alone, exactly as they are
    std::vector<Samples> sum(2, Samples(44100 * 4)); for (const int id : { drums, bass, other }) { const Part& p = *s.find(id); const auto x = readRecording(Library::recording(o.folder, p.sources[(size_t) p.stem()])); Samples l, r; both(*x, l, r); for (size_t i = 0; i < sum[0].size(); i++) { sum[0][i] += l[i]; sum[1][i] += r[i]; } } auto out = listen(d, 44100 * 4); const double off = apart(out[0], d.mixer(), sum[0], 4410, 44100 * 3); std::printf("    the stems themselves: %.1f dB apart\n", off); CHECK(off < -90);
    d.setStems(false); wait(); CHECK(d.state(bass).takes[0].audio == a[0].audio);
    // the stem of the synths switched on: it is heard once, and not a second time through the rows made from it
    Song x = s; for (auto& p : x.parts) p.muted = p.id != other && p.from != other; x.find(other)->muted = false; for (auto& p : x.parts) if (p.from == other) p.muted = false; Desk one(studio); one.open(x, o.folder); for (int i = 0; i < 4000 && (one.tick(), one.waiting()); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5)); for (auto& p : x.parts) CHECK(heard(x, p, {}) == (p.id == other));
    { const Part& p = *x.find(other); const auto whole = studio.waitFor(recipeOf(x, p, o.folder)).audio; MixPlan m; m.rate = x.soundRate(); m.seconds = x.seconds; m.compressors = x.compressors; m.tail = 0; Take t; t.audio = whole; m.parts = { { { t }, stripFor(x, p) } }; const auto alone = renderMix(m); const auto now = listen(one, 44100 * 4); const double same = apart(now[0], one.mixer(), alone.left, 4410, 44100 * 3); std::printf("    one stem instead of its rows: %.1f dB apart\n", same); CHECK(same < -70); }
}
