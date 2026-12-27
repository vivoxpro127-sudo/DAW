#include "Studio.h"
#include "Fingerprint.h"
#include "WavFile.h"

namespace wb {

// Another instrument knows the sounds by their usual keys. The same notes give the same list again, so that nothing is built twice
static Notes usualKeys(const Notes& notes, const std::vector<KitSound>& sounds) {
    if (std::all_of(sounds.begin(), sounds.end(), [](auto& k) { return k.as == k.key && k.also.empty(); })) return notes; struct Kept { std::weak_ptr<const std::vector<Note>> from; std::vector<KitSound> sounds; Notes to; }; static std::mutex lock; static std::deque<Kept> kept; const std::lock_guard g(lock);
    for (auto& k : kept) if (k.from.lock() == notes && k.sounds == sounds) return k.to; kept.push_back({ notes, sounds, makeNotes(writtenOut(*notes, sounds, true)) }); if (kept.size() > 24) kept.pop_front(); return kept.back().to;
}

AudioRecipe recipeOf(const Song& s, const Part& p, int source, const fs::path& folder) {
    AudioRecipe r; r.rate = s.soundRate().perSecond; const Source& q = p.sources[(size_t) source];
    if (q.kind == Source::Kind::recording) { r.file = Library::recording(folder, q); r.fingerprint = q.fingerprint; return r; }
    static const Notes none = makeNotes({}); r.sound = q.sound; r.notes = p.notes ? p.notes : none; if (!p.kitSounds.empty() && q.sound != kOwnKit) r.notes = usualKeys(r.notes, p.kitSounds); r.timing = s.timing; r.seconds = s.seconds; r.placement = s.placement; r.playing = p.playing;
    if (q.sound == kOwnTone) r.own = p.own; if (q.sound == kOwnKit && !p.ownKit.empty()) r.kit = folder / "Instruments" / pathFrom(p.ownKit);
    if (const int k = p.stem(); k >= 0 && p.playing.follow > 0) { const auto& x = p.sources[(size_t) k]; r.stem = Library::recording(folder, x); r.stemPrint = x.fingerprint; r.stemShift = x.shift; } return r;
}
AudioRecipe recipeOfOriginal(const Song& s, const fs::path& folder) { AudioRecipe r; r.rate = s.soundRate().perSecond; r.file = Library::recording(folder, s.original); r.fingerprint = s.original.fingerprint; return r; }

// The course of a stem takes a moment to work out, and every change of its part needs it again, so the last few are kept.
static std::shared_ptr<const Course> courseFor(const AudioRecipe& r, BuildControl* control) {
    struct Kept { std::string print; int64_t shift; double seconds; std::shared_ptr<const Course> course; }; static std::mutex lock; static std::deque<Kept> kept;
    { const std::lock_guard g(lock); for (auto& k : kept) if (k.print == r.stemPrint && k.shift == r.stemShift && k.seconds == r.seconds) return k.course; }
    const WavInfo i = readRecordingInfo(r.stem); if (i.rate != r.rate) return nullptr; const auto a = readRecording(r.stem, control); auto c = std::make_shared<const Course>(courseOf(*a, r.stemShift, r.seconds, control));
    const std::lock_guard g(lock); kept.push_back({ r.stemPrint, r.stemShift, r.seconds, c }); if (kept.size() > 24) kept.pop_front(); return c;
}

static const std::vector<std::pair<Drum, std::string>>& drumFiles() { static const std::vector<std::pair<Drum, std::string>> all { { Drum::kick, "Kick" }, { Drum::snare, "Snare" }, { Drum::clap, "Clap" }, { Drum::rim, "Rim" }, { Drum::hat, "Hi-hat" }, { Drum::openHat, "Open hi-hat" }, { Drum::crash, "Crash" }, { Drum::ride, "Ride" }, { Drum::shaker, "Shaker" }, { Drum::tom, "Tom" } }; return all; }
std::string Studio::soundFile(const KitSound& k) { char n[24]; std::snprintf(n, sizeof n, k.take ? "%03d-%d " : "%03d ", k.key, k.take + 1); std::string name = cleanName(k.name); return n + (name == "Song" ? "Sound" : name) + ".wav"; }
void Studio::writeKit(const fs::path& folder, const OwnKit& kit, double rate, const std::vector<KitSound>& names) {
    fs::create_directories(folder); for (auto& k : names) if (const auto f = kit.keyed.find(k.key); f != kit.keyed.end() && k.take < (int) f->second.size()) { const auto& x = f->second[(size_t) k.take]; WavWriter w(folder / pathFrom(soundFile(k)), rate, Depth::bits32, (int64_t) x.left.size()); w.write(x.left.data(), x.right.data(), (int) x.left.size()); w.close(); }
    for (auto& [d, name] : drumFiles()) if (const auto f = kit.shots.find(d); f != kit.shots.end()) for (size_t i = 0; i < f->second.size(); i++) { const auto& x = f->second[i]; WavWriter w(folder / pathFrom(name + (i ? " " + std::to_string(i + 1) : "") + ".wav"), rate, Depth::bits32, (int64_t) x.left.size()); w.write(x.left.data(), x.right.data(), (int) x.left.size()); w.close(); }
}
OwnKit Studio::readKit(const fs::path& folder, double rate) {
    OwnKit kit; std::error_code e; std::map<std::pair<int, int>, fs::path> keyed; for (auto i = fs::directory_iterator(folder, e); !e && i != fs::directory_iterator(); i.increment(e)) { int key = 0, take = 1; const std::string n = textFrom(i->path().filename()); if (n.size() < 8 || lower(n.substr(n.size() - 4)) != ".wav" || std::sscanf(n.c_str(), "%3d-%d ", &key, &take) < 1 || n.find_first_not_of("0123456789") != 3 || key > 127 || take < 1) continue; keyed[{ key, take }] = i->path(); }
    for (auto& [k, f] : keyed) { const auto a = readWav(f); if (a.info.rate != rate) throw FileError("The sound \xe2\x80\x9c" + textFrom(f.filename()) + "\xe2\x80\x9d has " + thousands(a.info.rate) + " samples a second, but the project runs at " + thousands(rate) + "."); if (!a.channels.empty()) { auto& v = kit.keyed[k.first]; v.resize(std::max(v.size(), (size_t) k.second)); v[(size_t) k.second - 1] = { a.channels.front(), a.channels.back() }; } } if (!kit.keyed.empty()) return kit;
    for (auto& [d, name] : drumFiles()) for (int i = 1; i <= 8; i++) {
        const fs::path f = folder / pathFrom(name + (i > 1 ? " " + std::to_string(i) : "") + ".wav"); if (!fs::exists(f, e)) break; const auto a = readWav(f); if (a.info.rate != rate) throw FileError("The drum \xe2\x80\x9c" + textFrom(f.filename()) + "\xe2\x80\x9d has " + thousands(a.info.rate) + " samples a second, but the project runs at " + thousands(rate) + ".");
        if (!a.channels.empty()) kit.shots[d].push_back({ a.channels.front(), a.channels.back() });
    }
    if (kit.shots.empty()) throw FileError("The sounds made from the stem are missing from the project folder."); return kit;
}

Audio Studio::make(const AudioRecipe& r, BuildControl* control, std::string* note) {
    if (!r.isRecording()) {
        PartRequest q; q.sound = r.sound; q.bpm = r.timing.bpm(); q.seconds = r.seconds; q.rate = { r.rate }; q.placement = r.placement; q.notes = r.timing.plain() ? r.notes : std::make_shared<const std::vector<Note>>(evenNotes(*r.notes, r.timing));
        q.tone = r.own; q.knobs = r.playing.knobs; q.tuning = r.playing.tuning; if (r.sound == kOwnKit) try { q.kit = std::make_shared<const OwnKit>(readKit(r.kit, r.rate)); } catch (const std::exception& x) { q.sound = "drums-house"; if (note) *note = std::string(x.what()) + " A built-in kit plays instead."; }
        if (!r.stem.empty()) if (std::error_code e; fs::exists(r.stem, e)) { q.follow = r.playing.follow; q.course = courseFor(r, control); } return buildPart(q, control);
    }
    std::error_code e; if (r.fingerprint.empty() || !fs::exists(r.file, e)) throw FileError("The recording is missing. Drop \xe2\x80\x9c" + textFrom(r.file.filename()) + "\xe2\x80\x9d onto the window.");
    const WavInfo i = readRecordingInfo(r.file);
    if (i.rate != r.rate) throw FileError("This recording has " + thousands(i.rate) + " samples a second, but the project runs at " + thousands(r.rate) + ". The program never changes a sample rate, so it is not used.");
    auto a = readRecording(r.file, control);
    if (note && fingerprint(r.file) != r.fingerprint) *note = "This recording has been changed since it was added to the song.";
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
    const auto size = [](const Job& j) { return j.audio ? j.audio->bytes() : 0; };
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
