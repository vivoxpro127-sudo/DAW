// Songs, note files, song files, folders, undo and automatic saving.
#include "Check.h"
#include "Fingerprint.h"
#include "History.h"
#include "Library.h"
#include "Saver.h"
#include "Zip.h"

#include <cstring>

using namespace wb;

// A folder that is removed again when the test ends.
struct Scratch { fs::path p; Scratch() { static int n = 0; p = fs::temp_directory_path() / ("workbench-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(++n)); fs::create_directories(p); } ~Scratch() { std::error_code e; fs::remove_all(p, e); } };
fs::path makeWav(const fs::path& p, double rate, double seconds, double level, double hz, int channels) {
    Samples l((size_t) (rate * seconds)); for (size_t i = 0; i < l.size(); i++) l[i] = (float) (level * std::sin(kTau * hz * (double) i / rate));
    WavWriter w(p, rate, Depth::bits24, (int64_t) l.size(), channels); w.write(l.data(), l.data(), (int) l.size()); w.close(); return p;
}
static void write(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }
static std::string messageOf(const std::function<void()>& f) { try { f(); } catch (const std::exception& e) { return e.what(); } return "no message"; }
static bool holds(const std::string& s, const std::string& part) { const bool yes = s.find(part) != std::string::npos; if (!yes) std::printf("    looked for \"%s\" in \"%s\"\n", part.c_str(), s.c_str()); return yes; }
static std::vector<uint8_t> unpack64(const std::string& s) { std::vector<uint8_t> o; uint32_t v = 0; int n = 0; for (char c : s) { const char* a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; const char* p = std::strchr(a, c); if (!p || !c) break; v = v << 6 | (uint32_t) (p - a); n += 6; if (n >= 8) { n -= 8; o.push_back((uint8_t) (v >> n)); } } return o; }

Song smallSong() {
    Song s; s.title = "Test song"; s.timing = Timing(131); s.sections = { { 0, "Intro" }, { 2, "Verse" } };
    const auto part = [&](const char* name, Role r, const char* sound, std::vector<Note> n) { Part p; p.id = s.newId(); p.name = name; p.role = r; const auto& d = startFor(r); p.volume = d.volume; p.pump = d.pump; p.space = d.space; p.source().sound = sound; p.notes = makeNotes(std::move(n)); s.parts.push_back(p); };
    std::vector<Note> drums, bass, synth; for (int i = 0; i < 16; i++) { drums.push_back({ i * 4., .5, i % 2 ? 38. : 36., 110 }); drums.push_back({ i * 4. + 2, .5, 42, 80 }); bass.push_back({ i * 4., 3, 36. + i % 5, 100 }); } for (int i = 0; i < 4; i++) for (int k : { 60, 64, 67 }) synth.push_back({ i * 16., 15, (double) k, 90 });
    part("Drums", Role::drums, "drums-pop", drums); part("Bass", Role::bass, "bass-round", bass); part("Synth", Role::synth, "syn-warm", synth); s.seconds = std::ceil(s.notesEnd() + 2); return s;
}

TEST("Note files: read exactly as the original reads them") {
    const Json files = Json::parse(readText(TEST_DATA "/note-files.json"));
    for (auto& t : files.list()) {
        const NoteFile f = readNoteFile(unpack64(t["bytes"].text())); const Json& o = t["original"]; const int before = failures;
        const double was = 15 / o["bpm"].number(); const bool plain = f.timing.plain(); if (plain) CHECK_NEAR(f.timing.bpm(), o["bpm"].number(), 0); CHECK(f.tracks.size() == o["tracks"].list().size()); CHECK(f.sections.size() == o["sections"].list().size());
        for (size_t i = 0; i < f.sections.size() && i < o["sections"].list().size(); i++) { if (plain) CHECK_NEAR(f.sections[i].bar, o["sections"][i][0].number(), 0); CHECK_SAME(f.sections[i].name, o["sections"][i][1].text()); }
        for (size_t i = 0; i < f.tracks.size() && i < o["tracks"].list().size(); i++) {
            const auto &a = f.tracks[i]; const auto& b = o["tracks"][i]; CHECK_SAME(a.name, b["name"].text()); CHECK(a.drums == b["drum"].truthy()); CHECK_NEAR(a.instrument, b["prog"].number(), 0); CHECK(a.notes.size() == b["notes"].list().size());
            // The original rounded times to a thousandth of a step, this program to a hundred-thousandth. The original also held a song that
            // changes speed to one speed; here the bars follow the file. Every note must sound at the same moment all the same.
            for (size_t n = 0; n < a.notes.size() && n < b["notes"].list().size(); n++) { const auto& q = b["notes"][n]; const double from = f.timing.seconds(a.notes[n].start), to = f.timing.seconds(a.notes[n].start + a.notes[n].length); CHECK_NEAR(from / was, q[0].number(), .00052); CHECK_NEAR((to - from) / was, q[1].number(), .0011); CHECK_NEAR(a.notes[n].pitch, q[2].number(), 0); CHECK_NEAR(a.notes[n].strength, q[3].number(), 0); CHECK_SAME(a.notes[n].word, q[4].text()); }
        }
        if (failures != before) std::printf("    in: %s\n", t["what"].text().c_str());
    }
}

TEST("Note files: warnings, damaged files and roles") {
    const Json all = Json::parse(readText(TEST_DATA "/note-files.json"));
    const auto several = readNoteFile(unpack64(all[2]["bytes"].text())), skipped = readNoteFile(unpack64(all[4]["bytes"].text()));
    CHECK(several.ignored.empty() && !several.timing.steady()); CHECK(skipped.ignored.size() == 2); CHECK(readNoteFile(unpack64(all[0]["bytes"].text())).ignored.empty());
    CHECK_SAME(messageOf([] { readNoteFile({ 'R', 'I', 'F', 'F' }); }), "That is not a MIDI file.");
    // a system message is skipped whole. (The original skipped too little, and put the notes after it in the wrong place.)
    auto plain = unpack64(all[4]["bytes"].text()), with = plain; const uint8_t message[] = { 0, 240, 3, 1, 2, 247 }; with.insert(with.begin() + 22, message, message + 6); with[21] = (uint8_t) (with[21] + 6);
    CHECK(readNoteFile(with).tracks[0].notes[0].start == readNoteFile(plain).tracks[0].notes[0].start && readNoteFile(with).tracks[0].notes[0].length == 4);
    auto broken = unpack64(all[0]["bytes"].text()); broken[14] = 'X'; CHECK_SAME(messageOf([&] { readNoteFile(broken); }), "This MIDI file looks damaged.");
    for (size_t n = 0; n < 200; n++) { auto cut = unpack64(all[n % 6]["bytes"].text()); cut.resize(cut.size() * (n + 1) / 201); cut.size() > 40 ? cut[20 + n % 20] ^= (uint8_t) n : 0; try { readNoteFile(cut); } catch (const FileError&) {} }     // must never crash
    const auto role = [](const char* name, int instrument = 0, bool words = false) { NoteFile::Track t; t.name = name; t.instrument = instrument; t.notes = { { 0, 1, 60, 90, words ? "la" : "", 0 } }; return std::string(startFor(guessRole(t, { "Zed" })).id); };
    CHECK_SAME(role("Kick and hats"), "drums"); CHECK_SAME(role("What"), "keys"); CHECK_SAME(role("Hi-hat"), "drums"); CHECK_SAME(role("Zed high"), "voice"); CHECK_SAME(role("Sub Bass"), "bass"); CHECK_SAME(role("GTR 1"), "guitar"); CHECK_SAME(role("Cello"), "strings"); CHECK_SAME(role("Rhodes"), "keys"); CHECK_SAME(role("Sax"), "woodwind"); CHECK_SAME(role("Trumpet"), "brass"); CHECK_SAME(role("Backing vocals"), "backing"); CHECK_SAME(role("Conga"), "percussion"); CHECK_SAME(role("Hook"), "lead"); CHECK_SAME(role("Arp"), "synth");
    CHECK_SAME(role("A", 0, true), "voice"); CHECK_SAME(role("A", 25), "guitar"); CHECK_SAME(role("A", 38), "bass"); CHECK_SAME(role("A", 48), "strings"); CHECK_SAME(role("A", 53), "voice"); CHECK_SAME(role("A", 61), "brass"); CHECK_SAME(role("A", 81), "lead"); CHECK_SAME(role("A", 90), "synth");
}

TEST("Note files: saved notes come back exactly, and never on the drum channel by mistake") {
    Song s = smallSong(); (*std::const_pointer_cast<std::vector<Note>>(s.parts[1].notes))[3] = { 12.13, 1.07, 41, 77, "caf\xc3\xa9", 5 };
    while (s.parts.size() < 30) { Part p = s.parts[2]; p.id = s.newId(); p.name = "Synth " + std::to_string(p.id); s.parts.push_back(p); }
    const NoteFile f = readNoteFile(writeNoteFile(s)); CHECK(f.tracks.size() == 30); CHECK_NEAR(f.timing.bpm(), 131, 0); CHECK(f.sections == s.sections); CHECK(f.ignored.empty());
    for (size_t i = 0; i < f.tracks.size(); i++) {
        CHECK_SAME(f.tracks[i].name, s.parts[i].name); CHECK(f.tracks[i].drums == s.parts[i].isDrums()); const auto &a = f.tracks[i].notes, &b = *s.parts[i].notes; CHECK(a.size() == b.size());
        for (size_t n = 0; n < a.size() && n < b.size(); n++) { CHECK_NEAR(a[n].start, b[n].start, .00005); CHECK_NEAR(a[n].length, b[n].length, .0001); CHECK_NEAR(a[n].pitch, b[n].pitch, 0); CHECK_NEAR(a[n].strength, b[n].strength, 0); CHECK_SAME(a[n].word, b[n].word); }
    }
    const Song again = songFrom(f); CHECK_NEAR(again.seconds, s.seconds, 0); CHECK_SAME(again.parts[1].source().sound, "bass-round"); CHECK_NEAR(again.parts[1].pump, 8, 0); CHECK_NEAR(again.parts[2].space, .18, 0);
    CHECK_SAME(messageOf([] { songFrom({}); }), "There are no notes in that MIDI file.");
}

TEST("Song files: the web page's format and the project format keep everything") {
    Song s = smallSong(); s.parts[0].muted = true; s.parts[2].tone = -.35; Part v; v.id = 9; v.name = "Vocals"; v.role = Role::voice; v.volume = 5; v.source() = { Source::Kind::recording, "", "voices.wav", std::string(64, 'a'), -18.51, true }; s.parts.push_back(v);
    s.hasOriginal = true; s.original = { Source::Kind::recording, "", "band.wav", std::string(64, 'b'), -11.2, true }; s.matchOriginal = false; s.rate = 44100; s.placement = Placement::original; s.builtIn = "x";
    CHECK(readProject(Json::parse(writeProject(s).write(1))) == s);
    const OldSong o = readOldSong(Json::parse(writeOldSong(s, "x").write())); CHECK(o.needs == (std::vector<std::string> { "voices.wav", "band.wav" })); CHECK(o.song.parts.size() == 4 && o.song.parts[0].muted); CHECK_NEAR(o.song.parts[3].source().loudness, -18.51, 0); CHECK_NEAR(o.song.parts[2].tone, -.35, 0); CHECK(!o.song.matchOriginal && o.song.placement == Placement::original);
    for (int i = 0; i < 3; i++) { Part p = o.song.parts[(size_t) i]; p.id = s.parts[(size_t) i].id; CHECK(p == s.parts[(size_t) i]); }
    const OldSong old = readOldSong(Json::parse(R"({"title":"A","bpm":120,"seconds":9,"original":"songs/a-band.flac","tracks":[{"name":"V","role":"voice","audio":"songs/a-voices.flac","lufs":-18.5,"vol":5},{"name":"B","role":"bass","sound":"nonsense","vol":1,"notes":[[0,1,40,90],[4,1,41,90,"hey"]]}]})"));
    CHECK(old.needs == (std::vector<std::string> { "a-voices.wav", "a-band.wav" })); CHECK_SAME(old.song.parts[1].source().sound, "syn-warm"); CHECK_SAME((*old.song.parts[1].notes)[1].word, "hey"); CHECK(old.song.matchOriginal && old.song.placement == Placement::balanced);
    CHECK(holds(messageOf([] { readOldSong(Json::parse("{\"title\":\"x\"}")); }), "one of ours"));
    CHECK(holds(messageOf([&] { Json j = writeProject(s); j.set("version", kProjectVersion + 1); readProject(j); }), "newer version"));
    CHECK(holds(messageOf([&] { Song t = s; t.original.file = "../../secret.wav"; readProject(writeProject(t)); }), "outside its own folder"));
}

TEST("Names are safe for Windows and keep every language") {
    CHECK_SAME(cleanName(" My: song? <1> "), "My song 1"); CHECK_SAME(cleanName("caf\xc3\xa9 \xe6\xad\x8c \xe2\x80\x9chi\xe2\x80\x9d"), "caf\xc3\xa9 \xe6\xad\x8c hi"); CHECK_SAME(cleanName("???"), "Song"); CHECK_SAME(cleanName("CON"), "CON song"); CHECK_SAME(cleanName("ends."), "ends"); CHECK(cleanName(std::string(400, 'x')).size() == 120); CHECK_SAME(thousands(48000), "48,000"); CHECK_SAME(thousands(192000), "192,000");
}

TEST("Fingerprints and ZIP files") {
    const auto print = [](const std::string& s) { Fingerprint f; for (size_t i = 0; i < s.size(); i += 7) f.add(s.data() + i, std::min<size_t>(7, s.size() - i)); return f.finish(); };
    CHECK_SAME(print(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"); CHECK_SAME(print("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"); CHECK_SAME(print(std::string(1000000, 'a')), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    Scratch t; std::string big; Random r(7); for (int i = 0; i < 300000; i++) big += (char) ('a' + (int) (r.next() * r.next() * 20));
    { ZipWriter z(t.p / "a.zip"); z.add("Song/one.txt", "hello"); z.add("Song/caf\xc3\xa9.bin", big); z.finish(); }
    { ZipReader z(t.p / "a.zip"); CHECK(z.entries().size() == 2); CHECK_SAME(z.read(z.entries()[0]), "hello"); CHECK(z.read(z.entries()[1]) == big); z.copyTo(z.entries()[1], t.p / "out"); CHECK(readText(t.p / "out") == big); }
    // files squeezed by ordinary ZIP programs, in both ways that format allows
    write(t.p / "x.txt", big); write(t.p / "s.txt", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaab");
    if (std::system(("cd " + t.p.string() + " && zip -q -9 b.zip x.txt s.txt 2>/dev/null").c_str()) == 0) { ZipReader z(t.p / "b.zip"); CHECK(z.entries()[0].method == 8); CHECK(z.read(z.entries()[0]) == big); CHECK_SAME(z.read(z.entries()[1]), "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaab"); } else std::printf("    (no zip program here: squeezed files not tried)\n");
    std::string damaged = readText(t.p / "a.zip"); damaged[200] ^= 1; write(t.p / "c.zip", damaged); CHECK(holds(messageOf([&] { ZipReader z(t.p / "c.zip"); z.read(z.entries()[1]); }), "damaged"));
    CHECK(holds(messageOf([&] { ZipReader z(t.p / "x.txt"); }), "not a ZIP"));
}

TEST("Library: opening, keeping, repairing and removing songs") {
    Scratch t; const fs::path built = t.p / "builtin"; fs::create_directories(built); const Library lib(t.p / "songs", built);
    makeWav(built / "demo-voices.wav", 48000, 40, .1, 440, 2); Song demo = smallSong(); demo.title = "Demo"; Part v; v.id = 7; v.name = "Voices"; v.role = Role::voice; v.source() = { Source::Kind::recording, "", "demo-voices.wav", "", -20.01, true }; demo.parts.push_back(v); demo.hasOriginal = true; demo.original = { Source::Kind::recording, "", "demo-band.wav", "", 0, false };
    write(built / "demo.json", writeOldSong(demo, "demo").write()); CHECK(lib.songs().size() == 1 && lib.songs()[0].folder.empty());
    Opened a = lib.openBuiltIn("demo"); CHECK(a.messages.size() == 1 && holds(a.messages[0], "demo-band.wav")); CHECK_NEAR(a.song.rate, 48000, 0); CHECK_NEAR(a.song.seconds, 40, 0); CHECK(!a.song.parts[3].source().fingerprint.empty()); CHECK(a.song.parts[3].source().measured); CHECK(readText(a.folder / "Originals/demo-voices.wav") == readText(built / "demo-voices.wav"));
    Song edited = a.song; edited.parts[0].volume = -3; lib.save(a.folder, edited); CHECK(lib.openBuiltIn("demo").song == edited); CHECK(lib.songs().size() == 1 && !lib.songs()[0].folder.empty());
    CHECK_NEAR(lib.startAgain("demo", a.folder).song.parts[0].volume, 3, 0); CHECK_NEAR(lib.open(a.folder).song.parts[0].volume, 3, 0);

    // a damaged file is replaced by the newest good copy
    write(a.folder / "project.json", "{ half a fi"); const Opened repaired = lib.open(a.folder); CHECK(repaired.messages.size() == 1 && holds(repaired.messages[0], "damaged")); CHECK(repaired.song.parts.size() == 4); CHECK(fs::exists(a.folder / "damaged project.json"));

    // note file with vocals: guides muted, vocal placed above them
    Song sung = smallSong(); Part guide = sung.parts[2]; guide.id = 4; guide.name = "Vocal guide"; sung.parts.push_back(guide); const auto notes = writeNoteFile(sung); write(t.p / "my_new-song.mid", { notes.begin(), notes.end() });
    makeWav(t.p / "vox.wav", 44100, 3, .1, 300, 1); makeWav(t.p / "band.wav", 44100, 3, .1, 300, 2); makeWav(t.p / "band48.wav", 48000, 3, .1, 300, 2);
    Opened b = lib.add({ "", t.p / "my_new-song.mid", t.p / "vox.wav", t.p / "band.wav" }); CHECK_SAME(b.song.title, "my new song"); CHECK_NEAR(b.song.rate, 44100, 0); CHECK_SAME(b.song.parts[3].name, "Vocals"); CHECK(b.song.parts[4].muted && !b.song.parts[3].muted); CHECK(b.song.hasOriginal && b.messages.empty()); CHECK(b.song.parts[3].source().measured);
    CHECK(lib.open(b.folder).song == b.song);
    const std::string refused = messageOf([&] { lib.add({ "", t.p / "my_new-song.mid", t.p / "vox.wav", t.p / "band48.wav" }); }); CHECK(holds(refused, "48,000")); CHECK(holds(refused, "44,100")); CHECK(lib.songs().size() == 2);       // nothing half-made is left behind
    write(t.p / "x.wav", "fLaC0000000000000000000000000000000000000000000000"); CHECK(holds(messageOf([&] { lib.add({ "", t.p / "my_new-song.mid", t.p / "x.wav", {} }); }), "FLAC"));
    CHECK_SAME(messageOf([&] { lib.add({}); }), "Choose a MIDI or song file first."); CHECK(holds(messageOf([&] { lib.add({ "", t.p / "vox.wav", {}, {} }); }), "cannot be opened here"));

    // a ZIP saved by the web page, and the same name twice
    { ZipWriter z(t.p / "saved.zip"); z.add("Demo/Demo.mid", std::string(notes.begin(), notes.end())); z.add("Demo/Demo song file.json", writeOldSong(demo, "demo").write()); z.finish(); }
    const Opened c = lib.add({ "", t.p / "saved.zip", {}, {} }), d = lib.add({ "Demo", t.p / "saved.zip", {}, {} }); CHECK_SAME(c.song.title, "Demo"); CHECK(c.folder != d.folder); CHECK(c.song.parts.size() == 4); CHECK(c.messages.size() == 1 && holds(c.messages[0], "demo-voices.wav"));
    const Opened filled = lib.add({ "Filled", t.p / "saved.zip", t.p / "band48.wav", {} }); CHECK(filled.song.parts[3].source().file == "band48.wav" && filled.song.parts[3].name == "Voices");

    lib.remove(c.folder); CHECK(!fs::exists(c.folder)); CHECK(lib.songs().size() == 4);
    for (int i = 0; i < 25; i++) {
        Song x = b.song; x.parts[0].volume = i; lib.save(b.folder, x); write(b.folder / "Backups" / ("2020-01-" + std::to_string(10 + i) + " 00.00.00.json"), writeProject(x).write()); } 
    lib.backUp(b.folder); int kept = 0; for (auto& f : fs::directory_iterator(b.folder / "Backups")) { (void) f; kept++; } CHECK(kept == 20);
}

TEST("Undo and redo") {
    History h; h.start(smallSong()); const Song first = h.now(); CHECK(!h.canUndo() && !h.canRedo()); CHECK(!h.change(first)); CHECK(!h.canUndo());        // no empty steps
    const auto volume = [&](double v, int g = 0) { Song s = h.now(); s.parts[0].volume = v; return h.change(std::move(s), g); };
    volume(1); const int g = h.newGesture(); for (int i = 0; i < 20; i++) volume(2 + i, g); h.endGesture(); CHECK_NEAR(h.now().parts[0].volume, 21, 0);
    h.undo(); CHECK_NEAR(h.now().parts[0].volume, 1, 0); CHECK(h.canRedo());                                                                                  // one drag, one step
    const int back = h.newGesture(); volume(5, back); volume(1, back); h.endGesture(); CHECK(h.canRedo()); h.redo(); CHECK_NEAR(h.now().parts[0].volume, 21, 0);        // there and back again changes nothing, and keeps redo
    h.undo(); volume(7); CHECK(!h.canRedo()); h.undo(); h.undo(); CHECK(h.now() == first); CHECK(!h.undo());
    for (int i = 0; i < 700; i++) volume(100 + i); int n = 0; while (h.undo()) n++; CHECK(n == 500);
    h.start(first); Song s = h.now(); auto v = *s.parts[1].notes; const uint32_t tag = v[4].tag; v[4].pitch = 50; s.parts[1].notes = makeNotes(v); h.change(s); h.undo(); CHECK((*h.now().parts[1].notes)[4].tag == tag); CHECK(h.now().parts[1].notes == first.parts[1].notes);        // the very same notes, still chosen
}

TEST("Automatic saving loses nothing") {
    Scratch t; const Library lib(t.p / "songs", t.p / "none"); const auto n = writeNoteFile(smallSong()); write(t.p / "a.mid", { n.begin(), n.end() }); write(t.p / "b.mid", { n.begin(), n.end() }); Opened a = lib.add({ "", t.p / "a.mid", {}, {} }), b = lib.add({ "", t.p / "b.mid", {}, {} });
    { Saver s(lib); a.song.parts[0].volume = 9; s.changed(a.folder, a.song); b.song.parts[0].volume = 8; s.changed(b.folder, b.song); CHECK_NEAR(lib.open(a.folder).song.parts[0].volume, 3, 0); s.flush(); CHECK_NEAR(lib.open(a.folder).song.parts[0].volume, 9, 0); CHECK_NEAR(lib.open(b.folder).song.parts[0].volume, 8, 0);
      a.song.parts[0].volume = 7; s.changed(a.folder, a.song); std::this_thread::sleep_for(std::chrono::milliseconds(900)); CHECK_NEAR(lib.open(a.folder).song.parts[0].volume, 7, 0); CHECK(s.trouble().empty());
      s.changed(t.p / "gone", a.song); s.flush(); CHECK(holds(s.trouble(), "could not be saved")); a.song.parts[0].volume = 6; s.changed(a.folder, a.song); }        // closing the program straight after a change
    CHECK_NEAR(lib.open(a.folder).song.parts[0].volume, 6, 0); CHECK(!fs::exists(a.folder / "project.json.new"));
}
