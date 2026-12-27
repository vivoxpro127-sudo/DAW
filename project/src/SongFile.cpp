#include "SongFile.h"

namespace wb {
namespace {

std::vector<Note> readNotes(const Json& list) {
    std::vector<Note> v; v.reserve(list.list().size());
    for (auto& n : list.list()) {
        if (!n.isList() || n.list().size() < 4 || !n[0].isNumber() || !n[2].isNumber()) throw FileError("That song file is damaged: one of its notes cannot be read.");
        Note q { std::isfinite(n[0].number()) ? n[0].number() : 0, std::max(.01, n[1].number(.5)), clampTo(n[2].number(), 0, 127), clampTo(n[3].number(95), 1, 127), n.list().size() > 4 ? n[4].text() : "", 0, n.list().size() > 5 ? (int) clampTo(n[5].number(1) - 1, 0, 1000) : 0 };
        v.push_back(std::move(q));
    }
    return v;
}
Json writeNotes(const Notes& notes) {
    Json l = Json::makeList();
    for (auto& n : *notes) { Json q = Json::makeList({ Json(n.start), Json(n.length), Json(n.pitch), Json(n.strength) }); if (!n.word.empty() || n.take) q.add(Json(n.word)); if (n.take) q.add(Json(n.take + 1)); l.add(std::move(q)); }
    return l;
}
double within(const Json& j, double otherwise, double lo, double hi) { const double v = j.number(otherwise); return std::isfinite(v) ? clampTo(v, lo, hi) : otherwise; }

// "songs/my-voices.flac" and "my-voices.flac" both mean the recording that will be supplied as "my-voices.wav"
std::string wavName(std::string ref) {
    const size_t slash = ref.find_last_of("/\\"); if (slash != std::string::npos) ref = ref.substr(slash + 1);
    const size_t dot = ref.rfind('.'); if (dot != std::string::npos && ref.size() - dot <= 6) ref.resize(dot);
    return ref + ".wav";
}
void checkSpeed(const Song& s) { if (!std::all_of(s.timing.changes().begin(), s.timing.changes().end(), [](auto& t) { return t.bpm >= 5 && t.bpm <= 2000 && t.beats <= 32 && (t.unit == 2 || t.unit == 4 || t.unit == 8 || t.unit == 16); })) throw FileError("That song file has a speed the program cannot use."); if (!(s.seconds >= 0 && s.seconds < 86400)) throw FileError("That song file has a length the program cannot use."); }

} // namespace

bool looksLikeOldSong(const Json& j) { return j["tracks"].isList() && j["bpm"].truthy(); }

// This program's own song files also hold everything the web page's format cannot: nudges, drifting speed, versions, colours.
// If the web page has changed the song since, its own fields count, and not these.
static bool readWhole(const Json& j, OldSong& o) {
    const Json& inside = j["workbench"]["project"]; if (!inside.isObject()) return false; Song s; try { s = readProject(inside); } catch (const std::exception&) { return false; }
    const Json now = Json::parse(writeOldSong(s, "").write()); for (const char* k : { "title", "bpm", "seconds", "original", "sections", "tracks" }) if (now[k].write() != j[k].write()) return false;
    const auto need = [&](Source& q) { if (q.kind != Source::Kind::recording) return; q.fingerprint.clear(); if (std::find(o.needs.begin(), o.needs.end(), q.file) == o.needs.end()) o.needs.push_back(q.file); };
    for (auto& p : s.parts) for (auto& q : p.sources) need(q); if (s.hasOriginal) need(s.original); s.builtIn.clear(); o.song = std::move(s); return true;
}

OldSong readOldSong(const Json& j) {
    if (!looksLikeOldSong(j)) throw FileError("That song file isn\xe2\x80\x99t one of ours."); if (OldSong whole; readWhole(j, whole)) return whole;
    OldSong o; Song& s = o.song; s.title = j["title"].text(); s.timing = Timing(j["bpm"].number(120));
    for (auto& q : j["sections"].list()) if (q.isList() && q.list().size() > 1) s.sections.push_back({ (int) std::max(0., q[0].number()), q[1].text() });
    const auto need = [&](const std::string& name) { if (std::find(o.needs.begin(), o.needs.end(), name) == o.needs.end()) o.needs.push_back(name); return name; };
    for (auto& t : j["tracks"].list()) {
        Part p; p.id = s.newId(); p.name = t["name"].text("Part " + std::to_string(p.id)); const bool recorded = t["audio"].isText();
        if (!recorded && !t["notes"].isList()) continue;
        if (!roleFrom(t["role"].text(), p.role)) p.role = recorded ? Role::voice : Role::synth;
        p.position = within(t["position"], 0, -1, 1); p.volume = within(t["vol"], 0, -60, 24); p.pump = within(t["pump"], 0, 0, 40); p.space = within(t["space"], 0, 0, 1); p.tone = within(t["bright"], 0, -1, 1); p.muted = t["mute"].truthy();
        if (recorded) {
            auto& r = p.source(); r.kind = Source::Kind::recording; const std::string ref = t["audio"].text();
            // recordings the browser kept have no name of their own
            r.file = need(ref.rfind("kept:", 0) == 0 ? cleanName(p.name) + ".wav" : wavName(ref));
            if (t["lufs"].isNumber()) { r.loudness = t["lufs"].number(); r.measured = true; }
        } else { p.source().sound = recipeFor(t["sound"].text()).id; auto notes = readNotes(t["notes"]); for (auto& n : notes) n.start = std::max(0., n.start); p.notes = makeNotes(std::move(notes)); }
        s.parts.push_back(std::move(p));
    }
    if (j["original"].isText() && !j["original"].text().empty()) { s.hasOriginal = true; s.original.kind = Source::Kind::recording; const std::string ref = j["original"].text(); s.original.file = need(ref.rfind("kept:", 0) == 0 ? "Original band.wav" : wavName(ref)); }
    if (j["workbench"].isObject()) { s.matchOriginal = j["workbench"]["matchOriginal"].truthy(); if (j["workbench"]["synthPlacement"].text() == "original") s.placement = Placement::original; }
    s.seconds = j["seconds"].isNumber() ? j["seconds"].number() : std::ceil(s.notesEnd() + 2);
    checkSpeed(s);
    return o;
}

Json writeOldSong(const Song& s, const std::string& id) {
    Json j = Json::makeObject(); j.set("id", id).set("title", s.title).set("bpm", s.bpm()).set("seconds", s.seconds);
    if (s.hasOriginal) j.set("original", s.original.file);
    Json more = Json::makeObject(); more.set("matchOriginal", s.matchOriginal).set("synthPlacement", s.placement == Placement::balanced ? "balanced" : "original").set("project", writeProject(s)); j.set("workbench", more);      // the web page ignores this
    Json secs = Json::makeList(); for (auto& q : s.sections) secs.add(Json::makeList({ Json(s.timing.plain() && s.timing.changes()[0].steps() == 16 ? q.bar : (int) roundHalfUp(s.timing.secondsOfBar(q.bar) / (240 / s.bpm()))), Json(q.name) })); j.set("sections", secs);      // the web page knows only steady songs with four beats in a bar
    Json tracks = Json::makeList();
    for (auto& p : s.parts) {
        Json t = Json::makeObject(); t.set("name", p.name).set("role", startFor(startFor(p.role).old).id);
        if (p.isRecording()) { t.set("audio", p.source().file); if (p.source().measured) t.set("lufs", p.source().loudness); } else t.set("sound", isOwn(p.source().sound) ? std::string(styles()[0].soundFor(p.role)) : p.source().sound);
        t.set("vol", p.volume + (p.source().ownLevel && p.source().measured ? p.source().loudness + 23 : 0)); if (p.position != 0) t.set("position", p.position); if (p.muted) t.set("mute", true);
        t.set("pump", p.pump).set("space", p.space).set("bright", p.tone); if (p.notes) t.set("notes", writeNotes(s.timing.plain() ? p.notes : makeNotes(s.evenNotes(*p.notes))));
        tracks.add(std::move(t));
    }
    j.set("tracks", tracks); return j;
}

static Json writeSource(const Source& s) {
    Json j = Json::makeObject();
    if (s.kind == Source::Kind::sound) j.set("type", "built-in sound").set("sound", s.sound); else j.set("type", "recording").set("file", s.file).set("fingerprint", s.fingerprint);
    if (s.measured) j.set("loudness", s.loudness); if (s.ownLevel) j.set("ownLevel", true); if (s.shift) j.set("shiftInSamples", (double) s.shift); if (!s.label.empty()) j.set("label", s.label);
    return j;
}
static Source readSource(const Json& j) {
    Source s; s.measured = j["loudness"].isNumber(); s.loudness = within(j["loudness"], 0, -200, 100); s.ownLevel = j["ownLevel"].truthy(); s.shift = (int64_t) within(j["shiftInSamples"], 0, -4e9, 4e9); s.label = j["label"].text();
    if (j["type"].text() == "built-in sound") { s.sound = j["sound"].text(); return s; }
    if (j["type"].text() != "recording") throw FileError("This project uses a kind of sound this version of the program does not know.");
    s.kind = Source::Kind::recording; s.file = j["file"].text(); s.fingerprint = j["fingerprint"].text();
    if (s.file.find_first_of("/\\:") != std::string::npos) throw FileError("This project points to a recording outside its own folder.");
    return s;
}

static const char* const toFindNames[] = { "speed", "key", "sections", "lining up", "notes" };
Json writeProject(const Song& s) {
    Json j = Json::makeObject(); j.set("program", "Song Workbench").set("version", kProjectVersion).set("title", s.title); if (!s.builtIn.empty()) j.set("builtIn", s.builtIn);
    j.set("sampleRate", s.rate > 0 ? Json(s.rate) : Json());
    Json speeds = Json::makeList(); for (auto& t : s.timing.changes()) { Json x = Json::makeObject(); x.set("bar", t.bar + 1).set("beatsPerMinute", t.bpm).set("beatsPerBar", t.beats).set("beatUnit", t.unit); speeds.add(std::move(x)); } j.set("speed", speeds);
    j.set("firstBarStartsAt", s.timing.start()); if (s.key.known()) j.set("key", s.key.name());
    Json guesses = Json::makeList(); if (s.guessedSpeed) guesses.add("speed"); if (s.guessedKey) guesses.add("key"); if (s.guessedSections) guesses.add("sections"); if (!guesses.list().empty()) j.set("guessed", guesses); if (s.toFind) { Json l = Json::makeList(); for (int i = 0; i < 5; i++) if (s.toFind >> i & 1) l.add(toFindNames[i]); j.set("stillToBeWorkedOut", l); }
    j.set("wholeSongCompressors", s.compressors).set("wholeSongVolume", s.volume).set("finalLoudness", s.finish);
    j.set("seconds", s.seconds); j.set("synthPlacement", s.placement == Placement::balanced ? "balanced" : "original");
    Json secs = Json::makeList(); for (auto& q : s.sections) { Json x = Json::makeObject(); x.set("bar", q.bar + 1).set("name", q.name); secs.add(std::move(x)); } j.set("sections", secs);
    if (s.hasOriginal) { Json x = writeSource(s.original); x.set("matchLoudness", s.matchOriginal); if (s.originalIsWhole) x.set("finishedMix", true); j.set("originalBand", x); } if (!s.originalLeftOut.empty()) j.set("whyNoOriginalMix", s.originalLeftOut);
    Json parts = Json::makeList();
    for (auto& p : s.parts) {
        Json t = Json::makeObject(); t.set("id", p.id).set("name", p.name).set("role", startFor(p.role).id).set("volume", p.volume).set("position", p.position).set("tone", p.tone).set("space", p.space).set("pump", p.pump).set("muted", p.muted);
        Json sources = Json::makeList(); for (auto& q : p.sources) sources.add(writeSource(q)); t.set("playing", p.chosen + 1).set("sources", sources); if (!p.label.empty()) t.set("label", p.label); if (p.spare) t.set("spare", true);
        if (p.colour) { char c[12]; std::snprintf(c, sizeof c, "#%06x", (unsigned) (p.colour & 0xffffff)); t.set("colour", c); }
        if (!p.picks.empty()) { Json l = Json::makeList(); for (auto& q : p.picks) { Json x = Json::makeObject(); x.set("bar", q.bar + 1).set("playing", q.source + 1); l.add(std::move(x)); } t.set("changes", l); }
        if (!(p.playing == Playing {})) { const auto& y = p.playing; Json x = Json::makeObject(); x.set("followsTheStem", y.follow).set("tuningInCents", y.tuning).set("attack", y.knobs.attack).set("fade", y.knobs.release).set("thickness", y.knobs.thick).set("brightness", y.knobs.bright).set("octave", y.knobs.octave); t.set("playingStyle", x); }
        if (!(p.effects == Effects {})) { const auto& y = p.effects; Json x = Json::makeObject(); x.set("drive", y.drive).set("bass", y.low).set("middle", y.mid).set("punch", y.punch).set("width", y.width).set("echo", y.echo).set("echoTimeInSteps", y.echoSteps); t.set("effects", x); }
        if (p.own) { Json x = Json::makeObject(), l = Json::makeList(); for (auto& o : p.own->level) { Json r = Json::makeList(); for (float v : o) r.add(Json(std::round(v * 10.) / 10)); l.add(std::move(r)); } Json y = Json::makeList(); for (float v : p.own->body) y.add(Json(std::round(v * 10.) / 10)); x.set("overtones", l).set("body", y).set("fade", p.own->release).set("copies", p.own->voices).set("detuneInCents", p.own->detune).set("width", p.own->width); t.set("ownInstrument", x); } if (!p.ownKit.empty()) t.set(p.kitSounds.empty() ? "ownDrumKit" : "ownSounds", p.ownKit);
        if (!p.kitSounds.empty()) { Json l = Json::makeList(); for (auto& k : p.kitSounds) { Json x = Json::makeObject(); x.set("key", k.key).set("take", k.take + 1).set("name", k.name).set("usualKey", k.as); if (!k.also.empty()) { Json m = Json::makeList(); for (int a : k.also) m.add(a); x.set("chordWith", m); } l.add(std::move(x)); } t.set("soundsByKey", l); } if (p.from) t.set("madeFromPart", p.from); if (p.band) t.set("holdsEverythingButTheVoices", true);
        if (p.notes) t.set("notes", writeNotes(p.notes));
        parts.add(std::move(t));
    }
    j.set("parts", parts); return j;
}

Song readProject(const Json& j) {
    if (j["program"].text() != "Song Workbench" || !j["parts"].isList()) throw FileError("This is not a Song Workbench project.");
    if (j["version"].number() > kProjectVersion) throw FileError("This project was made by a newer version of the program. Please update the program to open it.");
    Song s; s.title = j["title"].text(); s.builtIn = j["builtIn"].text(); s.rate = j["sampleRate"].number(); { std::vector<Tempo> c; for (auto& t : j["speed"].list()) c.push_back({ (int) within(t["bar"], 1, 1, 1e6) - 1, within(t["beatsPerMinute"], 120, 0, 1e6), (int) within(t["beatsPerBar"], 4, 0, 1000), (int) within(t["beatUnit"], 4, 0, 1000) }); s.timing = Timing(within(j["firstBarStartsAt"], 0, 0, 3600), std::move(c)); }
    keyFrom(j["key"].text(), s.key); for (auto& g : j["guessed"].list()) { if (g.text() == "speed") s.guessedSpeed = true; if (g.text() == "key") s.guessedKey = true; if (g.text() == "sections") s.guessedSections = true; } for (auto& g : j["stillToBeWorkedOut"].list()) for (int i = 0; i < 5; i++) if (g.text() == toFindNames[i]) s.toFind |= 1 << i;
    s.compressors = !j.has("wholeSongCompressors") || j["wholeSongCompressors"].truthy(); s.finish = !j.has("finalLoudness") || j["finalLoudness"].truthy(); s.volume = within(j["wholeSongVolume"], 0, -60, 24); s.seconds = j["seconds"].number();
    s.placement = j["synthPlacement"].text() == "original" ? Placement::original : Placement::balanced;
    for (auto& q : j["sections"].list()) s.sections.push_back({ std::max(0, (int) q["bar"].number(1) - 1), q["name"].text() });
    if (j["originalBand"].isObject()) { s.hasOriginal = true; s.original = readSource(j["originalBand"]); s.matchOriginal = !j["originalBand"].has("matchLoudness") || j["originalBand"]["matchLoudness"].truthy(); s.originalIsWhole = j["originalBand"]["finishedMix"].truthy(); } s.originalLeftOut = j["whyNoOriginalMix"].text();
    for (auto& t : j["parts"].list()) {
        Part p; p.id = (int) t["id"].number(); if (p.id <= 0 || s.find(p.id)) p.id = s.newId(); p.name = t["name"].text(); if (!roleFrom(t["role"].text(), p.role)) p.role = Role::synth;
        p.volume = within(t["volume"], 0, -60, 24); p.tone = within(t["tone"], 0, -1, 1); p.space = within(t["space"], 0, 0, 1); p.pump = within(t["pump"], 0, 0, 40); p.muted = t["muted"].truthy(); p.position = within(t["position"], 0, -1, 1); p.label = t["label"].text(); p.spare = t["spare"].truthy();
        if (const auto c = t["colour"].text(); c.size() == 7 && c[0] == '#' && c.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos) p.colour = 0xff000000u | (uint32_t) std::stoul(c.substr(1), nullptr, 16);
        if (const Json& x = t["playingStyle"]; x.isObject()) { auto& y = p.playing; y.follow = within(x["followsTheStem"], 0, 0, 1); y.tuning = within(x["tuningInCents"], 0, -100, 100); y.knobs = { within(x["attack"], 0, -1, 1), within(x["fade"], 0, -1, 1), within(x["thickness"], 0, -1, 1), within(x["brightness"], 0, -1, 1), std::round(within(x["octave"], 0, -4, 4)) }; }
        if (const Json& x = t["effects"]; x.isObject()) p.effects = { within(x["drive"], 0, 0, 1), within(x["bass"], 0, -1, 1), within(x["middle"], 0, -1, 1), within(x["punch"], 0, 0, 1), within(x["width"], 0, 0, 1), within(x["echo"], 0, 0, 1), within(x["echoTimeInSteps"], 3, .25, 32) };
        if (const Json& x = t["ownInstrument"]; x.isObject()) { OwnTone o; for (size_t i = 0; i < o.level.size() && i < x["overtones"].list().size(); i++) for (size_t m = 0; m < o.level[i].size() && m < x["overtones"].list()[i].list().size(); m++) o.level[i][m] = (float) within(x["overtones"].list()[i].list()[m], -90, -200, 60); for (size_t i = 0; i < o.body.size() && i < x["body"].list().size(); i++) o.body[i] = (float) within(x["body"].list()[i], 0, -100, 60); o.release = within(x["fade"], .08, .001, 20); o.voices = (int) within(x["copies"], 1, 1, 9); o.detune = within(x["detuneInCents"], 0, 0, 100); o.width = within(x["width"], 0, 0, 1); p.own = std::make_shared<const OwnTone>(o); }
        p.ownKit = t["ownDrumKit"].text(); if (p.ownKit.empty()) p.ownKit = t["ownSounds"].text(); for (auto& x : t["soundsByKey"].list()) { KitSound k { (int) within(x["key"], 60, 0, 127), (int) within(x["take"], 1, 1, 1000) - 1, (int) within(x["usualKey"], 60, 0, 127), x["name"].text(), {} }; for (auto& a : x["chordWith"].list()) k.also.push_back((int) within(a, 60, 0, 127)); p.kitSounds.push_back(std::move(k)); } p.from = (int) within(t["madeFromPart"], 0, 0, 1e6); p.band = t["holdsEverythingButTheVoices"].truthy(); if (p.ownKit.find_first_of("/\\:") != std::string::npos || p.ownKit == "..") throw FileError("This project points to drum sounds outside its own folder.");
        p.sources.clear(); for (auto& q : t["sources"].list()) p.sources.push_back(readSource(q)); if (p.sources.empty()) throw FileError("This project is damaged: one part has no sound.");
        p.chosen = (int) clampTo(t["playing"].number(1) - 1, 0, (double) p.sources.size() - 1);
        for (auto& q : t["changes"].list()) if (const int k = (int) within(q["playing"], 0, 0, 1000) - 1; k >= 0 && k < (int) p.sources.size()) p.picks.push_back({ (int) within(q["bar"], 1, 1, 1e6) - 1, k });
        std::stable_sort(p.picks.begin(), p.picks.end(), [](auto& a, auto& b) { return a.bar < b.bar; });
        if (t["notes"].isList()) p.notes = makeNotes(readNotes(t["notes"])); else if (!p.isRecording()) p.notes = makeNotes({});
        s.parts.push_back(std::move(p));
    }
    checkSpeed(s); return s;
}

} // namespace wb
