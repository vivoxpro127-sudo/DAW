#include "NoteFinder.h"
#include <cstdio>
using namespace wb;
// clues bass|tune in.wav out.bin ...: from to key clues...
int main(int c, char** v) { for (int i = 2; i + 1 < c; i += 2) { auto a = readRecording(v[i]); auto p = drawTones(*a, 0, a->length() / a->rate); auto h = hearNotes(p); auto m = maybeNotes(p, h, v[1][0] == 'b' ? Hunt::bass : Hunt::tune); FILE* f = fopen(v[i + 1], "wb"); for (auto& n : m) { float x[3] = { (float) n.from, (float) n.to, (float) n.key }; fwrite(x, 4, 3, f); fwrite(n.clue.data(), 4, n.clue.size(), f); } fclose(f); } }
