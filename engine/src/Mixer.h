// The mixer. Playing and saving both run exactly these steps, so a saved file matches what was heard.
//
//   each part:  recording or built sound -> tone -> pump -> left to right -> volume -> whole-song bus
//                                                                           \-> share of the room echo -> bus
//   bus -> first compressor -> boost -> second compressor -> song volume -> (final loudness, if switched on)
//   A song of stems normally skips the compressors and the boost, so that untouched stems add up to exactly their sum.
//
// One thread controls it. Another, the sound thread, calls process() and never waits for anything.
#pragma once
#include "Block.h"
#include "FinalLevel.h"
#include "PartBuilder.h"
#include "Room.h"

#include <map>

namespace wb {

struct StripSettings {
    double volume = 0;              // dB, including any loudness matching
    double tone = 0, space = 0, pump = 0, position = 0;
    double drive = 0, low = 0, mid = 0, punch = 0, width = 0, echo = 0, echoSeconds = .375;     // the other effects of a part, see Block.h
    bool heard = true;
    bool upsideDown = false;        // subtracts the part instead of adding it, to hear what is missing
};

// What a part plays: usually one sound from start to end. Several takes can share a song, each in its own stretch,
// with a short crossing from one to the next.
struct Take {
    std::shared_ptr<const PartAudio> audio; int64_t shift = 0;      // samples later (or earlier, below 0) than the song's start
    float gain = 1; int64_t from = kAlways, to = -kAlways;          // the stretch of the song, in samples
    static constexpr int64_t kAlways = -(int64_t(1) << 60);
    bool operator==(const Take&) const = default;
};
using Takes = std::vector<Take>;

class Mixer {
public:
    enum class Kind { part, original };         // the original band goes straight to the bus, as in the browser

    explicit Mixer(Rate, bool warmStart = true);
    ~Mixer();
    Mixer(const Mixer&) = delete;

    // ---- the controlling thread ----
    void addStrip(int id, Kind = Kind::part);
    void removeStrip(int id);
    void setStrip(int id, const StripSettings&, bool jump = false);
    void setTakes(int id, Takes);                               // swaps with a short fade if the song is playing
    void setClip(int id, std::shared_ptr<const PartAudio> a) { setTakes(id, a ? Takes { { std::move(a) } } : Takes {}); }
    void setPump(std::shared_ptr<const Pump>);
    void setLength(int64_t samples);
    void setRepeat(bool on, int64_t from = 0, int64_t to = 0);
    void setFinalLevel(bool on, double gain = 1);
    void setWhole(bool compressors, double volume, bool jump = false);      // the whole song: with or without compressors, and its volume in dB
    void play(int64_t from);
    void stop();
    void preview(std::shared_ptr<const PartAudio>);             // one note, straight to the output at half level
    void tidy();                                                // frees what the sound thread has finished with
    void runWithoutSound();                                     // takes in changes while no sound card is running. Never call while one is.

    bool playing() const { return publicPlaying.load(std::memory_order_acquire); }
    int64_t position() const { return publicPosition.load(std::memory_order_relaxed); }     // of the sound being made now
    int64_t positionHeard(int64_t cardDelay) const;             // of the sound leaving the speakers
    int timesEnded() const { return ended.load(std::memory_order_acquire); }
    float takePeak() { return peak.exchange(0.f, std::memory_order_relaxed); }
    int delay() const;                                          // samples between a part and the output
    Rate rate() const { return sampleRate; }

    // ---- the sound thread ----
    void process(float* left, float* right, int n);

    // ---- saving ----
    enum class Tap { finished, bus };                           // bus: before the whole-song compressors
    void startAtOnce(Tap);                                      // from the very beginning, with no fades
    void letRing();                                             // stops the parts at once and leaves the echo to fade

private:
    struct Clip; struct Strip; struct Command; struct Inbox; struct Outbox;
    struct Head { int64_t at = 0; float level = 0, step = 0; bool on = false; };
    template <class T> struct Swap { T *now = nullptr, *before = nullptr, *next = nullptr; float mix = 1; bool waiting = false; };

    void send(const Command&);
    void obey(const Command&);
    void retire(const Clip*); void retire(const Pump*);
    template <class T> void swapIn(Swap<T>&, T*, bool fade);
    template <class T> void stepSwap(Swap<T>&, int n);
    void run(float* left, float* right, int n);
    void startHead(int64_t at, bool fadeIn);
    void releaseHeads();
    void readClip(const Clip*, float level, float step, int n);
    void readTake(const Take&, const Head&, float level, float step, int n);

    const Rate sampleRate; const int seekFade, swapFade, stopFade;
    std::unique_ptr<Inbox> inbox; std::unique_ptr<Outbox> outbox;
    std::map<int, Strip*> known;                                // the controlling thread's list

    static constexpr int maxStrips = 64, maxHeads = 4, chunk = 256;
    Strip* strips[maxStrips] {}; int count = 0;
    Head heads[maxHeads]; int main = -1;
    Swap<const Pump> pump; Swap<const Clip> note; int64_t noteAt = 0;
    std::unique_ptr<Block> echo, glue, limiter; FinalLevel last; Tap tap = Tap::finished;
    bool isPlaying = false, repeat = false, finalOn = false; int64_t length = 0, repeatFrom = 0, repeatTo = 0;
    float finalMix = 0; std::vector<float> dryL, dryR; size_t dryAt = 0;
    bool compress = true; float compressMix = 1; std::vector<float> plainL, plainR; size_t plainAt = 0; Glide wholeGain;
    float roomL[chunk], roomR[chunk], partL[chunk], partR[chunk], busL[chunk], busR[chunk], sendL[chunk], sendR[chunk], pumpNow[chunk], pumpTemp[chunk];

    int made = 0;                                               // samples made so far, counted in blocks of 32
    std::atomic<bool> publicPlaying { false }; std::atomic<int64_t> publicPosition { 0 }, startedAt { 0 }, wrapFrom { -1 }, sinceWrap { 0 };
    std::atomic<int> ended { 0 }; std::atomic<float> peak { 0 };
};

constexpr double kTailSeconds = 1.5;

// Everything needed to save a song or one part, worked out in full away from the sound thread.
struct MixPlan {
    Rate rate; double seconds = 0;
    struct Part { Takes takes; StripSettings settings; };
    std::vector<Part> parts; std::shared_ptr<const Pump> pump;
    bool compressors = true; double volume = 0;                 // of the whole song
    double tail = kTailSeconds;                                 // room after the end, for echoes to fade
    int64_t from = 0, to = -1;                                  // only this stretch, in samples. What sounds at its end may ring on
};
struct Rendered { Samples left, right; float peak = 0; };
// only: -1 for the finished mix, the number of one part, or kWholeBus for every part together.
// The last two are taken before the whole-song compressors.
constexpr int kWholeBus = -2;
Rendered renderMix(const MixPlan&, int only = -1, BuildControl* = nullptr, bool likeTheBrowser = false);

} // namespace wb
