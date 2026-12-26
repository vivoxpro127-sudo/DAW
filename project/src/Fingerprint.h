// A file's fingerprint (SHA-256): if a single bit changes, so does the fingerprint.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

namespace wb {
class Fingerprint {
public:
    void add(const void*, size_t);
    std::string finish();
private:
    void block(const uint8_t*);
    uint32_t h[8] { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    uint8_t part[64] {}; size_t have = 0; uint64_t total = 0;
};
std::string fingerprint(const std::filesystem::path&);          // throws std::runtime_error
} // namespace wb
