// Effects applied to a whole part while it is being built.
#pragma once
#include "Filters.h"

namespace wb {

struct Span { int from, to; };
enum class ChorusKind { none, eighties, stringMachine, pedal, wide };
struct EvenOut { double threshold, ratio, attack, release, makeUp; };   // dB, x:1, seconds, seconds, dB

// Left and right may be the same buffer, for sounds with one channel.
void evenOut(float* left, float* right, int n, const EvenOut&, Rate);
void drive(float* left, float* right, int n, double amount);
void chorus(float* left, float* right, int n, ChorusKind, Rate);

// Broadcast loudness (LUFS). Spans, if given, limit the measurement to where the part plays.
double loudness(const float* left, const float* right, int n, Rate, const std::vector<Span>* spans = nullptr);

} // namespace wb
