#include "Session.h"

using namespace wb;

juce::String text(const std::string& s) { return juce::String::fromUTF8(s.data(), (int) s.size()); }
juce::String text(const char* s) { return juce::String::fromUTF8(s); }
std::string plain(const juce::String& s) { return s.toStdString(); }
fs::path pathOf(const juce::File& f) { return f == juce::File() ? fs::path() : pathFrom(plain(f.getFullPathName())); }
juce::File fileOf(const fs::path& p) { return p.empty() ? juce::File() : juce::File(text(textFrom(p))); }

Session::Session(const juce::File& songsFolder, const juce::File& builtIn, const juce::File& settingsAt)
    : settingsFile(settingsAt), library(pathOf(songsFolder), pathOf(builtIn), [](const fs::path& p) { return fileOf(p).moveToTrash(); }), player(std::make_unique<Desk>(studio)) {
    if (auto v = juce::JSON::parse(settingsFile); auto* o = v.getDynamicObject()) settings = o;
    player->mixerWillChange = [this] { card.close(); };
    card.stoppedByItself = [this](const juce::String& why) { player->pause(); say(why); listeners.call(&Listener::soundsChanged); };
    const SoundOutput::Choice kept { setting("outputType").toString(), setting("outputName").toString(), setting("outputType").toString() == "ASIO" };
    if (kept.name.isNotEmpty()) { const auto all = card.choices(); if (std::find(all.begin(), all.end(), kept) != all.end()) card.choose(kept); }
    player->setAsFinished((bool) setting("asFinished", false));
    startTimerHz(60);
}

Session::~Session() {
    *alive = false; stopTimer(); stopSaving(); if (worker.joinable()) worker.join();
    card.close(); saver.flush();
}

void Session::onScreen(std::function<void()> f) { juce::MessageManager::callAsync([f = std::move(f), a = alive] { if (*a) f(); }); }
void Session::inBackground(std::function<void()> work) { if (worker.joinable()) worker.join(); working = true; worker = std::thread([this, work = std::move(work)] { work(); onScreen([this] { working = false; }); }); }
void Session::say(const juce::String& s) { listeners.call(&Listener::said, s); }

// ---------------------------------------------------------------- the song

void Session::changed(bool partsToo) {
    player->update(song()); saver.changed(folder, song());
    if (partsToo) listeners.call(&Listener::songOpened); else listeners.call(&Listener::songChanged);
    listeners.call(&Listener::moved);
}
static bool sameParts(const Song& a, const Song& b) { if (a.parts.size() != b.parts.size() || a.hasOriginal != b.hasOriginal) return false; for (size_t i = 0; i < a.parts.size(); i++) if (a.parts[i].id != b.parts[i].id || a.parts[i].isRecording() != b.parts[i].isRecording()) return false; return true; }

bool Session::edit(const std::function<void(Song&)>& f, int gesture) { if (!hasSong()) return false; Song s = song(); f(s); const bool same = sameParts(s, song()); if (!history.change(std::move(s), gesture)) return false; changed(!same); return true; }
bool Session::editPart(int id, const std::function<void(Part&)>& f, int gesture) { return edit([&](Song& s) { if (auto* p = s.find(id)) f(*p); }, gesture); }
void Session::undo() { const Song before = song(); if (history.undo()) changed(!sameParts(before, song())); }
void Session::redo() { const Song before = song(); if (history.redo()) changed(!sameParts(before, song())); }

// ---------------------------------------------------------------- playing

bool Session::ensureSound() {
    const juce::String trouble = card.open(player->rate(), player->mixer()); if (trouble.isNotEmpty()) { say(trouble); return false; }
    player->setCardDelay(card.delay()); lastSound = juce::Time::getMillisecondCounterHiRes(); return true;
}
void Session::playOrPause() {
    if (!hasSong()) return;
    if (player->playing()) player->pause(); else if (ensureSound()) { say(card.isChecking() ? text("Checking the sound card\xe2\x80\x99s speed\xe2\x80\xa6") : juce::String()); wasChecking = card.isChecking(); player->play(); }
    listeners.call(&Listener::soundsChanged); listeners.call(&Listener::moved);
}
void Session::seek(double s) { if (!hasSong()) return; player->seek(s); listeners.call(&Listener::moved); }
void Session::previewNote(const Part& p, const Note& n) { if (!player->playing() && ensureSound()) { player->previewNote(p, n); lastSound = juce::Time::getMillisecondCounterHiRes(); } }
void Session::chooseOutput(const SoundOutput::Choice& c) { player->pause(); card.choose(c); keepSetting("outputType", c.type); keepSetting("outputName", c.name); listeners.call(&Listener::soundsChanged); }

void Session::timerCallback() {
    if (!hasSong()) return;
    player->tick(); const bool on = player->playing(); const double now = juce::Time::getMillisecondCounterHiRes();
    if (player->changes() != seen || on != wasPlaying) { seen = player->changes(); listeners.call(&Listener::soundsChanged); }
    if (on || wasPlaying) listeners.call(&Listener::moved);
    wasPlaying = on; if (on) lastSound = now;
    if (wasChecking && !card.isChecking()) { wasChecking = false; if (card.isOpen()) say({}); }
    // Sole use silences every other program, so the sound card is handed back a while after the music stops.
    if (!on && card.isOpen() && now - lastSound > 15000) card.close();
    if (const auto t = savedMessage(); t != lastSaved) { lastSaved = t; listeners.call(&Listener::songChanged); }
}

// ---------------------------------------------------------------- opening and keeping

void Session::keepSetting(const juce::String& name, const juce::var& v) { settings->setProperty(name, v); settingsFile.getParentDirectory().createDirectory(); settingsFile.replaceWithText(juce::JSON::toString(juce::var(settings.get()))); }
juce::String Session::savedMessage() const { const auto t = saver.trouble(); return t.empty() ? juce::String("Your changes are kept automatically.") : text(t); }

void Session::use(Opened o) {
    saver.flush(); history.start(o.song); folder = o.folder; seen = 0; player->open(song(), folder); keepSetting("lastSong", text(textFrom(folder)));
    listeners.call(&Listener::songOpened); listeners.call(&Listener::moved); juce::StringArray m; for (auto& t : o.messages) m.add(text(t)); say(m.joinIntoString(" "));
}

void Session::start() {
    const fs::path last = pathFrom(plain(setting("lastSong").toString())); std::error_code e;
    if (!last.empty() && fs::exists(last / "project.json", e)) { try { use(library.open(last)); return; } catch (const std::exception& x) { say(text(x.what())); } }
    const auto all = songs(); if (!all.empty()) open(all.front());
}

void Session::open(const Library::Entry& entry) {
    saver.flush();
    if (!entry.folder.empty()) { try { use(library.open(entry.folder)); } catch (const std::exception& x) { say(text(x.what())); listeners.call(&Listener::songOpened); } return; }
    if (working) return;
    say(text("Loading\xe2\x80\xa6")); inBackground([this, entry] { try { auto o = library.openBuiltIn(entry.builtIn); onScreen([this, o] { use(o); }); } catch (const std::exception& x) { const auto t = text(x.what()); onScreen([this, t] { say(t); listeners.call(&Listener::songOpened); }); } });
}

void Session::startAgainOrRemove() {
    if (!hasSong() || working) return;
    player->pause(); saver.flush();
    try {
        if (isBuiltIn()) { use(library.startAgain(song().builtIn, folder)); return; }
        const fs::path old = folder; player->open(Song {}, {}); studio.want({}); folder.clear(); library.remove(old); keepSetting("lastSong", {});
    } catch (const std::exception& x) { say(text(x.what())); }
    const auto all = songs(); if (!all.empty()) open(all.front()); else { history.start(Song {}); listeners.call(&Listener::songOpened); }
}

void Session::add(const Library::Request& q, Done done) {
    if (working) return;
    saver.flush();
    inBackground([this, q, done] { try { auto o = library.add(q); onScreen([this, o, done] { use(o); done({}); }); } catch (const std::exception& x) { const auto t = text(x.what()); onScreen([done, t] { done(t); }); } });
}

void Session::addRecordings(const juce::File& vocals, const juce::File& original, Done done) {
    if (working || !hasSong()) return;
    const Song now = song(); const auto at = folder; const auto v = pathOf(vocals), o = pathOf(original);
    inBackground([this, now, at, v, o, done] { try { auto s = library.addTo(at, now, v, o); onScreen([this, s, at, done] { if (at == folder) edit([&](Song& x) { x = s; }); done({}); }); } catch (const std::exception& x) { const auto t = text(x.what()); onScreen([done, t] { done(t); }); } });
}

juce::StringArray Session::fillMissing(const juce::Array<juce::File>& files) {
    juce::StringArray rest; std::vector<std::pair<int, fs::path>> found;
    for (auto& f : files) { const int m = hasSong() && !working ? Library::missingFor(song(), pathOf(f)) : -1; if (m < 0) rest.add(f.getFullPathName()); else found.push_back({ m, pathOf(f) }); }
    if (!found.empty()) {
        say(text("Adding the recording\xe2\x80\xa6")); const Song now = song(); const auto at = folder;
        inBackground([this, now, at, found] { try { Song s = now; for (auto& [m, f] : found) s = library.fill(at, s, m, f);
            // only what the recordings changed is taken over, so edits made meanwhile are kept
            onScreen([this, s, at, found] { if (at == folder) edit([&](Song& x) { x.rate = s.rate; x.seconds = std::max(x.seconds, s.seconds); for (auto& [m, f] : found) if (m == 0) x.original = s.original; else if (auto* p = x.find(m)) p->sources = s.find(m)->sources; }); say({}); }); } catch (const std::exception& x) { const auto t = text(x.what()); onScreen([this, t] { say(t); }); } });
    }
    return rest;
}

// ---------------------------------------------------------------- saving files

void Session::saveFiles(const SaveChoices& c, const juce::File& to, std::function<void(juce::String)> progress, std::function<void(juce::String, SaveReport)> done) {
    if (working || !hasSong()) return;
    player->pause(); listeners.call(&Listener::soundsChanged); saver.flush(); saving = std::make_shared<BuildControl>(); const auto control = saving; const Song now = song(); const auto at = folder, target = pathOf(to);
    inBackground([this, now, at, c, target, progress, done, control] {
        const auto finish = [&](const juce::String& t, const SaveReport& r) { onScreen([done, t, r] { done(t, r); }); };
        try { finish({}, wb::saveFiles(now, at, studio, c, target, [&](const std::string& s) { const auto t = text(s); onScreen([progress, t] { progress(t); }); }, control.get())); }
        catch (const BuildCancelled&) { finish("Not saved.", {}); }
        catch (const FileError& x) { finish(text(x.what()), {}); }
        catch (const std::exception& x) { finish(text("That didn\xe2\x80\x99t save: ") + text(x.what()), {}); }
    });
}
