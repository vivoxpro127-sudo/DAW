#include "MainScreen.h"

using namespace wb;

static juce::String clock(double s) { const int n = (int) std::max(0., s); return juce::String(n / 60) + ":" + juce::String(n % 60).paddedLeft('0', 2); }

// ---------------------------------------------------------------- the header

PlayButton::PlayButton() : juce::Button("Play") { setMouseClickGrabsKeyboardFocus(false); setHasFocusOutline(true); setMouseCursor(juce::MouseCursor::PointingHandCursor); setTitle("Play"); }
void PlayButton::paintButton(juce::Graphics& g, bool over, bool down) {
    const auto r = getLocalBounds().toFloat(); g.setColour(down ? kInk.brighter(.2f) : over ? kInk.brighter(.1f) : kInk); g.fillEllipse(r); const float u = r.getWidth() * 38 / 88 / 24; juce::Path p;
    if (playing) { p.addRectangle(5.f, 3.f, 5.f, 18.f); p.addRectangle(14.f, 3.f, 5.f, 18.f); } else p.addTriangle(6, 3, 22, 12, 6, 21);
    g.setColour(kYellow.withMultipliedAlpha(isEnabled() ? 1.f : .4f)); g.fillPath(p, juce::AffineTransform::scale(u).translated(r.getCentreX() - 12 * u, r.getCentreY() - 12 * u));
}

Header::Header(Session& s) : session(s) {
    for (auto* b : { &open, &save, &sound, &repeat, &compare, &finished }) { b->onHeader = true; addAndMakeVisible(b); }
    songs.getProperties().set("header", true); songs.setTitle("Choose a song"); songs.setHasFocusOutline(true); addAndMakeVisible(songs); addAndMakeVisible(play); addAndMakeVisible(name); addAndMakeVisible(where); addAndMakeVisible(stripView); name.onHeader = where.onHeader = true; where.place = juce::Justification::centredLeft;
    stripView.setViewedComponent(&strip, false); stripView.setScrollBarsShown(false, false, false, true); stripView.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all); strip.setTitle("Jump to a section");
    songs.onChange = [this] { const int i = songs.getSelectedId() - 1; if (i >= 0 && i < (int) entries.size() && !(entries[(size_t) i].folder == session.currentFolder() && session.hasSong())) session.open(entries[(size_t) i]); };
    play.onClick = [this] { session.playOrPause(); }; repeat.onClick = [this] { auto& d = session.desk(); d.setRepeat(!d.repeating()); refresh(); }; repeat.setTooltip("Plays the section you are in again and again");
    compare.onClick = [this] { auto& d = session.desk(); d.setCompare(!d.listening().compare); session.listeners.call(&Session::Listener::songChanged); }; compare.setTooltip("Swaps the built-in band for the original recording. The vocals stay.");
    finished.onClick = [this] { auto& d = session.desk(); d.setAsFinished(!d.listening().asFinished); session.keepSetting("asFinished", d.listening().asFinished); session.listeners.call(&Session::Listener::soundsChanged); refresh(); }; finished.setTooltip("Plays at the loudness of the saved song. Off plays at the working level.");
}

void Header::rebuild() {
    entries = session.songs(); songs.clear(juce::dontSendNotification); std::map<std::string, int> seen; for (auto& e : entries) seen[e.title]++;
    for (size_t i = 0; i < entries.size(); i++) { const auto& e = entries[i]; songs.addItem(seen[e.title] > 1 && !e.folder.empty() ? text(e.title) + "  (" + text(textFrom(e.folder.filename())) + ")" : text(e.title), (int) i + 1); if (session.hasSong() && e.folder == session.currentFolder()) songs.setSelectedId((int) i + 1, juce::dontSendNotification); }
    songs.setTextWhenNothingSelected("Choose a song"); title = session.hasSong() ? text(session.song().title) : juce::String("Song workbench"); name.set(title); sections.clear(); lit = -1;
    if (session.hasSong()) { const Song& song = session.song(); const auto all = song.shownSections(); for (size_t i = 0; i < all.size(); i++) { auto b = std::make_unique<Press>(text(all[i].name)); b->onHeader = b->quiet = true; b->textSize = 13; b->setTooltip(text(all[i].name)); b->setTitle("Jump to " + text(all[i].name)); b->onClick = [this, i] { session.seek(session.song().sectionStart((int) i)); }; strip.addAndMakeVisible(*b); sections.push_back(std::move(b)); } }
    refresh(); resized(); moved();
}
void Header::refresh() {
    const bool on = session.hasSong(); const auto& l = session.desk().listening(); play.playing = session.desk().playing(); play.setTitle(play.playing ? "Pause" : "Play"); play.setEnabled(on); play.repaint(); save.setEnabled(on); repeat.setEnabled(on); finished.setEnabled(on);
    repeat.setToggleState(session.desk().repeating(), juce::dontSendNotification); compare.setToggleState(l.compare, juce::dontSendNotification); finished.setToggleState(l.asFinished, juce::dontSendNotification); const bool can = on && session.song().hasOriginal; if (compare.isVisible() != can) { compare.setVisible(can); resized(); }
}
void Header::moved() {
    if (!session.hasSong()) { where.set({}); return; } const Song& s = session.song(); const double p = session.desk().position(); const auto all = s.shownSections(); const int k = s.sectionAt(p);
    where.set(clock(p) + " of " + clock(s.seconds) + (k < (int) all.size() ? text(" \xc2\xb7 ") + text(all[(size_t) k].name) : juce::String()) + ", bar " + juce::String((int) (p / s.bar() + 1e-9) + 1));
    if (k != lit) { lit = k; for (size_t i = 0; i < sections.size(); i++) sections[i]->setToggleState((int) i == k, juce::dontSendNotification); if (k >= 0 && k < (int) sections.size() && strip.getWidth() > stripView.getWidth()) { const auto b = sections[(size_t) k]->getBounds(); if (b.getX() < stripView.getViewPositionX() || b.getRight() > stripView.getViewPositionX() + stripView.getWidth()) stripView.setViewPosition(b.getX() - 10, 0); } }
}

int Header::heightFor(int w) const { const int in = w - 2 * sideFor(w); int buttons = 200 + open.naturalWidth() + save.naturalWidth() + sound.naturalWidth() + 24; const int t = widthOf(lettering(titleSize(w), Weight::title), title) + 24, lines = in < buttons ? 2 : 1; const bool own = t + buttons > in; return 18 + (own ? (int) titleSize(w) + 14 + lines * 52 - 8 : 44) + 16 + (in < 860 ? 44 + 6 : 0) + 44 + 8 + (w < 800 ? 48 : 52) + 20; }
void Header::resized() {
    const int w = getWidth(); if (w < 50) return; auto r = getLocalBounds().withTrimmedTop(18).withTrimmedBottom(20).reduced(sideFor(w), 0); const float size = titleSize(w); name.font = lettering(size, Weight::title);
    const int bw = open.naturalWidth() + save.naturalWidth() + sound.naturalWidth() + 24 + 200; const bool own = widthOf(name.font, title) + 24 + bw > r.getWidth(); auto top = r.removeFromTop(own ? (int) size + 14 : 44); name.setBounds(own ? top : top.withSizeKeepingCentre(top.getWidth(), (int) size + 8));
    if (own) { top = r.removeFromTop(44); if (r.getWidth() < bw) { songs.setBounds(top); r.removeFromTop(8); top = r.removeFromTop(44); for (auto* b : { &open, &save, &sound }) { b->setBounds(top.removeFromLeft(std::min(b->naturalWidth(), (r.getWidth() - 16) / 3))); top.removeFromLeft(8); } } else { songs.setBounds(top.removeFromLeft(200)); top.removeFromLeft(8); for (auto* b : { &open, &save, &sound }) { b->setBounds(top.removeFromLeft(b->naturalWidth())); top.removeFromLeft(8); } } }
    else { name.setBounds(name.getBounds().withTrimmedRight(bw)); for (auto* b : { &sound, &save, &open }) { b->setBounds(top.removeFromRight(b->naturalWidth())); top.removeFromRight(8); } songs.setBounds(top.removeFromRight(200)); }
    r.removeFromTop(16); const bool small = w <= 620; const int round = small ? 68 : 88; play.setBounds(r.removeFromLeft(round).withSizeKeepingCentre(round, round)); r.removeFromLeft(small ? 12 : 18);
    auto line = r.removeFromTop(44); const bool below = getWidth() - 2 * sideFor(w) < 860; if (below) { where.setBounds(line); r.removeFromTop(6); line = r.removeFromTop(44); }
    std::vector<Press*> right { &repeat }; if (compare.isVisible()) right.push_back(&compare); right.push_back(&finished); int sum = -8; for (auto* b : right) sum += b->naturalWidth() + 8; const float squeeze = std::min(1.f, (float) line.getWidth() / (float) sum);
    auto spot = below ? line : line.removeFromRight(sum); for (auto* b : right) { b->setBounds(spot.removeFromLeft((int) ((float) b->naturalWidth() * squeeze))); spot.removeFromLeft(8); } if (!below) where.setBounds(line.withTrimmedRight(12).withSizeKeepingCentre(line.getWidth() - 12, 24)); else where.setBounds(where.getBounds().withSizeKeepingCentre(where.getWidth(), 24));
    r.removeFromTop(8); stripView.setBounds(r.removeFromTop(w < 800 ? 48 : 52)); placeSections();
}
void Header::placeSections() {
    const int n = (int) sections.size(), h = stripView.getHeight(); if (!n) { strip.setSize(0, h); return; } const Song& s = session.song(); const bool scroll = getWidth() < 800; int x = 0;
    if (scroll) { for (auto& b : sections) { const int w = b->naturalWidth(12); b->setBounds(x, 0, w, h); x += w + 3; } strip.setSize(x - 3, h); return; }
    const double room = stripView.getWidth() - 3. * (n - 1); double at = 0; for (int i = 0; i < n; i++) { const double w = room * (s.sectionEnd(i) - s.sectionStart(i)) / std::max(.001, s.seconds); sections[(size_t) i]->setBounds(juce::roundToInt(at), 0, std::max(4, juce::roundToInt(at + w) - juce::roundToInt(at)), h); at += w + 3; } strip.setSize(stripView.getWidth(), h);
}

// ---------------------------------------------------------------- the window's contents

MainScreen::MainScreen(Session& s) : session(s), header(s) {
    setWantsKeyboardFocus(true); addAndMakeVisible(header); addAndMakeVisible(view); view.setViewedComponent(&page, false); view.setScrollBarsShown(true, false); view.setScrollBarThickness(12); addChildComponent(messageText); addChildComponent(messageClose); messageText.place = juce::Justification::centredLeft; messageClose.textSize = 14; messageClose.setTitle("Close this message"); messageClose.onClick = [this] { said({}); };
    page.addAndMakeVisible(stylesHeading); page.addAndMakeVisible(stylesNote); page.addChildComponent(noSongs);
    for (auto& st : wb::styles()) { auto b = std::make_unique<Press>(text(st.name)); b->onClick = [this, &st] { session.edit([&](Song& x) { for (auto& p : x.parts) if (p.notes && p.role != Role::voice) p.source().sound = st.sounds[(size_t) p.role]; }); }; page.addAndMakeVisible(*b); styles.push_back(std::move(b)); }
    for (auto* b : { &undo, &redo, &again, &about }) page.addAndMakeVisible(b); page.addAndMakeVisible(saved); saved.place = juce::Justification::centredLeft; undo.setTooltip("Ctrl+Z"); redo.setTooltip("Ctrl+Shift+Z");
    undo.onClick = [this] { session.undo(); }; redo.onClick = [this] { session.redo(); }; about.onClick = [this] { showBox(std::make_unique<AboutBox>()); };
    again.onClick = [this] { if (!sure) { sure = true; startAgainLabel(); startTimer(4000); return; } stopTimer(); sure = false; session.startAgainOrRemove(); startAgainLabel(); };
    header.open.onClick = [this] { showBox(std::make_unique<OpenBox>(session)); }; header.save.onClick = [this] { showBox(std::make_unique<SaveBox>(session)); }; header.sound.onClick = [this] { showBox(std::make_unique<SoundBox>(session)); };
    session.listeners.add(this); songOpened();
}
MainScreen::~MainScreen() { session.listeners.remove(this); }

void MainScreen::paint(juce::Graphics& g) { g.fillAll(Colours::now().back); if (messageText.isVisible()) { g.setColour(Colours::now().soft); g.fillRect(0, header.getBottom(), getWidth(), view.getY() - header.getBottom()); } }
void MainScreen::paintOverChildren(juce::Graphics& g) { if (!dropping) return; g.setColour(kFocus); g.drawRect(getLocalBounds(), 5); }

void MainScreen::resized() {
    const int w = getWidth(); if (w < 50) return; auto r = getLocalBounds(); header.setBounds(r.removeFromTop(header.heightFor(w))); header.resized();
    if (messageText.isVisible()) { const int side = Header::sideFor(w), bw = messageClose.naturalWidth(), tw = w - 2 * side - bw - 14, h = std::max(40, messageText.heightFor(tw)); auto m = r.removeFromTop(h + 16).reduced(side, 8); messageClose.setBounds(m.removeFromRight(bw).withSizeKeepingCentre(bw, 40)); messageText.setBounds(m.withTrimmedRight(14)); }
    view.setBounds(r); layPage(); if (box) box->setBounds(getLocalBounds());
}
void MainScreen::layPage() {
    noSongs.setVisible(!session.hasSong()); for (juce::Component* c : std::initializer_list<juce::Component*> { &stylesHeading, &stylesNote, &undo, &redo, &again }) c->setVisible(session.hasSong()); for (auto& b : styles) b->setVisible(session.hasSong());
    const int w = view.getWidth() - view.getScrollBarThickness(), side = Header::sideFor(getWidth()), in = std::max(300, w - side - std::max(0, side - view.getScrollBarThickness())); int y = 18;
    if (!session.hasSong()) { noSongs.setBounds(side, 24, in, noSongs.heightFor(in)); about.setBounds(side, noSongs.getBottom() + 20, about.naturalWidth(), 44); page.setSize(view.getWidth(), about.getBottom() + 40); return; }
    stylesHeading.setBounds(side, y, in, 26); y += 28; stylesNote.setBounds(side, y, in, stylesNote.heightFor(in)); y = stylesNote.getBottom() + 8; int x = 0; for (auto& b : styles) { const int bw = b->naturalWidth(); if (x + bw > in && x > 0) { x = 0; y += 52; } b->setBounds(side + x, y, bw, 44); x += bw + 8; } y += 44 + 20;
    for (auto& r : rows) { const int h = r->heightFor(in); r->setBounds(side, y, in, h); y += h; } y += 18; x = 0;
    for (auto* b : { &undo, &redo, &again, &about }) { const int bw = b->naturalWidth(); if (x + bw > in && x > 0) { x = 0; y += 52; } b->setBounds(side + x, y, bw, 44); x += bw + 8; }
    if (x + 300 > in) { y += 50; x = 0; } saved.setBounds(side + x + 4, y + 11, in - x - 4, 24); page.setSize(view.getWidth() - 0, y + 44 + 40);
}

bool MainScreen::shortcut(const juce::KeyPress& k) {
    if (k.isKeyCode(juce::KeyPress::tabKey)) { Look::keyboardUsed(); return false; }
    if (box) return box->keyPressed(k); const auto m = k.getModifiers(); const int code = k.getKeyCode();
    if (code == juce::KeyPress::spaceKey && !m.isAnyModifierKeyDown()) { session.playOrPause(); return true; }
    if (m.isCommandDown() && !m.isAltDown() && (code == 'Z' || code == 'z')) { if (m.isShiftDown()) session.redo(); else session.undo(); return true; }
    if (m.isCommandDown() && !m.isAltDown() && (code == 'Y' || code == 'y')) { session.redo(); return true; }
    return false;
}

void MainScreen::showBox(std::unique_ptr<Box> b) {
    box = std::move(b); if (!box) { header.setEnabled(true); view.setEnabled(true); grabKeyboardFocus(); return; }
    box->onClose = [this] { juce::MessageManager::callAsync([safe = juce::Component::SafePointer<MainScreen>(this), was = juce::Component::SafePointer<Box>(box.get())] { if (safe && was && safe->box.get() == was.getComponent()) safe->showBox(nullptr); }); };
    addAndMakeVisible(*box); box->setBounds(getLocalBounds()); box->toFront(false); if (auto* f = box->first()) f->grabKeyboardFocus(); else box->grabKeyboardFocus();
}

void MainScreen::startAgainLabel() { const bool own = session.hasSong() && session.isBuiltIn(); again.setButtonText(own ? (sure ? "Press again to undo every change" : "Start this song again") : sure ? "Press again to remove this song" : "Remove this song"); again.setTitle(again.getButtonText()); again.setEnabled(session.hasSong()); layPage(); }
void MainScreen::timerCallback() { stopTimer(); sure = false; startAgainLabel(); }

void MainScreen::toggleRow(int id) { openPart = openPart == id ? 0 : id; for (auto& r : rows) r->setOpen(r->id == openPart); layPage(); for (auto& r : rows) if (r->id == openPart) { const int y = view.getViewPositionY(), h = view.getHeight(); if (r->getBottom() > y + h) view.setViewPosition(0, std::min(r->getY() - 8, r->getBottom() - h + 8)); if (r->getY() < view.getViewPositionY()) view.setViewPosition(0, r->getY() - 8); } }

// ---------------------------------------------------------------- news from the session

void MainScreen::songOpened() {
    if (openFolder != session.currentFolder()) { openPart = 0; openFolder = session.currentFolder(); view.setViewPosition(0, 0); }
    rows.clear(); if (session.hasSong()) for (auto& p : session.song().parts) { rows.push_back(std::make_unique<PartRow>(session, p.id, [this](int id) { toggleRow(id); })); page.addAndMakeVisible(*rows.back()); }
    bool still = false; for (auto& r : rows) if (r->id == openPart) { r->setOpen(true); still = true; } if (!still) openPart = 0;
    for (auto& b : styles) b->setEnabled(session.hasSong()); header.rebuild(); sure = false; stopTimer(); startAgainLabel(); resized(); songChanged(); soundsChanged();
}
void MainScreen::songChanged() {
    for (auto& r : rows) r->refresh(); header.refresh(); undo.setEnabled(session.canUndo()); redo.setEnabled(session.canRedo()); const auto& all = wb::styles(); for (size_t i = 0; i < styles.size(); i++) styles[i]->setToggleState(session.hasSong() && session.song().holdsStyle(all[i]), juce::dontSendNotification);
    const auto t = session.savedMessage(); saved.error = t != "Your changes are kept automatically."; saved.set(session.hasSong() ? t : juce::String());
}
void MainScreen::soundsChanged() { for (auto& r : rows) r->soundsChanged(); header.refresh(); showMessage(); }
void MainScreen::moved() { header.moved(); for (auto& r : rows) r->moved(); }
void MainScreen::said(const juce::String& s) { message = s; showMessage(); }
void MainScreen::showMessage() {
    juce::String t = message, original; if (session.hasSong() && session.song().hasOriginal && (session.desk().listening().compare || !session.desk().originalState().waiting)) original = text(session.desk().originalState().message);
    if (t.isEmpty()) t = original; if (t.isEmpty() && session.hasSong() && session.desk().measuring()) t = text("Measuring how loud the finished song will be\xe2\x80\xa6");
    const bool show = t.isNotEmpty(); if (t == messageText.words && show == messageText.isVisible()) return; messageText.set(t); messageText.setVisible(show); messageClose.setVisible(show && t == message); resized(); repaint();
}

void MainScreen::lookChanged() { if (auto* l = dynamic_cast<Look*>(&getLookAndFeel())) l->refresh(); sendLookAndFeelChange(); songOpened(); repaint(); }

// ---------------------------------------------------------------- files dropped on the window

void MainScreen::filesDropped(const juce::StringArray& f, int, int) { dropping = false; repaint(); take(f); }
void MainScreen::take(const juce::StringArray& names) {
    if (box && !box->mayClose()) return; juce::File song; juce::Array<juce::File> wavs; juce::StringArray others;
    for (auto& n : names) { juce::File f(n); if (f.isDirectory() && f.getChildFile("project.json").existsAsFile()) f = f.getChildFile("project.json"); if (f.hasFileExtension("mid;midi;json;zip")) { if (song == juce::File()) song = f; else others.add(f.getFileName()); } else if (f.hasFileExtension("wav")) wavs.add(f); else others.add(f.getFileName()); }
    if (!others.isEmpty()) said(text("\xe2\x80\x9c") + others.joinIntoString(text("\xe2\x80\x9d, \xe2\x80\x9c")) + text("\xe2\x80\x9d cannot be used. The program takes MIDI files, song files, ZIPs saved by the workbench, and recordings as WAV."));
    if (song != juce::File()) { auto b = std::make_unique<OpenBox>(session); juce::File v, o; for (auto& w : wavs) { const auto n = w.getFileNameWithoutExtension().toLowerCase(); const bool sung = n.contains("voc") || n.contains("voice") || n.contains("sing"); if (sung ? v == juce::File() : o != juce::File() && v == juce::File()) v = w; else if (o == juce::File()) o = w; } b->use(song, v, o); showBox(std::move(b)); return; }
    if (wavs.isEmpty()) return; const auto rest = session.fillMissing(wavs); if (rest.isEmpty()) { showBox(nullptr); return; }
    if (rest.size() > 1) said("One recording at a time, please: say what each one is. Separate tracks as parts of their own come in a later stage.");
    const auto forNew = [this](juce::File w) { juce::MessageManager::callAsync([safe = juce::Component::SafePointer<MainScreen>(this), w] { if (!safe) return; auto b = std::make_unique<OpenBox>(safe->session); b->use({}, w, {}); safe->showBox(std::move(b)); }); };
    showBox(std::make_unique<RecordingBox>(session, juce::File(rest[0]), forNew));
}
