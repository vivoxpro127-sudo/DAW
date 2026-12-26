// Generators: each one calculates single notes for a recipe. All share one interface, so new kinds can be added
// (see makeGenerator) without touching the part builder.
#pragma once
#include "Recipes.h"

namespace wb {

// How layered synths spread their copies between left and right.
//   original: as the browser version does. With an even number of copies the outer ones both go right (fault S1).
//   balanced: mirror images, so left and right are equal. Odd numbers of copies are the same in both.
enum class Placement { original, balanced };

struct NoteEvent {
    int start, length; double pitch, strength;          // samples, samples, note number, 0.1 to 1.15
    int lengthAt48k = 0, roomAt48k = 0;                 // used at other rates, to keep random numbers in step
};
struct Canvas { float* left; float* right; int length; };                  // right is null for one-channel sounds

class NoteGenerator {
public:
    virtual ~NoteGenerator() = default;
    virtual void add(const Canvas&, const NoteEvent&, Random&) = 0;       // adds one note to the canvas
    virtual Origin origin() const { return Origin::calculated; }
};

std::unique_ptr<NoteGenerator> makeGenerator(const Recipe&, Rate, Placement);

} // namespace wb
