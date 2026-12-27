#include "PartRow.h"

using namespace wb;

static juce::String signedText(double v) { return (v > 0 ? "+" : v < 0 ? text("\xe2\x88\x92") : juce::String()) + juce::String(std::abs(v), std::abs(v - std::round(v)) < .01 ? 0 : 1); }

// ---------------------------------------------------------------- colours

static std::vector<uint32_t> palette() { std::vector<uint32_t> v { 0 }; for (int i = 0; i < roleCount; i++) v.push_back(startFor((Role) i).colour); return v; }
int Swatches::width() { return (int) palette().size() * 24 + 4; }
void Swatches::paint(juce::Graphics& g) { const auto all = palette(); for (size_t i = 0; i < all.size(); i++) { const auto r = juce::Rectangle<float>((float) i * 24 + 3, (float) getHeight() / 2 - 9, 18, 18); g.setColour(juce::Colour(all[i] ? all[i] : usual)); g.fillRoundedRectangle(r, 5); if (all[i] == now) { g.setColour(Colours::now().ink); g.drawRoundedRectangle(r.expanded(2), 6, 2); } if (!all[i]) { g.setColour(kInk); g.fillEllipse(r.withSizeKeepingCentre(5, 5)); } } }
void Swatches::mouseUp(const juce::MouseEvent& e) { const auto all = palette(); const int i = (e.x - 2) / 24; if (i >= 0 && i < (int) all.size() && getLocalBounds().contains(e.getPosition())) pick(all[(size_t) i]); }

// ---------------------------------------------------------------- the settings of a part

PartSettings::PartSettings(Session& s, int part) : session(s), id(part), nameLabel("Name", lettering(14, Weight::strong)), kindLabel("Kind", lettering(14, Weight::strong)), noteLabel("Note to yourself", lettering(14, Weight::strong)), placeLabel("Place in time", lettering(14, Weight::strong)), placeNow({}, lettering(14), true), versionLabel("Version", lettering(14, Weight::strong)), fileInfo({}, lettering(13), true),
    colour([this](uint32_t c) { session.editPart(id, [c](Part& p) { p.colour = c; }); }) {
    const Part& p = *session.song().find(id); const juce::String n = text(p.name); for (juce::Component* c : std::initializer_list<juce::Component*> { &nameLabel, &name, &kindLabel, &kind, &colour, &noteLabel, &note, &fileInfo, &up, &down, &remove, &add }) addAndMakeVisible(c); for (juce::Component* c : std::initializer_list<juce::Component*> { &placeLabel, &placeNow, &back, &versionLabel, &version, &everywhere, &counts, &original }) addChildComponent(c); placeNow.place = juce::Justification::centredLeft;
    prepareText(name, "Name of the part"); prepareText(note, "Note to yourself", "Anything you want to remember"); link(name, [](Part& q) -> std::string& { return q.name; }); link(note, [](Part& q) -> std::string& { return q.label; });
    for (int i = 0; i < roleCount; i++) kind.addItem(startFor((Role) i).label, i + 1); kind.setTitle("Kind of part"); kind.setHasFocusOutline(true); kind.setTooltip("Decides the colour, and which built-in sounds are listed first"); kind.onChange = [this] { const int k = kind.getSelectedId() - 1; if (k >= 0) later([this, k] { session.editPart(id, [k](Part& q) { q.role = (Role) k; }); }); };
    for (auto* b : { &back, &everywhere, &add, &up, &down, &counts, &original, &remove }) { b->textSize = 14; b->setTitle(b->getButtonText() + ": " + n); }
    if (p.isRecording()) {
        const auto one = [&](const char* label, const char* tip, double seconds) { auto b = std::make_unique<Press>(text(label)); b->textSize = 14; b->setTooltip(text(tip)); b->onClick = [this, seconds] { const double r = session.song().soundRate().perSecond; nudge(std::abs(seconds) < 1e-9 ? 0 : std::abs(seconds) < 5e-5 ? (seconds < 0 ? -1 : 1) : (int64_t) std::llround(seconds * r)); }; addAndMakeVisible(*b); nudges.push_back(std::move(b)); };
        one("\xe2\x88\x92" "10 ms", "Ten thousandths of a second earlier", -.01); one("\xe2\x88\x92" "1 ms", "One thousandth of a second earlier", -.001); one("\xe2\x88\x92" "1 sample", "The smallest step there is, earlier", -1e-5); one("+1 sample", "The smallest step there is, later", 1e-5); one("+1 ms", "One thousandth of a second later", .001); one("+10 ms", "Ten thousandths of a second later", .01);
        placeLabel.setVisible(true); placeNow.setVisible(true); back.onClick = [this] { session.edit([this](Song& s) { if (const auto* q = s.find(id)) s.moveStem(id, -q->source().shift); }); };
        counts.setVisible(session.song().hasOriginal); counts.setTooltip("Switch this off for a recording that holds the same music as other parts, such as a whole band in one file. It is then left out when the stems are added up and compared with the original mix."); counts.onClick = [this] { session.editPart(id, [](Part& q) { q.spare = !q.spare; }); };
        original.setVisible(session.song().hasStems() && session.song().parts.size() > 1 && !p.from && !p.band); original.setTooltip("For a recording of the finished song that was taken for a stem. It is then only used to compare with, and no longer plays along. Undo brings it back."); original.onClick = [this] { later([this] { session.useAsOriginal(id); }); };
    }
    if (p.sources.size() > 1) {
        for (size_t i = 0; i < p.sources.size(); i++) { const auto& q = p.sources[i]; version.addItem(q.kind == Source::Kind::sound ? (isOwn(q.sound) ? juce::String("Made to resemble the stem") : text("Built-in: ") + recipeFor(q.sound).name) : text(q.label.empty() ? q.file : q.label), (int) i + 1); }
        version.setTitle("Version used in this section"); version.setHasFocusOutline(true); versionLabel.setVisible(true); version.setVisible(true); version.setTooltip("Plays another version in the section you are in, and leaves the rest of the song as it is. Good for a stem that came out better in one split here and in another there.");
        version.onChange = [this] { const int k = version.getSelectedId() - 1; if (k >= 0) session.editPart(id, [&](Part& q) { q.pick(sectionBar(0), sectionBar(1), k); }); }; everywhere.onClick = [this] { session.editPart(id, [](Part& q) { q.picks.clear(); }); };
    }
    add.setTooltip("Another recording of the same part, for example from another split. You can choose between them, section by section."); add.onClick = [this] { chooser = std::make_unique<juce::FileChooser>("Choose another version of this part", juce::File(session.setting("openFolder").toString()), "*.wav;*.flac"); chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& c) { if (c.getResult() == juce::File()) return; auto& ses = session; ses.say(text("Adding the recording\xe2\x80\xa6")); ses.addVersion(id, c.getResult(), [&ses](juce::String t) { if (t.isNotEmpty()) ses.say(t); }); }); };
    const auto move = [this](int by) { later([this, by] { session.edit([&](Song& x) { for (int i = 0; i < (int) x.parts.size(); i++) if (x.parts[(size_t) i].id == id) { if (i + by >= 0 && i + by < (int) x.parts.size()) std::swap(x.parts[(size_t) i], x.parts[(size_t) (i + by)]); return; } }); }); };
    up.onClick = [move] { move(-1); }; down.onClick = [move] { move(1); }; remove.setTooltip("Undo brings it back. Its recording stays in the project folder."); remove.onClick = [this] { later([this] { session.edit([this](Song& x) { x.removePart(id); }); }); };
    if (p.isRecording()) try { const auto i = readRecordingInfo(Library::recording(session.currentFolder(), p.source())); fileInfo.set(text(p.source().file) + ", " + text(i.describe()) + ", " + clockText(i.seconds(), true) + " long. Copied exactly as it was, and never changed."); } catch (const std::exception&) { fileInfo.set(text(p.source().file)); }
    refresh();
}

// These changes build the rows anew, so they wait until the control that asked for them is finished.
void PartSettings::later(std::function<void()> f) { juce::MessageManager::callAsync([safe = juce::Component::SafePointer<PartSettings>(this), f] { if (safe) f(); }); }
// The whole of what is typed counts as one step for undo.
void PartSettings::link(juce::TextEditor& t, std::function<std::string&(Part&)> value) {
    t.onTextChange = [this, &t, value] { if (!typing) typing = session.newGesture(); session.editPart(id, [&](Part& p) { value(p) = plain(t.getText()); }, typing); };
    t.onFocusLost = [this] { if (typing) { typing = 0; session.endGesture(); } }; t.onReturnKey = t.onEscapeKey = [this] { if (auto* p = getParentComponent()) p->grabKeyboardFocus(); if (typing) { typing = 0; session.endGesture(); } };
}
void PartSettings::nudge(int64_t by) { session.edit([this, by](Song& s) { s.moveStem(id, by); }); }
int PartSettings::sectionBar(int by) const { const Song& s = session.song(); const auto all = s.shownSections(); const int k = s.sectionAt(session.desk().position()) + by; return k < (int) all.size() ? all[(size_t) k].bar : s.bars() + 1; }

void PartSettings::refresh() {
    const Song& s = session.song(); const Part* p = s.find(id); if (!p) return; if (!name.hasKeyboardFocus(true)) name.setText(text(p->name), juce::dontSendNotification); if (!note.hasKeyboardFocus(true)) note.setText(text(p->label), juce::dontSendNotification);
    kind.setSelectedId((int) p->role + 1, juce::dontSendNotification); colour.set(p->colour, startFor(p->role).colour); counts.setToggleState(!p->spare, juce::dontSendNotification); up.setEnabled(s.parts.front().id != id); down.setEnabled(s.parts.back().id != id);
    if (p->isRecording()) { const auto x = p->source().shift; const double ms = (double) std::abs(x) / s.soundRate().perSecond * 1000; placeNow.set(x == 0 ? "Exactly where its file starts" : juce::String(ms, ms < 10 ? 2 : 1) + " ms (" + text(thousands((double) std::abs(x))) + (std::abs(x) == 1 ? " sample) " : " samples) ") + (x > 0 ? "later" : "earlier")); if (back.isVisible() != (x != 0)) { back.setVisible(x != 0); } }
    everywhere.setVisible(!p->picks.empty()); shownSection = -1; moved(); if (getWidth() > 0) resized();
}
void PartSettings::moved() {
    const Song& s = session.song(); const Part* p = s.find(id); if (!p || !version.isVisible()) return; const auto all = s.shownSections(); const int k = s.sectionAt(session.desk().position()); if (k == shownSection || k >= (int) all.size()) return; shownSection = k;
    versionLabel.set(text("Version in \xe2\x80\x9c") + text(all[(size_t) k].name) + text("\xe2\x80\x9d")); version.setSelectedId(p->sourceAt(all[(size_t) k].bar) + 1, juce::dontSendNotification); resized();
}
void PartSettings::layOut(Flow& f) {
    f.add(nameLabel, name, 200); f.add(kindLabel, kind, 160); f.add(colour, Swatches::width()); f.add(noteLabel, note, 260); f.line();
    if (placeLabel.isVisible()) { f.add(placeLabel, *nudges[0], nudges[0]->naturalWidth()); for (size_t i = 1; i < nudges.size(); i++) f.add(*nudges[i]); f.add(placeNow, 250); f.add(back); f.line(); }
    if (version.isVisible()) { f.add(versionLabel, version, 240); f.add(everywhere); f.line(); }
    f.add(add); f.add(counts); f.add(original); f.add(up); f.add(down); f.add(remove); f.line(); f.words(fileInfo, 2);
}

// ---------------------------------------------------------------- the row

PartRow::PartRow(Session& s, TimeView& view, int part, bool small, std::function<void(int)> toggle) : id(part), session(s), compact(small), lane(s, view, part), mute("Mute"), solo("Solo"), more("More") {
    const Part& p = *s.song().find(part); const juce::String name = text(p.name); setWantsKeyboardFocus(false); addAndMakeVisible(lane); fillSounds();
    prepareSlider(volume, name + " volume", -24, 14, .5); link(volume, [](Part& q) -> double& { return q.volume; }); volume.setTooltip(p.isRecording() && p.source().ownLevel ? "Volume. 0 leaves the stem exactly as it is. Double-click to go back to 0." : "Volume"); volume.setTextValueSuffix(" dB"); volume.setDoubleClickReturnValue(true, p.isRecording() && p.source().ownLevel ? 0 : startFor(p.role).volume); addAndMakeVisible(volume);
    for (auto* b : { &mute, &solo, &more }) { b->textSize = 14; addAndMakeVisible(b); }
    solo.setTooltip("Hear only this part"); more.setTooltip(p.notes ? "The instrument, effects, name, colour, and notes" : "Effects, name and colour");
    mute.onClick = [this] { session.editPart(id, [](Part& q) { q.muted = !q.muted; }); };
    solo.onClick = [this] { auto& d = session.desk(); d.setSolo(d.listening().solo == id ? 0 : id); session.listeners.call(&Session::Listener::songChanged); };
    more.onClick = [this, toggle] { toggle(id); };
    refresh();
}

// What the part can play: the instrument made for it, the built-in sounds, and its recordings.
enum { ownItem = 900, firstRecording = 1000 };
void PartRow::fillSounds() {
    const Part& p = *session.song().find(id); const int recordings = (int) std::count_if(p.sources.begin(), p.sources.end(), [](auto& q) { return q.kind == Source::Kind::recording; }); if (!p.notes && recordings < 2) return;
    if (p.notes && p.ownSound()) { sound.addSectionHeading("Made for this part"); sound.addItem("Like the stem", ownItem); }
    if (p.notes) { std::vector<SoundGroup> groups = soundGroups(); const std::string first = startFor(p.role).family; std::stable_sort(groups.begin(), groups.end(), [&](auto& a, auto& b) { return (a.prefix == first) > (b.prefix == first); });
        for (auto& g : groups) { if (p.isDrums() != (std::string(g.prefix) == "drums-")) continue; sound.addSectionHeading(text(g.name)); for (auto& r : recipes()) if (std::string(r.id).rfind(g.prefix, 0) == 0) sound.addItem(text(r.name), (int) (&r - recipes().data()) + 1); } }
    if (recordings) { sound.addSectionHeading(recordings > 1 ? "Recordings" : "Recording"); for (size_t i = 0; i < p.sources.size(); i++) if (const auto& q = p.sources[i]; q.kind == Source::Kind::recording) sound.addItem(recordings > 1 ? text(q.label.empty() ? q.file : q.label) : juce::String(p.stem() >= 0 ? "The stem itself" : "The recording"), firstRecording + (int) i); }
    sound.setTitle(text(p.name) + " sound"); sound.setHasFocusOutline(true); addAndMakeVisible(sound); if (recordings && p.notes) sound.setTooltip("What plays this part: an instrument with the notes that were heard in the stem, as loud as the stem, or the stem itself");
    sound.onChange = [this] { const int i = sound.getSelectedId(); if (i > 0) juce::MessageManager::callAsync([safe = juce::Component::SafePointer<PartRow>(this), i] { if (safe) safe->choose(i); }); };
}
void PartRow::choose(int i) { session.editPart(id, [i](Part& q) { if (i >= firstRecording) q.chosen = std::min(i - firstRecording, (int) q.sources.size() - 1); else if (i == ownItem) { if (q.ownSound()) q.useSound(q.ownSound()); } else q.useSound(recipes()[(size_t) i - 1].id); }); }
int PartRow::chosenItem(const Part& p) const { return p.isRecording() ? firstRecording + p.chosen : isOwn(p.source().sound) ? ownItem : (int) (&recipeFor(p.source().sound) - recipes().data()) + 1; }

// One drag of a slider is one step for undo. Each press of an arrow key is one step too.
void PartRow::link(juce::Slider& s, std::function<double&(Part&)> value) {
    s.onDragStart = [this] { gesture = session.newGesture(); }; s.onDragEnd = [this] { gesture = 0; session.endGesture(); };
    s.onValueChange = [this, &s, value] { session.editPart(id, [&](Part& p) { value(p) = s.getValue(); }, gesture); };
}

// A row that is silent although it is not muted says what plays instead of it.
static juce::String whatPlaysInstead(const Song& s, const Part& p, const Listening& l) {
    if (p.muted || l.missing || l.compare || (l.solo && s.find(l.solo))) return {}; if (l.stems) return p.from ? "Its stem plays instead" : "";
    const Part* q = s.insteadOf(p); return q ? text("\xe2\x80\x9c") + text(q->name) + text("\xe2\x80\x9d plays instead") : juce::String();
}
void PartRow::refresh() {
    const Part* p = session.song().find(id); if (!p) return; const auto& listen = session.desk().listening();
    if (const auto name = text(p->name); name != getTitle() || mute.getTitle().isEmpty()) { setTitle(name); mute.setTitle("Mute " + name); solo.setTitle("Hear only " + name); more.setTitle("More for " + name); sound.setTitle(name + " sound"); volume.setTitle(name + " volume"); }
    if (sound.isVisible()) { const int k = chosenItem(*p); if (sound.getSelectedId() != k) sound.setSelectedId(k, juce::dontSendNotification); }
    if (!volume.isMouseButtonDown()) volume.setValue(p->volume, juce::dontSendNotification); repaint(volumeLabel); repaint(nameArea);
    mute.setToggleState(p->muted, juce::dontSendNotification); solo.setToggleState(listen.solo == id, juce::dontSendNotification); lane.setHeard(heard(session.song(), *p, listen), whatPlaysInstead(session.song(), *p, listen));
    Part copy = *p; for (auto& k : knobs) if (!k.slider->isMouseButtonDown()) k.slider->setValue(k.value(copy), juce::dontSendNotification);
    lane.refresh(); if (settings) settings->refresh(); if (editor) editor->refresh();
}
void PartRow::soundsChanged() { lane.refresh(); lane.showPosition(); }
void PartRow::moved() { lane.showPosition(); if (settings) settings->moved(); if (editor) editor->follow(); }

void PartRow::setOpen(bool o) {
    if (o == open) return; open = o; more.setButtonText(open ? "Close" : "More"); knobs.clear(); settings.reset(); editor.reset(); const Part& p = *session.song().find(id);
    if (open) {
        int group = 0; const auto add = [&](const char* n, const char* a, const char* b, double lo, double hi, double step, double usual, const char* tip, std::function<double&(Part&)> v) { Knob k; k.group = group; k.name = n; k.low = a; k.high = b; k.value = v; k.slider = std::make_unique<juce::Slider>(); prepareSlider(*k.slider, text(p.name) + ", " + n, lo, hi, step); k.slider->setDoubleClickReturnValue(true, usual); k.slider->setTooltip(text(tip)); link(*k.slider, v); addAndMakeVisible(*k.slider); knobs.push_back(std::move(k)); };
        const bool stem = p.isRecording() && p.source().ownLevel, made = !p.isRecording() && p.converted(), own = !p.isRecording() && p.source().sound == kOwnTone; const auto& d = startFor(p.role); const Song& s = session.song();
        if (made || own) {
            group = 1; if (made) add("Follow the stem", "Steady", "Closely", 0, 1, .05, p.isDrums() ? 0 : .6, "How closely the instrument's loudness and brightness move along with the stem, from moment to moment", [](Part& q) -> double& { return q.playing.follow; });
            if (!p.isDrums()) add("Octave", "Lower", "Higher", -2, 2, 1, 0, "Plays every note one or two octaves lower or higher", [](Part& q) -> double& { return q.playing.knobs.octave; });
            if (own) { add("Start of a note", "Sharp", "Soft", 0, 1, .02, 0, "How slowly each note begins", [](Part& q) -> double& { return q.playing.knobs.attack; }); add("End of a note", "Short", "Long", -1, 1, .05, 0, "How long each note rings on after it ends", [](Part& q) -> double& { return q.playing.knobs.release; }); add("Thickness", "Thin", "Thick", -1, 1, .05, 0, "One voice, or many slightly apart", [](Part& q) -> double& { return q.playing.knobs.thick; }); add("Overtones", "Fewer", "More", -1, 1, .05, 0, "How bright the instrument itself is", [](Part& q) -> double& { return q.playing.knobs.bright; }); }
        }
        group = 2; add("Left or right", "Left", "Right", -1, 1, .05, 0, "Where it stands between the two speakers", [](Part& q) -> double& { return q.position; }); add("Drive", "Clean", "Rough", 0, 1, .02, 0, "Warmth, and further up distortion", [](Part& q) -> double& { return q.effects.drive; });
        add("Bass", "Less", "More", -1, 1, .05, 0, "Everything below a low male voice", [](Part& q) -> double& { return q.effects.low; }); add("Middle", "Less", "More", -1, 1, .05, 0, "Where most voices and instruments sit", [](Part& q) -> double& { return q.effects.mid; }); add("Tone", "Darker", "Brighter", -1, 1, .05, 0, "The balance between dull and bright", [](Part& q) -> double& { return q.tone; });
        add("Punch", "Softer", "Harder", -1, 1, .05, 0, "Takes the edge off each hit or note, or adds to it", [](Part& q) -> double& { return q.effects.punch; }); add("Width", "Narrow", "Wide", -1, 1, .05, 0, "How far it spreads between the speakers", [](Part& q) -> double& { return q.effects.width; });
        add("Echo", "None", "A lot", 0, 1, .02, 0, "Repeats in time with the song, left and right in turn", [](Part& q) -> double& { return q.effects.echo; }); add("Time between echoes", "Short", "Long", 1, 8, 1, 3, "In quarters of a beat. 4 is one beat, 3 is the usual bouncing one", [](Part& q) -> double& { return q.effects.echoSteps; });
        add("Space", "Close", "Far away", 0, 1, .02, stem ? 0 : d.space, "The room around it", [](Part& q) -> double& { return q.space; });
        if (!p.isDrums() && std::any_of(s.parts.begin(), s.parts.end(), [](auto& q) { return q.isDrums() && q.notes; })) add("Pump with the beat", "None", "A lot", 0, 14, .5, stem ? 0 : d.pump, "Ducks at every bass drum, as in dance music", [](Part& q) -> double& { return q.pump; });
        settings = std::make_unique<PartSettings>(session, id); addAndMakeVisible(*settings); if (p.notes) { editor = std::make_unique<NoteEditor>(session, id); addAndMakeVisible(*editor); }
        refresh();
    }
    resized(); repaint();
}

// Groups with a heading each; without an instrument to set, there is one group and no heading.
template <typename F> int PartRow::placeKnobs(int w, F&& visit) const {
    const int columns = knobColumns(w), each = (w - 22 * (columns - 1)) / columns; int y = 0, column = 0, group = 0; const bool named = !knobs.empty() && knobs.front().group != knobs.back().group;
    for (size_t i = 0; i < knobs.size(); i++) { if (knobs[i].group != group) { if (column) y += 84; column = 0; group = knobs[i].group; if (named) { visit(-group, juce::Rectangle<int>(0, y, w, 26)); y += 30; } } if (column == columns) { column = 0; y += 84; } visit((int) i, juce::Rectangle<int>(column * (each + 22), y, each, 84)); column++; }
    return y + (column ? 84 : 0);
}

static constexpr int kNameWidth = 190, kVolumeWidth = 130;
int PartRow::buttonsWidth() { static const int w = [] { Press a("Mute"), b("Solo"), c("More"), d("Close"); int n = 16; for (auto* x : { &a, &b }) { x->textSize = 14; n += x->naturalWidth(11); } c.textSize = d.textSize = 14; return n + std::max({ c.naturalWidth(11), d.naturalWidth(11), 62 }); }(); return w; }
juce::Range<int> PartRow::laneSpan(int w) { return narrow(w) ? juce::Range<int>(0, w) : juce::Range<int>(kNameWidth + 14, w - buttonsWidth() - 14 - kVolumeWidth - 14); }
int PartRow::heightFor(int w) const {
    int h = narrow(w) ? 10 + 64 + 6 + 64 + 6 + 40 + 10 : compact ? 7 + tall() + 7 : 10 + 72 + 10;
    if (open) { const int inner = w - 28; h += 14 + placeKnobs(inner, [](int, juce::Rectangle<int>) {}) + 14 + (settings ? 4 + settings->heightFor(inner) : 0) + (editor ? 16 + editor->heightFor(inner) : 0) + 6; }
    return h;
}
void PartRow::resized() {
    const int edge = narrow(getWidth()) || !compact ? 10 : 7; auto r = getLocalBounds().withTrimmedTop(edge); const int bm = mute.naturalWidth(11), bs = solo.naturalWidth(11), bo = buttonsWidth() - 16 - bm - bs, bh = compact ? 38 : 44; const auto place = [&](juce::Rectangle<int> a) { a = a.withSizeKeepingCentre(a.getWidth(), bh); mute.setBounds(a.removeFromLeft(bm)); a.removeFromLeft(8); solo.setBounds(a.removeFromLeft(bs)); a.removeFromLeft(8); more.setBounds(a.removeFromLeft(bo)); };
    const auto naming = [&](juce::Rectangle<int> a) { a = a.withSizeKeepingCentre(a.getWidth(), tall()); nameArea = a.removeFromTop(compact ? 20 : 24); sound.setBounds(a.removeFromBottom(compact ? 31 : 38)); };
    if (narrow(getWidth())) {
        auto top = r.removeFromTop(64); place(top.removeFromRight(buttonsWidth())); top.removeFromRight(14); naming(top); r.removeFromTop(6); lane.setBounds(r.removeFromTop(64)); r.removeFromTop(6); auto v = r.removeFromTop(40); volumeLabel = v.removeFromLeft(110); volume.setBounds(v);
    } else {
        auto top = r.removeFromTop(compact ? tall() : 72); const auto span = laneSpan(getWidth()); naming(top.withWidth(kNameWidth)); lane.setBounds(top.withX(span.getStart()).withWidth(span.getLength()).withSizeKeepingCentre(span.getLength(), tall())); auto v = top.withX(span.getEnd() + 14).withWidth(kVolumeWidth).withSizeKeepingCentre(kVolumeWidth, compact ? 48 : 56); volumeLabel = v.removeFromTop(18); volume.setBounds(v); place(top.withX(getWidth() - buttonsWidth()).withWidth(buttonsWidth()));
    }
    r.removeFromTop(edge); moreArea = {}; if (!open) return;
    moreArea = r.withTrimmedBottom(6); r = moreArea.reduced(14); headings.clear(); const auto at = r.getPosition();
    r.removeFromTop(placeKnobs(r.getWidth(), [&](int i, juce::Rectangle<int> a) { a += at; if (i < 0) { headings.push_back({ i == -1 ? "Instrument" : "Effects", a }); return; } knobs[(size_t) i].place = a; knobs[(size_t) i].slider->setBounds(a.withTrimmedTop(22).withHeight(38)); }));
    if (settings) { r.removeFromTop(4); settings->setBounds(r.removeFromTop(settings->heightFor(r.getWidth()))); }
    if (editor) { r.removeFromTop(16); editor->setBounds(r.expanded(NoteEditor::margin, 0)); }
}
void PartRow::paint(juce::Graphics& g) {
    const auto& c = Colours::now(); const Part* p = session.song().find(id); if (!p) return; g.setColour(c.line); g.fillRect(0.f, 0.f, (float) getWidth(), 1.5f);
    g.setColour(partColour(*p)); g.fillRoundedRectangle(nameArea.withWidth(14).withSizeKeepingCentre(14, 14).toFloat(), 4); g.setColour(c.ink); g.setFont(lettering(16, Weight::heavy)); g.drawFittedText(text(p->name), nameArea.withTrimmedLeft(22), juce::Justification::centredLeft, 1, .8f);
    g.setColour(c.dim); if (!sound.isVisible()) { g.setFont(lettering(14)); const auto& all = session.song().parts; juce::String t = p->band ? "The song without the voices" : p->from ? "What is left of the stem" : p->muted && std::any_of(all.begin(), all.end(), [&](auto& q) { return q.from == id && !q.muted; }) ? "Stem, taken apart above" : p->source().ownLevel ? "Stem" : p->isVoice() ? "Recorded vocals" : "Recording"; if (p->source().shift) t << ", moved"; if (!p->label.empty()) t = text(p->label); g.drawText(t, sound.getBounds(), juce::Justification::topLeft); }
    g.setFont(lettering(13)); g.drawText("Volume " + (p->volume == 0 ? juce::String("0 dB") : signedText(p->volume) + " dB"), volumeLabel, juce::Justification::centredLeft);
    if (!open) return; g.setColour(c.soft); g.fillRoundedRectangle(moreArea.toFloat(), 14);
    g.setColour(c.ink); g.setFont(lettering(16, Weight::heavy)); for (auto& [t, a] : headings) g.drawText(t, a, juce::Justification::centredLeft);
    for (auto& k : knobs) { g.setColour(c.ink); g.setFont(lettering(15, Weight::strong)); g.drawText(k.name, k.place.withHeight(22), juce::Justification::centredLeft); g.setColour(c.dim); g.setFont(lettering(13)); const auto low = k.place.withTop(k.place.getY() + 58).withHeight(18); g.drawText(k.low, low, juce::Justification::centredLeft); g.drawText(k.high, low, juce::Justification::centredRight); }
}

// ---------------------------------------------------------------- the whole song

WholeSong::WholeSong(Session& s) : session(s) {
    setTitle("Whole song"); title.place = volumeLabel.place = juce::Justification::centredLeft; for (juce::Component* c : std::initializer_list<juce::Component*> { &title, &volumeLabel, &volume, &compressors, &finish }) addAndMakeVisible(c); addChildComponent(warning); addChildComponent(down); warning.error = true; warning.place = juce::Justification::centredLeft;
    prepareSlider(volume, "Volume of the whole song", -24, 12, .5); volume.setDoubleClickReturnValue(true, 0); volume.setTooltip("Volume of the whole song. Double-click to go back to 0."); volume.onDragStart = [this] { gesture = session.newGesture(); }; volume.onDragEnd = [this] { gesture = 0; session.endGesture(); }; volume.onValueChange = [this] { session.edit([this](Song& x) { x.volume = volume.getValue(); }, gesture); };
    for (auto* b : { &compressors, &finish, &down }) b->textSize = 14; compressors.setTooltip("Holds the loudest moments back and lifts the rest, so built-in sounds blend into one song. Off for stems, so that they add up to exactly their sum."); compressors.onClick = [this] { session.edit([](Song& x) { x.compressors = !x.compressors; }); };
    finish.setTooltip(text("Brings the saved song to an even, usual loudness. It is the only step that playing leaves out. \xe2\x80\x9cHear as finished song\xe2\x80\x9d lets you hear it.")); finish.onClick = [this] { session.edit([](Song& x) { x.finish = !x.finish; }); session.desk().setAsFinished(session.song().finish && (bool) session.setting("asFinished", false)); };
    down.onClick = [this] { const double by = std::ceil(session.tooLoudBy() * 2 + .2) / 2; session.edit([by](Song& x) { x.volume = clampTo(x.volume - by, -24, 12); }); };
}
void WholeSong::refresh() {
    if (!session.hasSong()) return; const Song& s = session.song(); if (!volume.isMouseButtonDown()) volume.setValue(s.volume, juce::dontSendNotification); volumeLabel.set("Volume " + (s.volume == 0 ? juce::String("0 dB") : signedText(s.volume) + " dB")); compressors.setToggleState(s.compressors, juce::dontSendNotification); finish.setToggleState(s.finish, juce::dontSendNotification);
    const double over = session.tooLoudBy(); const bool show = over > 0; if (show) warning.set("Too loud: the loudest moments are " + juce::String(std::max(.1, over), 1) + " dB above the limit and will sound rough."); if (warning.isVisible() != show) { warning.setVisible(show); down.setVisible(show); if (auto* p = getParentComponent()) p->resized(); resized(); }
}
int WholeSong::heightFor(int w) const { Flow f({ 0, 0, w, 0 }, false); const_cast<WholeSong*>(this)->layOut(f); return f.height() + 24; }
void WholeSong::layOut(Flow& f) { f.add(title, 190, 44); f.add(volumeLabel, 104, 44); f.add(volume, 190, 44); f.add(compressors, 44); f.add(finish, 44); if (warning.isVisible()) { f.add(warning, widthOf(warning.font, warning.words) + 8, 44); f.add(down, 44); } }
void WholeSong::resized() { Flow f(getLocalBounds().withTrimmedTop(12), true); layOut(f); }
void WholeSong::paint(juce::Graphics& g) { g.setColour(Colours::now().ink); g.fillRect(0.f, 0.f, (float) getWidth(), 2.f); }
