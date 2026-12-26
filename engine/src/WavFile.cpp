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
        if (is(h, "fLaC")) throw WavError("This is a FLAC file. The program only uses WAV files, and never converts audio.");
        throw WavError("This is not a WAV file. The program only uses WAV files, and never converts audio.");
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

WavAudio load(Source& s, BuildControl* control) {
    WavAudio a; a.info = parse(s);
    const auto& w = a.info; const int c = w.channels, bytes = w.bits / 8;
    a.channels.assign((size_t) c, Samples((size_t) w.frames));
    Bytes block; const int64_t step = 65536;
    for (int64_t f = 0; f < w.frames; f += step) {
        if (control) { if (control->cancelled) throw BuildCancelled(); control->percent = (int) (100 * f / std::max<int64_t>(1, w.frames)); }
        const int64_t n = std::min(step, w.frames - f);
        block.resize((size_t) (n * c * bytes));
        s.read(w.dataAt + (uint64_t) (f * c * bytes), block.data(), block.size());
        const uint8_t* p = block.data();
        for (int64_t i = 0; i < n; i++) for (int k = 0; k < c; k++, p += bytes) {
            float v = 0;
            if (w.decimals) { if (bytes == 4) std::memcpy(&v, p, 4); else { double d; std::memcpy(&d, p, 8); v = (float) d; } if (!std::isfinite(v)) v = 0; }
            else if (bytes == 1) v = (float) ((p[0] - 128) / 128.0);
            else if (bytes == 2) v = (float) ((int16_t) get2(p) / 32768.0);
            else if (bytes == 3) v = (float) (((int32_t) ((uint32_t) p[0] << 8 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 24) >> 8) / 8388608.0);
            else v = (float) ((int32_t) get4(p) / 2147483648.0);
            a.channels[(size_t) k][(size_t) (f + i)] = v;
        }
    }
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

void WavWriter::write(const float* L, const float* R, int n) {
    buffer.clear();
    const auto one = [&](float x) {
        if (depth == Depth::bits32) { uint32_t v; std::memcpy(&v, &x, 4); put4(buffer, v); return; }
        const double top = depth == Depth::bits24 ? 8388607 : 32767;
        double v = x * top; v = v + noise.next(); v = v - noise.next();
        const int32_t q = (int32_t) clampTo(roundHalfUp(v), -top - 1, top);
        buffer.push_back((uint8_t) q); buffer.push_back((uint8_t) (q >> 8)); if (depth == Depth::bits24) buffer.push_back((uint8_t) (q >> 16));
    };
    for (int i = 0; i < n; i++) { one(L[i]); if (channels > 1) one(R[i]); }
    out(buffer.data(), buffer.size());
}

void WavWriter::close() { if (file) { file->stream.close(); if (!file->stream) throw WavError("The disk is full, or stopped responding."); } }

} // namespace wb
