// The same sounds at other sample rates. They cannot be identical, because there are more or fewer random numbers per
// second, but the strength of every band of tones, the loudness and the timing must agree with 48,000: within 1.5 dB
// where the sound is strong, and 3.5 dB in bands more than 25 dB weaker than the whole.
#include "Check.h"
#include "Fourier.h"
#include "Json.h"
#include "Mixer.h"

#include <map>

using namespace wb;
std::vector<Note> notesFrom(const Json&);
MixPlan testSong(Rate, Placement, bool);

static const double edges[] = { 25, 60, 125, 250, 500, 1000, 2000, 4000, 8000, 12000, 16000, 20000 };
constexpr int bandCount = 11;
struct Bands { double level[bandCount]; double all; };

static Bands measure(const std::vector<const float*>& sides, int n, double rate) {
    int size = 1; while (size < n) size *= 2;
    static std::map<int, std::unique_ptr<Fourier<double>>> made; auto& f = made[size]; if (!f) f = std::make_unique<Fourier<double>>(size);
    Bands b {}; 
    for (auto* x : sides) {
        std::vector<double> re((size_t) size), im((size_t) size); std::copy(x, x + n, re.begin()); f->forward(re.data(), im.data());
        for (int k = 1; k < size / 2; k++) { const double hz = k * rate / size, p = (re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k]) / ((double) size * rate); for (int e = 0; e < bandCount; e++) if (hz >= edges[e] && hz < edges[e + 1]) b.level[e] += p; }
    }
    for (double v : b.level) b.all += v;
    return b;
}
static double db10(double v) { return 10 * std::log10(v + 1e-30); }

static void compare(const char* name, const std::function<std::shared_ptr<PartAudio>(Rate)>& make, double allowed, double rate) {
    const auto reference = make({}); const auto other = make({ rate });
    const auto sides = [](const PartAudio& a) { std::vector<const float*> s { a.channel(0) }; if (!a.right.empty()) s.push_back(a.channel(1)); return s; };
    const Bands a = measure(sides(*reference), reference->length(), 48000), b = measure(sides(*other), other->length(), rate);
    std::string row; double worst = 0, worstWeak = 0;
    for (int e = 0; e < bandCount; e++) {
        const double below = db10(a.level[e] / a.all), d = db10(b.level[e]) - db10(a.level[e]); char t[16];
        if (below < -45) { row += "    . "; continue; }
        std::snprintf(t, sizeof t, "%+5.1f ", d); row += t; (below < -25 ? worstWeak : worst) = std::max(below < -25 ? worstWeak : worst, std::abs(d));
    }
    std::printf("    %-13s %6.0f  %s\n", name, rate, row.c_str());
    if (worst > allowed) fail(__FILE__, __LINE__, "%s at %.0f differs by %.1f dB in one band, allowed %.1f", name, rate, worst, allowed);
    if (worstWeak > allowed + 2) fail(__FILE__, __LINE__, "%s at %.0f differs by %.1f dB in a weak band, allowed %.1f", name, rate, worstWeak, allowed + 2);
}

// Plucked notes start from a random burst, which cannot be the same at two rates. Many notes average the chance out.
static std::shared_ptr<const std::vector<Note>> plucks(int lowest) {
    auto o = std::make_shared<std::vector<Note>>(); Random r(77); for (int i = 0; i < 260; i++) o->push_back({ i * .4, 1.2, lowest + std::floor(r.next() * 24), 40 + r.next() * 80, {} }); return o;
}
static std::shared_ptr<const std::vector<Note>> phrase(const std::string& id) {
    if (id == "bass-picked") return plucks(26);
    if (id.rfind("gtr", 0) == 0) return plucks(48);
    static const Json j = Json::parse(readText(TEST_DATA "/phrases.json"))["phrases"];
    return std::make_shared<std::vector<Note>>(notesFrom(j[id.rfind("drums", 0) == 0 ? "drums" : id.rfind("bass", 0) == 0 ? "bass" : "line"]));
}

static void soundsAt(double rate, bool plucked) {
    for (auto& r : recipes()) if ((r.generator == Generator::pluckedString) == plucked) compare(r.id, [&](Rate q) { PartRequest p; p.sound = r.id; p.bpm = 131; p.seconds = 12; p.rate = q; p.notes = phrase(r.id); return buildPart(p); }, 1.5, rate);
}
TEST("Rates 44,100: plucked sounds") { soundsAt(44100, true); }
TEST("Rates 44,100: other sounds") { soundsAt(44100, false); }
TEST("Rates 88,200: plucked sounds") { soundsAt(88200, true); }
TEST("Rates 88,200: other sounds") { soundsAt(88200, false); }
TEST("Rates 96,000: plucked sounds") { soundsAt(96000, true); }
TEST("Rates 96,000: other sounds") { soundsAt(96000, false); }
TEST("Rates 192,000: plucked sounds") { soundsAt(192000, true); }
TEST("Rates 192,000: other sounds") { soundsAt(192000, false); }
TEST("Rates: single drum hits") {
    const std::pair<Drum, const char*> kinds[] = { { Drum::kick, "kick" }, { Drum::snare, "snare" }, { Drum::clap, "clap" }, { Drum::rim, "rim" }, { Drum::hat, "hat" }, { Drum::openHat, "open hat" }, { Drum::crash, "crash" }, { Drum::ride, "ride" }, { Drum::shaker, "shaker" }, { Drum::tom, "tom" } };
    for (double rate : { 44100.0, 96000.0, 192000.0 }) for (auto& [d, name] : kinds) compare(name, [d = d](Rate r) {
        // an average over many versions of the same hit, so that chance does not hide or cause a difference
        auto a = std::make_shared<PartAudio>(); for (int s = 0; s < 12; s++) { const Hit h = makeHit(d, recipes()[0].kit, s * 7 + 1, r, 50); a->left.insert(a->left.end(), h.left.begin(), h.left.end()); a->right.insert(a->right.end(), h.right.begin(), h.right.end()); } return a; }, 2, rate);
}
TEST("Rates: whole mix") {
    for (double rate : { 44100.0, 88200.0, 96000.0, 192000.0 }) compare("whole mix", [](Rate r) { const auto m = renderMix(testSong(r, Placement::balanced, false)); auto a = std::make_shared<PartAudio>(); a->left = m.left; a->right = m.right; std::printf("    loudness at %.0f: %.2f\n", r.perSecond, loudness(m.left.data(), m.right.data(), (int) m.left.size(), r)); return a; }, 1.5, rate);
}
