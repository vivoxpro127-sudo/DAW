#include "Boxes.h"
#include "BinaryData.h"

using namespace wb;

// ---------------------------------------------------------------- the panel

void Box::Inside::paint(juce::Graphics& g) { g.fillAll(Colours::now().back); }

Box::Box(const juce::String& title) : heading(title, lettering(18, Weight::heavy)) {
    setTitle(title); setFocusContainerType(FocusContainerType::keyboardFocusContainer); setWantsKeyboardFocus(true);
    addAndMakeVisible(view); view.setViewedComponent(&inside, false); view.setScrollBarsShown(true, false); view.setScrollBarThickness(10); inside.addAndMakeVisible(panel); panel.setInterceptsMouseClicks(false, true); panel.addAndMakeVisible(heading);
}
void Box::resized() {
    const int w = std::min(widest(), getWidth() - 32), in = w - 48; Stack measure({ 0, 0, in, 0 }, false); measure.add(heading, 6); layOut(measure);
    const int h = std::min(measure.used + 48, getHeight() - 32); view.setBounds(juce::Rectangle<int>(0, 0, w - 12, h - 12).withCentre(getLocalBounds().getCentre()));
    inside.setSize(view.getWidth() - (measure.used + 36 > view.getHeight() ? 10 : 0), std::max(view.getHeight(), measure.used + 36)); panel.setBounds(inside.getLocalBounds());
    Stack real(panel.getLocalBounds().reduced(18), true); real.add(heading, 6); layOut(real);
}
void Box::paint(juce::Graphics& g) {
    g.fillAll(juce::Colours::black.withAlpha(.53f)); const auto r = view.getBounds().toFloat().expanded(6); juce::Path p; p.addRoundedRectangle(r, 18);
    juce::DropShadow(juce::Colours::black.withAlpha(.4f), 40, { 0, 14 }).drawForPath(g, p); g.setColour(Colours::now().back); g.fillPath(p);
}
bool Box::keyPressed(const juce::KeyPress& k) {
    if (k.isKeyCode(juce::KeyPress::tabKey)) { Look::keyboardUsed(); return false; }
    if (k == juce::KeyPress::escapeKey) { close(); return true; } return true; }     // nothing reaches the song underneath
void Box::buttonsRight(Stack& s, std::vector<Press*> all) { auto r = s.row(44); if (!s.place) return; for (auto i = all.rbegin(); i != all.rend(); ++i) if ((*i)->isVisible()) { (*i)->setBounds(r.removeFromRight((*i)->naturalWidth())); r.removeFromRight(8); } }

// ---------------------------------------------------------------- open a song

OpenBox::OpenBox(Session& s) : Box("Bring in files"), session(s),
    about("Drop files anywhere on the window, or choose them here: the folder or ZIP with the stems of a song, loose WAV or FLAC files, note files (MIDI), a song file, or a packed project. Your files are copied and never changed.", lettering(14), true), nameLabel("Song name", lettering(15, Weight::strong)), status({}, lettering(15, Weight::strong)), foundLabel("What each file is. Change it if the program guessed wrong.", lettering(14), true) {
    for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &files, &folder, &status, &cancel }) panel.addAndMakeVisible(c); for (juce::Component* c : std::initializer_list<juce::Component*> { &nameLabel, &name, &foundLabel, &add, &open }) panel.addChildComponent(c);
    prepareText(name, "Song name"); name.setIndents(12, 12); name.onReturnKey = [this] { go(addFirst); }; name.onEscapeKey = [this] { close(); }; files.onClick = [this] { choose(false); }; folder.onClick = [this] { choose(true); };
    open.setToggleState(true, juce::dontSendNotification); open.onClick = [this] { go(false); }; add.onClick = [this] { go(true); }; cancel.onClick = [this] { if (busy) { session.stopWork(); cancel.setEnabled(false); tell(text("Stopping\xe2\x80\xa6"), false); } else close(); };
}
void OpenBox::tell(const juce::String& t, bool trouble) { status.error = trouble; status.set(t); status.repaint(); again(); }
std::unique_ptr<juce::FileChooser> OpenBox::chooserFor(Session& s, bool wholeFolder) { return std::make_unique<juce::FileChooser>(wholeFolder ? "Choose the folder of a song" : "Choose the files of a song", juce::File(s.setting("openFolder").toString()), wholeFolder ? "" : "*.zip;*.wav;*.flac;*.mid;*.midi;*.json"); }
int OpenBox::chooserKind(bool wholeFolder) { return juce::FileBrowserComponent::openMode | (wholeFolder ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems); }
void OpenBox::choose(bool wholeFolder) {
    chooser = chooserFor(session, wholeFolder); chooser->launchAsync(chooserKind(wholeFolder), [this](const juce::FileChooser& c) { juce::StringArray all; for (auto& f : c.getResults()) all.add(f.getFullPathName()); if (!all.isEmpty()) look(all); });
}
void OpenBox::look(const juce::StringArray& more) {
    if (busy || more.isEmpty()) return; if (session.isBusy()) { tell(text("Waiting for another job to finish\xe2\x80\xa6"), false); juce::Timer::callAfterDelay(250, [safe = juce::Component::SafePointer<OpenBox>(this), more] { if (safe) safe->look(more); }); return; }
    juce::StringArray all = chosen; for (auto& f : more) all.addIfNotAlreadyThere(f); session.keepSetting("openFolder", juce::File(more[0]).getParentDirectory().getFullPathName());
    working(true); tell(text("Looking at the files\xe2\x80\xa6"), false); session.lookAt(all, [safe = juce::Component::SafePointer<OpenBox>(this), all](std::shared_ptr<Delivery> d, juce::String trouble) { if (!safe) return; auto& b = *safe; b.working(false); if (!d) { b.tell(trouble, true); return; } b.chosen = all; b.found = d; b.list(); if (b.clear()) b.goWhenFree(); });
}

// Several stems whose names all say what they are, or a song that is complete: there is nothing to ask.
bool OpenBox::clear() const {
    if (!found->whole.empty()) return true; int stems = 0; for (auto& i : found->items) { if (i.known.what == What::stem && !i.known.sure) return false; stems += i.known.what == What::stem; } return stems >= 2 && found->title.size() > 0;
}

namespace { enum Choice { leaveOut = 1, wholeMix, bandToHear, bandInOne, asNotes, firstRole = 100, firstPart = 300 }; }

void OpenBox::list() {
    items.clear(); const bool whole = !found->whole.empty(); const Song* here = session.hasSong() ? &session.song() : nullptr; const bool guessed = here && expect(*found, *here);
    // Only the finished mix, and the open song has none yet: then it most likely belongs there.
    addFirst = here && !whole && here->hasStems() && !(here->hasOriginal && here->originalIsWhole) && found->count(What::whole) == 1 && found->count(What::stem) + found->count(What::band) == 0;
    if (!whole) for (size_t i = 0; i < found->items.size(); i++) {
        const auto& it = found->items[i]; const auto w = it.known.what; if (w != What::stem && w != What::band && w != What::whole && w != What::notes) continue; Item x; x.index = i; x.name = std::make_unique<Words>(text(it.path), lettering(14, Weight::strong)); x.name->place = juce::Justification::centredLeft; x.what = std::make_unique<juce::ComboBox>(); auto& c = *x.what; c.setTitle("What is " + text(it.path)); c.setHasFocusOutline(true);
        if (w == What::notes) { c.addItem("Notes", asNotes); c.addItem("Leave it out", leaveOut); c.setSelectedId(asNotes, juce::dontSendNotification); }
        else {
            c.addSectionHeading("A stem of its own"); for (int r = 0; r < roleCount; r++) c.addItem(startFor((Role) r).label, firstRole + r); c.addItem("The whole band in one file (used if its stems are not here)", bandInOne); c.addSectionHeading("To compare with"); c.addItem("The original mix", wholeMix); c.addItem("The original band, without vocals", bandToHear);
            if (here && !here->parts.empty()) { c.addSectionHeading("Another version of a part in this song"); for (size_t k = 0; k < here->parts.size() && k < 200; k++) c.addItem(text("Version of ") + text(here->parts[k].name), firstPart + (int) k); } c.addSeparator(); c.addItem("Leave it out", leaveOut);
            c.setSelectedId(w == What::whole ? wholeMix : w == What::band ? bandInOne : firstRole + (int) it.known.role, juce::dontSendNotification);
        }
        c.onChange = [this, i, box = &c] {
            auto& k = found->items[i].known; const int v = box->getSelectedId(); k.part = 0; const auto was = found->items[i].known.what;
            if (v == leaveOut) k.what = What::ignored; else if (v == asNotes) k.what = What::notes; else if (v == wholeMix) k.what = What::whole; else if (v == bandToHear) k.what = What::bandToCompare; else if (v == bandInOne) { k.what = What::band; k.name = "Instrumental"; } else if (v >= firstPart) { k.what = What::stem; if (v - firstPart < (int) session.song().parts.size()) k.part = session.song().parts[(size_t) (v - firstPart)].id; }
            else if (v >= firstRole) { if (k.name.empty() || k.name == startFor(k.role).label || was != What::stem || !k.sure) k.name = startFor((Role) (v - firstRole)).label; k.role = (Role) (v - firstRole); k.what = What::stem; k.sure = true; }
        };
        panel.addAndMakeVisible(*x.name); panel.addAndMakeVisible(c); items.push_back(std::move(x));
    }
    name.setVisible(true); nameLabel.setVisible(true); foundLabel.setVisible(!items.empty()); name.setTextToShowWhenEmpty(whole ? juce::String("Taken from the file if left empty") : text(found->title), Colours::now().dim); if (name.isEmpty() && !whole) name.setText(text(found->title), juce::dontSendNotification); open.setVisible(true); open.setButtonText(whole ? "Open" : "Make a new song"); add.setVisible(!whole && session.hasSong()); open.setToggleState(!addFirst, juce::dontSendNotification); add.setToggleState(addFirst, juce::dontSendNotification);
    tell(whole ? "Ready to open " + text(textFrom(found->whole.filename())) + "." : (addFirst ? text("\xe2\x80\x9c") + text(here->title) + text("\xe2\x80\x9d has no original mix yet, so ") + (guessed ? "this file is taken as that. If it is a stem, change it above." : "you can add it.") : "Found " + text(found->describe()) + "."), false); name.grabKeyboardFocus();
}
void OpenBox::working(bool on) { busy = on; for (juce::Component* c : std::initializer_list<juce::Component*> { &files, &folder, &name, &add, &open }) c->setEnabled(!on); for (auto& i : items) i.what->setEnabled(!on); cancel.setEnabled(true); cancel.setButtonText(on ? "Stop" : "Cancel"); }
void OpenBox::goWhenFree() { if (busy || !found) return; if (!session.isBusy()) { go(false); return; } juce::Timer::callAfterDelay(20, [safe = juce::Component::SafePointer<OpenBox>(this)] { if (safe) safe->goWhenFree(); }); }
void OpenBox::go(bool here) {
    if (busy || !found) return; if (session.isBusy()) { tell("Another job is still running. Try again in a moment.", true); return; }
    if (!here) for (auto& i : found->items) i.known.part = 0; working(true); tell(text("Reading the files\xe2\x80\xa6"), false); using Safe = juce::Component::SafePointer<OpenBox>;
    session.bringIn(found, name.getText().trim(), here, [safe = Safe(this)](juce::String t) { if (safe && safe->cancel.isEnabled()) safe->tell(t, false); }, [safe = Safe(this)](juce::String trouble) { if (!safe) return; safe->working(false); if (trouble.isEmpty()) safe->close(); else safe->tell(trouble, trouble != "Stopped. Nothing was added."); });
}
void OpenBox::layOut(Stack& s) {
    s.add(about, 10); { Flow f(s.row(44, 10), s.place); f.add(files, 44); f.add(folder, 44); } if (name.isVisible()) { auto r = s.row(44, 10); if (s.place) { nameLabel.setBounds(r.removeFromLeft(widthOf(nameLabel.font, nameLabel.words) + 12).withSizeKeepingCentre(widthOf(nameLabel.font, nameLabel.words) + 12, 22)); name.setBounds(r); } }
    if (foundLabel.isVisible()) s.add(foundLabel, 6); for (auto& i : items) { auto r = s.row(40, 4); if (s.place) { i.what->setBounds(r.removeFromRight(std::min(280, r.getWidth() / 2))); r.removeFromRight(10); i.name->setBounds(r.withSizeKeepingCentre(r.getWidth(), std::min(40, i.name->heightFor(r.getWidth())))); } } if (!items.empty()) s.used += 8;
    s.add(status, std::max(22, status.heightFor(s.area.getWidth())), 10); buttonsRight(s, { &cancel, &add, &open });
}

// ---------------------------------------------------------------- save files

SaveBox::SaveBox(Session& s) : Box("Save files"), session(s), about({}, lettering(14), true), status({}, lettering(15), true), depthLabel("Bit depth of the WAV files", lettering(15, Weight::strong)), whereLabel("Put them in", lettering(15, Weight::strong)), packNote("To carry on working on another computer: one ZIP with the settings and exact copies of all recordings. Open it there with this program.", lettering(13), true), even("Bring the finished song to an even, usual loudness") {
    about.set("Save what you tick. Sound is saved as WAV at this song's own rate, " + text(thousands(s.song().soundRate().perSecond)) + " samples a second.");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &mix, &parts, &even, &notes, &song, &stretchLabel, &stretch, &depthLabel, &depth, &whereLabel, &where, &status, &shut, &save, &packNote, &packIt }) panel.addAndMakeVisible(c); for (juce::Component* c : std::initializer_list<juce::Component*> { &fromLabel, &fromBar, &toLabel, &toBar }) panel.addChildComponent(c);
    panel.addChildComponent(show); depthLabel.place = whereLabel.place = stretchLabel.place = juce::Justification::centredLeft; packIt.textSize = 14; packIt.onClick = [this] { pack(); }; even.setToggleState(s.song().finish, juce::dontSendNotification); mix.onClick = [this] { even.setEnabled(mix.getToggleState()); };
    stretch.addItem("The whole song", 1); { const auto all = s.song().shownSections(); std::map<std::string, int> seen; for (size_t i = 0; i < all.size(); i++) { const int n = ++seen[all[i].name]; stretch.addItem(text(all[i].name) + (n > 1 ? " (" + juce::String(n) + ")" : juce::String()) + ", from " + clockText(s.song().sectionStart((int) i)) + " to " + clockText(s.song().sectionEnd((int) i)), (int) i + 2); } } stretch.addSeparator(); stretch.addItem(text("Other bars\xe2\x80\xa6"), 100000); stretch.setSelectedId(1, juce::dontSendNotification); stretch.setTitle("How much of the song"); prepareText(fromBar, "From bar"); prepareText(toBar, "Up to and including bar"); fromBar.setText("1", false); toBar.setText(juce::String(s.song().bars()), false); for (auto* t : { &fromBar, &toBar }) { t->setInputRestrictions(5, "0123456789"); t->onReturnKey = [this] { go(); }; t->onEscapeKey = [this] { close(); }; }
    stretch.onChange = [this] { const bool own = stretch.getSelectedId() == 100000; for (juce::Component* c : std::initializer_list<juce::Component*> { &fromLabel, &fromBar, &toLabel, &toBar }) c->setVisible(own); again(); }; stretch.setHasFocusOutline(true);
    const bool anyNotes = std::any_of(s.song().parts.begin(), s.song().parts.end(), [](auto& p) { return p.notes && !p.notes->empty(); }); if (!anyNotes) { notes.setButtonText("MIDI file (this song has no notes yet)"); notes.setEnabled(false); } if (s.song().hasStems()) song.setButtonText("Song file: the settings and notes, without the recordings");
    for (auto* t : { &mix, &notes, &song }) t->setToggleState(t != &notes || anyNotes, juce::dontSendNotification); for (auto* t : { &mix, &parts, &notes, &song, &even }) { t->setHasFocusOutline(true); t->setMouseClickGrabsKeyboardFocus(false); }
    depth.addItem("16-bit", 1); depth.addItem("24-bit", 2); depth.addItem("32-bit, full precision", 3); depth.setSelectedId(session.setting("saveDepth", 2), juce::dontSendNotification); depth.setTitle("Bit depth");
    where.addItem("One ZIP file", 1); where.addItem("A folder", 2); where.setSelectedId(session.setting("saveAs", 1), juce::dontSendNotification); where.setTitle("ZIP file or folder"); for (auto* c : { &depth, &where }) c->setHasFocusOutline(true);
    save.setToggleState(true, juce::dontSendNotification); save.onClick = [this] { go(); }; shut.onClick = [this] { if (busy) { session.stopWork(); shut.setEnabled(false); status.set(text("Stopping\xe2\x80\xa6")); } else close(); }; show.onClick = [this] { result.revealToUser(); };
}
void SaveBox::layOut(Stack& s) {
    s.add(about, 6); s.add(mix, 38); { const auto r = s.row(34); if (s.place) even.setBounds(r.withTrimmedLeft(32)); } for (auto* t : { &parts, &notes, &song }) s.add(*t, 38); s.used += 6;
    auto q = s.row(44, 8); if (fromBar.isVisible()) { Flow f(s.row(40, 8), s.place); f.add(fromLabel, fromBar, 70); f.add(toLabel, toBar, 70); } auto a = s.row(44, 8), b = s.row(44, 10); if (s.place) { stretch.setBounds(q.removeFromRight(std::min(330, q.getWidth() * 6 / 10))); stretchLabel.setBounds(q.withSizeKeepingCentre(q.getWidth(), 22)); depth.setBounds(a.removeFromRight(230)); depthLabel.setBounds(a.withSizeKeepingCentre(a.getWidth(), 22)); where.setBounds(b.removeFromRight(230)); whereLabel.setBounds(b.withSizeKeepingCentre(b.getWidth(), 22)); }
    s.add(status, std::max(22, status.heightFor(s.area.getWidth())), 10); buttonsRight(s, { &show, &shut, &save }); s.used += 14; s.add(packNote, 6); { Flow f(s.row(40), s.place); f.add(packIt); }
}
void SaveBox::go() {
    if (busy) return; status.error = false; status.set({}); show.setVisible(false); again();
    if (!mix.getToggleState() && !parts.getToggleState() && !notes.getToggleState() && !song.getToggleState()) { status.set("Tick at least one thing to save."); again(); return; }
    if (session.isBusy()) { status.set("Another job is still running. Try again in a moment."); again(); return; }
    if (SaveChoices c; !range(c)) { status.error = true; status.set("There are no such bars. This song has bars 1 to " + juce::String(session.song().bars()) + "."); again(); return; }
    session.keepSetting("saveDepth", depth.getSelectedId()); session.keepSetting("saveAs", where.getSelectedId());
    const juce::File last(session.setting("saveFolder", juce::File::getSpecialLocation(juce::File::userMusicDirectory).getFullPathName()).toString()); const bool zip = where.getSelectedId() == 1; const juce::String name = text(cleanName(session.song().title));
    chooser = zip ? std::make_unique<juce::FileChooser>("Save files", last.getChildFile(name + ".zip"), "*.zip") : std::make_unique<juce::FileChooser>("Choose where to make the folder", last);
    const int flags = zip ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting : juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories;
    chooser->launchAsync(flags, [this](const juce::FileChooser& c) { if (c.getResult() != juce::File()) start(c.getResult()); });
}
// The stretch of the song that was asked for, in seconds.
bool SaveBox::range(SaveChoices& c) {
    const Song& x = session.song(); const int id = stretch.getSelectedId(); if (id == 1) return true; if (id == 100000) { const int a = fromBar.getText().getIntValue(), b = toBar.getText().getIntValue(); if (a < 1 || b < a || b > x.bars()) return false; c.from = x.timing.secondsOfBar(a - 1); c.to = b == x.bars() ? x.seconds : x.timing.secondsOfBar(b); c.stretch = a == b ? "bar " + std::to_string(a) : "bars " + std::to_string(a) + " to " + std::to_string(b); return true; }
    c.from = x.sectionStart(id - 2); c.to = x.sectionEnd(id - 2); c.stretch = plain(stretch.getText().upToFirstOccurrenceOf(", from", false, false)); return true;
}
void SaveBox::start(const juce::File& to) {
    const bool zip = where.getSelectedId() == 1; const juce::File target = zip ? to.withFileExtension("zip") : to; session.keepSetting("saveFolder", (zip ? to.getParentDirectory() : to).getFullPathName());
    SaveChoices c; c.mix = mix.getToggleState(); c.parts = parts.getToggleState(); c.notes = notes.getToggleState(); c.song = song.getToggleState(); c.zip = zip; c.finish = even.getToggleState(); if (!range(c)) { status.error = true; status.set("There are no such bars. This song has bars 1 to " + juce::String(session.song().bars()) + "."); again(); return; } if (c.finish != session.song().finish) session.edit([&](Song& x) { x.finish = c.finish; });
    c.depth = depth.getSelectedId() == 1 ? Depth::bits16 : depth.getSelectedId() == 3 ? Depth::bits32 : Depth::bits24;
    working(true); status.set(text("Finishing the sounds\xe2\x80\xa6")); again();
    session.saveFiles(c, target, [safe = juce::Component::SafePointer<SaveBox>(this)](const juce::String& t) { if (safe && safe->shut.isEnabled()) { safe->status.set(t); safe->again(); } },
        [safe = juce::Component::SafePointer<SaveBox>(this)](const juce::String& trouble, const SaveReport& r) {
            if (!safe) return; auto& b = *safe; b.working(false);
            b.status.error = trouble.isNotEmpty() && trouble != "Not saved."; juce::StringArray lines; lines.add(trouble.isEmpty() ? "Saved." : trouble); for (auto& w : r.warnings) lines.add(text(w)); b.status.set(lines.joinIntoString("\n")); b.result = fileOf(r.where); b.show.setVisible(trouble.isEmpty()); b.again(); });
}

void SaveBox::working(bool on) { busy = on; for (juce::Component* x : std::initializer_list<juce::Component*> { &mix, &parts, &notes, &song, &depth, &where, &stretch, &fromBar, &toBar, &save, &packIt }) x->setEnabled(!on); if (notes.getButtonText() != "MIDI file") notes.setEnabled(false); even.setEnabled(!on && mix.getToggleState()); shut.setEnabled(true); shut.setButtonText(on ? "Stop" : "Close"); }
void SaveBox::pack() {
    if (busy) return; if (session.isBusy()) { status.set("Another job is still running. Try again in a moment."); again(); return; } show.setVisible(false);
    const juce::File last(session.setting("saveFolder", juce::File::getSpecialLocation(juce::File::userMusicDirectory).getFullPathName()).toString()); chooser = std::make_unique<juce::FileChooser>("Pack the whole project", last.getChildFile(text(cleanName(session.song().title)) + " project.zip"), "*.zip");
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this](const juce::FileChooser& c) {
        if (c.getResult() == juce::File()) return; const auto to = c.getResult().withFileExtension("zip"); working(true); status.error = false; status.set(text("Packing\xe2\x80\xa6")); again();
        session.pack(to, [safe = juce::Component::SafePointer<SaveBox>(this), to](juce::String t) { if (!safe) return; auto& b = *safe; b.working(false); b.status.error = t.isNotEmpty() && t != "Not saved."; b.status.set(t.isEmpty() ? juce::String("Packed.") : t); b.result = to; b.show.setVisible(t.isEmpty()); b.again(); }); });
}

// ---------------------------------------------------------------- sound output

SoundBox::SoundBox(Session& s) : Box("Sound output"), session(s),
    about("The program plays only in ways that keep the song's sample rate: Windows' sole-use mode, or your sound card's own low-delay driver (ASIO). While it plays in sole-use mode, other programs are silent. It lets go about 15 seconds after you stop.", lettering(14), true), warning({}, lettering(14, Weight::strong)), songHeading("This song", lettering(16, Weight::heavy)),
    match("Match the original band's loudness"), asPage("Place synths as the web page did"),
    matchNote("Makes comparing fair: the original band is turned up or down to be as loud as the built-in one. Off plays the recording at its own level.", lettering(13), true), asPageNote("On the web page, some synths leaned to the right by mistake. Here they are centred. Turn this on to hear the old placement.", lettering(13), true) {
    for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &list, &again_, &warning, &songHeading, &match, &matchNote, &asPage, &asPageNote, &done }) panel.addAndMakeVisible(c);
    list.setTitle("Sound output"); list.setHasFocusOutline(true); list.setTextWhenNoChoicesAvailable("No sound output found"); list.setTextWhenNothingSelected("Choose a sound output"); list.onChange = [this] { const int i = list.getSelectedId() - 1; if (i >= 0 && i < (int) all.size()) session.chooseOutput(all[(size_t) i]); explain(); };
    again_.onClick = [this] { fill(true); }; done.onClick = [this] { close(); }; done.setToggleState(true, juce::dontSendNotification);
    const Song& song = session.song(); if (song.originalIsWhole) { match.setButtonText("Match the original mix's loudness"); matchNote.set("Makes comparing fair: the original mix is turned up or down to be as loud as your version. Off plays it exactly as it is."); } match.setVisible(song.hasOriginal); matchNote.setVisible(song.hasOriginal); match.setToggleState(song.matchOriginal, juce::dontSendNotification); asPage.setToggleState(song.placement == Placement::original, juce::dontSendNotification);
    match.onClick = [this] { session.edit([this](Song& x) { x.matchOriginal = match.getToggleState(); }); }; asPage.onClick = [this] { session.edit([this](Song& x) { x.placement = asPage.getToggleState() ? Placement::original : Placement::balanced; }); };
    for (auto* t : { &match, &asPage }) { t->setHasFocusOutline(true); t->setMouseClickGrabsKeyboardFocus(false); } const bool built = session.hasSong() && std::any_of(song.parts.begin(), song.parts.end(), [](auto& p) { return p.playsSounds(); }); asPage.setVisible(built); asPageNote.setVisible(built); songHeading.setVisible(built || match.isVisible());
    fill(false);
}
void SoundBox::fill(bool look) {
    if (look) { session.desk().pause(); session.output().close(); } all = session.output().choices(look); list.clear(juce::dontSendNotification); const auto now = session.output().chosen();
    list.setTextWhenNothingSelected(all.empty() ? "No sound output found" : "Choose a sound output"); list.setEnabled(!all.empty());
    for (size_t i = 0; i < all.size(); i++) { list.addItem(all[i].label(), (int) i + 1); if (all[i] == now) list.setSelectedId((int) i + 1, juce::dontSendNotification); } explain();
}
void SoundBox::explain() { auto t = session.output().warningFor(session.output().chosen()); warning.error = t.isNotEmpty(); if (t.isEmpty() && session.output().isOpen()) t = "Now playing at " + session.output().describe() + "."; warning.set(t); again(); }
void SoundBox::layOut(Stack& s) {
    s.add(about, 12); auto r = s.row(44, 8); if (s.place) { again_.setBounds(r.removeFromRight(again_.naturalWidth())); r.removeFromRight(8); list.setBounds(r); } if (warning.words.isNotEmpty()) s.add(warning, 8);
    s.used += 8; if (songHeading.isVisible()) s.add(songHeading, 2); if (match.isVisible()) { s.add(match, 40); s.add(matchNote, 8); } if (asPage.isVisible()) { s.add(asPage, 40); s.add(asPageNote, 8); } s.used += 6; buttonsRight(s, { &done });
}

// ---------------------------------------------------------------- about

AboutBox::AboutBox() : Box("About Song Workbench"), about("Version " WORKBENCH_VERSION ". Plays and changes songs with its own calculated instruments. It needs no internet and no account, and never changes a sample rate. It is built with the free outside pieces listed below.", lettering(15)) {
    for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &notices, &done }) panel.addAndMakeVisible(c); done.onClick = [this] { close(); }; done.setToggleState(true, juce::dontSendNotification);
    notices.setMultiLine(true); notices.setReadOnly(true); notices.setCaretVisible(false); notices.setFont(lettering(13)); notices.setTitle("Licence notices"); notices.setIndents(10, 10); notices.setText(juce::String::fromUTF8(BinaryData::notices_txt, BinaryData::notices_txtSize), false); notices.moveCaretToTop(false);
}
void AboutBox::layOut(Stack& s) { s.add(about, 12); s.add(notices, 300, 14); buttonsRight(s, { &done }); }
