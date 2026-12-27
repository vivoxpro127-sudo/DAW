#include "Look.h"
#if WORKBENCH_FONTS
 #include "BinaryData.h"
#endif

const Colours& Colours::now() {
    using C = juce::Colour;
    static const Colours light { C(0xffffffff), C(0xff17141c), C(0xfff2f0f5), C(0xffd9d5e0), C(0xff5d5766), C(0xff17141c), C(0xffffffff), C(0xffb3001b) };
    static const Colours dark { C(0xff121115), C(0xfff4f1f8), C(0xff1f1d25), C(0xff38343f), C(0xffaaa3b5), C(0xfffff04a), C(0xff17141c), C(0xffff8a94) };
    static const juce::String test = juce::SystemStats::getEnvironmentVariable("WORKBENCH_THEME", {});      // "dark" or "light", for testing
    return (test.isEmpty() ? juce::Desktop::getInstance().isDarkModeActive() : test == "dark") ? dark : light;
}

// The original's two typefaces are built in when their files are in app/assets/fonts. Without them Windows' own is used.
// Each is looked up only once, because finding a typeface is slow.
static std::array<juce::Typeface::Ptr, 4> faces;

static juce::Typeface::Ptr findFace(Weight w) {
   #if WORKBENCH_FONTS
    const char* names[] = { "FigtreeRegular_ttf", "FigtreeSemiBold_ttf", "FigtreeExtraBold_ttf", "UnboundedSemiBold_ttf" }; int n = 0;
    if (const char* d = BinaryData::getNamedResource(names[(int) w], n)) if (auto f = juce::Typeface::createSystemTypefaceFor(d, (size_t) n)) return f;
   #endif
   #if JUCE_WINDOWS
    const juce::StringArray families { "Segoe UI", "Arial", "Tahoma", "Liberation Sans" };
   #else
    const juce::StringArray families { juce::Font::getDefaultSansSerifFontName() };
   #endif
    for (auto& name : families) {
        const auto get = [&](const char* style) { return juce::Font(juce::FontOptions(name, 16, juce::Font::plain).withStyle(style)).getTypefacePtr(); };
        if (w == Weight::strong) if (auto f = get("Semibold"); f != nullptr && f->getStyle().containsIgnoreCase("bold")) return f;
        if (auto f = get(w == Weight::normal ? "Regular" : "Bold")) return f;
    }
    return juce::Font(juce::FontOptions(16.f)).getTypefacePtr();
}
juce::Font lettering(float size, Weight w) { auto& f = faces[(size_t) w]; if (f == nullptr) f = findFace(w); return juce::Font(juce::FontOptions().withTypeface(f).withPointHeight(size)); }
int widthOf(const juce::Font& f, const juce::String& s) { return juce::roundToInt(std::ceil(juce::GlyphArrangement::getStringWidth(f, s))); }

Look::Look() { refresh(); juce::Desktop::getInstance().addGlobalMouseListener(this); }
Look::~Look() { juce::Desktop::getInstance().removeGlobalMouseListener(this); faces = {}; }
void Look::keyboardUsed() { byKeyboard = true; }

void Look::refresh() {
    const auto& c = Colours::now();
    setColour(juce::ResizableWindow::backgroundColourId, c.back); setColour(juce::PopupMenu::backgroundColourId, c.back); setColour(juce::PopupMenu::textColourId, c.ink); setColour(juce::PopupMenu::headerTextColourId, c.dim);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, c.pick); setColour(juce::PopupMenu::highlightedTextColourId, c.pickInk);
    setColour(juce::TextEditor::textColourId, c.ink); setColour(juce::TextEditor::backgroundColourId, c.back); setColour(juce::TextEditor::highlightColourId, kFocus.withAlpha(.35f)); setColour(juce::TextEditor::highlightedTextColourId, c.ink); setColour(juce::CaretComponent::caretColourId, c.ink);
    setColour(juce::ComboBox::textColourId, c.ink); setColour(juce::ScrollBar::thumbColourId, c.dim.withAlpha(.6f)); setColour(juce::Label::textColourId, c.ink); setColour(juce::ComboBox::arrowColourId, c.ink);
}

void Look::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) {
    const auto* p = dynamic_cast<Press*>(&b); const bool header = p && p->onHeader, on = b.getToggleState(); const auto& c = Colours::now(); const auto r = b.getLocalBounds().toFloat().reduced(1);
    const float alpha = b.isEnabled() ? 1.f : .4f, corner = p && p->quiet ? 7.f : 10.f;
    g.setColour((on ? (header ? kInk : c.pick) : header ? (p->quiet ? juce::Colours::white.withAlpha(.53f) : juce::Colours::white) : c.back).withMultipliedAlpha(alpha)); g.fillRoundedRectangle(r, corner);
    if (down && b.isEnabled()) { g.setColour((on ? juce::Colours::white : kInk).withAlpha(.12f)); g.fillRoundedRectangle(r, corner); }
    g.setColour((on ? (header ? kInk : c.pick) : header ? (p->quiet && !over ? kInk.withAlpha(.33f) : kInk) : over && b.isEnabled() ? c.ink : c.line).withMultipliedAlpha(alpha)); g.drawRoundedRectangle(r, corner, 1.5f);
}
void Look::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    const auto* p = dynamic_cast<Press*>(&b); const bool header = p && p->onHeader, on = b.getToggleState(); const auto& c = Colours::now();
    g.setColour((on ? (header ? juce::Colours::white : c.pickInk) : header ? kInk : c.ink).withMultipliedAlpha(b.isEnabled() ? 1.f : .4f)); g.setFont(lettering(p ? p->textSize : 15, Weight::strong));
    if (p && p->arrow != 0) {       // drawn, not written, because not every typeface has arrows
        const float w = (float) p->textSize * .62f, gap = 6, words = (float) widthOf(lettering(p->textSize, Weight::strong), b.getButtonText()), x = ((float) b.getWidth() - w - gap - words) / 2, y = (float) b.getHeight() / 2, tip = p->arrow < 0 ? x : x + words + gap + w, base = tip - (float) p->arrow * w;
        juce::Path t; t.addTriangle(tip, y, base, y - w * .58f, base, y + w * .58f); g.fillPath(t);
        g.drawText(b.getButtonText(), juce::Rectangle<float>(p->arrow < 0 ? x + w + gap : x, 0, words + 2, (float) b.getHeight()), juce::Justification::centredLeft, false); return;
    }
    g.drawText(b.getButtonText(), b.getLocalBounds().reduced(p && p->quiet ? 4 : 6, 0), juce::Justification::centred, true);
}
void Look::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool) {
    const auto& c = Colours::now(); const float a = b.isEnabled() ? 1.f : .4f; const auto box = juce::Rectangle<float>(2, (float) b.getHeight() / 2 - 10, 20, 20);
    g.setColour((b.getToggleState() ? c.pick : c.back).withMultipliedAlpha(a)); g.fillRoundedRectangle(box, 4); g.setColour((over || b.getToggleState() ? c.ink : c.dim).withMultipliedAlpha(a)); g.drawRoundedRectangle(box, 4, 1.5f);
    if (b.getToggleState()) { juce::Path t; t.startNewSubPath(box.getX() + 5, box.getCentreY()); t.lineTo(box.getX() + 9, box.getCentreY() + 4.5f); t.lineTo(box.getRight() - 4.5f, box.getCentreY() - 5); g.setColour(c.pickInk.withMultipliedAlpha(a)); g.strokePath(t, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded)); }
    g.setColour(c.ink.withMultipliedAlpha(a)); g.setFont(lettering(16, Weight::strong)); g.drawFittedText(b.getButtonText(), b.getLocalBounds().withTrimmedLeft(32), juce::Justification::centredLeft, 2);
}
void Look::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b) {
    const bool header = b.getProperties()["header"]; const auto& c = Colours::now(); const auto r = juce::Rectangle<float>(0, 0, (float) w, (float) h).reduced(1);
    g.setColour(header ? juce::Colours::white : c.back); g.fillRoundedRectangle(r, 10); g.setColour(header ? kInk : b.isMouseOver(true) ? c.ink : c.line); g.drawRoundedRectangle(r, 10, 1.5f);
    const float x = (float) w - 17, y = (float) h / 2; juce::Path p; p.startNewSubPath(x - 4.5f, y - 2.5f); p.lineTo(x, y + 2.5f); p.lineTo(x + 4.5f, y - 2.5f); g.setColour(header ? kInk : c.ink); g.strokePath(p, juce::PathStrokeType(1.8f));
}
juce::Font Look::getComboBoxFont(juce::ComboBox& b) { return lettering(b.getHeight() > 40 ? 15.f : 14.f, Weight::strong); }
void Look::positionComboBoxText(juce::ComboBox& b, juce::Label& l) { l.setBounds(4, 1, b.getWidth() - 30, b.getHeight() - 2); l.setFont(getComboBoxFont(b)); l.setColour(juce::Label::textColourId, (bool) b.getProperties()["header"] ? kInk : Colours::now().ink); }
void Look::drawPopupMenuSectionHeader(juce::Graphics& g, const juce::Rectangle<int>& r, const juce::String& s) { g.setFont(lettering(13, Weight::heavy)); g.setColour(Colours::now().dim); g.drawFittedText(s, r.reduced(12, 0), juce::Justification::bottomLeft, 1); }
void Look::drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float at, float, float, juce::Slider::SliderStyle, juce::Slider& s) {
    const auto& c = Colours::now(); const float mid = (float) y + (float) h / 2, a = s.isEnabled() ? 1.f : .4f; const auto r = juce::Rectangle<float>((float) x - 7, mid - 3, (float) w + 14, 6);
    g.setColour(c.line.withMultipliedAlpha(a)); g.fillRoundedRectangle(r, 3); g.setColour(c.ink.withMultipliedAlpha(a)); g.fillRoundedRectangle(r.withRight(at), 3); g.fillEllipse(at - 8, mid - 8, 16, 16);
    if (s.isMouseOverOrDragging()) { g.setColour(c.ink.withAlpha(.18f)); g.fillEllipse(at - 12, mid - 12, 24, 24); }
}
void Look::fillTextEditorBackground(juce::Graphics& g, int w, int h, juce::TextEditor&) { g.setColour(Colours::now().back); g.fillRoundedRectangle(juce::Rectangle<float>(0, 0, (float) w, (float) h).reduced(1), 10); }
void Look::drawTextEditorOutline(juce::Graphics& g, int w, int h, juce::TextEditor& t) { const auto& c = Colours::now(); g.setColour(t.isEnabled() ? c.line : c.line.withMultipliedAlpha(.5f)); g.drawRoundedRectangle(juce::Rectangle<float>(0, 0, (float) w, (float) h).reduced(1), 10, 1.5f); }

static juce::TextLayout tip(const juce::String& s) { juce::AttributedString a; a.setJustification(juce::Justification::centredLeft); a.append(s, lettering(14), Colours::now().pickInk); juce::TextLayout l; l.createLayoutWithBalancedLineLengths(a, 340); return l; }
juce::Rectangle<int> Look::getTooltipBounds(const juce::String& s, juce::Point<int> p, juce::Rectangle<int> area) { const auto l = tip(s); const int w = (int) std::ceil(l.getWidth()) + 20, h = (int) std::ceil(l.getHeight()) + 14; return juce::Rectangle<int>(p.x > area.getCentreX() ? p.x - w - 12 : p.x + 16, p.y > area.getCentreY() ? p.y - h - 6 : p.y + 20, w, h).constrainedWithin(area); }
void Look::drawTooltip(juce::Graphics& g, const juce::String& s, int w, int h) { const auto r = juce::Rectangle<float>(0, 0, (float) w, (float) h); g.fillAll(Colours::now().pick); tip(s).draw(g, r.reduced(10, 7)); }

std::unique_ptr<juce::FocusOutline> Look::createFocusOutlineForComponent(juce::Component&) {
    if (!byKeyboard) return {};         // as on the web page, not after a press of the mouse
    struct P : juce::FocusOutline::OutlineWindowProperties {
        juce::Rectangle<int> getOutlineBounds(juce::Component& c) override { return c.getScreenBounds().expanded(5); }
        void drawOutline(juce::Graphics& g, int w, int h) override { g.setColour(kFocus); g.drawRoundedRectangle(juce::Rectangle<float>(0, 0, (float) w, (float) h).reduced(1.5f), 13, 3); }
    };
    return std::make_unique<juce::FocusOutline>(std::make_unique<P>());
}

Press::Press(const juce::String& label, std::function<void()> f) : juce::TextButton(label) { onClick = std::move(f); setMouseClickGrabsKeyboardFocus(false); setHasFocusOutline(true); setMouseCursor(juce::MouseCursor::PointingHandCursor); setTitle(label); }
int Press::naturalWidth(int side) const { return widthOf(lettering(textSize, Weight::strong), getButtonText()) + side * 2 + 4 + (arrow != 0 ? juce::roundToInt(textSize * .62f) + 6 : 0); }

static juce::TextLayout wrapped(const Words& w, int width) {
    const auto& c = Colours::now(); juce::AttributedString a; a.setJustification(w.place); a.setWordWrap(juce::AttributedString::byWord); a.append(w.words, w.font, w.onHeader ? kInk : w.error ? c.error : w.dim ? c.dim : c.ink); juce::TextLayout l; l.createLayout(a, (float) width); return l;
}
int Words::heightFor(int width) const { return words.isEmpty() ? 0 : (int) std::ceil(wrapped(*this, width).getHeight()) + 2; }
void Words::paint(juce::Graphics& g) { wrapped(*this, getWidth()).draw(g, getLocalBounds().toFloat()); }

void prepareSlider(juce::Slider& s, const juce::String& name, double lo, double hi, double step) {
    s.setSliderStyle(juce::Slider::LinearHorizontal); s.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0); s.setRange(lo, hi, step); s.setTitle(name); s.setWantsKeyboardFocus(true); s.setHasFocusOutline(true); s.setScrollWheelEnabled(false); s.setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

juce::Rectangle<int> Flow::next(int w, int h) { w = std::min(w, area.getWidth()); if (x > 0 && x + w > area.getWidth()) line(gap); const juce::Rectangle<int> r(area.getX() + x, area.getY() + y, w, h); x += w + gap; tall = std::max(tall, h); return r; }
void Flow::add(juce::Component& c, int w, int h) { if (!c.isVisible()) return; const auto r = next(w, h); if (place) c.setBounds(r); }
void Flow::add(Words& label, juce::Component& c, int w, int h) {
    if (!c.isVisible()) return; const int l = widthOf(label.font, label.words) + 4; auto r = next(l + 6 + w, h); if (place) { const int room = std::min(l, std::max(r.getWidth() / 2, r.getWidth() - 6 - w)); label.place = juce::Justification::centredLeft; label.setBounds(r.removeFromLeft(room)); r.removeFromLeft(6); c.setBounds(r); }
    x += 6;
}
void Flow::words(Words& w, int after) { if (!w.isVisible() || w.words.isEmpty()) return; if (x > 0) line(); const int h = w.heightFor(area.getWidth()); if (place) w.setBounds(area.getX(), area.getY() + y, area.getWidth(), h); y += h + after; }
void Flow::line(int extra) { if (x == 0 && tall == 0) return; y += tall + extra; x = tall = 0; }

void prepareText(juce::TextEditor& t, const juce::String& name, const juce::String& empty) { t.setFont(lettering(15, Weight::strong)); t.setTitle(name); t.setIndents(10, 9); t.setSelectAllWhenFocused(true); if (empty.isNotEmpty()) t.setTextToShowWhenEmpty(empty, Colours::now().dim); }
