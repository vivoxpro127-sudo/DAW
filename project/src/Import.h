// Turns whatever was dropped (files, folders or ZIPs of any song) into a song, or adds it to one that is open.
// Every recording is copied into the project exactly as it is. Files that cannot be used are left out, and the reason is told.
#pragma once
#include "Intake.h"
#include "Library.h"
#include "Zip.h"

namespace wb {

struct Delivery {
    struct Item { std::string path; fs::path file; bool zipped = false; ZipReader::Entry entry {}; uint64_t size = 0; Known known; };      // file: the file itself, or the ZIP it is in
    std::vector<Item> items; std::string title;
    fs::path whole;                                             // set if this is a project or a song file, to be opened as one: hand it to Library::add
    int count(What) const; bool hasSound() const { return count(What::stem) + count(What::band) + count(What::whole) > 0; }
    std::string describe() const;                               // "5 stems, the original mix and notes"
};
Delivery lookAt(const std::vector<fs::path>& dropped);          // throws FileError if nothing in it can be used
// The same files, meant for this song. If it has stems but no original mix, a file with the song's name is taken as that, and so is a single one whose name tells nothing.
bool expect(Delivery&, const Song& here);                       // true if that changed anything

using Say = std::function<void(const std::string&)>;
Opened importSong(const Library&, const Delivery&, const std::string& title, const Say& = {}, BuildControl* = nullptr);
struct Added { Song song; std::vector<std::string> messages; };
Added importInto(const fs::path& folder, const Song&, const Delivery&, const Say& = {}, BuildControl* = nullptr);      // nothing is saved yet
Added importVersion(const fs::path& folder, const Song&, int part, const fs::path& file, BuildControl* = nullptr);     // another version of one stem

// What the original mix has and the stems have not, saved exactly as a stem of its own. With it the stems add up to the original.
Added addLeftOut(const fs::path& folder, const Song&, class Studio&, BuildControl* = nullptr);

} // namespace wb
