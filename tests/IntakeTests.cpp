// Recognising dropped files by their names, and turning them into a song.
#include "Check.h"
#include "Intake.h"

using namespace wb;

static std::string reading(const std::vector<std::string>& paths) {
    std::string s; for (auto& k : recognise(paths)) { static const char* const kinds[] = { "", "MIX", "BAND", "COMPARE", "notes:", "SONG", "PROJECT", "ANALYSIS", "LOSSY", "-", "?" }; s += (s.empty() ? "" : ", ") + std::string(kinds[(int) k.what]) + (k.what == What::stem || k.what == What::notes ? k.name + "=" + startFor(k.role).id + (k.set ? "*" : "") : ""); } return s;
}

TEST("Dropped files: names from Suno, the notebook and other tools") {
    CHECK_SAME(reading({ "0 Lead Vocals.wav", "1 Backing Vocals.wav", "2 Drums.wav", "3 Bass.wav", "4 Guitar.wav", "5 Keyboard.wav", "6 Percussion.wav", "7 Strings.wav", "8 Synth.wav", "9 FX.wav", "10 Brass.wav", "11 Woodwinds.wav" }),
        "Lead vocals=voice, Backing vocals=backing, Drums=drums, Bass=bass, Guitar=guitar, Keyboard=keys, Percussion=percussion, Strings=strings, Synth=synth, FX=effects, Brass=brass, Woodwinds=woodwind");
    CHECK_SAME(reading({ "Bass Town (Vocals).wav", "Bass Town (Backing Vocals).wav", "Bass Town (Drums).wav", "Bass Town (Bass).wav", "Bass Town.wav", "Bass Town (Bass).mid", "Bass Town (Drums).mid", "Bass Town (Vocals).mp3" }), "Vocals=voice, Backing vocals=backing, Drums=drums, Bass=bass, MIX, notes:Bass=bass, notes:Drums=drums, LOSSY");
    CHECK_SAME(reading({ "stems/vocals.wav", "stems/drums.wav", "stems/bass.wav", "stems/other.wav", "stems/instrumental.wav", "stems/about.json", "stems finer/drums.wav", "stems finer/guitar.wav", "stems finer/piano.wav", "analysis.json", "original.flac", "notes.mid", "warped/vocals.wav", "__MACOSX/stems/._vocals.wav" }),
        "Vocals=voice, Drums=drums, Bass=bass, Other=other, BAND, -, Drums=drums*, Guitar=guitar*, Piano=keys*, ANALYSIS, MIX, notes:Notes=other, -, -");
    CHECK_SAME(reading({ "Drums - Voice of the Night.wav", "Vocals - Voice of the Night.wav", "Piano - Voice of the Night.wav", "Voice of the Night.flac" }), "Drums=drums, Vocals=voice, Piano=keys, MIX");
    CHECK_SAME(reading({ "track_(Vocals)_model_bs_roformer_ep_317_sdr_12.9755.wav", "track_(Instrumental)_model_bs_roformer_ep_317_sdr_12.9755.wav" }), "Vocals=voice, BAND");
    CHECK_SAME(reading({ "vocals.wav", "backing vocals.wav" }), "Vocals=voice, Backing vocals=backing"); CHECK_SAME(reading({ "Vocals.wav", "No Vocals.wav" }), "Vocals=voice, BAND"); CHECK_SAME(reading({ "Kick.wav", "Snare.wav", "HiHats.wav", "Bass Guitar.wav", "Lead Guitar.wav", "LeadSynth.wav" }), "Kick=drums, Snare=drums, Hi hats=drums, Bass guitar=bass, Lead guitar=guitar, Lead synth=lead");
    CHECK_SAME(reading({ "Song_01_Guitar.wav", "Song_02_Guitar.wav", "Song_03_Strange thing.wav" }), "Guitar=guitar, Guitar 2=guitar, Strange thing=other"); CHECK_SAME(reading({ "Drums.wav" }), "Drums=drums"); CHECK_SAME(reading({ "whatever.wav" }), "Whatever=other");
    CHECK_SAME(reading({ "\xd0\x9f\xd0\xb5\xd1\x81\xd0\xbd\xd1\x8f - vocals.wav", "\xd0\x9f\xd0\xb5\xd1\x81\xd0\xbd\xd1\x8f - bass.wav", "\xd0\x9f\xd0\xb5\xd1\x81\xd0\xbd\xd1\x8f.wav" }), "Vocals=voice, Bass=bass, MIX"); CHECK_SAME(reading({ "a/project.json", "a/Originals/Drums.wav", "a/Backups/2026-01-01 10.00.00.json" }), "PROJECT, Drums=drums, -"); CHECK(recognise({}).empty());
    CHECK_SAME(titleFrom("Night Drive Stems (1)"), "Night Drive"); CHECK_SAME(titleFrom("Night_Drive_stems"), "Night Drive"); CHECK_SAME(titleFrom("My Song (Live) (stems)"), "My Song (Live)"); CHECK_SAME(titleFrom("stems"), ""); CHECK_SAME(titleFrom("stems-20261227T043651Z-1-001"), ""); CHECK_SAME(titleFrom("Night Drive (Live)-20261227T043651Z-1-001"), "Night Drive (Live)"); CHECK_SAME(titleFrom("drive-download-20261227T043651Z-1-002"), ""); CHECK_SAME(titleFrom("Route 66-20261227"), "Route 66-20261227");
    CHECK_SAME(titleFrom(std::vector<std::string> { "Night Drive (Vocals).wav", "Night Drive (Drums).wav", "Night Drive.wav" }), "Night Drive"); CHECK_SAME(titleFrom(std::vector<std::string> { "Bass.wav", "Bass 2.wav", "Drums.wav" }), ""); CHECK_SAME(titleFrom(std::vector<std::string> { "Song - drums.wav", "Song - drone.wav" }), "Song");
}

TEST("Dropped files: the finished song, when its name alone does not say so") {
    CHECK_SAME(reading({ "vocals.wav", "drums.wav", "bass.wav", "other.wav", "Blue Harbor.wav" }), "Vocals=voice, Drums=drums, Bass=bass, Other=other, MIX"); CHECK_SAME(reading({ "Blue Harbor Stems/Vocals.wav", "Blue Harbor Stems/Drums.wav", "Blue Harbor Stems/Bass.wav", "Blue Harbor (1).wav" }), "Vocals=voice, Drums=drums, Bass=bass, MIX");
    CHECK_SAME(reading({ "Blue Harbor (Vocals).wav", "Blue Harbor (Drums).wav", "Blue Harbor (Bass).wav", "blue-harbor-final.wav" }), "Vocals=voice, Drums=drums, Bass=bass, MIX"); CHECK_SAME(reading({ "Vocals.wav", "Drums.wav", "Blue Harbor Master.flac" }), "Vocals=voice, Drums=drums, MIX");
    CHECK_SAME(reading({ "Vocals.wav", "Drums.wav", "Bass.wav", "Zither.wav" }), "Vocals=voice, Drums=drums, Bass=bass, Zither=other"); CHECK_SAME(reading({ "Vocals.wav", "Other.wav", "Bass.wav", "Zither.wav", "Kazoo.wav" }), "Vocals=voice, Other=other, Bass=bass, Zither=other, Kazoo=other");       // cannot be told from their names
    CHECK(sameTitle("Blue Harbor", "blue_harbor (2)") && sameTitle("Blue Harbor stems", "Blue Harbor") && !sameTitle("Blue Harbor", "Blue Harbor live") && !sameTitle("", "") && !sameTitle("1", "2") && sameTitle("Lead Me Home", "lead me home") && !sameTitle("Lead Vocals", "lead vocals"));
}

#include "Detect.h"
#include "Import.h"
#include "Fingerprint.h"
#include "MixRules.h"
#include "History.h"
#include "Studio.h"

fs::path makeWav(const fs::path&, double rate, double seconds, double level, double hz, int channels); Song smallSong();
namespace {
struct Room { fs::path p; Room() { static int n = 0; p = fs::temp_directory_path() / ("workbench-intake-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(++n)); fs::create_directories(p); } ~Room() { std::error_code e; fs::remove_all(p, e); } };
void put(const fs::path& p, const std::string& s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
std::string messageOf(const std::function<void()>& f) { try { f(); } catch (const std::exception& e) { return e.what(); } return "no message"; }
bool holds(const std::string& s, const std::string& part) { const bool yes = s.find(part) != std::string::npos; if (!yes) std::printf("    looked for \"%s\" in \"%s\"\n", part.c_str(), s.c_str()); return yes; }
std::string joined(const std::vector<std::string>& v) { std::string s; for (auto& x : v) s += x + "\n"; return s; }
std::string parts(const Song& s) { std::string o; for (auto& p : s.parts) o += p.name + "=" + startFor(p.role).id + (p.muted ? " muted" : "") + (p.spare ? " spare" : "") + (p.notes ? " notes" : "") + (p.sources.size() > 1 ? " x" + std::to_string(p.sources.size()) : "") + "|"; return o; }
std::string bytesOf(const std::vector<uint8_t>& v) { return { v.begin(), v.end() }; }
int countsAsStemsAre(const Song& s) { return (int) std::count_if(s.parts.begin(), s.parts.end(), [](auto& p) { return countsAsStem(p); }); }
std::string firstFlac() { std::string best; for (auto& f : fs::directory_iterator(TEST_DATA "/flac")) if (f.path().extension() == ".flac") try { if (readRecordingInfo(f.path()).rate == 44100) return f.path().filename().string(); } catch (const std::exception&) {} return best; }
Song oneTrack(const char* name, Role r, double bpm, double off = 0) { Song s; s.timing = Timing(bpm); Part p; p.id = 1; p.name = name; p.role = r; std::vector<Note> n; Random q(4); for (int i = 0; i < 40; i++) n.push_back({ i * 2. + off * q.next(), 1, 40. + i % 7, 90 }); p.notes = makeNotes(n); s.parts = { p }; s.seconds = 20; return s; }
}

TEST("Dropped songs: a ZIP from the notebook, with everything in it") {
    Room t; const Library lib(t.p / "songs", t.p / "none"); const fs::path in = t.p / "in"; fs::create_directories(in); const auto wav = [&](const char* name, double hz, double seconds = 3) { return readWhole(makeWav(in / name, 48000, seconds, .1, hz, 2)); };
    const fs::path zip = t.p / "Night_Drive stems (2).zip"; { ZipWriter z(zip); z.add("stems/vocals.wav", wav("a.wav", 440)); z.add("stems/drums.wav", wav("b.wav", 100)); z.add("stems/bass.wav", wav("c.wav", 60)); z.add("stems/other.wav", wav("d.wav", 700, 2.5)); z.add("stems/instrumental.wav", wav("e.wav", 800)); z.add("stems/about.json", "{\"x\":1}");
        z.add("stems finer/drums.wav", wav("f.wav", 101)); z.add("stems finer/bass.wav", wav("c.wav", 60)); z.add("stems finer/other.wav", wav("g.wav", 900)); z.add("stems finer/guitar.wav", wav("h.wav", 330)); z.add("stems finer/piano.wav", wav("i.wav", 520)); z.add("original.wav", wav("j.wav", 1000)); z.add("warped/vocals.wav", "nonsense"); z.add("cover.jpg", "xx"); z.add("mix.mp3", "xx");
        std::string beats, bars; for (int i = 0; i < 60; i++) { beats += (i ? "," : "") + std::to_string(.3 + i * .5); if (i % 3 == 1) bars += (bars.empty() ? "" : ",") + std::to_string(.3 + i * .5); } z.add("analysis.json", "{\"bpm\":120,\"key\":\"F# minor\",\"beats_s\":[" + beats + "],\"downbeats_s\":[" + bars + "]}"); z.finish(); }
    const Delivery d = lookAt({ zip }); CHECK_SAME(d.title, "Night Drive"); CHECK(d.whole.empty()); CHECK_SAME(d.describe(), "10 stems, the original mix and 1 file that cannot be used"); int told = 0; const Opened o = importSong(lib, d, "", [&](const std::string&) { told++; });
    CHECK_SAME(parts(o.song), "Vocals=voice|Drums=drums x2|Bass=bass|Other=other|Guitar (finer)=guitar muted spare|Piano (finer)=keys muted spare|Instrumental=other muted spare|Rest (finer)=other muted spare|"); CHECK(told > 10);
    const std::string said = joined(o.messages); CHECK(holds(said, "mix.mp3") && holds(said, "cover.jpg") && holds(said, "bass.wav\xe2\x80\x9d is already") && holds(said, "start muted") && holds(said, "is the whole song without the voices")); CHECK(said.find("about.json") == std::string::npos && said.find("warped") == std::string::npos);
    CHECK(o.song.rate == 48000 && o.song.seconds == 3 && o.song.hasOriginal && o.song.originalIsWhole && !o.song.compressors && !o.song.finish && !o.song.matchOriginal); CHECK_SAME(o.song.parts[1].sources[1].label, "Finer split"); CHECK_SAME(o.song.parts[1].sources[0].label, "First version");
    CHECK_NEAR(o.song.timing.bpm(), 120, 1e-9); CHECK(o.song.timing.beats() == 3); CHECK_NEAR(o.song.timing.start(), .8, 1e-5); CHECK(o.song.guessedSpeed && o.song.guessedKey && o.song.key == (Key { 6, true })); CHECK(o.song.toFind == (Song::findSections | Song::findNotes));
    CHECK(readWhole(o.folder / "Originals/drums.wav") == readWhole(in / "b.wav") && readWhole(o.folder / "Originals/drums 2.wav") == readWhole(in / "f.wav")); int count = 0; for (auto& f : fs::directory_iterator(o.folder / "Originals")) { count++; CHECK(f.path().extension() == ".wav"); } CHECK(count == 10);
    CHECK(lib.open(o.folder).song == o.song); CHECK(countsAsStemsAre(o.song) == 4); for (auto& p : o.song.parts) CHECK(p.band == (p.name == "Instrumental"));
}

TEST("Dropped songs: a name for the song, also when only \"stems\" is dropped") {
    Room t; const fs::path stems = t.p / "Downloads/Paper Lanterns (Original Mix)/stems", bare = t.p / "Downloads/stems"; const std::string a = readWhole(makeWav(t.p / "a.wav", 48000, .5, .1, 200, 2)), b = readWhole(makeWav(t.p / "b.wav", 48000, .5, .1, 300, 2));
    for (auto& f : { stems, bare }) { put(f / "vocals.wav", a); put(f / "drums.wav", b); }
    CHECK_SAME(lookAt({ stems }).title, "Paper Lanterns (Original Mix)"); CHECK_SAME(lookAt({ stems / "vocals.wav", stems / "drums.wav" }).title, "Paper Lanterns (Original Mix)"); CHECK_SAME(lookAt({ stems.parent_path() }).title, "Paper Lanterns (Original Mix)"); CHECK_SAME(lookAt({ bare }).title, ""); CHECK_SAME(lookAt({ bare / "vocals.wav", bare / "drums.wav" }).title, "");
    const auto zip = [&](const char* name, const std::string& in, const std::string& other) { ZipWriter z(t.p / name); z.add(in + "vocals.wav", a); z.add(other + "drums.wav", b); z.finish(); return lookAt({ t.p / name }).title; };
    CHECK_SAME(zip("out-20261227T043651Z-1-001.zip", "out/Paper Lanterns/stems/", "out/Paper Lanterns/stems/"), "Paper Lanterns"); CHECK_SAME(zip("stems-20261227T043651Z-1-001.zip", "stems/", "stems/"), ""); CHECK_SAME(zip("stems.zip", "stems/", "stems finer/"), "");
}

TEST("Dropped songs: refusals, note files for each stem, adding to an open song") {
    Room t; const Library lib(t.p / "songs", t.p / "none"); const fs::path in = t.p / "Loose"; fs::create_directories(in);
    makeWav(in / "Tune (Vocals).wav", 44100, 2, .1, 440, 1); makeWav(in / "Tune (Bass).wav", 44100, 2.5, .1, 60, 2); makeWav(in / "Tune (Drums).wav", 48000, 2, .1, 100, 2); makeWav(in / "Tune (Synth).wav", 44100, 2, .1, 500, 2); fs::copy_file(TEST_DATA "/flac/" + firstFlac(), in / "Tune (Strings).flac"); put(in / "Tune (Brass).wav", "RIFFxxxxWAVEjunk");
    put(in / "Tune (Bass).mid", bytesOf(writeNoteFile(oneTrack("x", Role::bass, 97)))); put(in / "Tune (Guitar).mid", bytesOf(writeNoteFile(oneTrack("y", Role::guitar, 97))));
    Delivery d = lookAt({ in }); Opened o = importSong(lib, d, "Mine"); std::string said = joined(o.messages); CHECK(holds(said, "Drums).wav\xe2\x80\x9d was left out: it has 48,000")); CHECK(holds(said, "Brass).wav\xe2\x80\x9d was left out")); CHECK(holds(said, "44,100, which most")); CHECK(holds(said, "Notes were found for 1 stem.")); CHECK(holds(said, "the notes for Guitar, so"));
    CHECK_SAME(o.song.title, "Mine"); CHECK(o.song.rate == 44100); CHECK_SAME(parts(o.song), "Vocals=voice|Bass=bass notes|Synth=synth|Strings=strings|Guitar=guitar muted notes|"); CHECK_NEAR(o.song.timing.bpm(), 97, 1e-9); CHECK(!o.song.guessedSpeed && !(o.song.toFind & Song::findSpeed)); CHECK(!o.song.hasOriginal);
    // adding later: an original, a new stem, and a second bass
    const fs::path more = t.p / "more"; fs::create_directories(more); makeWav(more / "Bass.wav", 44100, 2, .1, 61, 2); makeWav(more / "Flute.wav", 44100, 4, .1, 800, 2); makeWav(more / "Original mix.wav", 44100, 4, .1, 810, 2); makeWav(more / "Piano.wav", 32000, 4, .1, 800, 2);
    const Added a = importInto(o.folder, o.song, lookAt({ more / "Bass.wav", more / "Flute.wav", more / "Original mix.wav", more / "Piano.wav" })); said = joined(a.messages); CHECK(holds(said, "another version of Bass") && holds(said, "Piano.wav\xe2\x80\x9d was left out: it has 32,000")); CHECK(a.song.hasOriginal && a.song.parts[1].sources.size() == 2 && a.song.parts.back().role == Role::woodwind && a.song.seconds == 4); CHECK(a.song.timing == o.song.timing);
    CHECK(holds(joined(importInto(o.folder, a.song, lookAt({ more / "Bass.wav" })).messages), "already in this song")); const Added v = importVersion(o.folder, a.song, a.song.parts[0].id, more / "Flute.wav"); CHECK(v.song.parts[0].sources.size() == 2 && v.song.parts[0].chosen == 1 && v.song.parts[0].source().file == "Flute.wav"); CHECK(holds(messageOf([&] { importVersion(o.folder, a.song, a.song.parts[0].id, more / "Piano.wav"); }), "32,000"));
    // notes that ignore the beat do not decide the speed, but still sound at their own moments
    const fs::path free = t.p / "free"; fs::create_directories(free); makeWav(free / "bass.wav", 48000, 10, .1, 60, 2); makeWav(free / "vocals.wav", 48000, 10, .1, 600, 2); const Song loose = oneTrack("z", Role::bass, 120, 4); put(free / "bass.mid", bytesOf(writeNoteFile(loose))); o = importSong(lib, lookAt({ free }), ""); CHECK(o.song.toFind == (Song::findSpeed | Song::findKey | Song::findSections | Song::findNotes)); CHECK_NEAR(o.song.timing.seconds((*o.song.parts[1].notes)[7].start), loose.timing.seconds((*loose.parts[0].notes)[7].start), .002); CHECK_SAME(o.song.title, "free");
    // things that cannot work
    put(t.p / "a.mp3", "x"); CHECK(holds(messageOf([&] { lookAt({ t.p / "a.mp3" }); }), "MP3")); put(t.p / "a.txt", "x"); CHECK(holds(messageOf([&] { lookAt({ t.p / "a.txt" }); }), "Nothing in there")); put(t.p / "b.zip", "x"); CHECK(holds(messageOf([&] { lookAt({ t.p / "b.zip" }); }), "not a ZIP")); const size_t songs = lib.songs().size(); put(t.p / "vocals.wav", "x"); CHECK(holds(messageOf([&] { importSong(lib, lookAt({ t.p / "vocals.wav" }), ""); }), "None of the recordings")); CHECK(lib.songs().size() == songs); int left = 0; for (auto& f : fs::directory_iterator(t.p / "songs")) { (void) f; left++; } CHECK(left == (int) songs);
    BuildControl stop; stop.cancelled = true; bool stopped = false; try { importSong(lib, lookAt({ more }), "", {}, &stop); } catch (const BuildCancelled&) { stopped = true; } CHECK(stopped && lib.songs().size() == songs);
    // a project, packed or as a folder, and note files alone
    CHECK(lookAt({ o.folder }).whole == o.folder / "project.json"); { ZipWriter z(t.p / "p.zip"); z.add("free/project.json", readWhole(o.folder / "project.json")); for (auto& f : fs::directory_iterator(o.folder / "Originals")) z.add("free/Originals/" + textFrom(f.path().filename()), readWhole(f.path())); z.finish(); } Song again = importSong(lib, lookAt({ t.p / "p.zip" }), "").song; CHECK(again == o.song);
    const Opened notes = importSong(lib, lookAt({ in / "Tune (Bass).mid", in / "Tune (Guitar).mid" }), ""); CHECK_SAME(parts(notes.song), "Bass=bass notes|Guitar=guitar notes|"); CHECK(notes.song.compressors && notes.song.finish && !notes.song.toFind); CHECK_SAME(notes.song.title, "Tune");
}

TEST("Time: bars from uneven, missing and doubled beats") {
    Random q(3); std::vector<double> b; for (int i = 0; i < 500; i++) if (i % 37 != 5) { b.push_back(.41 + i * 60 / 131. + (q.next() - .5) * .024); if (i % 90 == 7) b.push_back(b.back() + .08); } Timing t = timingFromBeats(b, 0, 4); CHECK(t.steady()); CHECK_NEAR(t.bpm(), 131, 1e-9); CHECK_NEAR(t.start(), .41, .004);
    b.clear(); for (int i = 0; i < 400; i++) b.push_back(20.2 + i * 60 / 97.4); t = timingFromBeats(b, 2, 3); CHECK(t.beats() == 3 && t.steady()); CHECK_NEAR(t.bpm(), 97.4, 1e-9); CHECK(t.start() < 3 * 60 / 97.4); CHECK_NEAR(t.secondsOfBar(t.barAt(b[2] + .01)), b[2], .003);      // counted back to the start of the recording
    std::vector<double> real; double at = .2; b.clear(); for (int i = 0; i < 480; i++) { real.push_back(at); b.push_back(at + (q.next() - .5) * .02); at += 60 / (100 + 5 * std::sin(i / 40.)); } t = timingFromBeats(b, 0, 4); CHECK(!t.steady()); double worst = 0; for (int i = 0; i < 119; i++) worst = std::max(worst, std::abs(t.secondsOfBar(i) - real[(size_t) i * 4])); std::printf("    drifting: bar lines within %.0f ms, %d speeds for 120 bars\n", worst * 1000, (int) t.changes().size()); CHECK(worst < .016); CHECK(t.changes().size() < 90);
    b.clear(); at = .5; for (int i = 0; i < 400; i++) { b.push_back(at); at += 60 / (i < 200 ? 90. : 135.); } t = timingFromBeats(b, 0, 4); CHECK_NEAR(t.at(10).bpm, 90, .1); CHECK_NEAR(t.at(90).bpm, 135, .1); CHECK_NEAR(t.secondsOfBar(90), b[360], .01); CHECK(timingFromBeats({ 1, 2, 3 }, 0, 4) == Timing()); CHECK(timingFromBeats(std::vector<double>(50, 1.), 0, 4) == Timing());
}

TEST("Time: correcting bars by hand, steady and drifting") {
    const Timing even(131, 4, 4, .5); CHECK_NEAR(even.withBarOneAt(2.25).start(), 2.25, 1e-12); CHECK_NEAR(even.withSpeedTimes(2).bpm(), 262, 1e-9); CHECK_NEAR(even.withBarsMoved(4).start(), .5 + 60 / 131., 1e-9); CHECK(even.withBarsMoved(-8).start() >= 0); CHECK_NEAR(std::fmod(even.withBarsMoved(-8).start() - .5 + 2 * 60 / 131. + 1e-9, 4 * 60 / 131.), 0, 1e-6);
    std::vector<Tempo> c; for (int i = 0; i < 60; i++) c.push_back({ i, 100 + 3 * std::sin(i * .4), 4, 4 }); const Timing free(.3, c); const auto beats = [](const Timing& t, double to) { std::vector<double> v; for (int b = 0; t.secondsOfBar(b) < to; b++) for (double s = 0; s < t.at(b).steps(); s += 4) v.push_back(t.seconds(t.stepOfBar(b) + s)); return v; };
    // the beats stay where they are when the count starts on another one
    const auto near = [](const std::vector<double>& all, double x) { double d = 1e9; for (double y : all) d = std::min(d, std::abs(x - y)); return d; }; const auto was = beats(free, 140);
    for (double by : { 4., 8., 12., -4. }) { const Timing t = free.withBarsMoved(by); double worst = 0; for (double x : beats(t, 130)) worst = std::max(worst, near(was, x)); CHECK(worst < .012); CHECK(near(was, t.start()) < 1e-6); CHECK(std::abs(t.start() - free.start()) > .3); }
    const Timing one = free.withBarOneAt(free.secondsOfBar(5) + .03); CHECK_NEAR(one.start(), free.secondsOfBar(5) + .03, 1e-9); CHECK_NEAR(one.secondsOfBar(1), free.secondsOfBar(6), 1e-6); CHECK_NEAR(one.secondsOfBar(20), free.secondsOfBar(25), 1e-6);
    const Timing twice = free.withSpeedTimes(2), half = free.withSpeedTimes(.5); CHECK_NEAR(twice.secondsOfBar(40), free.secondsOfBar(20), 1e-6); CHECK_NEAR(half.secondsOfBar(10), free.secondsOfBar(20), 1e-6); CHECK_NEAR(half.bpm() * 2, free.bpm(), .2);
    // notes, sections and versions stay at their moments
    Song s; s.timing = Timing(120); s.seconds = 60; Part p; p.id = 1; p.notes = makeNotes({ { 32, 2, 60, 90 }, { 100, 1, 62, 90 } }); p.sources.resize(2); p.picks = { { 8, 1 }, { 12, 0 } }; s.parts = { p }; s.sections = { { 0, "A" }, { 8, "B" }, { 9, "C" } }; const Song before = s; s.moveBars(Timing(60, 4, 4, 0));
    CHECK_NEAR(s.timing.seconds((*s.parts[0].notes)[1].start), 12.5, 1e-4); CHECK(s.sections.size() == 2 || s.sections.size() == 3); CHECK(s.sections[1].bar == 4 && s.parts[0].picks[0].bar == 4 && s.parts[0].picks[1].bar == 6); CHECK((*s.parts[0].notes)[0].tag == (*before.parts[0].notes)[0].tag);
    Song fast = before; fast.setSpeed(Timing(240)); CHECK((*fast.parts[0].notes)[1].start == 100 && fast.seconds < 20 && fast.sections == before.sections);
    History h; h.start(before); Song other = before; other.title = "x"; h.change(other); h.undo(); h.revise([](Song& x) { x.key = { 3, true }; }); CHECK(h.now().key.known()); h.redo(); CHECK(h.now().key.known() && h.now().title == "x");
}

TEST("Dropped songs: notes with vocals keep the built-in band, and choices made by hand") {
    Room t; const Library lib(t.p / "songs", t.p / "none"); const fs::path in = t.p / "in"; fs::create_directories(in); makeWav(in / "My vocals.wav", 48000, 3, .05, 440, 2); makeWav(in / "My original.wav", 48000, 3, .1, 300, 2);
    Song tune = oneTrack("Bass", Role::bass, 110); Part v = tune.parts[0]; v.id = 2; v.name = "Voice"; v.role = Role::voice; tune.parts.push_back(v); put(in / "My tune.mid", bytesOf(writeNoteFile(tune)));
    Delivery d = lookAt({ in / "My vocals.wav", in / "My original.wav", in / "My tune.mid" }); for (auto& i : d.items) if (i.path == "My original.wav") i.known.what = What::bandToCompare; const Song s = importSong(lib, d, "").song;
    CHECK(s.compressors && s.finish && s.matchOriginal && s.hasOriginal && !s.originalIsWhole && !s.toFind); CHECK(!s.hasStems()); int muted = 0, sung = 0; for (auto& p : s.parts) { if (p.isRecording()) { sung++; CHECK(!p.source().ownLevel && p.volume == startFor(Role::voice).volume && !p.muted); } else if (p.muted) { muted++; CHECK(p.isVoice()); } else CHECK(p.volume == startFor(p.role).volume && p.pump > 0); } CHECK(sung == 1 && muted == 1); CHECK_NEAR(s.bpm(), 110, 1e-9);
    // a file given to a part by hand becomes another version of it
    makeWav(in / "whatever.wav", 48000, 3, .05, 450, 2); d = lookAt({ in / "whatever.wav" }); d.items[0].known.part = s.parts[0].id; const Added a = importInto(t.p / "songs" / fs::path("My"), s, d); CHECK(a.song.parts.size() == s.parts.size() && a.song.parts[0].sources.size() == 2 && a.song.parts[0].chosen == 1 && !a.song.parts[0].source().ownLevel);
}

TEST("Dropped songs: what the stems leave out becomes a stem of its own") {
    Room t; const Library lib(t.p / "songs", t.p / "none"); const fs::path in = t.p / "in"; fs::create_directories(in); makeWav(in / "bass.wav", 48000, 4, .1, 60, 2); makeWav(in / "vocals.wav", 48000, 4, .1, 600, 2); makeWav(in / "original mix.wav", 48000, 4, .3, 200, 2);
    const Opened o = importSong(lib, lookAt({ in }), ""); Studio studio(2); const Song s = addLeftOut(o.folder, o.song, studio).song; CHECK(s.parts.size() == 3 && s.parts[2].source().ownLevel && countsAsStem(s.parts[2]));
    MixPlan plan; plan.rate = s.soundRate(); plan.seconds = s.seconds; plan.compressors = false; plan.tail = 0; for (auto& p : s.parts) plan.parts.push_back({ takesFor(s, p, [&](int k) { return studio.waitFor(recipeOf(s, p, k, o.folder)).audio; }), plainStrip(p, true) }); const Rendered r = renderMix(plan);
    const auto original = studio.waitFor(recipeOfOriginal(s, o.folder)).audio; double worst = 0; std::vector<float> room(256); for (int64_t i = 0; i + 256 <= (int64_t) r.left.size(); i += 256) { const float* x = original->read(0, i, 256, room.data()); for (int k = 0; k < 256; k++) worst = std::max(worst, (double) std::abs(x[k] - r.left[(size_t) (i + k)])); } CHECK(r.left.size() == 4 * 48000); CHECK(worst < 1e-6);
}

TEST("Dropped songs: the original mix that comes later, or cannot come along") {
    Room t; const Library lib(t.p / "songs", t.p / "none"); const fs::path in = t.p / "Lead Me Home"; fs::create_directories(in); makeWav(in / "Vocals.wav", 48000, 3, .1, 440, 2); makeWav(in / "Drums.wav", 48000, 3, .1, 100, 2); makeWav(in / "Bass.wav", 48000, 3, .1, 60, 2); const Opened o = importSong(lib, lookAt({ in }), ""); CHECK_SAME(o.song.title, "Lead Me Home"); CHECK(!o.song.hasOriginal && o.song.originalLeftOut.empty());
    // by the name of the song, although that holds the name of a part; by being the only file; and not when its name is clear, or when there already is one
    const fs::path mix = makeWav(t.p / "Lead_Me_Home (1).wav", 48000, 3, .1, 900, 2), take = makeWav(t.p / "bounce 7 xyz.wav", 48000, 3, .1, 901, 2), odd = makeWav(t.p / "Take seven.wav", 48000, 3, .1, 902, 2), flute = makeWav(t.p / "Flute.wav", 48000, 3, .1, 903, 2);
    Delivery d = lookAt({ mix }); CHECK(d.count(What::whole) == 0); CHECK(expect(d, o.song) && d.count(What::whole) == 1); Added a = importInto(o.folder, o.song, d); CHECK(a.song.hasOriginal && a.song.originalIsWhole && !a.song.matchOriginal && a.song.parts.size() == 3 && !(a.song.toFind & Song::findPlaces)); CHECK(holds(joined(a.messages), "is now the original mix to compare with"));
    d = lookAt({ odd }); CHECK(expect(d, o.song) && d.count(What::whole) == 1); d = lookAt({ odd }); CHECK(!expect(d, a.song) && d.count(What::stem) == 1); d = lookAt({ flute }); CHECK(!expect(d, o.song) && d.count(What::stem) == 1); d = lookAt({ odd, flute }); CHECK(!expect(d, o.song)); d = lookAt({ flute, mix }); CHECK(expect(d, o.song) && d.count(What::stem) == 1); d = lookAt({ take }); CHECK(d.count(What::whole) == 1);
    // taken for a stem first: it becomes the original afterwards, by hand or by bringing it in once more, and then plays no longer
    d = lookAt({ mix }); a = importInto(o.folder, o.song, d); CHECK(!a.song.hasOriginal && a.song.parts.size() == 4); Song hand = a.song; hand.parts.back().source().shift = 5; const int id = hand.parts.back().id; hand.toFind = 0; CHECK(!hand.useAsOriginal(999)); CHECK(hand.useAsOriginal(id)); CHECK(hand.parts.size() == 3 && hand.hasOriginal && hand.originalIsWhole && !hand.matchOriginal && hand.original.shift == 0 && !hand.toFind && hand.original.file == a.song.parts.back().source().file);
    d = lookAt({ mix }); d.items[0].known.what = What::whole; const Added twice = importInto(o.folder, a.song, d); CHECK(twice.song.parts.size() == 3 && twice.song.hasOriginal && twice.song.original == hand.original); CHECK(holds(joined(twice.messages), "so it is no longer a part"));
    // left out: the song remembers why, until there is one
    makeWav(in / "Lead Me Home.wav", 44100, 3, .1, 900, 2); Opened p = importSong(lib, lookAt({ in }), ""); CHECK(!p.song.hasOriginal && p.song.parts.size() == 3); CHECK(holds(p.song.originalLeftOut, "it has 44,100") && holds(p.song.originalLeftOut, "make the stems again from exactly this file")); CHECK(lib.open(p.folder).song == p.song); CHECK(holds(messageOf([&] { Delivery x = lookAt({ in / "Lead Me Home.wav" }); expect(x, p.song); importInto(p.folder, p.song, x); }), "it has 44,100"));
    d = lookAt({ mix }); expect(d, p.song); CHECK(importInto(p.folder, p.song, d).song.originalLeftOut.empty()); fs::rename(in / "Lead Me Home.wav", t.p / "other.wav"); put(in / "Lead Me Home.mp3", "x"); CHECK(holds(importSong(lib, lookAt({ in }), "").song.originalLeftOut, "load the original mix as WAV or FLAC"));
}
