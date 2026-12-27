// Everything the screen works with: the open song, its history, its sound and its files. Lives on the screen thread.
#pragma once
#include "Convert.h"
#include "Desk.h"
#include "Ear.h"
#include "Export.h"
#include "History.h"
#include "Import.h"
#include "Saver.h"
#include "SoundOutput.h"

#include <juce_events/juce_events.h>
#include <optional>

juce::String text(const std::string&);                          // from the engine's text to the screen's
juce::String text(const char*);
std::string plain(const juce::String&);
wb::fs::path pathOf(const juce::File&);
juce::File fileOf(const wb::fs::path&);

class Session : private juce::Timer {
public:
    Session(const juce::File& songsFolder, const juce::File& builtInFolder, const juce::File& settingsFile);
    ~Session() override;

    struct Listener {
        virtual ~Listener() = default;
        virtual void songOpened() {}                            // another song, or its parts changed: build the screen again
        virtual void songChanged() {}                           // values or notes changed
        virtual void soundsChanged() {}                         // something finished building, or a message changed
        virtual void moved() {}                                 // about 60 times a second while playing, and after any jump
        virtual void said(const juce::String&) {}               // a message for the note line
    };
    juce::ListenerList<Listener> listeners;

    // ---- the song ----
    bool hasSong() const { return !folder.empty(); }
    const wb::Song& song() const { return history.now(); }
    bool edit(const std::function<void(wb::Song&)>&, int gesture = 0);
    bool editPart(int id, const std::function<void(wb::Part&)>&, int gesture = 0);
    int newGesture() { return history.newGesture(); }
    void endGesture() { history.endGesture(); listeners.call(&Listener::songChanged); }
    bool canUndo() const { return history.canUndo(); } bool canRedo() const { return history.canRedo(); }
    void undo(); void redo();
    // Bars and speed. With recordings only the bar lines move. Without any, the song itself plays faster or slower.
    void changeSpeed(const wb::Timing&, int gesture = 0); void moveBars(const wb::Timing&, int gesture = 0);

    // ---- playing ----
    wb::Desk& desk() { return *player; }
    SoundOutput& output() { return card; }
    void playOrPause(); void seek(double seconds);
    void previewNote(const wb::Part&, const wb::Note&);
    void say(const juce::String&); void sayOfCard(const juce::String&);
    double tooLoudBy() const { return tooLoud > 1 ? 20 * std::log10((double) tooLoud) : 0; }     // dB above what a sound card can play, since the last change

    // ---- listening to the stems, in the background ----
    void hear(int find);                                        // some of Song::find...
    int hearing() const { return hearingFor; }                  // what is being looked for now, 0 for nothing
    const wb::Findings* findings() const { return found ? &*found : nullptr; }
    int findingsNumber() const { return timesFound; }           // another one for every new check
    bool findingsFit() const { return found && foundFor == stemsNow(); }       // false once the stems have changed since

    // ---- turning stems into notes and instruments, in the background too. Newly dropped stems start by themselves ----
    bool canMakeInstruments() const; void makeInstruments(); void stopMaking();
    const juce::String& making() const { return makingNow; }    // what is being done, empty for nothing

    // ---- opening and keeping ----
    // One song at a time, and none at the start. Every song stays in its folder, and the one before can be gone on with.
    const wb::fs::path& currentFolder() const { return folder; }
    juce::String songBefore() const;                            // its name, empty if there is none
    void goOn();                                                // opens it
    void close();                                               // puts the song away, for another one
    void remove();                                              // moves its folder to the recycle bin
    using Done = std::function<void(juce::String trouble)>;     // empty when it worked
    using Progress = std::function<void(juce::String)>;
    void lookAt(const juce::StringArray& files, std::function<void(std::shared_ptr<wb::Delivery>, juce::String trouble)>);
    void bringIn(std::shared_ptr<wb::Delivery>, const juce::String& title, bool intoThisSong, Progress, Done);
    void addVersion(int part, const juce::File&, Done);
    void addOriginal(const juce::File&, Done);                  // the finished mix, to compare the stems with
    void useAsOriginal(int part);                               // a part that turned out to be the finished mix
    void addLeftOut(Done);                                      // what the original mix has and the stems have not, as a part of its own
    void pack(const juce::File& zip, Done);                     // the whole project, for another computer
    juce::StringArray fillMissing(const juce::Array<juce::File>&);      // takes the files the song is waiting for, returns the rest
    juce::String savedMessage() const;

    // ---- saving files ----
    void saveFiles(const wb::SaveChoices&, const juce::File& to, std::function<void(juce::String)> progress, std::function<void(juce::String trouble, wb::SaveReport)> done);
    void stopWork() { if (job) job->cancelled = true; }          // whatever runs in the background: saving or bringing in
    bool isBusy() const { return working; }

    // ---- small settings that are not part of a song ----
    juce::var setting(const juce::String& name, const juce::var& otherwise = {}) const { return settings->getProperty(name).isVoid() ? otherwise : settings->getProperty(name); }
    void keepSetting(const juce::String& name, const juce::var&);
    void chooseOutput(const SoundOutput::Choice&);

private:
    void timerCallback() override;
    void use(wb::Opened); void noSong();
    void changed(bool partsToo);
    bool ensureSound();
    void inBackground(std::function<void()> work);               // one job at a time, off the screen thread
    void onScreen(std::function<void()>);
    void make(); void added(const wb::Added&, const wb::fs::path& at, const Done&); void stopHearing(); void heardAll(const wb::Findings&);
    std::vector<wb::Source> stemsNow() const;

    juce::File settingsFile; juce::DynamicObject::Ptr settings { new juce::DynamicObject };
    wb::Library library; wb::Saver saver { library }; wb::Studio studio; SoundOutput card; std::unique_ptr<wb::Desk> player; wb::History history; wb::fs::path folder;
    std::thread worker; bool working = false; std::shared_ptr<wb::BuildControl> job; std::shared_ptr<std::atomic<bool>> alive { std::make_shared<std::atomic<bool>>(true) };
    std::thread ear; std::shared_ptr<wb::BuildControl> earControl; int hearingFor = 0; bool hearFailed = false; std::optional<wb::Findings> found; std::vector<wb::Source> foundFor; int timesFound = 0; float tooLoud = 0;
    uint64_t seen = 0; double lastSound = 0; bool wasPlaying = false, wasChecking = false, ofCard = false; bool settling = false; juce::String lastSaved, shownMessage, underneath, makingNow, arrival;       // arrival: what was told when files came in
};
