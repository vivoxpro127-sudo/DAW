#include "DrumFinder.h"
#include <cstdio>
using namespace wb;
int main(int c, char** v) { for (int i = 1; i + 1 < c; i += 2) { auto a = readRecording(v[i]); auto p = drawDrums(*a, 0, a->length() / a->rate); FILE* f = fopen(v[i + 1], "wb"); fwrite(p.level.data(), 4, p.level.size(), f); fclose(f); } }
