#include "Zip.h"

#include <algorithm>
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

// ---- opening ----
namespace {
const char* const badZip = "This ZIP is damaged, or was not fully copied.";
uint32_t get(const std::string& b, size_t at, int n) { uint32_t v = 0; if (at + (size_t) n > b.size()) throw std::runtime_error(badZip); for (int i = n - 1; i >= 0; i--) v = v << 8 | (unsigned char) b[at + (size_t) i]; return v; }
uint64_t get8(const std::string& b, size_t at) { return get(b, at, 4) | (uint64_t) get(b, at + 4, 4) << 32; }

// Unpacks the usual ZIP squeezing ("deflate", RFC 1951).
std::string unpack(const std::string& in, uint64_t size) {
    struct Bits {
        const std::string& d; size_t at = 0; uint32_t hold = 0; int have = 0;
        uint32_t take(int n) { while (have < n) { if (at >= d.size()) throw std::runtime_error(badZip); hold |= (uint32_t) (unsigned char) d[at++] << have; have += 8; } const uint32_t v = hold & ((1u << n) - 1); hold >>= n; have -= n; return v; }
    } b { in };
    struct Codes {
        uint16_t count[16] {}, symbol[320] {};
        void make(const uint8_t* lengths, int n) { std::fill(count, count + 16, (uint16_t) 0); for (int i = 0; i < n; i++) count[lengths[i]]++; count[0] = 0; uint16_t next[16]; next[1] = 0; for (int i = 1; i < 15; i++) next[i + 1] = (uint16_t) (next[i] + count[i]); for (int i = 0; i < n; i++) if (lengths[i]) symbol[next[lengths[i]]++] = (uint16_t) i; }
        int read(Bits& b) const { int code = 0, first = 0, index = 0; for (int i = 1; i < 16; i++) { code |= (int) b.take(1); const int c = count[i]; if (code - c < first) return symbol[index + code - first]; index += c; first = (first + c) << 1; code <<= 1; } throw std::runtime_error(badZip); }
    } letters, far;
    static const uint16_t base[] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 }, extra[] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const uint16_t farBase[] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 }, farExtra[] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
    std::string o; o.reserve((size_t) size); bool last = false;
    while (!last) {
        last = b.take(1); const int kind = (int) b.take(2);
        if (kind == 0) { b.hold = 0; b.have = 0; const uint32_t n = get(in, b.at, 2); if ((n ^ 0xffff) != get(in, b.at + 2, 2) || b.at + 4 + n > in.size()) throw std::runtime_error(badZip); o.append(in, b.at + 4, n); b.at += 4 + n; continue; }
        if (kind == 3) throw std::runtime_error(badZip);
        uint8_t lengths[320] {};
        if (kind == 1) { for (int i = 0; i < 288; i++) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; letters.make(lengths, 288); std::fill(lengths, lengths + 30, (uint8_t) 5); far.make(lengths, 30); }
        else {
            const int a = (int) b.take(5) + 257, c = (int) b.take(5) + 1, k = (int) b.take(4) + 4; static const uint8_t order[] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            for (int i = 0; i < k; i++) lengths[order[i]] = (uint8_t) b.take(3);
            Codes codes; codes.make(lengths, 19); std::fill(lengths, lengths + 320, (uint8_t) 0);
            for (int i = 0; i < a + c;) { const int v = codes.read(b); if (v < 16) { lengths[i++] = (uint8_t) v; continue; } const uint8_t again = v == 16 ? (i ? lengths[i - 1] : 0) : 0; int n = v == 16 ? 3 + (int) b.take(2) : v == 17 ? 3 + (int) b.take(3) : 11 + (int) b.take(7); if (i + n > a + c) throw std::runtime_error(badZip); while (n--) lengths[i++] = again; }
            letters.make(lengths, a); far.make(lengths + a, c);
        }
        for (;;) {
            const int v = letters.read(b); if (v < 256) { o += (char) v; continue; } if (v == 256) break; if (v > 285) throw std::runtime_error(badZip);
            size_t n = base[v - 257] + b.take(extra[v - 257]); const int f = far.read(b); if (f > 29) throw std::runtime_error(badZip);
            const size_t back = farBase[f] + b.take(farExtra[f]); if (back > o.size() || o.size() + n > size) throw std::runtime_error(badZip);
            while (n--) o += o[o.size() - back];
        }
    }
    return o;
}
}

ZipReader::ZipReader(const std::filesystem::path& p) : file(p, std::ios::binary) {
    if (!file) throw std::runtime_error("That file could not be opened.");
    file.seekg(0, std::ios::end); size = (uint64_t) file.tellg();
    const auto part = [&](uint64_t at, uint64_t n) { std::string s((size_t) n, 0); file.clear(); file.seekg((std::streamoff) at); file.read(s.data(), (std::streamsize) n); if (!file) throw std::runtime_error(badZip); return s; };
    const uint64_t look = std::min<uint64_t>(size, 65557); const std::string tail = part(size - look, look);
    const size_t end = tail.rfind("PK\5\6"); if (end == std::string::npos) throw std::runtime_error("This is not a ZIP file, or it was not fully copied.");
    uint64_t count = get(tail, end + 10, 2), length = get(tail, end + 12, 4), at = get(tail, end + 16, 4);
    if ((count == 0xffff || length == full || at == full) && end >= 20 && tail.compare(end - 20, 4, "PK\6\7") == 0) { const std::string e = part(get8(tail, end - 12), 56); count = get8(e, 32); length = get8(e, 40); at = get8(e, 48); }
    if (at + length > size) throw std::runtime_error(badZip);
    const std::string d = part(at, length); size_t i = 0;
    while (count-- && i + 46 <= d.size()) {
        if (get(d, i, 4) != 0x02014b50) throw std::runtime_error(badZip);
        Entry e; e.method = (int) get(d, i + 10, 2); e.sum = get(d, i + 16, 4); e.packed = get(d, i + 20, 4); e.size = get(d, i + 24, 4); e.at = get(d, i + 42, 4);
        const size_t n = get(d, i + 28, 2), x = get(d, i + 30, 2), c = get(d, i + 32, 2); if (i + 46 + n + x > d.size()) throw std::runtime_error(badZip);
        e.name = d.substr(i + 46, n);
        for (size_t k = i + 46 + n; k + 4 <= i + 46 + n + x;) { const size_t z = get(d, k + 2, 2); if (get(d, k, 2) == 1) { size_t q = k + 4; if (e.size == full) { e.size = get8(d, q); q += 8; } if (e.packed == full) { e.packed = get8(d, q); q += 8; } if (e.at == full) e.at = get8(d, q); } k += 4 + z; }
        list.push_back(std::move(e)); i += 46 + n + x + c;
    }
}

uint64_t ZipReader::start(const Entry& e) {
    std::string h(30, 0); file.clear(); file.seekg((std::streamoff) e.at); file.read(h.data(), 30);
    if (!file || get(h, 0, 4) != 0x04034b50) throw std::runtime_error(badZip);
    const uint64_t at = e.at + 30 + get(h, 26, 2) + get(h, 28, 2); if (at + e.packed > size) throw std::runtime_error(badZip); return at;
}

std::string ZipReader::read(const Entry& e) {
    if (e.method != 0 && e.method != 8) throw std::runtime_error("This ZIP was packed in a way the program cannot open. Unzip it first, then open the file inside.");
    const uint64_t at = start(e); std::string s((size_t) e.packed, 0); file.seekg((std::streamoff) at); file.read(s.data(), (std::streamsize) s.size()); if (!file) throw std::runtime_error(badZip);
    if (e.method == 8) s = unpack(s, e.size);
    if (s.size() != e.size || checksum(s.data(), s.size()) != e.sum) throw std::runtime_error(badZip);
    return s;
}

void ZipReader::copyTo(const Entry& e, const std::filesystem::path& to) {
    std::ofstream o(to, std::ios::binary | std::ios::trunc); if (!o) throw std::runtime_error("The file could not be created. The folder may be full or protected.");
    if (e.method != 0) { const std::string s = read(e); o.write(s.data(), (std::streamsize) s.size()); }
    else {
        file.seekg((std::streamoff) start(e)); std::string s(1 << 20, 0); uint32_t sum = 0;
        for (uint64_t left = e.size; left > 0;) { const auto n = (size_t) std::min<uint64_t>(left, s.size()); file.read(s.data(), (std::streamsize) n); if (!file) throw std::runtime_error(badZip); sum = checksum(s.data(), n, sum); o.write(s.data(), (std::streamsize) n); left -= n; }
        if (sum != e.sum) throw std::runtime_error(badZip);
    }
    o.close(); if (!o) throw std::runtime_error("The disk is full, or stopped responding.");
}

} // namespace wb
