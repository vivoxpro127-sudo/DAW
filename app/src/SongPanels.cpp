#include "SongPanels.h"

using namespace wb;

static juce::String whole(double v) { return juce::String((juce::int64) std::llround(v)); }
static juce::String number(double v, int digits) { auto s = juce::String(v, digits); if (s.containsChar('.')) s = s.trimCharactersAtEnd("0").trimCharactersAtEnd("."); return s; }

// ---------------------------------------------------------------- speed, bars and key

static const std::pair<int, int> kMeters[] = { { 4, 4 }, { 3, 4 }, { 2, 4 }, { 5, 4 }, { 6, 4 }, { 7, 4 }, { 6, 8 }, { 9, 8 }, { 12, 8 }, { 5, 8 }, { 7, 8 } };

SpeedPanel::SpeedPanel(Session& s) : SongPanel(s), about({}, lettering(14), true), tapNote({}, lettering(14), true) {
    for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &speedLabel, &speed, &unit, &half, &twice, &tap, &meterLabel, &meter, &keyLabel, &key, &click, &hereLabel, &first, &bar, &later, &steady, &listen, &right, &tapNote }) addAndMakeVisible(c);
    setTitle("Speed, bars and key"); for (auto* b : { &half, &twice, &tap, &click, &first, &bar, &later, &steady, &listen, &right }) b->textSize = 14; unit.place = tapNote.place = juce::Justification::centredLeft;
    prepareText(speed, "Beats a minute"); speed.onReturnKey = speed.onFocusLost = [this] { typed(); }; speed.onEscapeKey = [this] { refresh(); if (auto* p = getParentComponent()) p->grabKeyboardFocus(); };
    for (int i = 0; i < (int) std::size(kMeters); i++) meter.addItem(juce::String(kMeters[i].first) + "/" + juce::String(kMeters[i].second), i + 1); meter.setTitle("Beats in a bar"); meter.setTooltip("How the beats are grouped into bars. The beats themselves stay where they are."); meter.onChange = [this] { const int i = meter.getSelectedId() - 1; if (i >= 0) session.moveBars(session.song().timing.withMeter(kMeters[i].first, kMeters[i].second)); };
    key.addItem("Not known", 1); for (int k = 0; k < 24; k++) key.addItem(text(Key { k % 12, k >= 12 }.name()), k + 2); key.setTitle("Key"); key.setTooltip("For your information, and for finding notes later on. It does not change the sound."); key.onChange = [this] { const int k = key.getSelectedId() - 2; session.edit([k](Song& x) { x.key = k < 0 ? Key {} : Key { k % 12, k >= 12 }; x.guessedKey = false; x.toFind &= ~Song::findKey; }); };
    for (auto* c : { &meter, &key }) c->setHasFocusOutline(true);
    half.setTooltip("Counts half as many beats"); twice.setTooltip("Counts twice as many beats"); half.onClick = [this] { session.changeSpeed(session.song().timing.withSpeedTimes(.5)); }; twice.onClick = [this] { session.changeSpeed(session.song().timing.withSpeedTimes(2)); };
    tap.setTooltip("Press in time with the music while it plays, at least eight times. The T key does the same."); tap.onClick = [this] { tapped(); };
    click.setTooltip("Plays a click on every beat, higher on the first beat of each bar, to check the speed by ear. It is never saved."); click.onClick = [this] { session.desk().setClick(!session.desk().clicking()); refresh(); };
    first.setTooltip("Pause or press while playing, exactly where the first bar should start"); first.onClick = [this] { session.moveBars(session.song().timing.withBarOneAt(session.desk().position())); };
    bar.setTooltip("Moves the nearest bar line to the place where the song is now. In a steady song the speed is worked out anew, so this is most exact near the end of the song."); bar.onClick = [this] { const Song& x = session.song(); const double at = session.desk().position(); session.moveBars(x.timing.withBarAt(x.nearestBar(at), at)); };
    later.setTooltip("For when the count starts on the wrong beat. Press again until the high click falls on beat one."); later.onClick = [this] { const auto& t = session.song().timing; session.moveBars(t.withBarsMoved(Timing::beatSteps(t.beats(), t.unit()))); };
    steady.setTooltip("Makes every bar the same length"); steady.onClick = [this] { const auto& t = session.song().timing; session.moveBars(t.withBpm(roundHalfUp(t.bpm() * 100) / 100)); };
    listen.setTooltip("Works out the speed, bars and key from the sound once more. Your corrections to them are replaced. Undo brings them back."); listen.onClick = [this] { session.edit([](Song& x) { x.toFind |= Song::findSpeed | Song::findKey; }); session.hear(Song::findSpeed | Song::findKey); };
    right.setTooltip("Takes away the note that these were worked out by the program"); right.onClick = [this] { session.edit([](Song& x) { x.guessedSpeed = x.guessedKey = false; }); }; refresh();
}
void SpeedPanel::refresh() {
    if (!session.hasSong()) return; const Song& s = session.song(); const auto& t = s.timing; const bool recordings = s.hasRecordings(), busy = session.hearing() & (Song::findSpeed | Song::findKey);
    juce::String a = busy ? text("Listening to the stems\xe2\x80\xa6 You can play the song meanwhile.") : s.guessedSpeed || s.guessedKey ? juce::String("Worked out from the sound, so please check: switch on the click and play the song.") : juce::String();
    if (!busy) a << (a.isEmpty() ? "" : " ") << (recordings ? "Changes here only move the bar lines. What you hear stays the same." : "This song has no recordings, so changing the speed makes it play faster or slower."); about.set(a);
    if (!speed.hasKeyboardFocus(true)) speed.setText((t.steady() ? "" : "about ") + number(t.steady() ? t.feltSpeed() : t.bpm() * 4 / Timing::beatSteps(t.beats(), t.unit()), t.steady() ? 3 : 1), juce::dontSendNotification);
    int m = 0; for (int i = 0; i < (int) std::size(kMeters); i++) if (kMeters[i].first == t.beats() && kMeters[i].second == t.unit()) m = i + 1; if (m) meter.setSelectedId(m, juce::dontSendNotification); else meter.setText(juce::String(t.beats()) + "/" + juce::String(t.unit()), juce::dontSendNotification);
    key.setSelectedId(s.key.known() ? s.key.tonic + (s.key.minor ? 12 : 0) + 2 : 1, juce::dontSendNotification); click.setToggleState(session.desk().clicking(), juce::dontSendNotification);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &hereLabel, &first, &bar, &later, &listen }) c->setVisible(recordings); steady.setVisible(recordings && !t.steady()); right.setVisible(s.guessedSpeed || s.guessedKey); listen.setEnabled(!session.hearing()); if (getWidth() > 0) resized(); if (onHeight) onHeight();
}
void SpeedPanel::typed() {
    const auto& t = session.song().timing; const double v = speed.getText().retainCharacters("0123456789.,").replaceCharacter(',', '.').getDoubleValue(); const double now = t.steady() ? t.feltSpeed() : 0;
    if (v >= 20 && v <= 400 && std::abs(v - now) > .0005 && !(speed.getText().startsWith("about"))) session.changeSpeed(t.withBpm(v * Timing::beatSteps(t.beats(), t.unit()) / 4)); refresh();
}
bool SpeedPanel::tapped() {
    const double now = juce::Time::getMillisecondCounterHiRes() / 1000; if (now - lastTap > 2.5) { taps.clear(); gesture = session.newGesture(); } lastTap = now; taps.push_back(now); const auto n = (double) taps.size(); if (n < 3) { tapNote.set(text("Keep going\xe2\x80\xa6")); return true; }
    double sx = 0, sy = 0, sxy = 0, sxx = 0; for (size_t i = 0; i < taps.size(); i++) { const double x = (double) i, y = taps[i] - taps[0]; sx += x; sy += y; sxy += x * y; sxx += x * x; } const double each = (n * sxy - sx * sy) / (n * sxx - sx * sx); if (each <= 0) return true; const double v = 60 / each;
    tapNote.set(taps.size() < 8 ? whole(v) + text(", keep going\xe2\x80\xa6") : "Tapped: " + juce::String(v, 1)); const auto& t = session.song().timing; if (taps.size() >= 8 && v > 20 && v < 400) session.changeSpeed(t.withBpm(roundHalfUp(v * 2) / 2 * Timing::beatSteps(t.beats(), t.unit()) / 4), gesture); return true;
}
void SpeedPanel::layOut(Flow& f) {
    f.words(about, 10); f.add(speedLabel, speed, 96); f.add(unit, widthOf(unit.font, unit.words) + 6); f.add(half); f.add(twice); f.add(tap); f.add(tapNote, 150); f.line(); f.add(meterLabel, meter, 84); f.add(keyLabel, key, 130); f.add(click); f.add(right); f.line();
    if (first.isVisible()) { f.add(hereLabel, first, first.naturalWidth()); f.add(bar); f.add(later); f.add(steady); f.add(listen); }
}

// ---------------------------------------------------------------- sections

SectionsPanel::SectionsPanel(Session& s) : SongPanel(s), about({}, lettering(14), true) {
    setTitle("Sections"); for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &nameLabel, &name, &bars, &fresh, &move, &remove, &listen, &right }) addAndMakeVisible(c); for (auto* b : { &fresh, &move, &remove, &listen, &right }) b->textSize = 14; bars.place = juce::Justification::centredLeft;
    name.setEditableText(true); int id = 1; for (auto* n : { "Intro", "Verse", "Pre-chorus", "Chorus", "Post-chorus", "Bridge", "Break", "Build", "Drop", "Solo", "Outro" }) name.addItem(n, id++); name.setTitle("Name of this section"); name.setHasFocusOutline(true); name.setTooltip("Choose a name or type your own");
    name.onChange = [this] { const auto n = plain(name.getText().trim()); if (!n.empty()) change([n](auto& v, int here, int) { v[(size_t) here].name = n; }); };
    fresh.setTooltip("At the bar line nearest to where the song is now"); fresh.onClick = [this] { change([this](auto& v, int, int b) { for (auto& x : v) if (x.bar == b) { session.say("A section already starts at bar " + juce::String(b + 1) + "."); return; } v.push_back({ b, "New section" }); }); };
    move.setTooltip("The section you are in will start at the bar line nearest to where the song is now"); move.onClick = [this] { change([](auto& v, int here, int b) { if (here > 0 && b > v[(size_t) here - 1].bar && (here + 1 >= (int) v.size() || b < v[(size_t) here + 1].bar)) v[(size_t) here].bar = b; }); };
    remove.onClick = [this] { change([](auto& v, int here, int) { if (here > 0) v.erase(v.begin() + here); }); };
    listen.setTooltip("Works out the sections from the sound once more. Yours are replaced. Undo brings them back."); listen.onClick = [this] { session.edit([](Song& x) { x.toFind |= Song::findSections; }); session.hear(Song::findSections); };
    right.setTooltip("Takes away the note that these were worked out by the program"); right.onClick = [this] { session.edit([](Song& x) { x.guessedSections = false; }); }; refresh();
}
// The first change to a song without sections of its own keeps the ones that were shown, every eight bars.
void SectionsPanel::change(std::function<void(std::vector<Section>&, int, int)> f) {
    const double at = session.desk().position(); session.edit([&](Song& s) { auto v = s.shownSections(); const int here = s.sectionAt(at), b = s.nearestBar(at); f(v, here, b); std::stable_sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.bar < y.bar; }); if (v != s.shownSections()) { s.sections = v; s.guessedSections = false; s.toFind &= ~Song::findSections; } });
}
void SectionsPanel::refresh() {
    if (!session.hasSong()) return; const Song& s = session.song(); about.set(text(session.hearing() & Song::findSections ? "Listening to the stems\xe2\x80\xa6" : s.sections.empty() ? "This song has no sections yet, so it is shown in stretches of eight bars. Play it, and press a button where something changes." : s.guessedSections ? "Worked out from the sound: where they begin is usually right, but the names are guesses. Play the song and correct them." : "Jump to a section above, or play the song, and change the section you are in."));
    right.setVisible(s.guessedSections); listen.setVisible(s.hasStems()); listen.setEnabled(!session.hearing()); shown = -1; moved(); if (getWidth() > 0) resized(); if (onHeight) onHeight();
}
void SectionsPanel::moved() {
    if (!session.hasSong()) return; const Song& s = session.song(); const auto all = s.shownSections(); const int k = s.sectionAt(session.desk().position()); if (k == shown || k >= (int) all.size()) return; shown = k;
    if (auto* e = name.getChildComponent(0); !(e && e->hasKeyboardFocus(true))) name.setText(text(all[(size_t) k].name), juce::dontSendNotification); const int last = k + 1 < (int) all.size() ? all[(size_t) k + 1].bar : s.bars(); bars.set("bars " + juce::String(all[(size_t) k].bar + 1) + text("\xe2\x80\x93") + juce::String(last)); move.setEnabled(k > 0); remove.setEnabled(k > 0);
}
void SectionsPanel::layOut(Flow& f) { f.words(about, 10); f.add(nameLabel, name, 190); f.add(bars, 110); f.add(fresh); f.add(move); f.add(remove); f.add(listen); f.add(right); }

// ---------------------------------------------------------------- the check of the stems

CheckPanel::CheckPanel(Session& s) : SongPanel(s), summary({}, lettering(15)), status({}, lettering(14), true) {
    setTitle("Compare with the original mix"); for (juce::Component* c : std::initializer_list<juce::Component*> { &summary, &status, &choose, &missing, &add, &again }) addAndMakeVisible(c); for (auto* b : { &choose, &missing, &add, &again }) b->textSize = 14;
    choose.setTooltip("The finished song as one WAV or FLAC file. It is only used to compare with, and does not play along."); choose.onClick = [this] { chooser = std::make_unique<juce::FileChooser>("Choose the finished song", juce::File(session.setting("openFolder").toString()), "*.wav;*.flac"); chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& c) { if (c.getResult() == juce::File()) return; auto& ses = session; ses.say(text("Reading the file\xe2\x80\xa6")); ses.addOriginal(c.getResult(), [&ses](juce::String t) { if (t.isNotEmpty()) ses.say(t); }); }); };
    missing.setTooltip("Plays only what the original mix has and the stems do not. Near silence means the stems are complete."); missing.onClick = [this] { auto& d = session.desk(); d.setMissing(!d.listening().missing); session.listeners.call(&Session::Listener::songChanged); };
    add.setTooltip("Makes one more stem out of the difference, so that together they are exactly the original mix again"); add.onClick = [this] { session.say(text("Working out what is missing\xe2\x80\xa6")); auto& ses = session; ses.addLeftOut([&ses](juce::String t) { if (t.isNotEmpty()) ses.say(t); else ses.say("What the stems left out is now a part of its own."); }); };
    again.onClick = [this] { session.hear(Song::findPlaces); }; refresh();
}
void CheckPanel::rebuild() {
    rows.clear(); const Findings* f = session.findings(); const Song& s = session.song(); const auto nameOf = [&](int id) { const auto* p = s.find(id); return p ? text(p->name) : juce::String("A part that is gone"); };
    const auto row = [&](const juce::String& t) -> Row& { Row r; r.words = std::make_unique<Words>(t, lettering(14)); r.words->place = juce::Justification::centredLeft; addAndMakeVisible(*r.words); rows.push_back(std::move(r)); return rows.back(); };
    const auto button = [&](Row& r, const juce::String& t, std::function<void()> g) { auto b = std::make_unique<Press>(t, g); b->textSize = 14; addAndMakeVisible(*b); r.buttons.push_back(std::move(b)); }; if (!f) return; const double rate = s.soundRate().perSecond;
    const auto fix = [this](std::vector<Findings::Place> all) { juce::MessageManager::callAsync([&ses = session, safe = juce::Component::SafePointer<CheckPanel>(this), all] { if (!safe) return; ses.edit([&](Song& x) { for (auto& p : all) if (auto* q = x.find(p.part)) for (auto& v : q->sources) if (v == asStem(*q).source()) { v.shift -= p.late; break; } }); ses.hear(Song::findPlaces); }); };
    if (f->whole && s.find(f->whole)) {
        const int id = f->whole; if (f->band) { auto& r = row(nameOf(id) + " holds what the other stems hold together, apart from the voices. It sounds like the whole band in one file, and plays on top of the others."); button(r, "Mute it", [this, id] { session.editPart(id, [](Part& p) { p.muted = p.spare = true; }); }); }
        else { auto& r = row(nameOf(id) + " holds what all the other stems hold together. It sounds like the finished song, and plays on top of them."); button(r, "Use it as the original mix", [this, id] { juce::MessageManager::callAsync([&ses = session, id] { if (ses.song().find(id)) { ses.useAsOriginal(id); ses.say("It is now the original mix to compare with, and no longer plays along."); } }); }); }
    }
    for (auto& p : f->places) { const double ms = (double) std::abs(p.late) / rate * 1000; auto& r = row(nameOf(p.part) + " is " + (ms < 1000 ? (ms < 10 ? juce::String(ms, 2) : whole(ms)) + " ms" : juce::String(ms / 1000, 2) + " seconds") + (p.late > 0 ? " late" : " early") + (p.sure < .5 ? ", as far as can be heard." : ".")); button(r, "Line it up", [fix, p] { fix({ p }); }); }
    if (f->places.size() > 1) { auto& r = row("All of them at once:"); const auto all = f->places; button(r, "Line up all", [fix, all] { fix(all); }); }
    if (f->compared && f->missing > -45) { if (!f->gaps.empty()) { auto& r = row("Most is missing here:"); for (size_t i = 0; i < f->gaps.size() && i < 6; i++) { const auto g = f->gaps[i]; button(r, clockText(g.from) + text("\xe2\x80\x93") + clockText(g.to), [this, g] { session.seek(g.from); }); } } }
    juce::StringArray leaks; for (auto& l : f->leaks) if (l.level > -50) leaks.add(nameOf(l.part) + (l.level > -25 ? " (clearly" : l.level > -38 ? " (softly" : " (very faintly") + ", " + whole(-l.level) + " dB down)"); if (!leaks.isEmpty()) row("Other parts can be heard in the quiet moments of " + leaks.joinIntoString(", ") + ".");
    for (auto& t : f->twins) { auto& r = row(nameOf(t.first) + " and " + nameOf(t.second) + " hold nearly the same sound."); const int id = t.second; button(r, "Mute " + nameOf(id), [this, id] { session.editPart(id, [](Part& p) { p.muted = p.spare = true; }); }); }
    for (auto& n : f->notes) row(text(n));
}
void CheckPanel::refresh() {
    if (!session.hasSong()) return; const Song& s = session.song(); const Findings* f = session.findings(); const bool busy = session.hearing() & Song::findPlaces, original = s.hasOriginal && s.originalIsWhole, now = session.findingsFit(); if (const int number = f ? session.findingsNumber() : -1; number != built || (int) s.parts.size() != builtFor || now != fits) { rebuild(); built = number; builtFor = (int) s.parts.size(); fits = now; } if (!f) rows.clear();
    if (original != hadOriginal) { hadOriginal = original; wanted = original && !now; } if (wanted && !session.hearing()) { wanted = false; juce::MessageManager::callAsync([&ses = session, safe = juce::Component::SafePointer<CheckPanel>(this)] { if (safe && !ses.findingsFit()) ses.hear(Song::findPlaces); }); }       // the mix it was waiting for
    juce::String t; if (busy) t = text("Listening to the stems\xe2\x80\xa6"); else if (!f) t = "The stems have not been checked yet."; else {
        t = f->places.empty() ? original || f->compared ? "The stems line up with the original mix." : "The stems line up with each other, as far as can be heard." : juce::String("Not all stems line up, as listed below."); if (f->whole && !f->band) t = "One of these stems is most likely the finished song itself. " + t; if (f->unclear) t << " " << f->unclear << (f->unclear == 1 ? " stem was" : " stems were") << " too quiet or too different to tell.";
        if (f->compared) { if (f->missing < -45) t << " Added together, nothing you could hear is missing from it"; else t << " Added together, they leave out " << text(missingInWords(f->missing)) << " of the original mix"; if (f->missing > -90) t << " (" << whole(-f->missing) << " dB below it)"; t << "."; if (std::abs(f->gain) >= .3) t << " The original is " << juce::String(std::abs(f->gain), 1) << " dB " << (f->gain > 0 ? "louder" : "softer") << " than the stems together."; }
        }
    if (!original && !busy && !(f && f->compared)) t << (s.originalLeftOut.empty() ? juce::String(" Without the original mix, nobody can tell whether something is missing. Drop it onto the window, or choose it here.") : " There is no original mix to compare with. " + text(s.originalLeftOut));
    summary.set(t); status.set(f && !fits && !busy ? "The stems have changed since this check." : juce::String()); missing.setVisible(original); choose.setVisible(!original && !(f && f->whole && !f->band)); choose.setEnabled(!session.isBusy()); add.setVisible(original && f && f->compared && f->missing > -45 && fits); missing.setToggleState(session.desk().listening().missing, juce::dontSendNotification); again.setButtonText(f ? "Check again" : "Check now"); again.setEnabled(!session.hearing()); add.setEnabled(!session.isBusy());
    if (getWidth() > 0) resized(); if (onHeight) onHeight();
}
void CheckPanel::layOut(Flow& f) {
    f.words(summary, 8); for (auto& r : rows) { const int room = r.buttons.empty() ? 100000 : widthOf(r.words->font, r.words->words) + 8; if (r.buttons.empty()) { f.words(*r.words, 8); continue; } f.add(*r.words, room); for (auto& b : r.buttons) f.add(*b); f.line(); }
    f.words(status, 8); f.add(choose); f.add(missing); f.add(add); f.add(again);
}
