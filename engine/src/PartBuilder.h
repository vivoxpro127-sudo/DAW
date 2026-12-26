// Builds one whole part from its notes, the way the original does: notes, effects, then an even loudness.
#pragma once
#include "Drums.h"
#include "PartAudio.h"

namespace wb {

constexpr double kPartLoudness = -23;       // every part comes out equally loud, so changing a sound never upsets the balance

struct PartRequest {
    std::string sound; double bpm = 120, seconds = 0; Rate rate; Placement placement = Placement::balanced;
    std::shared_ptr<const std::vector<Note>> notes;
};

// Throws BuildCancelled if control says so.
std::shared_ptr<PartAudio> buildPart(const PartRequest&, BuildControl* = nullptr);

} // namespace wb
