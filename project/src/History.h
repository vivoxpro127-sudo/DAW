// Undo and redo. Keeps whole songs, which costs little because notes are shared until they change.
#pragma once
#include "Song.h"

#include <functional>

namespace wb {

class History {
public:
    void start(Song s) { song = std::move(s); before.clear(); after.clear(); gesture = 0; }
    const Song& now() const { return song; }

    // One step per gesture: every change made while dragging one slider shares a number, so undo takes them back together.
    // Nothing is added if nothing changed. Returns whether anything did.
    bool change(Song next, int gestureNumber = 0);
    void endGesture();
    // Something the program found out by itself, not a change made by the owner: it is taken into every step, so undo does not take it back.
    void revise(const std::function<void(Song&)>& f) { for (auto* v : { &before, &after, &lostRedo }) for (auto& s : *v) f(s); f(song); }
    int newGesture() { endGesture(); return ++counter; }

    bool canUndo() const { return !before.empty(); }
    bool canRedo() const { return !after.empty(); }
    bool undo();
    bool redo();

    static constexpr size_t steps = 500;
private:
    Song song; std::vector<Song> before, after, lostRedo; int gesture = 0, counter = 0;
};

} // namespace wb
