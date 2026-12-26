// What is heard, and how loud. Playing and saving both use these rules.
#pragma once
#include "Song.h"

namespace wb {

constexpr double kFinishedLoudness = -14;       // of the saved song

// What the listener has chosen for now. None of it is saved or undone.
struct Listening { int solo = 0; bool compare = false, asFinished = false; };      // solo: a part's number, 0 for none

bool heard(const Song&, const Part&, const Listening&);                 // solo wins over comparing with the original band
bool originalHeard(const Song&, const Listening&);
StripSettings stripFor(const Song&, const Part&, const Listening& = {});
StripSettings plainStrip(const Part&, bool on);
std::vector<Note> pumpNotes(const Song&);                               // every unmuted drum part together

// A quick estimate of how loud the built-in band is, used until it has been measured.
double estimateBandLoudness(const Song&);

} // namespace wb
