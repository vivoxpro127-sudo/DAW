// Building in the background, playing, repeating and saving. No sound card is needed: the tests take the sound themselves.
#include "Check.h"
#include "Desk.h"
#include "Export.h"
#include "Zip.h"

#include <future>

using namespace wb;
Song smallSong(); fs::path makeWav(const fs::path&, double rate, double seconds, double level, double hz, int channels);

struct Folder { fs::path p; Folder() { static int n = 0; p = fs::temp_directory_path() / ("workbench-play-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(++n)); fs::create_directories(p / "Originals"); } ~Folder() { std::error_code e; fs::remove_all(p, e); } };
struct Player {
    Desk& d; Samples l, r;
    void run(double seconds, int block = 512) { const auto n = (size_t) (seconds * d.rate()); const size_t from = l.size(); l.resize(from + n); r.resize(from + n); for (size_t i = 0; i < n; i += (size_t) block) { d.mixer().process(l.data() + from + i, r.data() + from + i, (int) std::min<size_t>((size_t) block, n - i)); d.tick(); } }
    double level(double from, double to) const { double s = 0; const auto a = (size_t) (from * d.rate()), b = (size_t) (to * d.rate()); for (size_t i = a; i < b; i++) s += l[i] * l[i] + r[i] * r[i]; return 10 * std::log10(s / (double) (b - a) / 2 + 1e-30); }
    double step(double from, double to) const { double m = 0; for (auto i = (size_t) (from * d.rate()) + 1; i < (size_t) (to * d.rate()); i++) m = std::max(m, (double) std::abs(l[i] - l[i - 1])); return m; }      // the biggest jump between neighbours: a click
};
static void settle(Desk& d) { for (int i = 0; i < 3000 && (d.tick(), d.waiting()); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5)); CHECK(!d.waiting()); }
static bool holds(const std::string& s, const std::string& part) { const bool yes = s.find(part) != std::string::npos; if (!yes) std::printf("    looked for \"%s\" in \"%s\"\n", part.c_str(), s.c_str()); return yes; }
static double apart(const Samples& a, size_t from, const Samples& b, size_t at, size_t n) { double d = 0, s = 0; for (size_t i = 0; i < n; i++) { const double v = a[from + i] - b[at + i]; d += v * v; s += (double) b[at + i] * b[at + i]; } return 10 * std::log10((d + 1e-30) / (s + 1e-30)); }

TEST("Studio: builds, remembers, gives up and reports") {
    Folder f; Song s = smallSong(); Studio studio(2); const auto r = [&](int i) { return recipeOf(s, s.parts[(size_t) i], f.p); };
    studio.want({ r(0), r(1) }); CHECK(studio.look(r(2)).isWaiting()); const auto a = studio.waitFor(r(1)); CHECK(a.audio && a.trouble.empty()); CHECK(studio.waitFor(r(1)).audio == a.audio); CHECK(studio.waitFor(r(2)).audio != nullptr);
    studio.want({ r(1) }); studio.want({}); CHECK(studio.look(r(1)).audio == a.audio);                          // still remembered, so undo is instant
    AudioRecipe gone; gone.file = f.p / "Originals/no.wav"; gone.fingerprint = "x"; gone.rate = 48000; CHECK(holds(studio.waitFor(gone).trouble, "missing")); makeWav(gone.file, 44100, 1, .1, 300, 2); studio.tryAgain(gone); CHECK(holds(studio.waitFor(gone).trouble, "44,100")); gone.rate = 44100; const auto changed = studio.waitFor(gone); CHECK(changed.audio && changed.audio->origin == Origin::recording); CHECK(holds(changed.note, "changed since"));
    for (int i = 0; i < 40; i++) { s.parts[1].source().sound = i % 2 ? "bass-deep" : "bass-gritty"; s.seconds = 20 + i; studio.want({ r(1), r(2) }); } CHECK(studio.waitFor(r(1)).audio->length() == 59 * 48000);       // many quick changes: only the last matters
    Song longer = s; longer.seconds = 3000; Studio quick(1); quick.want({ recipeOf(longer, longer.parts[2], f.p) });         // closing the program must not wait for a long build
}

TEST("Playing: block sizes make no difference") {
    Folder f; Song s = smallSong(); Studio studio; Samples first;
    for (int block : { 64, 441, 512, 2048, 4096 }) { Desk d(studio); d.open(s, f.p); settle(d); Player p { d, {}, {} }; d.play(); p.run(4, block); if (first.empty()) first = p.l; else { const double x = apart(p.l, 0, first, 0, p.l.size()); if (x > -120) std::printf("    blocks of %d: %.1f dB\n", block, x); CHECK(x < -120); } }
}

TEST("Playing: what is heard matches what is saved") {
    Folder f; Song s = smallSong(); Studio studio; Desk d(studio); d.open(s, f.p); settle(d); Player p { d, {}, {} };
    // Started at any odd moment, it must still give the very same numbers. The mixer may wait up to 31 samples to line itself up.
    p.run(1237. / 48000); p.l.clear(); p.r.clear(); d.play(); p.run(s.seconds + 1); CHECK(!d.playing()); CHECK_NEAR(d.position(), 0, 0);
    MixPlan plan; plan.rate = {}; plan.seconds = s.seconds; plan.pump = std::make_shared<Pump>(pumpNotes(s), s.bpm(), Rate {}); for (auto& q : s.parts) plan.parts.push_back({ { { studio.waitFor(recipeOf(s, q, f.p)).audio } }, plainStrip(q, true) });
    const auto saved = renderMix(plan); const size_t late = (size_t) d.mixer().delay() + 240; const auto closest = [&](const Samples& file, size_t from) { double best = 0; for (size_t w = 0; w < 32; w++) best = std::min(best, apart(p.l, late + w + from, file, from, (size_t) (s.seconds * 48000) - 2 * from)); return best; };
    const double x = closest(saved.left, 4800); std::printf("    difference %.1f dB\n", x); CHECK(x < -100);
    // and with the finished loudness switched on, it is the saved file itself
    d.setAsFinished(true); for (int i = 0; i < 2000 && (d.tick(), d.measuring()); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5)); CHECK(!d.measuring());
    p.l.clear(); p.r.clear(); p.run(.3); p.l.clear(); p.r.clear(); d.play(); p.run(s.seconds); auto left = saved.left, right = saved.right; finalLevel(left, right, {}); const double y = closest(left, 48000); std::printf("    as the finished song: difference %.1f dB\n", y); CHECK(y < -100);
}

TEST("Playing: repeat is seamless, exact, and follows the listener") {
    Folder f; Song s = smallSong(); Studio studio; Desk d(studio); d.open(s, f.p); settle(d); Player p { d, {}, {} };
    // the first section lasts two bars. Hearing it twice must put the second start exactly two bars after the first.
    // while the first sound is on its way to the speakers, the position stays where play was pressed
    d.setCardDelay(2000); d.seek(s.bar()); d.play(); for (int i = 0; i < 6; i++) { p.run(.01); CHECK(d.position() >= s.bar()); } d.pause(); p.run(.1); d.seek(0); d.setCardDelay(0); p.l.clear(); p.r.clear();
    d.setRepeat(true); d.play(); const double bars = 2 * s.bar(); p.run(4 * bars); const auto n = (size_t) roundHalfUp(bars * 48000), late = (size_t) d.mixer().delay() + 240;
    const double x = apart(p.l, late + 2 * n + 2400, p.l, late + n + 2400, n - 4800); std::printf("    second and third time differ by %.1f dB\n", x); CHECK(x < -60);
    const double before = p.step(bars * .5, bars * .9), turn = p.step(bars - .1 + (double) late / 48000, bars + .005 + (double) late / 48000), beat = p.step((double) late / 48000 - .002, (double) late / 48000 + .02); std::printf("    biggest jump %.4f, at the turn %.4f, on a first beat %.4f\n", before, turn, beat); CHECK(turn < std::max(before, beat) * 1.3); CHECK(d.playing()); CHECK(d.position() < bars);
    d.seek(3 * s.bar()); p.run(.2); CHECK_NEAR(d.position(), 3 * s.bar() + .17, .04); p.run(bars * 2); CHECK(d.position() >= 2 * s.bar() - .001);       // now the second section repeats
    d.setRepeat(false); d.seek(s.seconds - .5); p.run(1); CHECK(!d.playing()); d.play(); p.run(.1); CHECK(d.position() < .2);
    d.pause(); const double at = d.position(); p.run(2); CHECK_NEAR(d.position(), at, 0); d.seek(5); CHECK_NEAR(d.position(), 5, 0); CHECK(p.level((double) p.l.size() / 48000 - .1, (double) p.l.size() / 48000) < -60);
}

TEST("Playing: mute, solo, comparing and changing a sound, without clicks") {
    Folder f; Song s = smallSong(); makeWav(f.p / "Originals/band.wav", 48000, 14, .05, 200, 2); Part v; v.id = 4; v.name = "Voice"; v.role = Role::voice; v.source().sound = "voice-guide"; v.notes = makeNotes({ { 0, 100, 60, 100 } }); v.volume = -4; s.parts.push_back(v);
    s.hasOriginal = true; s.original = { Source::Kind::recording, "", "band.wav", "x", 0, false }; const auto w = readWav(f.p / "Originals/band.wav"); s.original.loudness = loudness(w.channels[0].data(), w.channels[1].data(), (int) w.channels[0].size(), {}); s.original.measured = true;
    CHECK(heard(s, s.parts[0], {})); CHECK(!heard(s, s.parts[0], { 0, true })); CHECK(heard(s, s.parts[3], { 0, true })); CHECK(heard(s, s.parts[0], { 1, true }) && !originalHeard(s, { 1, true }));
    Studio studio; Desk d(studio); d.open(s, f.p); settle(d); Player p { d, {}, {} }; d.play(); p.run(2); const double normal = p.level(1, 2);
    const auto quiet = [&] { const double t = (double) p.l.size() / 48000; p.run(.7); return p.level(t + .5, t + .7); };
    d.setSolo(4); quiet(); p.run(.3); const double click = p.step((double) p.l.size() / 48000 - 1, (double) p.l.size() / 48000); std::printf("    biggest jump while soloing %.4f, before it %.4f\n", click, p.step(1, 2)); CHECK(click < p.step(1, 2) * .5);
    d.setSolo(0); d.setCompare(true); settle(d); p.run(1);                                        // the original band, matched in loudness
    for (int i = 0; i < 300; i++) { d.tick(); std::this_thread::sleep_for(std::chrono::milliseconds(5)); } p.run(1); const double other = p.level((double) p.l.size() / 48000 - .8, (double) p.l.size() / 48000);
    std::printf("    built-in band %.1f dB, original band %.1f dB\n", normal, other); CHECK(std::abs(normal - other) < 4);
    d.setCompare(false); p.run(.3); d.pause(); d.seek(0); d.play(); p.run(1); const size_t at = p.l.size(); s.parts[2].source().sound = "syn-soft"; d.update(s); settle(d); p.run(.5); CHECK(p.step((double) at / 48000, (double) p.l.size() / 48000) < std::max(.02, p.step((double) at / 48000 - .9, (double) at / 48000)) * 1.5); CHECK(d.state(3).takes.at(0).audio == studio.look(recipeOf(s, s.parts[2], f.p)).audio);
    for (auto& q : s.parts) q.muted = true; d.update(s); p.run(3); CHECK(p.level((double) p.l.size() / 48000 - .3, (double) p.l.size() / 48000) < -70);
    d.pause(); p.run(.5); d.previewNote(s.parts[1], { 0, 2, 40, 100 }); const double t = (double) p.l.size() / 48000; p.run(.5); CHECK(p.level(t, t + .3) > -40);
    int told = 0; d.mixerWillChange = [&] { told++; }; s.rate = 96000; s.hasOriginal = false; d.update(s); CHECK(told == 1); CHECK_NEAR(d.mixer().rate().perSecond, 96000, 0); d.mixerWillChange = {};
}

TEST("Saving: the files, their names, their timing and the warnings") {
    Folder f; Song s = smallSong(); s.title = "My: song"; s.parts[1].name = s.parts[2].name = "Same"; Part m = s.parts[2]; m.id = 8; m.name = "Muted"; m.muted = true; s.parts.push_back(m); Part gone; gone.id = 9; gone.name = "Lost"; gone.role = Role::voice; gone.source() = { Source::Kind::recording, "", "lost.wav", "x", -20, true }; s.parts.push_back(gone);
    s.parts[0].volume = 14; Studio studio; std::vector<std::string> said; SaveChoices c; c.parts = true;
    const auto r = saveFiles(s, f.p, studio, c, f.p / "out", [&](const std::string& t) { said.push_back(t); }); CHECK(r.where.filename() == "out.zip"); CHECK(said.front().find("Finishing") == 0 && said.back().find("Packing") == 0);
    CHECK(r.warnings.size() == 2 && holds(r.warnings[0], "Lost") && holds(r.warnings[1], "Drums")); ZipReader z(r.where); std::string names; for (auto& e : z.entries()) names += e.name + "|";
    CHECK_SAME(names, "My song/My song.wav|My song/Parts/Drums.wav|My song/Parts/Same.wav|My song/Parts/Same 2.wav|My song/My song.mid|My song/My song song file.json|My song/About these files.txt|");
    const auto wav = [&](int i) { const std::string b = z.read(z.entries()[(size_t) i]); return readWav(std::vector<uint8_t>(b.begin(), b.end())); }; const auto mix = wav(0), bass = wav(2); CHECK_SAME(mix.info.describe(), bass.info.describe()); CHECK(mix.info.bits == 24 && mix.info.channels == 2 && mix.info.rate == 48000); CHECK(mix.info.frames == (int64_t) ((s.seconds + 1.5) * 48000) && bass.info.frames == mix.info.frames);
    CHECK_NEAR(loudness(mix.channels[0].data(), mix.channels[1].data(), (int) mix.info.frames, {}), -14, .3); float top = 0; for (auto& q : mix.channels) for (float x : q) top = std::max(top, std::abs(x)); CHECK(20 * std::log10(top) < -.99);
    // the song and its parts start together: the drums' first beat is at the same place in both
    const auto first = [](const Samples& x, double part) { float t = 0; for (int i = 0; i < 4800; i++) t = std::max(t, std::abs(x[(size_t) i])); for (size_t i = 0; i < x.size(); i++) if (std::abs(x[i]) > t * part) return (int) i; return -1; }; Song only = s; only.parts.resize(1); only.parts[0].volume = -6; const auto o = saveFiles(only, f.p, studio, c, f.p / "drums.zip"); CHECK(o.warnings.empty()); ZipReader y(o.where); const auto part = [&](int i) { const std::string b = y.read(y.entries()[(size_t) i]); return readWav(std::vector<uint8_t>(b.begin(), b.end())); }; const int a = first(part(0).channels[0], .5), b = first(part(1).channels[0], .5); std::printf("    first beat: song %d, part %d\n", a, b); CHECK(std::abs(a - b) <= 24);
    c.zip = false; c.parts = false; c.depth = Depth::bits32; const auto one = saveFiles(only, f.p, studio, c, f.p), two = saveFiles(only, f.p, studio, c, f.p); CHECK(one.where.filename() == "My song" && two.where.filename() == "My song 2"); CHECK(readWavInfo(one.where / "My song.wav").bits == 32); CHECK(readText(one.where / "My song.wav") == readText(two.where / "My song.wav"));       // the same every time
    BuildControl stop; stop.cancelled = true; bool stopped = false; try { saveFiles(only, f.p, studio, c, f.p / "x", {}, &stop); } catch (const BuildCancelled&) { stopped = true; } CHECK(stopped); int left = 0; for (auto& e : fs::directory_iterator(f.p)) if (e.path().extension() == ".part") left++; CHECK(left == 0);
    std::string t; try { saveFiles(only, f.p, studio, { false, false, false, false }, f.p); } catch (const FileError& e) { t = e.what(); } CHECK_SAME(t, "Tick at least one thing to save.");
}
