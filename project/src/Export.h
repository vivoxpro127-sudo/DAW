// Saves the finished song, its parts, its notes and its song file, into a ZIP or a folder.
#pragma once
#include "Studio.h"

namespace wb {

struct SaveChoices { bool mix = true, parts = false, notes = true, song = true; Depth depth = Depth::bits24; bool zip = true; };
struct SaveReport { fs::path where; std::vector<std::string> warnings; };

// to: the ZIP file to make, or the folder to make the song's own folder in. An existing folder is never written into.
// Waits for parts that are still being built. If one cannot be built, it is named in the warnings and the rest is saved.
SaveReport saveFiles(const Song&, const fs::path& folder, Studio&, const SaveChoices&, const fs::path& to, const std::function<void(const std::string&)>& say = {}, BuildControl* = nullptr);

} // namespace wb
