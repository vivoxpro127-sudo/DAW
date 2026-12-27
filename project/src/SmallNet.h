// The arithmetic of the two small networks that listen to stems. Works on many values side by side, and on wider ones where the processor can.
#pragma once
#include "Basics.h"

#include <cmath>
#include <vector>

namespace wb {

// Layers of rows, with silence around them on all sides.
struct Sheet {
    int layers, rows, length, stride; std::vector<float> v; static constexpr int side = 20, before = 3, block = 32;
    Sheet(int l, int r, int n) : layers(l), rows(r), length(n), stride(side * 2 + (n + block - 1) / block * block + block), v((size_t) l * (size_t) (r + before * 2) * (size_t) stride) {}
    float* row(int l, int r) { return v.data() + ((size_t) l * (size_t) (rows + before * 2) + (size_t) (r + before)) * (size_t) stride + side; }
};

// The usual layer of such a network: every result is a weighted sum of its surroundings, in all layers.
void layer(Sheet& in, Sheet& out, const float* weight, const float* add, int tall, int wide);
void layerOfKeys(Sheet& in, Sheet& out, const float* weight, const float* add, int tall, int wide);     // the same in steps of three along the row
void onlyAboveZero(Sheet&);
void zeroToOne(Sheet&);

} // namespace wb
