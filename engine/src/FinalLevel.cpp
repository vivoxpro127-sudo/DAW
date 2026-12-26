#include "FinalLevel.h"

namespace wb {

FinalLevel::FinalLevel(Rate rate, double ceilingDb)
    : look(rate.count(240)), ceiling(decibels(ceilingDb)), attack(fdlibm::exp(-1 / (look / 5.0))), release(fdlibm::exp(-1 / (.09 * rate.perSecond))),
      storeL((size_t) look + 1), storeR((size_t) look + 1), queue((size_t) look + 2) {}

void FinalLevel::reset() { env = 1; written = 0; head = tail = 0; std::fill(storeL.begin(), storeL.end(), 0.f); std::fill(storeR.begin(), storeR.end(), 0.f); }

void FinalLevel::process(float* L, float* R, int n) {
    const size_t size = storeL.size(), room = queue.size();
    for (int i = 0; i < n; i++) {
        const float l = (float) (L[i] * gain), r = (float) (R[i] * gain);
        const double p = std::max(std::abs((double) l), std::abs((double) r));
        const float need = (float) (p > ceiling ? ceiling / p : 1);
        // the queue keeps the smallest gain needed over the next 5 thousandths of a second
        while (tail > head && queue[(tail - 1) % room].need >= need) tail--;
        queue[tail++ % room] = { need, written };
        while (queue[head % room].at < written - look) head++;
        const size_t slot = (size_t) (written % (int64_t) size);
        storeL[slot] = l; storeR[slot] = r;
        written++;
        if (written <= look) { L[i] = R[i] = 0; continue; }     // still filling: nothing to send out yet
        const double G = queue[head % room].need;
        env = G < env ? attack * env + (1 - attack) * G : release * env + (1 - release) * G;
        const size_t read = (size_t) ((written - 1 - look) % (int64_t) size);
        L[i] = (float) clampTo(storeL[read] * env, -ceiling, ceiling);
        R[i] = (float) clampTo(storeR[read] * env, -ceiling, ceiling);
    }
}

void finalLevel(Samples& L, Samples& R, Rate rate, double target, double ceilingDb) {
    FinalLevel f(rate, ceilingDb);
    f.setGain(decibels(target - loudness(L.data(), R.data(), (int) L.size(), rate)));
    const size_t n = L.size(), late = (size_t) f.delay();
    L.resize(n + late); R.resize(n + late);
    f.process(L.data(), R.data(), (int) L.size());
    L.erase(L.begin(), L.begin() + (long) late); R.erase(R.begin(), R.begin() + (long) late);
}

} // namespace wb
