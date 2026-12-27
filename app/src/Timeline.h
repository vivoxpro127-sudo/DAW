// The stretch of the song that is shown, the ruler with bars and sections above the parts, and the picture of each part.
#pragma once
#include "Look.h"
#include "Session.h"

juce::Colour partColour(const wb::Part&);
juce::String clockText(double seconds, bool exact = false);
juce::String nameThatFits(const juce::String& name, float textSize, int width);

// Every part's picture shows the same stretch. Zooming and scrolling change it for all of them.
class TimeView {
public:
    explicit TimeView(Session& s) : session(s) {}
    std::function<void()> onChange;
    double from() const { return whole ? 0 : at; } double length() const { return std::max(.001, whole ? session.song().seconds : size); } double to() const { return from() + length(); }
    bool isWhole() const { return whole; }
    double xOf(double seconds, double width) const { return (seconds - from()) / length() * width; }
    double secondsAt(double x, double width) const { return from() + x / std::max(1., width) * length(); }
    void zoom(double factor, double around); void showWhole(); void moveTo(double from); void show(double from, double to);
    void follow(double position);                               // turns the page when playing runs out of view
    void songOpened() { whole = true; at = size = 0; }
    // What a wheel or touchpad does over a picture or the ruler. False: it was meant for the page.
    bool wheel(const juce::MouseEvent&, const juce::MouseWheelDetails&, double width);
    bool held = false;                                          // while the mouse drags it, playing does not turn the page
private:
    void set(double from, double length);
    Session& session; bool whole = true; double at = 0, size = 0;
};

// Pressing jumps, dragging moves the view.
class TimeArea : public juce::Component, public juce::SettableTooltipClient {
public:
    TimeArea(Session& s, TimeView& v) : session(s), view(v) {}
    void mouseDown(const juce::MouseEvent&) override; void mouseDrag(const juce::MouseEvent&) override; void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override; void mouseMagnify(const juce::MouseEvent&, float) override;
protected:
    double secondsAt(const juce::MouseEvent& e) const { return wb::clampTo(view.secondsAt(e.position.x, getWidth()), 0, session.song().seconds); }
    void placeLine(juce::Component&, int top = 0);
    Session& session; TimeView& view;
    struct Line : juce::Component { Line() { setInterceptsMouseClicks(false, false); } void paint(juce::Graphics& g) override { g.fillAll(Colours::now().ink); } };
private:
    double grabbed = 0; bool dragged = false;
};

class Ruler : public TimeArea, private juce::ScrollBar::Listener {
public:
    Ruler(Session&, TimeView&);
    void refresh() { place(); repaint(); } void moved() { placeLine(line); if (session.hasSong() && session.song().sectionAt(session.desk().position()) != lit) repaint(); }
    void paint(juce::Graphics&) override; void resized() override { place(); }
    static constexpr int height = 52;
private:
    int lit = -1;
    void place(); void scrollBarMoved(juce::ScrollBar*, double) override;
    juce::ScrollBar bar { false }; Line line;
};

class Lane : public TimeArea {
public:
    Lane(Session&, TimeView&, int part);
    void refresh();                                             // draws the waveform and the notes again
    void showPosition() { placeLine(line); }
    void setHeard(bool, const juce::String& why = {});          // why: what plays instead of it
    void paint(juce::Graphics&) override; void resized() override;
private:
    const int id; bool heard = true; juce::Image picture; juce::String message, instead; Line line;
    struct Drawn { wb::Notes notes; std::vector<wb::KitSound> sounds; wb::Takes takes; wb::Timing timing; std::vector<wb::Section> sections; juce::uint32 colour = 0, ink = 0; bool lanes = false, plays = false; double from = 0, length = 0; int width = 0, height = 0; bool operator==(const Drawn&) const = default; } drawn;       // what the picture shows, so it is only drawn again when that changes
};
