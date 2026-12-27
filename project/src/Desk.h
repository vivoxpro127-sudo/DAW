// Runs the song: keeps the mixer in step with the song, and handles playing, jumping and repeating.
// Everything here belongs to one thread, the one that also runs the screen.
#pragma once
#include "Studio.h"

#include <set>

namespace wb {

// Measures a whole mix in the background: how loud the built-in band is, or how much the finished song must be turned up.
class Gauge {
public:
    Gauge(); ~Gauge();
    enum Kind { finished, band, height };
    void ask(MixPlan, int kind, uint64_t number);                   // replaces any earlier question of the same kind
    struct Answer { bool ready = false; uint64_t number = 0; double loudness = -70, peak = 0; };
    Answer take(int kind);
    static double measure(const MixPlan&, bool onlyBand, BuildControl* = nullptr, double* peak = nullptr);
private:
    struct Question { MixPlan plan; uint64_t number = 0; bool asked = false; std::shared_ptr<BuildControl> control; Answer answer; };
    void work();
    std::mutex lock; std::condition_variable wake; Question questions[3]; bool closing = false; std::thread thread;
};

class Desk {
public:
    explicit Desk(Studio&);
    ~Desk();

    // Called just before the mixer is replaced, because the next song runs at another sample rate. The sound card must let go of it.
    std::function<void()> mixerWillChange;
    Mixer& mixer() { return *sound; }
    double rate() const { return song.soundRate().perSecond; }

    void open(const Song&, const fs::path& folder);                 // another song: from the start, nothing soloed
    void update(const Song&);                                       // the same song after an edit, undo or redo
    void tick();                                                    // many times a second: takes in finished sounds

    void play();
    void pause();
    void seek(double seconds);
    bool playing() const { return sound->playing(); }
    double position() const;                                        // what is coming out of the speakers now, in seconds
    void setCardDelay(int samples) { cardDelay = samples; }

    const Listening& listening() const { return listen; }
    void setSolo(int part); void setStems(bool); void setCompare(bool); void setMissing(bool); void setAsFinished(bool);        // missing: only what the original has and the stems have not
    void askPeak() { peakAsked = true; askedPeak = 0; }             // how high the whole song reaches, measured once every sound is built
    double takePeak() { const double p = peakFound; peakFound = 0; return p; }          // 0 while it is not known
    void setClick(bool); bool clicking() const { return click; }                 // a click on every beat, never saved
    bool repeating() const { return repeat; }
    void setRepeat(bool);

    void previewNote(const Part&, const Note&);                     // one note at a fixed level, unless the song is playing

    struct PartState { Takes takes; std::string message; bool waiting = false; };
    const PartState& state(int part) const;
    const PartState& originalState() const { return state(0); }
    bool waiting() const;                                           // anything still being built or loaded
    bool measuring() const { return listen.asFinished && knownFinished != mixVersion; }
    uint64_t changes() const { return changeCount; }                // goes up whenever a state changes, so the screen knows to redraw

private:
    void refresh(bool jump = false, bool mixChanged = true);         // mixChanged: the saved song would sound different
    void placeRepeat();
    void askGauge();
    bool needed(const Part& p) const { return !p.muted || listen.solo == p.id || (listen.missing && countsAsStem(p)) || (listen.stems && heard(song, p, listen)); }
    void placeClick();
    int64_t samples(double s) const { return (int64_t) roundHalfUp(s * rate()); }

    Studio& studio; Gauge gauge; std::unique_ptr<Mixer> sound;
    Song song; fs::path folder; Listening listen; bool repeat = false, originalAsked = false, peakAsked = false; double peakFound = 0; uint64_t askedPeak = 0;
    double rest = 0; int cardDelay = 0, endings = 0, repeatSection = 0;
    struct Slot { std::map<int, AudioRecipe> recipes; Part part; Takes playing; PartState state; bool on = false; double match = 0; };      // recipes: one for each version in use
    std::map<int, Slot> slots; std::vector<Notes> pumpFrom; Timing pumpTiming, clickTiming; bool click = false; double clickSeconds = -1;
    uint64_t changeCount = 0; std::shared_ptr<const OwnKit> kit; std::string kitName;      // the drums last tried in the note editor
    double bandLoudness = 0, finishedLoudness = 0; bool bandKnown = false, finishedKnown = false;
    uint64_t mixVersion = 1, askedBand = 0, askedFinished = 0, knownFinished = 0; std::chrono::steady_clock::time_point lastChange;
};

} // namespace wb
