// The room echo. The room is cut into equal pieces and applied with Fourier transforms, which gives the same result as
// adding up an echo for every sample, but far faster. The room starts with 12 ms of silence, and that head start is
// used for the sums, so the echo is never late.
#include "Block.h"

#include <complex>
#include <stdexcept>

namespace wb {
namespace {

// A plain Fourier transform of a power-of-two length, real and imaginary parts kept apart.
class Fourier {
public:
    explicit Fourier(int size) : n(size), order((size_t) size), c((size_t) size), s((size_t) size) {
        int bits = 0; while ((1 << bits) < n) bits++;
        for (int i = 0; i < n; i++) { int r = 0; for (int b = 0; b < bits; b++) if (i & (1 << b)) r |= 1 << (bits - 1 - b); order[(size_t) i] = r; }
        // one run of turning values per stage, so each stage reads straight through
        for (int half = 1; half < n; half *= 2) for (int k = 0; k < half; k++) { c[(size_t) (half + k)] = (float) fdlibm::cos(kPi * k / half); s[(size_t) (half + k)] = (float) -fdlibm::sin(kPi * k / half); }
    }
    void forward(float* re, float* im) const {
        for (int i = 0; i < n; i++) { const int j = order[(size_t) i]; if (j > i) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
        for (int half = 1; half < n; half *= 2) {
            const float *wr = c.data() + half, *wi = s.data() + half;
            for (int b = 0; b < n; b += half * 2) {
                float *ar = re + b, *ai = im + b, *br = ar + half, *bi = ai + half;
                for (int k = 0; k < half; k++) { const float xr = br[k] * wr[k] - bi[k] * wi[k], xi = br[k] * wi[k] + bi[k] * wr[k]; br[k] = ar[k] - xr; bi[k] = ai[k] - xi; ar[k] += xr; ai[k] += xi; }
            }
        }
    }
    void backward(float* re, float* im) const { forward(im, re); }       // without dividing by n
private:
    int n; std::vector<int> order; Samples c, s;
};

class Echo final : public Block {
public:
    Echo(Rate, const Samples& left, const Samples& right) : length((int64_t) left.size()) {
        size_t silent = 0; while (silent < left.size() && left[silent] == 0 && right[silent] == 0) silent++;
        piece = 64; while ((size_t) piece * 2 <= silent && piece < 8192) piece *= 2;
        if ((size_t) piece > silent) throw std::runtime_error("This room has no silence at its start, so its echo would be late.");
        size = piece * 2; bins = piece + 1; fourier = std::make_unique<Fourier>(size);
        pieces = (int) ((left.size() - (size_t) piece + (size_t) piece - 1) / (size_t) piece);
        const size_t all = (size_t) (pieces * bins);
        for (auto* v : { &hlr, &hli, &hrr, &hri, &xlr, &xli, &xrr, &xri }) v->assign(all, 0.f);
        for (auto* v : { &re, &im }) v->assign((size_t) size, 0.f);
        for (auto* v : { &inL, &inR }) v->assign((size_t) size, 0.f);
        for (auto* v : { &outL, &outR }) v->assign((size_t) piece, 0.f);
        for (auto* v : { &slr, &sli, &srr, &sri }) v->assign((size_t) bins, 0.f);
        const float scale = 1.f / (float) size;
        for (int p = 0; p < pieces; p++) {
            std::fill(re.begin(), re.end(), 0.f); std::fill(im.begin(), im.end(), 0.f);
            const size_t from = (size_t) (piece * (p + 1)), n = std::min((size_t) piece, left.size() - from);
            for (size_t i = 0; i < n; i++) { re[i] = left[from + i] * scale; im[i] = right[from + i] * scale; }
            fourier->forward(re.data(), im.data());
            split(hlr.data() + p * bins, hli.data() + p * bins, hrr.data() + p * bins, hri.data() + p * bins);
        }
    }
    const char* id() const override { return "echo"; }
    const char* name() const override { return "Room echo"; }
    const std::vector<ControlInfo>& controls() const override { static const std::vector<ControlInfo> none; return none; }
    int64_t tail() const override { return length; }
    void reset() override { for (auto* v : { &xlr, &xli, &xrr, &xri, &inL, &inR, &outL, &outR, &slr, &sli, &srr, &sri }) std::fill(v->begin(), v->end(), 0.f); fill = 0; done = 1; newest = 0; }

    void process(float* L, float* R, int n, const Moment&) override {
        for (int i = 0; i < n;) {
            const int m = std::min(n - i, piece - fill);
            for (int k = 0; k < m; k++) { inL[(size_t) (piece + fill + k)] = L[i + k]; inR[(size_t) (piece + fill + k)] = R[i + k]; L[i + k] = outL[(size_t) (fill + k)]; R[i + k] = outR[(size_t) (fill + k)]; }
            fill += m; i += m;
            // spread the long sums over the whole piece, so no single moment is busy
            const int due = 1 + (int) ((int64_t) (pieces - 1) * fill / piece);
            while (done < due) { add(done, newest - done + 1); done++; }
            if (fill == piece) turn();
        }
    }

private:
    // two real signals share one transform; this separates them again
    void split(float* lr, float* li, float* rr, float* ri) const {
        for (int k = 0; k < bins; k++) { const size_t a = (size_t) (k == size ? 0 : k), b = (size_t) ((size - k) % size); lr[k] = .5f * (re[a] + re[b]); li[k] = .5f * (im[a] - im[b]); rr[k] = .5f * (im[a] + im[b]); ri[k] = .5f * (re[b] - re[a]); }
    }
    void add(int part, int block) {
        const size_t x = (size_t) (((block % pieces + pieces) % pieces) * bins), h = (size_t) (part * bins);
        sum(slr.data(), sli.data(), xlr.data() + x, xli.data() + x, hlr.data() + h, hli.data() + h);
        sum(srr.data(), sri.data(), xrr.data() + x, xri.data() + x, hrr.data() + h, hri.data() + h);
    }
    void sum(float* __restrict sr, float* __restrict si, const float* __restrict ar, const float* __restrict ai, const float* __restrict br, const float* __restrict bi) const {
        for (int k = 0; k < bins; k++) { sr[k] += ar[k] * br[k] - ai[k] * bi[k]; si[k] += ar[k] * bi[k] + ai[k] * br[k]; }
    }
    void turn() {
        newest = (newest + 1) % pieces;
        std::copy(inL.begin(), inL.end(), re.begin()); std::copy(inR.begin(), inR.end(), im.begin());
        fourier->forward(re.data(), im.data());
        const size_t x = (size_t) (newest * bins);
        split(xlr.data() + x, xli.data() + x, xrr.data() + x, xri.data() + x);
        add(0, newest);
        for (int k = 0; k < size; k++) {                // join left and right again
            const bool upper = k >= bins; const size_t q = (size_t) (upper ? size - k : k); const float g = upper ? -1.f : 1.f;
            re[(size_t) k] = slr[q] - g * sri[q]; im[(size_t) k] = g * sli[q] + srr[q];
        }
        fourier->backward(re.data(), im.data());
        std::copy(re.begin() + piece, re.end(), outL.begin()); std::copy(im.begin() + piece, im.end(), outR.begin());
        std::copy(inL.begin() + piece, inL.end(), inL.begin()); std::copy(inR.begin() + piece, inR.end(), inR.begin());
        for (auto* v : { &slr, &sli, &srr, &sri }) std::fill(v->begin(), v->end(), 0.f);
        fill = 0; done = 1;
    }

    const int64_t length;
    int piece = 0, size = 0, bins = 0, pieces = 0, fill = 0, done = 1, newest = 0;
    std::unique_ptr<Fourier> fourier;
    Samples hlr, hli, hrr, hri, xlr, xli, xrr, xri, re, im, inL, inR, outL, outR, slr, sli, srr, sri;
};

} // namespace
std::unique_ptr<Block> makeEcho(Rate r, const Samples& left, const Samples& right) { return std::make_unique<Echo>(r, left, right); }
} // namespace wb
