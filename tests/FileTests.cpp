// Recordings: every kind of WAV and FLAC is read exactly, and kept exactly.
#include "Check.h"
#include "FlacFile.h"
#include "PartAudio.h"
#include "PartEffects.h"

#include <cstring>
#include <sstream>

using namespace wb;
namespace fs = std::filesystem;

namespace {
struct Folder { fs::path at; Folder() : at(fs::temp_directory_path() / ("workbench files " + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) { fs::create_directories(at); } ~Folder() { std::error_code e; fs::remove_all(at, e); } };
struct Listed { std::string name; double rate; int channels, bits; int64_t frames; };
std::vector<Listed> flacs() { std::vector<Listed> v; std::istringstream s(readText(TEST_DATA "/flac/list.txt")); Listed l; std::string md5; while (s >> l.name >> l.rate >> l.channels >> l.bits >> l.frames >> md5) v.push_back(l); return v; }
fs::path flac(const std::string& n) { return fs::path(TEST_DATA "/flac") / (n + ".flac"); }
bool refused(const fs::path& p) { try { readFlac(p, [](int, const int32_t*, int) {}); return false; } catch (const WavError&) { return true; } }
}

TEST("Recordings: FLAC files are read exactly") {
    const auto all = flacs(); CHECK(all.size() >= 10); std::string how;
    for (auto& l : all) {
        const WavInfo i = readFlacInfo(flac(l.name)); CHECK(i.rate == l.rate && i.channels == l.channels && i.bits == l.bits && i.frames == l.frames);
        int64_t n = 0; readFlac(flac(l.name), [&](int c, const int32_t*, int k) { if (c == 0) n += k; }); CHECK(n == l.frames);         // the fingerprint inside is checked while reading
    }
}

TEST("Recordings: a damaged FLAC file is always noticed") {
    Folder f; const std::string good = readText(flac("sixteen-stereo")); const fs::path p = f.at / "bad.flac"; int noticed = 0, tried = 0;
    const auto write = [&](const std::string& s) { std::ofstream(p, std::ios::binary) << s; };
    for (size_t at = 42; at < good.size(); at += good.size() / 60) { std::string s = good; s[at] = (char) (s[at] ^ 0x10); write(s); if (at < 86) continue; tried++; noticed += refused(p); }
    CHECK(tried > 40 && noticed == tried);
    for (double part : { .1, .5, .95 }) { write(good.substr(0, (size_t) ((double) good.size() * part))); CHECK(refused(p)); }
    write("not sound at all"); CHECK(refused(p)); write(""); CHECK(refused(p));
    std::string none = good; for (size_t i = 0; i < 16; i++) none[26 + i] = 0;                                 // no fingerprint: every block has its own check
    write(none); CHECK(!refused(p)); none[none.size() / 2] ^= 4; write(none); CHECK(refused(p));
}

TEST("Recordings: kept in memory without losing anything") {
    Folder f; Random r(4); const int n = 70001; Samples l((size_t) n), q((size_t) n); for (int i = 0; i < n; i++) { l[(size_t) i] = (float) (r.next() * 1.8 - .9); q[(size_t) i] = (float) (r.next() * .5); }
    for (const Depth d : { Depth::bits16, Depth::bits24, Depth::bits32 }) for (const int channels : { 1, 2 }) {
        const fs::path p = f.at / "a.wav"; { WavWriter w(p, 44100, d, n, channels); w.write(l.data(), q.data(), n); w.close(); }
        const WavAudio plain = readWav(p); const auto a = readRecording(p); CHECK(a->length() == n && a->rate == 44100 && a->oneChannel() == (channels == 1) && a->origin == Origin::recording);
        CHECK(a->bytes() == (size_t) (n * channels * (d == Depth::bits16 ? 2 : d == Depth::bits24 ? 3 : 4)));
        for (int c = 0; c < channels; c++) for (const auto& [from, count] : { std::pair { 0, n }, { 12345, 257 }, { n - 1, 1 } }) { Samples room((size_t) count); const float* x = a->read(c, from, count, room.data()); CHECK(std::memcmp(x, plain.channels[(size_t) c].data() + from, (size_t) count * 4) == 0); }
        CHECK_NEAR(loudness(*a), loudness(plain.channels.front().data(), plain.channels.back().data(), n, { 44100 }), 1e-9);
        float top = 0; for (int i = 256 * 100; i < 256 * 101; i++) for (auto& c : plain.channels) top = std::max(top, c[(size_t) i]); CHECK_NEAR(a->outline.points[100].high / 32767., top, 1e-4);
    }
    { const fs::path p = f.at / "same.wav"; WavWriter w(p, 48000, Depth::bits32, n, 2); w.write(l.data(), l.data(), n); w.close(); CHECK(readRecording(p)->oneChannel()); }
    for (auto& l2 : flacs()) { const auto a = readRecording(flac(l2.name)); CHECK(a->length() == l2.frames); if (l2.name == "eight-bits") { float x; a->read(0, 50, 1, &x); CHECK(x == std::round(x * 128) / 128 && x != 0); } }
}

TEST("Recordings: the time written in a WAV by its maker is read") {
    Folder f; const fs::path p = f.at / "t.wav"; { WavWriter w(p, 48000, Depth::bits24, 100); Samples z(100); w.write(z.data(), z.data(), 100); w.close(); }
    CHECK(readWavInfo(p).stamp == -1); std::string s = readText(p), more("bext\x5a\x02\0\0", 8); more += std::string(602, '\0'); const uint64_t at = 172800000ull; std::memcpy(more.data() + 8 + 338, &at, 8);
    s.insert(12, more); std::ofstream(p, std::ios::binary) << s; CHECK(readWavInfo(p).stamp == 172800000); CHECK(readWavInfo(p).frames == 100);
}
