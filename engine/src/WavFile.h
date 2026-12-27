// Reads and writes WAV files. The sample rate in a file is only ever read or written, never changed.
#pragma once
#include "Basics.h"
#include <filesystem>
#include <functional>

namespace wb {

struct WavInfo {
    double rate = 0; int channels = 0, bits = 0; bool decimals = false;   // decimals: stored as floating-point numbers
    int64_t frames = 0; uint64_t dataAt = 0;
    int64_t stamp = -1;                                                     // when the recording started, in samples, if its maker wrote that down
    double seconds() const { return rate > 0 ? (double) frames / rate : 0; }
    std::string describe() const;                                          // for example "24-bit, 48,000, stereo"
};

struct WavError : std::runtime_error { using std::runtime_error::runtime_error; };   // the message is ready to show

enum class Depth { bits16, bits24, bits32 };       // 32 keeps the program's own full precision (floating point)

WavInfo readWavInfo(const std::filesystem::path&);
struct WavAudio { WavInfo info; std::vector<Samples> channels; };
WavAudio readWav(const std::filesystem::path&, BuildControl* = nullptr);
WavAudio readWav(const std::vector<uint8_t>&);
// Hands the sound over block by block: whole numbers up to 32 bits as they are in the file, or floating point.
void readWavBlocks(const std::filesystem::path&, const std::function<void(int channel, const int32_t*, int n)>& whole, const std::function<void(int channel, const float*, int n)>& decimals, BuildControl* = nullptr);

// The repeatable noise added when saving at 16 or 24 bits, so quiet sounds fade smoothly. The same as the original's.
class WavWriter {
public:
    WavWriter(const std::filesystem::path&, double rate, Depth, int64_t frames, int channels = 2);
    explicit WavWriter(std::function<void(const uint8_t*, size_t)>, double rate, Depth, int64_t frames, int channels = 2);
    ~WavWriter();
    void write(const float* left, const float* right, int n);
    void close();                                  // throws WavError if the disk refused anything
    // Sound that already consists of whole numbers of this size, such as an untouched stem, needs no rounding and so no noise.
    // Said before writing, it is saved exactly as it is.
    static bool fits(Depth, const float*, size_t n); void saveExactly() { exact = true; }
    static uint64_t fileSize(Depth, int64_t frames, int channels = 2);
private:
    void header(double rate, int64_t frames);
    struct File; std::unique_ptr<File> file;
    std::function<void(const uint8_t*, size_t)> out;
    Depth depth; int channels; bool exact = false; Random noise { 99 };
    std::vector<uint8_t> buffer;
};

} // namespace wb
