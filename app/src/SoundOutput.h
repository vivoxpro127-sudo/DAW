// The sound card. Only two ways of playing exist here: Windows' sole-use mode, and Steinberg's low-delay drivers (ASIO).
// Ordinary Windows sound is left out on purpose, because it can change the sample rate without saying so.
#pragma once
#include "Mixer.h"

#include <juce_audio_devices/juce_audio_devices.h>

class SoundOutput : private juce::AudioIODeviceCallback, private juce::AsyncUpdater {
public:
    SoundOutput();
    ~SoundOutput() override;

    struct Choice { juce::String type, name; bool lowDelay = false; bool operator==(const Choice& o) const { return type == o.type && name == o.name; } juce::String label() const { return lowDelay ? name + " (low-delay driver)" : name; } };
    std::vector<Choice> choices(bool lookAgain = false);
    Choice chosen() const { return choice; }
    void choose(const Choice&);                                 // closes the old one; the next play opens the new one

    // Opens the chosen output at exactly this rate, or returns a plain explanation and stays silent.
    juce::String open(double rate, wb::Mixer&);
    void close();
    bool isOpen() const { return device != nullptr && device->isPlaying(); }
    int delay() const { return device ? device->getOutputLatencyInSamples() : 0; }
    juce::String describe() const;                              // for example "48,000 samples a second"
    juce::String warningFor(const Choice&) const;               // for drivers that may pass sound through ordinary Windows sound

    std::function<void(juce::String)> stoppedByItself;          // on the screen thread: unplugged, taken away, or running at the wrong rate

private:
    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart(juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void audioDeviceError(const juce::String&) override;
    void handleAsyncUpdate() override;

    std::vector<std::unique_ptr<juce::AudioIODeviceType>> types;
    std::unique_ptr<juce::AudioIODevice> device; Choice choice; double wanted = 0;
    std::atomic<wb::Mixer*> mixer { nullptr }; std::vector<float> spare;
    std::atomic<bool> closing { false }, wrongRate { false }; std::atomic<double> measured { 0 };
    double started = 0, lastCall = 0; int64_t counted = 0, late = 0;
};
