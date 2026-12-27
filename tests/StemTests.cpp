// Songs made of stems: how time runs, how the stems are mixed, and what is written to disk.
#include "Check.h"
#include "Desk.h"
#include "Export.h"
#include "SongFile.h"
#include "Zip.h"

using namespace wb;
Song smallSong(); fs::path makeWav(const fs::path&, double rate, double seconds, double level, double hz, int channels);

namespace {
struct Folder { fs::path p; Folder() { static int n = 0; p = fs::temp_directory_path() / ("workbench-stems-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(++n)); fs::create_directories(p / "Originals"); } ~Folder() { std::error_code e; fs::remove_all(p, e); } };
struct Player { Desk& d; Samples l, r; void run(double seconds) { const auto n = (size_t) (seconds * d.rate()); const size_t from = l.size(); l.resize(from + n); r.resize(from + n); for (size_t i = 0; i < n; i += 480) { d.mixer().process(l.data() + from + i, r.data() + from + i, (int) std::min<size_t>(480, n - i)); d.tick(); } } };
void settle(Desk& d) { for (int i = 0; i < 3000 && (d.tick(), d.waiting()); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5)); CHECK(!d.waiting()); }
double level(const Samples& x, size_t from, size_t to) { double s = 0; for (size_t i = from; i < to; i++) s += (double) x[i] * x[i]; return 10 * std::log10(s / (double) (to - from) + 1e-30); }
double jump(const Samples& x, size_t from, size_t to) { double m = 0; for (size_t i = from + 1; i < to; i++) m = std::max(m, (double) std::abs(x[i] - x[i - 1])); return m; }

// Noise that differs per stem, saved without any rounding, and an original mix that is exactly their sum.
struct Stems { Folder f; Song s; std::vector<Samples> l, r; Samples mixL, mixR; };
void makeStems(Stems& t, int count, double seconds, double rate) {
    Random q(9); const auto n = (size_t) (seconds * rate); t.mixL.assign(n, 0); t.mixR = t.mixL; t.s.title = "Stems"; t.s.rate = rate; t.s.seconds = seconds; t.s.compressors = false; t.s.finish = false; t.s.timing = Timing(120);
    const auto save = [&](const std::string& name, const Samples& l, const Samples& r) { WavWriter w(t.f.p / "Originals" / name, rate, Depth::bits32, (int64_t) l.size()); w.write(l.data(), r.data(), (int) l.size()); w.close(); Source s; s.kind = Source::Kind::recording; s.file = name; s.fingerprint = "x"; s.ownLevel = true; s.measured = true; s.loudness = -20; return s; };
    for (int k = 0; k < count; k++) {
        Samples a(n), b(n); double x = 0, y = 0; for (size_t i = 0; i < n; i++) { x += (q.next() - .5 - x) * (.05 + .1 * k); y += (q.next() - .5 - y) * (.05 + .1 * k); a[i] = (float) (x * .5); b[i] = (float) (y * .5); t.mixL[i] += a[i]; t.mixR[i] += b[i]; }
        Part p; p.id = k + 1; p.name = "Stem " + std::to_string(k + 1); p.role = k ? Role::synth : Role::voice; p.source() = save("stem" + std::to_string(k + 1) + ".wav", a, b); t.s.parts.push_back(p); t.l.push_back(a); t.r.push_back(b);
    }
    t.s.hasOriginal = t.s.originalIsWhole = true; t.s.matchOriginal = false; t.s.original = save("mix.wav", t.mixL, t.mixR);
}
}

TEST("Time: steady, drifting, other bars, and corrections by hand") {
    const Timing plain(131); CHECK(plain.plain() && plain.bpm() == 131); CHECK_NEAR(plain.seconds(16), 240 / 131., 1e-12); CHECK(plain.barAt(plain.secondsOfBar(57)) == 57); CHECK(plain.barAt(plain.secondsOfBar(57) - .001) == 56);
    const Timing late(90, 3, 4, .35); CHECK_NEAR(late.secondsOfBar(4), .35 + 4 * 2, 1e-12); CHECK(late.barAt(.2) == -1); CHECK_NEAR(late.steps(0), -.35 / (60 / 90. / 4), 1e-9); CHECK_NEAR(late.feltSpeed(), 90, 0);
    CHECK_NEAR(Timing(90, 6, 8).feltSpeed(), 60, 1e-9); CHECK_NEAR(Timing(90, 6, 8).secondsOfBar(1), 2, 1e-12); CHECK(Timing::beatSteps(7, 8) == 2 && Timing::beatSteps(4, 4) == 4 && Timing::beatSteps(3, 8) == 2);
    std::vector<Tempo> c; for (int i = 0; i < 80; i++) c.push_back({ i, 100 + 4 * std::sin(i / 9.), 4, 4 }); const Timing drift(.8, c); CHECK(!drift.steady()); CHECK_NEAR(drift.bpm(), 100.8, 1);
    double at = .8; for (int i = 0; i < 80; i++) { CHECK_NEAR(drift.secondsOfBar(i), at, 1e-9); at += 240 / c[(size_t) i].bpm; } for (double s = 0; s < 150; s += .37) CHECK_NEAR(drift.seconds(drift.steps(s)), s, 1e-9);
    const Timing moved = drift.withBarAt(40, drift.secondsOfBar(40) + .06); for (int i : { 0, 39, 41, 60 }) CHECK_NEAR(moved.secondsOfBar(i), drift.secondsOfBar(i), 1e-9); CHECK_NEAR(moved.secondsOfBar(40), drift.secondsOfBar(40) + .06, 1e-9); CHECK(drift.withBarAt(40, 1) == drift);
    const Timing fit = plain.withBarAt(100, 100 * 240 / 130.); CHECK(fit.steady()); CHECK_NEAR(fit.bpm(), 130, 1e-9);
    const Timing three = drift.withMeter(3, 4); CHECK(three.at(5).beats == 3); for (int i = 0; i < 25; i++) CHECK_NEAR(three.secondsOfBar(i * 4), drift.secondsOfBar(i * 3), 1e-9);
    CHECK(Timing(0, { { 0, 100, 4, 4 }, { 3, 100, 4, 4 }, { 5, 90, 4, 4 }, { 5, 80, 4, 4 } }).changes() == (std::vector<Tempo> { { 0, 100, 4, 4 }, { 5, 80, 4, 4 } })); CHECK(Timing(0, {}).bpm() == 120); CHECK(Timing(std::nan(""), {}).start() == 0);
}

TEST("Time: note files carry drifting speed, odd bars, lead-ins and the key") {
    Song s = smallSong(); std::vector<Tempo> c; for (int i = 0; i < 12; i++) c.push_back({ i, 100 + 1.7 * i, i < 6 ? 4 : 7, i < 6 ? 4 : 8 }); s.timing = Timing(1.234, c); s.key = { 6, true };
    auto notes = *s.parts[1].notes; notes.push_back({ s.timing.steps(.4), 1, 50, 80 }); s.parts[1].notes = makeNotes(notes); s.sections = { { 0, "Start" }, { 7, "Odd" } };
    const NoteFile f = readNoteFile(writeNoteFile(s)); CHECK(f.key == s.key); CHECK_NEAR(f.timing.start(), 1.234, 1e-5); CHECK(f.sections == s.sections); CHECK(f.hasSpeed && f.hasMeter); CHECK(f.timing.at(7).beats == 7 && f.timing.at(7).unit == 8);
    for (size_t k = 0; k < 3; k++) for (size_t i = 0; i < f.tracks[k].notes.size(); i++) { const auto &a = f.tracks[k].notes[i], &b = (*s.parts[k].notes)[i]; CHECK_NEAR(f.timing.seconds(a.start), s.timing.seconds(b.start), 1e-4); CHECK_NEAR(f.timing.seconds(a.start + a.length), s.timing.seconds(b.start + b.length), 2e-4); }
    for (int t = 0; t < 12; t++) for (bool minor : { false, true }) { Song k = smallSong(); k.key = { t, minor }; const Key back = readNoteFile(writeNoteFile(k)).key; if (t == 0 && !minor) CHECK(!back.known()); else CHECK(back == k.key); }       // files say C major when they do not know
    Key k; CHECK(keyFrom("F# minor", k) && k == (Key { 6, true })); CHECK(keyFrom("Bb", k) && k == (Key { 10, false })); CHECK(keyFrom("c\xe2\x99\xaf" "m", k) && k == (Key { 1, true })); CHECK(!keyFrom("H", k) && !keyFrom("Quiet", k)); CHECK_SAME((Key { 3, false }).name(), "Eb major");
}

TEST("Time: notes sound on the beats of a drifting song") {
    Folder f; Song s; s.title = "x"; std::vector<Tempo> c; for (int i = 0; i < 8; i++) c.push_back({ i, 110 + 5. * i, 4, 4 }); s.timing = Timing(.5, c); s.seconds = 16; Part p; p.id = 1; p.name = "D"; p.role = Role::drums; p.source().sound = "drums-pop"; std::vector<Note> n; for (int i = 0; i < 7; i++) n.push_back({ i * 16., .5, 36, 110 }); p.notes = makeNotes(n); s.parts = { p };
    Studio studio(1); const Audio a = studio.waitFor(recipeOf(s, p, f.p)).audio; CHECK(a != nullptr); const Samples& x = a->left;
    for (int i = 0; i < 7; i++) { const auto at = (size_t) (s.timing.secondsOfBar(i) * 48000); float before = 0, after = 0; for (size_t k = 0; k < 480; k++) { before = std::max(before, std::abs(x[at - 490 + k])); after = std::max(after, std::abs(x[at + k])); } CHECK(after > .02 && after > before * 4); }
}

TEST("Stems: untouched, they add up to the original exactly, at several rates") {
    for (double rate : { 44100., 48000., 96000. }) {
        Stems t; makeStems(t, 6, 1.7, rate); Studio studio(2); SaveChoices c; c.finish = false; c.notes = c.song = false; c.zip = false; c.depth = Depth::bits32; c.parts = true;
        const auto r = saveFiles(t.s, t.f.p, studio, c, t.f.p); const auto a = readWav(r.where / "Stems.wav"); CHECK(a.info.frames == (int64_t) t.mixL.size()); double worst = 0; for (size_t i = 0; i < t.mixL.size(); i++) worst = std::max({ worst, (double) std::abs(a.channels[0][i] - t.mixL[i]), (double) std::abs(a.channels[1][i] - t.mixR[i]) }); CHECK(worst < 3e-7);
        const auto one = readWav(r.where / "Parts" / "Stem 3.wav"); CHECK(one.channels[0] == t.l[2] && one.channels[1] == t.r[2]);        // a single stem comes out bit for bit
        // and that is also what is heard
        Desk d(studio); d.open(t.s, t.f.p); settle(d); d.seek(.5); Player p { d, {}, {} }; d.play(); p.run(1); const int late = d.mixer().delay(), wait = 240; double apart = 1; for (int shift = 0; shift < 40; shift++) { double m = 0; for (size_t i = 5000; i < 20000; i++) m = std::max(m, (double) std::abs(p.l[i] - t.mixL[(size_t) ((int64_t) (.5 * rate) - (int64_t) roundHalfUp(wait * rate / 48000) - late - shift + (int64_t) i)])); apart = std::min(apart, m); } CHECK(apart < 3e-7);
    }
}

TEST("Stems: an untouched 24-bit stem is saved again bit for bit, and a changed one is rounded with care") {
    Stems t; makeStems(t, 2, 1.5, 48000); Random q(4); Samples l(72000), r(72000); for (auto* v : { &l, &r }) for (auto& x : *v) x = (float) std::floor((q.next() - .5) * 8000000) / 8388608.f; l[5] = -1; r[6] = 8388607.f / 8388608.f;
    { WavWriter w(t.f.p / "Originals" / "stem1.wav", 48000, Depth::bits24, 72000); CHECK(WavWriter::fits(Depth::bits24, l.data(), l.size())); w.saveExactly(); w.write(l.data(), r.data(), 72000); w.close(); } const auto first = readWav(t.f.p / "Originals" / "stem1.wav"); CHECK(first.info.bits == 24 && first.channels[0] == l && first.channels[1] == r);
    Studio studio(2); SaveChoices c; c.finish = false; c.notes = c.song = false; c.zip = false; c.depth = Depth::bits24; c.parts = true; auto one = readWav(saveFiles(t.s, t.f.p, studio, c, t.f.p).where / "Parts" / "Stem 1.wav"); CHECK(one.channels[0] == l && one.channels[1] == r);
    CHECK(!WavWriter::fits(Depth::bits16, l.data(), l.size())); t.s.parts[0].volume = -1; one = readWav(saveFiles(t.s, t.f.p, studio, c, t.f.p).where / "Parts" / "Stem 1.wav"); const float g = (float) std::pow(10, -.05); float worst = 0; for (size_t i = 0; i < l.size(); i++) worst = std::max(worst, std::abs(one.channels[0][i] - l[i] * g)); CHECK(worst > 0 && worst < 3.f / 8388608);
    const float beyond[] = { 0, 1 }; CHECK(!WavWriter::fits(Depth::bits24, beyond, 2) && WavWriter::fits(Depth::bits32, beyond, 2));
}

TEST("Echo: resting in silence changes nothing") {
    Random q(8); Samples a(9000), b(9000); for (size_t i = 700; i < a.size(); i++) { a[i] = (float) (q.next() - .5) * std::exp(-(float) i / 2000); b[i] = (float) (q.next() - .5) * std::exp(-(float) i / 2000); }
    const auto go = [&](float tiny) { auto e = makeEcho(Rate { 48000 }, a, b); Samples l(200000, 0.f), r(l); for (int at : { 1000, 1001, 40000, 41333, 120007 }) { l[(size_t) at] = .5f; r[(size_t) at + 90] = -.25f; } if (tiny != 0) for (size_t i = 0; i < l.size(); i++) l[i] += tiny; const Moment m { nullptr }; Random size(2); for (int at = 0; at < 200000;) { const int n = std::min(200000 - at, 1 + (int) (size.next() * 128)); e->process(l.data() + at, r.data() + at, n, m); at += n; } l.insert(l.end(), r.begin(), r.end()); return l; };
    const auto rested = go(0), awake = go(1e-30f); float worst = 0, top = 0; for (size_t i = 0; i < rested.size(); i++) { worst = std::max(worst, std::abs(rested[i] - awake[i])); top = std::max(top, std::abs(rested[i])); } CHECK(top > .1f && worst < 1e-7f);         // the second never rests, because something far below hearing goes in
}

TEST("Stems: what is missing, nudging, versions in some sections, left to right") {
    Stems t; makeStems(t, 4, 6, 48000); Studio studio(2); Desk d(studio); t.s.sections = { { 0, "A" }, { 1, "B" }, { 2, "C" } }; Song s = t.s; s.parts[1].tone = .5; s.parts[1].volume = -9; s.parts[2].muted = true; s.parts[2].position = -1; s.volume = -3; d.open(s, t.f.p); settle(d); Player p { d, {}, {} };
    d.setMissing(true); settle(d); d.play(); p.run(2); CHECK(level(p.l, 48000, 96000) < -120);                                       // nothing is missing, whatever the mix sounds like
    s.parts[3].spare = true; d.update(s); settle(d); p.l.clear(); p.r.clear(); p.run(1); const double gone = level(p.l, 24000, 48000), stem = level(t.l[3], 0, t.l[3].size()); CHECK_NEAR(gone, stem, 1);         // one stem left out: it is what is missing
    s.parts[3].spare = false; s.parts[3].source().shift = 1; d.update(s); settle(d); p.l.clear(); p.r.clear(); p.run(1); CHECK(level(p.l, 24000, 48000) > -90);                                      // a single sample out of line shows
    d.pause(); p.run(.1); d.setMissing(false);

    // a stem moved by 100 samples, and one that starts before the song
    SaveChoices c; c.finish = c.notes = c.song = c.zip = false; c.depth = Depth::bits32; Song one = t.s; one.parts.resize(1); one.parts[0].source().shift = 100; auto a = readWav(saveFiles(one, t.f.p, studio, c, t.f.p).where / "Stems.wav"); bool same = true; for (size_t i = 0; i + 100 < t.l[0].size(); i++) same = same && a.channels[0][i + 100] == t.l[0][i]; CHECK(same && a.channels[0][99] == 0);
    one.parts[0].source().shift = -250; a = readWav(saveFiles(one, t.f.p, studio, c, t.f.p).where / "Stems.wav"); same = true; for (size_t i = 0; i + 250 < t.l[0].size(); i++) same = same && a.channels[0][i] == t.l[0][i + 250]; CHECK(same);

    // another version in the second bar only (bars last 2 seconds)
    one = t.s; one.parts.resize(1); one.parts[0].sources.push_back(t.s.parts[1].source()); one.parts[0].pick(1, 2, 1); CHECK(one.parts[0].sourceAt(0) == 0 && one.parts[0].sourceAt(1) == 1 && one.parts[0].sourceAt(2) == 0); a = readWav(saveFiles(one, t.f.p, studio, c, t.f.p).where / "Stems.wav");
    const auto equal = [&](const Samples& x, double from, double to) { for (auto i = (size_t) (from * 48000); i < (size_t) (to * 48000); i++) if (a.channels[0][i] != x[i]) return false; return true; }; CHECK(equal(t.l[0], 0, 1.98)); CHECK(equal(t.l[1], 2.02, 3.98)); CHECK(equal(t.l[0], 4.02, 6)); CHECK(jump(a.channels[0], 95000, 97000) < 1.3 * std::max(jump(t.l[0], 95000, 97000), jump(t.l[1], 95000, 97000)));
    one.parts[0].pick(0, 1, 1); CHECK(one.parts[0].picks == (std::vector<Pick> { { 0, 1 }, { 2, 0 } })); one.parts[0].pick(0, 3, 0); CHECK(one.parts[0].picks.empty());

    // left to right: the middle is untouched, and nothing is lost at the sides
    one = t.s; one.parts.resize(1); for (double at : { -1., -.5, 1. }) { one.parts[0].position = at; a = readWav(saveFiles(one, t.f.p, studio, c, t.f.p).where / "Stems.wav"); double worst = 0; const double x = (at <= 0 ? at + 1 : at) * kPi / 2; for (size_t i = 100; i < 5000; i++) { const double l = t.l[0][i], r = t.r[0][i], wl = at <= 0 ? l + r * std::cos(x) : l * std::cos(x), wr = at <= 0 ? r * std::sin(x) : r + l * std::sin(x); worst = std::max({ worst, std::abs(a.channels[0][i] - wl), std::abs(a.channels[1][i] - wr) }); } CHECK(worst < 1e-6); }
    { Folder g; makeWav(g.p / "Originals/m.wav", 48000, 1, .3, 500, 1); Song m = one; m.seconds = 1; m.parts[0].source().file = "m.wav"; for (double at : { 0., -.7, 1. }) { m.parts[0].position = at; a = readWav(saveFiles(m, g.p, studio, c, g.p).where / "Stems.wav"); CHECK_NEAR(level(a.channels[0], 4800, 43200) > -100 || at > .99, 1, 0); const double power = std::pow(10, level(a.channels[0], 4800, 43200) / 10) + std::pow(10, level(a.channels[1], 4800, 43200) / 10); CHECK_NEAR(10 * std::log10(power), 10 * std::log10(.09), .02); } }
}

TEST("Stems: smooth switches, a click on the beats, and saving a stretch") {
    Stems t; makeStems(t, 3, 8, 48000); Studio studio(2); Desk d(studio); d.open(t.s, t.f.p); settle(d); Player p { d, {}, {} }; d.play(); p.run(.5); const double calm = jump(p.l, 10000, 24000);
    for (int i = 0; i < 6; i++) { Song s = t.s; s.compressors = i % 2 == 0; s.volume = i % 3 - 1; s.parts[1].position = i % 2 ? 1 : -1; s.parts[2].source().shift = i * 500; d.update(s); if (i == 3) d.setCompare(true); if (i == 5) d.setCompare(false); const size_t at = p.l.size(); p.run(.25); CHECK(jump(p.l, at, p.l.size()) < calm * 3.2); }
    d.pause(); p.run(.1); Song quiet = t.s; for (auto& q : quiet.parts) q.muted = true; quiet.timing = Timing(100, 3, 4, .3); d.update(quiet); d.seek(0); d.setClick(true); p.run(.3); p.l.clear(); p.r.clear(); d.play(); p.run(6);
    std::vector<double> clicks; for (size_t i = 1; i < p.l.size(); i++) if (std::abs(p.l[i]) > .02 && (clicks.empty() || (double) i / 48000 - clicks.back() > .2)) clicks.push_back((double) i / 48000); CHECK(clicks.size() == 10); for (size_t i = 0; i < clicks.size(); i++) CHECK_NEAR(clicks[i] - clicks[0], (double) i * .6, .001); CHECK_NEAR(clicks[0], .3 + (d.mixer().delay() + 256) / 48000., .002); d.setClick(false); d.pause(); p.run(.1);

    // a stretch is cut out of what the whole song gives, to the sample, with or without an echo
    SaveChoices c; c.finish = c.notes = c.song = c.zip = false; c.depth = Depth::bits32; for (bool echo : { false, true }) { Song s = t.s; s.parts[0].space = echo ? .5 : 0; c.to = -1; c.stretch.clear(); const auto whole = readWav(saveFiles(s, t.f.p, studio, c, t.f.p).where / "Stems.wav"); c.from = 2; c.to = 4; c.stretch = "B"; const auto r = saveFiles(s, t.f.p, studio, c, t.f.p); const auto cut = readWav(r.where / "Stems B.wav");
        CHECK(cut.info.frames == (echo ? 48000 * 7 / 2 : 96000)); CHECK(std::equal(cut.channels[0].begin(), cut.channels[0].begin() + 96000, whole.channels[0].begin() + 96000)); if (echo) { CHECK(level(cut.channels[0], 96500, 100000) < level(cut.channels[0], 80000, 90000) - 6); CHECK(level(cut.channels[0], 96500, 100000) > -80); } }
    // the note file and the song file hold the same stretch, and the song file gives the same sound again
    {
        Song s = t.s; s.timing = Timing(.25, { { 0, 120, 4, 4 }, { 2, 100, 3, 4 } }); s.sections = { { 0, "A" }, { 1, "B" }, { 3, "C" } }; s.key = { 9, true }; s.parts[1].notes = makeNotes({ { 0, 2, 60, 90 }, { 15, 4, 61, 90 }, { 16, 1, 62, 90 }, { 30, 1, 63, 90 }, { 34, 40, 64, 90 }, { 60, 1, 65, 90 } }); s.parts[2].sources.push_back(s.parts[0].source()); s.parts[2].pick(1, 3, 1);
        SaveChoices k; k.finish = false; k.zip = false; k.depth = Depth::bits32; k.from = s.sectionStart(1); k.to = s.sectionEnd(1); k.stretch = "B"; const auto at = saveFiles(s, t.f.p, studio, k, t.f.p).where; const auto heard = readWav(at / "Stems B.wav"); const Song cut = s.cut(k.from, k.to);
        CHECK(cut.timing == Timing(0, { { 0, 120, 4, 4 }, { 1, 100, 3, 4 } })); CHECK_NEAR(cut.seconds, 2 + 1.8, 1e-9); CHECK(cut.sections == (std::vector<Section> { { 0, "B" } })); CHECK(cut.parts[2].picks == (std::vector<Pick> { { 0, 1 } })); CHECK(cut.parts[1].notes->size() == 4 && (*cut.parts[1].notes)[0].start == 0 && (*cut.parts[1].notes)[0].length == 3 && (*cut.parts[1].notes)[1].start == 0 && (*cut.parts[1].notes)[2].start == 14); CHECK_NEAR((*cut.parts[1].notes)[3].start + (*cut.parts[1].notes)[3].length, 28, 1e-6);
        const NoteFile n = readNoteFile([&] { const auto b = readText(at / "Stems B.mid"); return std::vector<uint8_t>(b.begin(), b.end()); }()); size_t count = 0; for (auto& x : n.tracks) count += x.notes.size(); CHECK(count == 4); CHECK(n.timing == cut.timing);
        fs::copy(t.f.p / "Originals", at / "Originals", fs::copy_options::recursive); Library lib(t.f.p / "Songs", {}); Library::Request ask; ask.file = at / "Stems B song file.json"; const Opened o = lib.add(ask, {}); CHECK_SAME(o.song.title, "Stems B"); k = {}; k.finish = false; k.zip = false; k.depth = Depth::bits32; k.notes = k.song = false; const auto twice = readWav(saveFiles(o.song, o.folder, studio, k, t.f.p).where / "Stems B.wav");
        CHECK(twice.info.frames == heard.info.frames); bool same = twice.info.frames == heard.info.frames; for (size_t i = 960; same && i + 960 < heard.channels[0].size(); i++) same = std::abs(twice.channels[0][i] - heard.channels[0][i]) < 1e-6 && std::abs(twice.channels[1][i] - heard.channels[1][i]) < 1e-6; CHECK(same);          // but for the first and last hundredths of a second, where the whole song blends one version into the other
    }
    // too loud for a whole-number file: said, not hidden
    Song loud = t.s; loud.volume = 24; for (auto& q : loud.parts) q.volume = 14; c.depth = Depth::bits24; const auto r = saveFiles(loud, t.f.p, studio, c, t.f.p); CHECK(!r.warnings.empty() && r.warnings.back().find("too loud") != std::string::npos); const std::string about = readText(r.where / "About these files.txt"); CHECK(about.find("too loud") != std::string::npos && about.find("stem \"stem2.wav\"") != std::string::npos && about.find("48,000") != std::string::npos);
}

TEST("Projects: everything about stems is kept, version 1 still opens, and one ZIP holds it all") {
    Stems t; makeStems(t, 3, .2, 48000); Song s = t.s; std::vector<Tempo> c; for (int i = 0; i < 9; i++) c.push_back({ i, 99.5 + i / 3., 3, 4 }); s.timing = Timing(.123456, c); s.key = { 10, false }; s.guessedSpeed = s.guessedSections = true; s.toFind = Song::findKey | Song::findPlaces; s.volume = -2.5; auto& p = s.parts[1]; p.colour = 0xff12ab9f; p.label = "keep \"this\""; p.spare = true; p.position = -.25; p.role = Role::woodwind; p.source().shift = -4321; p.sources.push_back(s.parts[0].source()); p.sources[1].label = "Finer split"; Source built; built.sound = "bass-deep"; built.ownLevel = built.measured = true; built.loudness = -17.5; p.sources.push_back(built); p.pick(2, 5, 1); p.pick(7, 9, 2); p.notes = makeNotes({ { -1.5, 1, 60, 90 }, { 3, 2, 62, 80, "la" } });
    CHECK(readProject(Json::parse(writeProject(s).write(1))) == s);
    const Song old = readProject(Json::parse(R"({"program":"Song Workbench","version":1,"title":"Old","sampleRate":44100,"speed":[{"bar":1,"beatsPerMinute":131,"beatsPerBar":4}],"seconds":60,"synthPlacement":"balanced","sections":[{"bar":1,"name":"Intro"},{"bar":9,"name":"Verse"}],"originalBand":{"type":"recording","file":"b.wav","fingerprint":"y","loudness":-11,"matchLoudness":true},"parts":[{"id":3,"name":"V","role":"voice","volume":5,"tone":0.1,"space":0.2,"pump":0,"muted":false,"playing":1,"sources":[{"type":"recording","file":"v.wav","fingerprint":"x","loudness":-18.5}]},{"id":4,"name":"B","role":"bass","volume":1,"tone":0,"space":0.1,"pump":8,"muted":true,"playing":1,"sources":[{"type":"built-in sound","sound":"bass-deep"}],"notes":[[0,1,40,90]]}]})"));
    CHECK(old.timing == Timing(131) && old.compressors && old.finish && old.matchOriginal && !old.originalIsWhole && old.volume == 0 && !old.hasStems() && old.sections[1].bar == 8 && !old.toFind); CHECK_NEAR(old.parts[0].source().match(), -4.5, 1e-9); CHECK(old.parts[1].source().match() == 0);
    for (const char* bad : { R"([{"beatsPerMinute":-5}])", R"([{"beatsPerMinute":1e300,"beatsPerBar":1e300,"bar":-1e300}])", R"([{"beatsPerMinute":100,"beatUnit":3}])", R"("no")", "[]" }) { Json j = writeProject(s); j.set("speed", Json::parse(bad)); try { const Song q = readProject(j); CHECK(q.timing.bpm() > 0); } catch (const FileError&) {} }     // never crashes

    // the web page's song file: the same levels and moments, as far as it can hold them
    Json web = writeOldSong(s, "x"); { Song back = readOldSong(Json::parse(web.write())).song, same = s; for (auto& q : same.parts) for (auto& x : q.sources) x.fingerprint.clear(); same.original.fingerprint.clear(); CHECK(back == same); }      // opened here again, nothing is lost
    { Json changed = Json::parse(web.write()); changed.set("title", "Changed elsewhere"); CHECK_SAME(readOldSong(changed).song.title, "Changed elsewhere"); CHECK(readOldSong(changed).song.timing.steady()); } web.set("workbench", Json::makeObject()); const OldSong o = readOldSong(web); CHECK(o.song.parts.size() == 3); CHECK_NEAR(o.song.parts[0].volume - 23 + 20, 0, 1e-9); CHECK_NEAR(o.song.parts[1].position, -.25, 0); CHECK_SAME(web["tracks"][1]["role"].text(), "brass");

    const fs::path zip = t.f.p / "packed.zip"; s.parts[1].sources.resize(2); s.parts[1].picks.clear(); packProject(s, t.f.p, zip); ZipReader z(zip); std::string names; for (auto& e : z.entries()) names += e.name + "|"; CHECK_SAME(names, "Stems/project.json|Stems/Originals/mix.wav|Stems/Originals/stem1.wav|Stems/Originals/stem2.wav|Stems/Originals/stem3.wav|"); CHECK(readProject(Json::parse(z.read(z.entries()[0]))) == s); CHECK(z.read(z.entries()[2]) == readText(t.f.p / "Originals/stem1.wav"));
    fs::remove(t.f.p / "Originals/stem3.wav"); bool told = false; try { packProject(s, t.f.p, t.f.p / "no.zip"); } catch (const FileError&) { told = true; } CHECK(told && !fs::exists(t.f.p / "no.zip") && !fs::exists(t.f.p / "no.zip.part"));
}
