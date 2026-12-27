// The exact moments at which something in a recording begins, to a few thousandths of a second.
#pragma once
#include "PartAudio.h"

#include <array>
#include <cmath>
#include <vector>

namespace wb {

class Attacks {
public:
    Attacks(const PartAudio&, int64_t shift, double seconds, BuildControl* = nullptr);
    // The clearest beginning near this moment, or the moment itself if there is none.
    double near(double seconds, double before = .035, double after = .035) const;
    float at(double seconds) const { const auto i = (int64_t) std::llround(seconds * perSecond); return i >= 0 && i < (int64_t) rise.size() ? rise[(size_t) i] : 0; }
    static constexpr double perSecond = 400;
private:
    std::vector<float> rise; float usual = 0;
};

} // namespace wb
