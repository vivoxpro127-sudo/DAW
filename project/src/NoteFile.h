// Reads and writes note files (.mid).
#pragma once
#include "Song.h"

namespace wb {

struct FileError : std::runtime_error { using std::runtime_error::runtime_error; };      // the message is ready to show

struct NoteFile {
    struct Track { std::string name; bool drums = false; int instrument = 0; std::vector<Note> notes; };
    Timing timing; bool hasSpeed = false, hasMeter = false;         // whether the file says so itself
    Key key; std::vector<Track> tracks; std::vector<Section> sections;
    std::vector<std::string> ignored;       // things in the file that this version does not use yet, in plain words
};

NoteFile readNoteFile(const std::vector<uint8_t>&);
std::vector<uint8_t> writeNoteFile(const Song&);

// Guesses a role from the part's name, then from any sung words, then from the instrument number.
// More words that mean "voice" can be supplied, for example singers' names.
Role guessRole(const NoteFile::Track&, const std::vector<std::string>& voiceWords = {});

// A new song from a note file, with the starting values of each role.
Song songFrom(const NoteFile&, const std::vector<std::string>& voiceWords = {});

} // namespace wb
