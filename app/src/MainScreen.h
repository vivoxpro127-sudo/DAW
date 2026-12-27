// The whole window: the yellow header with the song's controls, the band styles, the parts, and undo below them.
#pragma once
#include "Boxes.h"
#include "PartRow.h"
#include "SongPanels.h"

class PlayButton : public juce::Button {
public:
    PlayButton(); bool playing = false; void paintButton(juce::Graphics&, bool, bool) override;
};

class Header : public juce::Component {
public:
    explicit Header(Session&);
    void rebuild(); void refresh(); void moved();
    int heightFor(int width) const; void resized() override; void paint(juce::Graphics& g) override { g.fillAll(kYellow); }
    static int sideFor(int width) { return std::max({ 16, width * 3 / 100, (width - 1240) / 2 + width * 3 / 100 }); }
    Press open { "New song" }, save { "Save files" }, sound { "Sound output" };
private:
    void placeSections();
    float titleSize(int width) const { return juce::jlimit(24.f, 38.f, (float) width * .044f); }
    Session& session; juce::String title; PlayButton play; Press repeat { "Repeat section" }, stems { "Hear the stems" }, compare { "Hear the original band" }, finished { "Hear as finished song" }; Words where { {}, lettering(16, Weight::heavy) };
    juce::Component strip; juce::Viewport stripView; std::vector<std::unique_ptr<Press>> sections; int lit = -1; std::vector<wb::Section> shown; wb::Timing shownTiming; Words name { {}, lettering(30, Weight::title) };
};

// Stays in place above the parts: speed and key, the ruler, and zooming. It lines up with the pictures of the parts below.
class TimeBar : public juce::Component {
public:
    TimeBar(Session&, TimeView&);
    void refresh(); int heightFor(int width) const { return PartRow::narrow(width) ? Ruler::height + 48 : Ruler::height; } void resized() override;
    Press facts { "" }; Ruler ruler;
private:
    Session& session; TimeView& view; Press out { "" }, in { "" }, whole { "Whole song" };
};

// What there is to see without a song: the place to drop one.
class DropHere : public juce::Component {
public:
    explicit DropHere(Session&);
    void refresh(); int heightFor(int width) const; void resized() override; void paint(juce::Graphics&) override; void over(bool on) { if (on != lit) { lit = on; repaint(); } }
    Press files { "Choose files" }, folder { "Choose a folder" }, goOn;
private:
    Session& session; bool lit = false; Words heading { "Drop your stems here", lettering(34, Weight::title) }, about { "A folder, a ZIP, or the WAV or FLAC files themselves. The program does the rest: it writes down their notes, makes the instruments, and plays the song.", lettering(16) }, more { "The finished song can come along, to compare with. Note files (MIDI), song files and projects from this program open too. Your files are copied and never changed.", lettering(14), true };
};

class MainScreen : public juce::Component, public juce::FileDragAndDropTarget, private Session::Listener, private juce::Timer {
public:
    explicit MainScreen(Session&);
    ~MainScreen() override;
    void resized() override; void paint(juce::Graphics& g) override; bool keyPressed(const juce::KeyPress& k) override { return shortcut(k); }
    bool shortcut(const juce::KeyPress&);
    bool isInterestedInFileDrag(const juce::StringArray&) override { return true; } void filesDropped(const juce::StringArray&, int, int) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { dropping = true; drop.over(true); repaint(); } void fileDragExit(const juce::StringArray&) override { dropping = false; drop.over(false); repaint(); } void paintOverChildren(juce::Graphics&) override;
    void lookChanged();                                         // Windows went from light to dark or back
    void take(const juce::StringArray& files);
    void compareWithOriginal() { openPanel(3); }                // or closes it
private:
    void songOpened() override; void songChanged() override; void soundsChanged() override; void moved() override; void said(const juce::String&) override; void timerCallback() override;
    void showBox(std::unique_ptr<Box>); void choose(bool wholeFolder); void layPage(); void removeLabel(); void toggleRow(int id); void showMessage(); void openPanel(int which); void addPart(); int rowsWidth() const;
    Session& session; TimeView time; Header header; TimeBar bar; juce::TooltipWindow tips { this, 600 };
    struct Page : juce::Component {} page; juce::Viewport view; Words stylesHeading { "Instruments", lettering(18, Weight::heavy) }, stylesNote { "One press changes every instrument. You can still pick each one yourself below.", lettering(14), true };
    DropHere drop { session };
    std::vector<std::unique_ptr<Press>> styles; Press likeStems { "Like the stems" }; std::vector<std::unique_ptr<PartRow>> rows; WholeSong whole; Press speed { "Speed, bars and key" }, sections { "Sections" }, make { "Turn the stems into instruments" }, add { "Add a part" }; std::unique_ptr<SongPanel> panel; int panelOpen = 0; Press undo { "Undo" }, redo { "Redo" }, remove, about { "About" }; Words saved { {}, lettering(14), true };
    juce::String message; Words messageText { {}, lettering(15, Weight::strong) }; Press messageClose { "Close" }; std::unique_ptr<Box> box; std::unique_ptr<juce::FileChooser> chooser; bool dropping = false, sure = false; wb::fs::path openFolder; int openPart = 0;
};
