#include "Studio.h"
#include "Fingerprint.h"

namespace wb {

AudioRecipe recipeOf(const Song& s, const Part& p, const fs::path& folder) {
    AudioRecipe r; r.rate = s.soundRate().perSecond;
    if (p.isRecording()) { r.file = Library::recording(folder, p.source()); r.fingerprint = p.source().fingerprint; return r; }
    r.sound = p.source().sound; r.notes = p.notes; r.bpm = s.bpm; r.seconds = s.seconds; r.placement = s.placement; return r;
}
AudioRecipe recipeOfOriginal(const Song& s, const fs::path& folder) { AudioRecipe r; r.rate = s.soundRate().perSecond; r.file = Library::recording(folder, s.original); r.fingerprint = s.original.fingerprint; return r; }

Audio Studio::make(const AudioRecipe& r, BuildControl* control, std::string* note) {
    if (!r.isRecording()) { PartRequest q; q.sound = r.sound; q.bpm = r.bpm; q.seconds = r.seconds; q.rate = { r.rate }; q.placement = r.placement; q.notes = r.notes; return buildPart(q, control); }
    std::error_code e; if (r.fingerprint.empty() || !fs::exists(r.file, e)) throw FileError("The recording is missing. Drop \xe2\x80\x9c" + textFrom(r.file.filename()) + "\xe2\x80\x9d onto the window.");
    const WavInfo i = readWavInfo(r.file);
    if (i.rate != r.rate) throw FileError("This recording has " + thousands(i.rate) + " samples a second, but the project runs at " + thousands(r.rate) + ". The program never changes a sample rate, so it is not used.");
    WavAudio w = readWav(r.file, control); if (w.channels.empty() || w.channels.size() > 2) throw FileError("This recording has too many channels.");
    if (note && fingerprint(r.file) != r.fingerprint) *note = "This recording has been changed since it was added to the song.";
    auto a = std::make_shared<PartAudio>(); a->rate = i.rate; a->origin = Origin::recording; a->left = std::move(w.channels[0]); if (w.channels.size() > 1) a->right = std::move(w.channels[1]);
    return a;
}

Studio::Studio(int n) {
    if (n <= 0) n = std::clamp((int) std::thread::hardware_concurrency() - 1, 1, 4);
    for (int i = 0; i < n; i++) threads.emplace_back([this] { work(); });
}
Studio::~Studio() {
    { std::lock_guard g(lock); closing = true; for (auto& j : jobs) j->control.cancelled = true; }
    wake.notify_all(); finished.notify_all(); for (auto& t : threads) t.join();
}

std::shared_ptr<Studio::Job> Studio::find(const AudioRecipe& r) const { for (auto& j : jobs) if (j->recipe == r) return j; return nullptr; }

void Studio::want(std::vector<AudioRecipe> list) {
    {
        std::lock_guard g(lock); std::vector<std::shared_ptr<Job>> now;
        for (auto& r : list) { auto j = find(r); if (!j || (j->control.cancelled && !j->done)) { if (j) std::erase(jobs, j); j = std::make_shared<Job>(); j->recipe = r; } j->used = ++counter; if (std::find(now.begin(), now.end(), j) == now.end()) now.push_back(j); }
        for (auto& j : jobs) if (std::find(now.begin(), now.end(), j) == now.end()) { j->wanted = false; if (!j->done && !j->waiting) j->control.cancelled = true; if (j->done || j->running || j->waiting) now.push_back(j); }
        for (size_t i = 0; i < list.size() && i < now.size(); i++) now[i]->wanted = true;
        jobs = std::move(now); tidy();
    }
    wake.notify_all();
}

// Recent sounds no longer in use stay in memory, up to about 700 MB, so undo and redo need no waiting.
void Studio::tidy() {
    const auto size = [](const Job& j) { return j.audio ? (j.audio->left.size() + j.audio->right.size()) * sizeof(float) : 0; };
    for (;;) {
        size_t spare = 0; std::shared_ptr<Job> oldest;
        for (auto& j : jobs) if (!j->wanted && j->done && !j->waiting) { spare += size(*j); if (!oldest || j->used < oldest->used) oldest = j; }
        if (spare <= 700u << 20 || !oldest) break;
        std::erase(jobs, oldest);
    }
}

Studio::State Studio::look(const AudioRecipe& r) const {
    std::lock_guard g(lock); const auto j = find(r); if (!j) return {};
    return { j->audio, j->trouble, j->note, j->running && !j->done ? j->control.percent.load() : -1 };
}

Studio::State Studio::waitFor(const AudioRecipe& r, const BuildControl* control) {
    std::unique_lock g(lock); auto j = find(r);
    if (!j || (j->control.cancelled && !j->done)) { if (j) std::erase(jobs, j); j = std::make_shared<Job>(); j->recipe = r; j->wanted = false; jobs.push_back(j); }
    j->waiting++; j->used = ++counter; wake.notify_all();
    while (!j->done && !closing && !(control && control->cancelled)) finished.wait_for(g, std::chrono::milliseconds(50));
    j->waiting--; if (!j->done) throw BuildCancelled();
    return { j->audio, j->trouble, j->note, -1 };
}

void Studio::tryAgain(const AudioRecipe& r) { std::lock_guard g(lock); if (auto j = find(r); j && j->done && !j->audio) std::erase(jobs, j); }

void Studio::work() {
    std::unique_lock g(lock);
    for (;;) {
        std::shared_ptr<Job> next; for (auto& j : jobs) if (!j->done && !j->running && !j->control.cancelled) { next = j; break; }
        if (closing) return;
        if (!next) { wake.wait(g); continue; }
        next->running = true; g.unlock();
        Audio a; std::string trouble, note; bool dropped = false;
        try { a = make(next->recipe, &next->control, &note); }
        catch (const BuildCancelled&) { dropped = true; }
        catch (const std::bad_alloc&) { trouble = "There is not enough memory for this part."; }
        catch (const std::exception& e) { trouble = e.what(); }
        g.lock(); next->running = false;
        if (dropped) std::erase(jobs, next); else { next->audio = std::move(a); next->trouble = trouble; next->note = note; next->done = true; }
        finished.notify_all();
    }
}

} // namespace wb
