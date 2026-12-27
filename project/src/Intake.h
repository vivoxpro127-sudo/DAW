// Works out what each dropped file is, going by its name and folder: which stem, the finished mix, notes, or something else.
// Nothing here opens a sound file. A wrong guess only means a wrong name or colour, which can be corrected on the screen.
#pragma once
#include "Song.h"

namespace wb {

// band: everything but the vocals in one file. bandToCompare: the same, but only to compare with, when the owner says so
enum class What { stem, whole, band, bandToCompare, notes, songFile, project, analysis, lossy, ignored, unknown };

struct Known {
    What what = What::unknown; Role role = Role::other; bool sure = false;       // sure: the name says it
    std::string name;                                                            // to show, for a stem or for notes
    int set = 0;                                                                 // 0: the main stems. Above 0: another set of the same song, from its own folder
    std::string from;                                                            // that folder's name
    int part = 0;                                                                // set by the owner: this is another version of that part
};
// paths: with their folders, "/" between them. The answers are in the same order.
// title: of the song, if the name of a ZIP or folder tells.
std::vector<Known> recognise(const std::vector<std::string>& paths, const std::string& title = {});
bool sameTitle(const std::string&, const std::string&);     // apart from numbers, signs, capitals and the word "stems". Not if it is only the name of a part, such as "Bass"

// A song title from the name of a ZIP or folder, or from what several file names share.
std::string titleFrom(const std::string& name);
std::string titleFrom(const std::vector<std::string>& paths);

// The order parts are shown in.
int placeOf(Role);

} // namespace wb
