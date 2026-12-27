// Songs on disk. Every song is an ordinary folder:
//   project.json   the settings, readable, with a version number
//   Originals      exact copies of the recordings, each with a fingerprint
//   Backups        automatic copies of project.json, for recovery
// Everything here may run in the background: nothing touches the screen or the sound.
#pragma once
#include "SongFile.h"
#include "WavFile.h"

#include <functional>

namespace wb {

namespace fs = std::filesystem;

struct Opened { Song song; fs::path folder; std::vector<std::string> messages; };          // messages: things to tell the user

class Library {
public:
    // builtIn: the folder of supplied songs beside the program. toBin: moves a folder to the recycle bin, true if it worked.
    Library(fs::path root, fs::path builtIn, std::function<bool(const fs::path&)> toBin = {});

    struct Entry { std::string title; fs::path folder; std::string builtIn; };              // no folder yet: a supplied song never opened
    std::vector<Entry> songs() const;                                                       // supplied songs first, then by name

    std::string title(const fs::path& folder) const;                                        // of the song kept there, empty if there is none
    Opened open(const fs::path& folder) const;
    Opened openBuiltIn(const std::string& name) const;                                      // the kept copy, or a new one
    Opened startAgain(const std::string& name, const fs::path& folder) const;

    // Note file (.mid), song file (.json), a ZIP saved by either program, or a project folder's project.json.
    struct Request { std::string name; fs::path file, vocals, original; };
    Opened add(const Request&, const std::function<void(const std::string&)>& progress = {}) const;

    void save(const fs::path& folder, const Song&) const;                                   // whole or not at all: never half a file
    void backUp(const fs::path& folder) const;                                              // keeps the 20 newest
    void remove(const fs::path& folder) const;

    // Copies a recording into the project, exactly, and checks the copy. Sets the project's rate if this is its first.
    static WavInfo check(const Song&, const fs::path& wav, const std::string& what);        // throws FileError if it cannot be used
    void addRecording(const fs::path& folder, Song&, Source&, const fs::path& wav, const std::string& what) const;
    // Adds vocals, the original band or both to a song that is already open. Returns the changed song; nothing is saved yet.
    Song addTo(const fs::path& folder, Song, const fs::path& vocals, const fs::path& original) const;
    // Which missing recording a dropped file must be, going by its name: a part's number, 0 for the original band, -1 for neither.
    static int missingFor(const Song&, const fs::path& wav);
    Song fill(const fs::path& folder, Song, int missing, const fs::path& wav) const;
    static fs::path recording(const fs::path& folder, const Source& s) { return folder / "Originals" / pathFrom(s.file); }

    const fs::path& root() const { return where; }
    std::vector<std::string> voiceWords() const;

    fs::path newFolder(const std::string& title) const;                                     // throws FileError

private:
    void putVocals(const fs::path& folder, Song&, const fs::path& wav) const;
    void fillMissing(const fs::path& folder, Song&, const std::function<fs::path(const std::string&)>& find) const;
    fs::path where, supplied; std::function<bool(const fs::path&)> bin;
};

std::string thousands(double);                                                              // 48000 -> "48,000"
std::string readWhole(const fs::path&);                                                     // throws FileError
void writeWhole(const fs::path&, const std::string&);                                       // through a second file, so a crash cannot leave half

} // namespace wb
