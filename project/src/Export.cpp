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
    SaveReport report; const std::string name = cleanName(song.title); const Rate rate = song.soundRate();

    MixPlan plan; plan.rate = rate; plan.seconds = song.seconds; std::vector<const Part*> parts;
    if (c.mix || c.parts) {
        say("Finishing the sounds\xe2\x80\xa6");
        plan.pump = std::make_shared<Pump>(pumpNotes(song), song.bpm, rate);
        for (auto& p : song.parts) if (!p.muted) {
            const auto s = studio.waitFor(recipeOf(song, p, folder), control);
            if (!s.audio) { report.warnings.push_back("\xe2\x80\x9c" + p.name + "\xe2\x80\x9d is not in the saved files. " + s.trouble); continue; }
            if (!s.note.empty()) report.warnings.push_back(p.name + ": " + s.note);
            plan.parts.push_back({ s.audio, plainStrip(p, true) }); parts.push_back(&p);
        }
        if (parts.empty()) report.warnings.push_back("Every part is muted, so there was no sound to save.");
    }

    // everything goes to a temporary place first, so a failed save never leaves half a file or damages an old one
    fs::path final = to, half; std::error_code e; Target out;
    if (c.zip) { if (lower(textFrom(final.extension())) != ".zip") final += ".zip"; half = final; half += ".part"; out.zip = std::make_unique<ZipWriter>(half); }
    else { final = to / pathFrom(name); for (int i = 2; fs::exists(final, e); i++) final = to / pathFrom(name + " " + std::to_string(i)); half = final; half += ".part"; fs::remove_all(half, e); if (!fs::create_directories(half, e)) throw FileError("The folder could not be created. It may be full or protected."); out.root = half; }
    const auto path = [&](const std::string& s) { return c.zip ? name + "/" + s : s; };
    const auto wav = [&](const std::string& n, const Rendered& r) {
        const auto frames = (int64_t) r.left.size(); out.begin(path(n), WavWriter::fileSize(c.depth, frames));
        WavWriter w([&](const uint8_t* d, size_t size) { out.write(d, size); }, rate.perSecond, c.depth, frames); w.write(r.left.data(), r.right.data(), (int) frames); w.close(); out.end();
    };
    try {
        if (c.mix && !parts.empty()) {
            say("Mixing the song\xe2\x80\xa6"); Rendered r = renderMix(plan, -1, control); finalLevel(r.left, r.right, rate, kFinishedLoudness); check(); wav(name + ".wav", r);
        }
        if (c.parts) {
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
        if (c.notes) { const auto m = writeNoteFile(song); add(name + ".mid", m.data(), m.size()); }
        if (c.song) { const std::string j = writeOldSong(song, song.builtIn.empty() ? "song" : song.builtIn).write(); add(name + " song file.json", j.data(), j.size()); }
        say("Packing\xe2\x80\xa6"); if (out.zip) { out.zip->finish(); out.zip.reset(); }
        fs::rename(half, final, e); if (e) throw FileError("The file could not be put in place. It may be open in another program.");
    } catch (...) { out.zip.reset(); out.file.close(); fs::remove_all(half, e); throw; }
    report.where = final; return report;
}

} // namespace wb
