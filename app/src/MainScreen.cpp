#include "MainScreen.h"

using namespace wb;

// ---------------------------------------------------------------- the header

PlayButton::PlayButton() : juce::Button("Play") { setMouseClickGrabsKeyboardFocus(false); setHasFocusOutline(true); setMouseCursor(juce::MouseCursor::PointingHandCursor); setTitle("Play"); }
void PlayButton::paintButton(juce::Graphics& g, bool over, bool down) {
    const auto r = getLocalBounds().toFloat(); g.setColour(down ? kInk.brighter(.2f) : over ? kInk.brighter(.1f) : kInk); g.fillEllipse(r); const float u = r.getWidth() * 38 / 88 / 24; juce::Path p;
    if (playing) { p.addRectangle(5.f, 3.f, 5.f, 18.f); p.addRectangle(14.f, 3.f, 5.f, 18.f); } else p.addTriangle(6, 3, 22, 12, 6, 21);
    g.setColour(kYellow.withMultipliedAlpha(isEnabled() ? 1.f : .4f)); g.fillPath(p, juce::AffineTransform::scale(u).translated(r.getCentreX() - 12 * u, r.getCentreY() - 12 * u));
}

Header::Header(Session& s) : session(s) {
    for (auto* b : { &open, &save, &sound, &repeat, &stems, &compare, &finished }) { b->onHeader = true; addAndMakeVisible(b); }
    addAndMakeVisible(play); open.setTooltip("Puts this song away and makes room for another one. Nothing is lost: it stays in its folder, and you can go on with it later."); addAndMakeVisible(name); addAndMakeVisible(where); addAndMakeVisible(stripView); name.onHeader = where.onHeader = true; where.place = juce::Justification::centredLeft;
    stripView.setViewedComponent(&strip, false); stripView.setScrollBarsShown(false, false, false, true); stripView.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all); strip.setTitle("Jump to a section");
    play.onClick = [this] { session.playOrPause(); }; repeat.onClick = [this] { auto& d = session.desk(); d.setRepeat(!d.repeating()); refresh(); }; repeat.setTooltip("Plays the section you are in again and again");
    compare.onClick = [this] { auto& d = session.desk(); d.setCompare(!d.listening().compare); session.listeners.call(&Session::Listener::songChanged); }; compare.setTooltip("Swaps the built-in band for the original recording. The vocals stay.");
    stems.onClick = [this] { auto& d = session.desk(); d.setStems(!d.listening().stems); session.listeners.call(&Session::Listener::songChanged); }; stems.setTooltip("Plays the stems instead of the instruments, at the same place in the song. Press again to come back.");
    finished.onClick = [this] { auto& d = session.desk(); d.setAsFinished(!d.listening().asFinished); session.keepSetting("asFinished", d.listening().asFinished); session.listeners.call(&Session::Listener::soundsChanged); refresh(); }; finished.setTooltip("Plays at the loudness of the saved song. Off plays at the working level.");
}

void Header::rebuild() {
    const bool on = session.hasSong(); for (juce::Component* c : std::initializer_list<juce::Component*> { &open, &save, &play, &where, &repeat, &stripView }) c->setVisible(on);
    title = session.hasSong() ? text(session.song().title) : juce::String("Song Workbench"); name.set(title); sections.clear(); lit = -1; shown = session.hasSong() ? session.song().shownSections() : std::vector<Section>(); shownTiming = session.hasSong() ? session.song().timing : Timing();
    if (session.hasSong()) { const Song& song = session.song(); const auto all = song.shownSections(); for (size_t i = 0; i < all.size(); i++) { auto b = std::make_unique<Press>(text(all[i].name)); b->onHeader = b->quiet = true; b->textSize = 13; b->setTooltip(text(all[i].name)); b->setTitle("Jump to " + text(all[i].name)); b->onClick = [this, i] { session.seek(session.song().sectionStart((int) i)); }; strip.addAndMakeVisible(*b); sections.push_back(std::move(b)); } }
    refresh(); resized(); moved();
}
void Header::refresh() {
    if (session.hasSong() && (session.song().shownSections() != shown || !(session.song().timing == shownTiming))) { rebuild(); return; }
    const bool on = session.hasSong(); const auto& l = session.desk().listening(); play.playing = session.desk().playing(); play.setTitle(play.playing ? "Pause" : "Play"); play.setEnabled(on); play.repaint(); save.setEnabled(on); repeat.setEnabled(on); finished.setEnabled(on);
    repeat.setToggleState(session.desk().repeating(), juce::dontSendNotification); compare.setToggleState(l.compare, juce::dontSendNotification); finished.setToggleState(l.asFinished, juce::dontSendNotification); const bool made = on && std::any_of(session.song().parts.begin(), session.song().parts.end(), [](auto& p) { return (p.converted() || p.from) && p.playsSounds(); }); if (!made && l.stems) session.desk().setStems(false); stems.setToggleState(made && l.stems, juce::dontSendNotification); const bool can = on && session.song().hasOriginal, even = on && session.song().finish; const juce::String words = can && session.song().originalIsWhole ? "Hear the original mix" : "Hear the original band"; if (stems.isVisible() != made || compare.isVisible() != can || finished.isVisible() != even || compare.getButtonText() != words) { stems.setVisible(made); compare.setVisible(can); finished.setVisible(even); compare.setButtonText(words); compare.setTitle(words); compare.setTooltip(can && session.song().originalIsWhole ? "Swaps everything for the original mix, at the same place in the song. Press again to come back." : "Swaps the built-in band for the original recording. The vocals stay."); resized(); }
}
void Header::moved() {
    if (!session.hasSong()) { where.set({}); return; } const Song& s = session.song(); const double p = session.desk().position(); const auto all = s.shownSections(); const int k = s.sectionAt(p);
    where.set(clockText(p) + " of " + clockText(s.seconds) + (k < (int) all.size() && !s.sections.empty() ? text(" \xc2\xb7 ") + text(all[(size_t) k].name) : juce::String()) + ", bar " + juce::String(std::max(1, s.timing.barAt(p) + 1)));
    if (k != lit) { lit = k; for (size_t i = 0; i < sections.size(); i++) sections[i]->setToggleState((int) i == k, juce::dontSendNotification); if (k >= 0 && k < (int) sections.size() && strip.getWidth() > stripView.getWidth()) { const auto b = sections[(size_t) k]->getBounds(); if (b.getX() < stripView.getViewPositionX() || b.getRight() > stripView.getViewPositionX() + stripView.getWidth()) stripView.setViewPosition(b.getX() - 10, 0); } }
}

int Header::heightFor(int w) const { if (!session.hasSong()) return 18 + 44 + 20; const int in = w - 2 * sideFor(w); int buttons = open.naturalWidth() + save.naturalWidth() + sound.naturalWidth() + 24; const int t = widthOf(lettering(titleSize(w), Weight::title), title) + 24; const bool own = t + buttons > in; return 18 + (own ? (int) titleSize(w) + 14 + 44 : 44) + 16 + (in < 860 ? 44 + 6 : 0) + 44 + 8 + (w < 800 ? 48 : 52) + 20; }
void Header::resized() {
    const int w = getWidth(); if (w < 50) return; auto r = getLocalBounds().withTrimmedTop(18).withTrimmedBottom(20).reduced(sideFor(w), 0); const float size = titleSize(w); name.font = lettering(size, Weight::title);
    if (!session.hasSong()) { sound.setBounds(r.removeFromRight(sound.naturalWidth()).withHeight(44)); name.setBounds(r.withHeight(44).withSizeKeepingCentre(r.getWidth(), std::min(44, (int) size + 8))); return; }
    const int bw = open.naturalWidth() + save.naturalWidth() + sound.naturalWidth() + 24; const bool own = widthOf(name.font, title) + 24 + bw > r.getWidth(); auto top = r.removeFromTop(own ? (int) size + 14 : 44); name.setBounds(own ? top : top.withSizeKeepingCentre(top.getWidth(), (int) size + 8));
    if (own) { top = r.removeFromTop(44); for (auto* b : { &open, &save, &sound }) { b->setBounds(top.removeFromLeft(std::min(b->naturalWidth(), (r.getWidth() - 16) / 3))); top.removeFromLeft(8); } }
    else { name.setBounds(name.getBounds().withTrimmedRight(bw)); for (auto* b : { &sound, &save, &open }) { b->setBounds(top.removeFromRight(b->naturalWidth())); top.removeFromRight(8); } }
    r.removeFromTop(16); const bool small = w <= 620; const int round = small ? 68 : 88; play.setBounds(r.removeFromLeft(round).withSizeKeepingCentre(round, round)); r.removeFromLeft(small ? 12 : 18);
    auto line = r.removeFromTop(44); const bool below = getWidth() - 2 * sideFor(w) < 860; if (below) { where.setBounds(line); r.removeFromTop(6); line = r.removeFromTop(44); }
    std::vector<Press*> right { &repeat }; if (stems.isVisible()) right.push_back(&stems); if (compare.isVisible()) right.push_back(&compare); if (finished.isVisible()) right.push_back(&finished); int sum = -8; for (auto* b : right) sum += b->naturalWidth() + 8; const float squeeze = std::min(1.f, (float) line.getWidth() / (float) sum);
    auto spot = below ? line : line.removeFromRight(sum); for (auto* b : right) { b->setBounds(spot.removeFromLeft((int) ((float) b->naturalWidth() * squeeze))); spot.removeFromLeft(8); } if (!below) where.setBounds(line.withTrimmedRight(12).withSizeKeepingCentre(line.getWidth() - 12, 24)); else where.setBounds(where.getBounds().withSizeKeepingCentre(where.getWidth(), 24));
    r.removeFromTop(8); stripView.setBounds(r.removeFromTop(w < 800 ? 48 : 52)); placeSections();
}
void Header::placeSections() {
    const int n = (int) sections.size(), h = stripView.getHeight(); if (!n) { strip.setSize(0, h); return; } const Song& s = session.song(); const bool scroll = getWidth() < 800; int x = 0;
    if (scroll) { for (size_t i = 0; i < sections.size(); i++) sections[i]->setButtonText(text(shown[i].name)); for (auto& b : sections) { const int w = b->naturalWidth(12); b->setBounds(x, 0, w, h); x += w + 3; } strip.setSize(x - 3, h); return; }
    const double room = stripView.getWidth() - 3. * (n - 1); double at = 0; for (int i = 0; i < n; i++) { const double w = room * (s.sectionEnd(i) - s.sectionStart(i)) / std::max(.001, s.seconds); auto& b = *sections[(size_t) i]; b.setBounds(juce::roundToInt(at), 0, std::max(4, juce::roundToInt(at + w) - juce::roundToInt(at)), h); b.setButtonText(nameThatFits(text(shown[(size_t) i].name), b.textSize, b.getWidth())); at += w + 3; } strip.setSize(stripView.getWidth(), h);
}

// ---------------------------------------------------------------- the ruler and what belongs to it

TimeBar::TimeBar(Session& s, TimeView& v) : ruler(s, v), session(s), view(v) {
    for (juce::Component* c : std::initializer_list<juce::Component*> { &facts, &ruler, &out, &in, &whole }) addAndMakeVisible(c); for (auto* b : { &facts, &out, &in, &whole }) b->textSize = 14; out.setButtonText(text("\xe2\x88\x92")); in.setButtonText("+"); out.textSize = in.textSize = 18; out.setTitle("Zoom out"); in.setTitle("Zoom in"); out.setTooltip("Zoom out (Ctrl and the minus key)"); in.setTooltip("Zoom in (Ctrl and the plus key)"); whole.setTooltip("Show the whole song (Ctrl and 0)");
    const auto middle = [this] { const double p = session.desk().position(); return p >= view.from() && p <= view.to() ? p : (view.from() + view.to()) / 2; }; out.onClick = [this, middle] { view.zoom(.5, middle()); }; in.onClick = [this, middle] { view.zoom(2, middle()); }; whole.onClick = [this] { view.showWhole(); }; facts.setTooltip("Speed, bars and key. Press to correct them.");
}
void TimeBar::refresh() {
    if (!session.hasSong()) return; const Song& s = session.song(); juce::String t; if (session.hearing() & (Song::findSpeed | Song::findKey)) t = text("Listening\xe2\x80\xa6"); else { const double v = s.timing.steady() ? s.timing.feltSpeed() : s.bpm() * 4 / Timing::beatSteps(s.timing.beats(), s.timing.unit()); t = juce::String(v, std::abs(v - std::round(v)) < .05 ? 0 : 1) + " beats/min"; if (s.key.known()) t << ", " << text(s.key.name()).replace(" major", "").replace(" minor", " min"); if (s.guessedSpeed || s.guessedKey) t << " ?"; }
    facts.setButtonText(t); facts.setTitle(t); out.setEnabled(!view.isWhole()); whole.setEnabled(!view.isWhole()); ruler.refresh();
}
void TimeBar::resized() {
    auto r = getLocalBounds(); const bool narrow = PartRow::narrow(getWidth()); if (narrow) { ruler.setBounds(r.removeFromTop(Ruler::height)); r.removeFromTop(6); auto l = r.removeFromTop(38); facts.setBounds(l.removeFromLeft(190)); whole.setBounds(l.removeFromRight(whole.naturalWidth(10))); l.removeFromRight(8); in.setBounds(l.removeFromRight(44)); l.removeFromRight(8); out.setBounds(l.removeFromRight(44)); return; }
    const auto span = PartRow::laneSpan(getWidth()); ruler.setBounds(span.getStart(), 0, span.getLength(), Ruler::height); facts.setBounds(0, 0, 190, 38); auto l = juce::Rectangle<int>(span.getEnd() + 14, 0, getWidth() - span.getEnd() - 14, 38); out.setBounds(l.removeFromLeft(44)); l.removeFromLeft(8); in.setBounds(l.removeFromLeft(44)); l.removeFromLeft(8); whole.setBounds(l.removeFromLeft(whole.naturalWidth(10)));
}

// ---------------------------------------------------------------- without a song

DropHere::DropHere(Session& s) : session(s) { for (juce::Component* c : std::initializer_list<juce::Component*> { &heading, &about, &more, &files, &folder }) addAndMakeVisible(c); addChildComponent(goOn); heading.place = about.place = more.place = juce::Justification::centredTop; goOn.setTooltip("Opens the song you worked on before, as you left it"); goOn.onClick = [this] { session.goOn(); }; }
void DropHere::refresh() { const auto t = session.songBefore(); goOn.setButtonText(text("Go on with \xe2\x80\x9c") + t + text("\xe2\x80\x9d")); goOn.setTitle(goOn.getButtonText()); goOn.setVisible(t.isNotEmpty()); if (getWidth() > 0) resized(); }
int DropHere::heightFor(int w) const { const int in = std::min(600, w - 48); return 56 + 44 + 12 + about.heightFor(in) + 24 + 44 + 24 + more.heightFor(in) + 48 + (goOn.isVisible() ? 20 + 44 : 0); }
void DropHere::resized() {
    auto r = getLocalBounds(); if (goOn.isVisible()) { goOn.setBounds(r.removeFromBottom(44).withSizeKeepingCentre(std::min(goOn.naturalWidth(), r.getWidth()), 44)); r.removeFromBottom(20); } const int in = std::min(600, r.getWidth() - 48); r = r.withSizeKeepingCentre(in, r.getHeight()).withTrimmedTop(56);
    heading.setBounds(r.removeFromTop(44)); r.removeFromTop(12); about.setBounds(r.removeFromTop(about.heightFor(in))); r.removeFromTop(24); auto row = r.removeFromTop(44).withSizeKeepingCentre(files.naturalWidth() + 8 + folder.naturalWidth(), 44); files.setBounds(row.removeFromLeft(files.naturalWidth())); row.removeFromLeft(8); folder.setBounds(row); r.removeFromTop(24); more.setBounds(r.removeFromTop(more.heightFor(in)));
}
void DropHere::paint(juce::Graphics& g) {
    const auto& c = Colours::now(); auto r = getLocalBounds().toFloat(); if (goOn.isVisible()) r = r.withTrimmedBottom(64); r = r.reduced(2); g.setColour(lit ? kYellow.withAlpha(.35f) : c.soft); g.fillRoundedRectangle(r, 18);
    juce::Path p, dashed; p.addRoundedRectangle(r, 18); const float dash[] = { 9, 7 }; juce::PathStrokeType(2.5f).createDashedStroke(dashed, p, dash, 2); g.setColour(lit ? kFocus : c.dim); g.fillPath(dashed);
}

// ---------------------------------------------------------------- the window's contents

MainScreen::MainScreen(Session& s) : session(s), time(s), header(s), bar(s, time), whole(s) {
    addAndMakeVisible(bar); page.addAndMakeVisible(whole); time.onChange = [this] { bar.refresh(); for (auto& r : rows) r->viewChanged(); };
    setWantsKeyboardFocus(true); addAndMakeVisible(header); addAndMakeVisible(view); view.setViewedComponent(&page, false); view.setScrollBarsShown(true, false); view.setScrollBarThickness(12); addChildComponent(messageText); addChildComponent(messageClose); messageText.place = juce::Justification::centredLeft; messageClose.textSize = 14; messageClose.setTitle("Close this message"); messageClose.onClick = [this] { if (session.making().isNotEmpty()) session.stopMaking(); else session.say({}); };
    page.addAndMakeVisible(stylesHeading); page.addAndMakeVisible(stylesNote); page.addChildComponent(drop); drop.files.onClick = [this] { choose(false); }; drop.folder.onClick = [this] { choose(true); };
    for (auto& st : wb::styles()) { auto b = std::make_unique<Press>(text(st.name)); b->onClick = [this, &st] { session.edit([&](Song& x) { for (auto& p : x.parts) if (p.playsSounds() && *st.soundFor(p.role)) p.source().sound = st.soundFor(p.role); }); }; page.addAndMakeVisible(*b); styles.push_back(std::move(b)); }
    for (auto* b : { &speed, &sections, &make, &add }) page.addAndMakeVisible(b); page.addAndMakeVisible(likeStems); likeStems.setTooltip("Every part plays the instrument that was made to resemble its stem"); likeStems.onClick = [this] { session.edit([](Song& x) { for (auto& p : x.parts) if (p.playsSounds() && p.ownSound()) p.source().sound = p.ownSound(); }); }; speed.onClick = [this] { openPanel(1); }; sections.onClick = [this] { openPanel(2); }; make.onClick = [this] { session.makeInstruments(); }; bar.facts.onClick = [this] { if (panelOpen != 1) openPanel(1); view.setViewPosition(0, 0); }; add.onClick = [this] { addPart(); };
    speed.setTooltip("See and correct how fast the song is, where its bars are, and its key"); sections.setTooltip("Name, add, move and remove sections such as verse and chorus"); make.setTooltip("Writes down the notes of every stem that has none yet, and makes an instrument for it"); add.setTooltip("Another recording, or an empty part to write notes in");
    for (auto* b : { &undo, &redo, &remove, &about }) page.addAndMakeVisible(b); page.addAndMakeVisible(saved); saved.place = juce::Justification::centredLeft; undo.setTooltip("Ctrl+Z"); redo.setTooltip("Ctrl+Shift+Z");
    undo.onClick = [this] { session.undo(); }; redo.onClick = [this] { session.redo(); }; about.onClick = [this] { showBox(std::make_unique<AboutBox>()); };
    remove.onClick = [this] { if (!sure) { sure = true; removeLabel(); startTimer(4000); return; } stopTimer(); sure = false; session.remove(); removeLabel(); };
    header.open.onClick = [this] { session.close(); }; header.save.onClick = [this] { showBox(std::make_unique<SaveBox>(session)); }; header.sound.onClick = [this] { showBox(std::make_unique<SoundBox>(session)); };
    session.listeners.add(this); songOpened();
}
MainScreen::~MainScreen() { session.listeners.remove(this); }

void MainScreen::paint(juce::Graphics& g) { g.fillAll(Colours::now().back); if (messageText.isVisible()) { g.setColour(Colours::now().soft); g.fillRect(0, header.getBottom(), getWidth(), view.getY() - header.getBottom()); } }
void MainScreen::paintOverChildren(juce::Graphics& g) { if (!dropping) return; g.setColour(kFocus); g.drawRect(getLocalBounds(), 5); }

void MainScreen::resized() {
    const int w = getWidth(); if (w < 50) return; auto r = getLocalBounds(); header.setBounds(r.removeFromTop(header.heightFor(w))); header.resized();
    if (messageText.isVisible()) { const int side = Header::sideFor(w), bw = messageClose.naturalWidth(), tw = w - 2 * side - bw - 14, h = std::max(40, messageText.heightFor(tw)); auto m = r.removeFromTop(h + 16).reduced(side, 8); messageClose.setBounds(m.removeFromRight(bw).withSizeKeepingCentre(bw, 40)); messageText.setBounds(m.withTrimmedRight(14)); }
    bar.setVisible(session.hasSong()); if (session.hasSong()) { const int side = Header::sideFor(w); r.removeFromTop(10); bar.setBounds(r.removeFromTop(bar.heightFor(rowsWidth())).withX(side).withWidth(rowsWidth())); r.removeFromTop(4); bar.refresh(); }
    view.setBounds(r); layPage(); if (box) box->setBounds(getLocalBounds());
}
int MainScreen::rowsWidth() const { const int side = Header::sideFor(getWidth()), bars = view.getScrollBarThickness(); return std::max(300, getWidth() - bars - side - std::max(0, side - bars)); }
void MainScreen::layPage() {
    const bool built = session.hasSong() && std::any_of(session.song().parts.begin(), session.song().parts.end(), [](auto& p) { return p.playsSounds(); });
    drop.setVisible(!session.hasSong()); for (juce::Component* c : std::initializer_list<juce::Component*> { &undo, &redo, &remove, &speed, &sections, &add, &whole, &saved }) c->setVisible(session.hasSong()); make.setVisible(session.canMakeInstruments()); likeStems.setVisible(built && std::any_of(session.song().parts.begin(), session.song().parts.end(), [](auto& p) { return p.playsSounds() && p.ownSound(); })); stylesHeading.setVisible(built); stylesNote.setVisible(built); for (auto& b : styles) b->setVisible(built);
    const int side = Header::sideFor(getWidth()), in = rowsWidth(); int y = 14;
    if (!session.hasSong()) { const int w = std::min(in, 860); drop.setBounds(side + (in - w) / 2, 28, w, drop.heightFor(w)); about.setBounds(side + (in - about.naturalWidth()) / 2, drop.getBottom() + 20, about.naturalWidth(), 44); page.setSize(view.getWidth(), about.getBottom() + 40); return; }
    { Flow f({ side, y, in, 0 }, true); f.add(speed, 42); f.add(sections, 42); f.add(make, 42); f.add(add, 42); y += f.height() + 10; } if (panel) { const int h = panel->heightFor(in); panel->setBounds(side, y, in, h); y += h + 12; }
    int x = 0; if (built) { stylesHeading.setBounds(side, y, in, 26); y += 28; stylesNote.setBounds(side, y, in, stylesNote.heightFor(in)); y = stylesNote.getBottom() + 8; std::vector<Press*> all; if (likeStems.isVisible()) all.push_back(&likeStems); for (auto& b : styles) all.push_back(b.get()); for (auto* b : all) { const int bw = b->naturalWidth(); if (x + bw > in && x > 0) { x = 0; y += 52; } b->setBounds(side + x, y, bw, 44); x += bw + 8; } y += 44 + 16; }
    for (auto& r : rows) { const int h = r->heightFor(in); r->setBounds(side, y, in, h); y += h; } { const int h = whole.heightFor(in); whole.setBounds(side, y, in, h); y += h; } y += 14; x = 0;
    for (auto* b : { &undo, &redo, &remove, &about }) { const int bw = b->naturalWidth(); if (x + bw > in && x > 0) { x = 0; y += 52; } b->setBounds(side + x, y, bw, 44); x += bw + 8; }
    if (x + 300 > in) { y += 50; x = 0; } saved.setBounds(side + x + 4, y + 11, in - x - 4, 24); page.setSize(view.getWidth() - 0, y + 44 + 40);
}

bool MainScreen::shortcut(const juce::KeyPress& k) {
    if (k.isKeyCode(juce::KeyPress::tabKey)) { Look::keyboardUsed(); return false; }
    if (box) return box->keyPressed(k); const auto m = k.getModifiers(); const int code = k.getKeyCode();
    if (code == juce::KeyPress::spaceKey && !m.isAnyModifierKeyDown()) { session.playOrPause(); return true; }
    if (m.isCommandDown() && !m.isAltDown() && (code == 'Z' || code == 'z')) { if (m.isShiftDown()) session.redo(); else session.undo(); return true; }
    if (m.isCommandDown() && !m.isAltDown() && (code == 'Y' || code == 'y')) { session.redo(); return true; }
    if (session.hasSong() && m.isCommandDown() && !m.isAltDown()) { const double p = session.desk().position(), at = p >= time.from() && p <= time.to() ? p : (time.from() + time.to()) / 2; const auto c = k.getTextCharacter(); if (c == '+' || c == '=' || code == juce::KeyPress::numberPadAdd || code == '=' || code == '+') { time.zoom(2, at); return true; } if (c == '-' || code == '-' || code == juce::KeyPress::numberPadSubtract) { time.zoom(.5, at); return true; } if (c == '0' || code == '0' || code == juce::KeyPress::numberPad0) { time.showWhole(); return true; } }
    if ((code == 'T' || code == 't') && !m.isAnyModifierKeyDown() && panelOpen == 1) if (auto* q = dynamic_cast<SpeedPanel*>(panel.get())) return q->tapped();
    return false;
}

// a message without the lines that send you to the panel that is open
static juce::String withoutPointer(const juce::String& s) { auto l = juce::StringArray::fromLines(s); for (int i = l.size(); --i >= 0;) if (l[i].contains("Compare with the original mix")) l.remove(i); return l.joinIntoString("\n"); }
void MainScreen::openPanel(int which) {
    panel.reset(); panelOpen = panelOpen == which ? 0 : which; if (panelOpen == 1) panel = std::make_unique<SpeedPanel>(session); else if (panelOpen == 2) panel = std::make_unique<SectionsPanel>(session); else if (panelOpen == 3) panel = std::make_unique<CheckPanel>(session);
    if (panel) { page.addAndMakeVisible(*panel); if (panelOpen == 3 && !session.findingsFit() && !session.hearing()) session.hear(Song::findPlaces); panel->onHeight = [this] { layPage(); }; } else if (session.desk().listening().missing) session.desk().setMissing(false);
    if (panelOpen == 3 && message.contains("Compare with the original mix")) session.say(withoutPointer(message));     // it asked for this panel
    speed.setToggleState(panelOpen == 1, juce::dontSendNotification); sections.setToggleState(panelOpen == 2, juce::dontSendNotification);  layPage(); if (session.hasSong()) songChanged();
}
void MainScreen::addPart() {
    juce::PopupMenu m; m.addItem(1, text("Stems or other recordings\xe2\x80\xa6")); juce::PopupMenu empty; for (int i = 0; i < roleCount; i++) empty.addItem(10 + i, startFor((Role) i).label); m.addSubMenu("An empty part, to write notes in", empty); if (session.song().hasStems()) m.addItem(2, text("Compare with the original mix\xe2\x80\xa6"), true, panelOpen == 3);
    m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&add), [safe = juce::Component::SafePointer<MainScreen>(this)](int r) {
        if (!safe || r == 0) return; if (r == 2) { safe->openPanel(3); return; } if (r == 1) { safe->showBox(std::make_unique<OpenBox>(safe->session)); return; } const Role role = (Role) (r - 10); int id = 0;
        safe->session.edit([&](Song& s) { const auto& d = startFor(role); Part p; p.id = id = s.newId(); p.name = d.label; for (int n = 2; std::any_of(s.parts.begin(), s.parts.end(), [&](auto& q) { return q.name == p.name; }); n++) p.name = d.label + (" " + std::to_string(n)); p.role = role; const bool stems = s.hasStems(); p.volume = d.volume; p.pump = stems ? 0 : d.pump; p.space = d.space; p.notes = makeNotes({}); p.source().sound = p.isVoice() ? "voice-guide" : wb::styles()[0].soundFor(role); s.parts.push_back(std::move(p)); });
        safe->toggleRow(id); });
}

void MainScreen::showBox(std::unique_ptr<Box> b) {
    box = std::move(b); if (!box) { header.setEnabled(true); view.setEnabled(true); grabKeyboardFocus(); return; }
    box->onClose = [this] { juce::MessageManager::callAsync([safe = juce::Component::SafePointer<MainScreen>(this), was = juce::Component::SafePointer<Box>(box.get())] { if (safe && was && safe->box.get() == was.getComponent()) safe->showBox(nullptr); }); };
    addAndMakeVisible(*box); box->setBounds(getLocalBounds()); box->toFront(false); if (auto* f = box->first()) f->grabKeyboardFocus(); else box->grabKeyboardFocus();
}

void MainScreen::removeLabel() { remove.setButtonText(sure ? "Press again to remove this song" : "Remove this song"); remove.setTitle(remove.getButtonText()); layPage(); }
void MainScreen::timerCallback() { stopTimer(); sure = false; removeLabel(); }

void MainScreen::toggleRow(int id) { openPart = openPart == id ? 0 : id; for (auto& r : rows) r->setOpen(r->id == openPart); layPage(); for (auto& r : rows) if (r->id == openPart) { const int y = view.getViewPositionY(), h = view.getHeight(); if (r->getBottom() > y + h) view.setViewPosition(0, std::min(r->getY() - 8, r->getBottom() - h + 8)); if (r->getY() < view.getViewPositionY()) view.setViewPosition(0, r->getY() - 8); } }

// ---------------------------------------------------------------- news from the session

void MainScreen::songOpened() {
    if (openFolder != session.currentFolder()) { openPart = 0; openFolder = session.currentFolder(); view.setViewPosition(0, 0); time.songOpened(); if (panelOpen) { const int was = panelOpen; panelOpen = 0; panel.reset(); if (was == 1 || was == 2) openPanel(was); else openPanel(0); } }
    rows.clear(); const bool compact = session.hasSong() && session.song().parts.size() > 8; if (session.hasSong()) for (auto& p : session.song().parts) { rows.push_back(std::make_unique<PartRow>(session, time, p.id, compact, [this](int id) { toggleRow(id); })); page.addAndMakeVisible(*rows.back()); }
    bool still = false; for (auto& r : rows) if (r->id == openPart) { r->setOpen(true); still = true; } if (!still) openPart = 0;
    for (auto& b : styles) b->setEnabled(session.hasSong()); header.rebuild(); sure = false; stopTimer(); if (!session.hasSong()) drop.refresh(); removeLabel(); resized(); songChanged(); soundsChanged();
}
void MainScreen::songChanged() {
    if (!session.hasSong()) { header.refresh(); return; } for (auto& r : rows) r->refresh(); header.refresh(); bar.refresh(); whole.refresh(); if (panel) panel->refresh(); layPage(); showMessage(); undo.setEnabled(session.canUndo()); redo.setEnabled(session.canRedo()); const auto& all = wb::styles(); for (size_t i = 0; i < styles.size(); i++) styles[i]->setToggleState(session.hasSong() && session.song().holdsStyle(all[i]), juce::dontSendNotification); { bool any = false, every = true; for (auto& p : session.song().parts) if (p.playsSounds()) { any = true; every = every && isOwn(p.source().sound); } likeStems.setToggleState(any && every, juce::dontSendNotification); }
    const auto t = session.savedMessage(); saved.error = t != "Your changes are kept automatically."; saved.set(session.hasSong() ? t : juce::String());
}
void MainScreen::soundsChanged() { for (auto& r : rows) r->soundsChanged(); whole.refresh(); header.refresh(); showMessage(); }
void MainScreen::moved() { header.moved(); if (session.hasSong()) { if (session.desk().playing()) time.follow(session.desk().position()); bar.ruler.moved(); if (panel) panel->moved(); } for (auto& r : rows) r->moved(); }
void MainScreen::said(const juce::String& s) { message = panelOpen == 3 ? withoutPointer(s) : s; showMessage(); }        // no need to point at a panel that is open
void MainScreen::showMessage() {
    const bool working = session.hasSong() && session.making().isNotEmpty(); juce::String t = message, original; if (session.hasSong() && session.song().hasOriginal && (session.desk().listening().compare || !session.desk().originalState().waiting)) original = text(session.desk().originalState().message);
    if (t.isEmpty()) t = original; if (t.isEmpty() && session.hasSong() && session.desk().measuring()) t = text("Measuring how loud the finished song will be\xe2\x80\xa6"); if (t.isEmpty() && session.hasSong() && session.hearing() && !working) { const int f = session.hearing(); juce::StringArray w; if (f & Song::findSpeed) w.add("speed and bars"); if (f & Song::findKey) w.add("key"); if (f & Song::findSections) w.add("sections"); juce::String all = w.joinIntoString(", "); if (w.size() > 1) all = w.joinIntoString(", ", 0, w.size() - 1) + " and " + w[w.size() - 1];
        t = "Listening to the stems to " + (w.isEmpty() ? juce::String() : "work out " + all) + (f & Song::findPlaces ? juce::String(w.isEmpty() ? "" : ", and to ") + "check whether they line up" : juce::String()) + text(". You can play the song meanwhile\xe2\x80\xa6"); }
    if (working) t = (message.isEmpty() ? juce::String() : message + "\n") + "Turning the stems into instruments. " + session.making() + " You can play the stems meanwhile.";
    const bool show = t.isNotEmpty(); if (t == messageText.words && show == messageText.isVisible()) return; messageText.set(t); messageText.setVisible(show); messageClose.setButtonText(working ? "Stop" : "Close"); messageClose.setTitle(working ? "Stop making instruments" : "Close this message"); messageClose.setVisible(show && (working || t == message)); resized(); repaint();
}

void MainScreen::lookChanged() { if (auto* l = dynamic_cast<Look*>(&getLookAndFeel())) l->refresh(); sendLookAndFeelChange(); songOpened(); repaint(); }

// ---------------------------------------------------------------- files dropped on the window

void MainScreen::filesDropped(const juce::StringArray& f, int, int) { dropping = false; drop.over(false); repaint(); take(f); }
void MainScreen::choose(bool wholeFolder) {
    chooser = OpenBox::chooserFor(session, wholeFolder); chooser->launchAsync(OpenBox::chooserKind(wholeFolder), [this](const juce::FileChooser& c) { juce::StringArray all; for (auto& f : c.getResults()) all.add(f.getFullPathName()); if (!all.isEmpty()) take(all); });
}
void MainScreen::take(const juce::StringArray& names) {
    if (box && !box->mayClose()) return; juce::StringArray rest; juce::Array<juce::File> sounds; for (auto& n : names) { juce::File f(n); if (f.hasFileExtension("wav;flac")) sounds.add(f); else rest.add(n); }
    rest.addArray(session.fillMissing(sounds)); if (rest.isEmpty()) { showBox(nullptr); return; }             // recordings that the open song was waiting for
    auto* open = dynamic_cast<OpenBox*>(box.get()); if (!open) { auto b = std::make_unique<OpenBox>(session); open = b.get(); showBox(std::move(b)); } open->look(rest);
}
