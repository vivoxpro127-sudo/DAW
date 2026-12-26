// The settings of every built-in sound. A recipe names a generator, gives its settings, and lists its effects.
#pragma once
#include "PartEffects.h"

#include <optional>

namespace wb {

enum class Wave { saw, pulse, triangle, sine };

struct Layer { Wave wave = Wave::saw; double level = 1, width = .5, widthWobble = 0, octave = 0; };

struct LayeredSynth {
    std::vector<Layer> layers;
    int voices = 1;                                            // copies of each layer
    double detune = 0, spread = 0;                             // cents, 0 to 1
    double attack = .01, decay = .3, sustain = 1, release = .1;
    double cutoff = 1000, resonance = .7, sweep = 0, sweepAttack = .002, sweepDecay = .2, sweepHold = 0, keyFollow = .4, strengthFollow = 1.2;
    double vibrato = 0, noise = 0, drive = 0;
};
struct PluckedString { double ring = 4, damping = .35, pick = .6, position = .16, release = .08, second = 0; bool doubled = false; };   // second: cents
struct BellTone { double depth = 1.5, ratio = 14, ring = 1.4, release = .2; bool tremolo = false; };
struct Organ { std::vector<std::pair<double, double>> bars; };                                                                           // overtone, level

struct KickSettings { double low, top, bend, hold, decay, drive, click, clickTone; };
struct SnareSettings { double pitch, body, decay, gate, bodyLevel, noiseLevel, low, high, clap; };
struct HatSettings { double tune, decay, open, metal, noise, low; };
struct DrumKit { KickSettings kick; SnareSettings snare; HatSettings hat; double snareLevel = .8, hatLevel = .26; };

enum class Generator { layeredSynth, pluckedString, bellTone, organ, drumKit };

struct Recipe {
    const char* id; const char* name; Generator generator;
    bool oneChannel = false;
    LayeredSynth synth {}; PluckedString string {}; BellTone bell {}; Organ organ {}; DrumKit kit {};
    std::optional<EvenOut> evenOut {};
    double drive = 0;
    std::vector<ToneFilter> tone {};
    ChorusKind chorus = ChorusKind::none;
};

struct SoundGroup { const char* name; const char* prefix; };

const std::vector<Recipe>& recipes();
const Recipe& recipeFor(const std::string& id);     // an unknown name gives "Warm 80s synth", as in the original
const std::vector<SoundGroup>& soundGroups();

} // namespace wb
