#include "SoundOutput.h"

namespace {
juce::String number(double v) { juce::String s((juce::int64) v); for (int i = s.length() - 3; i > 0; i -= 3) s = s.substring(0, i) + "," + s.substring(i); return s; }
}

SoundOutput::SoundOutput() {
   #if JUCE_WINDOWS
    types.emplace_back(juce::AudioIODeviceType::createAudioIODeviceType_WASAPI(juce::WASAPIDeviceMode::exclusive));
    types.emplace_back(juce::AudioIODeviceType::createAudioIODeviceType_ASIO());
   #else
    types.emplace_back(juce::AudioIODeviceType::createAudioIODeviceType_ALSA());        // only for testing the screen on the build machine
   #endif
    types.erase(std::remove(types.begin(), types.end(), nullptr), types.end());
    choices(true);
}
SoundOutput::~SoundOutput() { cancelPendingUpdate(); close(); }

std::vector<SoundOutput::Choice> SoundOutput::choices(bool lookAgain) {
    std::vector<Choice> v;
    for (auto& t : types) {
        if (lookAgain) t->scanForDevices();
        for (auto& n : t->getDeviceNames(false)) v.push_back({ t->getTypeName(), n, t->getTypeName() == "ASIO" });
    }
    if (choice.name.isEmpty() && !v.empty()) for (auto& t : types) { const auto names = t->getDeviceNames(false); if (names.isEmpty()) continue; choice = { t->getTypeName(), names[juce::jlimit(0, names.size() - 1, t->getDefaultDeviceIndex(false))], t->getTypeName() == "ASIO" }; break; }
    return v;
}

void SoundOutput::choose(const Choice& c) { close(); choice = c; }

juce::String SoundOutput::warningFor(const Choice& c) const {
    const auto n = c.name.toLowerCase();
    for (auto* w : { "asio4all", "flexasio", "fl studio asio", "generic low latency", "voicemeeter", "wasapi", "realtek asio", "asio2", "virtual" })
        if (c.lowDelay && n.contains(w)) return "This is a general-purpose driver, not one made by your sound card's maker. It may pass sound through ordinary Windows sound, which can change the sample rate without saying. Choose the sole-use output for certainty.";
    return {};
}

juce::String SoundOutput::open(double rate, wb::Mixer& m) {
    if (isOpen() && wanted == rate && mixer == &m && device->getCurrentSampleRate() == rate) return {};
    close();
    if (choice.name.isEmpty()) return "No sound output was found. Connect one, then choose it under Sound output.";
    juce::AudioIODeviceType* type = nullptr; for (auto& t : types) if (t->getTypeName() == choice.type) type = t.get();
    if (type != nullptr) device.reset(type->createDevice(choice.name, {}));
    if (device == nullptr) return juce::String(juce::CharPointer_UTF8("\xe2\x80\x9c")) + choice.name + juce::String(juce::CharPointer_UTF8("\xe2\x80\x9d")) + " could not be found. Connect it again, or choose another under Sound output.";
    const auto fail = [this](const juce::String& s) { device.reset(); return s; };
    const juce::String name = juce::String(juce::CharPointer_UTF8("\xe2\x80\x9c")) + choice.name + juce::String(juce::CharPointer_UTF8("\xe2\x80\x9d"));

    // First ask what it can do. Some drivers quietly pick another rate if asked for one they do not have.
    const auto rates = device->getAvailableSampleRates();
    if (!rates.contains(rate) && !choice.lowDelay) {
        juce::StringArray l; for (auto r : rates) l.add(number(r));
        return fail(name + " cannot run at " + number(rate) + " samples a second, which this song needs, so nothing was played." + (l.isEmpty() ? juce::String(" It may be in use by another program, or Windows may not allow programs to take sole control of it.") : " It offers " + l.joinIntoString("; ") + ".") + " Choose another under Sound output.");
    }
    int size = device->getDefaultBufferSize(); if (!choice.lowDelay) { const int aim = juce::roundToInt(rate * .02); for (int s : device->getAvailableBufferSizes()) if (std::abs(s - aim) < std::abs(size - aim)) size = s; }
    juce::BigInteger outs; outs.setRange(0, juce::jmin(2, device->getOutputChannelNames().size()), true);
    const juce::String error = device->open({}, outs, rate, size);
    if (error.isNotEmpty()) return fail(name + " could not be opened for sole use, so nothing was played. Another program may be using it, or Windows may not allow it. In Windows: Settings, System, Sound, choose the device, and allow programs to take exclusive control.");
    if (device->getCurrentSampleRate() != rate) { const double got = device->getCurrentSampleRate(); device->close(); return fail(name + " would only run at " + number(got) + " samples a second, but this song needs " + number(rate) + ", so nothing was played. Choose another under Sound output."); }
    wanted = rate; mixer = &m; closing = false; wrongRate = false; spare.assign((size_t) juce::jmax(64, device->getCurrentBufferSizeSamples()), 0.f);
    device->start(this);
    if (!device->isPlaying()) { const auto e = device->getLastError(); closing = true; device->close(); return fail(name + " did not start. " + e); }
    return {};
}

void SoundOutput::close() { closing = true; if (device) { device->stop(); device->close(); device.reset(); } mixer = nullptr; cancelPendingUpdate(); }

juce::String SoundOutput::describe() const {
    if (!device) return {};
    return number(device->getCurrentSampleRate()) + " samples a second" + (device->getOutputLatencyInSamples() > 0 ? ", " + juce::String(1000. * device->getOutputLatencyInSamples() / device->getCurrentSampleRate(), 0) + " thousandths of a second delay" : juce::String());
}

// ---------------------------------------------------------------- the sound thread: never waits, never asks for memory

void SoundOutput::audioDeviceIOCallbackWithContext(const float* const*, int, float* const* out, int channels, int n, const juce::AudioIODeviceCallbackContext&) {
    auto* m = mixer.load(std::memory_order_acquire);
    if (m == nullptr || wrongRate || channels < 1) { for (int c = 0; c < channels; c++) if (out[c]) std::fill(out[c], out[c] + n, 0.f); return; }

    // Does the card really run at the promised speed? Timed over five seconds or more, 44,100 and 48,000 are far apart.
    const double now = juce::Time::getMillisecondCounterHiRes() * .001;
    if (counted == 0 || now - lastCall > .5) { started = now; counted = 0; }
    lastCall = now; const double t = now - started;
    if (t > 5) { const double rate = (double) counted / t; measured = rate; if (std::abs(rate / wanted - 1) > .03) { if (++late > 200) { wrongRate = true; triggerAsyncUpdate(); } } else late = 0; if (t > 30) { started = now; counted = 0; } }
    counted += n;

    if (channels >= 2) { m->process(out[0], out[1], n); for (int c = 2; c < channels; c++) std::fill(out[c], out[c] + n, 0.f); }
    else for (int i = 0; i < n; i += (int) spare.size()) { const int k = juce::jmin(n - i, (int) spare.size()); m->process(out[0] + i, spare.data(), k); for (int j = 0; j < k; j++) out[0][i + j] = .5f * (out[0][i + j] + spare[(size_t) j]); }
}

void SoundOutput::audioDeviceAboutToStart(juce::AudioIODevice* d) { counted = late = 0; if (d->getCurrentSampleRate() != wanted) { wrongRate = true; triggerAsyncUpdate(); } }
void SoundOutput::audioDeviceStopped() { if (!closing) triggerAsyncUpdate(); }
void SoundOutput::audioDeviceError(const juce::String&) { if (!closing) triggerAsyncUpdate(); }

void SoundOutput::handleAsyncUpdate() {
    if (closing) return;
    const bool rate = wrongRate; const double real = measured; close();
    if (stoppedByItself) stoppedByItself(rate ? "The sound card is not running at the speed this song needs" + (real > 0 ? " (it measures about " + number(real) + ")" : juce::String()) + ", so playing was stopped. Choose another under Sound output." : juce::String("The sound output stopped working. It may have been unplugged, or another program may have taken it. Press Play to try again."));
}
