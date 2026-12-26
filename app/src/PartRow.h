// One part: its name and sound, its picture, volume, mute, solo, and the details under "More".
#pragma once
#include "NoteEditor.h"

class Lane : public juce::Component, public juce::SettableTooltipClient {
public:
    Lane(Session&, int part);
    void refresh();                                             // draws the notes or the waveform again
    void showPosition();
    void setHeard(bool);
    void paint(juce::Graphics&) override; void resized() override; void mouseUp(const juce::MouseEvent&) override;
private:
    struct Line : juce::Component { Line() { setInterceptsMouseClicks(false, false); } void paint(juce::Graphics& g) override { g.fillAll(Colours::now().ink); } };
    Session& session; const int id; bool heard = true; juce::Image picture; juce::String message; Line line;
    struct Drawn { wb::Notes notes; wb::Audio audio; double step = 0, seconds = 0; int width = 0, height = 0; bool operator==(const Drawn&) const = default; } drawn;       // what the picture shows, so it is only drawn again when that changes
};

class PartRow : public juce::Component {
public:
    PartRow(Session&, int part, std::function<void(int)> openOrClose);
    void refresh();                                             // takes in the song's present values
    void soundsChanged(); void moved();
    void setOpen(bool); bool isOpen() const { return open; }
    int heightFor(int width) const;
    void paint(juce::Graphics&) override; void resized() override;
    const int id;
private:
    struct Knob { std::unique_ptr<juce::Slider> slider; juce::String name, low, high; std::function<double&(wb::Part&)> value; juce::Rectangle<int> place; };
    void link(juce::Slider&, std::function<double&(wb::Part&)>);
    int knobColumns(int width) const { return std::max(1, std::min((int) knobs.size(), (width + 22) / (170 + 22))); }
    static constexpr int narrowBelow = 860 - 40;
    Session& session; bool open = false; int gesture = 0; Lane lane; juce::ComboBox sound; juce::Slider volume; Press mute, solo, more; std::vector<Knob> knobs; std::unique_ptr<NoteEditor> editor; juce::Rectangle<int> nameArea, volumeLabel, moreArea;
};
