#include "PartRow.h"

using namespace wb;

// ---------------------------------------------------------------- the picture

Lane::Lane(Session& s, int part) : session(s), id(part) { setTooltip("Click to jump here"); setTitle(text(s.song().find(part)->name) + ", picture of the part"); setMouseCursor(juce::MouseCursor::PointingHandCursor); addAndMakeVisible(line); }

void Lane::setHeard(bool h) { if (h != heard) { heard = h; repaint(); } }
void Lane::resized() { refresh(); showPosition(); }
void Lane::showPosition() { const double f = session.song().seconds > 0 ? session.desk().position() / session.song().seconds : 0; line.setBounds(juce::roundToInt(f * getWidth()), 0, 2, getHeight()); }
void Lane::mouseUp(const juce::MouseEvent& e) { if (getLocalBounds().contains(e.getPosition())) session.seek((double) e.x / getWidth() * session.song().seconds); }

void Lane::refresh() {
    const Song& song = session.song(); const Part* p = song.find(id); if (!p || getWidth() < 2 || getHeight() < 2) return;
    const auto& state = session.desk().state(id); if (const auto m = text(state.message); m != message) { message = m; repaint(); }
    const auto* screen = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds()); const float d = juce::jlimit(1.f, 3.f, screen ? (float) screen->scale : 1.f);
    const Drawn now { p->notes, p->notes ? Audio() : state.audio, song.step(), song.seconds, juce::roundToInt((float) getWidth() * d), juce::roundToInt((float) getHeight() * d) }; if (now == drawn) return; drawn = now;
    picture = juce::Image(juce::Image::ARGB, now.width, now.height, true); juce::Graphics g(picture); g.addTransform(juce::AffineTransform::scale(d)); const double w = getWidth(), h = getHeight(); const auto colour = partColour(*p);
    if (p->notes && !p->notes->empty()) {
        double lo = 127, hi = 0; for (auto& n : *p->notes) { lo = std::min(lo, n.pitch); hi = std::max(hi, n.pitch); }
        const Drum order[] = { Drum::crash, Drum::ride, Drum::openHat, Drum::hat, Drum::shaker, Drum::tom, Drum::rim, Drum::clap, Drum::snare, Drum::kick }; std::vector<Drum> used;
        if (p->isDrums()) for (auto k : order) if (std::any_of(p->notes->begin(), p->notes->end(), [k](auto& n) { return drumFor(n.pitch) == k; })) used.push_back(k);
        const double rows = p->isDrums() ? (double) used.size() : hi - lo + 1, q = (h - 10) / rows, perStep = song.step() / song.seconds * w;
        for (auto& n : *p->notes) { const double y = p->isDrums() ? (double) (std::find(used.begin(), used.end(), drumFor(n.pitch)) - used.begin()) : hi - n.pitch; g.setColour(colour.withAlpha((float) (.45 + .55 * std::min(1., n.strength / 110)))); g.fillRect((float) (n.start * perStep), (float) (5 + y * q), (float) std::max(1., (p->isDrums() ? .5 : n.length) * perStep), (float) std::max(1.5, q - .5)); }
    } else if (!p->notes && now.audio) {
        const auto& x = now.audio->left; const double each = song.seconds * now.audio->rate / (w * d); const int step = std::max(1, (int) (now.audio->rate / 2000)); g.setColour(colour); g.addTransform(juce::AffineTransform::scale(1 / d));
        for (int i = 0; i < picture.getWidth(); i++) { float m = 0; for (auto j = (size_t) (i * each); j < (size_t) ((i + 1) * each) && j < x.size(); j += (size_t) step) m = std::max(m, std::abs(x[j])); const double y = std::min(1., m * 1.6) * h * d * .46; g.fillRect((float) i, (float) (h * d / 2 - y), 1.f, (float) std::max(1., y * 2)); }
    }
    repaint();
}

void Lane::paint(juce::Graphics& g) {
    const auto& c = Colours::now(); juce::Path r; r.addRoundedRectangle(getLocalBounds().toFloat(), 10); g.reduceClipRegion(r); g.setOpacity(1); g.fillAll(c.soft.withAlpha(heard ? 1.f : .5f));
    g.setOpacity(heard ? 1.f : .35f); if (picture.isValid()) g.drawImage(picture, getLocalBounds().toFloat());
    if (message.isNotEmpty()) { g.setFont(lettering(13, Weight::strong)); const auto a = getLocalBounds().reduced(8, 5); const int w = std::min(a.getWidth(), widthOf(g.getCurrentFont(), message) + 12); const auto box = a.withTop(a.getBottom() - 20).withWidth(w); g.setColour(c.soft.withAlpha(.88f)); g.fillRoundedRectangle(box.toFloat(), 4); g.setColour(c.dim); g.drawText(message, box.reduced(5, 0), juce::Justification::centredLeft, true); }
}

// ---------------------------------------------------------------- the row

PartRow::PartRow(Session& s, int part, std::function<void(int)> toggle) : id(part), session(s), lane(s, part), mute("Mute"), solo("Solo"), more("More") {
    const Part& p = *s.song().find(part); const juce::String name = text(p.name); setTitle(name); addAndMakeVisible(lane);
    if (p.notes) {
        std::vector<SoundGroup> groups = soundGroups(); const std::string first = startFor(p.role).family; std::stable_sort(groups.begin(), groups.end(), [&](auto& a, auto& b) { return (a.prefix == first) > (b.prefix == first); }); int n = 0;
        for (auto& g : groups) { if (p.isDrums() != (std::string(g.prefix) == "drums-")) continue; sound.addSectionHeading(text(g.name)); for (auto& r : recipes()) { n++; if (std::string(r.id).rfind(g.prefix, 0) == 0) sound.addItem(text(r.name), (int) (&r - recipes().data()) + 1); } }
        sound.setTitle(name + " sound"); sound.setHasFocusOutline(true); sound.setMouseClickGrabsKeyboardFocus(false); sound.onChange = [this] { const int i = sound.getSelectedId(); if (i > 0) session.editPart(id, [&](Part& q) { q.source().sound = recipes()[(size_t) i - 1].id; }); }; addAndMakeVisible(sound);
    }
    prepareSlider(volume, name + " volume", -24, 14, .5); link(volume, [](Part& q) -> double& { return q.volume; }); volume.setTooltip("Volume"); volume.setTextValueSuffix(" dB"); addAndMakeVisible(volume);
    for (auto* b : { &mute, &solo, &more }) { b->textSize = 14; addAndMakeVisible(b); }
    mute.setTitle("Mute " + name); solo.setTitle("Hear only " + name); more.setTitle("More for " + name); solo.setTooltip("Hear only this part"); more.setTooltip(p.notes ? "Tone, space, pump and notes" : "Tone, space and pump");
    mute.onClick = [this] { session.editPart(id, [](Part& q) { q.muted = !q.muted; }); };
    solo.onClick = [this] { auto& d = session.desk(); d.setSolo(d.listening().solo == id ? 0 : id); session.listeners.call(&Session::Listener::songChanged); };
    more.onClick = [this, toggle] { toggle(id); };
    refresh();
}

// One drag of a slider is one step for undo. Each press of an arrow key is one step too.
void PartRow::link(juce::Slider& s, std::function<double&(Part&)> value) {
    s.onDragStart = [this] { gesture = session.newGesture(); }; s.onDragEnd = [this] { gesture = 0; session.endGesture(); };
    s.onValueChange = [this, &s, value] { session.editPart(id, [&](Part& p) { value(p) = s.getValue(); }, gesture); };
}

void PartRow::refresh() {
    const Part* p = session.song().find(id); if (!p) return; const auto& listen = session.desk().listening();
    if (p->notes) { const int k = (int) (&recipeFor(p->source().sound) - recipes().data()) + 1; if (sound.getSelectedId() != k) sound.setSelectedId(k, juce::dontSendNotification); }
    if (!volume.isMouseButtonDown()) volume.setValue(p->volume, juce::dontSendNotification);
    mute.setToggleState(p->muted, juce::dontSendNotification); solo.setToggleState(listen.solo == id, juce::dontSendNotification); lane.setHeard(heard(session.song(), *p, listen));
    Part copy = *p; for (auto& k : knobs) if (!k.slider->isMouseButtonDown()) k.slider->setValue(k.value(copy), juce::dontSendNotification);
    lane.refresh(); if (editor) editor->refresh();
}
void PartRow::soundsChanged() { lane.refresh(); lane.showPosition(); }
void PartRow::moved() { lane.showPosition(); if (editor) editor->follow(); }

void PartRow::setOpen(bool o) {
    if (o == open) return; open = o; more.setButtonText(open ? "Close" : "More"); knobs.clear(); editor.reset(); const Part& p = *session.song().find(id);
    if (open) {
        const auto add = [&](const char* n, const char* a, const char* b, double lo, double hi, double step, std::function<double&(Part&)> v) { Knob k; k.name = n; k.low = a; k.high = b; k.value = v; k.slider = std::make_unique<juce::Slider>(); prepareSlider(*k.slider, text(p.name) + ", " + n, lo, hi, step); link(*k.slider, v); addAndMakeVisible(*k.slider); knobs.push_back(std::move(k)); };
        add("Tone", "Darker", "Brighter", -1, 1, .05, [](Part& q) -> double& { return q.tone; }); add("Space", "Close", "Far away", 0, 1, .02, [](Part& q) -> double& { return q.space; });
        if (!p.isDrums()) add("Pump with the beat", "None", "A lot", 0, 14, .5, [](Part& q) -> double& { return q.pump; });
        if (p.notes) { editor = std::make_unique<NoteEditor>(session, id); addAndMakeVisible(*editor); }
        refresh();
    }
    resized(); repaint();
}

int PartRow::heightFor(int w) const {
    int h = w < narrowBelow ? 10 + 64 + 6 + 64 + 6 + 40 + 10 : 10 + 72 + 10;
    if (open) { const int inner = w - 28, columns = knobColumns(inner), lines = ((int) knobs.size() + columns - 1) / columns; h += 14 + lines * 84 + 14 + (editor ? 12 + editor->heightFor(inner) : 0) + 6; }
    return h;
}
void PartRow::resized() {
    auto r = getLocalBounds().withTrimmedTop(10); const int bm = mute.naturalWidth(11), bs = solo.naturalWidth(11), bo = std::max(more.naturalWidth(11), 62), buttons = bm + bs + bo + 16; const auto place = [&](juce::Rectangle<int> a) { a = a.withSizeKeepingCentre(a.getWidth(), 44); mute.setBounds(a.removeFromLeft(bm)); a.removeFromLeft(8); solo.setBounds(a.removeFromLeft(bs)); a.removeFromLeft(8); more.setBounds(a.removeFromLeft(bo)); };
    const auto naming = [&](juce::Rectangle<int> a) { a = a.withSizeKeepingCentre(a.getWidth(), 64); nameArea = a.removeFromTop(24); sound.setBounds(a.removeFromBottom(38)); };
    if (getWidth() < narrowBelow) {
        auto top = r.removeFromTop(64); place(top.removeFromRight(buttons)); top.removeFromRight(14); naming(top); r.removeFromTop(6); lane.setBounds(r.removeFromTop(64)); r.removeFromTop(6); auto v = r.removeFromTop(40); volumeLabel = v.removeFromLeft(70); volume.setBounds(v);
    } else {
        auto top = r.removeFromTop(72); naming(top.removeFromLeft(190)); top.removeFromLeft(14); place(top.removeFromRight(buttons)); top.removeFromRight(14); auto v = top.removeFromRight(130); top.removeFromRight(14); lane.setBounds(top.withSizeKeepingCentre(top.getWidth(), 64)); v = v.withSizeKeepingCentre(130, 56); volumeLabel = v.removeFromTop(18); volume.setBounds(v);
    }
    r.removeFromTop(10); moreArea = {}; if (!open) return;
    moreArea = r.withTrimmedBottom(6); r = moreArea.reduced(14); const int columns = knobColumns(r.getWidth()), each = (r.getWidth() - 22 * (columns - 1)) / columns, lines = ((int) knobs.size() + columns - 1) / columns; auto k = r.removeFromTop(lines * 84);
    for (size_t i = 0; i < knobs.size(); i++) { knobs[i].place = { k.getX() + (int) i % columns * (each + 22), k.getY() + (int) i / columns * 84, each, 84 }; knobs[i].slider->setBounds(knobs[i].place.withTrimmedTop(22).withHeight(38)); }
    if (editor) { r.removeFromTop(12); editor->setBounds(r); }
}
void PartRow::paint(juce::Graphics& g) {
    const auto& c = Colours::now(); const Part* p = session.song().find(id); if (!p) return; g.setColour(c.line); g.fillRect(0.f, 0.f, (float) getWidth(), 1.5f);
    g.setColour(partColour(*p)); g.fillRoundedRectangle(nameArea.withWidth(14).withSizeKeepingCentre(14, 14).toFloat(), 4); g.setColour(c.ink); g.setFont(lettering(16, Weight::heavy)); g.drawFittedText(text(p->name), nameArea.withTrimmedLeft(22), juce::Justification::centredLeft, 1, .8f);
    g.setColour(c.dim); if (!p->notes) { g.setFont(lettering(14)); g.drawText(p->role == Role::voice ? "Recorded vocals" : "Recording", sound.getBounds(), juce::Justification::topLeft); }
    g.setFont(lettering(13)); g.drawText("Volume", volumeLabel, juce::Justification::centredLeft);
    if (!open) return; g.setColour(c.soft); g.fillRoundedRectangle(moreArea.toFloat(), 14);
    for (auto& k : knobs) { g.setColour(c.ink); g.setFont(lettering(15, Weight::strong)); g.drawText(k.name, k.place.withHeight(22), juce::Justification::centredLeft); g.setColour(c.dim); g.setFont(lettering(13)); const auto low = k.place.withTop(k.place.getY() + 58).withHeight(18); g.drawText(k.low, low, juce::Justification::centredLeft); g.drawText(k.high, low, juce::Justification::centredRight); }
}
