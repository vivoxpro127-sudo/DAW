#include "Import.h"
#include "Detect.h"
#include "Fingerprint.h"
#include "Studio.h"

#include <mutex>
#include <set>
#include <thread>

#ifdef _WIN32
 #define NOMINMAX
 #include <windows.h>
#else
 #include <unistd.h>
#endif

namespace wb {
namespace {

std::string quoted(const std::string& s) { return "\xe2\x80\x9c" + s + "\xe2\x80\x9d"; }
std::string nameOf(const Delivery::Item& i) { const auto cut = i.path.find_last_of('/'); return cut == std::string::npos ? i.path : i.path.substr(cut + 1); }
std::string listOf(const std::vector<std::string>& v) { std::string s; for (size_t i = 0; i < v.size(); i++) s += (i ? i + 1 == v.size() ? " and " : ", " : "") + v[i]; return s; }

double memoryOfComputer() {
#ifdef _WIN32
    MEMORYSTATUSEX m; m.dwLength = sizeof m; return GlobalMemoryStatusEx(&m) ? (double) m.ullTotalPhys : 0;
#else
    return (double) sysconf(_SC_PHYS_PAGES) * (double) sysconf(_SC_PAGE_SIZE);
#endif
}

std::string contents(const Delivery::Item& i) { if (!i.zipped) return readWhole(i.file); ZipReader z(i.file); return z.read(i.entry); }

// Runs the same work on several items at once. The first real failure stops everything and is passed on.
void together(size_t n, const std::function<void(size_t)>& work, BuildControl* control) {
    const size_t helpers = std::min<size_t>(n, (size_t) std::clamp((int) std::thread::hardware_concurrency(), 1, 4)); std::atomic<size_t> next { 0 }; std::atomic<bool> stop { false }; std::mutex lock; std::exception_ptr trouble; std::vector<std::thread> t;
    for (size_t k = 0; k < helpers; k++) t.emplace_back([&] { for (size_t i; !stop && (i = next++) < n;) try { if (control && control->cancelled) throw BuildCancelled {}; work(i); } catch (...) { const std::lock_guard l(lock); if (!trouble) trouble = std::current_exception(); stop = true; } });
    for (auto& x : t) x.join(); if (trouble) std::rethrow_exception(trouble);
}

struct Arrived { const Delivery::Item* item; fs::path waiting; WavInfo info; Source source; std::string trouble; };         // waiting: the copy, before it gets its name

// Copies all recordings into the project, checks them and measures them.
std::vector<Arrived> bringIn(const fs::path& folder, Song& s, std::vector<const Delivery::Item*> items, std::vector<std::string>& messages, const Say& say, BuildControl* control) {
    std::vector<Arrived> all; for (auto* i : items) all.push_back({ i, {}, {}, {}, {} }); if (all.empty()) return all;
    const fs::path into = folder / "Originals"; std::error_code e; fs::create_directories(into, e); double needed = 0; for (auto& a : all) needed += (double) a.item->size;
    const auto space = fs::space(into, e); if (!e && (double) space.available < needed * 1.02 + 5e7) throw FileError("There is not enough free space for this song: it needs " + std::to_string((int) std::ceil(needed / 1e9 * 10) / 10) + "." + std::to_string((int) std::ceil(needed / 1e9 * 10) % 10) + " GB.");
    struct Clean { std::vector<Arrived>& v; ~Clean() { std::error_code x; for (auto& a : v) if (!a.waiting.empty()) fs::remove(a.waiting, x); } } clean { all };         // only copies made here that found no use
    std::mutex lock; std::atomic<int> done { 0 }; static std::atomic<int> number { 0 };
    const auto tell = [&](const char* what) { if (say) { const std::lock_guard l(lock); say(std::string(what) + " " + std::to_string(std::min<int>(++done, (int) all.size())) + " of " + std::to_string(all.size()) + "\xe2\x80\xa6"); } };

    together(all.size(), [&](size_t i) {
        Arrived& a = all[i]; tell("Looking at recording"); const std::string what = quoted(nameOf(*a.item)) + " was left out"; Song any;
        try {
            if (a.item->zipped) { const fs::path to = into / ("arriving " + std::to_string(++number) + ".new"); a.waiting = to; ZipReader z(a.item->file); z.copyTo(a.item->entry, to); a.info = Library::check(any, to, what); }
            else a.info = Library::check(any, a.item->file, what);
        } catch (const FileError& x) { a.trouble = x.what(); } catch (const std::runtime_error& x) { a.trouble = what + ": " + x.what(); }
    }, control);

    // the project's rate comes from its first file. If many arrive at once, the first is one of those that most agree with.
    if (s.rate <= 0) { std::map<double, int> rates; for (auto& a : all) if (a.trouble.empty()) rates[a.info.rate]++; int most = 0; for (auto& a : all) if (a.trouble.empty() && rates[a.info.rate] > most) { most = rates[a.info.rate]; s.rate = a.info.rate; } if (rates.size() > 1) messages.push_back("These files do not all have the same sample rate. The song runs at " + thousands(s.rate) + ", which most of them have."); }
    for (auto& a : all) if (a.trouble.empty() && a.info.rate != s.rate) a.trouble = quoted(nameOf(*a.item)) + " was left out: it has " + thousands(a.info.rate) + " samples a second, but the song runs at " + thousands(s.rate) + ". The program never changes a file\xe2\x80\x99s sample rate. " + (a.item->known.what == What::whole ? "Please make the stems again from exactly this file, at its own rate." : "Please export it again at " + thousands(s.rate) + ".");

    done = 0;
    together(all.size(), [&](size_t i) {
        Arrived& a = all[i]; if (!a.trouble.empty()) return; tell("Copying and measuring recording"); const std::string what = quoted(nameOf(*a.item)); std::error_code x; std::string print;
        if (a.item->zipped) print = fingerprint(a.waiting);
        else { print = fingerprint(a.item->file); a.waiting = into / ("arriving " + std::to_string(++number) + ".new"); if (!fs::copy_file(a.item->file, a.waiting, fs::copy_options::overwrite_existing, x)) throw FileError(what + " could not be copied into the project. The disk may be full."); if (fingerprint(a.waiting) != print) throw FileError(what + ": the copy in the project did not match the file, so it was not used. Please check the disk."); }
        double loud = -70; try { loud = loudness(*readRecording(a.waiting, control)); } catch (const WavError& w) { a.trouble = what + " was left out: " + w.what(); return; }       // damaged inside
        Source& q = a.source; q.kind = Source::Kind::recording; q.fingerprint = print; q.measured = loud > -69; q.loudness = q.measured ? roundHalfUp(loud * 10) / 10 : 0; q.ownLevel = true;
    }, control);
    // names are given in the order of the files, not in the order the copies were finished
    for (auto& a : all) if (a.trouble.empty()) {
        std::error_code x; const std::string stem = cleanName(textFrom(pathFrom(nameOf(*a.item)).stem())), end = lower(textFrom(pathFrom(nameOf(*a.item)).extension())) == ".flac" ? ".flac" : ".wav"; std::string name;
        for (int k = 1; ; k++) { name = (k == 1 ? stem : stem + " " + std::to_string(k)) + end; const fs::path to = into / pathFrom(name); if (fs::exists(to)) { if (fs::file_size(to, x) == fs::file_size(a.waiting, x) && fingerprint(to) == a.source.fingerprint) { fs::remove(a.waiting, x); break; } continue; } fs::rename(a.waiting, to, x); if (x) throw FileError(quoted(nameOf(*a.item)) + " could not be copied into the project."); break; }
        a.waiting.clear(); a.source.file = name;
    }
    for (auto& a : all) if (!a.trouble.empty()) messages.push_back(a.trouble);
    double bytes = 0; for (auto& a : all) if (a.trouble.empty()) { s.seconds = std::max(s.seconds, a.info.seconds()); bytes += (double) a.info.frames * a.info.channels * (a.info.bits > 24 ? 4 : a.info.bits > 16 ? 3 : 2); }
    if (const double have = memoryOfComputer(); have > 0 && bytes > have * .6) messages.push_back("These recordings need about " + std::to_string((int) std::ceil(bytes / 1e9)) + " GB of memory, and this computer has " + std::to_string((int) std::round(have / 1e9)) + ". The program may become slow. Closing other programs helps, and so do 24-bit files instead of 32-bit ones.");
    return all;
}

struct Tracks { std::string name; Role role; bool sure; std::vector<Note> notes; };

void attachNotes(Song& s, const Delivery& d, bool fresh, std::vector<std::string>& messages, const std::vector<std::string>& voiceWords) {
    const bool sung = std::any_of(s.parts.begin(), s.parts.end(), [](auto& p) { return p.isVoice() && p.isRecording(); });
    struct Read { const Delivery::Item* item; NoteFile file; size_t notes = 0; double fits = 0; }; std::vector<Read> files; const bool stems = s.hasStems();
    for (auto& i : d.items) if (i.known.what == What::notes) try {
        const std::string t = contents(i); Read r { &i, readNoteFile({ t.begin(), t.end() }) }; std::vector<Note> all; for (auto& k : r.file.tracks) all.insert(all.end(), k.notes.begin(), k.notes.end()); r.notes = all.size(); r.fits = onTheBeat(all); if (r.notes) files.push_back(std::move(r)); else messages.push_back(quoted(nameOf(i)) + " holds no notes.");
    } catch (const std::runtime_error& x) { messages.push_back(quoted(nameOf(i)) + " was left out: " + x.what()); }
    if (files.empty()) return;
    if (fresh) {        // the note file's own speed is used, unless its notes plainly ignore it, as in files made by listening to a recording
        const Read* best = nullptr; for (auto& f : files) if (f.file.hasSpeed && (!stems || f.fits > .3) && (!best || f.fits * std::sqrt((double) f.notes) > best->fits * std::sqrt((double) best->notes))) best = &f;
        if (best) { s.timing = best->file.timing; s.toFind &= ~Song::findSpeed; if (best->file.key.known()) { s.key = best->file.key; s.toFind &= ~Song::findKey; } if (!best->file.sections.empty()) { s.sections = best->file.sections; s.toFind &= ~Song::findSections; } }
    }
    std::vector<Tracks> tracks;
    for (auto& f : files) {
        const auto move = [&](const std::vector<Note>& n) { return sameMoments(n, f.file.timing, s.timing); };
        if (f.item->known.sure && f.item->known.name != "Notes") { Tracks t { f.item->known.name, f.item->known.role, true, {} }; for (auto& k : f.file.tracks) { const auto n = move(k.notes); t.notes.insert(t.notes.end(), n.begin(), n.end()); } tracks.push_back(std::move(t)); continue; }
        std::vector<std::string> names; for (auto& k : f.file.tracks) names.push_back(k.name + ".mid"); const auto known = recognise(names);
        for (size_t k = 0; k < f.file.tracks.size(); k++) { auto& t = f.file.tracks[k]; if (t.notes.empty()) continue; const Role r = known[k].sure ? known[k].role : guessRole(t, voiceWords); tracks.push_back({ t.name.empty() ? known[k].name : t.name, r, known[k].sure, move(t.notes) }); }
        for (auto& i : f.file.ignored) if (std::find(messages.begin(), messages.end(), i) == messages.end()) messages.push_back(i);
    }
    std::map<int, std::vector<Note>> for_;           // stems by number
    std::vector<Tracks> left; int attached = 0;
    for (auto& t : tracks) {
        Part* to = nullptr; std::vector<Part*> same; if (stems) for (auto& p : s.parts) if ((p.isRecording() || p.stem() >= 0) && !p.spare) { if (lower(p.name) == lower(t.name) && (!to)) to = &p; if (p.role == t.role && t.role != Role::other) same.push_back(&p); }
        if (!to && !same.empty()) { for (auto* p : same) if (!for_.count(p->id)) { to = p; break; } if (!to && same.size() == 1) to = same[0]; if (to && same.size() > 1 && t.sure == false) to = nullptr; }
        if (to && (!to->notes || for_.count(to->id))) { auto& v = for_[to->id]; v.insert(v.end(), t.notes.begin(), t.notes.end()); attached++; } else left.push_back(t);
    }
    for (auto& [id, v] : for_) s.find(id)->notes = makeNotes(v);
    for (auto& t : left) { const auto& d0 = startFor(t.role); Part p; p.id = s.newId(); p.name = t.name; p.role = t.role; p.volume = d0.volume; p.pump = stems ? 0 : d0.pump; p.space = stems ? 0 : d0.space; p.muted = stems || (sung && p.isVoice()); p.notes = makeNotes(t.notes); p.source().sound = p.isVoice() ? "voice-guide" : styles()[0].soundFor(t.role); s.parts.push_back(std::move(p)); }
    if (stems && attached) messages.push_back("Notes were found for " + std::to_string(for_.size()) + (for_.size() == 1 ? " stem" : " stems") + ".");
    if (stems && !left.empty()) { std::vector<std::string> n; for (auto& t : left) n.push_back(t.name); if (n.size() > 6) { const auto more = n.size() - 5; n.resize(5); n.push_back(std::to_string(more) + " more"); } messages.push_back("No stem matches the notes for " + listOf(n) + ", so they became parts of their own, played by built-in sounds. They are muted for now."); }
    s.seconds = std::max(s.seconds, stems ? 0. : std::ceil(s.notesEnd() + 2));
}

void useAnalysis(Song& s, const Delivery& d) {
    for (auto& i : d.items) if (i.known.what == What::analysis) try {
        const Json j = Json::parse(contents(i)); std::vector<double> beats, bars; for (auto& b : j["beats_s"].list()) beats.push_back(b.number(-1)); for (auto& b : j["downbeats_s"].list()) bars.push_back(b.number(-1));
        if ((s.toFind & Song::findSpeed) && beats.size() >= 16 && bars.size() >= 4) { s.timing = timingFromBeats(beats, bars); s.guessedSpeed = true; s.toFind &= ~Song::findSpeed; }
        if (Key k; (s.toFind & Song::findKey) && keyFrom(j["key"].text(), k)) { s.key = k; s.guessedKey = true; s.toFind &= ~Song::findKey; }
        return;
    } catch (const std::exception&) {}          // only a help: the program can also listen for itself
}

bool addVersion(Part& p, Source q, const std::string& label) {
    for (auto& x : p.sources) if (x.fingerprint == q.fingerprint) return false; if (p.source().label.empty()) p.source().label = "First version";
    q.label = label; q.ownLevel = !p.isRecording() || p.source().ownLevel; p.sources.push_back(q); return true;
}

std::string setName(const std::string& folder, int set) { return lower(folder).find("finer") != std::string::npos ? "Finer split" : folder.empty() ? "Set " + std::to_string(set + 1) : folder; }

void bring(const fs::path& folder, Song& s, const Delivery& d, bool fresh, std::vector<std::string>& messages, const Say& say, BuildControl* control, const std::vector<std::string>& voiceWords) {
    std::vector<const Delivery::Item*> sounds; std::vector<std::string> lossy, unknown;
    for (auto& i : d.items) switch (i.known.what) { case What::stem: case What::band: case What::bandToCompare: case What::whole: sounds.push_back(&i); break; case What::lossy: lossy.push_back(quoted(nameOf(i))); break; case What::unknown: unknown.push_back(quoted(nameOf(i))); break; default: break; }
    std::stable_sort(sounds.begin(), sounds.end(), [](auto* a, auto* b) { const auto rank = [](const Known& k) { return k.what == What::whole || k.what == What::bandToCompare ? 1000 : k.set * 100 + (k.what == What::band ? 50 : placeOf(k.role)); }; return rank(a->known) < rank(b->known); });
    const auto shorten = [](std::vector<std::string>& v) { if (v.size() > 5) { const auto more = v.size() - 4; v.resize(4); v.push_back(std::to_string(more) + " more"); } }; const size_t lossyCount = lossy.size(); shorten(lossy); shorten(unknown);
    if (lossyCount) messages.push_back(listOf(lossy) + (lossyCount == 1 ? " was" : " were") + " left out. MP3 and similar files have lost quality, and this program never uses them. Please download or export WAV instead.");
    if (!unknown.empty()) messages.push_back("Not used, because the program does not know what to do with them: " + listOf(unknown) + ".");

    auto arrived = bringIn(folder, s, sounds, messages, say, control); std::string without = lossyCount == 1 ? lossy[0] + " was left out. MP3 and similar files have lost quality, and this program never uses them. Please load the original mix as WAV or FLAC." : std::string();
    for (auto& a : arrived) if (a.item->known.what == What::whole && !a.trouble.empty()) without = a.trouble; std::erase_if(arrived, [](auto& a) { return !a.trouble.empty(); });
    if (!sounds.empty() && arrived.empty()) { std::string t = "None of the recordings could be used."; for (auto& m : messages) t += "\n" + m; throw FileError(t); }
    const auto isStem = [](const Known& k) { return k.what == What::stem || k.what == What::band; };
    // notes with sung recordings at most: the band is played by built-in sounds, and the recordings are matched to it
    const bool ownBand = !arrived.empty() && (fresh ? d.count(What::notes) > 0 && std::none_of(arrived.begin(), arrived.end(), [&](auto& a) { return a.item->known.what == What::stem && a.item->known.role != Role::voice && a.item->known.role != Role::backing; }) : !s.hasStems() && std::any_of(s.parts.begin(), s.parts.end(), [](auto& p) { return p.playsSounds(); }));
    const bool anyStem = std::any_of(arrived.begin(), arrived.end(), [&](auto& a) { return isStem(a.item->known); }), had = ownBand || !s.parts.empty(); const int bands = (int) std::count_if(arrived.begin(), arrived.end(), [](auto& a) { return a.item->known.what == What::stem && a.item->known.role != Role::voice && a.item->known.role != Role::backing; });
    const size_t before = s.parts.size(); std::map<int, std::set<std::string>> names; for (auto& a : arrived) names[a.item->known.set].insert(a.item->known.name);
    for (auto& a : arrived) {
        const Known& k = a.item->known; const bool toCompare = k.what == What::bandToCompare || (k.what == What::band && ownBand && fresh);
        if (Part* p = k.part ? s.find(k.part) : nullptr) { if (addVersion(*p, a.source, textFrom(pathFrom(nameOf(*a.item)).stem()))) { p->chosen = (int) p->sources.size() - 1; p->picks.clear(); } else messages.push_back(quoted(nameOf(*a.item)) + " is already one of the versions of " + p->name + "."); continue; }
        if (toCompare || (k.what == What::whole && (anyStem || had))) { if (s.hasOriginal && !fresh) messages.push_back(quoted(nameOf(*a.item)) + " is now the original mix to compare with. Undo brings the earlier one back."); else if (s.hasOriginal) { messages.push_back(quoted(nameOf(*a.item)) + " was left out, because there is already an original mix."); continue; } else if (!fresh) messages.push_back(quoted(nameOf(*a.item)) + " is now the original " + (toCompare ? "band" : "mix") + " to compare with."); s.original = a.source; s.hasOriginal = true; s.originalIsWhole = !toCompare; s.matchOriginal = ownBand || toCompare; continue; }
        const bool band = k.what == What::band && bands > 0; const int set = fresh ? k.set : k.set; Part* same = nullptr;
        // the same stem again, from another split of the song: a second version of the same part
        bool rest = false; if (set > 0 && k.role == Role::other) for (auto& n : names[set]) if (!names[0].count(n)) rest = true;         // "other" means less in a split that also has a guitar and a piano
        if ((set > 0 || !fresh) && !rest) for (size_t i = 0; i < s.parts.size(); i++) if (s.parts[i].stem() >= 0 && lower(s.parts[i].name) == lower(k.name) && (set > 0 || i < before)) same = &s.parts[i];
        if (same) { if (std::any_of(same->sources.begin(), same->sources.end(), [&](auto& q) { return q.fingerprint == a.source.fingerprint; })) { messages.push_back(quoted(nameOf(*a.item)) + " is already in this song."); continue; } if (same->source().label.empty()) same->source().label = "First version"; Source q = a.source; q.label = set > 0 ? setName(k.from, set) : quoted(nameOf(*a.item)).substr(3, nameOf(*a.item).size()); same->sources.push_back(q); if (set == 0) messages.push_back(quoted(nameOf(*a.item)) + " was added as another version of " + same->name + ". Choose between them in that part\xe2\x80\x99s menu."); continue; }
        Part p; p.id = s.newId(); p.name = k.name; p.role = k.role; p.source() = a.source; if (ownBand) { p.source().ownLevel = false; p.volume = startFor(p.role).volume; } if (set > 0) { p.name = (rest ? "Rest" : k.name) + " (finer)"; p.muted = p.spare = true; } if (k.what == What::band && !ownBand) p.band = true; if (band) p.muted = p.spare = true; s.parts.push_back(std::move(p));
    }
    // the whole song without the singing, in one file: a row of its own, which plays instead of the stems and never on top of them
    if (std::any_of(s.parts.begin(), s.parts.end(), [](auto& p) { return p.stem() >= 0 && !p.isVoice() && !p.band && !p.from; })) for (size_t i = 0; i < s.parts.size(); i++) if (auto& p = s.parts[i]; p.band && (i >= before || !p.spare)) { p.muted = p.spare = true; messages.push_back("\xe2\x80\x9c" + p.name + "\xe2\x80\x9d is the whole song without the voices. It has a row of its own, switched off for now. Switch it on to hear it instead of the other rows."); }
    if (fresh && anyStem && !ownBand) { s.compressors = s.finish = false; } if (s.hasStems()) s.toFind |= fresh ? Song::findSpeed | Song::findKey | Song::findSections | Song::findNotes : Song::findNotes; if (fresh && !anyStem && !arrived.empty()) { s.compressors = s.finish = false; messages.push_back("Only a finished mix was found, so it became a single part. Splitting it into stems is not something the program does yet."); }
    if (std::vector<std::string> spare; true) { for (size_t i = before; i < s.parts.size(); i++) if (s.parts[i].spare && !s.parts[i].band) spare.push_back(s.parts[i].name); if (!spare.empty()) messages.push_back(listOf(spare) + (spare.size() == 1 ? " holds" : " hold") + " the same music as other stems, so " + (spare.size() == 1 ? "it starts" : "they start") + " muted."); }
    attachNotes(s, d, fresh, messages, voiceWords); if (fresh) useAnalysis(s, d);
    if (ownBand && !fresh) for (size_t i = before; i < s.parts.size(); i++) if (s.parts[i].isVoice()) for (size_t j = 0; j < before; j++) if (s.parts[j].isVoice() && s.parts[j].playsSounds()) s.parts[j].muted = true;
    std::stable_sort(s.parts.begin() + (std::ptrdiff_t) before, s.parts.end(), [](auto& a, auto& b) { const auto rank = [](const Part& p) { return (p.isRecording() ? 0 : 1000) + (p.spare ? 100 : 0) + placeOf(p.role); }; return rank(a) < rank(b); });
    if (const auto name = s.dropDouble(); !name.empty()) messages.push_back("\xe2\x80\x9c" + name + "\xe2\x80\x9d was the same recording as the original mix, so it is no longer a part.");
    if (s.hasOriginal && s.originalIsWhole) s.originalLeftOut.clear(); else if (!without.empty() && s.hasStems()) s.originalLeftOut = without;
    if (s.parts.empty() && !s.hasOriginal) throw FileError("Nothing in there can be used.");
}

} // namespace

int Delivery::count(What w) const { return (int) std::count_if(items.begin(), items.end(), [&](auto& i) { return i.known.what == w; }); }

std::string Delivery::describe() const {
    std::vector<std::string> v; if (const int n = count(What::stem) + count(What::band)) v.push_back(std::to_string(n) + (n == 1 ? " stem" : " stems")); if (count(What::whole)) v.push_back("the original mix"); if (const int n = count(What::notes)) v.push_back(n == 1 ? "a note file" : std::to_string(n) + " note files"); if (const int n = count(What::lossy)) v.push_back(std::to_string(n) + (n == 1 ? " file" : " files") + " that cannot be used");
    return listOf(v);
}

namespace {
// "stems" says nothing. The folder around it often holds the song's name, inside a ZIP or on the disk
std::string titleInside(const Delivery& d) {
    std::string shared; bool first = true;
    for (auto& i : d.items) if (i.known.what != What::ignored && i.known.what != What::unknown && i.known.what != What::analysis) { const auto at = i.path.rfind('/'); const std::string f = at == std::string::npos ? "" : i.path.substr(0, at + 1); if (first) { shared = f; first = false; } size_t n = 0; while (n < f.size() && n < shared.size() && f[n] == shared[n]) n++; while (n > 0 && shared[n - 1] != '/') n--; shared.resize(n); }
    while (!shared.empty()) { shared.pop_back(); const auto at = shared.rfind('/'); if (const std::string t = titleFrom(shared.substr(at == std::string::npos ? 0 : at + 1)); !t.empty()) return t; shared.resize(at == std::string::npos ? 0 : at + 1); }
    return {};
}
std::string titleAround(const std::vector<fs::path>& dropped) {
    std::error_code e; if (dropped.empty() || lower(textFrom(dropped[0].extension())) == ".zip") return {}; fs::path p = fs::absolute(dropped[0], e).parent_path();
    for (int up = 0; up < 2 && p.has_filename(); up++, p = p.parent_path()) {
        const std::string name = textFrom(p.filename()), l = lower(name); static const std::set<std::string> common { "downloads", "desktop", "documents", "music", "onedrive", "google drive", "my drive", "audiojobs", "temp", "tmp", "users", "home", "public" };
        if (common.count(l) || lower(textFrom(p.parent_path().filename())) == "users" || lower(textFrom(p.parent_path().filename())) == "home") return {}; if (const std::string t = titleFrom(name); !t.empty()) return t;
    }
    return {};
}
}

Delivery lookAt(const std::vector<fs::path>& dropped) {
    Delivery d; std::error_code e; std::vector<std::string> titles; int zips = 0;
    const auto add = [&](const fs::path& file, const std::string& shown) {
        if (lower(textFrom(file.extension())) == ".zip") { ZipReader z(file); zips++; titles.push_back(titleFrom(textFrom(file.stem()))); for (auto& x : z.entries()) if (!x.name.empty() && x.name.back() != '/') { std::string n = x.name; std::replace(n.begin(), n.end(), '\\', '/'); d.items.push_back({ n, file, true, x, x.size, {} }); } return; }
        d.items.push_back({ shown, file, false, {}, (uint64_t) fs::file_size(file, e), {} });
    };
    for (auto& p : dropped) try {
        if (!fs::is_directory(p, e)) { add(p, textFrom(p.filename())); continue; }
        if (fs::exists(p / "project.json", e)) { d.whole = p / "project.json"; return d; } titles.push_back(titleFrom(textFrom(p.filename()))); std::vector<fs::path> inside;
        for (auto i = fs::recursive_directory_iterator(p, fs::directory_options::skip_permission_denied, e); i != fs::recursive_directory_iterator(); i.increment(e)) { if (e || inside.size() > 3000) throw FileError("That folder holds too many files. Choose the folder of one song."); if (i.depth() > 4) { i.disable_recursion_pending(); continue; } if (i->is_regular_file(e)) inside.push_back(i->path()); }
        std::sort(inside.begin(), inside.end()); for (auto& f : inside) add(f, textFrom(f.lexically_relative(p).generic_u8string().empty() ? f.filename() : fs::path(f.lexically_relative(p).generic_u8string())));
    } catch (const FileError&) { throw; } catch (const std::runtime_error& x) { throw FileError(quoted(textFrom(p.filename())) + ": " + x.what()); }
    std::vector<std::string> paths; for (auto& i : d.items) paths.push_back(i.path); const auto known = recognise(paths, titles.empty() ? std::string() : titles[0]); for (size_t i = 0; i < known.size(); i++) d.items[i].known = known[i];
    // a project, or a song file from either program? Other readable text files are none of our business.
    int rank = 0; for (auto& i : d.items) if (i.known.what == What::project || i.known.what == What::songFile) { int r = 0; try { if (i.size < (64 << 20)) { const Json j = Json::parse(contents(i)); r = j["program"].text() == "Song Workbench" ? 2 : looksLikeOldSong(j) ? 1 : 0; } } catch (const std::exception&) { r = i.known.what == What::project || d.items.size() == 1 ? 1 : 0; } if (!r) { i.known.what = What::ignored; continue; } if (r > rank) { rank = r; d.whole = i.file; } }
    if (!d.whole.empty()) return d;
    if (d.items.size() == 1 && d.count(What::notes)) { d.whole = d.items[0].file; return d; }
    for (auto& t : titles) if (!t.empty()) { d.title = t; break; }
    if (d.title.empty()) d.title = titleInside(d);
    if (d.title.empty()) { std::vector<std::string> v; for (auto& i : d.items) if (i.known.what != What::ignored && i.known.what != What::unknown && i.known.what != What::analysis) v.push_back(i.path); d.title = titleFrom(v); }
    if (d.title.empty()) d.title = titleAround(dropped);
    if (!d.hasSound() && !d.count(What::notes)) throw FileError(d.count(What::lossy) ? "These files are MP3 or a similar kind that has lost quality, and this program never uses them. Please download or export the stems as WAV." : "Nothing in there can be used. Drop WAV or FLAC stems, note files (.mid), a song file, or a ZIP or folder that holds them.");
    return d;
}

bool expect(Delivery& d, const Song& s) {
    if (!d.whole.empty() || !s.hasStems() || (s.hasOriginal && s.originalIsWhole) || d.count(What::whole)) return false; std::vector<Delivery::Item*> all, named; for (auto& i : d.items) if (i.known.what == What::stem || i.known.what == What::band) { all.push_back(&i); if (sameTitle(textFrom(pathFrom(nameOf(i)).stem()), s.title)) named.push_back(&i); }
    if (named.empty() && all.size() == 1 && !all[0]->known.sure) named = all; if (named.size() != 1) return false; named[0]->known.what = What::whole; named[0]->known.name = "Original mix"; return true;
}

Opened importSong(const Library& lib, const Delivery& d, const std::string& title, const Say& say, BuildControl* control) {
    if (!d.whole.empty()) return lib.add({ title, d.whole, {}, {} }, say);
    Opened o; o.song.title = !title.empty() ? title : !d.title.empty() ? d.title : "New song"; o.folder = lib.newFolder(o.song.title);
    try { bring(o.folder, o.song, d, true, o.messages, say, control, lib.voiceWords()); lib.save(o.folder, o.song); } catch (...) { std::error_code e; fs::remove_all(o.folder, e); throw; }        // only the folder made a moment ago
    return o;
}

Added importInto(const fs::path& folder, const Song& s, const Delivery& d, const Say& say, BuildControl* control) { Added a { s, {} }; bring(folder, a.song, d, false, a.messages, say, control, {}); return a; }

Added importVersion(const fs::path& folder, const Song& s, int part, const fs::path& file, BuildControl* control) {
    Added a { s, {} }; Part* p = a.song.find(part); if (!p) throw FileError("That part is no longer there."); std::error_code e; Delivery::Item i { textFrom(file.filename()), file, false, {}, (uint64_t) fs::file_size(file, e), {} };
    auto v = bringIn(folder, a.song, { &i }, a.messages, {}, control); if (!v[0].trouble.empty()) throw FileError(v[0].trouble); Source q = v[0].source; if (!addVersion(*p, q, textFrom(file.stem()))) throw FileError("That recording is already one of this part\xe2\x80\x99s versions.");
    p->chosen = (int) p->sources.size() - 1; p->picks.clear(); return a;
}

Added addLeftOut(const fs::path& folder, const Song& s, Studio& studio, BuildControl* control) {
    if (!s.hasOriginal || !s.originalIsWhole) throw FileError("This needs the original mix.");
    const Listening missing { .missing = true }; MixPlan plan; plan.rate = s.soundRate(); plan.seconds = s.seconds; plan.compressors = false; plan.tail = 0;
    const auto get = [&](const AudioRecipe& r) { auto a = studio.waitFor(r, control); if (!a.audio) throw FileError(a.trouble); return a.audio; };
    { Take t; t.audio = get(recipeOfOriginal(s, folder)); t.shift = s.original.shift; plan.parts.push_back({ { t }, {} }); }
    for (auto& p : s.parts) if (countsAsStem(p)) { const Part q = asStem(p); std::map<int, Audio> ready; for (int k : q.used()) ready[k] = get(recipeOf(s, q, k, folder)); plan.parts.push_back({ takesFor(s, q, [&](int k) { return ready[k]; }), stripFor(s, q, missing) }); }
    const Rendered r = renderMix(plan, -1, control); const auto frames = (int64_t) r.left.size(); const fs::path into = folder / "Originals"; std::error_code e; std::string name = "What the stems leave out.wav"; for (int i = 2; fs::exists(into / pathFrom(name), e); i++) name = "What the stems leave out " + std::to_string(i) + ".wav";
    const fs::path to = into / pathFrom(name), half = into / "arriving left out.new"; { std::ofstream f(half, std::ios::binary | std::ios::trunc); WavWriter w([&](const uint8_t* d, size_t n) { f.write((const char*) d, (std::streamsize) n); }, plan.rate.perSecond, Depth::bits32, frames); w.write(r.left.data(), r.right.data(), (int) frames); w.close(); f.close(); if (!f) { fs::remove(half, e); throw FileError("There is not enough free space for this."); } }
    fs::rename(half, to, e); if (e) throw FileError("The recording could not be put into the project.");
    Added a { s, {} }; Part p; p.id = a.song.newId(); p.name = "Left out"; p.role = Role::other; p.label = "What the original mix has and the other stems have not"; auto& q = p.source(); q.kind = Source::Kind::recording; q.file = name; q.fingerprint = fingerprint(to); q.ownLevel = true; const double loud = loudness(r.left.data(), r.right.data(), (int) frames, plan.rate); q.measured = loud > -69; q.loudness = q.measured ? roundHalfUp(loud * 10) / 10 : 0;
    a.song.parts.push_back(std::move(p)); return a;
}

} // namespace wb
