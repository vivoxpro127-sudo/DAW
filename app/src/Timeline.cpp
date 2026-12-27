#include "Timeline.h"

using namespace wb;

juce::Colour partColour(const Part& p) { return juce::Colour(p.colour ? p.colour : startFor(p.role).colour); }
juce::String clockText(double s, bool exact) { s = std::max(0., s); const int n = (int) s; return juce::String(n / 60) + ":" + juce::String(n % 60).paddedLeft('0', 2) + (exact ? "." + juce::String((int) ((s - n) * 10)) : juce::String()); }

// ---------------------------------------------------------------- what is shown

void TimeView::set(double f, double l) {
    const double all = session.song().seconds; l = clampTo(l, .05, std::max(.05, all)); const bool w = l >= all * .999; f = clampTo(f, 0, std::max(0., all - l)); if (w == whole && (w || (f == at && l == size))) return; whole = w; at = w ? 0 : f; size = l; if (onChange) onChange();
}
void TimeView::zoom(double factor, double around) { const double l = clampTo(length() / factor, .05, std::max(.05, session.song().seconds)), share = clampTo((around - from()) / length(), 0, 1); set(around - share * l, l); }
void TimeView::showWhole() { set(0, session.song().seconds); }
void TimeView::moveTo(double f) { if (!whole) set(f, size); }
void TimeView::show(double a, double b) { set(a, b - a); }
void TimeView::follow(double p) { if (!whole && !held && (p >= to() - length() * .02 || p < from())) set(p - length() * .06, size); }
bool TimeView::wheel(const juce::MouseEvent& e, const juce::MouseWheelDetails& w, double width) {
    if (!session.hasSong()) return false;
    if (e.mods.isCommandDown()) { zoom(std::pow(2., clampTo(w.deltaY * 2., -1, 1)), secondsAt(e.position.x, width)); return true; }
    const double across = e.mods.isShiftDown() ? (w.deltaY != 0 ? -w.deltaY : -w.deltaX) : std::abs(w.deltaX) > std::abs(w.deltaY) ? -w.deltaX : 0; if (across == 0) return e.mods.isShiftDown(); if (!whole) set(at + across * size * .6, size); return true;
}

void TimeArea::mouseDown(const juce::MouseEvent& e) { dragged = false; grabbed = view.secondsAt(e.position.x, getWidth()); }
void TimeArea::mouseDrag(const juce::MouseEvent& e) { if (!dragged && std::abs(e.getDistanceFromDragStartX()) < 5) return; dragged = view.held = true; if (!view.isWhole()) view.moveTo(grabbed - e.position.x / std::max(1, getWidth()) * view.length()); }
void TimeArea::mouseUp(const juce::MouseEvent& e) { view.held = false; if (!dragged && !e.mods.isPopupMenu() && getLocalBounds().contains(e.getPosition())) session.seek(secondsAt(e)); dragged = false; }
void TimeArea::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { if (!view.wheel(e, w, getWidth())) juce::Component::mouseWheelMove(e, w); }
void TimeArea::mouseMagnify(const juce::MouseEvent& e, float f) { if (session.hasSong()) view.zoom(f, view.secondsAt(e.position.x, getWidth())); }
void TimeArea::placeLine(juce::Component& l, int top) { const double x = session.hasSong() ? view.xOf(session.desk().position(), getWidth()) : -1; const bool in = x >= 0 && x <= getWidth(); if (l.isVisible() != in) l.setVisible(in); if (in) l.setBounds(std::min(juce::roundToInt(x), getWidth() - 2), top, 2, getHeight() - top); }

// ---------------------------------------------------------------- the ruler

// "Verse 2" becomes "V2" where there is no room for it, and nothing at all in the narrowest places. The hint always has the whole name.
juce::String nameThatFits(const juce::String& name, float size, int width) {
    const auto font = lettering(size, Weight::strong); if (widthOf(font, name) + 8 <= width) return name; juce::String number = name.fromLastOccurrenceOf(" ", false, false); if (number.isEmpty() || !number.containsOnly("0123456789")) number.clear();
    const juce::String brief = name.startsWith("Bar ") && number.isNotEmpty() ? number : number.isNotEmpty() ? name.substring(0, 1).toUpperCase() + number : name.length() > 5 ? name.substring(0, 3) : name.substring(0, 1).toUpperCase(); return widthOf(font, brief) + 4 <= width ? brief : juce::String();
}

Ruler::Ruler(Session& s, TimeView& v) : TimeArea(s, v) { setTooltip("Bars and sections. Click to jump. Ctrl and the mouse wheel zoom in and out, Shift and the wheel move along."); setTitle("Bars and sections"); setMouseCursor(juce::MouseCursor::PointingHandCursor); bar.setAutoHide(false); bar.addListener(this); addChildComponent(bar); addAndMakeVisible(line); }
void Ruler::scrollBarMoved(juce::ScrollBar*, double from) { view.moveTo(from); }
void Ruler::place() { if (!session.hasSong()) return; const bool zoomed = !view.isWhole(); bar.setVisible(zoomed); if (zoomed) { bar.setBounds(0, getHeight() - 11, getWidth(), 11); bar.setRangeLimits(0, session.song().seconds, juce::dontSendNotification); bar.setCurrentRange(view.from(), view.length(), juce::dontSendNotification); } placeLine(line); }
void Ruler::paint(juce::Graphics& g) {
    if (!session.hasSong()) return; const auto& c = Colours::now(); const Song& s = session.song(); const double w = getWidth(); const float top = 20, low = 38; g.reduceClipRegion(getLocalBounds());
    // sections as bands with their names
    const auto all = s.shownSections(); g.setFont(lettering(13, Weight::strong)); const int here = lit = s.sectionAt(session.desk().position());
    for (int i = 0; i < (int) all.size(); i++) { const double a = view.xOf(s.sectionStart(i), w), b = view.xOf(s.sectionEnd(i), w); if (b < 0 || a > w || b <= a) continue; const auto r = juce::Rectangle<float>((float) a, 0, (float) (b - a - 1.5), top - 2); g.setColour(i % 2 ? c.line : c.soft); if (i == here) g.setColour(kYellow); g.fillRoundedRectangle(r, 4); g.setColour(i == here ? kInk : c.ink); const auto seen = r.withLeft(std::max(0.f, r.getX())).reduced(4, 0); g.drawText(nameThatFits(text(all[(size_t) i].name), 13, (int) seen.getWidth() + 6), seen, juce::Justification::centredLeft, false); }
    // bar numbers, as many as fit
    const auto& t = s.timing; const double barWidth = s.bar() / view.length() * w; int each = 1; while (barWidth * each < 34) each *= each == 1 ? 2 : 2; const int first = std::max(0, t.barAt(view.from()) / each * each), last = t.barAt(view.to()); g.setFont(lettering(12));
    for (int b = first; b <= last; b += each) { const double x = view.xOf(t.secondsOfBar(b), w); g.setColour(c.dim); g.fillRect((float) x, top, 1.f, low - top); g.drawText(juce::String(b + 1), juce::Rectangle<float>((float) x + 4, top + 1, 40, low - top - 2), juce::Justification::centredLeft, false);
        if (each == 1 && barWidth > 90) { const auto& m = t.at(b); const double beat = Timing::beatSteps(m.beats, m.unit); for (double q = beat; q < m.steps() - .01; q += beat) { const double bx = view.xOf(t.seconds(t.stepOfBar(b) + q), w); g.setColour(c.line); g.fillRect((float) bx, low - 7, 1.f, 7.f); } } }
    if (t.start() > .02) { const double x = view.xOf(t.start(), w); if (x > 0) { g.setColour(c.soft.withAlpha(.6f)); g.fillRect(0.f, top, (float) x, low - top); } }
}

// ---------------------------------------------------------------- the picture of a part

Lane::Lane(Session& s, TimeView& v, int part) : TimeArea(s, v), id(part) { setTooltip("Click to jump here"); setTitle(text(s.song().find(part)->name) + ", picture of the part"); setMouseCursor(juce::MouseCursor::PointingHandCursor); addAndMakeVisible(line); }
void Lane::setHeard(bool h, const juce::String& why) { if (h != heard || why != instead) { heard = h; instead = why; repaint(); } }
void Lane::resized() { refresh(); showPosition(); }

namespace {
// The lowest and highest point of a recording between two moments, from its prepared outline or, zoomed in far, from the sound itself.
struct Reader {
    const PartAudio& a; std::vector<float> room;
    juce::Range<float> range(int64_t from, int64_t to) {
        float lo = 0, hi = 0; const int64_t n = a.length(); from = std::max<int64_t>(0, from); to = std::min(n, to); if (from >= to) return { 0, 0 };
        if (!a.outline.points.empty() && to - from >= Outline::stretch) { const size_t i = (size_t) (from / Outline::stretch), j = std::min(a.outline.points.size(), (size_t) (to / Outline::stretch) + 1); for (size_t k = i; k < j; k++) { lo = std::min(lo, (float) a.outline.points[k].low / 32767); hi = std::max(hi, (float) a.outline.points[k].high / 32767); } return { lo, hi }; }
        const int m = (int) std::min<int64_t>(to - from, 1 << 16); room.resize((size_t) m); const float* x = a.read(0, from, m, room.data()); for (int k = 0; k < m; k++) { lo = std::min(lo, x[k]); hi = std::max(hi, x[k]); } return { lo, hi };
    }
};
}

void Lane::refresh() {
    if (!session.hasSong()) return; const Song& song = session.song(); const Part* p = song.find(id); if (!p || getWidth() < 2 || getHeight() < 2) return;
    const auto& state = session.desk().state(id); if (const auto m = instead.isNotEmpty() ? instead : text(state.message); m != message) { message = m; repaint(); }
    const auto* screen = juce::Desktop::getInstance().getDisplays().getDisplayForRect(getScreenBounds()); const float d = juce::jlimit(1.f, 3.f, screen ? (float) screen->scale : 1.f);
    const Drawn now { p->notes, p->kitSounds, p->playsSounds() ? Takes() : state.takes, song.timing, song.sections, partColour(*p).getARGB(), Colours::now().ink.getARGB(), p->lanes(), p->playsSounds(), view.from(), view.length(), juce::roundToInt((float) getWidth() * d), juce::roundToInt((float) getHeight() * d) }; if (now == drawn) return; drawn = now;
    picture = juce::Image(juce::Image::ARGB, now.width, now.height, true); juce::Graphics g(picture); const double w = now.width, h = now.height; const auto colour = partColour(*p); const bool light = Colours::now().back.getPerceivedBrightness() > .5f;
    // where the sections begin, so the eye can find its way
    g.setColour(Colours::now().line.withAlpha(.55f)); const auto sections = song.shownSections(); for (int i = 1; i < (int) sections.size(); i++) if (const double x = view.xOf(song.sectionStart(i), w); x > 0 && x < w) g.fillRect((float) x, 0.f, (float) d, (float) h);

    const bool notes = p->notes && !p->notes->empty(); float loudest = 0;
    for (auto& t : now.takes) for (auto& q : t.audio->outline.points) loudest = std::max({ loudest, std::abs((float) q.low), std::abs((float) q.high) });
    const double scale = h * .47 * std::min(4., loudest > 0 ? 32767. / loudest : 1.);          // quiet stems are drawn larger, up to four times
    for (auto& t : now.takes) {
        Reader r { *t.audio, {} }; const double rate = t.audio->rate, each = view.length() * rate / w; g.setColour(notes ? colour.withAlpha(light ? .5f : .42f) : colour);
        const double a = std::max(0., view.xOf((double) std::max<int64_t>(t.from, 0) / rate, w)), b = t.to >= -Take::kAlways ? w : std::min(w, view.xOf((double) t.to / rate, w));
        for (int x = (int) a; x < (int) std::ceil(b); x++) { const auto from = (int64_t) std::floor(view.from() * rate + x * each) - t.shift; const auto q = r.range(from, std::max(from + 1, (int64_t) std::floor(view.from() * rate + (x + 1) * each) - t.shift)); const double up = q.getEnd() * scale, down = -q.getStart() * scale; g.fillRect((float) x, (float) (h / 2 - up), 1.f, (float) std::max((double) d, up + down)); }
        if (a > 1) { g.setColour(Colours::now().ink.withAlpha(.5f)); g.fillRect((float) a, 0.f, (float) d, (float) h); }           // another version starts here
    }
    if (notes) {
        const auto lanes = now.lanes ? soundRows(*p, false) : std::vector<SoundRow>(); const bool chords = !now.lanes && !p->kitSounds.empty(); const auto all = chords ? writtenOut(*p->notes, p->kitSounds, false) : std::vector<Note>(); const auto& drawnNotes = chords ? all : *p->notes;
        double lo = 127, hi = 0; for (auto& n : drawnNotes) { lo = std::min(lo, n.pitch); hi = std::max(hi, n.pitch); }
        const double rows = now.lanes ? (double) std::max<size_t>(1, lanes.size()) : hi - lo + 1, q = (h - 10 * d) / rows; const auto over = now.plays ? colour : light ? colour.darker(.9f) : colour.brighter(.5f);
        for (auto& n : drawnNotes) {
            const double a = view.xOf(song.timing.seconds(n.start), w); if (a > w) continue; const double z = view.xOf(song.timing.seconds(n.start + (now.lanes ? .5 : n.length)), w); if (z < 0) continue;
            const double y = now.lanes ? soundRow(lanes, n) : hi - n.pitch; if (y < 0) continue; g.setColour(over.withAlpha((float) (.45 + .55 * std::min(1., n.strength / 110)))); g.fillRect((float) a, (float) (5 * d + y * q), (float) std::max(1. * d, z - a), (float) std::max(1.5 * d, q - .5 * d));
        }
    }
    repaint();
}

void Lane::paint(juce::Graphics& g) {
    const auto& c = Colours::now(); juce::Path r; r.addRoundedRectangle(getLocalBounds().toFloat(), 10); g.reduceClipRegion(r); g.setOpacity(1); g.fillAll(c.soft.withAlpha(heard ? 1.f : .5f));
    g.setOpacity(heard ? 1.f : .35f); if (picture.isValid()) g.drawImage(picture, getLocalBounds().toFloat());
    if (message.isNotEmpty()) { g.setFont(lettering(13, Weight::strong)); const auto a = getLocalBounds().reduced(8, 5); const int w = std::min(a.getWidth(), widthOf(g.getCurrentFont(), message) + 12); const auto box = a.withTop(a.getBottom() - 20).withWidth(w); g.setColour(c.soft.withAlpha(.88f)); g.fillRoundedRectangle(box.toFloat(), 4); g.setColour(c.dim); g.drawText(message, box.reduced(5, 0), juce::Justification::centredLeft, true); }
}
