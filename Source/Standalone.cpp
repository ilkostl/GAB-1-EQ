// The standalone app. It has what a DAW otherwise looks after: sound card, sample rate, buffer size and MIDI keyboards.
// JUCE's own app window, with a normal title bar, a short buffer to start with, and every connected keyboard switched on.
#include "PluginEditor.h"
#include <juce_audio_plugin_client/detail/juce_CheckSettingMacros.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

using namespace juce;

struct Window : StandaloneFilterWindow
{
    Window (const String& name, std::unique_ptr<StandalonePluginHolder> h) : StandaloneFilterWindow (name, Colour (0xff0f1013), std::move (h))
    {
        setUsingNativeTitleBar (true);
        setTitleBarButtonsRequired (DocumentWindow::allButtons, false);
        setResizable (true, false);
    }
};

class App final : public JUCEApplication, private AudioProcessorListener, private Timer
{
public:
    App()
    {
        PropertiesFile::Options o;
        o.applicationName = "App"; // the file beside the presets: not the visible name, which may change
        o.filenameSuffix = ".settings";
        o.folderName = gab::Core::folder().getFullPathName();
        o.osxLibrarySubFolder = "Application Support";
        settings.setStorageParameters (o);
    }
    const String getApplicationName() override { return JucePlugin_Name; }
    const String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const String&) override
    {
        AudioDeviceManager::AudioDeviceSetup first; // used until something else is chosen in the audio settings
        first.bufferSize = 128;
        auto holder = std::make_unique<StandalonePluginHolder> (settings.getUserSettings(), false, String(), &first, Array<StandalonePluginHolder::PluginInOuts>(), true);
        holder->processor->addListener (this);
        StandaloneLink::get().settings = [] { if (auto* h = StandalonePluginHolder::getInstance()) h->showAudioSettingsDialog(); };
        StandaloneLink::get().status = [] { return status(); };
        StandaloneLink::get().play = [] (const MidiMessage& m) { if (auto* h = StandalonePluginHolder::getInstance()) h->player.getMidiMessageCollector().addMessageToQueue (m.withTimeStamp (Time::getMillisecondCounterHiRes() * .001)); };
        const auto* sampler = dynamic_cast<GabSampler*> (holder->processor.get());
        const int w = sampler->core.width, h = sampler->core.height; // the window is made with JUCE's thicker title bar, which would add to them
        window = std::make_unique<Window> (getApplicationName(), std::move (holder));
        if (auto* e = window->getAudioProcessor()->getActiveEditor()) e->setSize (jlimit (760, 2600, w), jlimit (500, 1800, h));
        // without a sound card nothing would tell the sampler a sample rate, and it could not load samples
        if (auto* h = StandalonePluginHolder::getInstance(); h != nullptr && h->deviceManager.getCurrentAudioDevice() == nullptr)
        {
            h->processor->setRateAndBufferSizeDetails (48000, 512);
            h->processor->prepareToPlay (48000, 512);
        }
        window->setVisible (true);
        startTimer (5000);
    }
    void shutdown() override
    {
        stopTimer();
        StandaloneLink::get() = {};
        if (window != nullptr) window->pluginHolder->processor->removeListener (this);
        window = nullptr;
        settings.saveIfNeeded();
    }
    void systemRequestedQuit() override
    {
        if (window != nullptr) window->pluginHolder->savePluginState();
        if (ModalComponentManager::getInstance()->cancelAllModalComponents()) Timer::callAfterDelay (100, [] { if (auto* a = JUCEApplicationBase::getInstance()) a->systemRequestedQuit(); });
        else quit();
    }

private:
    // so that little is lost if the computer stops: saved a few seconds after every change, not only at the end
    void audioProcessorParameterChanged (AudioProcessor*, int, float) override {}
    void audioProcessorChanged (AudioProcessor*, const ChangeDetails&) override { changed = true; }
    void timerCallback() override
    {
        if (! changed.exchange (false) || window == nullptr) return;
        window->pluginHolder->savePluginState();
        settings.saveIfNeeded();
    }

    static var status()
    {
        auto* o = new DynamicObject();
        const var v (o);
        auto* h = StandalonePluginHolder::getInstance();
        if (h == nullptr) return v;
        auto& dm = h->deviceManager;
        if (auto* d = dm.getCurrentAudioDevice(); d != nullptr && d->isOpen())
        {
            const double sr = d->getCurrentSampleRate();
            const int n = d->getCurrentBufferSizeSamples();
            const double ms = sr > 0 ? (n + jmax (0, d->getOutputLatencyInSamples())) / sr * 1000 : 0;
            o->setProperty ("snd", d->getName() + ", " + String (sr / 1000, sr == std::floor (sr / 1000) * 1000 ? 0 : 1) + " kHz, " + String (n) + " samples, " + String (ms, ms < 10 ? 1 : 0) + " ms");
            o->setProperty ("sc", "ok");
        }
        else { o->setProperty ("snd", "No sound card: click to choose one"); o->setProperty ("sc", "wait"); }
        StringArray in;
        for (const auto& i : MidiInput::getAvailableDevices()) if (dm.isMidiInputDeviceEnabled (i.identifier)) in.add (i.name);
        o->setProperty ("midi", in.isEmpty() ? String ("MIDI: no keyboard connected") : "MIDI: " + in.joinIntoString (", "));
        o->setProperty ("mc", in.isEmpty() ? "" : "ok");
        o->setProperty ("mt", in.isEmpty() ? String ("Connect a keyboard, or click to choose one") : in.joinIntoString (", "));
        return v;
    }

    ApplicationProperties settings;
    std::unique_ptr<Window> window;
    std::atomic<bool> changed { false };
};

START_JUCE_APPLICATION (App)
