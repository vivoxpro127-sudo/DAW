// Keeps changes on disk by itself, half a second after the last edit, without ever holding up the screen.
#pragma once
#include "Library.h"

#include <condition_variable>
#include <mutex>
#include <thread>

namespace wb {

class Saver {
public:
    explicit Saver(const Library&);
    ~Saver();                                                       // saves anything still waiting
    void changed(const fs::path& folder, const Song&);
    void flush();                                                   // returns once everything is on disk
    std::string trouble() const;                                    // empty when all is well
private:
    void work();
    struct Waiting { fs::path folder; Song song; std::chrono::steady_clock::time_point due; };
    const Library& library; mutable std::mutex lock; std::condition_variable wake, idle;
    std::vector<Waiting> waiting; bool busy = false, closing = false; std::string problem; std::map<fs::path, std::chrono::steady_clock::time_point> backedUp; std::thread thread;
};

} // namespace wb
