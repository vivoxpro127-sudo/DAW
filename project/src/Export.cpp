#include "Export.h"
#include "Zip.h"

#include <future>
#include <set>

namespace wb {
namespace {

// A ZIP and a folder are written in the same way.
struct Target {
    std::unique_ptr<ZipWriter> zip; std::ofstream file; fs::path root;
    void begin(const std::string& name, uint64_t size) {
        if (zip) { zip->begin(name, size); return; }
        const fs::path p = root / pathFrom(name); std::error_code e; fs::create_directories(p.parent_path(), e); file = std::ofstream(p, std::ios::binary | std::ios::trunc); if (!file) throw FileError("A file could not be created. The folder may be full or protected.");
    }
    void write(const void* d, size_t n) { if (zip) { zip->write(d, n); return; } file.write((const char*) d, (std::streamsize) n); if (!file) throw FileError("The disk is full, or stopped responding."); }
    void end() { if (zip) { zip->end(); return; } file.close(); if (!file) throw FileError("The disk is full, or stopped responding."); }
};
std::string oneDecimal(double v) { char b[32]; std::snprintf(b, sizeof b, "%.1f", v); return b; }
}

SaveReport saveFiles(const Song& song, const fs::path& folder, Studio& studio, const SaveChoices& c, const fs::path& to, const std::function<void(const std::string&)>& tell, BuildControl* control) {
    const auto say = [&](const std::string& s) { if (tell) tell(s); };
    const auto check = [&] { if (control && control->cancelled) throw BuildCancelled(); };
    if (!c.mix && !c.parts && !c.notes && !c.song) throw FileError("Tick at least one thing to save.");
    SaveReport report; const std::string name = cleanName(song.title + (c.to >= 0 && !c.stretch.empty() ? " " + c.stretch : "")); const Rate rate = song.soundRate();

    MixPlan plan; plan.rate = rate; plan.seconds = song.seconds; std::vector<const Part*> parts;
    if (c.mix || c.parts) {
        say("Finishing the sounds\xe2\x80\xa6");
        plan.pump = std::make_shared<Pump>(pumpNotes(song), song.bpm(), rate); plan.compressors = song.compressors; plan.volume = song.volume;
        if (c.to >= 0) { plan.from = (int64_t) roundHalfUp(c.from * rate.perSecond); plan.to = (int64_t) roundHalfUp(std::min(c.to, song.seconds) * rate.perSecond); if (plan.to <= plan.from) throw FileError("There is nothing between the start and the end you chose."); }
        for (auto& p : song.parts) if (!p.muted && !song.insteadOf(p)) {
            std::map<int, Audio> ready; std::string trouble;
            for (int k : p.used()) { const auto s = studio.waitFor(recipeOf(song, p, k, folder), control); if (!s.audio) trouble = s.trouble; if (!s.note.empty()) report.warnings.push_back(p.name + ": " + s.note); ready[k] = s.audio; }
            if (!trouble.empty()) { report.warnings.push_back("\xe2\x80\x9c" + p.name + "\xe2\x80\x9d is not in the saved files. " + trouble); continue; }
            plan.parts.push_back({ takesFor(song, p, [&](int k) { return ready[k]; }), withEcho(song, plainStrip(p, true), p) }); parts.push_back(&p);
        }
        // nothing rings on after the end of untouched stems, so the saved song is exactly as long as they are
        if (!song.compressors && std::none_of(parts.begin(), parts.end(), [](auto* p) { return p->space > 0; })) plan.tail = 0;
        if (parts.empty()) report.warnings.push_back("Every part is muted, so there was no sound to save.");
    }

    // everything goes to a temporary place first, so a failed save never leaves half a file or damages an old one
    fs::path final = to, half; std::error_code e; Target out;
    if (c.zip) { if (lower(textFrom(final.extension())) != ".zip") final += ".zip"; half = final; half += ".part"; out.zip = std::make_unique<ZipWriter>(half); }
    else { final = to / pathFrom(name); for (int i = 2; fs::exists(final, e); i++) final = to / pathFrom(name + " " + std::to_string(i)); half = final; half += ".part"; fs::remove_all(half, e); if (!fs::create_directories(half, e)) throw FileError("The folder could not be created. It may be full or protected."); out.root = half; }
    const auto path = [&](const std::string& s) { return c.zip ? name + "/" + s : s; };
    const auto wav = [&](const std::string& n, const Rendered& r) {
        const auto frames = (int64_t) r.left.size(); out.begin(path(n), WavWriter::fileSize(c.depth, frames));
        WavWriter w([&](const uint8_t* d, size_t size) { out.write(d, size); }, rate.perSecond, c.depth, frames); if (WavWriter::fits(c.depth, r.left.data(), r.left.size()) && WavWriter::fits(c.depth, r.right.data(), r.right.size())) w.saveExactly();
        for (int64_t at = 0; at < frames; at += 65536) { check(); w.write(r.left.data() + at, r.right.data() + at, (int) std::min<int64_t>(65536, frames - at)); } w.close(); out.end();
    };
    try {
        if (c.mix && !parts.empty()) {
            say("Mixing the song\xe2\x80\xa6"); Rendered r = renderMix(plan, -1, control); if (c.finish) finalLevel(r.left, r.right, rate, kFinishedLoudness);
            else if (r.peak > 1 && c.depth != Depth::bits32) { const double over = 20 * std::log10(r.peak); report.warnings.push_back("The song is " + oneDecimal(std::max(.1, over)) + " dB too loud for this kind of file, so its loudest moments are cut off. Turn the whole song down by " + oneDecimal(std::ceil(over * 2) / 2) + " dB, or save as 32-bit."); }
            check(); wav(name + ".wav", r);
        }
        if (c.parts) {
            // without the compressors the parts add up to the saved song exactly, so they get its volume too
            if (!song.compressors) for (auto& p : plan.parts) p.settings.volume += song.volume;
            std::set<std::string> used; const size_t side = (size_t) std::clamp((int) std::thread::hardware_concurrency() - 1, 1, 3);
            for (size_t i = 0; i < parts.size(); i += side) {
                std::vector<std::future<Rendered>> work; const size_t end = std::min(parts.size(), i + side);
                for (size_t k = i; k < end; k++) work.push_back(std::async(std::launch::async, [&plan, control, k] { return renderMix(plan, (int) k, control); }));
                for (size_t k = i; k < end; k++) {
                    const Part& p = *parts[k]; say("Saving " + p.name + "\xe2\x80\xa6"); const Rendered r = work[k - i].get(); check();
                    std::string file = cleanName(p.name); for (int n = 2; !used.insert(lower(file)).second; n++) file = cleanName(p.name) + " " + std::to_string(n);
                    if (r.peak > 1 && c.depth != Depth::bits32) { const double over = 20 * std::log10(r.peak); report.warnings.push_back("\xe2\x80\x9c" + p.name + "\xe2\x80\x9d on its own is " + oneDecimal(std::max(.1, over)) + " dB too loud for this kind of file, so its loudest moments are cut off. Turn it down by " + oneDecimal(std::ceil(over * 2) / 2) + " dB, or save as 32-bit. The finished song is not affected."); }
                    wav("Parts/" + file + ".wav", r);
                }
            }
        }
        const auto add = [&](const std::string& n, const void* d, size_t size) { out.begin(path(n), size); out.write(d, size); out.end(); };
        Song part = song; if (c.to >= 0) { part = song.cut(c.from, c.to); if (!c.stretch.empty()) part.title += " " + c.stretch; }
        if (c.notes) { const auto m = writeNoteFile(part); add(name + ".mid", m.data(), m.size()); }
        if (c.song) { const std::string j = writeOldSong(part, part.builtIn.empty() ? "song" : part.builtIn).write(); add(name + " song file.json", j.data(), j.size()); }
        { const std::string t = sourceReport(song, c, report.warnings); add("About these files.txt", t.data(), t.size()); }
        say("Packing\xe2\x80\xa6"); if (out.zip) { out.zip->finish(); out.zip.reset(); }
        fs::rename(half, final, e); if (e) throw FileError("The file could not be put in place. It may be open in another program.");
    } catch (...) { out.zip.reset(); out.file.close(); fs::remove_all(half, e); throw; }
    report.where = final; return report;
}

std::string sourceReport(const Song& song, const SaveChoices& c, const std::vector<std::string>& warnings) {
    std::string t; const auto line = [&](const std::string& s) { t += s + "\r\n"; }; const auto clock = [](double s) { char b[32]; std::snprintf(b, sizeof b, "%d:%05.2f", (int) s / 60, s - 60 * ((int) s / 60)); return std::string(b); };
    const auto dB = [](double v) { return (v > 0 ? "+" : "") + oneDecimal(v) + " dB"; }; const double rate = song.soundRate().perSecond;
    const auto speed = [](double v) { char b[32]; std::snprintf(b, sizeof b, std::abs(v - std::round(v)) < .005 ? "%.0f" : "%.2f", v); return std::string(b); };
    line(song.title); line(std::string(song.title.empty() ? 0 : 40, '-')); line("Made with Song Workbench. The same song always gives the same files."); line("");
    line("Samples a second: " + thousands(rate) + ", never changed"); line("Sound files: WAV, " + std::string(c.depth == Depth::bits16 ? "16-bit" : c.depth == Depth::bits24 ? "24-bit" : "32-bit floating point"));
    if (c.to >= 0) line("Stretch: " + c.stretch + ", from " + clock(c.from) + " to " + clock(std::min(c.to, song.seconds)));
    const auto& f = song.timing.at(0); line("Speed: " + std::string(song.timing.steady() ? "" : "changes, on average ") + speed(song.timing.steady() ? song.timing.feltSpeed() : song.bpm()) + " beats a minute, " + std::to_string(f.beats) + "/" + std::to_string(f.unit) + (song.guessedSpeed ? " (worked out from the sound, not confirmed)" : ""));
    if (song.key.known()) line("Key: " + song.key.name() + (song.guessedKey ? " (worked out from the sound, not confirmed)" : ""));
    line("Whole song: " + std::string(song.compressors ? "with" : "without") + " the whole-song compressors, volume " + dB(song.volume)); if (c.mix) line("Final loudness step: " + std::string(c.finish ? "yes, to " + oneDecimal(kFinishedLoudness) + " LUFS with peaks below -1 dB" : "no, saved exactly as it plays"));
    line(""); line("Parts and where their sound comes from"); line("");
    const auto source = [&](const Source& q) {
        std::string s = q.kind == Source::Kind::recording ? (q.ownLevel ? "stem" : "recording") + std::string(" \"") + q.file + "\"" : q.sound == kOwnKit ? std::string("sounds cut out of the stem, each played whole and at its own pitch") : q.sound == kOwnTone ? std::string("instrument worked out from the stem") : "built-in sound \"" + std::string(recipeFor(q.sound).name) + "\", made by the program";
        if (q.kind == Source::Kind::recording && !q.ownLevel && q.measured) s += ", its loudness matched by " + dB(q.match()); if (q.shift) s += ", moved " + thousands((double) std::abs(q.shift)) + " samples " + (q.shift > 0 ? "later" : "earlier"); return s;
    };
    for (auto& p : song.parts) {
        line(p.name + (p.muted ? " (muted, so not in the files)" : song.insteadOf(p) ? " (not in the files, because \xe2\x80\x9c" + song.insteadOf(p)->name + "\xe2\x80\x9d plays instead)" : std::string())); line("    " + source(p.source()));
        for (auto& k : p.picks) line("    from bar " + std::to_string(k.bar + 1) + ": " + source(p.sources[(size_t) k.source]));
        std::string s = "    volume " + dB(p.volume); if (p.position != 0) s += ", " + std::to_string((int) std::lround(std::abs(p.position) * 100)) + "% " + (p.position < 0 ? "left" : "right"); if (p.tone != 0) s += ", tone " + dB(p.tone * 10); if (p.space > 0) s += ", space " + std::to_string((int) std::lround(p.space * 100)) + "%"; if (p.pump > 0) s += ", pump " + dB(p.pump); line(s);
    }
    std::vector<std::pair<std::string, std::string>> files; const auto add = [&](const Source& q) { if (q.kind == Source::Kind::recording && std::none_of(files.begin(), files.end(), [&](auto& x) { return x.first == q.file; })) files.push_back({ q.file, q.fingerprint }); };
    for (auto& p : song.parts) if (!p.muted && !song.insteadOf(p)) for (int k : p.used()) add(p.sources[(size_t) k]);
    if (!files.empty()) { line(""); line("Fingerprints of the recordings (SHA-256), as proof of exactly which files were used"); line(""); for (auto& [n, x] : files) line("    " + n + "  " + x); }
    if (!warnings.empty()) { line(""); line("Please note"); line(""); for (auto& w : warnings) line("    " + w); }
    return t;
}

void packProject(const Song& song, const fs::path& folder, const fs::path& to, BuildControl* control) {
    fs::path final = to; if (lower(textFrom(final.extension())) != ".zip") final += ".zip"; fs::path half = final; half += ".part"; std::error_code e;
    std::set<std::string> files; const auto need = [&](const Source& q) { if (q.kind == Source::Kind::recording && !q.fingerprint.empty()) files.insert(q.file); };
    for (auto& p : song.parts) for (auto& q : p.sources) need(q); if (song.hasOriginal) need(song.original); std::set<std::string> all; for (auto& f : files) all.insert("Originals/" + f);
    for (auto& p : song.parts) if (!p.ownKit.empty()) for (auto i = fs::directory_iterator(folder / "Instruments" / pathFrom(p.ownKit), e); i != fs::directory_iterator(); i.increment(e)) if (i->is_regular_file()) all.insert("Instruments/" + p.ownKit + "/" + textFrom(i->path().filename()));
    try {
        ZipWriter zip(half); const std::string name = cleanName(song.title); zip.add(name + "/project.json", writeProject(song).write(1)); size_t done = 0; std::vector<char> room(1 << 20);
        for (auto& f : all) {
            const fs::path p = folder / pathFrom(f); std::ifstream in(p, std::ios::binary); if (!in) throw FileError("\xe2\x80\x9c" + f + "\xe2\x80\x9d is missing from the project, so it was not packed.");
            const auto size = (uint64_t) fs::file_size(p); zip.begin(name + "/" + f, size); uint64_t left = size;
            while (left) { if (control && control->cancelled) throw BuildCancelled(); const auto n = (std::streamsize) std::min<uint64_t>(left, room.size()); in.read(room.data(), n); if (in.gcount() != n) throw FileError("\xe2\x80\x9c" + f + "\xe2\x80\x9d could not be read."); zip.write(room.data(), (size_t) n); left -= (uint64_t) n; }
            zip.end(); done++; if (control) control->percent = (int) (100 * done / all.size());
        }
        zip.finish();
    } catch (...) { fs::remove(half, e); throw; }
    fs::rename(half, final, e); if (e) { std::error_code x; fs::remove(half, x); throw FileError("The file could not be put in place. It may be open in another program."); }
}

} // namespace wb
