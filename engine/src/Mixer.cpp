#include "Mixer.h"

namespace wb {

struct Mixer::Clip { Takes takes; int64_t length = 0; };           // length: for one note that is previewed
struct Mixer::Strip {
    Strip(int i, Kind k, Rate r) : id(i), kind(k), gain(r), share(r) { if (k == Kind::part) for (auto make : { makeTone, makePumpDip, makePosition, makeDrive, makeBalance, makePunch, makeWidth, makeRepeats }) effects.push_back(make(r)); if (k == Kind::part) for (int i : { drive, balance, tone, punch, width, repeats, pump, position }) chain.push_back(effects[(size_t) i].get()); }
    enum { tone, pump, position, drive, balance, punch, width, repeats };
    const int id; const Kind kind;
    std::vector<std::unique_ptr<Block>> effects; std::vector<Block*> chain;         // chain: the order in which the sound passes them
    std::atomic<float> gainTarget { 0 }, shareTarget { 0 }; std::atomic<bool> jump { true };
    Glide gain, share; Swap<const Clip> clip;
};
struct Mixer::Command {
    enum Kind { addStrip, removeStrip, setClip, setPump, length, repeat, finalLevel, whole, play, stop, ring, preview } kind = stop;
    int id = 0; const void* thing = nullptr; Strip* strip = nullptr; int64_t a = 0, b = 0; bool on = false; double value = 0;
};

// A queue with one writer and one reader, where neither ever waits for the other.
template <class T, size_t size> struct Queue {
    T items[size]; std::atomic<size_t> head { 0 }, tail { 0 };
    bool put(const T& t) { const size_t w = tail.load(std::memory_order_relaxed); if (w - head.load(std::memory_order_acquire) == size) return false; items[w % size] = t; tail.store(w + 1, std::memory_order_release); return true; }
    bool take(T& t) { const size_t r = head.load(std::memory_order_relaxed); if (r == tail.load(std::memory_order_acquire)) return false; t = items[r % size]; head.store(r + 1, std::memory_order_release); return true; }
};
struct Finished { enum { clip, pump, strip } kind; const void* thing; };
struct Mixer::Inbox { Queue<Command, 4096> q; std::vector<Command> waiting; };       // waiting: overflow, kept by the controlling thread
struct Mixer::Outbox { Queue<Finished, 8192> q; };

Mixer::Mixer(Rate r, bool warmStart)
    : sampleRate(r), seekFade(r.count(240)), swapFade(r.count(1440)), stopFade(r.count(960)), inbox(std::make_unique<Inbox>()), outbox(std::make_unique<Outbox>()), last(r), wholeGain(r, 1) {
    const Hit room = makeRoom(1.5, 11, r);
    echo = makeEcho(r, room.left, room.right);
    glue = makeCompressor(r, -16, 2, 10, .015, .2);
    limiter = makeCompressor(r, -3, 20, 0, .002, .1);
    dryL.assign((size_t) last.delay(), 0.f); dryR = dryL;
    plainL.assign((size_t) (glue->delay() + limiter->delay()), 0.f); plainR = plainL;
    if (warmStart) {        // let the compressors settle, as they have by the time anyone presses play
        std::fill(busL, busL + chunk, 0.f); std::fill(busR, busR + chunk, 0.f);
        for (int i = 0; i < (int) (r.perSecond * .5); i += chunk) { glue->process(busL, busR, chunk, {}); limiter->process(busL, busR, chunk, {}); }
    }
}

Mixer::~Mixer() {
    runWithoutSound();
    const auto drop = [&](auto& s) { delete s.now; delete s.before; if (s.waiting) delete s.next; };
    for (int i = 0; i < count; i++) { drop(strips[i]->clip); delete strips[i]; }
    drop(pump); drop(note);
}

int Mixer::delay() const { return glue->delay() + limiter->delay() + last.delay(); }

// ---------------------------------------------------------------- controlling thread

void Mixer::send(const Command& c) {
    auto& w = inbox->waiting;
    size_t moved = 0; while (moved < w.size() && inbox->q.put(w[moved])) moved++;
    w.erase(w.begin(), w.begin() + (long) moved);
    if (!w.empty() || !inbox->q.put(c)) w.push_back(c);
}

void Mixer::addStrip(int id, Kind k) { if (known.count(id) || known.size() >= maxStrips) return; Command c; c.kind = Command::addStrip; c.strip = known[id] = new Strip(id, k, sampleRate); send(c); }
void Mixer::removeStrip(int id) { if (!known.erase(id)) return; Command c; c.kind = Command::removeStrip; c.id = id; send(c); }

void Mixer::setStrip(int id, const StripSettings& s, bool jump) {
    const auto f = known.find(id); if (f == known.end()) return;
    Strip& t = *f->second;
    t.gainTarget = s.heard ? (float) decibels(s.volume) * (s.upsideDown ? -1.f : 1.f) : 0.f; t.shareTarget = (float) (s.space * 1.2); if (jump) t.jump = true;
    if (t.kind != Kind::part) return; const auto set = [&](int which, int control, double v) { t.effects[(size_t) which]->set(control, v, jump); };
    set(Strip::tone, 0, s.tone); set(Strip::pump, 0, s.pump); set(Strip::position, 0, s.position); set(Strip::drive, 0, s.drive); set(Strip::balance, 0, s.low); set(Strip::balance, 1, s.mid); set(Strip::punch, 0, s.punch); set(Strip::width, 0, s.width); set(Strip::repeats, 1, s.echoSeconds); set(Strip::repeats, 0, s.echo);
}

void Mixer::setTakes(int id, Takes t) {
    const auto f = known.find(id); if (f == known.end()) return; std::erase_if(t, [](auto& x) { return !x.audio; });
    if (f->second->kind == Kind::part && !t.empty()) f->second->effects[Strip::position]->set(1, std::all_of(t.begin(), t.end(), [](auto& x) { return x.audio->oneChannel(); }));
    Command c; c.kind = Command::setClip; c.id = id; c.thing = t.empty() ? nullptr : new Clip { std::move(t) }; send(c);
}
void Mixer::setWhole(bool on, double volume, bool jump) { Command c; c.kind = Command::whole; c.on = on; c.value = decibels(volume); c.a = jump; send(c); }
void Mixer::letRing() { Command c; c.kind = Command::ring; send(c); }
void Mixer::setPump(std::shared_ptr<const Pump> p) { Command c; c.kind = Command::setPump; c.thing = p ? new Pump(*p) : nullptr; send(c); }
void Mixer::setLength(int64_t n) { Command c; c.kind = Command::length; c.a = n; send(c); }
void Mixer::setRepeat(bool on, int64_t from, int64_t to) { Command c; c.kind = Command::repeat; c.on = on; c.a = from; c.b = to; send(c); }
void Mixer::setFinalLevel(bool on, double g) { Command c; c.kind = Command::finalLevel; c.on = on; c.value = g; send(c); }
void Mixer::play(int64_t from) { Command c; c.kind = Command::play; c.a = std::max<int64_t>(0, from); publicPosition = c.a; startedAt = c.a; publicPlaying = true; send(c); }
void Mixer::stop() { Command c; c.kind = Command::stop; publicPlaying = false; send(c); }
void Mixer::preview(std::shared_ptr<const PartAudio> a) { Command c; c.kind = Command::preview; const int64_t n = a->length(); c.thing = new Clip { { { std::move(a) } }, n }; send(c); }

void Mixer::tidy() {
    Finished f;
    while (outbox->q.take(f)) switch (f.kind) {
        case Finished::clip: delete static_cast<const Clip*>(f.thing); break;
        case Finished::pump: delete static_cast<const Pump*>(f.thing); break;
        case Finished::strip: delete static_cast<const Strip*>(f.thing); break;
    }
    auto& w = inbox->waiting;
    size_t moved = 0; while (moved < w.size() && inbox->q.put(w[moved])) moved++;
    w.erase(w.begin(), w.begin() + (long) moved);
}

void Mixer::runWithoutSound() {
    float l[chunk], r[chunk];
    do { process(l, r, 0); tidy(); } while (inbox->q.head != inbox->q.tail);
    process(l, r, 0); tidy();
}

int64_t Mixer::positionHeard(int64_t cardDelay) const {
    const int64_t late = delay() + cardDelay, now = publicPosition, from = wrapFrom, since = sinceWrap;
    if (!publicPlaying) return now;
    // just after a repeat, the speakers are still playing the end of the section
    if (from >= 0 && since < late) return from - (late - since);
    return std::max(now - late, (int64_t) startedAt);          // until the first sound reaches the speakers, stay at the place where play was pressed
}

// ---------------------------------------------------------------- sound thread

void Mixer::retire(const Clip* c) { if (c) outbox->q.put({ Finished::clip, c }); }
void Mixer::retire(const Pump* p) { if (p) outbox->q.put({ Finished::pump, p }); }

template <class T> void Mixer::swapIn(Swap<T>& s, T* t, bool fade) {
    if (!fade) { retire(s.before); if (s.waiting) retire(s.next); retire(s.now); s = {}; s.now = t; return; }
    if (s.mix < 1) { if (s.waiting) retire(s.next); s.next = t; s.waiting = true; return; }       // one swap at a time; only the newest waits
    s.before = s.now; s.now = t; s.mix = 0;
}
template <class T> void Mixer::stepSwap(Swap<T>& s, int n) {
    if (s.mix >= 1) return;
    s.mix += (float) n / (float) swapFade;
    if (s.mix < 1) return;
    s.mix = 1; retire(s.before); s.before = nullptr;
    if (s.waiting) { T* t = s.next; s.next = nullptr; s.waiting = false; swapIn(s, t, true); }
}

void Mixer::startHead(int64_t at, bool fadeIn) {
    int slot = 0; for (int i = 0; i < maxHeads; i++) { if (!heads[i].on) { slot = i; break; } if (heads[i].level < heads[slot].level) slot = i; }
    // a fade starts early, so that the first beat itself is heard at full strength
    heads[slot] = fadeIn ? Head { at - seekFade, 0, 1.f / (float) seekFade, true } : Head { at, 1, 0, true };
    main = slot;
}
void Mixer::releaseHeads() { for (auto& h : heads) if (h.on) h.step = -1.f / (float) (isPlaying ? seekFade : stopFade); main = -1; }

void Mixer::obey(const Command& c) {
    Strip* s = nullptr; for (int i = 0; i < count; i++) if (strips[i]->id == c.id) s = strips[i];
    switch (c.kind) {
        case Command::addStrip: if (count < maxStrips) strips[count++] = c.strip; break;
        case Command::removeStrip:
            for (int i = 0; i < count; i++) if (strips[i]->id == c.id) {
                Strip* gone = strips[i]; swapIn(gone->clip, (const Clip*) nullptr, false);
                strips[i] = strips[--count]; outbox->q.put({ Finished::strip, gone }); break;
            }
            break;
        case Command::setClip: if (s) swapIn(s->clip, (const Clip*) c.thing, isPlaying); else retire((const Clip*) c.thing); break;
        case Command::setPump: swapIn(pump, (const Pump*) c.thing, isPlaying); break;
        case Command::length: length = c.a; break;
        case Command::repeat: repeat = c.on && c.b - c.a > seekFade * 4; repeatFrom = c.a; repeatTo = c.b; break;
        case Command::finalLevel: finalOn = c.on; if (c.on || finalMix == 0) last.setGain(c.value); break;
        case Command::whole: compress = c.on; wholeGain.aim(c.value); if (c.a) { compressMix = c.on; wholeGain.jump(c.value); } break;
        case Command::ring: isPlaying = false; publicPlaying = false; main = -1; for (auto& h : heads) if (h.on) h.step = -1.f / (float) seekFade; break;
        case Command::play: {
            // The browser's compressors work in blocks of 32 samples, counted from the start of a saved song. Waiting for the
            // same place in a block, at most 31 samples, makes playing give the very same numbers as saving.
            const int wait = (int) (((c.a - seekFade - made) % 32 + 32) % 32);
            isPlaying = true; publicPlaying = true; releaseHeads(); startHead(c.a - wait, true); wrapFrom = -1; break;
        }
        case Command::stop: isPlaying = false; publicPlaying = false; releaseHeads(); break;
        case Command::preview: swapIn(note, (const Clip*) c.thing, false); noteAt = 0; break;
    }
}

void Mixer::startAtOnce(Tap t) {
    runWithoutSound(); tap = t; isPlaying = true; for (auto& h : heads) h.on = false; startHead(0, false);
}

void Mixer::readClip(const Clip* c, float level, float step, int n) {
    if (c) for (auto& t : c->takes) for (auto& h : heads) if (h.on) readTake(t, h, level, step, n);
}
void Mixer::readTake(const Take& t, const Head& h, float level, float step, int n) {
    // the part of this stretch where the take is heard. Two takes cross over during "cross" samples around the border.
    const int64_t cross = swapFade / 2, first = std::max(t.shift, t.from <= Take::kAlways ? t.shift : t.from - cross), end = std::min(t.shift + t.audio->length(), t.to >= -Take::kAlways ? t.shift + t.audio->length() : t.to + cross);
    const int from = (int) std::clamp<int64_t>(first - h.at, 0, n), to = (int) std::clamp<int64_t>(end - h.at, 0, n); if (from >= to) return;
    const float *l = t.audio->read(0, h.at + from - t.shift, to - from, roomL) - from, *r = t.audio->oneChannel() ? l : t.audio->read(1, h.at + from - t.shift, to - from, roomR) - from;
    const bool opens = t.from > Take::kAlways && h.at + from < t.from + cross, closes = t.to < -Take::kAlways && h.at + to > t.to - cross;
    if (h.step == 0 && step == 0 && !opens && !closes) { const float g = level * h.level * t.gain; for (int i = from; i < to; i++) { partL[i] += l[i] * g; partR[i] += r[i] * g; } return; }
    for (int i = from; i < to; i++) {
        float g = (level + step * (float) i) * std::clamp(h.level + h.step * (float) i, 0.f, 1.f) * t.gain;
        if (opens) g *= std::clamp((float) (h.at + i - t.from + cross) / (float) (cross * 2), 0.f, 1.f);
        if (closes) g *= std::clamp((float) (t.to + cross - h.at - i) / (float) (cross * 2), 0.f, 1.f);
        partL[i] += l[i] * g; partR[i] += r[i] * g;
    }
}

void Mixer::process(float* L, float* R, int n) {
    Command c; while (inbox->q.take(c)) obey(c);
    for (int done = 0; done < n;) {
        int m = std::min(n - done, (int) chunk);
        // stop exactly at the next event: the end of a fade, of the repeated section, or of the song
        for (auto& h : heads) if (h.on && h.step != 0) { const float left = h.step > 0 ? 1 - h.level : h.level; m = std::min(m, std::max(1, (int) std::ceil(left / std::abs(h.step) - .001f))); }
        if (isPlaying && main >= 0) {
            const Head& h = heads[main];
            const int64_t turn = repeatTo - seekFade;
            if (repeat && repeatTo <= length && h.at < turn) m = (int) std::min<int64_t>(m, turn - h.at);
            if (length > 0 && h.at < length) m = (int) std::min<int64_t>(m, length - h.at);
        }
        run(L + done, R + done, m);
        done += m;
    }
}

void Mixer::run(float* L, float* R, int n) {
    std::fill(busL, busL + n, 0.f); std::fill(busR, busR + n, 0.f); std::fill(sendL, sendL + n, 0.f); std::fill(sendR, sendR + n, 0.f);
    bool any = false; for (auto& h : heads) any = any || h.on;

    // the pump, as heard from each place being played
    std::fill(pumpNow, pumpNow + n, 0.f);
    if (any) for (int pass = 0; pass < 2; pass++) {
        const Pump* p = pass ? pump.before : pump.now; if (!p) continue;
        const float a = pass ? 1 - pump.mix : pump.mix, d = pump.mix < 1 ? (pass ? -1.f : 1.f) / (float) swapFade : 0;
        for (auto& h : heads) if (h.on) { p->fill(h.at, pumpTemp, n); for (int i = 0; i < n; i++) pumpNow[i] += pumpTemp[i] * std::clamp(a + d * (float) i, 0.f, 1.f) * (h.step == 0 ? h.level : std::clamp(h.level + h.step * (float) i, 0.f, 1.f)); }
    }
    const Moment moment { pumpNow };

    for (int s = 0; s < count; s++) {
        Strip& t = *strips[s];
        if (t.jump.exchange(false)) { t.gain.jump(t.gainTarget); t.share.jump(t.shareTarget); } else { t.gain.aim(t.gainTarget); t.share.aim(t.shareTarget); }
        const bool still = !t.gain.moving() && !t.share.moving(), silent = still && t.gain.value() == 0;
        if (!any || silent) { if (t.clip.mix < 1) stepSwap(t.clip, any ? n : swapFade); if (silent) continue; }
        std::fill(partL, partL + n, 0.f); std::fill(partR, partR + n, 0.f);
        if (any) {
            const float d = t.clip.mix < 1 ? 1.f / (float) swapFade : 0;
            readClip(t.clip.now, t.clip.mix, d, n); if (t.clip.before) readClip(t.clip.before, 1 - t.clip.mix, -d, n);
            stepSwap(t.clip, n);
        }
        for (auto& b : t.chain) b->process(partL, partR, n, moment);
        if (still) {
            const float g = (float) t.gain.value(), e = t.kind == Kind::part ? (float) t.share.value() : 0;
            for (int i = 0; i < n; i++) { const float l = partL[i] * g, r = partR[i] * g; busL[i] += l; busR[i] += r; sendL[i] += l * e; sendR[i] += r * e; }
        } else for (int i = 0; i < n; i++) {
            const float g = (float) t.gain.next(), e = t.kind == Kind::part ? (float) t.share.next() : 0, l = partL[i] * g, r = partR[i] * g;
            busL[i] += l; busR[i] += r; sendL[i] += l * e; sendR[i] += r * e;
        }
    }
    if (any) stepSwap(pump, n); else if (pump.mix < 1) stepSwap(pump, swapFade);

    echo->process(sendL, sendR, n, moment);
    for (int i = 0; i < n; i++) { busL[i] += sendL[i]; busR[i] += sendR[i]; }

    if (tap == Tap::bus) { std::copy(busL, busL + n, L); std::copy(busR, busR + n, R); }
    else {
        // the untouched sum is held back as long as the compressors take, so the two can be swapped smoothly
        for (int i = 0; i < n; i++) { float &l = plainL[plainAt], &r = plainR[plainAt]; L[i] = l; R[i] = r; l = busL[i]; r = busR[i]; if (++plainAt == plainL.size()) plainAt = 0; }
        if (compress || compressMix > 0) {
            if (compressMix == 0) {                 // switched on while playing: start fresh, in step with the blocks of 32
                glue->reset(); limiter->reset(); std::fill(partL, partL + 32, 0.f); std::fill(partR, partR + 32, 0.f); if (made) { glue->process(partL, partR, made, moment); limiter->process(partL, partR, made, moment); }
            }
            glue->process(busL, busR, n, moment);
            for (int i = 0; i < n; i++) { busL[i] *= 1.35f; busR[i] *= 1.35f; }
            limiter->process(busL, busR, n, moment);
        }
        if (const float aim = compress ? 1.f : 0.f; compressMix != aim || !compress) for (int i = 0; i < n; i++) {
            if (compressMix != aim) compressMix = std::clamp(compressMix + (compress ? 1.f : -1.f) / (float) swapFade, 0.f, 1.f);
            if (compressMix == 0) { busL[i] = L[i]; busR[i] = R[i]; } else { busL[i] = busL[i] * compressMix + L[i] * (1 - compressMix); busR[i] = busR[i] * compressMix + R[i] * (1 - compressMix); }
        }
        if (wholeGain.moving() || wholeGain.value() != 1) for (int i = 0; i < n; i++) { const float g = (float) wholeGain.next(); busL[i] *= g; busR[i] *= g; }
        // the final loudness step looks ahead, so the plain sound is held back equally to switch between them smoothly
        std::copy(busL, busL + n, L); std::copy(busR, busR + n, R);
        if (finalOn || finalMix > 0) last.process(L, R, n); else last.reset();
        const float step = (finalOn ? 1.f : -1.f) / (float) swapFade;
        for (int i = 0; i < n; i++) {
            const float dl = dryL[dryAt], dr = dryR[dryAt]; dryL[dryAt] = busL[i]; dryR[dryAt] = busR[i]; if (++dryAt == dryL.size()) dryAt = 0;
            if (finalMix != (finalOn ? 1.f : 0.f)) finalMix = std::clamp(finalMix + step, 0.f, 1.f);
            if (finalMix < 1) { L[i] = finalMix == 0 ? dl : L[i] * finalMix + dl * (1 - finalMix); R[i] = finalMix == 0 ? dr : R[i] * finalMix + dr * (1 - finalMix); }
        }
    }
    if (note.now) {
        const auto& a = *note.now->takes[0].audio; const int m = (int) std::min<int64_t>(n, a.length() - noteAt);
        for (int i = 0; i < m; i++) { L[i] += a.channel(0)[noteAt + i] * .5f; R[i] += a.channel(1)[noteAt + i] * .5f; }
        noteAt += n; if (noteAt >= a.length()) swapIn(note, (const Clip*) nullptr, false);
    }
    float top = peak.load(std::memory_order_relaxed); for (int i = 0; i < n; i++) top = std::max({ top, std::abs(L[i]), std::abs(R[i]) }); peak.store(top, std::memory_order_relaxed);

    // move on
    made = (made + n) % 32;
    for (auto& h : heads) if (h.on) { h.at += n; if (h.step != 0) { h.level += h.step * (float) n; if (h.step > 0 && h.level > .9999f) { h.level = 1; h.step = 0; } else if (h.step < 0 && h.level < .0001f) h.on = false; } }
    sinceWrap = sinceWrap + n;
    if (!isPlaying || main < 0) return;
    Head& h = heads[main];
    if (repeat && repeatTo <= length && h.at == repeatTo - seekFade) {
        // cross over during the last moment of the section, so its first beat lands exactly on time at full strength
        h.step = -1.f / (float) seekFade; wrapFrom = repeatTo - seekFade; startHead(repeatFrom, true); startedAt = repeatFrom; sinceWrap = 0;
    } else if (length > 0 && h.at >= length && tap == Tap::finished) { isPlaying = false; main = -1; h.on = false; publicPosition = 0; publicPlaying = false; ended++; return; }
    publicPosition = std::max<int64_t>(0, heads[main].at);
}

// ---------------------------------------------------------------- saving

Rendered renderMix(const MixPlan& plan, int only, BuildControl* control, bool likeTheBrowser) {
    Mixer m(plan.rate, !likeTheBrowser);
    for (int i = 0; i < (int) plan.parts.size(); i++) {
        auto s = plan.parts[(size_t) i].settings; if (only >= 0) s.heard = i == only;
        if (!s.heard) continue;
        m.addStrip(i); m.setStrip(i, s, true); m.setTakes(i, plan.parts[(size_t) i].takes);
    }
    m.setPump(plan.pump); m.setWhole(plan.compressors, plan.volume, true);
    const bool bus = only >= 0 || only == kWholeBus; m.startAtOnce(bus ? Mixer::Tap::bus : Mixer::Tap::finished);
    // a stretch is worked out from the song's very beginning too, so it holds exactly what is heard when the song plays through it
    const int64_t late = bus ? 0 : m.delay(), end = plan.to >= 0 ? plan.to : (int64_t) std::ceil(plan.seconds * plan.rate.perSecond - 1e-5), n = plan.to >= 0 ? end + (int64_t) std::ceil(plan.tail * plan.rate.perSecond) : (int64_t) std::ceil((plan.seconds + plan.tail) * plan.rate.perSecond - 1e-5);
    Rendered o; o.left.resize((size_t) (n - plan.from)); o.right.resize((size_t) (n - plan.from));
    float l[1024], r[1024]; bool ringing = plan.to < 0;
    for (int64_t at = -late; at < n;) {
        if (control) { if (control->cancelled) throw BuildCancelled(); control->percent = (int) (100 * std::max<int64_t>(0, at) / n); }
        if (!ringing && at + late == end) { m.letRing(); ringing = true; }
        const int size = (int) std::min<int64_t>(1024, ringing ? 1024 : end - at - late); m.process(l, r, size);
        for (int i = 0; i < size; i++) if (at + i >= plan.from && at + i < n) { const auto k = (size_t) (at + i - plan.from); o.left[k] = l[i]; o.right[k] = r[i]; o.peak = std::max({ o.peak, std::abs(l[i]), std::abs(r[i]) }); }
        at += size;
    }
    return o;
}

} // namespace wb
