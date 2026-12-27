#include "PartBuilder.h"

namespace wb {

std::shared_ptr<PartAudio> buildPart(const PartRequest& q, BuildControl* control) {
    const bool own = q.tone || q.kit; const std::string sound = q.kit ? "drums-house" : q.sound; const Recipe& P = recipeFor(sound); const double raise = P.generator == Generator::drumKit ? 0 : q.knobs.octave * 12 + q.tuning / 100;
    const double SR = q.rate.perSecond, step = 60 / q.bpm / 4 * SR;
    const int n = (int) std::ceil(q.seconds * SR);
    auto audio = std::make_shared<PartAudio>();
    audio->rate = SR;
    audio->left.assign((size_t) n, 0.f);
    const bool oneChannel = P.oneChannel && !own; if (!oneChannel) audio->right.assign((size_t) n, 0.f);
    float *L = audio->left.data(), *R = oneChannel ? L : audio->right.data();
    const auto& notes = *q.notes;
    const auto check = [&] { if (control && control->cancelled) throw BuildCancelled(); };

    std::vector<Note> ordered(notes);
    std::stable_sort(ordered.begin(), ordered.end(), [](const Note& a, const Note& b) { return a.start < b.start; });

    // the stretches where the part plays, with room for tails. Effects restart after long gaps.
    std::vector<Span> spans;
    for (auto& x : ordered) {
        const int a = (int) std::max(0.0, std::min((double) n, roundHalfUp(x.start * step) - q.rate.count(200))), b = (int) std::min((double) n, roundHalfUp((x.start + x.length) * step) + 1.6 * SR);
        if (a >= b) continue;
        if (!spans.empty() && a < spans.back().to + SR) spans.back().to = std::max(spans.back().to, b); else spans.push_back({ a, b });
    }

    if (q.tone) playOwnTone({ L, R, n }, ordered, 60 / q.bpm / 4, *q.tone, q.knobs, q.tuning, q.rate, control);
    else if (q.kit) playOwnKit({ L, R, n }, ordered, 60 / q.bpm / 4, *q.kit, P.kit, q.rate, control);
    else if (P.generator == Generator::drumKit) {
        placeDrums({ L, R, n }, ordered, step, P.kit, q.rate, control);
        evenOut(L, R, n, { -10, 2, .012, .12, 1.5 }, q.rate);
    } else {
        Random random((double) sound.size() * 13 + 5);
        const auto generator = makeGenerator(P, q.rate, q.placement);
        const Canvas canvas { L, P.oneChannel ? nullptr : R, n };
        for (size_t i = 0; i < notes.size(); i++) {
            check();
            const double a = roundHalfUp(notes[i].start * step);
            if (a < n && a >= 0) {
                const double step48 = 60 / q.bpm / 4 * kReferenceRate;
                generator->add(canvas, { (int) a, std::max(q.rate.count(600), (int) roundHalfUp(notes[i].length * step)), notes[i].pitch + raise, clampTo(notes[i].strength / 110, .1, 1.15),
                    std::max(600, (int) roundHalfUp(notes[i].length * step48)), (int) (std::ceil(q.seconds * kReferenceRate) - roundHalfUp(notes[i].start * step48)) }, random);
            }
            if (control && i % 40 == 0) control->percent = (int) roundHalfUp(100.0 * (double) i / (double) notes.size());
        }
        if (P.evenOut || P.drive != 0) {
            double m = 0;
            for (double i = 0; i < n; i += 3 * q.rate.scale()) m = std::max(m, (double) std::abs(L[(size_t) i]));
            if (m != 0) { const double g = .8 / m; for (int i = 0; i < n; i++) { L[i] = (float) (L[i] * g); if (R != L) R[i] = (float) (R[i] * g); } }
        }
        for (auto& s : spans) {
            check();
            float *l = L + s.from, *r = R + s.from; const int length = s.to - s.from;
            if (P.evenOut) evenOut(l, r, length, *P.evenOut, q.rate);
            if (P.drive != 0) drive(l, r, length, P.drive);
            for (auto& t : P.tone) { filterWhole(l, length, t, q.rate); if (r != l) filterWhole(r, length, t, q.rate); }
            if (P.chorus != ChorusKind::none && !P.oneChannel) chorus(l, r, length, P.chorus, q.rate);
        }
    }
    check(); if (q.course && q.follow > 0 && !notes.empty()) { follow(*audio, *q.course, q.follow, control); L = audio->left.data(); R = audio->right.data(); }
    audio->loudnessBefore = notes.empty() ? -70 : loudness(L, R, n, q.rate, &spans);
    const double g = audio->loudnessBefore > -69 ? decibels(kPartLoudness - audio->loudnessBefore) : 1;
    for (int i = 0; i < n; i++) L[i] = (float) (L[i] * g);
    if (R != L) for (int i = 0; i < n; i++) R[i] = (float) (R[i] * g);
    return audio;
}

} // namespace wb
