// The panels that open above the parts: speed, bars and key; sections; and the check of the stems.
// They work on the place where the song is playing, so everything can be corrected by ear.
#pragma once
#include "Timeline.h"

class SongPanel : public juce::Component {
public:
    explicit SongPanel(Session& s) : session(s) {}
    virtual void refresh() = 0; virtual void moved() {}
    int heightFor(int w) { Flow f({ 0, 0, w - 28, 0 }, false); layOut(f); return f.height() + 28; }
    void resized() override { Flow f(getLocalBounds().reduced(14), true); layOut(f); }
    void paint(juce::Graphics& g) override { g.setColour(Colours::now().soft); g.fillRoundedRectangle(getLocalBounds().toFloat(), 14); }
    std::function<void()> onHeight;                             // after its contents changed
protected:
    virtual void layOut(Flow&) = 0;
    Session& session;
};

class SpeedPanel : public SongPanel {
public:
    explicit SpeedPanel(Session&);
    void refresh() override; bool tapped();                     // the T key does the same as the button
private:
    void layOut(Flow&) override; void typed();
    Words about, speedLabel { "Speed", lettering(14, Weight::strong) }, unit { "beats a minute", lettering(14) }, meterLabel { "Beats in a bar", lettering(14, Weight::strong) }, keyLabel { "Key", lettering(14, Weight::strong) }, hereLabel { "Where the song is now:", lettering(14, Weight::strong) }, tapNote;
    juce::TextEditor speed; juce::ComboBox meter, key; Press half { "Half" }, twice { "Double" }, tap { "Tap along" }, click { "Click" }, first { "Bar 1 starts here" }, bar { "A bar starts here" }, later { "Start each bar one beat later" }, steady { "Use one steady speed" }, listen { "Listen again" }, right { "This is right" };
    std::vector<double> taps; double lastTap = 0; int gesture = 0;
};

class SectionsPanel : public SongPanel {
public:
    explicit SectionsPanel(Session&);
    void refresh() override; void moved() override;
private:
    void layOut(Flow&) override; void change(std::function<void(std::vector<wb::Section>&, int here, int bar)>);
    Words about, nameLabel { "You are in", lettering(14, Weight::strong) }, bars { {}, lettering(14), true }; juce::ComboBox name; Press fresh { "Start a new section here" }, move { "Move its start here" }, remove { "Join it to the one before" }, listen { "Listen again" }, right { "These are right" }; int shown = -1, typing = 0;
};

class CheckPanel : public SongPanel {
public:
    explicit CheckPanel(Session&);
    void refresh() override;
private:
    void layOut(Flow&) override; void rebuild();
    struct Row { std::unique_ptr<Words> words; std::vector<std::unique_ptr<Press>> buttons; };
    Words summary, status; std::vector<Row> rows; Press choose { "Choose the original mix" }, missing { "Hear what is missing" }, add { "Add what is missing as a part" }, again { "Check again" }; std::unique_ptr<juce::FileChooser> chooser; int built = -2, builtFor = -1; bool fits = false, hadOriginal = false, wanted = false;
};
