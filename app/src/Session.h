// Everything the screen works with: the open song, its history, its sound and its files. Lives on the screen thread.
#pragma once
#include "Desk.h"
#include "Export.h"
#include "History.h"
#include "Saver.h"
#include "SoundOutput.h"

#include <juce_events/juce_events.h>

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

    // ---- playing ----
    wb::Desk& desk() { return *player; }
    SoundOutput& output() { return card; }
    void playOrPause(); void seek(double seconds);
    void previewNote(const wb::Part&, const wb::Note&);
    void say(const juce::String&);

    // ---- opening and keeping ----
    std::vector<wb::Library::Entry> songs() const { return library.songs(); }
    const wb::fs::path& currentFolder() const { return folder; }
    bool isBuiltIn() const { return !song().builtIn.empty(); }
    void start();                                               // the song used last, or the supplied one
    void open(const wb::Library::Entry&);
    void startAgainOrRemove();
    using Done = std::function<void(juce::String trouble)>;     // empty when it worked
    void add(const wb::Library::Request&, Done);
    void addRecordings(const juce::File& vocals, const juce::File& original, Done);
    juce::StringArray fillMissing(const juce::Array<juce::File>&);      // takes the files the song is waiting for, returns the rest
    juce::String savedMessage() const;

    // ---- saving files ----
    void saveFiles(const wb::SaveChoices&, const juce::File& to, std::function<void(juce::String)> progress, std::function<void(juce::String trouble, wb::SaveReport)> done);
    void stopSaving() { if (saving) saving->cancelled = true; }
    bool isBusy() const { return working; }

    // ---- small settings that are not part of a song ----
    juce::var setting(const juce::String& name, const juce::var& otherwise = {}) const { return settings->getProperty(name).isVoid() ? otherwise : settings->getProperty(name); }
    void keepSetting(const juce::String& name, const juce::var&);
    void chooseOutput(const SoundOutput::Choice&);

private:
    void timerCallback() override;
    void use(wb::Opened);
    void changed(bool partsToo);
    bool ensureSound();
    void inBackground(std::function<void()> work);               // one job at a time, off the screen thread
    void onScreen(std::function<void()>);

    juce::File settingsFile; juce::DynamicObject::Ptr settings { new juce::DynamicObject };
    wb::Library library; wb::Saver saver { library }; wb::Studio studio; SoundOutput card; std::unique_ptr<wb::Desk> player; wb::History history; wb::fs::path folder;
    std::thread worker; bool working = false; std::shared_ptr<wb::BuildControl> saving; std::shared_ptr<std::atomic<bool>> alive { std::make_shared<std::atomic<bool>>(true) };
    uint64_t seen = 0; double lastSound = 0; bool wasPlaying = false, wasChecking = false; juce::String lastSaved;
};
