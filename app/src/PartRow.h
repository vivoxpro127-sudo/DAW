// One part: its name and sound, its picture, volume, mute, solo, and everything else under "More".
#pragma once
#include "NoteEditor.h"

// Colours to choose from. The first one means: the usual colour of this kind of part.
class Swatches : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit Swatches(std::function<void(uint32_t)> f) : pick(std::move(f)) { setTooltip("Colour of the part. The first one, with a dot, is the usual colour of its kind."); setTitle("Colour"); setMouseCursor(juce::MouseCursor::PointingHandCursor); }
    void set(uint32_t own, uint32_t usualColour) { if (own != now || usualColour != usual) { now = own; usual = usualColour; repaint(); } }
    static int width(); void paint(juce::Graphics&) override; void mouseUp(const juce::MouseEvent&) override;
private:
    std::function<void(uint32_t)> pick; uint32_t now = 0, usual = 0;
};

// Name, kind, colour, note, place in time and versions of a part.
class PartSettings : public juce::Component {
public:
    PartSettings(Session&, int part);
    void refresh(); void moved();
    int heightFor(int width) const { Flow f({ 0, 0, width, 0 }, false); const_cast<PartSettings*>(this)->layOut(f); return f.height(); }
    void resized() override { Flow f(getLocalBounds(), true); layOut(f); }
private:
    void layOut(Flow&); void later(std::function<void()>); void link(juce::TextEditor&, std::function<std::string&(wb::Part&)>); void nudge(int64_t samples); int sectionBar(int by) const;
    Session& session; const int id; int typing = 0, shownSection = -1;
    Words nameLabel, kindLabel, noteLabel, placeLabel, placeNow, versionLabel, fileInfo; juce::TextEditor name, note; juce::ComboBox kind, version; Swatches colour;
    std::vector<std::unique_ptr<Press>> nudges; Press back { "Back to its own place" }, everywhere { "The same version everywhere" }, add { "Add another version" }, up { "Move up" }, down { "Move down" }, counts { "Counts as a stem" }, original { "Use as the original mix" }, remove { "Remove this part" }; std::unique_ptr<juce::FileChooser> chooser;
};

class PartRow : public juce::Component {
public:
    PartRow(Session&, TimeView&, int part, bool compact, std::function<void(int)> openOrClose);
    void refresh();                                             // takes in the song's present values
    void soundsChanged(); void moved(); void viewChanged() { lane.refresh(); lane.showPosition(); }
    void setOpen(bool); bool isOpen() const { return open; }
    int heightFor(int width) const;
    // Where the picture is, so that the ruler above fits exactly.
    static juce::Range<int> laneSpan(int width); static bool narrow(int width) { return width < 860 - 40; } static int buttonsWidth();
    void paint(juce::Graphics&) override; void resized() override;
    const int id;
private:
    struct Knob { std::unique_ptr<juce::Slider> slider; juce::String name, low, high; std::function<double&(wb::Part&)> value; juce::Rectangle<int> place; int group = 0; };
    template <typename F> int placeKnobs(int width, F&& visit) const;       // where each knob goes, group by group. Returns the height
    void link(juce::Slider&, std::function<double&(wb::Part&)>); void fillSounds(); void choose(int item); int chosenItem(const wb::Part&) const;
    int knobColumns(int width) const { return std::max(1, (width + 22) / (170 + 22)); }
    int tall() const { return compact ? 52 : 64; }
    Session& session; const bool compact; bool open = false; int gesture = 0; Lane lane; juce::ComboBox sound; juce::Slider volume; Press mute, solo, more; std::vector<Knob> knobs; std::vector<std::pair<juce::String, juce::Rectangle<int>>> headings; std::unique_ptr<PartSettings> settings; std::unique_ptr<NoteEditor> editor; juce::Rectangle<int> nameArea, volumeLabel, moreArea;
};

// The last row: the volume of the whole song, and what is done to all of it.
class WholeSong : public juce::Component {
public:
    explicit WholeSong(Session&);
    void refresh(); int heightFor(int width) const; void resized() override; void paint(juce::Graphics&) override;
private:
    void layOut(Flow&); Session& session; int gesture = 0; Words title { "Whole song", lettering(16, Weight::heavy) }, volumeLabel { "Volume", lettering(14), true }, warning { {}, lettering(14, Weight::strong) }; juce::Slider volume; Press compressors { "Whole-song compressors" }, finish { "Even loudness when saving" }, down { "Turn it down" };
};
