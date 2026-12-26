#include "Song.h"

#include <map>

namespace wb {

const RoleStart& startFor(Role r) {
    static const RoleStart starts[] = {
        { Role::drums, "drums", 0xffffd91a, 3, 0, .08, "drums-" }, { Role::bass, "bass", 0xffff5fa8, 1, 8, .15, "bass-" }, { Role::synth, "synth", 0xff35d6f5, -2, 6, .18, "syn-" },
        { Role::guitar, "guitar", 0xff7be04a, -4, 3, .25, "gtr-" }, { Role::strings, "strings", 0xffff9a3d, -4, 4, .3, "str-" }, { Role::keys, "keys", 0xffb79bff, -4, 4, .22, "key-" },
        { Role::brass, "brass", 0xffff7a59, -4, 0, .18, "syn-" }, { Role::lead, "lead", 0xff4d8dff, -2, 0, .22, "syn-" }, { Role::voice, "voice", 0xffe85bff, 4, 0, .12, "voice-" } };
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

static bool sameNotes(const Notes& a, const Notes& b) {
    if (a == b) return true;
    if (!a || !b || a->size() != b->size()) return false;
    for (size_t i = 0; i < a->size(); i++) { const auto &x = (*a)[i], &y = (*b)[i]; if (x.start != y.start || x.length != y.length || x.pitch != y.pitch || x.strength != y.strength || x.word != y.word) return false; }
    return true;
}

bool Part::operator==(const Part& o) const {
    return id == o.id && name == o.name && role == o.role && volume == o.volume && pump == o.pump && space == o.space && tone == o.tone && muted == o.muted && sources == o.sources && chosen == o.chosen && sameNotes(notes, o.notes);
}

std::vector<Section> Song::shownSections() const {
    if (!sections.empty()) return sections;
    std::vector<Section> s; for (int i = 0; i < std::max(1, (int) std::ceil(seconds / bar() / 8)); i++) s.push_back({ i * 8, "Bar " + std::to_string(i * 8 + 1) }); return s;
}
int Song::sectionAt(double at) const { const auto s = shownSections(); int k = 0; for (size_t i = 0; i < s.size(); i++) if (at >= s[i].bar * bar() - .02) k = (int) i; return k; }
double Song::sectionStart(int i) const { const auto s = shownSections(); return i >= 0 && i < (int) s.size() ? std::min(seconds, s[(size_t) i].bar * bar()) : 0; }
double Song::sectionEnd(int i) const { const auto s = shownSections(); return i + 1 < (int) s.size() ? std::min(seconds, s[(size_t) i + 1].bar * bar()) : seconds; }

double Song::notesEnd() const { double e = 0; for (auto& p : parts) if (p.notes) for (auto& n : *p.notes) e = std::max(e, n.start + n.length); return e * step(); }
Part* Song::find(int id) { for (auto& p : parts) if (p.id == id) return &p; return nullptr; }
const Part* Song::find(int id) const { return const_cast<Song*>(this)->find(id); }
int Song::newId() const { int n = 1; for (auto& p : parts) n = std::max(n, p.id + 1); return n; }

bool Song::holdsStyle(const Style& s) const {
    for (auto& p : parts) if (p.notes && p.role != Role::voice && p.source().sound != s.sounds[(size_t) p.role]) return false;
    return true;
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
