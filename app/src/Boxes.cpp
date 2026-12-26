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
    const int w = std::min(560, getWidth() - 32), in = w - 48; Stack measure({ 0, 0, in, 0 }, false); measure.add(heading, 6); layOut(measure);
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

// ---------------------------------------------------------------- one file

FileField::FileField(const juce::String& l, const juce::String& p) : label(l), patterns(p) {
    addAndMakeVisible(choose); addChildComponent(clear); choose.textSize = clear.textSize = 14; choose.setTitle("Choose a file: " + l); clear.setTitle("Remove the file: " + l); clear.onClick = [this] { set({}); };
    choose.onClick = [this] { chooser = std::make_unique<juce::FileChooser>(label, chosen.getParentDirectory(), patterns); chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& c) { if (c.getResult() != juce::File()) set(c.getResult()); }); };
}
void FileField::set(const juce::File& f) { chosen = f; clear.setVisible(f != juce::File()); resized(); repaint(); if (onChange) onChange(); }
void FileField::filesDropped(const juce::StringArray& f, int, int) {
    over = false; repaint(); const juce::File one(f[0]); juce::StringArray ok; ok.addTokens(patterns, ";", {});
    for (auto& p : ok) if (one.getFileName().matchesWildcard(p, true)) { set(one); return; }
    if (onRefused) onRefused(text("\xe2\x80\x9c") + one.getFileName() + text("\xe2\x80\x9d cannot be used here. This needs ") + (patterns.contains("mid") ? "a MIDI file, a song file or a ZIP saved by the workbench." : "a WAV file."));
}
void FileField::resized() { auto r = getLocalBounds().withTrimmedTop(24).withTrimmedBottom(4).reduced(8, 5); choose.setBounds(r.removeFromLeft(choose.naturalWidth(10))); if (clear.isVisible()) clear.setBounds(r.removeFromRight(clear.naturalWidth(10))); }
void FileField::paint(juce::Graphics& g) {
    const auto& c = Colours::now(); const float a = isEnabled() ? 1.f : .5f; g.setColour(c.ink.withMultipliedAlpha(a)); g.setFont(lettering(16, Weight::strong)); g.drawText(label, getLocalBounds().withHeight(22), juce::Justification::centredLeft);
    const auto box = getLocalBounds().withTrimmedTop(24).withTrimmedBottom(4).toFloat().reduced(1); juce::Path p, dashed; p.addRoundedRectangle(box, 10); const float d[] = { 5, 4 }; juce::PathStrokeType(over ? 2.5f : 1.5f).createDashedStroke(dashed, p, d, 2); if (over) { g.setColour(c.soft); g.fillPath(p); } g.setColour(over ? c.ink : c.line); g.fillPath(dashed);
    g.setFont(lettering(15)); g.setColour((chosen == juce::File() ? c.dim : c.ink).withMultipliedAlpha(a)); auto r = getLocalBounds().withTrimmedTop(24).withTrimmedBottom(4).withTrimmedLeft(choose.getRight() + 10); if (clear.isVisible()) r.setRight(clear.getX() - 8); g.drawFittedText(chosen == juce::File() ? "No file chosen. You can also drop one here." : chosen.getFileName(), r.withTrimmedRight(6), juce::Justification::centredLeft, 2, .9f);
}

// ---------------------------------------------------------------- open a song

OpenBox::OpenBox(Session& s) : Box("Open a song"), session(s),
    about("Choose the MIDI file, a song file, or a ZIP saved by the workbench. Add the vocals and the original recording if you have them, as WAV; both should start at bar 1.", lettering(14), true), nameLabel("Song name", lettering(16, Weight::strong)), status({}, lettering(15, Weight::strong)),
    file("MIDI or song file", "*.mid;*.midi;*.json;*.zip"), vocals("Vocals (optional)", "*.wav"), original("Original band, to compare (optional)", "*.wav") {
    for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &nameLabel, &name, &file, &vocals, &original, &status, &cancel, &open }) panel.addAndMakeVisible(c);
    name.setTitle("Song name"); name.setFont(lettering(15, Weight::strong)); name.setIndents(12, 12); name.setTextToShowWhenEmpty("Taken from the file if left empty", Colours::now().dim); name.onReturnKey = [this] { go(); }; name.onEscapeKey = [this] { close(); };
    open.setToggleState(true, juce::dontSendNotification); open.onClick = [this] { go(); }; cancel.onClick = [this] { close(); };
    for (auto* f : { &file, &vocals, &original }) { f->onChange = [this] { status.set({}); again(); }; f->onRefused = [this](const juce::String& t) { status.error = true; status.set(t); again(); }; }
}
void OpenBox::use(const juce::File& a, const juce::File& b, const juce::File& c) { if (a != juce::File()) file.set(a); if (b != juce::File()) vocals.set(b); if (c != juce::File()) original.set(c); }
void OpenBox::layOut(Stack& s) { s.add(about, 14); s.add(nameLabel, 4); s.add(name, 44, 12); s.add(file, FileField::height, 6); s.add(vocals, FileField::height, 6); s.add(original, FileField::height, 6); s.add(status, std::max(22, status.heightFor(s.area.getWidth())), 10); buttonsRight(s, { &cancel, &open }); }
void OpenBox::go() {
    if (busy) return;
    if (file.file() == juce::File()) { status.error = true; status.set("Choose a MIDI file or a song file first."); again(); return; }
    if (session.isBusy()) { status.error = true; status.set("Another job is still running. Try again in a moment."); again(); return; }
    busy = true; for (juce::Component* c : std::initializer_list<juce::Component*> { &open, &cancel, &name, &file, &vocals, &original }) c->setEnabled(false); status.error = false; status.set(text("Reading the files\xe2\x80\xa6")); again();
    session.add({ plain(name.getText().trim()), pathOf(file.file()), pathOf(vocals.file()), pathOf(original.file()) }, [safe = juce::Component::SafePointer<OpenBox>(this)](const juce::String& trouble) {
        if (!safe) return; safe->busy = false; if (trouble.isEmpty()) { safe->close(); return; }
        for (juce::Component* c : std::initializer_list<juce::Component*> { &safe->open, &safe->cancel, &safe->name, &safe->file, &safe->vocals, &safe->original }) c->setEnabled(true); safe->status.error = true; safe->status.set(trouble); safe->again(); });
}

// ---------------------------------------------------------------- save files

SaveBox::SaveBox(Session& s) : Box("Save files"), session(s), about({}, lettering(14), true), status({}, lettering(15), true), depthLabel("Bit depth of the WAV files", lettering(15, Weight::strong)), whereLabel("Put them in", lettering(15, Weight::strong)) {
    about.set("Save what you tick. Sound is saved as WAV at this song's own rate, " + text(thousands(s.song().soundRate().perSecond)) + " samples a second.");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &mix, &parts, &notes, &song, &depthLabel, &depth, &whereLabel, &where, &status, &shut, &save }) panel.addAndMakeVisible(c);
    panel.addChildComponent(show); depthLabel.place = whereLabel.place = juce::Justification::centredLeft;
    for (auto* t : { &mix, &notes, &song }) t->setToggleState(true, juce::dontSendNotification); for (auto* t : { &mix, &parts, &notes, &song }) { t->setHasFocusOutline(true); t->setMouseClickGrabsKeyboardFocus(false); }
    depth.addItem("16-bit", 1); depth.addItem("24-bit", 2); depth.addItem("32-bit, full precision", 3); depth.setSelectedId(session.setting("saveDepth", 2), juce::dontSendNotification); depth.setTitle("Bit depth");
    where.addItem("One ZIP file", 1); where.addItem("A folder", 2); where.setSelectedId(session.setting("saveAs", 1), juce::dontSendNotification); where.setTitle("ZIP file or folder"); for (auto* c : { &depth, &where }) c->setHasFocusOutline(true);
    save.setToggleState(true, juce::dontSendNotification); save.onClick = [this] { go(); }; shut.onClick = [this] { if (busy) { session.stopSaving(); shut.setEnabled(false); status.set(text("Stopping\xe2\x80\xa6")); } else close(); }; show.onClick = [this] { result.revealToUser(); };
}
void SaveBox::layOut(Stack& s) {
    s.add(about, 10); for (auto* t : { &mix, &parts, &notes, &song }) s.add(*t, 44); s.used += 6;
    auto a = s.row(44, 8), b = s.row(44, 10); if (s.place) { depth.setBounds(a.removeFromRight(230)); depthLabel.setBounds(a.withSizeKeepingCentre(a.getWidth(), 22)); where.setBounds(b.removeFromRight(230)); whereLabel.setBounds(b.withSizeKeepingCentre(b.getWidth(), 22)); }
    s.add(status, std::max(22, status.heightFor(s.area.getWidth())), 10); buttonsRight(s, { &show, &shut, &save });
}
void SaveBox::go() {
    if (busy) return; status.error = false; status.set({}); show.setVisible(false); again();
    if (!mix.getToggleState() && !parts.getToggleState() && !notes.getToggleState() && !song.getToggleState()) { status.set("Tick at least one thing to save."); again(); return; }
    if (session.isBusy()) { status.set("Another job is still running. Try again in a moment."); again(); return; }
    session.keepSetting("saveDepth", depth.getSelectedId()); session.keepSetting("saveAs", where.getSelectedId());
    const juce::File last(session.setting("saveFolder", juce::File::getSpecialLocation(juce::File::userMusicDirectory).getFullPathName()).toString()); const bool zip = where.getSelectedId() == 1; const juce::String name = text(cleanName(session.song().title));
    chooser = zip ? std::make_unique<juce::FileChooser>("Save files", last.getChildFile(name + ".zip"), "*.zip") : std::make_unique<juce::FileChooser>("Choose where to make the folder", last);
    const int flags = zip ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting : juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories;
    chooser->launchAsync(flags, [this](const juce::FileChooser& c) { if (c.getResult() != juce::File()) start(c.getResult()); });
}
void SaveBox::start(const juce::File& to) {
    const bool zip = where.getSelectedId() == 1; const juce::File target = zip ? to.withFileExtension("zip") : to; session.keepSetting("saveFolder", (zip ? to.getParentDirectory() : to).getFullPathName());
    SaveChoices c; c.mix = mix.getToggleState(); c.parts = parts.getToggleState(); c.notes = notes.getToggleState(); c.song = song.getToggleState(); c.zip = zip; c.depth = depth.getSelectedId() == 1 ? Depth::bits16 : depth.getSelectedId() == 3 ? Depth::bits32 : Depth::bits24;
    busy = true; for (juce::Component* x : std::initializer_list<juce::Component*> { &mix, &parts, &notes, &song, &depth, &where, &save }) x->setEnabled(false); shut.setButtonText("Stop"); status.set(text("Finishing the sounds\xe2\x80\xa6")); again();
    session.saveFiles(c, target, [safe = juce::Component::SafePointer<SaveBox>(this)](const juce::String& t) { if (safe && safe->shut.isEnabled()) { safe->status.set(t); safe->again(); } },
        [safe = juce::Component::SafePointer<SaveBox>(this)](const juce::String& trouble, const SaveReport& r) {
            if (!safe) return; auto& b = *safe; b.busy = false; for (juce::Component* x : std::initializer_list<juce::Component*> { &b.mix, &b.parts, &b.notes, &b.song, &b.depth, &b.where, &b.save, &b.shut }) x->setEnabled(true); b.shut.setButtonText("Close");
            b.status.error = trouble.isNotEmpty() && trouble != "Not saved."; juce::StringArray lines; lines.add(trouble.isEmpty() ? "Saved." : trouble); for (auto& w : r.warnings) lines.add(text(w)); b.status.set(lines.joinIntoString("\n")); b.result = fileOf(r.where); b.show.setVisible(trouble.isEmpty()); b.again(); });
}

// ---------------------------------------------------------------- sound output

SoundBox::SoundBox(Session& s) : Box("Sound output"), session(s),
    about("The program plays only in ways that keep the song's sample rate: Windows' sole-use mode, or your sound card's own low-delay driver (ASIO). While it plays in sole-use mode, other programs are silent. It lets go about 15 seconds after you stop.", lettering(14), true), warning({}, lettering(14, Weight::strong)), songHeading("This song", lettering(16, Weight::heavy)),
    match("Match the original band's loudness"), asPage("Place synths as the web page did"),
    matchNote("Makes comparing fair: the original band is turned up or down to be as loud as the built-in one. Off plays the recording at its own level.", lettering(13), true), asPageNote("On the web page, some synths leaned to the right by mistake. Here they are centred. Turn this on to hear the old placement.", lettering(13), true) {
    for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &list, &again_, &warning, &songHeading, &match, &matchNote, &asPage, &asPageNote, &done }) panel.addAndMakeVisible(c);
    list.setTitle("Sound output"); list.setHasFocusOutline(true); list.setTextWhenNoChoicesAvailable("No sound output found"); list.setTextWhenNothingSelected("Choose a sound output"); list.onChange = [this] { const int i = list.getSelectedId() - 1; if (i >= 0 && i < (int) all.size()) session.chooseOutput(all[(size_t) i]); explain(); };
    again_.onClick = [this] { fill(true); }; done.onClick = [this] { close(); }; done.setToggleState(true, juce::dontSendNotification);
    const Song& song = session.song(); match.setVisible(song.hasOriginal); matchNote.setVisible(song.hasOriginal); match.setToggleState(song.matchOriginal, juce::dontSendNotification); asPage.setToggleState(song.placement == Placement::original, juce::dontSendNotification);
    match.onClick = [this] { session.edit([this](Song& x) { x.matchOriginal = match.getToggleState(); }); }; asPage.onClick = [this] { session.edit([this](Song& x) { x.placement = asPage.getToggleState() ? Placement::original : Placement::balanced; }); };
    for (auto* t : { &match, &asPage }) { t->setHasFocusOutline(true); t->setMouseClickGrabsKeyboardFocus(false); } if (!session.hasSong()) for (juce::Component* c : std::initializer_list<juce::Component*> { &songHeading, &asPage, &asPageNote }) c->setVisible(false);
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
    s.used += 8; s.add(songHeading, 2); s.add(match, 40); s.add(matchNote, 8); s.add(asPage, 40); s.add(asPageNote, 14); buttonsRight(s, { &done });
}

// ---------------------------------------------------------------- a dropped recording

RecordingBox::RecordingBox(Session& s, const juce::File& f, std::function<void(juce::File)> forNew) : Box("What is this recording?"), session(s), file(f), about({}, lettering(15)), status({}, lettering(15, Weight::strong)) {
    about.set(text("\xe2\x80\x9c") + f.getFileName() + text("\xe2\x80\x9d will be copied into this song, exactly as it is. It should start at bar 1.")); for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &vocals, &original, &fresh, &status, &cancel }) panel.addAndMakeVisible(c);
    const Song& song = session.song(); for (auto& p : song.parts) if (p.role == Role::voice && p.isRecording()) vocals.setButtonText(text("Vocals (replaces \xe2\x80\x9c") + text(p.name) + text("\xe2\x80\x9d)")); if (song.hasOriginal) original.setButtonText("Original band (replaces the present one)");
    vocals.setEnabled(session.hasSong()); original.setEnabled(session.hasSong()); vocals.onClick = [this] { add(true); }; original.onClick = [this] { add(false); }; fresh.onClick = [this, forNew] { const auto go = forNew; const auto x = file; close(); go(x); }; cancel.onClick = [this] { close(); };
}
void RecordingBox::layOut(Stack& s) { s.add(about, 14); for (auto* b : { &vocals, &original, &fresh }) s.add(*b, 44, 8); s.add(status, std::max(22, status.heightFor(s.area.getWidth())), 10); buttonsRight(s, { &cancel }); }
void RecordingBox::add(bool asVocals) {
    if (session.isBusy()) { status.set("Another job is still running. Try again in a moment."); again(); return; }
    busy = true; for (auto* b : { &vocals, &original, &fresh, &cancel }) b->setEnabled(false); status.error = false; status.set(text("Copying and checking\xe2\x80\xa6")); again();
    session.addRecordings(asVocals ? file : juce::File(), asVocals ? juce::File() : file, [safe = juce::Component::SafePointer<RecordingBox>(this)](const juce::String& t) { if (!safe) return; safe->busy = false; if (t.isEmpty()) { safe->close(); return; } for (auto* b : { &safe->vocals, &safe->original, &safe->fresh, &safe->cancel }) b->setEnabled(true); safe->status.error = true; safe->status.set(t); safe->again(); });
}

// ---------------------------------------------------------------- about

AboutBox::AboutBox() : Box("About Song Workbench"), about("Version " WORKBENCH_VERSION ". Plays and changes songs with its own calculated instruments. It needs no internet and no account, and never changes a sample rate. It is built with the free outside pieces listed below.", lettering(15)) {
    for (juce::Component* c : std::initializer_list<juce::Component*> { &about, &notices, &done }) panel.addAndMakeVisible(c); done.onClick = [this] { close(); }; done.setToggleState(true, juce::dontSendNotification);
    notices.setMultiLine(true); notices.setReadOnly(true); notices.setCaretVisible(false); notices.setFont(lettering(13)); notices.setTitle("Licence notices"); notices.setIndents(10, 10); notices.setText(juce::String::fromUTF8(BinaryData::notices_txt, BinaryData::notices_txtSize), false); notices.moveCaretToTop(false);
}
void AboutBox::layOut(Stack& s) { s.add(about, 12); s.add(notices, 300, 14); buttonsRight(s, { &done }); }
