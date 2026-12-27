// Saves the finished song, its parts, its notes and its song file, into a ZIP or a folder, with a short report of what was used.
#pragma once
#include "Studio.h"

namespace wb {

struct SaveChoices {
    bool mix = true, parts = false, notes = true, song = true; Depth depth = Depth::bits24; bool zip = true;
    bool finish = true;                         // bring the finished song to an even loudness, the one step that playing leaves out
    double from = 0, to = -1; std::string stretch;      // only this stretch, in seconds, and what it is called. The notes and the song file hold the same stretch
};
struct SaveReport { fs::path where; std::vector<std::string> warnings; };

// to: the ZIP file to make, or the folder to make the song's own folder in. An existing folder is never written into.
// Waits for parts that are still being built. If one cannot be built, it is named in the warnings and the rest is saved.
SaveReport saveFiles(const Song&, const fs::path& folder, Studio&, const SaveChoices&, const fs::path& to, const std::function<void(const std::string&)>& say = {}, BuildControl* = nullptr);

std::string sourceReport(const Song&, const SaveChoices&, const std::vector<std::string>& warnings);

// Everything another computer needs to open the project: its settings and exact copies of its recordings, as one ZIP.
void packProject(const Song&, const fs::path& folder, const fs::path& zip, BuildControl* = nullptr);

} // namespace wb
