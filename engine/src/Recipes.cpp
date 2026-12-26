// Made by tools/make-recipes.js from the original engine.js. Change the tool, not this file.
#include "Recipes.h"

namespace wb {

const std::vector<Recipe>& recipes() {
    static const std::vector<Recipe> all {
        { .id = "drums-pop", .name = "Tight pop kit", .generator = Generator::drumKit, 
          .kit = { { 57, 185, 0.028, 0.04, 0.07, 1.1, 0.4, 3000 }, { 188, 0.07, 0.085, 0, 0.6, 0.66, 950, 13000, 0.3 }, { 1, 0.028, 0.17, 0.55, 0.6, 7600 }, 0.8, 0.26 }, },
        { .id = "drums-80s", .name = "Big 80s kit", .generator = Generator::drumKit, 
          .kit = { { 55, 210, 0.022, 0.06, 0.075, 1.6, 0.75, 2600 }, { 172, 0.1, 0.24, 0.2, 0.6, 1, 420, 11500, 0.2 }, { 0.92, 0.034, 0.22, 0.7, 0.45, 6800 }, 0.95, 0.26 }, },
        { .id = "drums-house", .name = "Club kit", .generator = Generator::drumKit, 
          .kit = { { 46, 240, 0.024, 0.06, 0.13, 1.3, 0.45, 4200 }, { 205, 0.05, 0.07, 0, 0.4, 0.7, 1200, 15000, 0.8 }, { 1.12, 0.024, 0.2, 0.65, 0.5, 8200 }, 0.8, 0.26 }, },
        { .id = "drums-punchy", .name = "Punchy kit", .generator = Generator::drumKit, 
          .kit = { { 58, 320, 0.016, 0.03, 0.06, 2.4, 1, 3000 }, { 215, 0.055, 0.1, 0, 0.7, 1, 700, 15000, 0.15 }, { 1, 0.022, 0.14, 0.45, 0.75, 7200 }, 0.8, 0.26 }, },
        { .id = "drums-soft", .name = "Soft kit", .generator = Generator::drumKit, 
          .kit = { { 47, 105, 0.035, 0.05, 0.12, 0.4, 0.18, 2200 }, { 175, 0.06, 0.06, 0, 0.5, 0.5, 1100, 9000, 0.25 }, { 1, 0.02, 0.12, 0.4, 0.5, 8600 }, 0.62, 0.18 }, },
        { .id = "bass-round", .name = "Round synth bass", .generator = Generator::layeredSynth, .oneChannel = true, 
          .synth = { .layers = { { .wave = Wave::saw, .level = 0.7, }, { .wave = Wave::pulse, .level = 0.5, }, { .wave = Wave::sine, .level = 0.5, } }, .voices = 2, .detune = 7, .attack = 0.004, .decay = 0.35, .sustain = 0.75, .release = 0.05, .cutoff = 1150, .resonance = 0.9, .sweep = 1.9, .sweepDecay = 0.24, .sweepHold = 0.35, .keyFollow = 0.5, .drive = 0.9, },
          .drive = 0.35, .tone = { { FilterType::lowShelf, 58, 0.7, -7 }, { FilterType::bell, 95, 0.8, 3 }, { FilterType::bell, 380, 0.8, -2 }, { FilterType::highShelf, 1800, 0.7, 7 } }, },
        { .id = "bass-rubber", .name = "Rubbery bass", .generator = Generator::layeredSynth, .oneChannel = true, 
          .synth = { .layers = { { .wave = Wave::saw, }, { .wave = Wave::sine, .level = 0.6, } }, .attack = 0.003, .decay = 0.3, .sustain = 0.6, .release = 0.05, .cutoff = 380, .resonance = 2.4, .sweep = 3.2, .sweepDecay = 0.16, .sweepHold = 0.08, .keyFollow = 0.5, .drive = 0.9, },
          .drive = 0.3, },
        { .id = "bass-gritty", .name = "Gritty bass", .generator = Generator::layeredSynth, .oneChannel = true, 
          .synth = { .layers = { { .wave = Wave::saw, }, { .wave = Wave::saw, .level = 0.4, .octave = 1, }, { .wave = Wave::sine, .level = 0.6, } }, .voices = 3, .detune = 16, .attack = 0.003, .decay = 0.4, .sustain = 0.8, .release = 0.05, .cutoff = 1300, .resonance = 1.1, .sweep = 1.2, .sweepDecay = 0.25, .sweepHold = 0.4, .drive = 1.6, },
          .drive = 0.8, .tone = { { FilterType::bell, 1600, 0.8, 3 }, { FilterType::lowPass, 9000, 0.7 } }, },
        { .id = "bass-deep", .name = "Deep smooth bass", .generator = Generator::layeredSynth, .oneChannel = true, 
          .synth = { .layers = { { .wave = Wave::sine, }, { .wave = Wave::triangle, .level = 0.6, } }, .attack = 0.006, .decay = 0.5, .sustain = 0.85, .release = 0.07, .cutoff = 1400, .sweep = 0.5, .sweepHold = 0.5, .drive = 0.8, },
          .drive = 0.8, },
        { .id = "bass-picked", .name = "Picked bass guitar", .generator = Generator::pluckedString, .oneChannel = true, 
          .string = { .ring = 5, .damping = 0.42, .pick = 0.55, .position = 0.12, .release = 0.05, },
          .evenOut = EvenOut { -22, 3, 0.008, 0.12, 6 }, .drive = 0.35, .tone = { { FilterType::lowShelf, 160, 0.7, 11 }, { FilterType::bell, 750, 0.9, 1 }, { FilterType::lowPass, 3800, 0.7 } }, },
        { .id = "syn-warm", .name = "Warm 80s synth", .generator = Generator::layeredSynth, 
          .synth = { .layers = { { .wave = Wave::saw, .level = 0.8, }, { .wave = Wave::pulse, .level = 0.55, .widthWobble = 0.6, } }, .voices = 2, .detune = 11, .spread = 1, .attack = 0.012, .decay = 0.7, .sustain = 0.8, .release = 0.22, .cutoff = 3100, .resonance = 0.8, .sweep = 1.1, .sweepDecay = 0.5, .sweepHold = 0.4, .keyFollow = 0.35, },
          .tone = { { FilterType::highPass, 150, 0.7 }, { FilterType::bell, 320, 0.8, -2.5 }, { FilterType::highShelf, 2600, 0.7, 6 } }, .chorus = ChorusKind::eighties, },
        { .id = "syn-bright", .name = "Bright wide synth", .generator = Generator::layeredSynth, 
          .synth = { .layers = { { .wave = Wave::saw, } }, .voices = 7, .detune = 26, .spread = 0.95, .attack = 0.008, .decay = 0.6, .sustain = 0.85, .release = 0.2, .cutoff = 6500, .sweep = 0.8, .sweepDecay = 0.4, .sweepHold = 0.5, .keyFollow = 0.3, },
          .tone = { { FilterType::highPass, 170, 0.7 }, { FilterType::bell, 350, 0.8, -3 }, { FilterType::highShelf, 3200, 0.7, 5 } }, .chorus = ChorusKind::wide, },
        { .id = "syn-pluck", .name = "Plucky synth", .generator = Generator::layeredSynth, 
          .synth = { .layers = { { .wave = Wave::saw, }, { .wave = Wave::pulse, .level = 0.6, .width = 0.35, } }, .voices = 2, .detune = 10, .spread = 0.6, .attack = 0.002, .decay = 0.28, .sustain = 0.12, .release = 0.16, .cutoff = 900, .resonance = 1.5, .sweep = 3, .sweepDecay = 0.14, .sweepHold = 0.05, .keyFollow = 0.5, },
          .tone = { { FilterType::highPass, 150, 0.7 }, { FilterType::highShelf, 3000, 0.7, 4 } }, .chorus = ChorusKind::eighties, },
        { .id = "syn-soft", .name = "Soft dreamy pad", .generator = Generator::layeredSynth, 
          .synth = { .layers = { { .wave = Wave::triangle, }, { .wave = Wave::pulse, .level = 0.5, .widthWobble = 0.8, }, { .wave = Wave::saw, .level = 0.25, } }, .voices = 3, .detune = 14, .spread = 0.8, .attack = 0.09, .decay = 1.2, .sustain = 0.9, .release = 0.6, .cutoff = 1700, .sweep = 0.5, .sweepAttack = 0.2, .sweepDecay = 1, .sweepHold = 0.6, },
          .tone = { { FilterType::highPass, 160, 0.7 }, { FilterType::highShelf, 2500, 0.7, 5 } }, .chorus = ChorusKind::stringMachine, },
        { .id = "syn-hollow", .name = "Hollow new wave synth", .generator = Generator::layeredSynth, 
          .synth = { .layers = { { .wave = Wave::pulse, }, { .wave = Wave::pulse, .level = 0.35, .width = 0.22, .octave = 1, } }, .voices = 2, .detune = 8, .spread = 0.9, .attack = 0.004, .decay = 0.5, .sustain = 0.7, .release = 0.14, .cutoff = 3400, .resonance = 1.1, .sweep = 0.9, .sweepDecay = 0.25, .sweepHold = 0.4, },
          .tone = { { FilterType::highPass, 170, 0.7 }, { FilterType::highShelf, 3000, 0.7, 4 } }, .chorus = ChorusKind::eighties, },
        { .id = "syn-brass", .name = "Synth brass", .generator = Generator::layeredSynth, 
          .synth = { .layers = { { .wave = Wave::saw, } }, .voices = 3, .detune = 13, .spread = 0.6, .attack = 0.02, .decay = 0.5, .sustain = 0.85, .release = 0.12, .cutoff = 900, .resonance = 0.8, .sweep = 2.4, .sweepAttack = 0.05, .sweepDecay = 0.5, .sweepHold = 0.55, },
          .tone = { { FilterType::highShelf, 3000, 0.7, 4 } }, .chorus = ChorusKind::wide, },
        { .id = "key-electric", .name = "Electric piano", .generator = Generator::bellTone, 
          .bell = { .depth = 1.6, .ratio = 14, .ring = 1.5, .tremolo = true },
          .tone = { { FilterType::bell, 1800, 0.8, 2 } }, .chorus = ChorusKind::wide, },
        { .id = "key-bell", .name = "Glassy bells", .generator = Generator::bellTone, 
          .bell = { .depth = 2.6, .ratio = 3.5, .ring = 1.1, .release = 0.5, },
          .chorus = ChorusKind::eighties, },
        { .id = "key-organ", .name = "Pop organ", .generator = Generator::organ, 
          .organ = { { { 0.5, 0.5 }, { 1, 1 }, { 2, 0.6 }, { 3, 0.35 }, { 4, 0.3 }, { 8, 0.12 } } },
          .drive = 0.2, .chorus = ChorusKind::wide, },
        { .id = "str-machine", .name = "80s string machine", .generator = Generator::layeredSynth, 
          .synth = { .layers = { { .wave = Wave::saw, }, { .wave = Wave::saw, .level = 0.5, .octave = 1, } }, .voices = 2, .detune = 6, .spread = 1, .attack = 0.05, .decay = 1, .sustain = 0.95, .release = 0.35, .cutoff = 9000, .resonance = 0.6, .keyFollow = 0.2, .strengthFollow = 0.5, },
          .tone = { { FilterType::highPass, 240, 0.7 }, { FilterType::bell, 380, 0.7, -4 }, { FilterType::highShelf, 2200, 0.7, 7 }, { FilterType::lowPass, 13000, 0.7 } }, .chorus = ChorusKind::stringMachine, },
        { .id = "str-smooth", .name = "Smooth strings", .generator = Generator::layeredSynth, 
          .synth = { .layers = { { .wave = Wave::saw, } }, .voices = 6, .detune = 17, .spread = 0.95, .attack = 0.11, .decay = 1, .sustain = 0.95, .release = 0.4, .cutoff = 4200, .resonance = 0.6, .sweep = 0.4, .sweepAttack = 0.15, .sweepDecay = 0.8, .sweepHold = 0.8, .strengthFollow = 0.8, .vibrato = 5, },
          .tone = { { FilterType::highPass, 200, 0.7 }, { FilterType::bell, 2600, 0.9, 2 }, { FilterType::highShelf, 3000, 0.7, 4 }, { FilterType::lowPass, 12000, 0.7 } }, .chorus = ChorusKind::wide, },
        { .id = "gtr-newwave", .name = "New wave guitar", .generator = Generator::pluckedString, 
          .string = { .ring = 3.6, .damping = 0.24, .pick = 0.85, .position = 0.13, .release = 0.06, },
          .evenOut = EvenOut { -24, 3.5, 0.006, 0.14, 7 }, .tone = { { FilterType::highPass, 170, 0.7 }, { FilterType::bell, 420, 0.9, -2 }, { FilterType::bell, 2700, 0.8, 4 }, { FilterType::bell, 5200, 1, 1 }, { FilterType::lowPass, 8500, 0.7 } }, .chorus = ChorusKind::pedal, },
        { .id = "gtr-clean", .name = "Clean guitar", .generator = Generator::pluckedString, 
          .string = { .ring = 4, .damping = 0.34, .pick = 0.7, .position = 0.2, .release = 0.08, .second = 4, .doubled = true },
          .evenOut = EvenOut { -22, 2.5, 0.01, 0.15, 5 }, .tone = { { FilterType::highPass, 120, 0.7 }, { FilterType::bell, 220, 0.9, 2 }, { FilterType::bell, 2300, 0.8, 3 }, { FilterType::lowPass, 9000, 0.7 } }, },
        { .id = "gtr-muted", .name = "Muted guitar", .generator = Generator::pluckedString, 
          .string = { .ring = 0.45, .damping = 0.5, .pick = 0.8, .position = 0.1, .release = 0.03, },
          .evenOut = EvenOut { -22, 3, 0.003, 0.08, 6 }, .tone = { { FilterType::highPass, 170, 0.7 }, { FilterType::bell, 1900, 0.8, 4 } }, .chorus = ChorusKind::pedal, },
        { .id = "gtr-crunch", .name = "Crunchy guitar", .generator = Generator::pluckedString, 
          .string = { .ring = 5, .damping = 0.3, .pick = 0.8, .position = 0.14, .release = 0.05, .second = 7, .doubled = true },
          .evenOut = EvenOut { -26, 4, 0.004, 0.12, 10 }, .drive = 2.2, .tone = { { FilterType::highPass, 130, 0.7 }, { FilterType::bell, 900, 0.8, 3 }, { FilterType::bell, 2800, 0.9, 3 }, { FilterType::lowPass, 5200, 0.8 } }, },
        { .id = "voice-guide", .name = "Guide voice (ooh)", .generator = Generator::layeredSynth, 
          .synth = { .layers = { { .wave = Wave::pulse, .level = 0.5, .width = 0.3, }, { .wave = Wave::sine, .level = 0.9, } }, .attack = 0.05, .decay = 0.5, .sustain = 0.85, .release = 0.12, .cutoff = 900, .resonance = 1.6, .sweep = 0.5, .sweepAttack = 0.05, .sweepDecay = 0.4, .keyFollow = 0.3, .vibrato = 6, .noise = 0.06, },
          .tone = { { FilterType::bell, 700, 1.2, 4 } }, .chorus = ChorusKind::wide, },
    };
    return all;
}

const Recipe& recipeFor(const std::string& id) {
    const Recipe* spare = nullptr;
    for (auto& r : recipes()) { if (id == r.id) return r; if (std::string(r.id) == "syn-warm") spare = &r; }
    return *spare;
}

const std::vector<SoundGroup>& soundGroups() {
    static const std::vector<SoundGroup> all { { "Drums", "drums-" }, { "Bass", "bass-" }, { "Synths", "syn-" }, { "Keys", "key-" }, { "Strings", "str-" }, { "Guitar", "gtr-" }, { "Voice", "voice-" } };
    return all;
}

} // namespace wb
