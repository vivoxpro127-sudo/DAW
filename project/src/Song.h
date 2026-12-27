// What a song is: its parts, notes, sections and settings. Copies are cheap, because note lists are shared until changed.
#pragma once
#include "Mixer.h"
#include "OwnSound.h"
#include "Timing.h"

#include <array>
#include <filesystem>

namespace wb {

// The first nine are the web page's. The others were added for stems, and count as one of the nine where the web page is concerned.
enum class Role { drums, bass, synth, guitar, strings, keys, brass, lead, voice, backing, percussion, woodwind, effects, other };
constexpr int roleCount = 14, oldRoleCount = 9;

// What each role starts with: colour, volume, pump, space, and the family of sounds listed first. The last three are for built-in sounds.
struct RoleStart { Role role; const char* id; const char* label; uint32_t colour; double volume, pump, space; const char* family; Role old; };
const RoleStart& startFor(Role);
bool roleFrom(const std::string& id, Role&);

struct Style { const char* name; std::array<const char*, oldRoleCount> sounds; const char* soundFor(Role r) const { return sounds[(size_t) startFor(r).old]; } };      // voice is empty: styles leave voices alone
const std::vector<Style>& styles();

// Two sounds are not in the list of built-in ones: a part's own instrument or kit, made to resemble its stem. They are chosen like any other.
inline constexpr const char *kOwnTone = "own-tone", *kOwnKit = "own-kit";
inline bool isOwn(const std::string& sound) { return sound == kOwnTone || sound == kOwnKit; }
// How a part plays its notes, whatever sound it has. follow: how closely its loudness and tone move along with the stem, 0 to 1. tuning: cents.
struct Playing { double follow = 0, tuning = 0; ToneKnobs knobs; bool operator==(const Playing&) const = default; };
// Its effects, besides tone, space and pump. echoSteps: time between echoes, in steps of a quarter of a beat.
struct Effects { double drive = 0, low = 0, mid = 0, punch = 0, width = 0, echo = 0, echoSteps = 3; bool operator==(const Effects&) const = default; };

// Where a part's sound comes from. A part can hold several, so replacements can be compared later on.
struct Source {
    enum class Kind { sound, recording } kind = Kind::sound;
    std::string sound;                      // for a built-in sound: its recipe
    std::string file, fingerprint;          // for a recording: its name in the Originals folder, and proof that it has not changed
    double loudness = 0; bool measured = false;
    // A stem plays exactly as it is in its file. Other recordings are matched to the loudness of the built-in sounds.
    // For a built-in sound that stands in for a stem: it plays at the stem's loudness.
    bool ownLevel = false;
    int64_t shift = 0;                      // nudged: this many samples later, or earlier if below 0
    std::string label;                      // where this version came from, if there are several
    double match() const;                   // dB to add before the volume
    bool operator==(const Source&) const = default;
};
// One of the sounds a part brought along from its stem, and the key that plays it. name: for the screen. as: the key a common kit or instrument has for it. also: the other notes, if it is a chord
struct KitSound { int key = 60, take = 0, as = 60; std::string name; std::vector<int> also {}; bool operator==(const KitSound&) const = default; };
struct Pick { int bar = 0, source = 0; bool operator==(const Pick&) const = default; };         // from this bar on, play this version

using Notes = std::shared_ptr<const std::vector<Note>>;

struct Part {
    int id = 0;
    std::string name; Role role = Role::synth;
    double volume = 0, pump = 0, space = 0, tone = 0, position = 0; bool muted = false;      // position: -1 left to 1 right
    uint32_t colour = 0; std::string label; // the owner's own colour and note. 0: the role's colour
    bool spare = false;                     // holds the same music as other parts, so it does not count when the stems are added up
    Notes notes;                            // a recording can have notes too, if a note file came with it
    Playing playing; Effects effects;
    std::shared_ptr<const OwnTone> own;     // its own instrument, if it has one
    std::string ownKit;                     // or the folder in the project that holds its own recorded sounds
    std::vector<KitSound> kitSounds;        // what is in there. Empty for the simpler kits with one sound for each kind of drum
    int from = 0;                           // made out of this part's stem, together with others. Silent while the stem itself plays
    bool band = false;                      // the whole song without the singing, in one recording. While it plays, everything else but the voices is silent
    std::vector<Source> sources { Source {} }; int chosen = 0; std::vector<Pick> picks;       // picks: another version in some sections

    const Source& source() const { return sources[(size_t) chosen]; }
    Source& source() { return sources[(size_t) chosen]; }
    bool isRecording() const { return source().kind == Source::Kind::recording; }
    bool isDrums() const { return role == Role::drums || role == Role::percussion; }
    bool lanes() const { return isDrums() || (role == Role::effects && !kitSounds.empty()); }       // its notes are sounds, not tones
    bool isVoice() const { return role == Role::voice || role == Role::backing; }
    bool playsSounds() const { return notes && !isRecording(); }
    int stem() const;                       // which of the sources is the stem it was made from, or -1
    bool converted() const { return notes && stem() >= 0; }                                      // a stem whose notes the program has written down
    const char* ownSound() const { return own ? kOwnTone : !ownKit.empty() ? kOwnKit : nullptr; }
    std::vector<int> used() const;          // every version that is heard somewhere, the chosen one first
    int sourceAt(int bar) const;
    void pick(int fromBar, int toBar, int source);          // plays this version in these bars only
    void useSound(const std::string& sound);                // plays its notes with a built-in sound, as loud as the recording it stands in for
    bool operator==(const Part&) const;
};

struct Section { int bar = 0; std::string name; bool operator==(const Section&) const = default; };        // the first bar is 0

// 0 is C. Below 0: not known.
struct Key { int tonic = -1; bool minor = false; bool known() const { return tonic >= 0; } std::string name() const; bool operator==(const Key&) const = default; };
bool keyFrom(const std::string&, Key&);     // "F# minor", "Bb", "Am"

struct Song {
    std::string title;
    std::string builtIn;                    // the name of the supplied song this is a copy of, if any
    double rate = 0;                        // 0 until the first recording decides it
    Timing timing; double seconds = 0;
    Key key; std::vector<Section> sections;
    bool guessedSpeed = false, guessedKey = false, guessedSections = false;                 // worked out from the sound, and not yet confirmed
    enum { findSpeed = 1, findKey = 2, findSections = 4, findPlaces = 8, findAll = 15, findNotes = 16 }; int toFind = 0;     // what still has to be worked out. Places: whether the stems line up, only when asked. Notes: turning stems into notes and instruments
    std::vector<Part> parts;
    Source original; bool hasOriginal = false, matchOriginal = true;    // the original band, to compare with
    bool originalIsWhole = false;                                       // the original is the finished mix with its vocals, not only the band
    std::string originalLeftOut;                                        // why a finished mix that was offered is not here, in words for the owner
    Placement placement = Placement::balanced;
    bool compressors = true; double volume = 0;                         // for the whole song. Songs made of stems start without the compressors
    bool finish = true;                                                 // bring the saved song to an even loudness

    bool operator==(const Song&) const = default;
    Rate soundRate() const { return { rate > 0 ? rate : kReferenceRate }; }
    double bpm() const { return timing.bpm(); }
    double step() const { return timing.step(); }           // seconds in a quarter-beat, at the main speed
    double bar() const { return timing.changes()[0].steps() * step(); }
    int bars() const { return std::max(1, timing.barAt(seconds - .001) + 1); }
    bool hasStems() const;                                  // parts that came as recordings with a level of their own, whatever plays them now
    bool hasRecordings() const;                             // any at all, the original included
    int nearestBar(double seconds) const;
    // Corrects where the bars are. Everything stays at its moment: notes keep sounding when they did, sections go to the nearest bar.
    void moveBars(const Timing&);
    // Plays faster or slower. Only for songs without recordings, because a recording's speed cannot be changed.
    void setSpeed(const Timing&);
    bool useAsOriginal(int part);           // this recording is the finished song: compare with it, instead of playing it as a part
    std::string dropDouble();               // takes away a part that is the original mix itself, and gives its name
    // Only this stretch, as a song of its own: notes, bars and sections counted from its start, recordings played from their middle.
    Song cut(double from, double to) const;
    std::vector<Section> shownSections() const;             // one every 8 bars if the song has none
    int sectionAt(double seconds) const;
    double sectionStart(int) const, sectionEnd(int) const;
    double notesEnd() const;                                // seconds
    std::vector<Note> evenNotes(const std::vector<Note>&) const;        // the same notes for a song at one steady speed, sounding at the same moments
    Part* find(int id); const Part* find(int id) const;
    int newId() const;
    const Part* insteadOf(const Part&) const;               // the recording that plays now and holds this part's music already, so this part is silent. Nothing if there is none
    void removePart(int id);
    void moveStem(int part, int64_t samples);               // later in time, or earlier, together with everything that was made out of it
    bool holdsStyle(const Style&) const;
};

std::vector<Note> evenNotes(const std::vector<Note>&, const Timing&);
std::vector<Note> sameMoments(const std::vector<Note>&, const Timing& from, const Timing& to);      // the same notes, counted along other bars
// Notes sorted by start, each with its own hidden number so that chosen notes stay chosen after undo.
Notes makeNotes(std::vector<Note>);
// One row in the picture of a part whose notes are sounds, not tones: what is played there, and the key and take that play it
struct SoundRow { std::string name; double pitch = 0; int take = 0; bool operator==(const SoundRow&) const = default; };
std::vector<SoundRow> soundRows(const Part&, bool toWriteOn);           // high sounds first, bass drums last. toWriteOn: with the usual drums that are not played yet
int soundRow(const std::vector<SoundRow>&, const Note&);                // -1 if there is no row for it
// The notes as they would be written for another instrument: chords with all their notes. usual: with the keys a common drum kit has
std::vector<Note> writtenOut(const std::vector<Note>&, const std::vector<KitSound>&, bool usual);
bool sameNotes(const Notes&, const Notes&);       // whatever their hidden numbers are

std::string cleanName(const std::string&);                  // safe as a file name on Windows
std::string lower(std::string);
std::filesystem::path pathFrom(const std::string& utf8);
std::string textFrom(const std::filesystem::path&);

} // namespace wb
