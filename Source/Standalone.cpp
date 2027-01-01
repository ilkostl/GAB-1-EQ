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

// Plays the sampler on every output pair the sound card has. JUCE's own player only knows the first pair.
struct SoundCard final : AudioIODeviceCallback
{
    explicit SoundCard (AudioProcessor& a) : p (a) {}
    void audioDeviceAboutToStart (AudioIODevice* d) override { start (d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples(), d->getActiveOutputChannels().countNumberOfSetBits()); }
    void audioDeviceStopped() override
    {
        const ScopedLock sl (lock);
        if (ready) p.releaseResources();
        ready = false;
    }
    void start (double sr, int block, int channels)
    {
        const ScopedLock sl (lock);
        if (ready) p.releaseResources();
        ready = false;
        if (sr <= 0 || block <= 0) return;
        most = block; pairs = jlimit (1, p.getBusCount (false), channels / 2);
        auto l = p.getBusesLayout();
        for (int i = 0; i < l.outputBuses.size(); ++i) l.outputBuses.getReference (i) = i < pairs ? AudioChannelSet::stereo() : AudioChannelSet::disabled();
        if (! p.setBusesLayout (l)) { p.enableAllBuses(); pairs = p.getBusCount (false); }
        buffer.setSize (jmax (2, p.getTotalNumOutputChannels()), block);
        midi.reset (sr);
        p.setProcessingPrecision (AudioProcessor::singlePrecision);
        p.setRateAndBufferSizeDetails (sr, block);
        p.prepareToPlay (sr, block);
        ready = true;
    }
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int outs, int n, const AudioIODeviceCallbackContext&) override
    {
        const ScopedLock sl (lock);
        for (int at = 0; at < n;)
        {
            const int m = ready ? jmin (most, n - at) : n - at;
            bool sound = false;
            if (ready)
            {
                AudioBuffer<float> b (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), m);
                b.clear(); notes.clear();
                midi.removeNextBlockOfMessages (notes, m);
                const ScopedLock pl (p.getCallbackLock());
                if (! p.isSuspended()) { p.processBlock (b, notes); sound = true; }
            }
            for (int c = 0; c < outs; ++c)
            {
                if (out[c] == nullptr) continue;
                if (! sound || c >= buffer.getNumChannels()) FloatVectorOperations::clear (out[c] + at, m);
                else if (outs == 1) { FloatVectorOperations::copyWithMultiply (out[c] + at, buffer.getReadPointer (0), .5f, m); FloatVectorOperations::addWithMultiply (out[c] + at, buffer.getReadPointer (1), .5f, m); }
                else FloatVectorOperations::copy (out[c] + at, buffer.getReadPointer (c), m);
            }
            at += m;
        }
    }
    AudioProcessor& p;
    MidiMessageCollector midi;
    MidiBuffer notes;
    AudioBuffer<float> buffer;
    CriticalSection lock;
    int most = 0, pairs = 1;
    bool ready = false;
};

class App final : public JUCEApplication, private AudioProcessorListener, private MidiInputCallback, private Timer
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
        auto holder = std::make_unique<StandalonePluginHolder> (settings.getUserSettings(), false, String(), &first, Array<StandalonePluginHolder::PluginInOuts> { { 0, (short) (gab::MAXPAIRS * 2) } }, true);
        holder->player.setProcessor (nullptr); // SoundCard plays instead
        card = std::make_unique<SoundCard> (*holder->processor);
        holder->deviceManager.addAudioCallback (card.get());
        holder->processor->addListener (this);
        StandaloneLink::get().settings = [] { if (auto* h = StandalonePluginHolder::getInstance()) h->showAudioSettingsDialog(); };
        StandaloneLink::get().status = [this] { return statusNow(); };
        StandaloneLink::get().audio = [this] (const var& a) { return audio (a); };
        StandaloneLink::get().midiOut = [this] (const String& d, const MidiMessage& m) { send (d, m); };
        StandaloneLink::get().play = [this] (const String& d, const MidiMessage& m) { hear (d.isEmpty() ? String ("Test keyboard") : d, m.withTimeStamp (Time::getMillisecondCounterHiRes() * .001)); };
        auto* sampler = dynamic_cast<GabSampler*> (holder->processor.get());
        // every device is heard on its own, so that a controller can be told from the keyboard; hear() hands the notes on
        core = &sampler->core;
        core->useDevices();
        holder->deviceManager.removeMidiInputDeviceCallback ({}, &holder->player);
        holder->deviceManager.addMidiInputDeviceCallback ({}, this);
        const int w = sampler->core.width, h = sampler->core.height; // the window is made with JUCE's thicker title bar, which would add to them
        window = std::make_unique<Window> (getApplicationName(), std::move (holder));
        if (auto* e = window->getAudioProcessor()->getActiveEditor()) { const auto r = GabEditor::windowSize (w, h); e->setSize (r.getWidth(), r.getHeight()); }
        // without a sound card nothing would tell the sampler a sample rate, and it could not load samples
        if (auto* h = StandalonePluginHolder::getInstance(); h != nullptr && h->deviceManager.getCurrentAudioDevice() == nullptr)
        {
            h->processor->setRateAndBufferSizeDetails (48000, 512);
            h->processor->prepareToPlay (48000, 512);
        }
        window->setVisible (true);
        startTimer (5000);
        Timer::callAfterDelay (1500, [] { if (auto* a = dynamic_cast<App*> (JUCEApplicationBase::getInstance())) a->connectMidi(); }); // some devices are not ready at once
    }
    void shutdown() override
    {
        stopTimer();
        StandaloneLink::get() = {};
        if (window != nullptr) { window->pluginHolder->deviceManager.removeMidiInputDeviceCallback ({}, this); window->pluginHolder->deviceManager.removeAudioCallback (card.get()); window->pluginHolder->processor->removeListener (this); }
        card = nullptr;
        core = nullptr; mouts.clear();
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

    //---------------------------------------------------------------------------------------------- MIDI, device by device
    void handleIncomingMidiMessage (MidiInput* from, const MidiMessage& m) override { hear (from != nullptr ? from->getName() : String (), m); }
    void hear (const String& device, const MidiMessage& m)
    {
        if (core != nullptr) core->fromDevice (device, m, [this] (const MidiMessage& x) { if (card != nullptr) card->midi.addMessageToQueue (x); });
    }
    // every MIDI device is closed and opened again, so that a controller that has gone silent comes back without pulling its cable
    void connectMidi()
    {
        auto* h = StandalonePluginHolder::getInstance();
        if (h == nullptr) return;
        mouts.clear();
        for (const auto& i : MidiInput::getAvailableDevices())
            if (h->deviceManager.isMidiInputDeviceEnabled (i.identifier))
            {
                h->deviceManager.setMidiInputDeviceEnabled (i.identifier, false);
                h->deviceManager.setMidiInputDeviceEnabled (i.identifier, true);
            }
    }
    void send (const String& device, const MidiMessage& m)
    {
        auto& o = mouts[device];
        if (o == nullptr) for (const auto& d : MidiOutput::getAvailableDevices()) if (d.name == device) { o = MidiOutput::openDevice (d.identifier); break; }
        if (o != nullptr) o->sendMessageNow (m);
    }

    //---------------------------------------------------------------------------------------------- what the page shows and changes
    static double delay (AudioIODevice& d)
    {
        const double sr = d.getCurrentSampleRate();
       #if JUCE_MAC
        const int buffer = 0; // on a Mac JUCE's figure has the buffer in it already; up to 0.3.1 it was counted twice
       #else
        const int buffer = d.getCurrentBufferSizeSamples();
       #endif
        return sr > 0 ? (buffer + jmax (0, d.getOutputLatencyInSamples())) / sr * 1000 : 0;
    }
    static var strings (const StringArray& l) { Array<var> a; for (const auto& s : l) a.add (s); return a; }
    var statusNow()
    {
        auto* o = new DynamicObject();
        const var v (o);
        auto* h = StandalonePluginHolder::getInstance();
        if (h == nullptr) return v;
        auto& dm = h->deviceManager;
        auto* d = dm.getCurrentAudioDevice();
        const bool ok = d != nullptr && d->isOpen();
        o->setProperty ("ok", ok);
        o->setProperty ("lat", ok ? roundToInt (delay (*d) * 10) / 10.0 : 0.0);
        StringArray in, out;
        for (const auto& i : MidiInput::getAvailableDevices()) if (dm.isMidiInputDeviceEnabled (i.identifier)) in.addIfNotAlreadyThere (i.name);
        for (const auto& i : MidiOutput::getAvailableDevices()) out.addIfNotAlreadyThere (i.name);
        for (auto i = mouts.begin(); i != mouts.end();) if (out.contains (i->first) && i->second != nullptr) ++i; else i = mouts.erase (i); // unplugged: opened again when it is back
        o->setProperty ("ins", strings (in)); o->setProperty ("mouts", strings (out));
        return v;
    }
    var audio (const var& a)
    {
        auto* o = new DynamicObject();
        const var v (o);
        auto* h = StandalonePluginHolder::getInstance();
        if (h == nullptr) return v;
        auto& dm = h->deviceManager;
        String error;
        if (a.hasProperty ("type")) dm.setCurrentAudioDeviceType (a["type"].toString(), true);
        else if (a.hasProperty ("out") || a.hasProperty ("rate") || a.hasProperty ("buf"))
        {
            auto s = dm.getAudioDeviceSetup();
            if (a.hasProperty ("out")) { s.outputDeviceName = a["out"].toString(); s.useDefaultOutputChannels = true; }
            if (a.hasProperty ("rate")) s.sampleRate = a["rate"];
            if (a.hasProperty ("buf")) s.bufferSize = a["buf"];
            error = dm.setAudioDeviceSetup (s, true);
        }
        else if (a.hasProperty ("scan")) { if (auto* t = dm.getCurrentDeviceTypeObject()) t->scanForDevices(); connectMidi(); }
        else if (a.hasProperty ("panel")) { if (auto* d = dm.getCurrentAudioDevice(); d != nullptr && d->hasControlPanel() && d->showControlPanel()) dm.restartLastAudioDevice(); }
        StringArray types;
        for (auto* t : dm.getAvailableDeviceTypes()) types.add (t->getTypeName());
        o->setProperty ("types", strings (types)); o->setProperty ("type", dm.getCurrentAudioDeviceType()); o->setProperty ("error", error);
        if (auto* t = dm.getCurrentDeviceTypeObject()) o->setProperty ("outs", strings (t->getDeviceNames (false)));
        o->setProperty ("out", dm.getAudioDeviceSetup().outputDeviceName);
        if (auto* d = dm.getCurrentAudioDevice())
        {
            Array<var> rates, sizes;
            for (const double r : d->getAvailableSampleRates()) rates.add (r);
            for (const int n : d->getAvailableBufferSizes()) sizes.add (n);
            o->setProperty ("rates", rates); o->setProperty ("bufs", sizes); o->setProperty ("rate", d->getCurrentSampleRate()); o->setProperty ("buf", d->getCurrentBufferSizeSamples()); o->setProperty ("panel", d->hasControlPanel());
        }
        return v;
    }

    gab::Core* core = nullptr;
    std::unique_ptr<SoundCard> card;
    std::map<String, std::unique_ptr<MidiOutput>> mouts;
    ApplicationProperties settings;
    std::unique_ptr<Window> window;
    std::atomic<bool> changed { false };
};

START_JUCE_APPLICATION (App)
