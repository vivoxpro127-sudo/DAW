// Reads FLAC files. FLAC holds exactly the same numbers as a WAV in less space, so nothing is lost and no rate is changed.
// The whole file is checked against the fingerprint its maker put inside.
#pragma once
#include "WavFile.h"

namespace wb {

bool isFlac(const std::filesystem::path&);                          // by its contents, not its name
WavInfo readFlacInfo(const std::filesystem::path&);                 // throws WavError
// Hands over whole numbers, block by block: channel, numbers, how many.
void readFlac(const std::filesystem::path&, const std::function<void(int channel, const int32_t*, int n)>&, BuildControl* = nullptr);

} // namespace wb
