#include "NoteFile.h"

#include <deque>
#include <limits>
#include <map>

namespace wb {
namespace {

struct Reader {
    const std::vector<uint8_t>& d; size_t at = 0;
    int byte() { return at < d.size() ? d[at++] : (at++, 0); }
    uint32_t number(int n) { uint32_t v = 0; while (n--) v = v << 8 | (uint32_t) byte(); return v; }
    uint32_t length() { uint32_t v = 0; for (int i = 0; i < 5; i++) { const int b = byte(); v = v << 7 | (uint32_t) (b & 127); if (!(b & 128)) break; } return v; }
};
struct Played { int64_t from, to; int pitch, strength, channel; std::string word; };
struct Raw { std::string name; std::map<int, int> instrument; std::vector<Played> notes; };

// Older files hold text in the Windows alphabet instead of UTF-8.
std::string readable(const std::string& s) {
    bool good = true;
    for (size_t i = 0; i < s.size() && good;) { const unsigned char c = (unsigned char) s[i]; const size_t n = c < 128 ? 1 : c >= 0xc2 && c < 0xe0 ? 2 : c >= 0xe0 && c < 0xf0 ? 3 : c >= 0xf0 && c < 0xf5 ? 4 : 0; if (!n || i + n > s.size()) good = false; for (size_t k = 1; k < n && good; k++) good = ((unsigned char) s[i + k] & 0xc0) == 0x80; i += std::max<size_t>(n, 1); }
    std::string o; for (char ch : s) { const unsigned char c = (unsigned char) ch; if (c == 0) continue; if (good || c < 128) o += ch; else { o += (char) (0xc0 | c >> 6); o += (char) (0x80 | (c & 63)); } }
    return o;
}
const char* const kLeadIn = "Bar 1 starts after a lead-in";       // written by this program, so that it recognises its own files
double fine(double v) { return roundHalfUp(v * 100000) / 100000; }

} // namespace

NoteFile readNoteFile(const std::vector<uint8_t>& data) {
    Reader r { data };
    if (data.size() < 14 || r.number(4) != 0x4d546864) throw FileError("That is not a MIDI file.");
    const uint32_t headerSize = r.number(4); r.number(2); const int count = (int) r.number(2); const int division = (int) r.number(2); r.at = 8 + headerSize;
    if (division & 0x8000) throw FileError("This MIDI file counts in film frames instead of beats, which the program cannot read.");
    if (division == 0) throw FileError("This MIDI file looks damaged.");
    std::vector<Raw> tracks; std::vector<std::pair<int64_t, double>> speeds; std::vector<std::pair<int64_t, std::string>> marks;
    std::vector<std::pair<int64_t, std::pair<int, int>>> meters; int64_t leadIn = -1; bool pedal = false, slides = false; Key key;
    for (int k = 0; k < count && r.at < data.size(); k++) {
        if (r.number(4) != 0x4d54726b) throw FileError("This MIDI file looks damaged.");
        const uint32_t size = r.number(4); const size_t end = std::min<size_t>(data.size(), r.at + size);
        Raw t; int64_t tick = 0; int status = 0; std::map<int, std::deque<size_t>> down; int64_t wordAt = -1; std::string word;
        while (r.at < end) {
            tick += r.length();
            if (r.at < end && data[r.at] & 128) status = data[r.at++];
            if (status == 255) {
                const int kind = r.byte(); const uint32_t n = r.length(); if (r.at + n > data.size()) throw FileError("This MIDI file looks damaged.");
                const std::string s(data.begin() + (std::ptrdiff_t) r.at, data.begin() + (std::ptrdiff_t) (r.at + n)); r.at += n;
                if (kind == 81 && n >= 3) { const double us = ((unsigned char) s[0] << 16) + ((unsigned char) s[1] << 8) + (unsigned char) s[2]; if (us > 0) speeds.push_back({ tick, us }); }
                else if (kind == 88 && n >= 2 && s[0] > 0 && s[0] <= 32 && s[1] >= 1 && s[1] <= 4) meters.push_back({ tick, { s[0], 1 << s[1] } });
                else if (kind == 89 && n >= 2 && !key.known() && (s[0] || s[1]) && std::abs((signed char) s[0]) <= 7) { const int f = (signed char) s[0]; key = { ((f * 7 + (s[1] ? 9 : 0)) % 12 + 12) % 12, s[1] != 0 }; }
                else if (kind == 1 && s == kLeadIn) leadIn = tick;
                else if (kind == 3) t.name = readable(s);
                else if (kind == 6) marks.push_back({ tick, readable(s) });
                else if (kind == 5 || (kind == 1 && !t.name.empty())) { wordAt = tick; word = readable(s); }
                continue;
            }
            if (status == 240 || status == 247) { r.at += r.length(); continue; }
            if (status < 128) throw FileError("This MIDI file looks damaged.");
            const int kind = status & 240, channel = status & 15, a = r.byte(), b = kind == 192 || kind == 208 ? 0 : r.byte();
            if (kind == 192) t.instrument[channel] = a;
            else if (kind == 176 && a == 64 && b >= 64) pedal = true;
            else if (kind == 224 && (a | b << 7) != 8192) slides = true;
            else if (kind == 144 && b) { Played p { tick, tick + division / 4, a, b, channel, {} }; if (wordAt == tick) p.word = word; down[channel * 128 + a].push_back(t.notes.size()); t.notes.push_back(p); }
            else if (kind == 128 || kind == 144) { auto& q = down[channel * 128 + a]; if (!q.empty()) { t.notes[q.front()].to = tick; q.pop_front(); } }
        }
        r.at = end; if (!t.notes.empty()) tracks.push_back(std::move(t));
    }
    std::stable_sort(speeds.begin(), speeds.end(), [](auto& a, auto& b) { return a.first < b.first; });
    const bool hasSpeed = !speeds.empty(); if (speeds.empty() || speeds[0].first > 0) speeds.insert(speeds.begin(), { 0, 500000. });
    std::stable_sort(meters.begin(), meters.end(), [](auto& a, auto& b) { return a.first < b.first; }); const bool hasMeter = !meters.empty(); if (meters.empty() || meters[0].first > 0) meters.insert(meters.begin(), { 0, { 4, 4 } });

    int64_t last = 1; for (auto& t : tracks) for (auto& n : t.notes) last = std::max(last, n.to);
    std::map<double, double> used; std::vector<double> order;
    for (size_t i = 0; i < speeds.size(); i++) { const int64_t until = i + 1 < speeds.size() ? speeds[i + 1].first : last; if (!used.count(speeds[i].second)) order.push_back(speeds[i].second); used[speeds[i].second] += (double) std::max<int64_t>(0, until - speeds[i].first); }
    std::sort(order.begin(), order.end());      // on a tie the original took the smaller number, which is the faster speed
    double main = order[0]; for (double v : order) if (used[v] > used[main]) main = v;
    int spoken = 0; for (auto& [v, n] : used) if (n > 0) spoken++;
    NoteFile f; f.hasSpeed = hasSpeed; f.hasMeter = hasMeter; f.key = key;
    const auto seconds = [&](int64_t k) { double s = 0; for (size_t i = 0; i < speeds.size() && k > speeds[i].first; i++) s += (double) (std::min(k, i + 1 < speeds.size() ? speeds[i + 1].first : std::numeric_limits<int64_t>::max()) - speeds[i].first) * speeds[i].second / 1e6 / division; return s; };
    const bool changes = spoken > 1 || leadIn >= 0 || std::any_of(meters.begin(), meters.end(), [&](auto& m) { return m.second != meters[0].second && m.first < last; });
    if (!changes) { const auto m = meters.back().first <= 0 ? meters.back().second : meters[0].second; f.timing = Timing(roundHalfUp(6e9 / main) / 100, m.first, m.second); }
    else {
        // every bar gets the speed that makes it last as long as it does in the file, even if the speed changes inside it
        for (auto& m : marks) last = std::max(last, m.first); for (auto& m : meters) last = std::max(last, m.first); for (auto& v : speeds) last = std::max(last, v.first);
        std::vector<Tempo> c; int64_t at = std::max<int64_t>(0, leadIn); size_t m = 0; const double start = seconds(at);
        for (int bar = 0; at < last + 1 && bar < 100000; bar++) {
            while (m + 1 < meters.size() && meters[m + 1].first <= at) m++;
            const auto [beats, unit] = meters[m].second; const int64_t end = at + std::max<int64_t>(1, (int64_t) division * 4 * beats / unit); size_t i = 0; while (i + 1 < speeds.size() && speeds[i + 1].first <= at) i++;
            const bool even = i + 1 == speeds.size() || speeds[i + 1].first >= end; c.push_back({ bar, even ? 6e7 / speeds[i].second : 240. * beats / unit / (seconds(end) - seconds(at)), beats, unit }); at = end;
        }
        f.timing = Timing(start, std::move(c));
    }
    const auto step = [&](int64_t k) { return fine(f.timing.steps(seconds(k))); };
    for (auto& t : tracks) {
        std::map<int, std::vector<Note>> by;
        for (auto& e : t.notes) { const double a = step(e.from); by[e.channel].push_back({ a, std::max(.1, fine(step(e.to) - a)), (double) e.pitch, (double) e.strength, e.word, 0 }); }
        for (auto& [channel, notes] : by) f.tracks.push_back({ t.name.empty() ? "Part " + std::to_string(f.tracks.size() + 1) : t.name, channel == 9, t.instrument.count(channel) ? t.instrument[channel] : 0, std::move(notes) });
    }
    for (auto& [at, name] : marks) f.sections.push_back({ std::max(0, f.timing.barOfStep(step(at) + (changes ? .01 : f.timing.changes()[0].steps() / 2))), name });
    std::stable_sort(f.sections.begin(), f.sections.end(), [](auto& a, auto& b) { return a.bar < b.bar; });
    if (pedal) f.ignored.push_back("It uses the sustain pedal. Notes held only by the pedal will be shorter.");
    if (slides) f.ignored.push_back("It bends notes up or down. They will stay at their written pitch.");
    return f;
}

std::vector<uint8_t> writeNoteFile(const Song& song) {
    // 24,000 divisions of a beat hold every position the program uses exactly (the original's 480 moved some by 0.0006 s)
    constexpr int perBeat = 4800,        // a tenth of a thousandth of a second. Finer would be possible, but some programs then take a long song for a damaged file
         perStep = perBeat / 4;
    std::vector<uint8_t> o;
    struct Event { int64_t at; int order; std::vector<uint8_t> bytes; };
    const auto u4 = [](std::vector<uint8_t>& b, uint32_t v) { for (int i = 24; i >= 0; i -= 8) b.push_back((uint8_t) (v >> i)); };
    const auto length = [](std::vector<uint8_t>& b, uint32_t v) { uint8_t t[5]; int n = 0; t[n++] = v & 127; while (v >>= 7) t[n++] = (uint8_t) ((v & 127) | 128); while (n) b.push_back(t[--n]); };
    const auto text = [&](int kind, const std::string& s) { std::vector<uint8_t> b { 255, (uint8_t) kind }; length(b, (uint32_t) s.size()); b.insert(b.end(), s.begin(), s.end()); return b; };
    const auto chunk = [&](std::vector<Event> events) {
        std::stable_sort(events.begin(), events.end(), [](auto& a, auto& b) { return a.at != b.at ? a.at < b.at : a.order < b.order; });
        std::vector<uint8_t> b; int64_t before = 0; for (auto& e : events) { length(b, (uint32_t) (e.at - before)); b.insert(b.end(), e.bytes.begin(), e.bytes.end()); before = e.at; }
        b.insert(b.end(), { 0, 255, 47, 0 }); o.insert(o.end(), { 'M', 'T', 'r', 'k' }); u4(o, (uint32_t) b.size()); o.insert(o.end(), b.begin(), b.end());
    };
    int count = 1; for (auto& p : song.parts) count += p.notes != nullptr;
    o.insert(o.end(), { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, (uint8_t) (count >> 8), (uint8_t) count, (uint8_t) (perBeat >> 8), (uint8_t) (perBeat & 255) });
    // If bar 1 starts later than the recordings, a few beats go in front of it, at the speed that makes them last exactly as
    // long. The notes then line up with the recordings in any program, and so do the bars.
    const auto& time = song.timing; const double start = time.start(); const int leadBeats = start > 0 ? (int) std::clamp(roundHalfUp(start * time.changes()[0].bpm / 60), 1., 64.) : 0; const int64_t lead = (int64_t) leadBeats * perBeat;
    const auto tick = [&](double step) { if (lead && step < 0) return std::max<int64_t>(0, (int64_t) roundHalfUp(time.seconds(step) / start * (double) lead)); return lead + (int64_t) std::max(0., roundHalfUp(step * perStep)); };
    std::vector<Event> first { { 0, 0, text(3, song.title) } };
    const auto speed = [&](int64_t at, double bpm) { const auto us = (uint32_t) clampTo(roundHalfUp(6e7 / bpm), 1, 0xffffff); first.push_back({ at, 0, { 255, 81, 3, (uint8_t) (us >> 16), (uint8_t) (us >> 8), (uint8_t) us } }); };
    const auto meter = [&](int64_t at, int beats, int unit) { int power = 0; while ((1 << power) < unit) power++; first.push_back({ at, 0, { 255, 88, 4, (uint8_t) beats, (uint8_t) power, 24, 8 } }); };
    if (lead) { speed(0, leadBeats * 60 / start); meter(0, leadBeats, 4); first.push_back({ lead, 0, text(1, kLeadIn) }); }
    for (size_t i = 0; i < time.changes().size(); i++) { const auto& t = time.changes()[i]; const int64_t at = tick(time.stepOfBar(t.bar)); speed(at, t.bpm); if (i == 0 || t.beats != time.changes()[i - 1].beats || t.unit != time.changes()[i - 1].unit) meter(at, t.beats, t.unit); }
    if (song.key.known()) { const int t = song.key.minor ? song.key.tonic + 3 : song.key.tonic; int sharps = t * 7 % 12; if (sharps > 6) sharps -= 12; first.push_back({ 0, 0, { 255, 89, 2, (uint8_t) (int8_t) sharps, (uint8_t) song.key.minor } }); }
    for (auto& s : song.sections) first.push_back({ tick(time.stepOfBar(s.bar)), 1, text(6, s.name) });
    chunk(std::move(first));
    int next = 0;
    for (auto& p : song.parts) {
        if (!p.notes) continue; const std::vector<Note> written = p.kitSounds.empty() ? std::vector<Note>() : writtenOut(*p.notes, p.kitSounds, false);        // chords in full; every drum on a key of its own
        int channel = 9; if (!p.isDrums()) { if (next % 16 == 9) next++; channel = next++ % 16; }        // never the drum channel
        std::vector<Event> events { { 0, 0, text(3, p.name) } };
        const auto instrument = [&] { switch (p.role) { case Role::woodwind: return 73; case Role::backing: return 53; case Role::bass: return 38; case Role::guitar: return 27; case Role::strings: return 50; case Role::keys: return 4; case Role::voice: return 53; case Role::brass: return 62; default: return 90; } };
        if (channel != 9) events.push_back({ 0, 0, { (uint8_t) (192 | channel), (uint8_t) instrument() } });
        for (auto& n : p.kitSounds.empty() ? *p.notes : written) {
            const int64_t a = tick(n.start), b = std::max(a + perStep / 12, tick(n.start + n.length));
            const auto pitch = (uint8_t) clampTo(roundHalfUp(n.pitch), 0, 127);
            if (!n.word.empty()) events.push_back({ a, 2, text(5, n.word) });
            events.push_back({ a, 3, { (uint8_t) (144 | channel), pitch, (uint8_t) clampTo(roundHalfUp(n.strength), 1, 127) } });
            events.push_back({ b, 1, { (uint8_t) (128 | channel), pitch, 0 } });
        }
        chunk(std::move(events));
    }
    return o;
}

Role guessRole(const NoteFile::Track& t, const std::vector<std::string>& voiceWords) {
    if (t.drums) return Role::drums;
    const std::string n = lower(t.name);
    const auto has = [&](std::initializer_list<const char*> words) { for (auto* w : words) if (n.find(w) != std::string::npos) return true; return false; };
    const auto hat = [&] { for (size_t i = n.find("hat"); i != std::string::npos; i = n.find("hat", i + 1)) if (i == 0 || !(std::isalnum((unsigned char) n[i - 1]) || n[i - 1] == '_')) return true; return false; };
    if (has({ "perc", "conga", "bongo", "shaker", "tambourine" }) && !has({ "drum" })) return Role::percussion;
    if (has({ "drum", "beat", "kick", "snare" }) || hat()) return Role::drums;
    if (has({ "backing v", "back vo", "backup vo", "bg v", "bgv", "harmon", "choir", "background v" })) return Role::backing;
    if (has({ "vox", "voc", "voice", "sing", "lead vo", "lyric" })) return Role::voice;
    for (auto& w : voiceWords) if (!w.empty() && n.find(lower(w)) != std::string::npos) return Role::voice;
    if (has({ "bass" })) return Role::bass;
    if (has({ "guit", "gtr" })) return Role::guitar;
    if (has({ "string", "violin", "cello", "orch" })) return Role::strings;
    if (has({ "key", "piano", "organ", "rhodes", "bell" })) return Role::keys;
    if (has({ "wood", "flute", "sax", "clarinet", "oboe", "bassoon" })) return Role::woodwind;
    if (has({ "brass", "horn", "trump", "trombone", "tuba" })) return Role::brass;
    if (has({ "lead", "melod", "hook" })) return Role::lead;
    if (has({ "synth", "pad", "arp", "pluck", "poly" })) return Role::synth;
    for (auto& q : t.notes) if (!q.word.empty()) return Role::voice;
    const int p = t.instrument;
    return p < 24 ? Role::keys : p < 32 ? Role::guitar : p < 40 ? Role::bass : p < 52 ? Role::strings : p < 55 ? Role::voice : p < 64 ? Role::brass : p < 80 ? Role::woodwind : p < 88 ? Role::lead : Role::synth;
}

Song songFrom(const NoteFile& f, const std::vector<std::string>& voiceWords) {
    if (f.tracks.empty()) throw FileError("There are no notes in that MIDI file.");
    Song s; s.timing = f.timing; s.key = f.key; s.sections = f.sections;
    for (auto& t : f.tracks) {
        const Role role = guessRole(t, voiceWords); const auto& d = startFor(role);
        Part p; p.id = s.newId(); p.name = t.name; p.role = role; p.volume = d.volume; p.pump = d.pump; p.space = d.space; p.notes = makeNotes(t.notes);
        p.source().sound = p.isVoice() ? "voice-guide" : styles()[0].soundFor(role); s.parts.push_back(std::move(p));
    }
    s.seconds = std::ceil(s.notesEnd() + 2);
    return s;
}

} // namespace wb
