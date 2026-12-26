// What a song is: its parts, notes, sections and settings. Copies are cheap, because note lists are shared until changed.
#pragma once
#include "Mixer.h"

#include <array>
#include <filesystem>

namespace wb {

enum class Role { drums, bass, synth, guitar, strings, keys, brass, lead, voice };
constexpr int roleCount = 9;

// What each role starts with: colour, volume, pump, space, and the family of sounds listed first.
struct RoleStart { Role role; const char* id; uint32_t colour; double volume, pump, space; const char* family; };
const RoleStart& startFor(Role);
bool roleFrom(const std::string& id, Role&);

struct Style { const char* name; std::array<const char*, roleCount> sounds; };      // voice is empty: styles leave voices alone
const std::vector<Style>& styles();

// Where a part's sound comes from. A part can hold several, so replacements can be compared later on.
struct Source {
    enum class Kind { sound, recording } kind = Kind::sound;
    std::string sound;                      // for a built-in sound: its recipe
    std::string file, fingerprint;          // for a recording: its name in the Originals folder, and proof that it has not changed
    double loudness = 0; bool measured = false;
    bool operator==(const Source&) const = default;
};

using Notes = std::shared_ptr<const std::vector<Note>>;

struct Part {
    int id = 0;
    std::string name; Role role = Role::synth;
    double volume = 0, pump = 0, space = 0, tone = 0; bool muted = false;
    Notes notes;                            // none for a recording
    std::vector<Source> sources { Source {} }; int chosen = 0;

    const Source& source() const { return sources[(size_t) chosen]; }
    Source& source() { return sources[(size_t) chosen]; }
    bool isRecording() const { return source().kind == Source::Kind::recording; }
    bool isDrums() const { return role == Role::drums; }
    bool operator==(const Part&) const;
};

struct Section { int bar = 0; std::string name; bool operator==(const Section&) const = default; };        // the first bar is 0

struct Song {
    std::string title;
    std::string builtIn;                    // the name of the supplied song this is a copy of, if any
    double rate = 0;                        // 0 until the first recording decides it
    double bpm = 120, seconds = 0;
    std::vector<Section> sections;
    std::vector<Part> parts;
    Source original; bool hasOriginal = false, matchOriginal = true;    // the original band, to compare with
    Placement placement = Placement::balanced;

    bool operator==(const Song&) const = default;
    Rate soundRate() const { return { rate > 0 ? rate : kReferenceRate }; }
    double step() const { return 60 / bpm / 4; }            // seconds in a quarter-beat
    double bar() const { return 240 / bpm; }
    std::vector<Section> shownSections() const;             // one every 8 bars if the song has none
    int sectionAt(double seconds) const;
    double sectionStart(int) const, sectionEnd(int) const;
    double notesEnd() const;                                // seconds
    Part* find(int id); const Part* find(int id) const;
    int newId() const;
    bool holdsStyle(const Style&) const;
};

// Notes sorted by start, each with its own hidden number so that chosen notes stay chosen after undo.
Notes makeNotes(std::vector<Note>);

std::string cleanName(const std::string&);                  // safe as a file name on Windows
std::string lower(std::string);
std::filesystem::path pathFrom(const std::string& utf8);
std::string textFrom(const std::filesystem::path&);

} // namespace wb
