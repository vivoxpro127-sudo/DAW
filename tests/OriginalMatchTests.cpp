// Every built-in sound must be exactly what the original engine.js makes at 48,000, down to the last digit.
// tests/data/fingerprints.txt was made by running the original itself: see tools/reference.
#include "Check.h"
#include "FinalLevel.h"
#include "Json.h"
#include "PartBuilder.h"
#include "Room.h"
#include "WavFile.h"
#include "Zip.h"

#include <map>

using namespace wb;

std::vector<Note> notesFrom(const Json& list) {
    std::vector<Note> o;
    for (auto& n : list.list()) o.push_back({ n[0].number(), n[1].number(), n[2].number(), n[3].number(), n[4].text() });
    return o;
}
static std::string print(const Samples& s) { char b[12]; std::snprintf(b, sizeof b, "%08x", checksum(s.data(), s.size() * 4)); return b; }
static const Json& phrases() { static const Json j = Json::parse(readText(TEST_DATA "/phrases.json")); return j; }

TEST("Sounds: identical to the original at 48,000") {
    std::ifstream f(TEST_DATA "/fingerprints.txt"); std::string line; int parts = 0;
    std::shared_ptr<PartAudio> stereo;
    while (std::getline(f, line)) {
        std::istringstream s(line); std::string kind, a, b, c, d; s >> kind >> a >> b >> c >> d;
        const auto build = [&](const std::string& sound, const std::string& phrase) {
            PartRequest q; q.sound = sound; q.bpm = phrases()["bpm"].number(); q.seconds = phrases()["seconds"].number(); q.placement = Placement::original;
            q.notes = std::make_shared<std::vector<Note>>(notesFrom(phrases()["phrases"][phrase])); return buildPart(q);
        };
        if (kind == "part") {
            const auto p = build(a, b); parts++;
            if (print(p->left) != c || (p->right.empty() ? std::string("-") : print(p->right)) != d) fail(__FILE__, __LINE__, "%s with the phrase \"%s\" differs from the original", a.c_str(), b.c_str());
        } else if (kind == "pump") CHECK_SAME(print(pumpCurve(notesFrom(phrases()["phrases"]["drums"]), phrases()["bpm"].number(), phrases()["seconds"].number(), 8000)), a);
        else if (kind == "room") { const Hit r = makeRoom(1.5, 11, {}); CHECK_SAME(print(r.left), a); CHECK_SAME(print(r.right), b); }
        else if (kind == "final") {
            stereo = build("syn-bright", "chords"); Samples l = stereo->left, r = stereo->right; for (auto& v : l) v = (float) (v * 3.0); for (auto& v : r) v = (float) (v * 3.0);
            finalLevel(l, r, {}); CHECK_SAME(print(l), a); CHECK_SAME(print(r), b);
        } else if (kind == "wav") {
            std::vector<uint8_t> bytes; WavWriter w([&](const uint8_t* p, size_t n) { bytes.insert(bytes.end(), p, p + n); }, 48000, Depth::bits24, stereo->length());
            for (int i = 0; i < stereo->length(); i += 1000) w.write(stereo->left.data() + i, stereo->right.data() + i, (int) std::min<int64_t>(1000, stereo->length() - i));
            char h[12]; std::snprintf(h, sizeof h, "%08x", checksum(bytes.data(), bytes.size())); CHECK_SAME(h, a);
            CHECK(bytes.size() == WavWriter::fileSize(Depth::bits24, stereo->length()));
        } else if (kind == "loudness") CHECK_NEAR(loudness(stereo->left.data(), stereo->right.data(), stereo->length(), {}), std::stod(a), 0);
    }
    CHECK(parts == 42); CHECK(recipes().size() == 26);
}
