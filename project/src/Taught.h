// What this program's own two finders were taught, as plain numbers. Made by tools/teaching; see the notes there.
#pragma once

namespace wb::taught {

// Many small decision trees whose answers are added up. Each question: is this clue at most this large? low and high lead to the next question, or below 0 to an answer.
struct Question { float edge; short clue, low, high; };
struct Trees { int count; const int* questionsFrom; const int* answersFrom; const Question* questions; const float* answers; double start; };
double askTrees(const Trees&, const float* clues);              // 0 to 1

extern const Trees bassFirst, bassSecond, tuneFirst, tuneSecond;

// The drum finder's network
extern const float drumA[12 * 2 * 5 * 3], drumAAdd[12], drumB[20 * 12 * 5 * 3], drumBAdd[20], drumC[24 * 20 * 3 * 3], drumCAdd[24], drumD[40 * 240], drumDAdd[40], drumE[40 * 40 * 7], drumEAdd[40], drumF[40 * 40 * 7], drumFAdd[40], drumG[8 * 40], drumGAdd[8], drumSure[8];

} // namespace wb::taught
