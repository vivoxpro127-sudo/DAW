// Colours, lettering and the way buttons, lists and sliders are drawn. Taken from the original page.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

struct Colours {
    juce::Colour back, ink, soft, line, dim, pick, pickInk, error;
    static const Colours& now();                                // light or dark, following Windows
};
const juce::Colour kYellow { 0xfffff04a }, kInk { 0xff17141c }, kFocus { 0xff2f6bff };

enum class Weight { normal, strong, heavy, title };
juce::Font lettering(float size, Weight = Weight::normal);
int widthOf(const juce::Font&, const juce::String&);

class Look : public juce::LookAndFeel_V4, private juce::MouseListener {
public:
    Look(); ~Look() override;
    static void keyboardUsed();                                 // the Tab key was pressed: show what the keyboard is on
    void refresh();                                             // after the light or dark setting changes
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override { return lettering(15); }
    void drawPopupMenuSectionHeader(juce::Graphics&, const juce::Rectangle<int>&, const juce::String&) override;
    void drawLinearSlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius(juce::Slider&) override { return 9; }
    void fillTextEditorBackground(juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawTextEditorOutline(juce::Graphics&, int, int, juce::TextEditor&) override;
    void drawTooltip(juce::Graphics&, const juce::String&, int, int) override;
    juce::Rectangle<int> getTooltipBounds(const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    std::unique_ptr<juce::FocusOutline> createFocusOutlineForComponent(juce::Component&) override;
private:
    void mouseDown(const juce::MouseEvent&) override { byKeyboard = false; }
    static inline bool byKeyboard = false;
};

// A button that keeps its pressed look (aria-pressed on the page). On the yellow header it stays white.
struct Press : juce::TextButton {
    explicit Press(const juce::String& label = {}, std::function<void()> f = {});
    bool onHeader = false; float textSize = 15; bool quiet = false; int arrow = 0;   // arrow: -1 draws one before the words, 1 after
    int naturalWidth(int side = 14) const;
};
struct Words : juce::Component {                                // plain text that wraps
    juce::String words; juce::Font font; bool dim = false, error = false, onHeader = false; juce::Justification place = juce::Justification::topLeft;
    Words(const juce::String& t, const juce::Font& f, bool isDim = false) : words(t), font(f), dim(isDim) { setInterceptsMouseClicks(false, false); setTitle(t); }
    void set(const juce::String& t) { if (t != words) { words = t; setTitle(t); repaint(); } }
    int heightFor(int width) const;
    void paint(juce::Graphics&) override;
};
// Places controls side by side and starts a new line when there is no more room. Called once to measure and once to place.
class Flow {
public:
    Flow(juce::Rectangle<int> r, bool forReal, int between = 8) : area(r), place(forReal), gap(between) {}
    void add(juce::Component&, int width, int height = 40); void add(Press& b, int height = 40) { add(b, b.naturalWidth(), height); }
    void add(Words& label, juce::Component&, int width, int height = 40);       // with its label in front
    void words(Words&, int after = 8);                          // a line of its own
    void line(int extra = 8);                                   // what follows starts a new line
    int height() const { return y + tall; }
private:
    juce::Rectangle<int> next(int width, int height);
    juce::Rectangle<int> area; const bool place; const int gap; int x = 0, y = 0, tall = 0;
};
void prepareText(juce::TextEditor&, const juce::String& name, const juce::String& whenEmpty = {});
void prepareSlider(juce::Slider&, const juce::String& name, double lo, double hi, double step);
