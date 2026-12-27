#include "NoteFinder.h"
#include <cstdio>
using namespace wb;
// second x.clues x.p1 x.second ...
static std::vector<float> all(const char* n) { std::vector<float> v; FILE* f = fopen(n, "rb"); float b[4096]; size_t r; while ((r = fread(b, 4, 4096, f))) v.insert(v.end(), b, b + r); fclose(f); return v; }
int main(int c, char** v) { for (int i = 1; i + 2 < c; i += 3) { auto x = all(v[i]), p = all(v[i + 1]); std::vector<MaybeNote> m; for (size_t k = 0; k + 3 + kClues <= x.size(); k += 3 + kClues) { MaybeNote n; n.from = (int) x[k]; n.to = (int) x[k + 1]; n.key = (int) x[k + 2]; m.push_back(n); } auto s = secondLook(m, p); FILE* f = fopen(v[i + 2], "wb"); for (auto& a : s) fwrite(a.data(), 4, a.size(), f); fclose(f); } }
