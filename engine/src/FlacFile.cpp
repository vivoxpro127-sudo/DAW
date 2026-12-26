#include "FlacFile.h"

#include <array>
#include <bit>
#include <cstring>
#include <fstream>

namespace wb {
namespace {

using Bytes = std::vector<uint8_t>;
[[noreturn]] void damaged() { throw WavError("This FLAC file is damaged."); }

// The usual MD5, which FLAC files carry as proof of their contents.
class Md5 {
public:
    void add(const uint8_t* d, size_t n) {
        total += n;
        while (n) { const size_t m = std::min(n, sizeof part - have); std::memcpy(part + have, d, m); have += m; d += m; n -= m; if (have == sizeof part) { block(part); have = 0; } }
    }
    std::array<uint8_t, 16> finish() {
        const uint64_t bits = total * 8; const uint8_t one = 0x80, zero = 0; add(&one, 1); while (have != 56) add(&zero, 1);
        uint8_t l[8]; for (int i = 0; i < 8; i++) l[i] = (uint8_t) (bits >> (8 * i)); add(l, 8);
        std::array<uint8_t, 16> o; for (int i = 0; i < 16; i++) o[(size_t) i] = (uint8_t) (h[i / 4] >> (8 * (i % 4))); return o;
    }
private:
    void block(const uint8_t* p) {
        static const std::array<uint32_t, 64> k = [] { std::array<uint32_t, 64> t {}; for (int i = 0; i < 64; i++) t[(size_t) i] = (uint32_t) (uint64_t) std::floor(std::abs(fdlibm::sin(i + 1.)) * 4294967296.0); return t; }();
        static const int turn[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
        uint32_t w[16]; for (int i = 0; i < 16; i++) w[i] = (uint32_t) p[i * 4] | (uint32_t) p[i * 4 + 1] << 8 | (uint32_t) p[i * 4 + 2] << 16 | (uint32_t) p[i * 4 + 3] << 24;
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        for (int i = 0; i < 64; i++) {
            const int r = i / 16; const uint32_t f = r == 0 ? (b & c) | (~b & d) : r == 1 ? (d & b) | (~d & c) : r == 2 ? b ^ c ^ d : c ^ (b | ~d);
            const int g = r == 0 ? i : r == 1 ? (5 * i + 1) % 16 : r == 2 ? (3 * i + 5) % 16 : 7 * i % 16;
            const uint32_t s = a + f + k[(size_t) i] + w[g]; a = d; d = c; c = b; b += std::rotl(s, turn[r][i % 4]);
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    }
    uint32_t h[4] { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 }; uint8_t part[64] {}; size_t have = 0; uint64_t total = 0;
};

// Reads numbers of any width, the largest bit first.
class Bits {
public:
    Bits(const uint8_t* d, size_t n) : data(d), size(n) {}
    uint32_t take(int n) { if (n == 0) return 0; if (n > 32) damaged(); fill(n); const auto v = (uint32_t) (store >> (64 - n)); store <<= n; left -= n; return v; }
    int64_t takeSigned(int n) { if (n == 0) return 0; if (n == 33) { const int64_t top = takeSigned(17); return top * 65536 + take(16); } const uint32_t v = take(n); return n == 32 ? (int32_t) v : (int64_t) ((int32_t) (v << (32 - n)) >> (32 - n)); }
    uint32_t zeros() {                              // how many zeros come before the next one
        uint32_t n = 0;
        for (;;) { fill(1); const int z = store ? std::countl_zero(store) : 64; if (z < left) { store = z == 63 ? 0 : store << (z + 1); left -= z + 1; return n + (uint32_t) z; } n += (uint32_t) left; store = 0; left = 0; if (n > 1u << 28) damaged(); }
    }
    void toWholeByte() { const int odd = left % 8; store <<= odd; left -= odd; }
    size_t place() const { return at - (size_t) (left / 8); }
private:
    void fill(int n) { while (left <= 56 && at < size) { store |= (uint64_t) data[at++] << (56 - left); left += 8; } if (left < n) throw WavError("This FLAC file is damaged: it ends too early."); }
    const uint8_t* data; size_t size, at = 0; uint64_t store = 0; int left = 0;
};

struct Stream { WavInfo info; int largestBlock = 0; std::array<uint8_t, 16> print {}; size_t frames = 0; };

// what comes before the sound. The file may start with a tag that does not belong to FLAC, which is skipped.
Stream parse(const Bytes& d, uint64_t wholeSize) {
    size_t at = 0;
    if (d.size() >= 10 && d[0] == 'I' && d[1] == 'D' && d[2] == '3') at = 10 + ((size_t) d[6] << 21 | (size_t) d[7] << 14 | (size_t) d[8] << 7 | d[9]);
    if (at + 42 > d.size() || std::memcmp(d.data() + at, "fLaC", 4) != 0) throw WavError("This is not a FLAC file.");
    at += 4; Stream s; bool found = false;
    for (;;) {
        if (at + 4 > d.size()) { if (d.size() < wholeSize && found) return s; throw WavError("This FLAC file is damaged: it ends too early."); }
        const bool last = d[at] & 128; const int kind = d[at] & 127; const size_t n = (size_t) d[at + 1] << 16 | (size_t) d[at + 2] << 8 | d[at + 3]; at += 4;
        if (kind == 0) {
            if (n < 34 || at + 34 > d.size()) damaged();
            const uint8_t* p = d.data() + at; s.largestBlock = p[2] << 8 | p[3]; s.info.rate = p[10] << 12 | p[11] << 4 | p[12] >> 4; s.info.channels = (p[12] >> 1 & 7) + 1; s.info.bits = ((p[12] & 1) << 4 | p[13] >> 4) + 1;
            s.info.frames = (int64_t) (p[13] & 15) << 32 | (int64_t) p[14] << 24 | p[15] << 16 | p[16] << 8 | p[17]; std::memcpy(s.print.data(), p + 18, 16); found = true;
            if (s.info.rate < 1 || s.info.bits < 4) damaged();
        }
        at += n; if (last) break;
    }
    if (!found) damaged(); s.frames = at; return s;
}

Bytes readFile(const std::filesystem::path& p, uint64_t most, uint64_t* whole) {
    std::ifstream f(p, std::ios::binary | std::ios::ate); if (!f) throw WavError("The file could not be opened.");
    const auto size = (uint64_t) f.tellg(); if (whole) *whole = size; Bytes d((size_t) std::min(size, most)); f.seekg(0); f.read((char*) d.data(), (std::streamsize) d.size());
    if (!f) throw WavError("This FLAC file could not be read. The disk or folder may no longer be there."); return d;
}

uint16_t check16(const uint8_t* p, size_t n) {
    static const std::array<uint16_t, 256> t = [] { std::array<uint16_t, 256> o {}; for (int i = 0; i < 256; i++) { uint32_t v = (uint32_t) i << 8; for (int b = 0; b < 8; b++) v = v & 0x8000 ? v << 1 ^ 0x8005 : v << 1; o[(size_t) i] = (uint16_t) v; } return o; }();
    uint16_t v = 0; while (n--) v = (uint16_t) (v << 8 ^ t[(size_t) (v >> 8 ^ *p++)]); return v;
}

void readLeftovers(Bits& b, int64_t* x, int n, int order) {
    const int method = (int) b.take(2); if (method > 1) damaged(); const int width = method ? 5 : 4, parts = 1 << b.take(4); if (n % parts || n / parts < order) damaged();
    int64_t* to = x + order;
    for (int k = 0; k < parts; k++) {
        const int count = n / parts - (k ? 0 : order), low = (int) b.take(width);
        if (low == (1 << width) - 1) { const int raw = (int) b.take(5); for (int i = 0; i < count; i++) *to++ = b.takeSigned(raw); continue; }
        for (int i = 0; i < count; i++) { const uint32_t v = (uint32_t) ((uint64_t) b.zeros() << low) | b.take(low); *to++ = (int64_t) (v >> 1) ^ -(int64_t) (v & 1); }
    }
}

void readChannel(Bits& b, int64_t* x, int n, int bits) {
    if (b.take(1)) damaged(); const int kind = (int) b.take(6); int wasted = 0; if (b.take(1)) wasted = (int) b.zeros() + 1; bits -= wasted; if (bits < 1) damaged();
    if (kind == 0) { const int64_t v = b.takeSigned(bits); std::fill(x, x + n, v); }
    else if (kind == 1) for (int i = 0; i < n; i++) x[i] = b.takeSigned(bits);
    else if (kind >= 8 && kind <= 12) {
        const int order = kind - 8; if (order > n) damaged(); for (int i = 0; i < order; i++) x[i] = b.takeSigned(bits); readLeftovers(b, x, n, order);
        for (int i = order; i < n; i++) x[i] += order == 0 ? 0 : order == 1 ? x[i - 1] : order == 2 ? 2 * x[i - 1] - x[i - 2] : order == 3 ? 3 * x[i - 1] - 3 * x[i - 2] + x[i - 3] : 4 * x[i - 1] - 6 * x[i - 2] + 4 * x[i - 3] - x[i - 4];
    } else if (kind >= 32) {
        const int order = kind - 31; if (order > n) damaged(); for (int i = 0; i < order; i++) x[i] = b.takeSigned(bits);
        const int fine = (int) b.take(4) + 1; if (fine == 16) damaged(); const int shift = (int) b.takeSigned(5); if (shift < 0) damaged(); int64_t c[32]; for (int i = 0; i < order; i++) c[i] = b.takeSigned(fine);
        readLeftovers(b, x, n, order);
        for (int i = order; i < n; i++) { int64_t s = 0; for (int k = 0; k < order; k++) s += c[k] * x[i - 1 - k]; x[i] += s >> shift; }
    } else damaged();
    if (wasted) for (int i = 0; i < n; i++) x[i] = (int64_t) ((uint64_t) x[i] << wasted);
}

} // namespace

bool isFlac(const std::filesystem::path& p) { std::ifstream f(p, std::ios::binary); char h[4] {}; f.read(h, 4); return f && (std::memcmp(h, "fLaC", 4) == 0 || std::memcmp(h, "ID3", 3) == 0); }

WavInfo readFlacInfo(const std::filesystem::path& p) {
    uint64_t whole = 0; const Bytes start = readFile(p, 1 << 20, &whole); Stream s = parse(start, whole);
    if (s.info.frames == 0) readFlac(p, [&](int c, const int32_t*, int n) { if (c == 0) s.info.frames += n; });      // some makers leave the length out
    return s.info;
}

void readFlac(const std::filesystem::path& p, const std::function<void(int, const int32_t*, int)>& out, BuildControl* control) {
    uint64_t whole = 0; const Bytes d = readFile(p, ~0ull, &whole); const Stream s = parse(d, whole); const int channels = s.info.channels;
    static const std::array<uint8_t, 16> none {}; const bool haveprint = s.print != none; Md5 print; const int bytes = (s.info.bits + 7) / 8;
    std::vector<std::vector<int64_t>> x((size_t) channels); std::vector<int32_t> plain; Bytes packed; Bits b(d.data() + s.frames, d.size() - s.frames); int64_t made = 0;
    while (s.frames + b.place() < d.size() && (s.info.frames == 0 || made < s.info.frames)) {
        if (control) { if (control->cancelled) throw BuildCancelled(); control->percent = (int) (100 * (s.frames + b.place()) / d.size()); }
        const size_t from = b.place(); if (b.take(15) != 0x7ffc) { if (s.info.frames == 0 && made > 0) break; damaged(); } b.take(1);
        const int sizeCode = (int) b.take(4), rateCode = (int) b.take(4), layout = (int) b.take(4), depthCode = (int) b.take(3); b.take(1);
        const uint32_t first = b.take(8); for (int more = std::countl_one((uint8_t) first) - 1; more > 0; more--) b.take(8);       // the block's number, not needed
        const int n = sizeCode == 0 ? 0 : sizeCode == 1 ? 192 : sizeCode < 6 ? 576 << (sizeCode - 2) : sizeCode == 6 ? (int) b.take(8) + 1 : sizeCode == 7 ? (int) b.take(16) + 1 : 256 << (sizeCode - 8);
        if (rateCode == 12) b.take(8); else if (rateCode == 13 || rateCode == 14) b.take(16); else if (rateCode == 15) damaged(); b.take(8);
        static const int depths[] = { 0, 8, 12, 0, 16, 20, 24, 32 }; const int bits = depthCode ? depths[depthCode] : s.info.bits, count = layout < 8 ? layout + 1 : 2;
        if (n == 0 || layout > 10 || count != channels || bits != s.info.bits) damaged();
        for (int c = 0; c < channels; c++) { x[(size_t) c].resize((size_t) n); const bool side = (layout == 8 && c == 1) || (layout == 9 && c == 0) || (layout == 10 && c == 1); readChannel(b, x[(size_t) c].data(), n, bits + side); }
        b.toWholeByte(); const size_t end = b.place(); const auto sum = (uint16_t) b.take(16); if (!haveprint && check16(d.data() + s.frames + from, end - from) != sum) damaged();
        if (layout >= 8) { auto *l = x[0].data(), *r = x[1].data(); for (int i = 0; i < n; i++) { if (layout == 8) r[i] = l[i] - r[i]; else if (layout == 9) l[i] += r[i]; else { const int64_t m = l[i] * 2 | (r[i] & 1), q = r[i]; l[i] = (m + q) >> 1; r[i] = (m - q) >> 1; } } }
        const int use = s.info.frames ? (int) std::min<int64_t>(n, s.info.frames - made) : n;
        if (haveprint) { packed.resize((size_t) (use * channels * bytes)); uint8_t* t = packed.data(); for (int i = 0; i < use; i++) for (int c = 0; c < channels; c++) { const auto v = (uint32_t) x[(size_t) c][(size_t) i]; for (int k = 0; k < bytes; k++) *t++ = (uint8_t) (v >> (8 * k)); } print.add(packed.data(), packed.size()); }
        for (int c = 0; c < channels; c++) { plain.assign(x[(size_t) c].begin(), x[(size_t) c].begin() + use); out(c, plain.data(), use); }
        made += use;
    }
    if (s.info.frames && made != s.info.frames) throw WavError("This FLAC file is damaged: it ends too early.");
    if (haveprint && print.finish() != s.print) throw WavError("This FLAC file is damaged: its sound does not match the fingerprint inside it.");
}

} // namespace wb
