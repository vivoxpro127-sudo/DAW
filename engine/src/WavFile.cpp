#include "WavFile.h"

#include <cstring>
#include <fstream>

namespace wb {
namespace {

using Bytes = std::vector<uint8_t>;
uint16_t get2(const uint8_t* p) { return (uint16_t) (p[0] | p[1] << 8); }
uint32_t get4(const uint8_t* p) { return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24; }
uint64_t get8(const uint8_t* p) { return (uint64_t) get4(p) | (uint64_t) get4(p + 4) << 32; }
void put2(Bytes& o, unsigned v) { o.push_back((uint8_t) v); o.push_back((uint8_t) (v >> 8)); }
void put4(Bytes& o, uint32_t v) { put2(o, v & 0xffff); put2(o, v >> 16); }
void put8(Bytes& o, uint64_t v) { put4(o, (uint32_t) v); put4(o, (uint32_t) (v >> 32)); }
void putText(Bytes& o, const char* t) { o.insert(o.end(), t, t + 4); }
bool is(const uint8_t* p, const char* t) { return std::memcmp(p, t, 4) == 0; }

// Reads from a file or from memory in the same way.
struct Source {
    std::ifstream file; const Bytes* memory = nullptr; uint64_t size = 0;
    void read(uint64_t at, uint8_t* to, size_t n) {
        if (at + n > size) throw WavError("This WAV file is damaged: it ends too early.");
        if (memory) { std::memcpy(to, memory->data() + at, n); return; }
        file.clear(); file.seekg((std::streamoff) at); file.read((char*) to, (std::streamsize) n);
        if (!file) throw WavError("This WAV file could not be read. The disk or folder may no longer be there.");
    }
};

WavInfo parse(Source& s) {
    uint8_t h[40];
    if (s.size < 12) throw WavError("This is not a WAV file.");
    s.read(0, h, 12);
    const bool large = is(h, "RF64") || is(h, "BW64");
    if (!(is(h, "RIFF") || large) || !is(h + 8, "WAVE")) {
        if (is(h, "fLaC")) throw WavError("This is a FLAC file with the name of a WAV file.");
        throw WavError("This is not a WAV or FLAC file. The program never uses sound that has lost quality, such as MP3.");
    }
    WavInfo w; uint64_t at = 12, longData = 0; bool haveFormat = false; int blockSize = 0;
    while (at + 8 <= s.size) {
        s.read(at, h, 8);
        uint64_t n = get4(h + 4); const uint64_t body = at + 8;
        if (is(h, "ds64") && n >= 24) { s.read(body, h, 24); longData = get8(h + 8); }
        else if (is(h, "fmt ") && n >= 16) {
            const size_t take = (size_t) std::min<uint64_t>(n, 40);
            s.read(body, h, take);
            unsigned kind = get2(h); w.channels = get2(h + 2); w.rate = get4(h + 4); blockSize = get2(h + 12); w.bits = get2(h + 14);
            if (kind == 0xfffe && take >= 26) kind = get2(h + 24);
            if (kind != 1 && kind != 3) throw WavError("This WAV file holds compressed audio. Please supply an ordinary uncompressed WAV.");
            w.decimals = kind == 3;
            const bool known = w.decimals ? w.bits == 32 || w.bits == 64 : w.bits == 8 || w.bits == 16 || w.bits == 24 || w.bits == 32;
            if (!known || w.channels < 1 || w.rate < 1 || blockSize != w.channels * w.bits / 8) throw WavError("This WAV file uses a kind of sound data the program does not know (" + std::to_string(w.bits) + "-bit).");
            haveFormat = true;
        } else if (is(h, "bext") && n >= 346) {
            s.read(body + 338, h, 8); w.stamp = (int64_t) get8(h);
        } else if (is(h, "data")) {
            if (!haveFormat) throw WavError("This WAV file is damaged: its description is missing.");
            if (large && n == 0xffffffffu) n = longData;
            w.dataAt = body;
            w.frames = (int64_t) (std::min(n, s.size - body) / (uint64_t) blockSize);
            return w;
        }
        at = body + n + (n & 1);
    }
    throw WavError("This WAV file is damaged: it holds no sound.");
}

void blocks(Source& s, const WavInfo& w, const std::function<void(int, const int32_t*, int)>& whole, const std::function<void(int, const float*, int)>& decimals, BuildControl* control) {
    const int c = w.channels, bytes = w.bits / 8; const int64_t step = 65536;
    Bytes block; std::vector<int32_t> v; Samples f32;
    for (int64_t f = 0; f < w.frames; f += step) {
        if (control) { if (control->cancelled) throw BuildCancelled(); control->percent = (int) (100 * f / w.frames); }
        const int n = (int) std::min(step, w.frames - f); block.resize((size_t) (n * c * bytes));
        s.read(w.dataAt + (uint64_t) (f * c * bytes), block.data(), block.size());
        for (int k = 0; k < c; k++) {
            const uint8_t* p = block.data() + k * bytes; const int next = c * bytes;
            if (w.decimals) {
                f32.resize((size_t) n);
                for (int i = 0; i < n; i++, p += next) { float x = 0; if (bytes == 4) std::memcpy(&x, p, 4); else { double d; std::memcpy(&d, p, 8); x = (float) d; } f32[(size_t) i] = std::isfinite(x) ? x : 0; }
                decimals(k, f32.data(), n);
            } else {
                v.resize((size_t) n);
                for (int i = 0; i < n; i++, p += next) v[(size_t) i] = bytes == 1 ? p[0] - 128 : bytes == 2 ? (int16_t) get2(p) : bytes == 3 ? (int32_t) ((uint32_t) p[0] << 8 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 24) >> 8 : (int32_t) get4(p);
                whole(k, v.data(), n);
            }
        }
    }
}

WavAudio load(Source& s, BuildControl* control) {
    WavAudio a; a.info = parse(s); a.channels.assign((size_t) a.info.channels, Samples()); for (auto& x : a.channels) x.reserve((size_t) a.info.frames);
    const double unit = a.info.bits == 8 ? 128 : a.info.bits == 16 ? 32768 : a.info.bits == 24 ? 8388608 : 2147483648.0;
    blocks(s, a.info, [&](int k, const int32_t* v, int n) { auto& x = a.channels[(size_t) k]; for (int i = 0; i < n; i++) x.push_back((float) (v[i] / unit)); },
        [&](int k, const float* v, int n) { auto& x = a.channels[(size_t) k]; x.insert(x.end(), v, v + n); }, control);
    return a;
}

Source open(const std::filesystem::path& p) {
    Source s; s.file.open(p, std::ios::binary | std::ios::ate);
    if (!s.file) throw WavError("The file could not be opened.");
    s.size = (uint64_t) s.file.tellg();
    return s;
}

std::string grouped(double n) { std::string t = std::to_string((int64_t) n); for (int i = (int) t.size() - 3; i > 0; i -= 3) t.insert((size_t) i, ","); return t; }

} // namespace

std::string WavInfo::describe() const {
    return std::to_string(bits) + "-bit" + (decimals ? " (floating point)" : "") + ", " + grouped(rate) + ", " + (channels == 1 ? "one channel" : channels == 2 ? "stereo" : std::to_string(channels) + " channels");
}

WavInfo readWavInfo(const std::filesystem::path& p) { Source s = open(p); return parse(s); }
WavAudio readWav(const std::filesystem::path& p, BuildControl* c) { Source s = open(p); return load(s, c); }
void readWavBlocks(const std::filesystem::path& p, const std::function<void(int, const int32_t*, int)>& whole, const std::function<void(int, const float*, int)>& decimals, BuildControl* c) { Source s = open(p); const WavInfo w = parse(s); blocks(s, w, whole, decimals, c); }
WavAudio readWav(const Bytes& b) { Source s; s.memory = &b; s.size = b.size(); return load(s, nullptr); }

struct WavWriter::File { std::ofstream stream; };

uint64_t WavWriter::fileSize(Depth d, int64_t frames, int channels) {
    const uint64_t data = (uint64_t) frames * (uint64_t) channels * (d == Depth::bits16 ? 2 : d == Depth::bits24 ? 3 : 4), head = d == Depth::bits32 ? 58 : 44;
    return head + data + (data & 1) + (head + data > 0xffffff00u ? 36 : 0);
}

WavWriter::WavWriter(std::function<void(const uint8_t*, size_t)> f, double rate, Depth d, int64_t frames, int c) : out(std::move(f)), depth(d), channels(c) { header(rate, frames); }

WavWriter::WavWriter(const std::filesystem::path& p, double rate, Depth d, int64_t frames, int c) : file(std::make_unique<File>()), depth(d), channels(c) {
    file->stream.open(p, std::ios::binary | std::ios::trunc);
    if (!file->stream) throw WavError("The file could not be created. The folder may be full or protected.");
    out = [this](const uint8_t* b, size_t n) { file->stream.write((const char*) b, (std::streamsize) n); if (!file->stream) throw WavError("The disk is full, or stopped responding."); };
    header(rate, frames);
}
WavWriter::~WavWriter() = default;

void WavWriter::header(double rate, int64_t frames) {
    const bool decimals = depth == Depth::bits32; const unsigned bytes = depth == Depth::bits16 ? 2 : depth == Depth::bits24 ? 3 : 4, block = bytes * (unsigned) channels;
    const uint64_t data = (uint64_t) frames * block, whole = fileSize(depth, frames, channels); const bool large = whole > 0xffffff00u;
    Bytes h; putText(h, large ? "RF64" : "RIFF"); put4(h, large ? 0xffffffffu : (uint32_t) (whole - 8)); putText(h, "WAVE");
    if (large) { putText(h, "ds64"); put4(h, 28); put8(h, whole - 8); put8(h, data); put8(h, (uint64_t) frames); put4(h, 0); }
    putText(h, "fmt "); put4(h, decimals ? 18 : 16); put2(h, decimals ? 3 : 1); put2(h, (unsigned) channels); put4(h, (uint32_t) rate); put4(h, (uint32_t) rate * block); put2(h, block); put2(h, bytes * 8);
    if (decimals) { put2(h, 0); putText(h, "fact"); put4(h, 4); put4(h, (uint32_t) std::min<int64_t>(frames, 0xffffffff)); }
    putText(h, "data"); put4(h, large ? 0xffffffffu : (uint32_t) data);
    out(h.data(), h.size());
}

bool WavWriter::fits(Depth d, const float* x, size_t n) {
    if (d == Depth::bits32) return true; const float unit = d == Depth::bits24 ? 8388608.f : 32768.f;
    for (size_t i = 0; i < n; i++) { const float v = x[i] * unit; if (!(v >= -unit && v <= unit - 1) || v != std::floor(v)) return false; } return true;
}

void WavWriter::write(const float* L, const float* R, int n) {
    const int bytes = depth == Depth::bits16 ? 2 : depth == Depth::bits24 ? 3 : 4; buffer.resize((size_t) n * (size_t) (bytes * (channels > 1 ? 2 : 1))); uint8_t* to = buffer.data(); const double top = depth == Depth::bits24 ? 8388607 : 32767;
    const auto one = [&](float x) {
        if (depth == Depth::bits32) { uint32_t v; std::memcpy(&v, &x, 4); for (int i = 0; i < 4; i++) *to++ = (uint8_t) (v >> 8 * i); return; }
        int32_t q; if (exact) q = (int32_t) (x * (depth == Depth::bits24 ? 8388608.f : 32768.f));
        else { double v = x * top; v = v + noise.next(); v = v - noise.next(); q = (int32_t) clampTo(roundHalfUp(v), -top - 1, top); }
        *to++ = (uint8_t) q; *to++ = (uint8_t) (q >> 8); if (bytes == 3) *to++ = (uint8_t) (q >> 16);
    };
    for (int i = 0; i < n; i++) { one(L[i]); if (channels > 1) one(R[i]); }
    out(buffer.data(), buffer.size());
}

void WavWriter::close() { if (file) { file->stream.close(); if (!file->stream) throw WavError("The disk is full, or stopped responding."); } }

} // namespace wb
