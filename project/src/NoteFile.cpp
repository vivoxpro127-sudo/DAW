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
double fine(double v) { return roundHalfUp(v * 100000) / 100000; }

} // namespace

NoteFile readNoteFile(const std::vector<uint8_t>& data) {
    Reader r { data };
    if (data.size() < 14 || r.number(4) != 0x4d546864) throw FileError("That is not a MIDI file.");
    const uint32_t headerSize = r.number(4); r.number(2); const int count = (int) r.number(2); const int division = (int) r.number(2); r.at = 8 + headerSize;
    if (division & 0x8000) throw FileError("This MIDI file counts in film frames instead of beats, which the program cannot read.");
    if (division == 0) throw FileError("This MIDI file looks damaged.");
    std::vector<Raw> tracks; std::vector<std::pair<int64_t, double>> speeds; std::vector<std::pair<int64_t, std::string>> marks;
    bool otherBars = false, pedal = false, slides = false;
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
                else if (kind == 88 && n >= 2 && !(s[0] == 4 && s[1] == 2)) otherBars = true;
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
    if (speeds.empty() || speeds[0].first > 0) speeds.insert(speeds.begin(), { 0, 500000. });

    // The speed used for most of the song becomes its speed. Notes played at another speed keep their real timing.
    int64_t last = 1; for (auto& t : tracks) for (auto& n : t.notes) last = std::max(last, n.to);
    std::map<double, double> used; std::vector<double> order;
    for (size_t i = 0; i < speeds.size(); i++) { const int64_t until = i + 1 < speeds.size() ? speeds[i + 1].first : last; if (!used.count(speeds[i].second)) order.push_back(speeds[i].second); used[speeds[i].second] += (double) std::max<int64_t>(0, until - speeds[i].first); }
    std::sort(order.begin(), order.end());      // on a tie the original took the smaller number, which is the faster speed
    double main = order[0]; for (double v : order) if (used[v] > used[main]) main = v;
    int spoken = 0; for (auto& [v, n] : used) if (n > 0) spoken++;
    NoteFile f; f.bpm = roundHalfUp(6e9 / main) / 100;
    const auto seconds = [&](int64_t k) { double s = 0; for (size_t i = 0; i < speeds.size() && k > speeds[i].first; i++) s += (double) (std::min(k, i + 1 < speeds.size() ? speeds[i + 1].first : std::numeric_limits<int64_t>::max()) - speeds[i].first) * speeds[i].second / 1e6 / division; return s; };
    const auto step = [&](int64_t k) { return fine(seconds(k) / (60 / f.bpm / 4)); };
    for (auto& t : tracks) {
        std::map<int, std::vector<Note>> by;
        for (auto& e : t.notes) { const double a = step(e.from); by[e.channel].push_back({ a, std::max(.1, fine(step(e.to) - a)), (double) e.pitch, (double) e.strength, e.word, 0 }); }
        for (auto& [channel, notes] : by) f.tracks.push_back({ t.name.empty() ? "Part " + std::to_string(f.tracks.size() + 1) : t.name, channel == 9, t.instrument.count(channel) ? t.instrument[channel] : 0, std::move(notes) });
    }
    for (auto& [at, name] : marks) f.sections.push_back({ (int) roundHalfUp(step(at) / 16), name });
    std::stable_sort(f.sections.begin(), f.sections.end(), [](auto& a, auto& b) { return a.bar < b.bar; });
    if (otherBars) f.ignored.push_back("It does not have four beats in every bar. The notes are right, but the bar lines will not be.");
    if (spoken > 1) f.ignored.push_back("Its speed changes. The notes keep their real timing, but the bar lines follow the main speed.");
    if (pedal) f.ignored.push_back("It uses the sustain pedal. Notes held only by the pedal will be shorter.");
    if (slides) f.ignored.push_back("It bends notes up or down. They will stay at their written pitch.");
    return f;
}

std::vector<uint8_t> writeNoteFile(const Song& song) {
    // 24,000 divisions of a beat hold every position the program uses exactly (the original's 480 moved some by 0.0006 s)
    constexpr int perBeat = 24000, perStep = perBeat / 4;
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
    const auto us = (uint32_t) roundHalfUp(6e7 / song.bpm);
    std::vector<Event> first { { 0, 0, text(3, song.title) }, { 0, 0, { 255, 81, 3, (uint8_t) (us >> 16), (uint8_t) (us >> 8), (uint8_t) us } }, { 0, 0, { 255, 88, 4, 4, 2, 24, 8 } } };
    for (auto& s : song.sections) first.push_back({ (int64_t) s.bar * 16 * perStep, 1, text(6, s.name) });
    chunk(std::move(first));
    int next = 0;
    for (auto& p : song.parts) {
        if (!p.notes) continue;
        int channel = 9; if (!p.isDrums()) { if (next % 16 == 9) next++; channel = next++ % 16; }        // never the drum channel
        std::vector<Event> events { { 0, 0, text(3, p.name) } };
        const auto instrument = [&] { switch (p.role) { case Role::bass: return 38; case Role::guitar: return 27; case Role::strings: return 50; case Role::keys: return 4; case Role::voice: return 53; case Role::brass: return 62; default: return 90; } };
        if (channel != 9) events.push_back({ 0, 0, { (uint8_t) (192 | channel), (uint8_t) instrument() } });
        for (auto& n : *p.notes) {
            const auto a = (int64_t) std::max(0., roundHalfUp(n.start * perStep)), b = std::max(a + perStep / 12, (int64_t) roundHalfUp((n.start + n.length) * perStep));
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
    if (has({ "drum", "perc", "beat", "kick", "snare" }) || hat()) return Role::drums;
    if (has({ "vox", "voc", "voice", "sing", "lead vo", "backing v", "choir", "lyric" })) return Role::voice;
    for (auto& w : voiceWords) if (!w.empty() && n.find(lower(w)) != std::string::npos) return Role::voice;
    if (has({ "bass" })) return Role::bass;
    if (has({ "guit", "gtr" })) return Role::guitar;
    if (has({ "string", "violin", "cello", "orch" })) return Role::strings;
    if (has({ "key", "piano", "organ", "rhodes", "bell" })) return Role::keys;
    if (has({ "brass", "horn", "trump", "sax", "wood", "flute" })) return Role::brass;
    if (has({ "lead", "melod", "hook" })) return Role::lead;
    if (has({ "synth", "pad", "arp", "pluck", "poly" })) return Role::synth;
    for (auto& q : t.notes) if (!q.word.empty()) return Role::voice;
    const int p = t.instrument;
    return p < 24 ? Role::keys : p < 32 ? Role::guitar : p < 40 ? Role::bass : p < 52 ? Role::strings : p < 55 ? Role::voice : p < 80 ? Role::brass : p < 88 ? Role::lead : Role::synth;
}

Song songFrom(const NoteFile& f, const std::vector<std::string>& voiceWords) {
    if (f.tracks.empty()) throw FileError("There are no notes in that MIDI file.");
    Song s; s.bpm = f.bpm; s.sections = f.sections;
    for (auto& t : f.tracks) {
        const Role role = guessRole(t, voiceWords); const auto& d = startFor(role);
        Part p; p.id = s.newId(); p.name = t.name; p.role = role; p.volume = d.volume; p.pump = d.pump; p.space = d.space; p.notes = makeNotes(t.notes);
        p.source().sound = role == Role::voice ? "voice-guide" : styles()[0].sounds[(size_t) role]; s.parts.push_back(std::move(p));
    }
    s.seconds = std::ceil(s.notesEnd() + 2);
    return s;
}

} // namespace wb
