#include "Song.h"

#include <map>

namespace wb {

const RoleStart& startFor(Role r) {
    static const RoleStart starts[] = {
        { Role::drums, "drums", "Drums", 0xffffd91a, 3, 0, .08, "drums-", Role::drums }, { Role::bass, "bass", "Bass", 0xffff5fa8, 1, 8, .15, "bass-", Role::bass }, { Role::synth, "synth", "Synth", 0xff35d6f5, -2, 6, .18, "syn-", Role::synth },
        { Role::guitar, "guitar", "Guitar", 0xff7be04a, -4, 3, .25, "gtr-", Role::guitar }, { Role::strings, "strings", "Strings", 0xffff9a3d, -4, 4, .3, "str-", Role::strings }, { Role::keys, "keys", "Keys", 0xffb79bff, -4, 4, .22, "key-", Role::keys },
        { Role::brass, "brass", "Brass", 0xffff7a59, -4, 0, .18, "syn-", Role::brass }, { Role::lead, "lead", "Lead line", 0xff4d8dff, -2, 0, .22, "syn-", Role::lead }, { Role::voice, "voice", "Vocals", 0xffe85bff, 4, 0, .12, "voice-", Role::voice },
        { Role::backing, "backing", "Backing vocals", 0xffffa6e8, 0, 0, .2, "voice-", Role::voice }, { Role::percussion, "percussion", "Percussion", 0xffffb31a, 0, 0, .1, "drums-", Role::drums }, { Role::woodwind, "woodwind", "Woodwind", 0xff3fd6a4, -4, 0, .2, "syn-", Role::brass },
        { Role::effects, "effects", "Sound effects", 0xff9fb4c7, -6, 0, .2, "syn-", Role::synth }, { Role::other, "other", "Other", 0xffc2b59b, -4, 0, .18, "syn-", Role::synth } };
    return starts[(int) r];
}

bool roleFrom(const std::string& id, Role& r) { for (int i = 0; i < roleCount; i++) if (id == startFor((Role) i).id) { r = (Role) i; return true; } return false; }

const std::vector<Style>& styles() {
    static const std::vector<Style> all {
        { "Closest to Suno", { "drums-pop", "bass-round", "syn-warm", "gtr-newwave", "str-machine", "key-electric", "syn-brass", "syn-hollow", "" } },
        { "80s new wave", { "drums-80s", "bass-picked", "syn-hollow", "gtr-newwave", "str-machine", "key-bell", "syn-brass", "syn-hollow", "" } },
        { "Club night", { "drums-house", "bass-rubber", "syn-bright", "gtr-muted", "str-smooth", "key-organ", "syn-brass", "syn-bright", "" } },
        { "Soft and dreamy", { "drums-soft", "bass-deep", "syn-soft", "gtr-clean", "str-smooth", "key-bell", "syn-soft", "key-bell", "" } },
        { "Punchy pop", { "drums-punchy", "bass-gritty", "syn-pluck", "gtr-crunch", "str-machine", "key-electric", "syn-brass", "syn-pluck", "" } } };
    return all;
}

bool sameNotes(const Notes& a, const Notes& b) {
    if (a == b) return true;
    if (!a || !b || a->size() != b->size()) return false;
    for (size_t i = 0; i < a->size(); i++) { const auto &x = (*a)[i], &y = (*b)[i]; if (x.start != y.start || x.length != y.length || x.pitch != y.pitch || x.strength != y.strength || x.word != y.word || x.take != y.take) return false; }
    return true;
}

bool Part::operator==(const Part& o) const {
    return id == o.id && name == o.name && role == o.role && volume == o.volume && pump == o.pump && space == o.space && tone == o.tone && position == o.position && muted == o.muted && colour == o.colour && label == o.label && spare == o.spare
        && playing == o.playing && effects == o.effects && ownKit == o.ownKit && kitSounds == o.kitSounds && from == o.from && band == o.band && (own == o.own || (own && o.own && *own == *o.own)) && sources == o.sources && chosen == o.chosen && picks == o.picks && sameNotes(notes, o.notes);
}
int Part::stem() const { for (int i = 0; i < (int) sources.size(); i++) if (sources[(size_t) i].kind == Source::Kind::recording && sources[(size_t) i].ownLevel) return i; return -1; }

double Source::match() const { return kind == Kind::recording ? (ownLevel || !measured ? 0 : kPartLoudness - loudness) : ownLevel && measured ? loudness - kPartLoudness : 0; }

int Part::sourceAt(int bar) const { int k = chosen; for (auto& p : picks) if (p.bar <= bar) k = p.source; return k; }
std::vector<int> Part::used() const { std::vector<int> v { chosen }; for (auto& p : picks) if (std::find(v.begin(), v.end(), p.source) == v.end()) v.push_back(p.source); return v; }
void Part::pick(int from, int to, int k) {
    const int after = sourceAt(to); std::erase_if(picks, [&](auto& p) { return p.bar >= from && p.bar <= to; }); picks.push_back({ from, k }); picks.push_back({ to, after });
    std::sort(picks.begin(), picks.end(), [](auto& a, auto& b) { return a.bar < b.bar; });
    std::vector<Pick> tidy; for (auto& p : picks) if ((tidy.empty() ? chosen : tidy.back().source) != p.source) tidy.push_back(p); picks = std::move(tidy);
}

void Part::useSound(const std::string& sound) {
    for (int i = 0; i < (int) sources.size(); i++) if (sources[(size_t) i].kind == Source::Kind::sound && (i == chosen || isRecording())) { sources[(size_t) i].sound = sound; chosen = i; return; }
    Source q; q.sound = sound; q.ownLevel = source().ownLevel; q.measured = source().measured; q.loudness = source().loudness; sources.push_back(q); chosen = (int) sources.size() - 1;
}

std::string Key::name() const { static const char* const flat[] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }; static const char* const sharp[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" }; return known() ? std::string(minor ? sharp[tonic] : flat[tonic]) + (minor ? " minor" : " major") : ""; }
bool keyFrom(const std::string& s, Key& k) {
    if (s.empty()) return false; const char c = s[0] >= 'a' ? (char) (s[0] - 32) : s[0]; static const int at[] = { 9, 11, 0, 2, 4, 5, 7 }; if (c < 'A' || c > 'G') return false; int t = at[c - 'A']; size_t i = 1;
    if (i < s.size() && s[i] == '#') { t++; i++; } else if (s.compare(i, 3, "\xe2\x99\xaf") == 0) { t++; i += 3; } else if (s.compare(i, 3, "\xe2\x99\xad") == 0) { t += 11; i += 3; } else if (i < s.size() && s[i] == 'b') { t += 11; i++; }
    const std::string rest = lower(s.substr(i)); size_t a = 0; while (a < rest.size() && (rest[a] == ' ' || rest[a] == '-' || rest[a] == ':')) a++; const std::string word = rest.substr(a);
    const bool minor = word == "m" || word.rfind("min", 0) == 0, major = word.empty() || word.rfind("maj", 0) == 0; if (!minor && !major) return false; k = { t % 12, minor }; return true;
}

std::vector<Section> Song::shownSections() const {
    if (!sections.empty()) return sections;
    std::vector<Section> s; for (int i = 0; i == 0 || i * 8 < bars(); i++) s.push_back({ i * 8, "Bar " + std::to_string(i * 8 + 1) }); return s;
}
int Song::sectionAt(double at) const { const auto s = shownSections(); int k = 0; for (size_t i = 0; i < s.size(); i++) if (at >= timing.secondsOfBar(s[i].bar) - .02) k = (int) i; return k; }
bool Song::useAsOriginal(int part) {
    Part* p = find(part); if (!p || p->stem() < 0) return false; Source q = p->isRecording() ? p->source() : p->sources[(size_t) p->stem()]; q.shift = 0; q.label.clear(); original = q; hasOriginal = originalIsWhole = true; originalLeftOut.clear(); matchOriginal = !q.ownLevel;
    if (p->notes && !p->notes->empty() && !p->ownSound()) p->muted = p->spare = true; else { std::erase_if(parts, [part](auto& x) { return x.from == part; }); removePart(part); } return true;
}
std::string Song::dropDouble() {
    if (!hasOriginal || !originalIsWhole || original.fingerprint.empty()) return {}; int stems = 0; for (auto& p : parts) stems += p.stem() >= 0 && !p.spare; if (stems < 2) return {};
    for (auto& p : parts) if (p.stem() >= 0 && (p.sources.size() == 1 || p.ownSound()) && p.sources[(size_t) p.stem()].fingerprint == original.fingerprint) { const std::string name = p.name; const Source q = original; const bool match = matchOriginal; useAsOriginal(p.id); original = q; matchOriginal = match; return name; } return {};
}
Song Song::cut(double from, double to) const {
    Song c = *this; const double r = soundRate().perSecond; const auto first = (int64_t) roundHalfUp(from * r); const double begin = (double) first / r; c.seconds = std::min(to, seconds) - begin; c.builtIn.clear(); c.toFind = 0;
    int bar = std::max(0, timing.barAt(begin)); if (timing.secondsOfBar(bar) < begin - .001) bar++;                // the first bar that starts in this stretch becomes bar 1
    std::vector<Tempo> v { timing.at(bar) }; v[0].bar = 0; for (auto& t : timing.changes()) if (t.bar > bar) { v.push_back(t); v.back().bar -= bar; } const double start = timing.secondsOfBar(bar) - begin; c.timing = Timing(start < .001 ? 0 : start, v);
    const double a = timing.steps(begin), b = timing.steps(begin + c.seconds), zero = timing.stepOfBar(bar);
    for (auto& p : c.parts) {
        if (p.notes) { std::vector<Note> n; for (auto x : *p.notes) { const double end = x.start + x.length; if (x.start >= b - 1e-6 || (x.start < a - 1e-3 && (p.lanes() || end < a + .1))) continue; const double s = std::max(x.start, a); x.length = std::min(end, b) - s; x.start = s - zero; if (std::abs(x.start) < 1e-3) x.start = 0; n.push_back(x); } p.notes = makeNotes(std::move(n)); }
        std::vector<Pick> k; if (p.sourceAt(bar) != p.chosen) k.push_back({ 0, p.sourceAt(bar) }); for (auto& x : p.picks) if (x.bar > bar && timing.secondsOfBar(x.bar) < begin + c.seconds) k.push_back({ x.bar - bar, x.source }); p.picks = k;
        for (auto& q : p.sources) if (q.kind == Source::Kind::recording) q.shift -= first;
    }
    c.original.shift -= first; c.sections.clear(); for (auto& x : sections) if (x.bar <= bar) c.sections = { { 0, x.name } }; else if (timing.secondsOfBar(x.bar) < begin + c.seconds - .001) c.sections.push_back({ x.bar - bar, x.name }); return c;
}
double Song::sectionStart(int i) const { const auto s = shownSections(); return i >= 0 && i < (int) s.size() ? std::min(seconds, timing.secondsOfBar(s[(size_t) i].bar)) : 0; }
double Song::sectionEnd(int i) const { const auto s = shownSections(); return i + 1 < (int) s.size() ? std::min(seconds, timing.secondsOfBar(s[(size_t) i + 1].bar)) : seconds; }

double Song::notesEnd() const { double e = 0; for (auto& p : parts) if (p.notes) for (auto& n : *p.notes) e = std::max(e, n.start + n.length); return timing.seconds(e); }
bool Song::hasStems() const { return std::any_of(parts.begin(), parts.end(), [](auto& p) { return p.stem() >= 0; }); }
bool Song::hasRecordings() const { return hasOriginal || std::any_of(parts.begin(), parts.end(), [](auto& p) { return std::any_of(p.sources.begin(), p.sources.end(), [](auto& q) { return q.kind == Source::Kind::recording; }); }); }
int Song::nearestBar(double at) const { const int b = std::max(0, timing.barAt(at)); return at - timing.secondsOfBar(b) > timing.secondsOfBar(b + 1) - at ? b + 1 : b; }
void Song::moveBars(const Timing& to) {
    if (to == timing) return; const Timing from = timing; timing = to; const auto bar = [&](int b) { return b <= 0 ? 0 : nearestBar(from.secondsOfBar(b)); };
    for (auto& p : parts) { if (p.notes && !p.notes->empty()) p.notes = makeNotes(sameMoments(*p.notes, from, to)); std::vector<Pick> v; for (auto k : p.picks) { k.bar = bar(k.bar); if (!v.empty() && v.back().bar == k.bar) v.back() = k; else v.push_back(k); } p.picks = v; }
    std::vector<Section> v; for (auto& x : sections) { const int b = bar(x.bar); if (v.empty() || b > v.back().bar) v.push_back({ b, x.name }); } sections = v;
}
void Song::setSpeed(const Timing& to) { const double room = seconds - notesEnd(); timing = to; seconds = std::ceil(notesEnd() + clampTo(room, 1, 10)); }
std::vector<Note> Song::evenNotes(const std::vector<Note>& v) const { return wb::evenNotes(v, timing); }
Part* Song::find(int id) { for (auto& p : parts) if (p.id == id) return &p; return nullptr; }
const Part* Song::find(int id) const { return const_cast<Song*>(this)->find(id); }
const Part* Song::insteadOf(const Part& p) const {
    if (p.from) if (const Part* s = find(p.from); s && !s->muted && s->isRecording()) return s;
    if (!p.band && !p.isVoice()) for (auto& q : parts) if (q.band && !q.muted && q.isRecording()) return &q; return nullptr;
}
void Song::removePart(int id) { std::erase_if(parts, [&](auto& p) { return p.id == id; }); for (auto& p : parts) if (p.from == id) p.from = 0; }
void Song::moveStem(int id, int64_t by) {
    const double seconds = (double) by / soundRate().perSecond; const auto notes = [&](Part& p) { std::vector<Note> v; for (auto n : *p.notes) { const double at = timing.seconds(n.start), end = timing.seconds(n.start + n.length); n.start = std::max(timing.firstStep(), timing.steps(at + seconds)); n.length = std::max(.05, timing.steps(end + seconds) - n.start); v.push_back(std::move(n)); } p.notes = makeNotes(std::move(v)); };
    for (auto& p : parts) if (p.id == id) { if (p.stem() >= 0) p.sources[(size_t) (p.isRecording() ? p.chosen : p.stem())].shift += by; if (p.notes && !p.kitSounds.empty()) notes(p); } else if (p.from == id) { for (auto& q : p.sources) if (q.kind == Source::Kind::recording) q.shift += by; if (p.notes) notes(p); }
}
int Song::newId() const { int n = 1; for (auto& p : parts) n = std::max(n, p.id + 1); return n; }

bool Song::holdsStyle(const Style& s) const {
    for (auto& p : parts) if (p.playsSounds() && *s.soundFor(p.role) && p.source().sound != s.soundFor(p.role)) return false;
    return std::any_of(parts.begin(), parts.end(), [](auto& p) { return p.playsSounds(); });
}

std::vector<Note> evenNotes(const std::vector<Note>& v, const Timing& t) {
    if (t.plain()) return v; std::vector<Note> o = v;
    for (auto& n : o) { const double a = t.seconds(n.start), b = t.seconds(n.start + n.length); n.start = a / t.step(); n.length = (b - a) / t.step(); }
    return o;
}

std::vector<Note> sameMoments(const std::vector<Note>& v, const Timing& from, const Timing& to) {
    if (from == to) return v; std::vector<Note> o = v;
    for (auto& n : o) { const double a = to.steps(from.seconds(n.start)), b = to.steps(from.seconds(n.start + n.length)); n.start = std::round(a * 1e5) / 1e5; n.length = std::max(1e-3, std::round((b - a) * 1e5) / 1e5); }
    return o;
}

std::vector<SoundRow> soundRows(const Part& p, bool toWriteOn) {
    struct Usual { Drum kind; const char* name; double pitch; bool always; }; static const Usual usual[] = { { Drum::crash, "Crash", 49, true }, { Drum::ride, "Ride", 51, false }, { Drum::openHat, "Open hat", 46, true }, { Drum::hat, "Hi-hat", 42, true }, { Drum::shaker, "Shaker", 70, false }, { Drum::tom, "Tom", 47, true }, { Drum::rim, "Rim", 37, false }, { Drum::clap, "Clap", 39, true }, { Drum::snare, "Snare", 38, true }, { Drum::kick, "Kick", 36, true } };
    std::vector<SoundRow> rows; if (!p.kitSounds.empty()) { if (!p.isDrums()) for (auto& k : p.kitSounds) rows.push_back({ k.name, (double) k.key, k.take }); else for (auto& u : usual) for (auto& k : p.kitSounds) if (drumFor(k.as) == u.kind) rows.push_back({ k.name, (double) k.key, k.take }); return rows; }
    for (auto& u : usual) if ((toWriteOn && u.always) || (p.notes && std::any_of(p.notes->begin(), p.notes->end(), [&](auto& n) { return drumFor(n.pitch) == u.kind; }))) rows.push_back({ u.name, u.pitch, -1 }); return rows;
}
int soundRow(const std::vector<SoundRow>& rows, const Note& n) {
    for (size_t i = 0; i < rows.size(); i++) if (rows[i].take < 0 ? drumFor(rows[i].pitch) == drumFor(n.pitch) : rows[i].pitch == std::round(n.pitch) && rows[i].take == n.take) return (int) i; return -1;
}
std::vector<Note> writtenOut(const std::vector<Note>& v, const std::vector<KitSound>& sounds, bool usual) {
    std::vector<Note> o; for (auto n : v) { for (auto& k : sounds) if (k.key == (int) std::lround(n.pitch) && k.take == n.take) { if (usual) n.pitch = k.as; n.take = 0; for (int key : k.also) { Note x = n; x.pitch = key; x.tag = 0; o.push_back(std::move(x)); } break; } o.push_back(std::move(n)); } return o;
}

Notes makeNotes(std::vector<Note> v) {
    static std::atomic<uint32_t> last { 0 };
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.start < b.start; });
    for (auto& n : v) if (n.tag == 0) n.tag = ++last;
    return std::make_shared<const std::vector<Note>>(std::move(v));
}

std::string lower(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 32; return s; }

std::string cleanName(const std::string& s) {
    std::string o; bool blank = true;
    // letters of every language are kept: in UTF-8 they are the bytes above 127. Dashes, quotes and symbols from the
    // punctuation pages are left out, as the original did.
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char) s[i];
        if (c < 128) { if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == ' ' || c == '.' || c == '_' || c == '-') { o += (char) c; if (c != ' ') blank = false; } i++; continue; }
        const size_t n = c >= 0xf0 ? 4 : c >= 0xe0 ? 3 : 2;
        uint32_t u = c & (n == 4 ? 7 : n == 3 ? 15 : 31); for (size_t k = 1; k < n && i + k < s.size(); k++) u = u << 6 | ((unsigned char) s[i + k] & 63);
        const bool sign = (u < 0xc0 && u != 0xaa && u != 0xb5 && u != 0xba && u != 0xb2 && u != 0xb3 && u != 0xb9 && !(u >= 0xbc && u <= 0xbe)) || u == 0xd7 || u == 0xf7 || (u >= 0x2000 && u < 0x2070) || (u >= 0x20a0 && u < 0x2100) || (u >= 0x2190 && u < 0x2460) || (u >= 0x2500 && u < 0x2c00) || (u >= 0x3000 && u < 0x3005) || (u >= 0xe000 && u < 0xf900) || (u >= 0xfe00 && u < 0xfe10) || u >= 0x1f000;
        if (!sign) { o += s.substr(i, n); blank = false; }
        i += n;
    }
    size_t a = 0, b = o.size(); while (a < b && o[a] == ' ') a++; while (b > a && (o[b - 1] == ' ' || o[b - 1] == '.')) b--;      // Windows drops dots and spaces at the end
    o = blank ? "" : o.substr(a, b - a);
    static const char* const reserved[] = { "con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9" };
    for (auto* r : reserved) if (lower(o.substr(0, o.find('.'))) == r) o += " song";
    if (o.size() > 120) { size_t cut = 120; while (cut > 0 && ((unsigned char) o[cut] & 0xc0) == 0x80) cut--; o.resize(cut); }
    return o.empty() ? "Song" : o;
}

std::filesystem::path pathFrom(const std::string& s) { return std::filesystem::path(std::u8string(s.begin(), s.end())); }
std::string textFrom(const std::filesystem::path& p) { const auto s = p.u8string(); return { s.begin(), s.end() }; }

} // namespace wb
