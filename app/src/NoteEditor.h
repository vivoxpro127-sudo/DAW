// The note editor under a part: a grid of bars, with the notes drawn on it.
#pragma once
#include "Timeline.h"

#include <set>

class NoteEditor : public juce::Component {
public:
    NoteEditor(Session&, int part);
    void refresh();                                             // after any change to the song. Keeps the view and the chosen notes.
    void follow();                                              // as the song moves
    int heightFor(int width) const;
    static constexpr int margin = 6;                             // room at the sides for the outline of what the keyboard is on
    void resized() override;
private:
    class Grid : public juce::Component, public juce::SettableTooltipClient {
    public:
        explicit Grid(NoteEditor&);
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override; void mouseDrag(const juce::MouseEvent&) override; void mouseUp(const juce::MouseEvent&) override;
        void mouseMove(const juce::MouseEvent&) override; void mouseDoubleClick(const juce::MouseEvent&) override; bool keyPressed(const juce::KeyPress&) override;
    private:
        NoteEditor& e;
    };
    struct Found { int index = -1; bool edge = false; };
    const wb::Part* part() const { return session.song().find(id); }
    bool drums() const { return isDrums; }
    void setRange(); void showChosen(); void go(int bars);
    int rows() const { return isDrums ? std::max(1, (int) lanes.size()) : high - low + 1; }
    double width() const { return grid.getWidth(); } double height() const { return grid.getHeight(); }
    const wb::Timing& timing() const { return session.song().timing; }
    double firstStep() const { return timing().stepOfBar(firstBar); } double stepsShown() const { return timing().stepOfBar(firstBar + bars) - firstStep(); }
    double xOf(double step) const { return gutter + (step - firstStep()) / stepsShown() * (width() - gutter); }
    double stepAt(double x) const { return (x - gutter) / (width() - gutter) * stepsShown() + firstStep(); }
    void countBars();
    int rowOf(const wb::Note&) const; double yOf(const wb::Note& n) const { return rowOf(n) * height() / rows(); } void moveTo(wb::Note&, double pitch) const;
    int rowAt(double y) const { return (int) wb::clampTo(std::floor(y / height() * rows()), 0, rows() - 1); }
    double pitchAt(double y) const;
    double shownLength(const wb::Note& n) const { return isDrums ? .8 : n.length; }
    Found find(juce::Point<float>) const;
    void commit(int gesture = 0); void cut(); void strength(double by); void updateButtons();

    int gridHeight() const { const int n = (int) lanes.size(); return isDrums ? std::max(n * 18, std::clamp(n * 34, 136, 300)) : 300; }

    Session& session; const int id; const bool isDrums, isVoice; const double gutter;       // isDrums: each row is a sound, not a tone. gutter: room for the names of the rows
    std::vector<wb::Note> notes; std::set<uint32_t> chosen;     // a working copy, handed to the song when a change is finished
    std::vector<wb::SoundRow> lanes; int low = 48, high = 72, bars = 4, firstBar = 0, lowestBar = 0, totalBars = 1; bool snap = true;
    struct Drag { juce::Point<float> from; bool edge = false, moved = false; uint32_t tag = 0; std::map<uint32_t, wb::Note> was; };
    std::optional<Drag> drag; std::optional<juce::Rectangle<float>> band; juce::Point<float> bandFrom; int wordGesture = 0;

    Press earlier, later, snapButton, remove, softer, louder; juce::ComboBox zoom; juce::TextEditor word; Words where { {}, lettering(15, Weight::heavy) }, hint; Grid grid { *this };
};
