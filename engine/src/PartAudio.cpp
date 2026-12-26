#include "PartAudio.h"
#include "PartEffects.h"
#include "FlacFile.h"

#include <cstring>

namespace wb {

void HeldChannel::prepare(int b, int64_t n) { bits = b; size = n; if (b == 16) small.resize((size_t) n); else if (b == 24) middle.resize((size_t) n * 3); else full.resize((size_t) n); }
void HeldChannel::put(int64_t at, const int32_t* v, int n) {
    if (bits == 16) for (int i = 0; i < n; i++) small[(size_t) (at + i)] = (int16_t) v[i];
    else if (bits == 24) { uint8_t* t = middle.data() + at * 3; for (int i = 0; i < n; i++, t += 3) { t[0] = (uint8_t) v[i]; t[1] = (uint8_t) (v[i] >> 8); t[2] = (uint8_t) (v[i] >> 16); } }
    else for (int i = 0; i < n; i++) full[(size_t) (at + i)] = (float) (v[i] / 2147483648.0);
}
void HeldChannel::put(int64_t at, const float* v, int n) { std::memcpy(full.data() + at, v, (size_t) n * 4); }
void HeldChannel::read(int64_t from, int n, float* to) const {
    if (bits == 16) { const int16_t* s = small.data() + from; for (int i = 0; i < n; i++) to[i] = (float) s[i] * (1.f / 32768); }
    else if (bits == 24) { const uint8_t* s = middle.data() + from * 3; for (int i = 0; i < n; i++, s += 3) to[i] = (float) ((int32_t) ((uint32_t) s[0] << 8 | (uint32_t) s[1] << 16 | (uint32_t) s[2] << 24) >> 8) * (1.f / 8388608); }
    else std::memcpy(to, full.data() + from, (size_t) n * 4);
}

WavInfo readRecordingInfo(const std::filesystem::path& p) { return isFlac(p) ? readFlacInfo(p) : readWavInfo(p); }

std::shared_ptr<PartAudio> readRecording(const std::filesystem::path& p, BuildControl* control) {
    const WavInfo info = readRecordingInfo(p); if (info.channels > 2) throw WavError("This recording has " + std::to_string(info.channels) + " channels. The program uses one or two.");
    auto a = std::make_shared<PartAudio>(); a->rate = info.rate; a->origin = Origin::recording; a->held.resize((size_t) info.channels);
    // 8 and 12-bit files fit in 16, and 20-bit files in 24, by moving every number up by the same amount
    const int bits = info.decimals || info.bits > 24 ? 32 : info.bits > 16 ? 24 : 16, up = info.decimals ? 0 : bits - info.bits;
    for (auto& h : a->held) h.prepare(bits, info.frames);
    a->outline.points.assign((size_t) ((info.frames + Outline::stretch - 1) / Outline::stretch), { 32767, -32768 });
    const auto draw = [&](int64_t at, float v) { auto& q = a->outline.points[(size_t) (at / Outline::stretch)]; const auto x = (int16_t) clampTo(v * 32767.f, -32768, 32767); q.low = std::min(q.low, x); q.high = std::max(q.high, x); };
    const double unit = bits == 16 ? 32768 : bits == 24 ? 8388608 : 2147483648.0; std::vector<int64_t> at((size_t) info.channels, 0);
    const auto whole = [&](int c, const int32_t* v, int n) {
        int64_t& t = at[(size_t) c]; n = (int) std::min<int64_t>(n, info.frames - t); static thread_local std::vector<int32_t> moved; if (up) { moved.resize((size_t) n); for (int i = 0; i < n; i++) moved[(size_t) i] = (int32_t) ((uint32_t) v[i] << up); v = moved.data(); }
        a->held[(size_t) c].put(t, v, n); for (int i = 0; i < n; i++) draw(t + i, (float) (v[i] / unit)); t += n;
    };
    if (isFlac(p)) readFlac(p, whole, control);
    else readWavBlocks(p, whole, [&](int c, const float* v, int n) { int64_t& t = at[(size_t) c]; a->held[(size_t) c].put(t, v, n); for (int i = 0; i < n; i++) draw(t + i, v[i]); t += n; }, control);
    if (a->held.size() == 2 && a->held[0] == a->held[1]) a->held.pop_back();                 // two equal channels are kept once
    return a;
}

double loudness(const PartAudio& a) {
    const auto n = (int) a.length(); if (a.held.empty()) return loudness(a.channel(0), a.channel(1), n, { a.rate });
    Samples l((size_t) n), r; a.read(0, 0, n, l.data()); if (!a.oneChannel()) { r.resize((size_t) n); a.read(1, 0, n, r.data()); }
    return loudness(l.data(), r.empty() ? l.data() : r.data(), n, { a.rate });
}

} // namespace wb
