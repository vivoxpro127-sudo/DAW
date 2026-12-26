#include "Fingerprint.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace wb {

void Fingerprint::block(const uint8_t* p) {
    static const uint32_t k[] = { 0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
    const auto turn = [](uint32_t x, int n) { return x >> n | x << (32 - n); };
    uint32_t w[64], v[8]; std::copy(h, h + 8, v);
    for (int i = 0; i < 16; i++) w[i] = (uint32_t) p[i * 4] << 24 | (uint32_t) p[i * 4 + 1] << 16 | (uint32_t) p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (turn(w[i - 15], 7) ^ turn(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (turn(w[i - 2], 17) ^ turn(w[i - 2], 19) ^ w[i - 2] >> 10);
    for (int i = 0; i < 64; i++) {
        const uint32_t a = v[7] + (turn(v[4], 6) ^ turn(v[4], 11) ^ turn(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i], b = (turn(v[0], 2) ^ turn(v[0], 13) ^ turn(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
        for (int j = 7; j > 0; j--) v[j] = v[j - 1];
        v[4] += a; v[0] = a + b;
    }
    for (int i = 0; i < 8; i++) h[i] += v[i];
}

void Fingerprint::add(const void* data, size_t n) {
    const auto* p = (const uint8_t*) data; total += n;
    if (have) { const size_t m = std::min(n, 64 - have); std::memcpy(part + have, p, m); have += m; p += m; n -= m; if (have < 64) return; block(part); have = 0; }
    for (; n >= 64; p += 64, n -= 64) block(p);
    std::memcpy(part, p, n); have = n;
}

std::string Fingerprint::finish() {
    const uint64_t bits = total * 8; const uint8_t one = 0x80, zero = 0; add(&one, 1); while (have != 56) add(&zero, 1);
    uint8_t b[8]; for (int i = 0; i < 8; i++) b[i] = (uint8_t) (bits >> (56 - i * 8)); add(b, 8);
    std::string s;
    for (uint32_t v : h) for (int i = 28; i >= 0; i -= 4) s += "0123456789abcdef"[v >> i & 15];
    return s;
}

std::string fingerprint(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary); if (!f) throw std::runtime_error("A recording could not be read.");
    Fingerprint x; std::vector<char> b(1 << 20); while (f.read(b.data(), (std::streamsize) b.size()) || f.gcount()) x.add(b.data(), (size_t) f.gcount()); return x.finish();
}

} // namespace wb
