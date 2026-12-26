// The mixer against the real browser. The browser's own results are made by tools/reference/browser-mix.js.
#include "Check.h"
#include "Json.h"
#include "Mixer.h"
#include "WavFile.h"

using namespace wb;
std::vector<Note> notesFrom(const Json&);

MixPlan testSong(Rate rate, Placement placement, bool browserPump) {
    const Json song = Json::parse(readText(TEST_DATA "/mix-song.json")), phrases = Json::parse(readText(TEST_DATA "/phrases.json"))["phrases"];
    const double bpm = song["bpm"].number(), seconds = song["seconds"].number();
    MixPlan plan; plan.rate = rate; plan.seconds = seconds;
    for (auto& t : song["tracks"].list()) {
        PartRequest q; q.bpm = bpm; q.seconds = seconds; q.rate = rate; q.placement = placement;
        StripSettings s; s.volume = t["vol"].number(); s.tone = t["bright"].number(); s.space = t["space"].number(); s.pump = t["pump"].number();
        if (t.has("audio")) {
            q.sound = "key-bell"; q.notes = std::make_shared<std::vector<Note>>(notesFrom(phrases["line"]));
            auto a = buildPart(q); for (auto* c : { &a->left, &a->right }) for (auto& v : *c) v = (float) (v * .3);
            s.volume += kPartLoudness - roundHalfUp(loudness(a->left.data(), a->right.data(), a->length(), rate) * 10) / 10;
            plan.parts.push_back({ { { a } }, s });
        } else {
            q.sound = t["sound"].text(); q.notes = std::make_shared<std::vector<Note>>(notesFrom(phrases[t["notes"].text()]));
            if (t["role"].text() == "drums") plan.pump = browserPump ? std::make_shared<Pump>(Pump::likeTheBrowser(pumpCurve(*q.notes, bpm, seconds, 8000), 8000, rate)) : std::make_shared<Pump>(*q.notes, bpm, rate);
            plan.parts.push_back({ { { buildPart(q) } }, s });
        }
    }
    return plan;
}

// what is left after subtracting one from the other, in dB compared with the sound itself
static double leftOver(const Samples& a, const Samples& b, size_t from, size_t to, int64_t shift = 0) {
    double d = 0, s = 0; for (size_t i = from; i < to; i++) { const double y = b[(size_t) ((int64_t) i + shift)], v = a[i] - y; d += v * v; s += y * y; }
    return 10 * std::log10((d + 1e-30) / (s + 1e-30));
}

TEST("Mix: first 4 seconds match the real browser") {
    const auto b = readWav(std::filesystem::path(TEST_DATA "/browser-mix-4s.wav")); const auto o = renderMix(testSong({}, Placement::original, true), -1, nullptr, true);
    // With the browser's own rounding of logarithms this is -127 dB. That rounding varies between computers, so the
    // engine uses its own fixed maths instead, which costs about 0.0003 dB.
    for (int c = 0; c < 2; c++) { const double d = leftOver(c ? o.right : o.left, b.channels[(size_t) c], 0, 4 * 48000, 576); std::printf("    left over %.1f dB\n", d); CHECK(d < -75); }
}

TEST("Mix: every part and the whole song match the real browser") {
    const std::filesystem::path folder = SOURCE_DIR "/reference/browser";
    if (!std::filesystem::exists(folder)) { std::printf("    skipped: no browser reference here (see tools/reference/browser-mix.js)\n"); return; }
    const MixPlan plan = testSong({}, Placement::original, true);
    // Up to the moment the parts end, the match is as close as the numbers allow. After it the browser drops the last
    // thousandth of a second of the tone filter's ringing, so the fading echo differs very slightly (about 55 dB down).
    const size_t end = 8 * 48000;
    for (int i = 0; i < (int) plan.parts.size(); i++) {
        const auto b = readWav(folder / ("browser-part-" + std::to_string(i) + ".wav")); const auto o = renderMix(plan, i, nullptr, true);
        CHECK(b.info.frames == (int64_t) o.left.size());
        const double l = leftOver(o.left, b.channels[0], 0, end), r = leftOver(o.right, b.channels[1], 0, end), tail = leftOver(o.left, b.channels[0], end, o.left.size());
        std::printf("    part %d: left over %.1f dB and %.1f dB, fading echo %.1f dB\n", i, l, r, tail); CHECK(l < -120 && r < -120 && tail < -50);
    }
    const auto b = readWav(folder / "browser-mix.wav"); const auto o = renderMix(plan, -1, nullptr, true); const size_t n = o.left.size() - 576;
    for (int c = 0; c < 2; c++) {
        const auto &x = c ? o.right : o.left, &y = b.channels[(size_t) c];
        const double d = leftOver(x, y, 0, end, 576), tail = leftOver(x, y, end, n, 576);
        std::printf("    whole mix: left over %.1f dB, fading echo %.1f dB\n", d, tail); CHECK(d < -75 && tail < -45);
    }
    const auto w = renderMix(plan);
    std::printf("    with settled compressors: first 0.05 s %.1f dB, 0.05-0.5 s %.1f dB, 0.5-2 s %.1f dB, rest %.1f dB\n", leftOver(w.left, b.channels[0], 0, 2400, 576), leftOver(w.left, b.channels[0], 2400, 24000, 576), leftOver(w.left, b.channels[0], 24000, 96000, 576), leftOver(w.left, b.channels[0], 96000, end, 576));
    double a1 = 0, a2 = 0; for (size_t i = 0; i < 2400; i++) { a1 = std::max(a1, (double) std::abs(w.left[i])); a2 = std::max(a2, (double) std::abs(b.channels[0][i + 576])); }
    std::printf("    peak of the first 0.05 s: settled %.1f dB, browser file %.1f dB\n", toDb(a1), toDb(a2));
}
