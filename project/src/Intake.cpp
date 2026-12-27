#include "Intake.h"

#include <set>

namespace wb {
namespace {

using Words = std::vector<std::string>;

Words wordsOf(const std::string& s) {
    Words w; std::string now; char before = 0;
    for (char c : s) {
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (unsigned char) c >= 128, digit = c >= '0' && c <= '9';
        // "BackingVocals" and "Drums2" are two words each
        if (!now.empty() && ((c >= 'A' && c <= 'Z' && before >= 'a' && before <= 'z') || (digit && !(before >= '0' && before <= '9')) || (letter && before >= '0' && before <= '9'))) { w.push_back(now); now.clear(); }
        if (letter || digit) now += c >= 'A' && c <= 'Z' ? (char) (c + 32) : c; else if (!now.empty()) { w.push_back(now); now.clear(); }
        before = c;
    }
    if (!now.empty()) w.push_back(now); return w;
}

struct Phrase { const char* words; int kind; };         // kind: a role, or one of these
enum { whole = 100, band = 101, nothing = 102 };
const std::vector<std::pair<Words, int>>& phrases() {
    static const std::vector<std::pair<Words, int>> all = [] {
        const auto r = [](Role x) { return (int) x; };
        const Phrase list[] = {
            { "no vocals", band }, { "no vocal", band }, { "novocals", band }, { "without vocals", band }, { "minus vocals", band }, { "instrumental", band }, { "instrumentals", band }, { "karaoke", band }, { "accompaniment", band }, { "backing track", band }, { "instruments", band }, { "band", band },
            { "backing vocals", r(Role::backing) }, { "backing vocal", r(Role::backing) }, { "backing vox", r(Role::backing) }, { "backing voices", r(Role::backing) }, { "background vocals", r(Role::backing) }, { "background vocal", r(Role::backing) }, { "backup vocals", r(Role::backing) }, { "back vocals", r(Role::backing) }, { "vocals backing", r(Role::backing) }, { "vocals background", r(Role::backing) }, { "harmony vocals", r(Role::backing) }, { "vocal harmonies", r(Role::backing) }, { "vocal harmony", r(Role::backing) },
            { "backing", r(Role::backing) }, { "bgv", r(Role::backing) }, { "bgvs", r(Role::backing) }, { "bv", r(Role::backing) }, { "bvs", r(Role::backing) }, { "harmonies", r(Role::backing) }, { "harmony", r(Role::backing) }, { "choir", r(Role::backing) }, { "adlibs", r(Role::backing) }, { "ad libs", r(Role::backing) },
            { "lead vocals", r(Role::voice) }, { "lead vocal", r(Role::voice) }, { "lead vox", r(Role::voice) }, { "main vocals", r(Role::voice) }, { "vocals lead", r(Role::voice) }, { "vocals", r(Role::voice) }, { "vocal", r(Role::voice) }, { "vox", r(Role::voice) }, { "voice", r(Role::voice) }, { "voices", r(Role::voice) }, { "acapella", r(Role::voice) }, { "acappella", r(Role::voice) }, { "a cappella", r(Role::voice) }, { "singer", r(Role::voice) }, { "singing", r(Role::voice) }, { "rap", r(Role::voice) },
            { "bass drum", r(Role::drums) }, { "drums", r(Role::drums) }, { "drum", r(Role::drums) }, { "drum kit", r(Role::drums) }, { "beats", r(Role::drums) }, { "kick", r(Role::drums) }, { "snare", r(Role::drums) }, { "hats", r(Role::drums) }, { "hihat", r(Role::drums) }, { "hihats", r(Role::drums) }, { "hi hat", r(Role::drums) }, { "hi hats", r(Role::drums) }, { "cymbals", r(Role::drums) }, { "toms", r(Role::drums) }, { "overheads", r(Role::drums) },
            { "percussion", r(Role::percussion) }, { "perc", r(Role::percussion) }, { "percussions", r(Role::percussion) }, { "congas", r(Role::percussion) }, { "conga", r(Role::percussion) }, { "bongos", r(Role::percussion) }, { "shaker", r(Role::percussion) }, { "tambourine", r(Role::percussion) }, { "claps", r(Role::percussion) },
            { "bass guitar", r(Role::bass) }, { "synth bass", r(Role::bass) }, { "bass synth", r(Role::bass) }, { "sub bass", r(Role::bass) }, { "bass", r(Role::bass) }, { "sub", r(Role::bass) }, { "808", r(Role::bass) },
            { "lead guitar", r(Role::guitar) }, { "electric guitar", r(Role::guitar) }, { "acoustic guitar", r(Role::guitar) }, { "rhythm guitar", r(Role::guitar) }, { "guitar", r(Role::guitar) }, { "guitars", r(Role::guitar) }, { "gtr", r(Role::guitar) }, { "gtrs", r(Role::guitar) }, { "ukulele", r(Role::guitar) }, { "banjo", r(Role::guitar) }, { "mandolin", r(Role::guitar) },
            { "electric piano", r(Role::keys) }, { "e piano", r(Role::keys) }, { "epiano", r(Role::keys) }, { "keyboard", r(Role::keys) }, { "keyboards", r(Role::keys) }, { "keys", r(Role::keys) }, { "piano", r(Role::keys) }, { "pianos", r(Role::keys) }, { "organ", r(Role::keys) }, { "rhodes", r(Role::keys) }, { "wurlitzer", r(Role::keys) }, { "accordion", r(Role::keys) },
            { "strings", r(Role::strings) }, { "string section", r(Role::strings) }, { "violin", r(Role::strings) }, { "violins", r(Role::strings) }, { "viola", r(Role::strings) }, { "cello", r(Role::strings) }, { "cellos", r(Role::strings) }, { "orchestra", r(Role::strings) }, { "harp", r(Role::strings) },
            { "brass", r(Role::brass) }, { "horns", r(Role::brass) }, { "horn", r(Role::brass) }, { "trumpet", r(Role::brass) }, { "trumpets", r(Role::brass) }, { "trombone", r(Role::brass) }, { "tuba", r(Role::brass) },
            { "woodwinds", r(Role::woodwind) }, { "woodwind", r(Role::woodwind) }, { "wood winds", r(Role::woodwind) }, { "winds", r(Role::woodwind) }, { "flute", r(Role::woodwind) }, { "sax", r(Role::woodwind) }, { "saxophone", r(Role::woodwind) }, { "clarinet", r(Role::woodwind) }, { "oboe", r(Role::woodwind) },
            { "lead synth", r(Role::lead) }, { "synth lead", r(Role::lead) }, { "melody", r(Role::lead) }, { "lead", r(Role::lead) }, { "hook", r(Role::lead) },
            { "synth", r(Role::synth) }, { "synths", r(Role::synth) }, { "synthesizer", r(Role::synth) }, { "synthesiser", r(Role::synth) }, { "pad", r(Role::synth) }, { "pads", r(Role::synth) }, { "arp", r(Role::synth) }, { "arpeggio", r(Role::synth) }, { "pluck", r(Role::synth) },
            { "sound effects", r(Role::effects) }, { "fx", r(Role::effects) }, { "sfx", r(Role::effects) }, { "effects", r(Role::effects) }, { "atmosphere", r(Role::effects) }, { "ambience", r(Role::effects) }, { "noise", r(Role::effects) },
            { "other", r(Role::other) }, { "others", r(Role::other) }, { "residual", r(Role::other) }, { "remainder", r(Role::other) }, { "misc", r(Role::other) },
            { "original mix", whole }, { "full mix", whole }, { "full song", whole }, { "stereo mix", whole }, { "original", whole }, { "mix", whole }, { "mixdown", whole }, { "final", whole }, { "finished", whole }, { "bounce", whole }, { "stereo", whole }, { "remaster", whole }, { "remastered", whole }, { "master", whole }, { "mastered", whole }, { "full", whole }, { "complete", whole },
            { "stem", nothing }, { "stems", nothing } };
        std::vector<std::pair<Words, int>> v; for (auto& p : list) v.push_back({ wordsOf(p.words), p.kind }); std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first.size() > b.first.size(); }); return v;
    }();
    return all;
}

struct Reading { std::vector<std::pair<int, size_t>> found; bool other = false; };       // which kinds, and where. Other: there are also words that name no part
Reading read(const Words& w) {
    Reading r; std::vector<bool> used(w.size(), false);
    for (auto& [p, kind] : phrases()) for (size_t i = 0; i + p.size() <= w.size(); i++) {
        bool same = true; for (size_t k = 0; k < p.size() && same; k++) same = !used[i + k] && w[i + k] == p[k]; if (!same) continue;
        for (size_t k = 0; k < p.size(); k++) used[i + k] = true; if (kind != nothing) r.found.push_back({ kind, i });
    }
    r.other = std::find(used.begin(), used.end(), false) != used.end();
    // "drums mix" is the drums, not the mix
    if (std::any_of(r.found.begin(), r.found.end(), [](auto& x) { return x.first < whole || x.first == band; })) std::erase_if(r.found, [](auto& x) { return x.first == whole; });
    std::stable_sort(r.found.begin(), r.found.end(), [](auto& a, auto& b) { return a.second < b.second; }); return r;
}
int kinds(const Reading& r) { std::set<int> s; for (auto& f : r.found) s.insert(f.first); return (int) s.size(); }
bool numbersOnly(const Words& w) { return std::all_of(w.begin(), w.end(), [](auto& x) { return x[0] >= '0' && x[0] <= '9'; }); }

Words without(const Words& w, const Words& front, const Words& back) {
    size_t a = 0, b = w.size(); if (w.size() >= front.size() && std::equal(front.begin(), front.end(), w.begin())) a = front.size(); if (b - a >= back.size() && std::equal(back.begin(), back.end(), w.end() - (std::ptrdiff_t) back.size())) b -= back.size();
    return { w.begin() + (std::ptrdiff_t) a, w.begin() + (std::ptrdiff_t) b };
}
std::string shown(Words w) {
    static const std::map<std::string, std::string> special { { "fx", "FX" }, { "sfx", "SFX" }, { "bgv", "BGV" }, { "gtr", "Guitar" }, { "vox", "Vocals" } };
    while (!w.empty() && w[0][0] >= '0' && w[0][0] <= '9' && w.size() > 1 && w[0] != "808") w.erase(w.begin());          // "01 Drums"
    std::string s; for (auto& x : w) { std::string t = special.count(x) ? special.at(x) : x; if (t[0] >= 'a' && t[0] <= 'z' && s.empty()) t[0] -= 32; s += (s.empty() ? "" : " ") + t; } return s;
}
std::string lastPart(const std::string& p) { const auto i = p.find_last_of('/'); return i == std::string::npos ? p : p.substr(i + 1); }
std::string endingOf(const std::string& n) { const auto i = n.rfind('.'); return i == std::string::npos || i == 0 ? "" : lower(n.substr(i)); }
std::string stemOf(const std::string& n) { const auto i = n.rfind('.'); return i == std::string::npos || i == 0 ? n : n.substr(0, i); }

} // namespace

int placeOf(Role r) { static const Role order[] = { Role::voice, Role::backing, Role::drums, Role::percussion, Role::bass, Role::guitar, Role::keys, Role::synth, Role::strings, Role::brass, Role::woodwind, Role::lead, Role::effects, Role::other }; return (int) (std::find(std::begin(order), std::end(order), r) - order); }

// the words of a title: "Blue Harbor (1)" and "Blue_Harbor stems" are the same song
static Words plain(Words w) { std::erase_if(w, [](auto& x) { return numbersOnly({ x }) || x == "stem" || x == "stems"; }); return w; }
bool sameTitle(const std::string& a, const std::string& b) { const Words x = plain(wordsOf(a)); return x == plain(wordsOf(b)) && read(x).other; }

std::vector<Known> recognise(const std::vector<std::string>& paths, const std::string& title) {
    std::vector<Known> out(paths.size()); std::vector<size_t> named; std::vector<Words> words(paths.size());
    for (size_t i = 0; i < paths.size(); i++) {
        const std::string p = lower(paths[i]), name = lastPart(p), end = endingOf(name); Known& k = out[i];
        if (p.find("__macosx/") != std::string::npos || name.empty() || name[0] == '.' || name == "thumbs.db" || name == "desktop.ini") { k.what = What::ignored; continue; }
        if (("/" + p).find("/warped/") != std::string::npos || ("/" + p).find("/backups/") != std::string::npos) { k.what = What::ignored; k.name = "stretched"; if (("/" + p).find("/backups/") != std::string::npos) k.name.clear(); continue; }
        if (end == ".json") { k.what = name == "project.json" ? What::project : name == "about.json" ? What::ignored : name == "analysis.json" ? What::analysis : What::songFile; continue; }
        if (end == ".mp3" || end == ".m4a" || end == ".aac" || end == ".ogg" || end == ".opus" || end == ".wma") { k.what = What::lossy; continue; }
        if (end == ".mid" || end == ".midi") k.what = What::notes; else if (end == ".wav" || end == ".wave" || end == ".flac") k.what = What::stem; else continue;
        { std::string f = paths[i].substr(0, paths[i].size() - lastPart(paths[i]).size()); if (!f.empty()) f.pop_back(); k.from = lastPart(f); } words[i] = wordsOf(stemOf(lastPart(paths[i]))); named.push_back(i);
    }

    // The song's title is often part of every name, and may itself hold a word like "bass". Try leaving out what pairs of
    // names share at their start or end, and keep the way of reading that gives the clearest answers.
    std::set<std::pair<Words, Words>> ways { { {}, {} } };
    for (size_t a = 0; a < named.size() && a < 40; a++) for (size_t b = a + 1; b < named.size() && b < 40; b++) {
        const Words &x = words[named[a]], &y = words[named[b]]; const size_t n = std::min(x.size(), y.size()); size_t f = 0, e = 0; while (f < n && x[f] == y[f]) f++; while (e < n - std::min(f, n) && x[x.size() - 1 - e] == y[y.size() - 1 - e]) e++;
        const Words front(x.begin(), x.begin() + (std::ptrdiff_t) f), back(x.end() - (std::ptrdiff_t) e, x.end()); ways.insert({ front, {} }); ways.insert({ front, back }); size_t only = 0; while (only < n && x[x.size() - 1 - only] == y[y.size() - 1 - only]) only++; ways.insert({ {}, Words(x.end() - (std::ptrdiff_t) only, x.end()) });
    }
    double best = -1; std::pair<Words, Words> way;
    for (auto& w : ways) {
        double score = 0; int empty = 0; for (size_t i : named) { const Words rest = without(words[i], w.first, w.second); const int k = kinds(read(rest)); if (rest.empty() || numbersOnly(rest)) { if (out[i].what == What::stem) empty++; } else if (k == 1) score += 1; else if (k > 1) score += .3; }
        if (empty == 1) score += .6; else if (empty > 1) score -= empty; // words shared by most names, and that mean nothing here, are better left out of what is shown
        const double shared = (double) std::count_if(named.begin(), named.end(), [&](size_t i) { return without(words[i], w.first, w.second).size() < words[i].size(); });
        score += (kinds(read(w.first)) + kinds(read(w.second)) == 0 ? .001 : -.001) * (double) (w.first.size() + w.second.size()) * shared / (double) std::max<size_t>(1, named.size());
        if (score > best + 1e-9) { best = score; way = w; }
    }
    for (size_t i : named) {
        Known& k = out[i]; const Words rest = without(words[i], way.first, way.second); const Reading r = read(rest);
        if (r.found.empty()) {
            const bool bare = rest.empty() || numbersOnly(rest); if (bare && k.what == What::stem && named.size() > 2) { k.what = What::whole; k.name = "Original mix"; k.sure = !rest.empty() || !way.first.empty() || !way.second.empty(); continue; }
            k.name = shown(rest.empty() ? words[i] : rest); if (k.name.size() > 40) k.name.resize(40); while (!k.name.empty() && ((unsigned char) k.name.back() & 0xc0) == 0x80) k.name.pop_back(); if (k.name.empty()) k.name = "Stem"; continue;
        }
        const int kind = r.found.back().first; k.sure = true;
        if (kind == whole) { if (k.what == What::stem) { k.what = What::whole; k.name = "Original mix"; } else k.name = "Notes"; continue; }
        if (kind == band) { if (k.what == What::stem) { k.what = What::band; k.name = "Instrumental"; } else k.name = "Notes"; continue; }
        k.role = (Role) kind; const size_t at = r.found.back().second; const bool simple = rest.size() <= 4 && kinds(r) == 1;
        if (simple) k.name = shown(rest); else { for (auto& [p, kd] : phrases()) if (kd == kind && at + p.size() <= rest.size() && std::equal(p.begin(), p.end(), rest.begin() + (std::ptrdiff_t) at)) { k.name = shown(p); break; } }
    }
    // No finished song yet? One file named after the song, or the only one that is nothing else in a complete set of stems, is it.
    // Where names do not help, the sound settles it later (Findings::whole).
    if (std::none_of(out.begin(), out.end(), [](auto& k) { return k.what == What::whole; })) {
        std::vector<size_t> unsure; int stems = 0; bool complete = false; std::set<Words> titles;
        if (const Words t = plain(wordsOf(title)); !t.empty()) titles.insert(t); for (size_t i : named) { std::string p = paths[i]; for (auto at = p.rfind('/'); at != std::string::npos; at = p.rfind('/')) { p.resize(at); if (const Words t = plain(wordsOf(titleFrom(lastPart(p)))); !t.empty()) titles.insert(t); } if (out[i].what != What::stem && out[i].what != What::band) continue; if (!out[i].sure) unsure.push_back(i); else { stems++; complete = complete || out[i].what == What::band || out[i].role == Role::other; } }
        std::vector<size_t> is; for (size_t i : unsure) if (titles.count(plain(words[i]))) is.push_back(i); if (is.empty()) for (size_t i : named) if ((out[i].what == What::stem || out[i].what == What::band) && out[i].sure && sameTitle(stemOf(lastPart(paths[i])), title)) { is.push_back(i); stems--; } if (is.empty() && unsure.size() == 1 && stems >= 3 && complete) is = unsure; if (is.size() == 1 && stems >= 2) { auto& k = out[is[0]]; k.what = What::whole; k.name = "Original mix"; }
    }
    // The same names again in another folder: another split of the same song.
    std::map<std::string, std::vector<size_t>> folders; for (size_t i : named) if (out[i].what == What::stem || out[i].what == What::band) { const auto cut = paths[i].find_last_of('/'); folders[cut == std::string::npos ? "" : paths[i].substr(0, cut)].push_back(i); }
    if (folders.size() > 1) {
        const auto finer = [](const std::string& f) { return lower(f).find("finer") != std::string::npos; }; auto first = folders.begin();
        for (auto f = folders.begin(); f != folders.end(); ++f) if (finer(f->first) != finer(first->first) ? finer(first->first) : f->second.size() > first->second.size()) first = f;
        std::set<std::string> have; for (size_t i : first->second) have.insert(out[i].name); int sets = 0;
        for (auto f = folders.begin(); f != folders.end(); ++f) { if (f == first) continue; const auto same = (size_t) std::count_if(f->second.begin(), f->second.end(), [&](size_t i) { return have.count(out[i].name) > 0; }); if (same * 2 >= f->second.size() || (same && finer(f->first))) { sets++; for (size_t i : f->second) out[i].set = sets; } else for (size_t i : f->second) have.insert(out[i].name); }
    }
    // two parts with the same name get numbers
    for (What what : { What::stem, What::notes }) { std::map<std::pair<int, std::string>, int> seen; for (auto& k : out) if (k.what == what) if (const int n = ++seen[{ k.set, k.name }]; n > 1) k.name += " " + std::to_string(n); }
    return out;
}

std::string titleFrom(const std::string& name) {
    std::string s; for (char c : name) s += c == '_' ? ' ' : c;
    // Google Drive packs a folder as "Song-20261227T043651Z-1-001.zip": the moment and the numbers are not part of the name
    for (size_t i = s.find('-'); i != std::string::npos; i = s.find('-', i + 1)) {
        const auto digits = [&](size_t from, size_t n) { if (from + n > s.size()) return false; for (size_t k = from; k < from + n; k++) if (!std::isdigit((unsigned char) s[k])) return false; return true; };
        if (i + 17 <= s.size() && digits(i + 1, 8) && s[i + 9] == 'T' && digits(i + 10, 6) && s[i + 16] == 'Z' && s.find_first_not_of("0123456789-", i + 17) == std::string::npos) { s.resize(i); if (lower(s) == "drive-download") s.clear(); break; }
    }
    for (bool again = true; again;) {
        again = false; while (!s.empty() && (s.back() == ' ' || s.back() == '-' || s.back() == '.')) { s.pop_back(); }
        const std::string l = lower(s);
        for (const char* w : { "(stems)", "[stems]", " stems", "-stems", " stem", " wav", " flac", " (wav)", " (flac)", " wavs", " all", " multitrack", " multitracks", " tracks" }) { const std::string e = w; if (l.size() > e.size() && l.compare(l.size() - e.size(), e.size(), e) == 0) { s.resize(s.size() - e.size()); again = true; break; } }
        if (!again && s.size() > 4 && s.back() == ')') { const auto i = s.rfind(" ("); if (i != std::string::npos && i > 0 && s.find_first_not_of("0123456789", i + 2) == s.size() - 1 && s.size() - i < 6) { s.resize(i); again = true; } }        // "Song (1)": a second download
    }
    const std::string l = lower(s); return l == "stems" || l == "out" || l == "originals" || l == "export" || l == "downloads" ? "" : s;
}

std::string titleFrom(const std::vector<std::string>& paths) {
    // the start that most names share, cut back to a whole word
    std::string best; size_t most = 1; std::vector<std::string> names; for (auto& p : paths) names.push_back(stemOf(lastPart(p)));
    for (size_t a = 0; a < names.size() && a < 40; a++) for (size_t b = a + 1; b < names.size() && b < 40; b++) {
        size_t n = 0; while (n < names[a].size() && n < names[b].size() && names[a][n] == names[b][n]) n++;
        const auto inside = [&](const std::string& s) { return n < s.size() && (std::isalnum((unsigned char) s[n]) || (unsigned char) s[n] >= 128); }; if (inside(names[a]) || inside(names[b])) while (n > 0 && (std::isalnum((unsigned char) names[a][n - 1]) || (unsigned char) names[a][n - 1] >= 128)) n--;
        std::string s = names[a].substr(0, n); while (!s.empty() && !(std::isalnum((unsigned char) s.back()) || (unsigned char) s.back() >= 128 || s.back() == ')' || s.back() == '!' || s.back() == '?')) s.pop_back();
        const auto w = wordsOf(s); if (w.empty() || numbersOnly(w) || kinds(read(w)) >= (int) w.size()) continue; const size_t sharing = (size_t) std::count_if(names.begin(), names.end(), [&](auto& x) { return x.compare(0, s.size(), s) == 0; });
        if (sharing > most || (sharing == most && s.size() > best.size())) { most = sharing; best = s; }
    }
    return titleFrom(best);
}

} // namespace wb
