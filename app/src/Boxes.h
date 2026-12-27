// The windows that open over the main screen: open a song, save files, sound output, and about.
#pragma once
#include "Look.h"
#include "Timeline.h"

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
    virtual int widest() const { return 560; }
    static void buttonsRight(Stack&, std::vector<Press*>);
    void again() { resized(); repaint(); }
    juce::Component panel; Words heading;
private:
    struct Inside : juce::Component { void paint(juce::Graphics&) override; } inside; juce::Viewport view;
};

// Opens anything: a ZIP, a folder or loose files of any song. Shows what each file seems to be, and lets that be corrected.
class OpenBox : public Box, public juce::FileDragAndDropTarget {
public:
    explicit OpenBox(Session&);
    void look(const juce::StringArray& files);                  // adds these to what was chosen before
    bool mayClose() const override { return !busy; } juce::Component* first() override { return &files; }
    static std::unique_ptr<juce::FileChooser> chooserFor(Session&, bool wholeFolder); static int chooserKind(bool wholeFolder);
    bool isInterestedInFileDrag(const juce::StringArray&) override { return !busy; } void filesDropped(const juce::StringArray& f, int, int) override { look(f); }
private:
    void layOut(Stack&) override; int widest() const override { return 700; } void choose(bool folder); void list(); bool clear() const; void goWhenFree(); void go(bool here); void working(bool); void tell(const juce::String&, bool trouble);
    struct Item { size_t index; std::unique_ptr<Words> name; std::unique_ptr<juce::ComboBox> what; };
    Session& session; Words about, nameLabel, status, foundLabel; juce::TextEditor name; Press files { "Choose files" }, folder { "Choose a folder" }, cancel { "Cancel" }, add { "Add to this song" }, open { "Make a new song" }; std::vector<Item> items; juce::StringArray chosen; std::shared_ptr<wb::Delivery> found; bool busy = false, addFirst = false; std::unique_ptr<juce::FileChooser> chooser;
};

class SaveBox : public Box {
public:
    explicit SaveBox(Session&);
    bool mayClose() const override { return !busy; }
    void start(const juce::File& place);                        // saves there: a ZIP file or a folder
private:
    void layOut(Stack&) override; void go(); bool range(wb::SaveChoices&);
    void pack(); void working(bool);
    Session& session; Words about, status, depthLabel, whereLabel, stretchLabel { "How much of the song", lettering(15, Weight::strong) }, packNote; juce::ComboBox stretch; Words fromLabel { "From bar", lettering(14) }, toLabel { "up to and including bar", lettering(14) }; juce::TextEditor fromBar, toBar; juce::ToggleButton even; Press packIt { "Pack the whole project" }; juce::ToggleButton mix { "Finished song" }, parts { "Each part on its own" }, notes { "MIDI file" }, song { "Song file, to open here again" };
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

class AboutBox : public Box {
public:
    AboutBox();
private:
    void layOut(Stack&) override; Words about; juce::TextEditor notices; Press done { "Close" };
};
