#include "Zip.h"

#include <array>
#include <stdexcept>

namespace wb {
namespace {
struct Out {
    std::vector<uint8_t> b;
    Out& u2(uint32_t v) { b.push_back((uint8_t) v); b.push_back((uint8_t) (v >> 8)); return *this; }
    Out& u4(uint32_t v) { return u2(v & 0xffff).u2(v >> 16); }
    Out& u8(uint64_t v) { return u4((uint32_t) v).u4((uint32_t) (v >> 32)); }
    Out& text(const std::string& s) { b.insert(b.end(), s.begin(), s.end()); return *this; }
};
constexpr uint32_t full = 0xffffffff;
uint32_t small(uint64_t v) { return v >= full ? full : (uint32_t) v; }
}

uint32_t checksum(const void* data, size_t n, uint32_t soFar) {
    static const auto table = [] { std::array<uint32_t, 256> t {}; for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; t[i] = c; } return t; }();
    uint32_t c = ~soFar; const auto* p = (const uint8_t*) data;
    for (size_t i = 0; i < n; i++) c = table[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}

ZipWriter::ZipWriter(const std::filesystem::path& p) : file(p, std::ios::binary | std::ios::trunc) { if (!file) throw std::runtime_error("The file could not be created. The folder may be full or protected."); }

void ZipWriter::put(const std::vector<uint8_t>& b) { file.write((const char*) b.data(), (std::streamsize) b.size()); if (!file) throw std::runtime_error("The disk is full, or stopped responding."); written += b.size(); }

void ZipWriter::begin(const std::string& name, uint64_t size) {
    entries.push_back({ name, size, written, 0 }); soFar = 0;
    const bool big = size >= full;
    Out o; o.u4(0x04034b50).u2(big ? 45 : 20).u2(0x800).u2(0).u2(0).u2(0x5c21).u4(0).u4(small(size)).u4(small(size)).u2((uint32_t) name.size()).u2(big ? 20 : 0).text(name);
    if (big) o.u2(1).u2(16).u8(size).u8(size);
    put(o.b);
}

void ZipWriter::write(const void* data, size_t n) {
    file.write((const char*) data, (std::streamsize) n);
    if (!file) throw std::runtime_error("The disk is full, or stopped responding.");
    entries.back().sum = checksum(data, n, entries.back().sum); written += n; soFar += n;
}

void ZipWriter::end() {
    const auto& e = entries.back();
    if (soFar != e.size) throw std::runtime_error("The ZIP could not be packed: a file changed its length.");
    Out o; o.u4(e.sum);
    file.seekp((std::streamoff) (e.at + 14)); file.write((const char*) o.b.data(), 4); file.seekp((std::streamoff) written);
}

void ZipWriter::finish() {
    const uint64_t at = written;
    for (auto& e : entries) {
        const bool big = e.size >= full, far = e.at >= full;
        Out extra; if (big) extra.u8(e.size).u8(e.size); if (far) extra.u8(e.at);
        Out o; o.u4(0x02014b50).u2(20).u2(big || far ? 45 : 20).u2(0x800).u2(0).u2(0).u2(0x5c21).u4(e.sum).u4(small(e.size)).u4(small(e.size)).u2((uint32_t) e.name.size()).u2(extra.b.empty() ? 0 : (uint32_t) extra.b.size() + 4).u2(0).u2(0).u2(0).u4(0).u4(small(e.at)).text(e.name);
        if (!extra.b.empty()) { o.u2(1).u2((uint32_t) extra.b.size()); o.b.insert(o.b.end(), extra.b.begin(), extra.b.end()); }
        put(o.b);
    }
    const uint64_t size = written - at, count = entries.size();
    if (at >= full || size >= full) {
        const uint64_t end64 = written;
        put(Out().u4(0x06064b50).u8(44).u2(45).u2(45).u4(0).u4(0).u8(count).u8(count).u8(size).u8(at).b);
        put(Out().u4(0x07064b50).u4(0).u8(end64).u4(1).b);
    }
    put(Out().u4(0x06054b50).u2(0).u2(0).u2((uint32_t) count).u2((uint32_t) count).u4(small(size)).u4(small(at)).u2(0).b);
    file.close();
    if (!file) throw std::runtime_error("The disk is full, or stopped responding.");
}

} // namespace wb
