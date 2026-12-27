// What is heard, and how loud. Playing and saving both use these rules.
#pragma once
#include "Song.h"

#include <functional>

namespace wb {

constexpr double kFinishedLoudness = -14;       // of the saved song

// What the listener has chosen for now. None of it is saved or undone.
struct Listening { int solo = 0; bool compare = false, asFinished = false, missing = false, stems = false; };      // stems: every part made from a stem plays the stem itself. solo: a part's number, 0 for none. missing: the original minus every stem

bool heard(const Song&, const Part&, const Listening&);                 // solo wins over comparing with the original band
bool originalHeard(const Song&, const Listening&);
StripSettings stripFor(const Song&, const Part&, const Listening& = {});
StripSettings plainStrip(const Part&, bool on);
StripSettings withEcho(const Song&, StripSettings, const Part&);        // with the time between echoes, which depends on the song's speed
std::vector<Note> pumpNotes(const Song&);                               // every unmuted drum part together, at an even speed
Part asStem(Part);                                                      // the part as its recording alone, for adding the stems up
Part asBareStem(Part);                                                  // the same without any effect, at the part's volume
std::string standIn(const Part&);                                       // the built-in sound that plays its notes, or would if it were chosen
bool countsAsStem(const Part&);                                         // is it added up when the stems are compared with the original
// What the part plays from start to end. audio gives the sound of one of its versions, or nothing if it is not ready.
Takes takesFor(const Song&, const Part&, const std::function<std::shared_ptr<const PartAudio>(int source)>& audio);

// A quick estimate of how loud the built-in band is, used until it has been measured.
double estimateBandLoudness(const Song&);

} // namespace wb
