#include "NoteEditor.h"

using namespace wb;

namespace {
double hundredth(double v) { return roundHalfUp(v * 100) / 100; }
}

NoteEditor::NoteEditor(Session& s, int partId) : session(s), id(partId), isDrums(s.song().find(partId)->lanes()), isVoice(s.song().find(partId)->isVoice()), gutter(isDrums && !s.song().find(partId)->kitSounds.empty() ? 92 : 58),
    hint(isDrums ? "Each row is one sound. Drag a hit to move it. Double-click an empty spot to add one. Drag across empty space to choose several." : "Drag a note to move it, or its right edge to change its length. Double-click an empty spot to add one. Drag across empty space to choose several.", lettering(14), true) {
    const juce::String name = text(part()->name);
    earlier.setButtonText("Earlier"); earlier.arrow = -1; later.setButtonText("Later"); later.arrow = 1; snapButton.setButtonText("Snap to beat"); remove.setButtonText("Delete"); softer.setButtonText("Softer"); louder.setButtonText("Louder");
    for (auto* b : { &earlier, &later, &snapButton, &remove, &softer, &louder }) { b->textSize = 14; b->setTitle(b->getButtonText()); addAndMakeVisible(b); }
    earlier.setTitle("Earlier"); later.setTitle("Later"); earlier.onClick = [this] { go(-bars); }; later.onClick = [this] { go(bars); };
    snap = !isVoice; snapButton.setToggleState(snap, juce::dontSendNotification); snapButton.onClick = [this] { snap = !snap; snapButton.setToggleState(snap, juce::dontSendNotification); }; snapButton.setTooltip("Notes move in whole steps, a quarter of a beat each");
    remove.onClick = [this] { cut(); }; softer.onClick = [this] { strength(-10); }; louder.onClick = [this] { strength(10); };
    for (int n : { 2, 4, 8 }) zoom.addItem(juce::String(n) + " bars", n); zoom.setSelectedId(4, juce::dontSendNotification); zoom.setTitle("Bars shown"); zoom.setHasFocusOutline(true); zoom.onChange = [this] { bars = zoom.getSelectedId(); go(0); }; addAndMakeVisible(zoom);
    if (isVoice) {
        word.setFont(lettering(14, Weight::strong)); word.setTitle("Word sung on this note"); word.setTextToShowWhenEmpty("Word", Colours::now().dim); word.setIndents(10, 9); word.setSelectAllWhenFocused(true); addAndMakeVisible(word);
        // the whole of what is typed into one note counts as one step for undo, and only if something is typed
        word.onTextChange = [this] { if (chosen.size() != 1) return; if (!wordGesture) wordGesture = session.newGesture(); for (auto& n : notes) if (n.tag == *chosen.begin()) n.word = plain(word.getText()); commit(wordGesture); };
        word.onFocusLost = [this] { if (wordGesture) { wordGesture = 0; session.endGesture(); } }; word.onReturnKey = word.onEscapeKey = [this] { grid.grabKeyboardFocus(); };
    }
    grid.setTitle(name + " notes. Arrow keys move the chosen notes, Delete removes them."); addAndMakeVisible(grid); addAndMakeVisible(where); addAndMakeVisible(hint); where.place = juce::Justification::centredLeft;
    if (part()->isRecording()) hint.words = "This part plays its recording, so changes to the notes are heard once you choose an instrument for it, in the list under its name. " + hint.words;
    countBars(); firstBar = (int) clampTo(std::max(0, timing().barAt(session.desk().position())), lowestBar, std::max(lowestBar, totalBars - bars));
    refresh(); setRange();
}

// Music before bar 1 can be reached too.
void NoteEditor::countBars() { totalBars = session.song().bars(); lowestBar = std::min(0, timing().barOfStep(timing().firstStep() + .01)); for (auto& n : notes) if (n.start < timing().firstStep()) lowestBar = std::min(lowestBar, timing().barOfStep(n.start)); }

void NoteEditor::refresh() {
    const Part* p = part(); if (!p || !p->notes || drag) return;
    notes = *p->notes; std::set<uint32_t> still; for (auto& n : notes) if (chosen.count(n.tag)) still.insert(n.tag); chosen = std::move(still);
    countBars(); firstBar = (int) clampTo(firstBar, lowestBar, std::max(lowestBar, totalBars - bars)); showChosen(); updateButtons(); grid.repaint();
}

// The rows shown: every note in view with three to spare on either side, and at least fifteen.
void NoteEditor::setRange() {
    if (isDrums) { if (const Part* p = part()) lanes = soundRows(*p, true); return; }
    double lo = 1000, hi = -1; const auto look = [&](bool all) { for (auto& n : notes) if (all || (n.start + n.length > firstStep() && n.start < firstStep() + stepsShown())) { lo = std::min(lo, n.pitch); hi = std::max(hi, n.pitch); } };
    look(false); if (hi < 0) look(true); if (hi < 0) return;
    low = (int) lo - 3; high = (int) hi + 3; while (high - low < 14) { high++; low--; }
}
void NoteEditor::showChosen() {
    if (isDrums) { setRange(); return; }
    for (auto& n : notes) if (chosen.count(n.tag)) { low = std::min(low, (int) n.pitch - 1); high = std::max(high, (int) n.pitch + 1); }
}
void NoteEditor::go(int by) { firstBar = (int) clampTo(firstBar + by, lowestBar, std::max(lowestBar, totalBars - bars)); setRange(); updateButtons(); grid.repaint(); }

void NoteEditor::follow() {
    const int b = timing().barAt(session.desk().position());
    if (session.desk().playing() && !drag && !band && (b < firstBar || b >= firstBar + bars)) { firstBar = (int) clampTo(b, lowestBar, std::max(lowestBar, totalBars - bars)); setRange(); updateButtons(); }
    grid.repaint();
}

int NoteEditor::rowOf(const Note& n) const { if (!isDrums) return high - (int) n.pitch; const int r = soundRow(lanes, n); return r < 0 ? -5 : r; }
double NoteEditor::pitchAt(double y) const { const int r = rowAt(y); return isDrums ? lanes[(size_t) r].pitch : high - r; }
// Another key plays its own sound: the one with the same number if it has that many, else its first
void NoteEditor::moveTo(Note& n, double pitch) const { n.pitch = pitch; if (n.take && !isDrums) if (const Part* p = part(); !p || std::none_of(p->kitSounds.begin(), p->kitSounds.end(), [&](auto& k) { return k.key == (int) std::lround(pitch) && k.take == n.take; })) n.take = 0; }

NoteEditor::Found NoteEditor::find(juce::Point<float> p) const {
    const double q = height() / rows();
    for (int i = (int) notes.size() - 1; i >= 0; i--) { const auto& n = notes[(size_t) i]; const double a = xOf(n.start), e = std::max(a + 6, xOf(n.start + shownLength(n))), y = yOf(n); if (p.x >= a - 2 && p.x <= e + 3 && p.y >= y && p.y <= y + q) return { i, !isDrums && p.x > e - std::min(9., (e - a) / 3) }; }
    return {};
}

void NoteEditor::updateButtons() {
    const Song& song = session.song(); earlier.setEnabled(firstBar > lowestBar); later.setEnabled(firstBar + bars < totalBars); for (auto* b : { &remove, &softer, &louder }) b->setEnabled(!chosen.empty());
    const auto s = song.shownSections(); where.set("Bars " + juce::String(firstBar + 1) + text("\xe2\x80\x93") + juce::String(firstBar + bars) + (s.empty() ? juce::String() : text(" \xc2\xb7 ") + text(s[(size_t) song.sectionAt(timing().secondsOfBar(firstBar) + .01)].name)));
    if (isVoice) { word.setEnabled(chosen.size() == 1); if (!word.hasKeyboardFocus(true) || !wordGesture) { juce::String w; if (chosen.size() == 1) for (auto& n : notes) if (n.tag == *chosen.begin()) w = text(n.word); if (word.getText() != w) word.setText(w, juce::dontSendNotification); } }
}

void NoteEditor::commit(int gesture) { session.editPart(id, [this](Part& p) { p.notes = makeNotes(notes); }, gesture); }
void NoteEditor::cut() { if (chosen.empty()) return; std::erase_if(notes, [this](auto& n) { return chosen.count(n.tag); }); chosen.clear(); commit(); }
void NoteEditor::strength(double by) { for (auto& n : notes) if (chosen.count(n.tag)) n.strength = clampTo(n.strength + by, 15, 125); commit(); }

int NoteEditor::heightFor(int w) const { return (w < 640 ? 96 : 48) + gridHeight() + 8 + hint.heightFor(w); }
void NoteEditor::resized() {
    auto r = getLocalBounds().reduced(margin, 0); const bool narrow = r.getWidth() < 640; auto bar = r.removeFromTop(40);
    const auto put = [&](juce::Component& c, int w) { c.setBounds(bar.removeFromLeft(w)); bar.removeFromLeft(8); };
    put(earlier, earlier.naturalWidth()); put(later, later.naturalWidth()); put(zoom, 92); if (narrow) { where.setBounds(bar); r.removeFromTop(8); bar = r.removeFromTop(40); }
    put(snapButton, snapButton.naturalWidth()); put(remove, remove.naturalWidth()); put(softer, softer.naturalWidth()); put(louder, louder.naturalWidth()); if (isVoice) put(word, 96); if (!narrow) where.setBounds(bar.withTrimmedLeft(4));
    r.removeFromTop(8); grid.setBounds(r.removeFromTop(gridHeight())); r.removeFromTop(6); hint.setBounds(r);
}

// ---------------------------------------------------------------- the grid itself

NoteEditor::Grid::Grid(NoteEditor& owner) : e(owner) { setWantsKeyboardFocus(true); setHasFocusOutline(true); setOpaque(false); }

void NoteEditor::Grid::paint(juce::Graphics& g) {
    const auto& c = Colours::now(); const double w = getWidth(), h = getHeight(), q = h / e.rows(); const Song& song = e.session.song(); const Part* p = e.part(); if (!p) return;
    const auto rect = [&](double x, double y, double rw, double rh) { g.fillRect((float) x, (float) y, (float) rw, (float) rh); };
    juce::Path round; round.addRoundedRectangle(getLocalBounds().toFloat(), 10); g.reduceClipRegion(round); g.fillAll(c.back); g.setFont(lettering(12, Weight::strong));
    static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int r = 0; r < e.rows(); r++) {
        const int pitch = e.high - r, k = ((pitch % 12) + 12) % 12; const bool black = !e.isDrums && (k == 1 || k == 3 || k == 6 || k == 8 || k == 10);
        if (e.isDrums ? r % 2 : black) { g.setColour(c.soft); rect(e.gutter, r * q, w - e.gutter, q); }
        if (e.isDrums || k == 0) { g.setColour(c.ink); g.drawFittedText(e.isDrums ? text(e.lanes[(size_t) r].name) : juce::String(names[k]) + juce::String(pitch / 12 - 1), juce::Rectangle<double>(5, r * q + q / 2 - 9, e.gutter - 7, 18).toNearestInt(), juce::Justification::centredLeft, 1, .7f); }
    }
    for (int b = e.firstBar; b <= e.firstBar + e.bars; b++) { const auto& t = song.timing.at(b); const double at = song.timing.stepOfBar(b), size = Timing::beatSteps(t.beats, t.unit); for (double s = 0; s < (b == e.firstBar + e.bars ? .5 : t.steps() - .01); s++) { const bool bar = s == 0, beat = std::fmod(s, size) == 0; if (!beat && e.bars > 4) continue; g.setColour(bar ? c.ink : c.line.withAlpha(beat ? .6f : .25f)); rect(e.xOf(at + s), 0, bar ? 1.5 : 1, h); } }
    const auto colour = partColour(*p);
    for (auto& n : e.notes) {
        const double a = e.xOf(n.start), z = e.xOf(n.start + e.shownLength(n)); if (z < e.gutter || a > w) continue; const double y = e.yOf(n), l = std::max(e.gutter, a); if (y < -1) continue;
        if (!e.isDrums) for (auto& k : p->kitSounds) if (!k.also.empty() && k.key == (int) std::lround(n.pitch) && k.take == n.take) { g.setColour(colour.withAlpha(.35f)); for (int other : k.also) { Note x = n; x.pitch = other; if (const double t = e.yOf(x); t > -q && t < h) rect(l, t + .5, std::max(3., z - l - 1), std::max(3., q - 1)); } }       // the other notes of a chord
        g.setColour(colour.withAlpha((float) (.5 + .5 * std::min(1., n.strength / 110)))); rect(l, y + .5, std::max(3., z - l - 1), std::max(3., q - 1));
        if (e.chosen.count(n.tag)) { g.setColour(c.ink); g.drawRect(juce::Rectangle<double>(l, y + .5, std::max(5., z - l - 1), std::max(5., q - 1)).toFloat(), 2.5f); }
        if (!n.word.empty() && z - l > 14) { g.setColour(c.back.getPerceivedBrightness() > .5f || n.strength > 40 ? kInk : c.ink); g.drawText(text(n.word), juce::Rectangle<double>(l + 4, y + q / 2 - 10, z - l + 26, 20).toFloat(), juce::Justification::centredLeft, false); }
    }
    if (e.band) { g.setColour(c.ink); juce::Path b, dashed; b.addRectangle(*e.band); const float dash[] = { 4, 4 }; juce::PathStrokeType(1.5f).createDashedStroke(dashed, b, dash, 2); g.fillPath(dashed); }
    if (const double x = e.xOf(song.timing.steps(e.session.desk().position())); x >= e.gutter && x <= w) { g.setColour(c.ink); rect(x, 0, 2, h); }
}

void NoteEditor::Grid::mouseMove(const juce::MouseEvent& m) { const auto f = e.find(m.position); setMouseCursor(f.index < 0 ? juce::MouseCursor::CrosshairCursor : f.edge ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor); }

void NoteEditor::Grid::mouseDown(const juce::MouseEvent& m) {
    if (m.getNumberOfClicks() > 1 && e.find(m.position).index < 0) return;          // the second press of a double-click
    const auto f = e.find(m.position);
    if (f.index < 0) { if (!m.mods.isShiftDown()) e.chosen.clear(); e.bandFrom = m.position; e.band = juce::Rectangle<float>(m.position, m.position); }
    else {
        const Note n = e.notes[(size_t) f.index]; if (m.mods.isShiftDown()) { if (!e.chosen.erase(n.tag)) e.chosen.insert(n.tag); } else if (!e.chosen.count(n.tag)) e.chosen = { n.tag };
        Drag d; d.from = m.position; d.edge = f.edge; d.tag = n.tag; for (auto& x : e.notes) if (e.chosen.count(x.tag)) d.was[x.tag] = x; e.drag = std::move(d);
        if (const auto* p = e.part()) e.session.previewNote(*p, n);
    }
    e.updateButtons(); repaint();
}

void NoteEditor::Grid::mouseDrag(const juce::MouseEvent& m) {
    if (e.band) { e.band = juce::Rectangle<float>(e.bandFrom, m.position); repaint(); return; }
    if (!e.drag) return;
    auto& d = *e.drag; if (!d.moved && std::abs(m.position.x - d.from.x) + std::abs(m.position.y - d.from.y) < 4) return; d.moved = true;
    double by = (m.position.x - d.from.x) / (getWidth() - e.gutter) * e.stepsShown(); if (e.snap) by = roundHalfUp(by);
    const double up = e.pitchAt(m.position.y) - e.pitchAt(d.from.y); const bool sameRow = e.rowAt(m.position.y) == e.rowAt(d.from.y);
    for (auto& n : e.notes) {
        const auto w = d.was.find(n.tag); if (w == d.was.end()) continue; const Note& o = w->second;
        if (d.edge) { n.length = std::max(e.snap ? .5 : .15, hundredth(o.length + by)); continue; }
        n.start = std::max(e.timing().firstStep(), hundredth(o.start + by));
        // a drum keeps its exact pitch unless it is dragged to another row, so high and low toms stay as they are
        n.pitch = o.pitch; n.take = o.take; if (!e.isDrums) e.moveTo(n, clampTo(o.pitch + up, 12, 108)); else if (d.was.size() == 1 && !sameRow) { const auto& row = e.lanes[(size_t) e.rowAt(m.position.y)]; n.pitch = row.pitch; n.take = std::max(0, row.take); }
    }
    repaint();
}

void NoteEditor::Grid::mouseUp(const juce::MouseEvent&) {
    if (e.band) {
        const auto b = *e.band; const double q = getHeight() / (double) e.rows(); e.band.reset();
        if (b.getWidth() > 4 || b.getHeight() > 4) for (auto& n : e.notes) { const double l = e.xOf(n.start), r = e.xOf(n.start + e.shownLength(n)), y = e.yOf(n); if (r > b.getX() && l < b.getRight() && y + q > b.getY() && y < b.getBottom()) e.chosen.insert(n.tag); }
        e.updateButtons(); repaint();
    } else if (e.drag) {
        const bool moved = e.drag->moved; const uint32_t tag = e.drag->tag; e.drag.reset();
        if (moved) { Note heard {}; for (auto& n : e.notes) if (n.tag == tag) heard = n; e.commit(); if (heard.length > 0) if (const auto* p = e.part()) e.session.previewNote(*p, heard); }
        repaint();
    }
}

void NoteEditor::Grid::mouseDoubleClick(const juce::MouseEvent& m) {
    if (m.position.x < e.gutter || e.find(m.position).index >= 0 || e.notes.size() > 200000) return;
    double s = e.stepAt(m.position.x); s = e.snap ? std::floor(s) : hundredth(s);
    Note fresh { std::max(e.timing().firstStep(), s), e.isDrums ? .5 : 2, e.pitchAt(m.position.y), 95 }; if (e.isDrums) fresh.take = std::max(0, e.lanes[(size_t) e.rowAt(m.position.y)].take); const Notes one = makeNotes({ fresh }); const Note n = one->front();
    e.notes.push_back(n); e.chosen = { n.tag }; e.band.reset(); e.commit(); if (const auto* p = e.part()) e.session.previewNote(*p, n);
}

bool NoteEditor::Grid::keyPressed(const juce::KeyPress& k) {
    const auto code = k.getKeyCode(); if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false;
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) { e.cut(); return true; }
    const double across = code == juce::KeyPress::leftKey ? -1 : code == juce::KeyPress::rightKey ? 1 : 0, up = code == juce::KeyPress::upKey ? 1 : code == juce::KeyPress::downKey ? -1 : 0;
    if ((across == 0 && up == 0) || e.chosen.empty()) return false;
    for (auto& n : e.notes) if (e.chosen.count(n.tag)) { n.start = std::max(e.timing().firstStep(), n.start + across * (e.snap ? 1 : .25)); if (!e.isDrums && up != 0) e.moveTo(n, clampTo(n.pitch + up * (k.getModifiers().isShiftDown() ? 12 : 1), 12, 108)); }
    e.commit(); return true;
}
