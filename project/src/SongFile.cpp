#include "SongFile.h"

namespace wb {
namespace {

std::vector<Note> readNotes(const Json& list) {
    std::vector<Note> v; v.reserve(list.list().size());
    for (auto& n : list.list()) {
        if (!n.isList() || n.list().size() < 4 || !n[0].isNumber() || !n[2].isNumber()) throw FileError("That song file is damaged: one of its notes cannot be read.");
        Note q { std::max(0., n[0].number()), std::max(.01, n[1].number(.5)), clampTo(n[2].number(), 0, 127), clampTo(n[3].number(95), 1, 127), n.list().size() > 4 ? n[4].text() : "", 0 };
        v.push_back(std::move(q));
    }
    return v;
}
Json writeNotes(const Notes& notes) {
    Json l = Json::makeList();
    for (auto& n : *notes) { Json q = Json::makeList({ Json(n.start), Json(n.length), Json(n.pitch), Json(n.strength) }); if (!n.word.empty()) q.add(Json(n.word)); l.add(std::move(q)); }
    return l;
}
double within(const Json& j, double otherwise, double lo, double hi) { const double v = j.number(otherwise); return std::isfinite(v) ? clampTo(v, lo, hi) : otherwise; }

// "songs/my-voices.flac" and "my-voices.flac" both mean the recording that will be supplied as "my-voices.wav"
std::string wavName(std::string ref) {
    const size_t slash = ref.find_last_of("/\\"); if (slash != std::string::npos) ref = ref.substr(slash + 1);
    const size_t dot = ref.rfind('.'); if (dot != std::string::npos && ref.size() - dot <= 6) ref.resize(dot);
    return ref + ".wav";
}
void checkSpeed(const Song& s) { if (!(s.bpm >= 10 && s.bpm <= 1000)) throw FileError("That song file has a speed the program cannot use."); if (!(s.seconds >= 0 && s.seconds < 86400)) throw FileError("That song file has a length the program cannot use."); }

} // namespace

bool looksLikeOldSong(const Json& j) { return j["tracks"].isList() && j["bpm"].truthy(); }

OldSong readOldSong(const Json& j) {
    if (!looksLikeOldSong(j)) throw FileError("That song file isn\xe2\x80\x99t one of ours.");
    OldSong o; Song& s = o.song; s.title = j["title"].text(); s.bpm = j["bpm"].number(120);
    for (auto& q : j["sections"].list()) if (q.isList() && q.list().size() > 1) s.sections.push_back({ (int) std::max(0., q[0].number()), q[1].text() });
    const auto need = [&](const std::string& name) { if (std::find(o.needs.begin(), o.needs.end(), name) == o.needs.end()) o.needs.push_back(name); return name; };
    for (auto& t : j["tracks"].list()) {
        Part p; p.id = s.newId(); p.name = t["name"].text("Part " + std::to_string(p.id)); const bool recorded = t["audio"].isText();
        if (!recorded && !t["notes"].isList()) continue;
        if (!roleFrom(t["role"].text(), p.role)) p.role = recorded ? Role::voice : Role::synth;
        p.volume = within(t["vol"], 0, -60, 24); p.pump = within(t["pump"], 0, 0, 40); p.space = within(t["space"], 0, 0, 1); p.tone = within(t["bright"], 0, -1, 1); p.muted = t["mute"].truthy();
        if (recorded) {
            auto& r = p.source(); r.kind = Source::Kind::recording; const std::string ref = t["audio"].text();
            // recordings the browser kept have no name of their own
            r.file = need(ref.rfind("kept:", 0) == 0 ? cleanName(p.name) + ".wav" : wavName(ref));
            if (t["lufs"].isNumber()) { r.loudness = t["lufs"].number(); r.measured = true; }
        } else { p.source().sound = recipeFor(t["sound"].text()).id; p.notes = makeNotes(readNotes(t["notes"])); }
        s.parts.push_back(std::move(p));
    }
    if (j["original"].isText() && !j["original"].text().empty()) { s.hasOriginal = true; s.original.kind = Source::Kind::recording; const std::string ref = j["original"].text(); s.original.file = need(ref.rfind("kept:", 0) == 0 ? "Original band.wav" : wavName(ref)); }
    if (j["workbench"].isObject()) { s.matchOriginal = j["workbench"]["matchOriginal"].truthy(); if (j["workbench"]["synthPlacement"].text() == "original") s.placement = Placement::original; }
    s.seconds = j["seconds"].isNumber() ? j["seconds"].number() : std::ceil(s.notesEnd() + 2);
    checkSpeed(s);
    return o;
}

Json writeOldSong(const Song& s, const std::string& id) {
    Json j = Json::makeObject(); j.set("id", id).set("title", s.title).set("bpm", s.bpm).set("seconds", s.seconds);
    if (s.hasOriginal) j.set("original", s.original.file);
    Json more = Json::makeObject(); more.set("matchOriginal", s.matchOriginal).set("synthPlacement", s.placement == Placement::balanced ? "balanced" : "original"); j.set("workbench", more);      // the web page ignores this
    Json secs = Json::makeList(); for (auto& q : s.sections) secs.add(Json::makeList({ Json(q.bar), Json(q.name) })); j.set("sections", secs);
    Json tracks = Json::makeList();
    for (auto& p : s.parts) {
        Json t = Json::makeObject(); t.set("name", p.name).set("role", startFor(p.role).id);
        if (p.isRecording()) { t.set("audio", p.source().file); if (p.source().measured) t.set("lufs", p.source().loudness); } else t.set("sound", p.source().sound);
        t.set("vol", p.volume); if (p.muted) t.set("mute", true);
        t.set("pump", p.pump).set("space", p.space).set("bright", p.tone); if (p.notes) t.set("notes", writeNotes(p.notes));
        tracks.add(std::move(t));
    }
    j.set("tracks", tracks); return j;
}

static Json writeSource(const Source& s) {
    Json j = Json::makeObject();
    if (s.kind == Source::Kind::sound) { j.set("type", "built-in sound").set("sound", s.sound); return j; }
    j.set("type", "recording").set("file", s.file).set("fingerprint", s.fingerprint); if (s.measured) j.set("loudness", s.loudness);
    return j;
}
static Source readSource(const Json& j) {
    Source s; if (j["type"].text() == "built-in sound") { s.sound = j["sound"].text(); return s; }
    if (j["type"].text() != "recording") throw FileError("This project uses a kind of sound this version of the program does not know.");
    s.kind = Source::Kind::recording; s.file = j["file"].text(); s.fingerprint = j["fingerprint"].text(); s.measured = j["loudness"].isNumber(); s.loudness = j["loudness"].number();
    if (s.file.find_first_of("/\\:") != std::string::npos) throw FileError("This project points to a recording outside its own folder.");
    return s;
}

Json writeProject(const Song& s) {
    Json j = Json::makeObject(); j.set("program", "Song Workbench").set("version", kProjectVersion).set("title", s.title); if (!s.builtIn.empty()) j.set("builtIn", s.builtIn);
    j.set("sampleRate", s.rate > 0 ? Json(s.rate) : Json());
    Json speed = Json::makeObject(); speed.set("bar", 1).set("beatsPerMinute", s.bpm).set("beatsPerBar", 4); j.set("speed", Json::makeList({ speed }));       // a list, ready for songs that change speed
    j.set("seconds", s.seconds); j.set("synthPlacement", s.placement == Placement::balanced ? "balanced" : "original");
    Json secs = Json::makeList(); for (auto& q : s.sections) { Json x = Json::makeObject(); x.set("bar", q.bar + 1).set("name", q.name); secs.add(std::move(x)); } j.set("sections", secs);
    if (s.hasOriginal) { Json x = writeSource(s.original); x.set("matchLoudness", s.matchOriginal); j.set("originalBand", x); }
    Json parts = Json::makeList();
    for (auto& p : s.parts) {
        Json t = Json::makeObject(); t.set("id", p.id).set("name", p.name).set("role", startFor(p.role).id).set("volume", p.volume).set("tone", p.tone).set("space", p.space).set("pump", p.pump).set("muted", p.muted);
        Json sources = Json::makeList(); for (auto& q : p.sources) sources.add(writeSource(q)); t.set("playing", p.chosen + 1).set("sources", sources);
        if (p.notes) t.set("notes", writeNotes(p.notes));
        parts.add(std::move(t));
    }
    j.set("parts", parts); return j;
}

Song readProject(const Json& j) {
    if (j["program"].text() != "Song Workbench" || !j["parts"].isList()) throw FileError("This is not a Song Workbench project.");
    if (j["version"].number() > kProjectVersion) throw FileError("This project was made by a newer version of the program. Please update the program to open it.");
    Song s; s.title = j["title"].text(); s.builtIn = j["builtIn"].text(); s.rate = j["sampleRate"].number(); s.bpm = j["speed"][0]["beatsPerMinute"].number(120); s.seconds = j["seconds"].number();
    s.placement = j["synthPlacement"].text() == "original" ? Placement::original : Placement::balanced;
    for (auto& q : j["sections"].list()) s.sections.push_back({ std::max(0, (int) q["bar"].number(1) - 1), q["name"].text() });
    if (j["originalBand"].isObject()) { s.hasOriginal = true; s.original = readSource(j["originalBand"]); s.matchOriginal = !j["originalBand"].has("matchLoudness") || j["originalBand"]["matchLoudness"].truthy(); }
    for (auto& t : j["parts"].list()) {
        Part p; p.id = (int) t["id"].number(); if (p.id <= 0 || s.find(p.id)) p.id = s.newId(); p.name = t["name"].text(); if (!roleFrom(t["role"].text(), p.role)) p.role = Role::synth;
        p.volume = within(t["volume"], 0, -60, 24); p.tone = within(t["tone"], 0, -1, 1); p.space = within(t["space"], 0, 0, 1); p.pump = within(t["pump"], 0, 0, 40); p.muted = t["muted"].truthy();
        p.sources.clear(); for (auto& q : t["sources"].list()) p.sources.push_back(readSource(q)); if (p.sources.empty()) throw FileError("This project is damaged: one part has no sound.");
        p.chosen = (int) clampTo(t["playing"].number(1) - 1, 0, (double) p.sources.size() - 1);
        if (t["notes"].isList()) p.notes = makeNotes(readNotes(t["notes"])); else if (!p.isRecording()) p.notes = makeNotes({});
        s.parts.push_back(std::move(p));
    }
    checkSpeed(s); return s;
}

} // namespace wb
