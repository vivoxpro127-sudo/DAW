#include "Saver.h"

namespace wb {
using Clock = std::chrono::steady_clock;

Saver::Saver(const Library& l) : library(l), thread([this] { work(); }) {}
Saver::~Saver() { { std::lock_guard g(lock); closing = true; } wake.notify_all(); thread.join(); }

void Saver::changed(const fs::path& folder, const Song& s) {
    {
        std::lock_guard g(lock); const auto due = Clock::now() + std::chrono::milliseconds(500);
        auto w = std::find_if(waiting.begin(), waiting.end(), [&](auto& x) { return x.folder == folder; });
        if (w == waiting.end()) waiting.push_back({ folder, s, due }); else { w->song = s; w->due = due; }
    }
    wake.notify_all();
}

void Saver::flush() {
    std::unique_lock g(lock); for (auto& w : waiting) w.due = Clock::now(); wake.notify_all();
    idle.wait(g, [&] { return waiting.empty() && !busy; });
}

std::string Saver::trouble() const { std::lock_guard g(lock); return problem; }

void Saver::work() {
    std::unique_lock g(lock);
    for (;;) {
        if (waiting.empty()) { idle.notify_all(); if (closing) return; wake.wait(g); continue; }
        auto w = std::min_element(waiting.begin(), waiting.end(), [](auto& a, auto& b) { return a.due < b.due; });
        if (!closing && w->due > Clock::now()) { wake.wait_until(g, w->due); continue; }
        const Waiting now = std::move(*w); waiting.erase(w); busy = true;
        auto& last = backedUp[now.folder]; const bool backUp = Clock::now() - last > std::chrono::minutes(10); if (backUp) last = Clock::now();
        g.unlock(); std::string p; try { library.save(now.folder, now.song); if (backUp) library.backUp(now.folder); } catch (const std::exception& e) { p = e.what(); }
        g.lock(); problem = p; busy = false; if (waiting.empty()) idle.notify_all();
    }
}

} // namespace wb
