// The windows that open over the main screen: open a song, save files, sound output, what a dropped recording is, and about.
#pragma once
#include "Look.h"
#include "Session.h"

// Darkens the screen and shows a panel in the middle. Escape closes it.
class Box : public juce::Component {
public:
    explicit Box(const juce::String& title);
    std::function<void()> onClose;
    virtual bool mayClose() const { return true; }
    void close() { if (mayClose() && onClose) onClose(); }
    void resized() override; void paint(juce::Graphics&) override; bool keyPressed(const juce::KeyPress&) override; void mouseDown(const juce::MouseEvent&) override {}
    virtual juce::Component* first() { return nullptr; }        // where the keyboard starts
protected:
    // Lays the panel's contents out from the top. Called once to measure and once to place.
    class Stack {
    public:
        Stack(juce::Rectangle<int> r, bool forReal) : area(r), place(forReal) {}
        void add(juce::Component& c, int h, int gap = 0) { if (!c.isVisible()) return; if (place) c.setBounds(area.getX(), area.getY() + used, area.getWidth(), h); used += h + gap; }
        void add(Words& w, int gap = 0) { add(w, std::max(w.heightFor(area.getWidth()), 1), gap); }
        juce::Rectangle<int> row(int h, int gap = 0) { const juce::Rectangle<int> r(area.getX(), area.getY() + used, area.getWidth(), h); used += h + gap; return r; }
        juce::Rectangle<int> area; const bool place; int used = 0;
    };
    virtual void layOut(Stack&) = 0;
    static void buttonsRight(Stack&, std::vector<Press*>);
    void again() { resized(); repaint(); }
    juce::Component panel; Words heading;
private:
    struct Inside : juce::Component { void paint(juce::Graphics&) override; } inside; juce::Viewport view;
};

// A labelled place for one file: press to choose, or drop a file on it.
class FileField : public juce::Component, public juce::FileDragAndDropTarget {
public:
    FileField(const juce::String& label, const juce::String& patterns);
    juce::File file() const { return chosen; } void set(const juce::File&);
    std::function<void()> onChange; std::function<void(juce::String)> onRefused;
    static constexpr int height = 78;
    void resized() override; void paint(juce::Graphics&) override;
    bool isInterestedInFileDrag(const juce::StringArray&) override { return isEnabled(); } void filesDropped(const juce::StringArray&, int, int) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { over = true; repaint(); } void fileDragExit(const juce::StringArray&) override { over = false; repaint(); }
    Press choose { "Choose a file" }, clear { "Remove" };
private:
    juce::String label, patterns; juce::File chosen; std::unique_ptr<juce::FileChooser> chooser; bool over = false;
};

class OpenBox : public Box {
public:
    explicit OpenBox(Session&);
    void use(const juce::File& song, const juce::File& vocals, const juce::File& original);
    bool mayClose() const override { return !busy; } juce::Component* first() override { return &name; }
private:
    void layOut(Stack&) override; void go();
    Session& session; Words about, nameLabel, status; juce::TextEditor name; FileField file, vocals, original; Press cancel { "Cancel" }, open { "Open" }; bool busy = false;
};

class SaveBox : public Box {
public:
    explicit SaveBox(Session&);
    bool mayClose() const override { return !busy; }
private:
    void layOut(Stack&) override; void go(); void start(const juce::File&);
    Session& session; Words about, status, depthLabel, whereLabel; juce::ToggleButton mix { "Finished song" }, parts { "Each part on its own" }, notes { "MIDI file" }, song { "Song file, to open here again" };
    juce::ComboBox depth, where; Press shut { "Close" }, save { "Save" }, show { "Show it in its folder" }; bool busy = false; std::unique_ptr<juce::FileChooser> chooser; juce::File result;
};

// What is heard and how: the sound card, and two choices that belong to the song.
class SoundBox : public Box {
public:
    explicit SoundBox(Session&);
private:
    void layOut(Stack&) override; void fill(bool lookAgain); void explain();
    Session& session; Words about, warning, songHeading; juce::ComboBox list; Press again_ { "Look again" }, done { "Close" }; std::vector<SoundOutput::Choice> all; juce::ToggleButton match, asPage; Words matchNote, asPageNote;
};

// Asks what a dropped recording is.
class RecordingBox : public Box {
public:
    RecordingBox(Session&, const juce::File&, std::function<void(juce::File)> forNewSong);
    bool mayClose() const override { return !busy; }
private:
    void layOut(Stack&) override; void add(bool asVocals);
    Session& session; juce::File file; Words about, status; Press vocals { "Vocals" }, original { "Original band, to compare" }, fresh { "For a new song" }, cancel { "Cancel" }; bool busy = false;
};

class AboutBox : public Box {
public:
    AboutBox();
private:
    void layOut(Stack&) override; Words about; juce::TextEditor notices; Press done { "Close" };
};
