#include "History.h"

namespace wb {

bool History::change(Song next, int g) {
    if (next == song) return false;
    if (g == 0 || g != gesture) {
        endGesture(); gesture = g; lostRedo = std::move(after); after.clear();
        before.push_back(song); if (before.size() > steps) before.erase(before.begin());
    }
    song = std::move(next); return true;
}

// A slider dragged away and back again leaves no step behind, and redo still works.
void History::endGesture() {
    if (gesture && !before.empty() && before.back() == song) { before.pop_back(); after = std::move(lostRedo); }
    lostRedo.clear(); gesture = 0;
}

bool History::undo() { endGesture(); if (before.empty()) return false; after.push_back(std::move(song)); song = std::move(before.back()); before.pop_back(); return true; }
bool History::redo() { endGesture(); if (after.empty()) return false; before.push_back(std::move(song)); song = std::move(after.back()); after.pop_back(); return true; }

} // namespace wb
