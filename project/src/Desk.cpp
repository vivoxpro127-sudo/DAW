#include "Desk.h"

namespace wb {

// ---------------------------------------------------------------- Gauge

double Gauge::measure(const MixPlan& plan, bool onlyBand, BuildControl* control, double* peak) {
    if (plan.parts.empty()) return -70;
    const Rendered r = renderMix(plan, onlyBand ? kWholeBus : -1, control); if (peak) *peak = r.peak;
    return loudness(r.left.data(), r.right.data(), (int) r.left.size(), plan.rate);
}
Gauge::Gauge() : thread([this] { work(); }) {}
Gauge::~Gauge() { { std::lock_guard g(lock); closing = true; for (auto& q : questions) if (q.control) q.control->cancelled = true; } wake.notify_all(); thread.join(); }
void Gauge::ask(MixPlan plan, int kind, uint64_t number) {
    { std::lock_guard g(lock); auto& q = questions[kind]; if (q.control) q.control->cancelled = true; q.plan = std::move(plan); q.number = number; q.asked = true; q.answer = {}; q.control = std::make_shared<BuildControl>(); }
    wake.notify_all();
}
Gauge::Answer Gauge::take(int kind) { std::lock_guard g(lock); auto a = questions[kind].answer; questions[kind].answer = {}; return a; }
void Gauge::work() {
    std::unique_lock g(lock);
    while (!closing) {
        const int k = questions[1].asked ? 1 : questions[2].asked ? 2 : questions[0].asked ? 0 : -1; if (k < 0) { wake.wait(g); continue; }
        auto& q = questions[k]; q.asked = false; const MixPlan plan = std::move(q.plan); q.plan = {}; const auto control = q.control; const uint64_t number = q.number;
        g.unlock(); double l = -70, peak = 0; bool ok = true; try { l = measure(plan, k == band, control.get(), &peak); } catch (const std::exception&) { ok = false; } catch (const BuildCancelled&) { ok = false; }
        g.lock(); if (ok && !control->cancelled) q.answer = { true, number, l, peak };
    }
}

// ---------------------------------------------------------------- Desk

static constexpr int kClickStrip = -1;

Desk::Desk(Studio& s) : studio(s), sound(std::make_unique<Mixer>(Rate {})) {}
Desk::~Desk() { if (mixerWillChange) mixerWillChange(); }

void Desk::open(const Song& s, const fs::path& f) { peakAsked = false; peakFound = 0;
    const double before = rate();
    if (sound->playing()) { sound->stop(); std::this_thread::sleep_for(std::chrono::milliseconds(40)); }      // let the short fade finish
    for (auto& [id, slot] : slots) sound->removeStrip(id);
    sound->removeStrip(kClickStrip); clickSeconds = -1; slots.clear(); pumpFrom.clear(); pumpTiming = Timing(); listen = { 0, false, listen.asFinished, false }; originalAsked = false; rest = 0; repeatSection = 0; bandKnown = finishedKnown = false; song = s; folder = f;
    if (rate() != before) { if (mixerWillChange) mixerWillChange(); sound = std::make_unique<Mixer>(song.soundRate()); endings = 0; }
    sound->setPump(nullptr); refresh(true);
}

void Desk::update(const Song& s) {
    if (s.soundRate().perSecond != rate()) { const Listening l = listen; const double at = position(); open(s, folder); listen = l; listen.compare = listen.missing = listen.stems = false; rest = std::min(at, song.seconds); refresh(true); return; }
    song = s; if (listen.solo && !song.find(listen.solo)) listen.solo = 0; if (!song.hasOriginal) listen.compare = listen.missing = false;
    refresh();
}

void Desk::refresh(bool jump, bool mixChanged) {
    std::vector<AudioRecipe> wanted; changeCount++; if (mixChanged) { mixVersion++; lastChange = std::chrono::steady_clock::now(); }
    sound->setLength(samples(song.seconds)); sound->setWhole(song.compressors && !listen.missing, listen.missing ? 0 : song.volume, jump);
    for (auto i = slots.begin(); i != slots.end();) if (i->first != 0 && !song.find(i->first)) { sound->removeStrip(i->first); i = slots.erase(i); } else ++i;
    if (!song.hasOriginal && slots.count(0)) { sound->removeStrip(0); slots.erase(0); }
    for (auto& p : song.parts) {
        const bool fresh = !slots.count(p.id); auto& s = slots[p.id]; if (fresh) sound->addStrip(p.id);
        s.on = needed(p); s.part = listen.missing ? asStem(p) : listen.stems ? asBareStem(p) : p; if (s.on || fresh) { s.recipes.clear(); for (int k : s.part.used()) s.recipes[k] = recipeOf(song, s.part, k, folder); } if (s.on) for (auto& [k, r] : s.recipes) wanted.push_back(r);
        // what plays until the new sound is ready keeps the loudness it has now
        if (const double m = s.part.source().match(); !fresh && m != s.match && !s.state.takes.empty()) { for (auto* v : { &s.playing, &s.state.takes }) for (auto& t : *v) t.gain *= (float) decibels(s.match - m); sound->setTakes(p.id, s.playing); }
        s.match = s.part.source().match(); sound->setStrip(p.id, stripFor(song, s.part, listen), jump || fresh);
    }
    // the part being listened to comes first
    std::stable_sort(wanted.begin(), wanted.end(), [&](auto& a, auto& b) { const auto first = [&](auto& r) { if (!listen.solo || !slots.count(listen.solo)) return false; for (auto& [k, q] : slots[listen.solo].recipes) if (q == r) return true; return false; }; return first(a) > first(b); });
    if (listen.compare || listen.missing) originalAsked = true;
    if (song.hasOriginal && originalAsked) {
        const bool fresh = !slots.count(0); auto& s = slots[0]; if (fresh) sound->addStrip(0, Mixer::Kind::original); s.on = true; s.part = {}; s.part.sources = { song.original }; s.recipes = { { 0, recipeOfOriginal(song, folder) } }; wanted.insert(wanted.begin(), s.recipes[0]);
        StripSettings t; t.heard = originalHeard(song, listen); if (song.matchOriginal && song.original.measured && !listen.missing) t.volume = (bandKnown ? bandLoudness : estimateBandLoudness(song)) - song.original.loudness;
        sound->setStrip(0, t, jump || fresh);
    }
    std::vector<Notes> drums; for (auto& p : song.parts) if (p.isDrums() && p.notes && !p.muted && !song.insteadOf(p)) drums.push_back(p.notes);
    if (drums != pumpFrom || !(pumpTiming == song.timing)) { pumpFrom = drums; pumpTiming = song.timing; sound->setPump(std::make_shared<Pump>(pumpNotes(song), song.bpm(), song.soundRate())); }
    sound->setFinalLevel(listen.asFinished && finishedKnown, decibels(kFinishedLoudness - finishedLoudness));
    studio.want(std::move(wanted)); placeRepeat(); placeClick();
    for (auto& [id, slot] : slots) if (slot.on) for (auto& [k, r] : slot.recipes) if (const auto now = studio.look(r); now.isWaiting()) slot.state.waiting = true;
}

void Desk::tick() {
    for (auto& [id, s] : slots) {
        if (!s.on) { if (!s.state.message.empty() || s.state.waiting) { s.state.message.clear(); s.state.waiting = false; changeCount++; } continue; }
        PartState next; std::map<int, Audio> ready; bool troubled = false;
        for (auto& [k, recipe] : s.recipes) {
            const auto now = studio.look(recipe); ready[k] = now.audio; if (now.isWaiting()) next.waiting = true; if (!now.trouble.empty()) troubled = true;
            const std::string m = !now.trouble.empty() ? (recipe.isRecording() ? now.trouble : "This part could not be built: " + now.trouble) : now.audio ? now.note : recipe.isRecording() ? "Loading the recording\xe2\x80\xa6" : now.percent > 0 ? std::to_string(now.percent) + "% built" : "Building the sound\xe2\x80\xa6";
            if (next.message.empty() || !now.trouble.empty()) next.message = m;
        }
        // while a changed sound is being built, the part keeps playing its earlier one
        next.takes = id == 0 ? Takes {} : takesFor(song, s.part, [&](int k) { return ready[k]; });
        if (id == 0 && ready[0]) { Take t; t.audio = ready[0]; t.shift = song.original.shift; next.takes = { t }; }
        if (next.waiting && !troubled && !s.state.takes.empty()) next.takes = s.state.takes;
        if (next.takes != s.playing) { s.playing = next.takes; sound->setTakes(id, s.playing); mixVersion++; lastChange = std::chrono::steady_clock::now(); }
        if (next.takes != s.state.takes || next.message != s.state.message || next.waiting != s.state.waiting) { s.state = std::move(next); changeCount++; }
    }
    if (const int e = sound->timesEnded(); e != endings) { endings = e; rest = 0; repeatSection = 0; placeRepeat(); }
    askGauge(); sound->tidy();
}

void Desk::askGauge() {
    if (const auto a = gauge.take(Gauge::band); a.ready) { bandLoudness = a.loudness; bandKnown = a.loudness > -69; refresh(false, false); }
    if (const auto a = gauge.take(Gauge::finished); a.ready) { knownFinished = a.number; finishedLoudness = a.loudness; finishedKnown = a.loudness > -69; sound->setFinalLevel(listen.asFinished && finishedKnown, decibels(kFinishedLoudness - finishedLoudness)); changeCount++; }
    if (const auto a = gauge.take(Gauge::height); a.ready && peakAsked && a.number == mixVersion) { peakAsked = false; peakFound = std::max(1e-6, a.peak); }
    const bool height = peakAsked && askedPeak != mixVersion, band = originalAsked && song.hasOriginal && song.matchOriginal && askedBand != mixVersion, finished = listen.asFinished && askedFinished != mixVersion;
    if ((!band && !finished && !height) || waiting() || listen.missing || listen.stems || std::chrono::steady_clock::now() - lastChange < std::chrono::milliseconds(400)) return;
    const auto plan = [&](bool onlyBand) {
        MixPlan m; m.rate = song.soundRate(); m.seconds = song.seconds; m.pump = std::make_shared<Pump>(pumpNotes(song), song.bpm(), song.soundRate()); m.compressors = song.compressors; m.volume = song.volume;
        for (auto& p : song.parts) if (!p.muted && !song.insteadOf(p) && !(onlyBand && !song.originalIsWhole && p.isVoice()) && !slots[p.id].playing.empty()) m.parts.push_back({ slots[p.id].playing, withEcho(song, plainStrip(p, true), p) });
        return m;
    };
    if (band) { askedBand = mixVersion; gauge.ask(plan(true), Gauge::band, mixVersion); }
    if (finished) { askedFinished = mixVersion; gauge.ask(plan(false), Gauge::finished, mixVersion); }
    if (height) { askedPeak = mixVersion; gauge.ask(plan(false), Gauge::height, mixVersion); }
}

double Desk::position() const { return sound->playing() ? clampTo((double) sound->positionHeard(cardDelay) / rate(), 0, song.seconds) : rest; }

void Desk::play() { if (rest >= song.seconds - .1) seek(0); placeRepeat(); sound->play(samples(rest)); }
void Desk::pause() { if (!sound->playing()) return; rest = position(); sound->stop(); }
void Desk::seek(double s) {
    rest = clampTo(s, 0, song.seconds); const bool on = sound->playing(); if (on && rest >= song.seconds - .1) rest = 0;
    repeatSection = song.sectionAt(rest); placeRepeat();                    // the repeat follows the listener
    if (on) sound->play(samples(rest));
}

void Desk::setRepeat(bool on) { repeat = on; if (on) repeatSection = song.sectionAt(position()); placeRepeat(); }
void Desk::placeRepeat() {
    const int last = (int) song.shownSections().size() - 1; repeatSection = std::clamp(repeatSection, 0, std::max(0, last));
    sound->setRepeat(repeat, samples(song.sectionStart(repeatSection)), samples(song.sectionEnd(repeatSection)));
}

void Desk::setSolo(int part) { listen.solo = part; refresh(false, false); }
void Desk::setStems(bool on) { listen.stems = on; listen.compare = listen.missing = false; refresh(false, false); }
void Desk::setCompare(bool on) { listen.compare = on && song.hasOriginal; listen.missing = listen.stems = false; refresh(false, false); }
void Desk::setMissing(bool on) { listen.missing = on && song.hasOriginal && song.originalIsWhole; listen.compare = listen.stems = false; refresh(false, false); }
void Desk::setClick(bool on) { click = on; placeClick(); changeCount++; }
void Desk::setAsFinished(bool on) { listen.asFinished = on; refresh(false, false); }

void Desk::previewNote(const Part& p, const Note& n) {
    if (sound->playing()) return;
    PartRequest q; q.sound = standIn(p); q.bpm = song.bpm(); q.seconds = 1.4; q.rate = song.soundRate(); q.placement = song.placement; q.knobs = p.playing.knobs; q.tuning = p.playing.tuning; q.tone = p.own;
    if (q.sound == kOwnKit) { if (kitName != p.ownKit || !kit) try { kit = std::make_shared<const OwnKit>(Studio::readKit(folder / "Instruments" / pathFrom(p.ownKit), rate())); kitName = p.ownKit; } catch (const std::exception&) { q.sound = "drums-house"; } q.kit = kit; }
    q.notes = std::make_shared<std::vector<Note>>(std::vector<Note> { { 0, p.isDrums() ? 1 : std::min(6., n.length), n.pitch, n.strength, {}, 0 } });
    sound->preview(buildPart(q));
}

// The click is a sound like any other, as long as the song. High on the first beat of a bar, lower on the others.
void Desk::placeClick() {
    if (!click) { if (clickSeconds >= 0) { sound->setClip(kClickStrip, nullptr); clickSeconds = -1; } return; }
    if (clickSeconds == song.seconds && clickTiming == song.timing) return;
    const Rate r = song.soundRate(); const auto n = (int64_t) std::ceil(song.seconds * r.perSecond); auto a = std::make_shared<PartAudio>(); a->rate = r.perSecond; a->held.resize(1); a->held[0].prepare(16, n);
    std::vector<int32_t> tick[2]; for (int k = 0; k < 2; k++) for (int i = 0; i < r.count(1440); i++) { const double t = i / r.perSecond; tick[k].push_back((int32_t) (9000 * fdlibm::sin(2 * kPi * (k ? 1500 : 1000) * t) * std::min(1., t * 2000) * fdlibm::exp(-t * 180))); }
    for (int bar = 0; song.timing.secondsOfBar(bar) < song.seconds; bar++) {
        const auto& t = song.timing.at(bar); const double beat = Timing::beatSteps(t.beats, t.unit), first = song.timing.stepOfBar(bar);
        for (double s = 0; s < t.steps() - .001; s += beat) { const auto at = (int64_t) roundHalfUp(song.timing.seconds(first + s) * r.perSecond); const auto& c = tick[s == 0]; if (at < n) a->held[0].put(at, c.data(), (int) std::min<int64_t>((int64_t) c.size(), n - at)); }
    }
    if (clickSeconds < 0) { sound->removeStrip(kClickStrip); sound->addStrip(kClickStrip, Mixer::Kind::original); sound->setStrip(kClickStrip, {}, true); }
    clickSeconds = song.seconds; clickTiming = song.timing; sound->setClip(kClickStrip, a);
}

const Desk::PartState& Desk::state(int part) const { static const PartState empty; const auto i = slots.find(part); return i == slots.end() ? empty : i->second.state; }
bool Desk::waiting() const { for (auto& [id, s] : slots) if (s.on && s.state.waiting) return true; return false; }

} // namespace wb
