// Packs files into one ZIP, without squeezing them, exactly as the original did. Also opens ZIPs, squeezed or not.
#pragma once
#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace wb {

uint32_t checksum(const void* data, size_t bytes, uint32_t soFar = 0);      // the usual CRC-32

class ZipWriter {
public:
    explicit ZipWriter(const std::filesystem::path&);      // throws std::runtime_error with a plain message
    void begin(const std::string& name, uint64_t size);    // the size must be known before the data arrives
    void write(const void* data, size_t bytes);
    void end();
    void add(const std::string& name, const std::string& data) { begin(name, data.size()); write(data.data(), data.size()); end(); }
    void finish();
private:
    struct Entry { std::string name; uint64_t size, at; uint32_t sum; };
    void put(const std::vector<uint8_t>&);
    std::ofstream file; std::vector<Entry> entries; uint64_t written = 0, soFar = 0;
};

class ZipReader {
public:
    explicit ZipReader(const std::filesystem::path&);      // throws std::runtime_error with a plain message
    struct Entry { std::string name; uint64_t size, packed, at; uint32_t sum; int method; };
    const std::vector<Entry>& entries() const { return list; }
    std::string read(const Entry&);                        // into memory, checked against its checksum
    void copyTo(const Entry&, const std::filesystem::path&);
private:
    uint64_t start(const Entry&);
    std::ifstream file; uint64_t size = 0; std::vector<Entry> list;
};

} // namespace wb
