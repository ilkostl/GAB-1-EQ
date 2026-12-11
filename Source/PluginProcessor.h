// GAB-1 COMP - Compressor by Elteko Sound Design

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "CompMath.h"
#include "Parameters.h"

// Hands values from the audio thread to the display without locks: the audio
// side keeps the highest value since the display last looked.
class PeakHandoff
{
public:
    void push (float v) noexcept
    {
        auto old = value.load (std::memory_order_relaxed);
        while (v > old && ! value.compare_exchange_weak (old, v, std::memory_order_relaxed)) {}
    }

    // Returns the highest value since the last call (or `fallback` if nothing came)
    float take (float fallback) noexcept
    {
        const float v = value.exchange (empty, std::memory_order_relaxed);
        return v == empty ? fallback : v;
    }

private:
    static constexpr float empty = -1.0e30f;
    std::atomic<float> value { empty };
};

class CompProcessor : public juce::AudioProcessor,
                      private juce::AsyncUpdater,
                      private juce::AudioProcessorValueTreeState::Listener
{
public:
    CompProcessor();
    ~CompProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Every control back to how a new GAB-1 COMP starts
    void resetToDefaults();

    //==============================================================================
    // PRESETS: one small file per preset (.gabcomp) in a folder you choose.
    // A preset holds the sound controls; COMP ON and LOOK-AHEAD stay as they are,
    // so loading a preset never switches the compressor off or adds delay.
    static constexpr const char* presetExtension = ".gabcomp";
    juce::File getPresetFolder();
    void setPresetFolder (const juce::File&);
    juce::Array<juce::File> listPresets();
    bool savePreset (const juce::File&);
    bool loadPreset (const juce::File&);
    bool deleteCurrentPreset();                 // moves the file to the Trash / Recycle Bin
    juce::String getPresetName() const;         // "Default" until a preset is loaded or saved
    juce::File getPresetFile() const;           // empty if the current settings aren't from a file

    // Compressor on/off (linked to the DAW's own bypass)
    bool isCompBypassed() const { return bypassRaw->load() > 0.5f; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    // LOOK-AHEAD: the audio is delayed by this many samples while the detector
    // hears it early. The dry path (MIX, COMP OFF) gets exactly the same delay, and
    // the delay is reported to the DAW so it can line everything up. None = 0.
    int lookAheadSamples() const;
    int getLookAheadIndex() const { return juce::jlimit (0, (int) gabcomp::lookAheadMs.size() - 1, (int) std::lround (lookAheadRaw->load())); }

    // Meter feeds for the display (highest value since the display last read)
    PeakHandoff meterGainReduction;  // dB, positive = reduction
    PeakHandoff meterInput, meterInputR;     // dBFS peak per channel, before the compressor
    PeakHandoff meterOutput, meterOutputR;   // dBFS peak per channel, after everything
    std::atomic<bool> scNoSignal { false };   // EXT hint: nothing has come in on the sidechain for a few seconds
    PeakHandoff meterDetector;       // dBFS peak the detector hears (after sidechain HPF)

    juce::AudioProcessorValueTreeState apvts;

private:
    void readTargets (bool snap);
    void setPresetInfo (const juce::String& name, const juce::File& file);
    juce::PropertiesFile& settings();
    std::unique_ptr<juce::PropertiesFile> settingsFile;
    void handleAsyncUpdate() override;
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }

    static constexpr int maxChannels = 2;

    std::atomic<float>* thresholdRaw = nullptr;
    std::atomic<float>* ratioRaw = nullptr;
    std::atomic<float>* kneeRaw = nullptr;
    std::atomic<float>* attackRaw = nullptr;
    std::atomic<float>* releaseRaw = nullptr;
    std::atomic<float>* autoRelRaw = nullptr;
    std::atomic<float>* scHpfRaw = nullptr;
    std::atomic<float>* makeupRaw = nullptr;
    std::atomic<float>* mixRaw = nullptr;
    std::atomic<float>* bypassRaw = nullptr;
    std::atomic<float>* scExtRaw = nullptr;
    std::atomic<float>* scListenRaw = nullptr;
    std::atomic<float>* scLpfRaw = nullptr;
    std::atomic<float>* ratioInfRaw = nullptr;
    std::atomic<float>* lookAheadRaw = nullptr;
    juce::AudioProcessorParameter* bypassParam = nullptr;
    gabcomp::LookAheadDelay audioDelay, heardDelay;
    gabcomp::RunningMax grHold;

    gabcomp::Smoother threshold, ratio, knee, logAttack, logRelease, autoMix,
                      logHpf, logLpf, makeup, mix, onMix, extMix, listenMix;

    gabcomp::HighPass hpf, lpf;
    std::array<gabcomp::LowPassState, maxChannels> lpState, scLpState;
    double scSilentSamples = 0.0;
    std::array<gabcomp::HighPassState, maxChannels> hpfState, scHpfState;
    gabcomp::Envelope manualEnv;
    gabcomp::AutoRelease autoEnv;

    double fastRelCoeff = 0.0, slowAttCoeff = 0.0, slowRelCoeff = 0.0;
    double sampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompProcessor)
};
