// Builds the parts and loads the recordings in the background, and remembers recent ones so undo is instant.
#pragma once
#include "Library.h"
#include "MixRules.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace wb {

using Audio = std::shared_ptr<const PartAudio>;

// Everything that decides how one part sounds before the mixer. The same recipe always gives the same sound.
struct AudioRecipe {
    std::string sound; Notes notes; Timing timing; double seconds = 0; Placement placement = Placement::balanced;    // a built part
    fs::path file; std::string fingerprint;                                                                    // or a recording
    double rate = 0;
    Playing playing; std::shared_ptr<const OwnTone> own; fs::path kit;                                         // how a built part is played, and its own instrument or kit
    fs::path stem; std::string stemPrint; int64_t stemShift = 0;                                               // the stem it follows
    bool operator==(const AudioRecipe&) const = default;
    bool isRecording() const { return !file.empty(); }
};
AudioRecipe recipeOf(const Song&, const Part&, int source, const fs::path& folder);
inline AudioRecipe recipeOf(const Song& s, const Part& p, const fs::path& folder) { return recipeOf(s, p, p.chosen, folder); }
AudioRecipe recipeOfOriginal(const Song&, const fs::path& folder);

class Studio {
public:
    explicit Studio(int workers = 0);                               // 0: as many as this computer has to spare, up to 4
    ~Studio();

    // The complete list of what is needed now, most urgent first. Work on anything else is dropped.
    void want(std::vector<AudioRecipe>);

    struct State { Audio audio; std::string trouble, note; int percent = -1; bool isWaiting() const { return !audio && trouble.empty(); } };
    State look(const AudioRecipe&) const;                           // note: a message about something that did load
    State waitFor(const AudioRecipe&, const BuildControl* = nullptr);       // for saving: builds it even if nobody else wants it
    void tryAgain(const AudioRecipe&);

    static Audio make(const AudioRecipe&, BuildControl* = nullptr, std::string* note = nullptr);     // on this thread; throws
    static std::string soundFile(const KitSound&);                  // the name of its file
    static OwnKit readKit(const fs::path& folder, double rate); static void writeKit(const fs::path& folder, const OwnKit&, double rate, const std::vector<KitSound>& = {});      // one WAV file for each hit

private:
    struct Job { AudioRecipe recipe; BuildControl control; Audio audio; std::string trouble, note; bool wanted = true, running = false, done = false; uint64_t used = 0; int waiting = 0; };
    std::shared_ptr<Job> find(const AudioRecipe&) const;
    void tidy();
    void work();
    mutable std::mutex lock; std::condition_variable wake, finished;
    std::vector<std::shared_ptr<Job>> jobs; std::vector<std::thread> threads; bool closing = false; uint64_t counter = 0;
};

} // namespace wb
