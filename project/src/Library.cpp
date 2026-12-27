#include "Library.h"
#include "Fingerprint.h"
#include "Zip.h"

#include <chrono>
#include <ctime>
#include <set>

#ifdef _WIN32
 #define NOMINMAX
 #include <windows.h>
#endif

namespace wb {
namespace {
const char* const kProjectFile = "project.json";
std::string ending(const fs::path& p) { return lower(textFrom(p.extension())); }

std::string timeStamp() {
    const std::time_t t = std::time(nullptr); std::tm m {};
#ifdef _WIN32
    localtime_s(&m, &t);
#else
    localtime_r(&t, &m);
#endif
    char b[40]; std::strftime(b, sizeof b, "%Y-%m-%d %H.%M.%S", &m); return b;
}
void flushToDisk(const fs::path& p) {
#ifdef _WIN32
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (h != INVALID_HANDLE_VALUE) { FlushFileBuffers(h); CloseHandle(h); }
#else
    (void) p;
#endif
}
std::string titleFromFile(const fs::path& p) { std::string s = textFrom(p.stem()), o; bool gap = false; for (char c : s) { if (c == '_' || c == '-') { if (!gap) o += ' '; gap = true; } else { o += c; gap = false; } } return o; }
std::vector<fs::path> newestFirst(const fs::path& folder) { std::vector<fs::path> v; std::error_code e; for (auto& f : fs::directory_iterator(folder, e)) if (ending(f.path()) == ".json") v.push_back(f.path()); std::sort(v.rbegin(), v.rend()); return v; }
}

std::string thousands(double v) { std::string s = std::to_string((long long) v); for (int i = (int) s.size() - 3; i > 0; i -= 3) s.insert((size_t) i, ","); return s; }

std::string readWhole(const fs::path& p) {
    std::ifstream f(p, std::ios::binary); if (!f) throw FileError("That file could not be opened.");
    std::string s((std::istreambuf_iterator<char>(f)), {}); if (f.bad()) throw FileError("That file could not be read."); return s;
}
void writeWhole(const fs::path& p, const std::string& text) {
    fs::path half = p; half += ".new";
    { std::ofstream f(half, std::ios::binary | std::ios::trunc); f.write(text.data(), (std::streamsize) text.size()); f.close(); if (!f) throw FileError("Your changes could not be saved. The disk may be full or protected."); }
    flushToDisk(half);
    std::error_code e;
    for (int i = 0; i < 20; i++) {          // a virus checker may hold the old file for a moment
        fs::rename(half, p, e); if (!e) return;
#ifdef _WIN32
        Sleep(25);
#endif
    }
    throw FileError("Your changes could not be saved: " + e.message());
}

Library::Library(fs::path root, fs::path builtIn, std::function<bool(const fs::path&)> toBin) : where(std::move(root)), supplied(std::move(builtIn)), bin(std::move(toBin)) {}

std::vector<std::string> Library::voiceWords() const {
    std::vector<std::string> v; std::ifstream f(supplied / "voice-words.txt"); std::string l;
    while (std::getline(f, l)) { while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); if (!l.empty() && l[0] != '#') v.push_back(l); } return v;
}

std::vector<Library::Entry> Library::songs() const {
    std::vector<Entry> kept, all; std::error_code e;
    for (auto& f : fs::directory_iterator(where, e)) {
        std::error_code none; if (!fs::exists(f.path() / kProjectFile, none)) continue;
        Entry x { textFrom(f.path().filename()), f.path(), "" };
        try { const Json j = Json::parse(readWhole(f.path() / kProjectFile)); if (!j["title"].text().empty()) x.title = j["title"].text(); x.builtIn = j["builtIn"].text(); } catch (const std::exception&) {}
        kept.push_back(std::move(x));
    }
    std::sort(kept.begin(), kept.end(), [](auto& a, auto& b) { const auto x = lower(a.title), y = lower(b.title); return x != y ? x < y : a.folder < b.folder; });
    for (auto& f : newestFirst(supplied)) {
        const std::string name = textFrom(f.stem()); auto k = std::find_if(kept.begin(), kept.end(), [&](auto& x) { return x.builtIn == name; });
        if (k != kept.end()) { all.push_back(*k); kept.erase(k); continue; }
        try { all.push_back({ Json::parse(readWhole(f))["title"].text(name), {}, name }); } catch (const std::exception&) {}
    }
    std::reverse(all.begin(), all.end()); all.insert(all.end(), kept.begin(), kept.end()); return all;
}

fs::path Library::newFolder(const std::string& title) const {
    std::error_code e; fs::create_directories(where, e); const std::string name = cleanName(title);
    for (int i = 1; i < 10000; i++) { const fs::path f = where / pathFrom(i == 1 ? name : name + " " + std::to_string(i)); if (fs::create_directory(f, e)) { fs::create_directory(f / "Originals", e); fs::create_directory(f / "Backups", e); return f; } if (e) break; }
    throw FileError("A folder for the song could not be made in " + textFrom(where) + ".");
}

void Library::save(const fs::path& folder, const Song& s) const { writeWhole(folder / kProjectFile, writeProject(s).write(1)); }

void Library::backUp(const fs::path& folder) const {
    try {
        const fs::path b = folder / "Backups"; std::error_code e; fs::create_directory(b, e); auto old = newestFirst(b); const std::string now = readWhole(folder / kProjectFile);
        if (!old.empty() && readWhole(old[0]) == now) return;
        readProject(Json::parse(now));                                  // never replace good copies by a damaged one
        writeWhole(b / pathFrom(timeStamp() + ".json"), now);
        old = newestFirst(b); for (size_t i = 20; i < old.size(); i++) fs::remove(old[i], e);
    } catch (const std::exception&) {}                                  // a missing backup must never get in the way of working
}

std::string Library::title(const fs::path& folder) const { std::error_code e; if (folder.empty() || !fs::exists(folder / kProjectFile, e)) return {}; try { if (const auto t = Json::parse(readWhole(folder / kProjectFile))["title"].text(); !t.empty()) return t; } catch (const std::exception&) {} return textFrom(folder.filename()); }
Opened Library::open(const fs::path& folder) const {
    Opened o; o.folder = folder; std::string trouble;
    try { o.song = readProject(Json::parse(readWhole(folder / kProjectFile))); }
    catch (const std::exception& x) {
        if (std::string(x.what()).find("newer version") != std::string::npos) throw;
        trouble = x.what(); bool found = false;
        for (auto& b : newestFirst(folder / "Backups")) try { o.song = readProject(Json::parse(readWhole(b))); found = true;
            const std::string t = textFrom(b.stem()); o.messages.push_back("This song\xe2\x80\x99s file was damaged, so I opened the automatic copy from " + t.substr(0, 10) + " at " + (t.size() >= 16 ? t.substr(11, 2) + ":" + t.substr(14, 2) : "") + ". The damaged file was kept as \xe2\x80\x9c" "damaged project.json\xe2\x80\x9d."); break; } catch (const std::exception&) {}
        if (!found) throw FileError("That song could not be opened. " + trouble);
        std::error_code e; fs::rename(folder / kProjectFile, folder / "damaged project.json", e); save(folder, o.song);
    }
    if (o.song.title.empty()) o.song.title = textFrom(folder.filename());
    backUp(folder); return o;
}

void Library::remove(const fs::path& folder) const {
    if (!fs::exists(folder / kProjectFile)) throw FileError("That song\xe2\x80\x99s folder could not be found.");
    if (bin ? !bin(folder) : fs::remove_all(folder) == 0) throw FileError("That song could not be removed. One of its files may be open in another program.");
}

WavInfo Library::check(const Song& s, const fs::path& wav, const std::string& what) {
    WavInfo i; try { i = readRecordingInfo(wav); } catch (const WavError& e) { throw FileError(what + ": " + e.what()); }
    if (i.channels > 2) throw FileError(what + ": this WAV file has " + std::to_string(i.channels) + " channels. The program uses one or two.");
    if (i.frames == 0) throw FileError(what + ": this WAV file is empty.");
    if (s.rate > 0 && i.rate != s.rate) throw FileError(what + ": this file has " + thousands(i.rate) + " samples a second, but the project runs at " + thousands(s.rate) + ", set by its first WAV file. The program never changes a file\xe2\x80\x99s sample rate. Please export the file again at " + thousands(s.rate) + ".");
    return i;
}

void Library::addRecording(const fs::path& folder, Song& song, Source& source, const fs::path& wav, const std::string& what) const {
    const WavInfo info = check(song, wav, what); std::error_code e; fs::create_directory(folder / "Originals", e);
    const std::string print = fingerprint(wav), stem = cleanName(textFrom(wav.stem())); std::string name;
    for (int i = 1; ; i++) {
        name = (i == 1 ? stem : stem + " " + std::to_string(i)) + (ending(wav) == ".flac" ? ".flac" : ".wav"); const fs::path to = folder / "Originals" / pathFrom(name);
        if (fs::exists(to)) { if (fs::equivalent(to, wav, e) || fingerprint(to) == print) break; continue; }
        fs::path half = to; half += ".new";
        if (!fs::copy_file(wav, half, fs::copy_options::overwrite_existing, e)) throw FileError(what + ": the recording could not be copied into the project. The disk may be full.");
        if (fingerprint(half) != print) { fs::remove(half, e); throw FileError(what + ": the copy in the project did not match the file, so it was not used. Please check the disk."); }
        fs::rename(half, to, e); if (e) throw FileError(what + ": the recording could not be copied into the project."); break;
    }
    // matched to the same loudness as the built-in parts. A value already in the song file is kept if it fits this file.
    const auto audio = readRecording(folder / "Originals" / pathFrom(name));
    double loud = roundHalfUp(loudness(*audio) * 10) / 10; if (source.measured && std::abs(source.loudness - loud) < .15) loud = source.loudness;
    const bool own = source.ownLevel; const int64_t shift = source.shift; const std::string label = source.label;
    source = Source {}; source.ownLevel = own; source.shift = shift; source.label = label; source.kind = Source::Kind::recording; source.file = name; source.fingerprint = print; source.measured = loud > -69; source.loudness = source.measured ? loud : 0;
    song.rate = info.rate; if (!own) song.seconds = std::max(song.seconds, info.seconds());                  // a song made of stems already knows how long it is
}

// As in the original: the guide voices are muted, any earlier vocal is replaced, and the new one goes above them.
// If the song file already describes a vocal whose recording is missing, its name and settings are kept.
void Library::putVocals(const fs::path& folder, Song& s, const fs::path& wav) const {
    for (auto& p : s.parts) if (p.isRecording() && p.source().fingerprint.empty()) { addRecording(folder, s, p.source(), wav, "Vocals"); return; }
    Part v; v.id = s.newId(); v.name = "Vocals"; v.role = Role::voice; v.volume = startFor(Role::voice).volume; addRecording(folder, s, v.source(), wav, "Vocals");
    for (auto& p : s.parts) if (p.role == Role::voice) p.muted = true;
    s.parts.erase(std::remove_if(s.parts.begin(), s.parts.end(), [](auto& p) { return p.isRecording(); }), s.parts.end());
    s.parts.insert(std::find_if(s.parts.begin(), s.parts.end(), [](auto& p) { return p.role == Role::voice; }), std::move(v));
}

void Library::fillMissing(const fs::path& folder, Song& s, const std::function<fs::path(const std::string&)>& find) const {
    const auto fill = [&](Source& r, const std::string& what) { if (!r.fingerprint.empty()) return; const fs::path f = find(r.file); std::error_code e; if (!f.empty() && fs::is_regular_file(f, e)) addRecording(folder, s, r, f, what); };
    for (auto& p : s.parts) for (auto& q : p.sources) if (q.kind == Source::Kind::recording) fill(q, p.name);
    if (s.hasOriginal) fill(s.original, "Original band");
}

static std::string missing(const Song& s) {
    std::vector<std::string> names; for (auto& p : s.parts) for (auto& q : p.sources) if (q.kind == Source::Kind::recording && q.fingerprint.empty()) names.push_back("\xe2\x80\x9c" + q.file + "\xe2\x80\x9d for " + p.name);
    if (s.hasOriginal && s.original.fingerprint.empty()) names.push_back("\xe2\x80\x9c" + s.original.file + "\xe2\x80\x9d for the original " + (s.originalIsWhole ? "mix" : "band"));
    if (names.empty()) return {};
    std::string t = "Song files do not contain recordings. Still needed as WAV or FLAC: "; for (size_t i = 0; i < names.size(); i++) t += (i ? i + 1 == names.size() ? " and " : ", " : "") + names[i]; return t + ". Drop them onto the window.";
}

Opened Library::openBuiltIn(const std::string& name) const {
    for (auto& e : songs()) if (e.builtIn == name && !e.folder.empty()) return open(e.folder);
    return startAgain(name, {});
}

Opened Library::startAgain(const std::string& name, const fs::path& folder) const {
    Opened o; OldSong old = readOldSong(Json::parse(readWhole(supplied / pathFrom(name + ".json")))); o.song = std::move(old.song); o.song.builtIn = name;
    if (folder.empty()) o.folder = newFolder(o.song.title); else { o.folder = folder; backUp(folder); }
    fillMissing(o.folder, o.song, [&](const std::string& f) { std::error_code e; const fs::path a = supplied / pathFrom(f), b = o.folder / "Originals" / pathFrom(f); return fs::exists(a, e) ? a : b; });
    save(o.folder, o.song); if (const auto m = missing(o.song); !m.empty()) o.messages.push_back(m); return o;
}

Opened Library::add(const Request& q, const std::function<void(const std::string&)>& progress) const {
    const auto say = [&](const char* t) { if (progress) progress(t); };
    if (q.file.empty()) throw FileError("Choose a MIDI or song file first.");
    std::string kind = ending(q.file), text; std::unique_ptr<ZipReader> zip; std::string inside; fs::path nameFrom = q.file;
    if (kind == ".zip") {
        zip = std::make_unique<ZipReader>(q.file); const ZipReader::Entry* best = nullptr; int rank = 0;
        for (auto& e : zip->entries()) { const std::string n = lower(e.name), x = ending(pathFrom(e.name)); const int r = n.find("__macosx") != std::string::npos ? 0 : x == ".json" ? 2 : x == ".mid" || x == ".midi" ? 1 : 0; if (r > rank) { rank = r; best = &e; } }
        if (!best) throw FileError("That ZIP holds no song file or MIDI file.");
        text = zip->read(*best); kind = rank == 2 ? ".json" : ".mid"; inside = best->name; nameFrom = pathFrom(best->name);
    } else if (kind == ".mid" || kind == ".midi" || kind == ".json") text = readWhole(q.file);
    else throw FileError("That kind of file cannot be opened here. Choose a MIDI file, a song file or a ZIP saved by the workbench.");

    Opened o; Song& s = o.song; bool project = false;
    if (kind == ".json") {
        Json j; try { j = Json::parse(text); } catch (const std::exception&) { throw FileError("That song file is damaged."); }
        project = j["program"].text() == "Song Workbench"; s = project ? readProject(j) : readOldSong(j).song;
        // a project's recordings are fetched again from beside it, so nothing is trusted by name alone
        if (project) { s.builtIn.clear(); for (auto& p : s.parts) for (auto& q : p.sources) if (q.kind == Source::Kind::recording) q.fingerprint.clear(); s.original.fingerprint.clear(); }
    } else {
        const NoteFile f = readNoteFile({ text.begin(), text.end() }); s = songFrom(f, voiceWords());
        for (auto& i : f.ignored) o.messages.push_back(i);
    }
    if (!q.name.empty()) s.title = q.name; else if (s.title.empty()) s.title = titleFromFile(nameFrom);
    // refuse unsuitable recordings before anything is made on disk
    Song trial = s; if (!q.vocals.empty()) trial.rate = check(trial, q.vocals, "Vocals").rate; if (!q.original.empty()) check(trial, q.original, "Original band");

    o.folder = newFolder(s.title);
    try {
        say("Copying the recordings\xe2\x80\xa6");
        if (!q.vocals.empty()) putVocals(o.folder, s, q.vocals);
        if (!q.original.empty()) { s.hasOriginal = true; addRecording(o.folder, s, s.original, q.original, "Original band"); }
        std::vector<fs::path> temporary; const fs::path beside = zip ? pathFrom(inside).parent_path() : q.file.parent_path();
        fillMissing(o.folder, s, [&](const std::string& name) -> fs::path {
            if (!zip) { std::error_code e; const fs::path a = beside / "Originals" / pathFrom(name); return fs::exists(a, e) ? a : beside / pathFrom(name); }
            for (auto& e : zip->entries()) if (pathFrom(e.name).filename() == pathFrom(name)) { const fs::path t = o.folder / pathFrom(name); zip->copyTo(e, t); temporary.push_back(t); return t; }
            return {};
        });
        std::error_code e; for (auto& t : temporary) fs::remove(t, e);
        // the drums that a part made out of its own hits
        if (project) for (auto& p : s.parts) if (!p.ownKit.empty()) {
            if (p.ownKit != cleanName(p.ownKit)) { p.ownKit.clear(); continue; } const fs::path to = o.folder / "Instruments" / pathFrom(p.ownKit); fs::create_directories(to, e);
            if (!zip) { for (auto i = fs::directory_iterator(beside / "Instruments" / pathFrom(p.ownKit), e); !e && i != fs::directory_iterator(); i.increment(e)) if (i->is_regular_file() && ending(i->path()) == ".wav") fs::copy_file(i->path(), to / i->path().filename(), e); }
            else for (auto& x : zip->entries()) if (const fs::path f = pathFrom(x.name); ending(f) == ".wav" && f.parent_path().filename() == pathFrom(p.ownKit) && f.parent_path().parent_path().filename() == "Instruments") zip->copyTo(x, to / f.filename());
        }
        save(o.folder, s);
    } catch (...) { std::error_code e; fs::remove_all(o.folder, e); throw; }       // only the folder made a moment ago
    if (const auto m = missing(s); !m.empty()) o.messages.push_back(m);
    return o;
}

Song Library::addTo(const fs::path& folder, Song s, const fs::path& vocals, const fs::path& original) const {
    Song trial = s; if (!vocals.empty()) trial.rate = check(trial, vocals, "Vocals").rate; if (!original.empty()) check(trial, original, "Original band");
    if (!vocals.empty()) putVocals(folder, s, vocals);
    if (!original.empty()) { s.hasOriginal = true; addRecording(folder, s, s.original, original, "Original band"); }
    return s;
}

int Library::missingFor(const Song& s, const fs::path& wav) {
    const std::string name = lower(textFrom(wav.filename()));
    for (auto& p : s.parts) for (auto& q : p.sources) if (q.kind == Source::Kind::recording && q.fingerprint.empty() && lower(q.file) == name) return p.id;
    return s.hasOriginal && s.original.fingerprint.empty() && lower(s.original.file) == name ? 0 : -1;
}
Song Library::fill(const fs::path& folder, Song s, int missing, const fs::path& wav) const {
    if (missing == 0) addRecording(folder, s, s.original, wav, "Original band"); else if (auto* p = s.find(missing)) {
        Source* to = nullptr; for (auto& q : p->sources) if (q.kind == Source::Kind::recording && q.fingerprint.empty() && (!to || lower(q.file) == lower(textFrom(wav.filename())))) to = &q;
        addRecording(folder, s, to ? *to : p->source(), wav, p->name);
    }
    return s;
}

} // namespace wb
