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
    card.stoppedByItself = [this](const juce::String& why) { player->pause(); sayOfCard(why); listeners.call(&Listener::soundsChanged); };
    const SoundOutput::Choice kept { setting("outputType").toString(), setting("outputName").toString(), setting("outputType").toString() == "ASIO" };
    if (kept.name.isNotEmpty()) { const auto all = card.choices(); if (std::find(all.begin(), all.end(), kept) != all.end()) card.choose(kept); }
    player->setAsFinished((bool) setting("asFinished", false));
    startTimerHz(60);
}

Session::~Session() {
    *alive = false; stopTimer(); stopWork(); stopHearing(); if (worker.joinable()) worker.join();
    card.close(); saver.flush();
}

void Session::onScreen(std::function<void()> f) { juce::MessageManager::callAsync([f = std::move(f), a = alive] { if (*a) f(); }); }
void Session::inBackground(std::function<void()> work) { if (worker.joinable()) worker.join(); working = true; worker = std::thread([this, work = std::move(work)] { work(); onScreen([this] { working = false; }); }); }
void Session::say(const juce::String& s) { shownMessage = s; ofCard = false; listeners.call(&Listener::said, s); }
// A message about the sound card covers the one that was there, which comes back once the card is all right.
void Session::sayOfCard(const juce::String& s) {
    if (s.isEmpty()) { if (!ofCard) return; ofCard = false; shownMessage = underneath; } else { if (!ofCard) underneath = shownMessage; ofCard = true; shownMessage = s; }
    listeners.call(&Listener::said, shownMessage);
}

// ---------------------------------------------------------------- the song

void Session::changed(bool partsToo) {
    player->update(song()); saver.changed(folder, song()); tooLoud = 0;
    if (partsToo) listeners.call(&Listener::songOpened); else listeners.call(&Listener::songChanged);
    listeners.call(&Listener::moved);
}
// Do the rows on the screen still fit? Anything that changes what a row is made of builds it anew.
static bool sameParts(const Song& a, const Song& b) {
    if (a.parts.size() != b.parts.size() || a.hasOriginal != b.hasOriginal || a.hasStems() != b.hasStems()) return false;
    for (size_t i = 0; i < a.parts.size(); i++) { const auto &p = a.parts[i], &q = b.parts[i]; if (p.id != q.id || p.role != q.role || p.isRecording() != q.isRecording() || isOwn(p.source().sound) != isOwn(q.source().sound) || !p.ownSound() != !q.ownSound() || p.sources.size() != q.sources.size() || !p.notes != !q.notes) return false; }
    return true;
}

bool Session::edit(const std::function<void(Song&)>& f, int gesture) { if (!hasSong()) return false; Song s = song(); f(s); const bool same = sameParts(s, song()); if (!history.change(std::move(s), gesture)) return false; changed(!same); return true; }
bool Session::editPart(int id, const std::function<void(Part&)>& f, int gesture) { return edit([&](Song& s) { if (auto* p = s.find(id)) f(*p); }, gesture); }
void Session::changeSpeed(const Timing& t, int gesture) { edit([&](Song& s) { if (s.hasRecordings()) s.moveBars(t); else s.setSpeed(t); s.guessedSpeed = false; s.toFind &= ~Song::findSpeed; }, gesture); }
void Session::moveBars(const Timing& t, int gesture) { edit([&](Song& s) { s.moveBars(t); s.guessedSpeed = false; s.toFind &= ~Song::findSpeed; }, gesture); }
void Session::undo() { const Song before = song(); if (history.undo()) changed(!sameParts(before, song())); }
void Session::redo() { const Song before = song(); if (history.redo()) changed(!sameParts(before, song())); }

// ---------------------------------------------------------------- playing

bool Session::ensureSound() {
    const juce::String trouble = card.open(player->rate(), player->mixer()); if (trouble.isNotEmpty()) { sayOfCard(trouble); return false; }
    player->setCardDelay(card.delay()); lastSound = juce::Time::getMillisecondCounterHiRes(); return true;
}
void Session::playOrPause() {
    if (!hasSong()) return;
    if (player->playing()) player->pause(); else if (ensureSound()) { sayOfCard(card.isChecking() ? text("Checking the sound card\xe2\x80\x99s speed\xe2\x80\xa6") : juce::String()); wasChecking = card.isChecking(); player->play(); }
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
    if (const float p = player->mixer().takePeak(); on && p > 1.0005f && p > tooLoud * 1.02f && !player->listening().missing && !player->listening().compare) { tooLoud = p; listeners.call(&Listener::soundsChanged); }
    // new instruments together may reach higher than a sound card can play: then the whole song is turned down by as much, once
    if (settling) if (const double p = player->takePeak(); p > 0) { settling = false; if (p > .98) { const double by = std::ceil(20 * std::log10(p / .97) * 10) / 10; history.revise([&](Song& s) { s.volume = clampTo(s.volume - by, -24, 24); }); changed(false); tooLoud = 0; } }
    if (song().toFind && !hearingFor && !hearFailed && !working) { if (song().toFind & Song::findNotes) make(); else hear(song().toFind); }
    wasPlaying = on; if (on) lastSound = now;
    if (wasChecking && !card.isChecking()) { wasChecking = false; if (card.isOpen()) sayOfCard({}); }
    // Sole use silences every other program, so the sound card is handed back a while after the music stops.
    if (!on && card.isOpen() && now - lastSound > 15000) card.close();
    if (const auto t = savedMessage(); t != lastSaved) { lastSaved = t; listeners.call(&Listener::songChanged); }
}

// ---------------------------------------------------------------- opening and keeping

void Session::keepSetting(const juce::String& name, const juce::var& v) { settings->setProperty(name, v); settingsFile.getParentDirectory().createDirectory(); settingsFile.replaceWithText(juce::JSON::toString(juce::var(settings.get()))); }
juce::String Session::savedMessage() const { const auto t = saver.trouble(); return t.empty() ? juce::String("Your changes are kept automatically.") : text(t); }

void Session::use(Opened o) {
    stopHearing(); found.reset(); hearFailed = false; tooLoud = 0; settling = false; saver.flush(); history.start(o.song); folder = o.folder; seen = 0; player->open(song(), folder); player->setAsFinished((bool) setting("asFinished", false) && song().finish); keepSetting("lastSong", text(textFrom(folder)));
    listeners.call(&Listener::songOpened); listeners.call(&Listener::moved); juce::StringArray m; for (auto& t : o.messages) m.add(text(t)); arrival = m.joinIntoString("\n"); say(arrival);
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
    player->pause(); stopHearing(); saver.flush();
    try {
        if (isBuiltIn()) { use(library.startAgain(song().builtIn, folder)); return; }
        const fs::path old = folder; player->open(Song {}, {}); studio.want({}); folder.clear(); library.remove(old); keepSetting("lastSong", {});
    } catch (const std::exception& x) { say(text(x.what())); }
    const auto all = songs(); if (!all.empty()) open(all.front()); else { history.start(Song {}); listeners.call(&Listener::songOpened); }
}

// The answer is held by a pointer, because it can list hundreds of files.
void Session::lookAt(const juce::StringArray& files, std::function<void(std::shared_ptr<Delivery>, juce::String)> done) {
    if (working) { done({}, "Another job is still running. Try again in a moment."); return; }
    std::vector<fs::path> all; for (auto& f : files) all.push_back(pathOf(juce::File(f)));
    inBackground([this, all, done] { try { auto d = std::make_shared<Delivery>(wb::lookAt(all)); onScreen([d, done] { done(d, {}); }); } catch (const std::exception& x) { const auto t = text(x.what()); onScreen([done, t] { done({}, t); }); } });
}

void Session::bringIn(std::shared_ptr<Delivery> d, const juce::String& title, bool here, Progress progress, Done done) {
    if (working) return; saver.flush(); job = std::make_shared<BuildControl>(); const auto control = job; const Song now = song(); const auto at = folder; const auto name = plain(title);
    inBackground([this, d, name, here, now, at, control, progress, done] {
        const Say say = [&](const std::string& s) { const auto t = text(s); onScreen([progress, t] { if (progress) progress(t); }); };
        try {
            if (here) { const auto a = importInto(at, now, *d, say, control.get()); onScreen([this, a, at, done] { added(a, at, done); }); }
            else { const auto o = importSong(library, *d, name, say, control.get()); onScreen([this, o, done] { use(o); done({}); }); }
        } catch (const BuildCancelled&) { onScreen([done] { done("Stopped. Nothing was added."); }); }
        catch (const std::exception& x) { const auto t = text(x.what()); onScreen([done, t] { done(t); }); }
    });
}
// Edits made while files were being copied are kept: only what came in is taken over.
void Session::added(const Added& a, const fs::path& at, const Done& done) {
    if (at != folder) { done({}); return; } stopHearing();
    edit([&](Song& s) {
        for (auto& p : a.song.parts) if (auto* q = s.find(p.id)) { if (p.sources.size() > q->sources.size()) { q->sources = p.sources; q->chosen = p.chosen; q->picks = p.picks; } if (p.muted && !q->muted && q->playsSounds()) q->muted = true; } else s.parts.push_back(p);
        if (a.song.hasOriginal) { s.original = a.song.original; s.originalIsWhole = a.song.originalIsWhole; s.matchOriginal = a.song.matchOriginal; } s.hasOriginal = a.song.hasOriginal; s.originalLeftOut = a.song.originalLeftOut; s.dropDouble(); s.rate = a.song.rate; s.seconds = std::max(s.seconds, a.song.seconds); s.toFind |= a.song.toFind;
    });
    hearFailed = false; juce::StringArray m; for (auto& t : a.messages) m.add(text(t)); arrival = m.joinIntoString("\n"); say(arrival); done({});
}
void Session::addVersion(int part, const juce::File& file, Done done) {
    if (working || !hasSong()) { done("Another job is still running. Try again in a moment."); return; }
    job = std::make_shared<BuildControl>(); const auto control = job; const Song now = song(); const auto at = folder; const auto f = pathOf(file);
    inBackground([this, now, at, f, part, control, done] { try { const auto a = importVersion(at, now, part, f, control.get()); onScreen([this, a, at, done] { added(a, at, done); }); } catch (const BuildCancelled&) { onScreen([done] { done({}); }); } catch (const std::exception& x) { const auto t = text(x.what()); onScreen([done, t] { done(t); }); } });
}
void Session::addOriginal(const juce::File& f, Done done) {
    lookAt({ f.getFullPathName() }, [this, done](std::shared_ptr<Delivery> d, juce::String trouble) {
        if (!d) { done(trouble); return; } if (!d->whole.empty() || d->items.size() != 1 || !d->hasSound()) { done("Please choose one WAV or FLAC file: the finished song."); return; } if (!hasSong()) return;
        d->items[0].known.what = What::whole; bringIn(d, {}, true, [this](juce::String t) { say(t); }, done); });
}
void Session::useAsOriginal(int part) { edit([part](Song& s) { s.useAsOriginal(part); }); hearFailed = false; }
void Session::addLeftOut(Done done) {
    if (working || !hasSong()) { done("Another job is still running. Try again in a moment."); return; }
    job = std::make_shared<BuildControl>(); const auto control = job; const Song now = song(); const auto at = folder;
    inBackground([this, now, at, control, done] { try { const auto a = wb::addLeftOut(at, now, studio, control.get()); onScreen([this, a, at, done] { added(a, at, done); }); } catch (const BuildCancelled&) { onScreen([done] { done({}); }); } catch (const std::exception& x) { const auto t = text(x.what()); onScreen([done, t] { done(t); }); } });
}
void Session::pack(const juce::File& zip, Done done) {
    if (working || !hasSong()) return; saver.flush(); job = std::make_shared<BuildControl>(); const auto control = job; const Song now = song(); const auto at = folder; const auto to = pathOf(zip);
    inBackground([this, now, at, to, control, done] { try { packProject(now, at, to, control.get()); onScreen([done] { done({}); }); } catch (const BuildCancelled&) { onScreen([done] { done("Not saved."); }); } catch (const std::exception& x) { const auto t = text(x.what()); onScreen([done, t] { done(t); }); } });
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

// ---------------------------------------------------------------- listening to the stems

std::vector<Source> Session::stemsNow() const { std::vector<Source> v; if (!hasSong()) return v; for (auto& p : song().parts) if (countsAsStem(p)) v.push_back(asStem(p).source()); if (song().hasOriginal) { v.push_back({}); v.push_back(song().original); } for (auto& q : v) q.label.clear(); return v; }
void Session::stopHearing() { if (earControl) earControl->cancelled = true; if (ear.joinable()) ear.join(); earControl = {}; hearingFor = 0; makingNow.clear(); }

void Session::hear(int find) {
    if (!hasSong()) return; stopHearing(); const Song now = song(); const auto at = folder; const auto stems = stemsNow(); hearingFor = find; earControl = std::make_shared<BuildControl>(); const auto control = earControl;
    ear = std::thread([this, now, at, find, control, stems] {
        std::optional<Findings> f; juce::String trouble;
        try {
            EarTask t; t.rate = now.soundRate().perSecond; t.seconds = now.seconds; t.find = find; t.timing = now.timing; const bool any = now.hasStems(); std::vector<Note> drums;
            for (auto& p : now.parts) { if (p.isDrums() && p.notes) drums.insert(drums.end(), p.notes->begin(), p.notes->end()); if (any ? !p.isRecording() && !countsAsStem(p) : !p.isRecording()) continue; const Part q = asStem(p); const auto r = recipeOf(now, q, at); const auto s = studio.waitFor(r, control.get()); if (!s.audio) continue; EarStem e; e.part = p.id; e.role = p.role; e.counts = countsAsStem(p) || !any; e.name = p.name; e.audio = s.audio; e.shift = q.source().shift; try { const auto i = readRecordingInfo(r.file); if (i.stamp >= 0) e.fileStart = (double) i.stamp / i.rate; } catch (const std::exception&) {} t.stems.push_back(std::move(e)); }
            if (now.hasOriginal && now.originalIsWhole && (find & Song::findPlaces)) if (const auto s = studio.waitFor(recipeOfOriginal(now, at), control.get()); s.audio) t.original = s.audio;
            if (!drums.empty()) t.drums = makeNotes(drums); if (t.stems.empty()) throw FileError("There is no recording to listen to."); f = listen(t, control.get());
        } catch (const BuildCancelled&) { return; } catch (const std::exception& x) { trouble = text(x.what()); }
        onScreen([this, f, trouble, control, stems] { if (control != earControl) return; hearingFor = 0; if (!f) { hearFailed = true; say(trouble); listeners.call(&Listener::songChanged); return; } if (f->found & Song::findPlaces) { found = *f; foundFor = stems; timesFound++; } heardAll(*f); });
    });
    listeners.call(&Listener::songChanged);
}
bool Session::canMakeInstruments() const { return hasSong() && !(song().toFind & Song::findNotes) && std::any_of(song().parts.begin(), song().parts.end(), [this](auto& p) { return canConvert(song(), p); }); }
void Session::makeInstruments() { if (!hasSong()) return; hearFailed = false; if (hearingFor && !(hearingFor & Song::findNotes)) stopHearing(); history.revise([](Song& s) { s.toFind |= Song::findNotes; }); changed(false); }
void Session::stopMaking() { if (!(hearingFor & Song::findNotes)) return; stopHearing(); history.revise([](Song& s) { s.toFind = 0; }); changed(false); say("Stopped. The stems play as they are."); }
void Session::make() {
    stopHearing(); const Song now = song(); const auto at = folder; hearingFor = now.toFind; makingNow = text("Getting ready\xe2\x80\xa6"); earControl = std::make_shared<BuildControl>(); const auto control = earControl;
    ear = std::thread([this, now, at, control] {
        std::optional<Conversion> c; juce::String trouble; const Say say = [&](const std::string& s) { const auto t = text(s); onScreen([this, t, control] { if (control == earControl) { makingNow = t; listeners.call(&Listener::soundsChanged); } }); };
        try { c = convert(at, now, {}, say, control.get()); } catch (const BuildCancelled&) { return; } catch (const std::exception& x) { trouble = text(x.what()); }
        onScreen([this, c, trouble, control, now] {
            if (control != earControl) return; hearingFor = 0; makingNow.clear(); if (!c) { hearFailed = true; Session::say("The stems could not be turned into instruments: " + trouble); listeners.call(&Listener::songChanged); return; }
            history.revise([&](Song& s) { takeIn(s, now, *c); }); changed(true); if (!c->parts && c->messages.empty()) return; if (c->parts) { settling = true; player->askPeak(); } juce::StringArray m; if (arrival.isNotEmpty() && (ofCard ? underneath : shownMessage) == arrival) m.add(arrival); arrival.clear(); for (auto& t : c->messages) m.add(text(t)); Session::say(m.joinIntoString("\n"));
        });
    });
    listeners.call(&Listener::songChanged);
}
void Session::heardAll(const Findings& f) {
    const auto t = text(describe([&] { Song s = song(); takeIn(s, f); return s; }(), f)); history.revise([&](Song& s) { takeIn(s, f); }); changed(false); if (t.isEmpty()) return;
    // what was told about the files that came in stays, such as why one of them was left out
    const bool both = arrival.isNotEmpty() && (ofCard ? underneath : shownMessage) == arrival; const auto all = both ? arrival + "\n" + t : t; arrival.clear(); say(all);
}

// ---------------------------------------------------------------- saving files

void Session::saveFiles(const SaveChoices& c, const juce::File& to, std::function<void(juce::String)> progress, std::function<void(juce::String, SaveReport)> done) {
    if (working || !hasSong()) return;
    player->pause(); listeners.call(&Listener::soundsChanged); saver.flush(); job = std::make_shared<BuildControl>(); const auto control = job; const Song now = song(); const auto at = folder, target = pathOf(to);
    inBackground([this, now, at, c, target, progress, done, control] {
        const auto finish = [&](const juce::String& t, const SaveReport& r) { onScreen([done, t, r] { done(t, r); }); };
        try { finish({}, wb::saveFiles(now, at, studio, c, target, [&](const std::string& s) { const auto t = text(s); onScreen([progress, t] { progress(t); }); }, control.get())); }
        catch (const BuildCancelled&) { finish("Not saved.", {}); }
        catch (const FileError& x) { finish(text(x.what()), {}); }
        catch (const std::exception& x) { finish(text("That didn\xe2\x80\x99t save: ") + text(x.what()), {}); }
    });
}
