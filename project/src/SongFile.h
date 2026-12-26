// Reads and writes song files: the web page's own (".json") and this program's project files ("project.json").
#pragma once
#include "Json.h"
#include "NoteFile.h"

namespace wb {

// ---- the web page's song file, which this program also saves so that either can open it ----
struct OldSong {
    Song song;                                          // recordings carry the file name the song expects, ending in .wav
    std::vector<std::string> needs;                     // those names, without repeats
};
bool looksLikeOldSong(const Json&);
OldSong readOldSong(const Json&);                       // throws FileError
Json writeOldSong(const Song&, const std::string& id);

// ---- project.json ----
constexpr int kProjectVersion = 1;
Song readProject(const Json&);                          // throws FileError
Json writeProject(const Song&);

} // namespace wb
