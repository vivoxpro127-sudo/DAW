#include "MainScreen.h"

// WORKBENCH_HOME, if set, keeps songs and settings in that folder instead. Used for testing.
class Program : public juce::JUCEApplication, private juce::DarkModeSettingListener {
public:
    const juce::String getApplicationName() override { return "Song Workbench"; }
    const juce::String getApplicationVersion() override { return WORKBENCH_VERSION; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String& line) override {
        const juce::String home = juce::SystemStats::getEnvironmentVariable("WORKBENCH_HOME", {}); const bool test = home.isNotEmpty();
        const juce::File songs = test ? juce::File(home).getChildFile("Songs") : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Song Workbench"), settings = (test ? juce::File(home) : juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Song Workbench")).getChildFile("settings.json");
        juce::LookAndFeel::setDefaultLookAndFeel(&look); songs.createDirectory(); settings.getParentDirectory().createDirectory();
        session = std::make_unique<Session>(songs, juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("builtin"), settings); window = std::make_unique<Window>(*session); juce::Desktop::getInstance().addDarkModeSettingListener(this);
        juce::MessageManager::callAsync([this, line] { if (!session) return; session->start(); if (line.isNotEmpty()) anotherInstanceStarted(line); });
    }
    void shutdown() override { juce::Desktop::getInstance().removeDarkModeSettingListener(this); if (window && session) session->keepSetting("window", window->getWindowStateAsString()); window.reset(); session.reset(); juce::LookAndFeel::setDefaultLookAndFeel(nullptr); }
    void systemRequestedQuit() override {
        if (!session || !session->isBusy()) { quit(); return; }
        session->stopSaving(); juce::Timer::callAfterDelay(100, [this] { systemRequestedQuit(); });         // lets a half-made file be cleared away first
    }
    void anotherInstanceStarted(const juce::String& line) override { if (!window) return; window->toFront(true); juce::StringArray f; f.addTokens(line, true); f.trim(); juce::StringArray real; for (auto& s : f) if (const auto t = s.unquoted(); juce::File::isAbsolutePath(t) && juce::File(t).exists()) real.add(t); if (!real.isEmpty()) window->screen->take(real); }

private:
    void darkModeSettingChanged() override { if (window) window->screen->lookChanged(); }

    struct Window : juce::DocumentWindow {
        explicit Window(Session& s) : DocumentWindow("Song Workbench", Colours::now().back, allButtons), screen(new MainScreen(s)) {
            setUsingNativeTitleBar(true); setContentOwned(screen, false); setResizable(true, false); setResizeLimits(520, 560, 10000, 10000); const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay(); const auto area = display ? display->userBounds.toNearestInt() : juce::Rectangle<int>(0, 0, 1280, 900); centreWithSize(std::min(1280, area.getWidth() - 60), std::min(900, area.getHeight() - 80));
            if (const auto was = s.setting("window").toString(); was.isNotEmpty()) restoreWindowStateFromString(was); setVisible(true); screen->grabKeyboardFocus();
            // "plain" draws without the graphics card, for machines (such as the test setup) that cannot show the normal way
            if (juce::SystemStats::getEnvironmentVariable("WORKBENCH_DRAWING", {}) == "plain") if (auto* peer = getPeer()) peer->setCurrentRenderingEngine(0);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
        bool keyPressed(const juce::KeyPress& k) override { return screen->shortcut(k) || DocumentWindow::keyPressed(k); }
        MainScreen* screen;
    };
    Look look; std::unique_ptr<Session> session; std::unique_ptr<Window> window;
};

START_JUCE_APPLICATION(Program)
