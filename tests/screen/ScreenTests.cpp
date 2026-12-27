// Tests of the screen: presses the real buttons by the names a person reads, then looks at what became of the song.
// The script runs beside the screen, and does each step on the screen's own thread. It needs a display, but no sound card.
// Use: screen_tests [word in the test names] [--pictures folder]
#include "MainScreen.h"
#include "Import.h"
#include "MixRules.h"
#include "NoteFile.h"
#include "Fingerprint.h"
#include "Zip.h"

#include <iostream>

using namespace wb;

namespace {
int failures = 0; juce::File pictures;
struct Failed : std::runtime_error { using runtime_error::runtime_error; };
#define CHECK(x) do { if (!(x)) { failures++; std::cout << "    FAILED line " << __LINE__ << "  " << #x << std::endl; } } while (0)
#define CHECK_SAME(a, b) do { const juce::String a_(a), b_(b); if (a_ != b_) { failures++; std::cout << "    FAILED line " << __LINE__ << "  " << #a << " is \"" << a_ << "\", expected \"" << b_ << "\"" << std::endl; } } while (0)

// ---- a made-up song, delivered as stems: the guitar is late, and one sound of the original mix is in no stem
Song madeUp() {
    Song s; s.title = "Paper Lanterns"; s.timing = Timing(.5, { { 0, 120, 4, 4 } }); std::vector<Note> drums, bass, keys, extra;
    for (int b = 0; b < 16; b++) { const bool loud = b >= 8; const double at = b * 16; const int root = (int[]) { 9, 5, 0, 7 }[b % 4]; for (int k = 0; k < 4; k++) { drums.push_back({ at + k * 4, .5, k % 2 ? 38. : 36., 100 }); drums.push_back({ at + k * 4 + 2, .5, 42, 70 }); if (loud) drums.push_back({ at + k * 4, .5, 42, 90 }); } for (int k = 0; k < 16; k += loud ? 2 : 4) bass.push_back({ at + k, loud ? 1.8 : 3.5, 36. + root, 95 });
        for (int n : { 0, root == 9 ? 3 : 4, 7 }) if (loud) for (int k = 0; k < 16; k += 4) keys.push_back({ at + k, 1.8, 60. + (root + n) % 12, 80 }); else keys.push_back({ at, 15, 60. + (root + n) % 12, 75 }); if (b >= 12) for (int k = 0; k < 16; k += 2) extra.push_back({ at + k, .5, 70, 90 }); }
    const auto add = [&](const char* name, Role r, std::vector<Note> n, double volume = 0) { Part p; p.id = s.newId(); p.name = name; p.role = r; p.volume = volume; p.source().sound = styles()[0].soundFor(r); p.notes = makeNotes(std::move(n)); s.parts.push_back(p); };
    add("Drums", Role::drums, drums); add("Bass", Role::bass, bass); add("Keys", Role::keys, keys); add("Guitar", Role::guitar, keys, -5); add("Hidden", Role::percussion, extra, -6); s.seconds = 34; return s;
}
std::string wav(const Rendered& r, int64_t late = 0) {
    std::string o; const auto n = (int64_t) r.left.size(); std::vector<float> a((size_t) n), b((size_t) n); for (int64_t i = late; i < n; i++) { a[(size_t) i] = (float) r.left[(size_t) (i - late)]; b[(size_t) i] = (float) r.right[(size_t) (i - late)]; }
    WavWriter w([&](const uint8_t* d, size_t k) { o.append((const char*) d, k); }, 48000, Depth::bits24, n); w.write(a.data(), b.data(), (int) n); w.close(); return o;
}
std::string otherRate(std::string w) { const uint32_t r = 44100, b = 44100 * 6; std::memcpy(&w[24], &r, 4); std::memcpy(&w[28], &b, 4); return w; }      // says 44,100
juce::File delivery(const juce::File& room, const char* kind = "") {           // kind: "alone" without the original mix, "other rate" with one that cannot be used, "with band" also with the band in one file
    const bool band = std::string(kind) == "with band", with = std::string(kind) != "alone" && !band; const auto to = room.getChildFile(juce::String("Paper Lanterns stems") + (*kind ? " (" + juce::String(kind) + ")" : juce::String()) + ".zip"); if (to.existsAsFile()) return to; const Song s = madeUp(); Studio studio(4); MixPlan plan; plan.rate = { 48000 }; plan.seconds = s.seconds; plan.compressors = false; plan.volume = -9; plan.tail = 0; plan.pump = std::make_shared<Pump>(pumpNotes(s), s.bpm(), s.soundRate());
    for (auto& p : s.parts) { Take t; t.audio = studio.waitFor(recipeOf(s, p, {})).audio; plan.parts.push_back({ { t }, plainStrip(p, true) }); } ZipWriter z(pathOf(to)); const std::string mix = wav(renderMix(plan)); if (with) z.add("Paper Lanterns.wav", std::string(kind) == "other rate" ? otherRate(mix) : mix); else if (band) z.add("Paper Lanterns (Instrumental).wav", mix); else room.getChildFile("Paper Lanterns.wav").replaceWithData(mix.data(), mix.size());
    for (size_t i = 0; i < s.parts.size(); i++) if (s.parts[i].name != "Hidden") { Rendered r = renderMix(plan, (int) i); const double g = decibels(-9); for (auto* c : { &r.left, &r.right }) for (auto& x : *c) x = (std::remove_reference_t<decltype(x)>) (x * g); z.add("Paper Lanterns (" + s.parts[i].name + ").wav", wav(r, s.parts[i].name == "Guitar" ? 610 : 0)); if (s.parts[i].name == "Bass") { Song one = s; one.parts = { s.parts[i] }; const auto m = writeNoteFile(one); z.add("Paper Lanterns (Bass).mid", std::string(m.begin(), m.end())); } }
    z.finish(); return to;
}

// ---- hands and eyes
struct Hands {
    juce::File room; std::unique_ptr<Session> session; std::unique_ptr<MainScreen> screen; int shots = 0; juce::String name;
    template <class F> auto on(F f) {                           // does this on the screen's thread, and waits for it
        using R = decltype(f()); juce::WaitableEvent done; std::exception_ptr trouble;
        if constexpr (std::is_void_v<R>) { juce::MessageManager::callAsync([&] { try { f(); } catch (...) { trouble = std::current_exception(); } done.signal(); }); if (!done.wait(60000)) throw Failed("the screen hangs"); if (trouble) std::rethrow_exception(trouble); }
        else { std::optional<R> r; juce::MessageManager::callAsync([&] { try { r = f(); } catch (...) { trouble = std::current_exception(); } done.signal(); }); if (!done.wait(60000)) throw Failed("the screen hangs"); if (trouble) std::rethrow_exception(trouble); return *r; }
    }
    void open(int w = 1280, int h = 900) { on([&] { session = std::make_unique<Session>(room.getChildFile("Songs"), juce::File(), room.getChildFile("settings.json")); screen = std::make_unique<MainScreen>(*session); screen->setSize(w, h); screen->setVisible(true); }); }
    void goOn() { on([&] { Press* b = nullptr; every(*screen, [&](juce::Component& c) { if (auto* q = dynamic_cast<Press*>(&c); q && nameOf(c).startsWith("Go on with")) b = q; }); if (!b) throw Failed("nothing to go on with"); b->triggerClick(); }); }
    void close() { on([&] { screen.reset(); session.reset(); }); }
    static void every(juce::Component& c, const std::function<void(juce::Component&)>& f) { if (!c.isVisible()) return; f(c); for (auto* k : c.getChildren()) every(*k, f); }
    static juce::String nameOf(juce::Component& c) { if (auto* b = dynamic_cast<juce::Button*>(&c)) if (b->getButtonText().isNotEmpty()) return b->getButtonText(); return c.getTitle(); }
    // Finds what is visible under this name. Inside: only within the row of this part, or the box or panel of this name.
    template <class T = juce::Component> T* find(const juce::String& what, const juce::String& inside = {}) {
        juce::Component* from = screen.get(); if (inside.isNotEmpty()) { from = nullptr; every(*screen, [&](juce::Component& c) { if (!from && c.getTitle() == inside && c.getNumChildComponents() > 0) from = &c; }); if (!from) throw Failed(("there is no \"" + inside + "\"").toStdString()); }
        T* found = nullptr; every(*from, [&](juce::Component& c) { if (!found && nameOf(c) == what) if (auto* t = dynamic_cast<T*>(&c)) found = t; }); return found;
    }
    template <class T = juce::Component> T& need(const juce::String& what, const juce::String& inside = {}) { if (auto* t = find<T>(what, inside)) return *t; throw Failed(("cannot find \"" + what + "\"" + (inside.isEmpty() ? juce::String() : " in \"" + inside + "\"")).toStdString()); }
    bool sees(const juce::String& what, const juce::String& inside = {}) { return on([&] { return find(what, inside) != nullptr; }); }
    bool reads(const juce::String& part) { return on([&] { bool yes = false; every(*screen, [&](juce::Component& c) { if (auto* w = dynamic_cast<Words*>(&c)) yes = yes || w->words.contains(part); }); return yes; }); }
    void press(const juce::String& what, const juce::String& inside = {}) { on([&] { auto& b = need<juce::Button>(what, inside); if (!b.isEnabled()) throw Failed(("\"" + what + "\" cannot be pressed").toStdString()); if (b.getWidth() < 24 || b.getHeight() < 20) throw Failed(("\"" + what + "\" is too small to press").toStdString()); b.onClick ? b.onClick() : b.triggerClick(); }); settle(); }
    void choose(const juce::String& what, const juce::String& item, const juce::String& inside = {}) { on([&] { auto& c = need<juce::ComboBox>(what, inside); for (int i = 0; i < c.getNumItems(); i++) if (c.getItemText(i) == item) { c.setSelectedId(c.getItemId(i), juce::sendNotificationSync); return; } throw Failed(("\"" + what + "\" has no \"" + item + "\"").toStdString()); }); settle(); }
    void type(const juce::String& what, const juce::String& words, const juce::String& inside = {}) { on([&] { auto& t = need<juce::TextEditor>(what, inside); t.setText(words, juce::sendNotificationSync); if (t.onTextChange) t.onTextChange(); if (t.onReturnKey) t.onReturnKey(); }); settle(); }
    void drop(const juce::File& f) { on([&] { screen->filesDropped({ f.getFullPathName() }, 100, 100); }); settle(); }
    void settle() { on([] {}); on([] {}); }                     // whatever was put off until later is done as well
    void until(const char* what, std::function<bool()> f, int seconds = 45) { for (int i = 0; i < seconds * 20; i++) { if (on([&] { return f(); })) { settle(); return; } juce::Thread::sleep(50); } throw Failed(std::string("waited too long until ") + what); }
    void shot() { shots++; if (pictures == juce::File()) return; on([&] { const auto image = screen->createComponentSnapshot(screen->getLocalBounds(), true, 1); juce::FileOutputStream o(pictures.getChildFile(name.replaceCharacters(" ,:", "---") + "-" + juce::String(shots) + ".png")); o.setPosition(0); o.truncate(); juce::PNGImageFormat().writeImageToStream(image, o); }); }
    Song song() { return on([&] { return session->song(); }); }
    const Part part(const char* n) { const Song s = song(); for (auto& p : s.parts) if (p.name == n) return p; throw Failed(std::string("no part called ") + n); }
    void bring(const char* kind = "") { drop(delivery(room.getParentDirectory(), kind)); until("the song was opened", [&] { return session->hasSong() && !session->isBusy() && !find("Choose a folder"); }); shot(); made(); }
    void made() { until("the instruments were made", [&] { return !session->hearing() && session->making().isEmpty() && !session->song().toFind; }, 90); }
    int index(const char* n) { const Song s = song(); for (size_t i = 0; i < s.parts.size(); i++) if (s.parts[i].name == n) return (int) i; return -1; }
    static int stems(const Song& s) { return (int) std::count_if(s.parts.begin(), s.parts.end(), [](auto& p) { return p.stem() >= 0 && !p.from; }); }          // what was dropped, without what was made out of it
    static bool apart(const Song& s, const char* n) { for (auto& p : s.parts) if (p.name == n) return p.isRecording() && p.muted && std::any_of(s.parts.begin(), s.parts.end(), [&](auto& q) { return q.from == p.id && q.playsSounds() && q.notes->size() > 40; }); return false; }       // it became rows of its own
    int64_t late(const char* n) { const Part p = part(n); return p.sources[(size_t) p.stem()].shift; }
    void check() { on([&] { screen->compareWithOriginal(); }); settle(); until("the stems were compared", [&] { return !session->hearing(); }); }          // the panel that compares the stems with the original mix
};
struct ScreenTest { const char* name; std::function<void(Hands&)> run; };
std::vector<ScreenTest>& all() { static std::vector<ScreenTest> v; return v; }
struct AddTest { AddTest(const char* n, std::function<void(Hands&)> f) { all().push_back({ n, std::move(f) }); } };
#define JOIN2(a, b) a##b
#define JOIN(a, b) JOIN2(a, b)
#define TEST(name) static void JOIN(test_, __LINE__)(Hands&); static AddTest JOIN(add_, __LINE__)(name, JOIN(test_, __LINE__)); static void JOIN(test_, __LINE__)(Hands& h)

// ---------------------------------------------------------------- the tests

TEST("Dropped stems become a song that is played by instruments, all by itself") {
    h.open(); CHECK(h.sees("Drop your stems here") && h.sees("Choose files") && !h.sees("New song") && !h.sees("Play")); CHECK(!h.on([&] { return h.session->songBefore().isNotEmpty(); })); h.bring(); h.shot(); const Song s = h.song(), truth = madeUp(); CHECK_SAME(s.title, "Paper Lanterns"); CHECK(h.stems(s) == 4 && s.hasOriginal && s.originalIsWhole && s.rate == 48000); CHECK(std::abs(s.bpm() - 120) < .1 && s.timing.beats() == 4); CHECK(std::abs(s.timing.secondsOfBar(0) - .5) < .03); CHECK(!s.guessedSpeed && s.toFind == 0);                 // the note file says how fast it is, so nothing is guessed
    for (auto* n : { "Drums", "Bass" }) { const Part p = h.part(n); CHECK(p.playsSounds() && p.converted() && p.ownSound() && p.source().sound == p.ownSound()); CHECK(p.notes->size() > 40); } CHECK(h.apart(s, "Keys") && h.apart(s, "Guitar")); CHECK(h.part("Drums").notes->size() > truth.parts[0].notes->size() * .65 && h.part("Drums").notes->size() < truth.parts[0].notes->size() * 1.1);         // a hi-hat that always comes with another drum is part of that sound
    CHECK(h.part("Bass").notes->size() == truth.parts[1].notes->size());      // it came with its notes
    h.until("every instrument was built", [&] { return !h.session->desk().waiting(); }); for (auto& p : s.parts) if (!p.muted) CHECK(!h.on([&] { return h.session->desk().state(p.id).takes.empty(); })); CHECK(h.reads("played by an instrument made to resemble it")); CHECK(!h.sees("Compare with the original mix") && !h.sees("Turn the stems into instruments"));
    // the stems themselves, and the original mix, are one press away
    h.press("Hear the stems"); CHECK(h.on([&] { return h.session->desk().listening().stems; })); h.until("the stems were loaded", [&] { return !h.session->desk().waiting(); }); h.shot(); h.press("Hear the original mix"); CHECK(h.on([&] { return h.session->desk().listening().compare && !h.session->desk().listening().stems; })); h.press("Hear the original mix"); CHECK(!h.on([&] { return h.session->desk().listening().compare; }));
    // another instrument for all, for one, and back
    h.press("Closest to Suno"); CHECK_SAME(h.part("Bass").source().sound.c_str(), styles()[0].soundFor(Role::bass)); h.press("Like the stems"); CHECK_SAME(h.part("Bass").source().sound.c_str(), kOwnTone); h.choose("Bass sound", "The stem itself"); CHECK(h.part("Bass").isRecording()); h.choose("Bass sound", "Like the stem"); CHECK(h.part("Bass").playsSounds()); CHECK(h.part("Bass").sources.size() == 2);
    h.on([&] { h.screen->setSize(1280, 1500); }); h.press("More", "Bass"); h.shot(); h.on([&] { h.need<juce::Slider>("Bass, Echo").setValue(.4, juce::sendNotificationSync); h.need<juce::Slider>("Bass, Thickness").setValue(.5, juce::sendNotificationSync); h.need<juce::Slider>("Bass, Octave").setValue(1, juce::sendNotificationSync); }); CHECK(h.part("Bass").effects.echo == .4 && h.part("Bass").playing.knobs.thick == .5 && h.part("Bass").playing.knobs.octave == 1);
    h.close(); h.open(); h.goOn(); h.until("the song was opened again", [&] { return h.session->hasSong(); }); CHECK(h.song().parts.size() == s.parts.size() && !h.song().toFind); CHECK(h.part("Bass").effects.echo == .4 && h.part("Bass").own && *h.part("Bass").own == *std::find_if(s.parts.begin(), s.parts.end(), [](auto& p) { return p.name == "Bass"; })->own); h.until("every instrument was built again", [&] { return !h.session->desk().waiting(); }); for (auto& p : h.song().parts) CHECK(h.on([&] { return h.session->desk().state(p.id).message.empty(); }));
}

TEST("One song at a time: put away, gone on with, removed") {
    h.open(); h.shot(); h.bring("alone"); const Song s = h.song(); const auto folder = h.on([&] { return juce::File(text(textFrom(h.session->currentFolder()))); }); h.press("New song"); h.shot(); CHECK(!h.on([&] { return h.session->hasSong(); })); CHECK(h.sees("Drop your stems here") && !h.sees("Bass sound") && !h.sees("Save files")); CHECK(folder.getChildFile("project.json").existsAsFile());
    h.goOn(); h.settle(); CHECK(h.on([&] { return h.session->hasSong(); })); CHECK(h.song().parts == s.parts); CHECK(!h.sees("Drop your stems here") && h.sees("Bass sound"));
    // dropping the folder of an earlier song opens it, and stems dropped onto a song become the next one
    h.drop(delivery(h.room.getParentDirectory())); h.until("the next song was opened", [&] { return h.session->hasSong() && h.session->song().hasOriginal && !h.session->isBusy() && !h.find("Choose a folder"); }); CHECK(h.on([&] { return h.session->currentFolder(); }) != pathOf(folder)); CHECK(folder.getChildFile("project.json").existsAsFile()); h.made();
    h.press("Remove this song"); h.press("Press again to remove this song"); CHECK(!h.on([&] { return h.session->hasSong(); })); CHECK(h.sees("Drop your stems here")); CHECK(h.on([&] { return h.session->songBefore().isEmpty(); })); CHECK(folder.getChildFile("project.json").existsAsFile());
}

TEST("The whole band in one file waits in a row of its own, and every sound has a row with its name") {
    h.open(1280, 1500); h.bring("with band"); h.until("every instrument was built", [&] { return !h.session->desk().waiting(); }); const Part band = h.part("Instrumental"); CHECK(band.band && band.muted && band.isRecording()); CHECK(h.reads("is the whole song without the voices")); h.shot(); const Song s = h.song(); const auto on = [&](const char* n) { return h.on([&] { const Song& x = h.session->song(); for (auto& p : x.parts) if (p.name == n) return heard(x, p, h.session->desk().listening()); return false; }); }; CHECK(on("Bass") && !on("Instrumental"));
    h.press("Mute", "Instrumental"); CHECK(on("Instrumental") && !on("Bass") && !on("Drums")); h.shot(); h.press("Mute", "Instrumental"); CHECK(on("Bass") && !on("Instrumental"));
    h.press("More", "Drums"); h.shot(); { const auto rows = soundRows(h.part("Drums"), true); CHECK(rows.size() == h.part("Drums").kitSounds.size() && rows.size() >= 3 && rows.back().name.rfind("Kick", 0) == 0); for (auto& n : *h.part("Drums").notes) CHECK(soundRow(rows, n) >= 0); }
    h.press("More", "Synth 1"); h.shot();
}

TEST("Making instruments can be stopped, started again, and goes on after the program was closed") {
    h.open(); h.drop(delivery(h.room.getParentDirectory(), "alone")); h.until("it had begun", [&] { return h.session->hasSong() && h.session->making().isNotEmpty(); }); CHECK(h.reads("Turning the stems into instruments")); h.shot(); h.press("Stop"); CHECK(h.on([&] { return h.session->making().isEmpty(); })); CHECK(h.song().toFind == 0 && h.part("Keys").isRecording()); CHECK(h.sees("Turn the stems into instruments"));
    h.press("Turn the stems into instruments"); h.until("it had begun again", [&] { return h.session->making().isNotEmpty(); }); h.on([&] { h.session->editPart(h.session->song().parts[0].id, [](Part& p) { p.volume = -3; }); }); h.close(); h.open(); h.goOn(); h.until("the song was opened again", [&] { return h.session->hasSong(); }); CHECK(h.song().toFind & Song::findNotes); h.made(); CHECK(h.song().parts[0].volume == -3 && h.song().parts[0].playsSounds() && h.apart(h.song(), "Keys")); CHECK(!h.sees("Turn the stems into instruments"));
}

TEST("Comparing with the original mix: line up, hear and add what is missing") {
    h.open(); h.bring(); h.check(); h.until("the check was shown", [&] { return h.find("Line it up") != nullptr; }); h.shot(); CHECK(h.reads("Guitar is 13 ms late")); CHECK(h.sees("Add what is missing as a part"));
    h.press("Hear what is missing"); CHECK(h.on([&] { return h.session->desk().listening().missing; })); h.press("Hear what is missing"); CHECK(!h.on([&] { return h.session->desk().listening().missing; }));
    const int guitar = h.index("Guitar"); const Song before = h.song(); h.press("Line it up"); h.until("it was lined up", [&] { return h.session->song().parts[(size_t) guitar].sources[0].shift != 0 && !h.session->hearing(); }); CHECK(h.late("Guitar") == -610); { const Song after = h.song(); for (size_t i = 0; i < after.parts.size(); i++) if (after.parts[i].from == after.parts[(size_t) guitar].id && after.parts[i].notes) { const double by = after.timing.seconds((*after.parts[i].notes)[5].start) - before.timing.seconds((*before.parts[i].notes)[5].start); CHECK(std::abs(by + 610 / 48000.) < 1e-6); } }          // what was made out of it moves along
    h.until("it was checked again", [&] { return h.session->findingsFit(); }); h.shot(); CHECK(h.reads("The stems line up with the original mix.")); CHECK(!h.sees("Line it up"));
    h.press("Add what is missing as a part"); h.until("the part was added", [&] { return h.stems(h.session->song()) == 5 && !h.session->isBusy(); }); h.shot(); CHECK(h.song().parts.back().name == "Left out"); if (!h.sees("Check again")) h.check(); h.until("it was checked", [&] { return !h.session->hearing(); }); if (!h.on([&] { return h.session->findingsFit(); })) { h.press("Check again"); h.until("it was checked once more", [&] { return h.session->findingsFit(); }); } h.shot(); CHECK(h.on([&] { return h.session->findings()->missing < -80; }));
    h.press("Undo"); CHECK(h.stems(h.song()) == 4); h.press("Undo"); CHECK(h.late("Guitar") == 0); h.press("Redo"); CHECK(h.late("Guitar") == -610);
}

TEST("The original mix comes later") {
    h.open(); h.bring("alone"); CHECK(!h.song().hasOriginal); h.check(); CHECK(h.reads("Without the original mix, nobody can tell")); CHECK(h.sees("Choose the original mix") && !h.sees("Hear what is missing")); h.shot();
    const auto mix = h.room.getParentDirectory().getChildFile("Paper Lanterns.wav"); const auto dropIt = [&] { h.drop(mix); h.until("the file was looked at", [&] { return h.find("Add to this song") != nullptr; }); };
    dropIt(); h.shot(); CHECK(h.on([&] { return h.need<juce::ComboBox>("What is Paper Lanterns.wav").getText() == "The original mix" && h.need<juce::Button>("Add to this song").getToggleState() && !h.need<juce::Button>("Make a new song").getToggleState(); })); CHECK(h.reads("has no original mix yet"));
    h.press("Add to this song"); const auto compared = [&] { h.until("it was compared", [&] { return h.session->song().hasOriginal && !h.session->hearing() && h.session->findings() && h.session->findings()->compared && h.session->findingsFit(); }); CHECK(h.stems(h.song()) == 4 && h.song().originalIsWhole); CHECK(h.sees("Hear the original mix") && h.sees("Hear what is missing") && h.sees("Line it up") && !h.sees("Choose the original mix")); }; compared(); CHECK(h.reads("is now the original mix to compare with")); h.shot();
    // taken for a stem all the same, as version 0.3.0 did: the check notices, and one press puts it right
    while (h.song().hasOriginal) h.press("Undo"); dropIt(); h.choose("What is Paper Lanterns.wav", "Other"); h.press("Add to this song"); h.until("it was added", [&] { return h.stems(h.session->song()) == 5 && !h.session->isBusy(); }); h.made(); h.press("Check again"); h.until("it was noticed", [&] { return h.stems(h.session->song()) == 5 && !h.session->hearing() && h.session->findings() && h.session->findings()->whole; }); h.shot(); CHECK(h.reads("One of these stems is most likely the finished song itself.")); CHECK(h.reads("It sounds like the finished song, and plays on top of them")); h.press("Use it as the original mix"); compared(); h.shot(); h.press("Undo"); CHECK(h.stems(h.song()) == 5 && !h.song().hasOriginal);
    // the same from the settings of the part
    const juce::String name = text(h.song().parts.back().name); h.press("More", name); h.shot(); h.press("Use as the original mix", name); compared();
}

TEST("An original mix that cannot be used: the reason stays readable") {
    h.open(); h.bring("other rate"); CHECK(!h.song().hasOriginal && h.stems(h.song()) == 4); CHECK(h.reads("it has 44,100 samples a second")); h.shot(); h.check(); CHECK(h.reads("There is no original mix to compare with")); CHECK(h.sees("Choose the original mix")); h.shot(); h.close(); h.open(); h.goOn(); h.until("the song was opened again", [&] { return h.session->hasSong(); }); h.check(); h.until("they were checked", [&] { return h.session->findingsFit() && !h.session->hearing(); }); CHECK(h.reads("make the stems again from exactly this file"));
}

TEST("Correcting speed, bars and key by hand") {
    h.open(); h.bring(); h.press("Speed, bars and key"); h.shot(); const Song before = h.song(); h.press("Half"); CHECK(std::abs(h.song().bpm() - before.bpm() / 2) < .01); CHECK(h.song().seconds == before.seconds); h.press("Double"); CHECK(std::abs(h.song().bpm() - before.bpm()) < .01);
    h.type("Beats a minute", "121,5", "Speed, bars and key"); CHECK(std::abs(h.song().bpm() - 121.5) < 1e-9); h.press("Undo"); CHECK(h.song().timing == before.timing); h.choose("Beats in a bar", "3/4"); CHECK(h.song().timing.beats() == 3); h.press("Undo"); h.choose("Key", "F# minor"); CHECK(h.song().key.tonic == 6 && h.song().key.minor && !h.song().guessedKey);
    h.on([&] { h.session->seek(3.25); }); h.press("Bar 1 starts here"); CHECK(std::abs(h.song().timing.secondsOfBar(0) - 3.25) < 1e-6); h.press("Undo"); const double one = h.song().timing.secondsOfBar(0); h.press("Start each bar one beat later"); CHECK(std::abs(std::fmod(h.song().timing.secondsOfBar(1) - one, 2) - .5) < .02); h.press("Undo");
    h.on([&] { h.session->seek(24.6); }); h.press("A bar starts here"); { const Song s = h.song(); CHECK(std::abs(s.timing.secondsOfBar(s.nearestBar(24.6)) - 24.6) < 1e-6); } h.press("Click"); CHECK(h.on([&] { return h.session->desk().clicking(); })); h.press("Click"); if (h.sees("This is right")) h.press("This is right"); CHECK(!h.song().guessedSpeed && !h.song().guessedKey);
    h.press("Listen again"); h.until("it was heard again", [&] { return !h.session->hearing() && h.session->song().toFind == 0; }); CHECK(std::abs(h.song().bpm() - 120) < .1); h.shot();
}

TEST("Naming, adding, moving and joining sections") {
    h.open(); h.bring(); h.press("Sections"); h.shot(); const auto names = [&] { juce::String t; for (auto& x : h.song().sections) t << x.bar << " " << text(x.name) << ", "; return t; }; h.on([&] { h.session->edit([](Song& s) { s.sections = { { 0, "Intro" }, { 8, "Verse" } }; }); h.session->seek(h.session->song().timing.secondsOfBar(4) + .1); });
    h.press("Start a new section here"); CHECK_SAME(names(), "0 Intro, 4 New section, 8 Verse, "); h.on([&] { h.need<juce::ComboBox>("Name of this section").setText("Bridge of sighs", juce::sendNotificationSync); }); h.settle(); CHECK_SAME(names(), "0 Intro, 4 Bridge of sighs, 8 Verse, "); h.on([&] { h.session->seek(h.session->song().timing.secondsOfBar(6)); }); h.press("Move its start here"); CHECK_SAME(names(), "0 Intro, 6 Bridge of sighs, 8 Verse, "); h.shot();
    h.press("Join it to the one before"); CHECK_SAME(names(), "0 Intro, 8 Verse, "); CHECK(!h.song().guessedSections);
}

TEST("A part's settings: name, kind, colour, place in time, order, versions") {
    h.open(); h.bring(); const int at = h.index("Bass"), n = (int) h.song().parts.size(); CHECK(at > 0); const auto part = [&](int i) { return h.song().parts[(size_t) i]; }; h.press("More", "Bass"); h.shot(); h.type("Name of the part", "Grand piano", "Bass"); CHECK_SAME(part(at).name.c_str(), "Grand piano");
    h.on([&] { h.screen->setSize(1280, 1500); }); h.shot(); const juce::String row = "Grand piano"; h.choose("Kind of part", "Strings", row); CHECK(part(at).role == Role::strings); h.press("Move up", row); CHECK_SAME(part(at - 1).name.c_str(), "Grand piano"); h.press("Mute", row); CHECK(part(at - 1).muted); h.press("Mute", row); h.press("Solo", row); h.shot(); h.press("Solo", row);
    h.choose("Grand piano sound", "The stem itself", row); h.press("+1 ms", row); CHECK(part(at - 1).source().shift == 48); h.press("Back to its own place", row); CHECK(part(at - 1).source().shift == 0); h.press("Remove this part", row); CHECK((int) h.song().parts.size() == n - 1); h.press("Undo"); CHECK((int) h.song().parts.size() == n);
}

TEST("Another version of a part, chosen for one section") {
    h.open(); h.bring(); h.on([&] { h.session->edit([](Song& s) { s.sections = { { 0, "Intro" }, { 8, "Verse" } }; }); }); const auto file = h.room.getChildFile("bass other take.wav"); { Rendered r; r.left.assign(48000 * 34, .1); r.right.assign(48000 * 34, .1); const auto w = wav(r); file.replaceWithData(w.data(), w.size()); }
    h.drop(file); h.until("the file was looked at", [&] { return h.find("Add to this song") != nullptr; }); h.shot(); h.choose("What is bass other take.wav", "Version of Bass"); h.press("Add to this song"); h.until("it was added", [&] { return !h.session->isBusy() && !h.find("Add to this song"); }); CHECK(h.part("Bass").sources.size() == 3); CHECK(h.stems(h.song()) == 4); h.on([&] { h.screen->setSize(1280, 1500); }); h.press("More", "Bass"); h.shot();
}

TEST("Saving: the whole song, a section, any bars; and packing the project") {
    h.open(); h.bring(); h.on([&] { h.session->edit([](Song& s) { s.sections = { { 0, "Intro" }, { 8, "Verse" } }; }); }); const auto save = [&](const char* name) { const auto to = h.room.getChildFile(name); h.on([&] { Hands::every(*h.screen, [&](juce::Component& c) { if (auto* b = dynamic_cast<SaveBox*>(&c)) b->start(to); }); }); return to; }; const auto length = [&](const juce::File& zip, const char* path) { ZipReader z(pathOf(zip)); const auto at = h.room.getChildFile("out.wav"); for (auto& e : z.entries()) if (juce::String(e.name).endsWith(juce::String("/") + path)) { const auto d = z.read(e); at.replaceWithData(d.data(), d.size()); return readRecordingInfo(pathOf(at)).seconds(); } std::string all; for (auto& e : z.entries()) all += " " + e.name; throw Failed(std::string("the ZIP has no ") + path + ", only" + all); };
    h.press("Save files"); h.on([&] { h.need<juce::ToggleButton>("Each part on its own").setToggleState(true, juce::sendNotificationSync); }); h.shot(); auto zip = save("all.zip"); h.until("it was saved", [&] { return !h.session->isBusy(); }); CHECK(h.reads("Saved.")); const double whole = length(zip, "Paper Lanterns.wav"); CHECK(whole >= 34 && whole < 45); { ZipReader z(pathOf(zip)); juce::String t; for (auto& e : z.entries()) t << e.name << "\n"; CHECK(t.contains("Bass.wav") && t.contains(".mid") && t.contains(".txt")); }
    h.choose("How much of the song", "Verse, from 0:16 to 0:34"); zip = save("verse.zip"); h.until("it was saved", [&] { return !h.session->isBusy(); }); { const double l = length(zip, "Paper Lanterns Verse.wav"); std::printf("    the section lasts %.2f s\n", l); CHECK(l >= 17.4 && l < 24); } h.choose("How much of the song", juce::CharPointer_UTF8("Other bars\xe2\x80\xa6")); h.shot(); h.on([&] { h.need<juce::TextEditor>("From bar").setText("5", false); h.need<juce::TextEditor>("Up to and including bar").setText("60", false); }); save("no.zip"); CHECK(h.reads("There are no such bars. This song has bars 1 to 1")); CHECK(!h.room.getChildFile("no.zip").exists());
    h.on([&] { h.need<juce::TextEditor>("Up to and including bar").setText("6", false); }); zip = save("bars.zip"); h.until("it was saved", [&] { return !h.session->isBusy(); }); { const double l = length(zip, "Paper Lanterns bars 5 to 6.wav"); std::printf("    two bars last %.2f s\n", l); CHECK(l >= 4 && l < 10); } h.shot();
    h.press("Close", "Save files"); juce::String trouble = "?"; const auto pack = h.room.getChildFile("project.zip"); h.on([&] { h.session->pack(pack, [&](juce::String t) { trouble = t; }); }); h.until("it was packed", [&] { return !h.session->isBusy() && trouble != "?"; }); CHECK_SAME(trouble, ""); const Song before = h.song();
    h.close(); h.room = h.room.getChildFile("another computer"); h.room.createDirectory(); h.open(); h.drop(pack); h.until("it was opened", [&] { return h.session->hasSong() && !h.session->isBusy() && !h.find("Choose a folder"); }); const Song after = h.song(); CHECK_SAME(after.title.c_str(), before.title.c_str()); for (auto& p : after.parts) if (p.ownSound()) CHECK(h.on([&] { return AudioRecipe(recipeOf(h.session->song(), p, h.session->currentFolder())).kit.empty() || juce::File(text(textFrom(recipeOf(h.session->song(), p, h.session->currentFolder()).kit))).getNumberOfChildFiles(juce::File::findFiles) > 0; })); CHECK(after.parts == before.parts && after.timing == before.timing && after.sections == before.sections);
}

TEST("An empty part to write notes in, and small and dark windows") {
    h.open(560, 900); h.bring(); h.shot(); h.on([&] { h.screen->setSize(760, 900); }); h.shot(); h.press("Save files"); h.shot(); CHECK(h.sees("Pack the whole project")); h.press("Close", "Save files"); h.press("Sound output"); h.shot();
}

struct Tests : juce::JUCEApplication, juce::Thread {
    Tests() : Thread("script") {} const juce::String getApplicationName() override { return "screen_tests"; } const juce::String getApplicationVersion() override { return "1"; } bool moreThanOneInstanceAllowed() override { return true; }
    void initialise(const juce::String&) override { juce::LookAndFeel::setDefaultLookAndFeel(&look); startThread(); } void shutdown() override { stopThread(5000); juce::LookAndFeel::setDefaultLookAndFeel(nullptr); }
    void run() override {
        const auto words = getCommandLineParameterArray(); juce::String wanted; bool list = false; for (int i = 0; i < words.size(); i++) if (words[i] == "--pictures" && i + 1 < words.size()) { pictures = juce::File::getCurrentWorkingDirectory().getChildFile(words[++i]); pictures.createDirectory(); } else if (words[i] == "--list") list = true; else wanted = words[i].unquoted();
        const auto base = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("workbench-screen-" + juce::Uuid().toString()); int n = 0, ran = 0;
        for (auto& t : all()) {
            n++; if (list) { std::cout << n << " " << t.name << std::endl; continue; } if (wanted.isNotEmpty() && wanted != juce::String(n) && !juce::String(t.name).containsIgnoreCase(wanted)) continue; const int before = failures; const auto start = juce::Time::getMillisecondCounter(); std::cout << t.name << std::endl; ran++;
            Hands h; h.name = t.name; h.room = base.getChildFile(juce::String(n)); h.room.createDirectory(); try { t.run(h); } catch (const std::exception& e) { failures++; std::cout << "    FAILED: " << e.what() << std::endl; h.name = "FAILED " + h.name; h.shot(); } h.close(); std::cout << "    " << (failures == before ? "ok" : "NOT OK") << " (" << (juce::Time::getMillisecondCounter() - start) / 1000. << " s)" << std::endl;
        }
        base.deleteRecursively(); if (!list) std::cout << ran << " tests run, " << failures << " checks failed" << std::endl; juce::MessageManager::callAsync([this] { setApplicationReturnValue(failures ? 1 : 0); quit(); });
    }
    Look look;
};
}
START_JUCE_APPLICATION(Tests)
