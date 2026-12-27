// Turns a recording into notes: which key, from when to when, how loud. For everything but drums, which have their own finder.
#pragma once
#include "NoteModel.h"

#include <array>

namespace wb {

enum class Hunt { bass, tune, voice };                          // what kind of stem it is: one low note at a time, anything at all, or one singer
struct FoundNote { double start = 0, end = 0; int key = 60; double level = 0, sure = 0; };      // seconds from the start of the song. Level: dB below the stem's loudest notes

// A note that may be there, with everything that helps to decide whether it is.
constexpr int kClues = 28;
struct MaybeNote { int from = 0, to = 0, key = 0; std::array<float, kClues> clue {}; };       // from, to: pictures. Key: 0 is the lowest of a piano
std::vector<MaybeNote> maybeNotes(const TonePicture&, const HeardNotes&, Hunt);
// The second look knows what the first one thought of all the others: which keys the song uses, what comes back later, what sounds together.
constexpr int kSecondClues = 14;
std::vector<std::array<float, kSecondClues>> secondLook(const std::vector<MaybeNote>&, const std::vector<float>& first);
std::vector<float> chances(const std::vector<MaybeNote>&, Hunt);        // 0 to 1: how likely each is a note that was played, and not an overtone or a trace of another stem

std::vector<FoundNote> findNotes(const TonePicture&, const HeardNotes&, Hunt);
std::vector<FoundNote> findNotes(const PartAudio&, int64_t shift, double seconds, Hunt, BuildControl* = nullptr);

} // namespace wb
