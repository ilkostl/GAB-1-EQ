// GAB-2 EQ - Parametric EQ by Elteko Sound Design

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "EqMath.h"
#include "Parameters.h"

// Hands audio from the audio thread to the analyzer display without locks or
// memory allocation. If the display falls behind, samples are simply dropped:
// the audio itself is never affected.
class AnalyzerFifo
{
public:
    void push (const float* data, int num) noexcept
    {
        const auto scope = fifo.write (num);
        if (scope.blockSize1 > 0)
            std::copy (data, data + scope.blockSize1, buffer.begin() + scope.startIndex1);
        if (scope.blockSize2 > 0)
            std::copy (data + scope.blockSize1, data + scope.blockSize1 + scope.blockSize2,
                       buffer.begin() + scope.startIndex2);
    }

    int pull (float* dest, int maxNum) noexcept
    {
        const auto scope = fifo.read (juce::jmin (maxNum, fifo.getNumReady()));
        if (scope.blockSize1 > 0)
            std::copy (buffer.begin() + scope.startIndex1, buffer.begin() + scope.startIndex1 + scope.blockSize1, dest);
        if (scope.blockSize2 > 0)
            std::copy (buffer.begin() + scope.startIndex2, buffer.begin() + scope.startIndex2 + scope.blockSize2,
                       dest + scope.blockSize1);
        return scope.blockSize1 + scope.blockSize2;
    }

private:
    static constexpr int capacity = 1 << 15;
    juce::AbstractFifo fifo { capacity };
    std::array<float, capacity> buffer {};
};

class Gab1Processor : public juce::AudioProcessor
{
public:
    Gab1Processor();
    ~Gab1Processor() override = default;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    // Some hosts bypass by calling this instead of using our bypass parameter. It runs the
    // normal processing with the EQ faded out, so the latency (and the fade) stay the same.
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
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

    // Current settings of a node as they sound (for drawing the curve and for the audio).
    // With the 73 / PT tick on, these follow the classic EQ (snapped frequencies, fixed Q, ...).
    gab1::NodeSettings getNodeSettings (int node) const;

    // 73 / PT ticks (message thread only). Ticking one stores your band settings and sets the bands
    // up like the classic EQ (and selects Analog for 73, Tube for PT); unticking brings your own
    // settings back.
    int getClassicModel() const { return juce::jlimit (0, gab1::numClassicModels - 1, juce::roundToInt (classicRaw->load())); }
    void setClassicModel (int model);

    // RESET: every setting back to its default (73 / PT off, their memories and yours cleared)
    void resetToDefaults();

    // PRESETS (same as GAB-1 COMP): one small file per preset (.gab2eq) in a folder you choose.
    // A preset holds every control except EQ ON (so loading one never switches the EQ off), plus
    // the 73 / PT memories and the graph's display range.
    static constexpr const char* presetExtension = ".gab2eq";
    juce::File getPresetFolder();
    void setPresetFolder (const juce::File&);
    juce::Array<juce::File> listPresets();
    bool savePreset (const juce::File&);
    bool loadPreset (const juce::File&);
    bool deleteCurrentPreset();                 // moves the file to the Trash / Recycle Bin
    juce::String getPresetName() const;         // "Default" until a preset is loaded or saved
    juce::File getPresetFile() const;           // empty if the current settings aren't from a file

    // Level meter: the highest peak per channel since the last call (and resets it).
    // input = after the INPUT knob (what goes into the EQ), else the final output.
    float takeMeterPeak (bool input, int channel)
    {
        auto& m = input ? meterIn : meterOut;
        return channel < maxChannels ? m[(size_t) channel].exchange (0.0f, std::memory_order_relaxed) : 0.0f;
    }
    bool isNodeUsed (int node) const { return getClassicModel() == gab1::classicNone || gab1::classic::rule (getClassicModel(), node).used; }
    // What a knob or a node drag may set under the current model (snapped / clamped); unchanged without one
    float snapParamValue (int node, const juce::String& name, float value) const;
    double getCurrentSampleRate() const { return currentSampleRate.load(); }

    // IMPACT as a gain multiplier: knob at 0% -> x1 (as set), +100% -> x2,
    // -100% -> x0 (flat), -200% -> x-1 (mirror image), +200% -> x3.
    // A band's final gain (GAIN x IMPACT) never goes beyond +/-24 dB.
    double getImpact() const { return 1.0 + impactRaw->load() / 100.0; }
    static constexpr double maxImpactGainDb = 24.0;
    static double finalBandGainDb (double gainDb, double impact) { return juce::jlimit (-maxImpactGainDb, maxImpactGainDb, gainDb * impact); }

    // Constant latency in every mode (the colour stage's oversampling), reported to the host
    static constexpr int latencySamples = gab1::ColourStage::latencySamples;

    // EQ on/off (linked to the DAW's own bypass)
    bool isEqBypassed() const { return bypassRaw->load() > 0.5f; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    // Colour stage (Analog / Tube) after the EQ
    int getMode() const { return juce::jlimit (0, gab1::numModes - 1, juce::roundToInt (modeRaw->load())); }

    // Graph display range: +/-6, 12, 18 or 24 dB (default 12). Only changes the view, never the
    // sound or the GAIN range. Saved with the session.
    static constexpr int displayRanges[] = { 6, 12, 18, 24 };
    static constexpr int defaultDisplayRangeDb = 12;
    static int validDisplayRange (int db)
    {
        for (int r : displayRanges) if (r == db) return r;
        return defaultDisplayRangeDb;
    }
    int getDisplayRangeDb() const { return validDisplayRange ((int) apvts.state.getProperty ("displayRangeDb", defaultDisplayRangeDb)); }
    void setDisplayRangeDb (int db) { apvts.state.setProperty ("displayRangeDb", validDisplayRange (db), nullptr); }

    // Spectrum analyzer feed (post-EQ). Only filled while the editor is open.
    AnalyzerFifo analyzerFifo;
    std::atomic<bool> analyzerActive { false };

    juce::AudioProcessorValueTreeState apvts;

private:
    struct RawParams
    {
        std::atomic<float>* on = nullptr;
        std::atomic<float>* freq = nullptr;
        std::atomic<float>* gain = nullptr;  // bells
        std::atomic<float>* q = nullptr;
        std::atomic<float>* slope = nullptr; // cuts
        std::atomic<float>* type = nullptr;  // bands 1 and 5: bell / shelf
    };

    // Smoothed values shared by all channels of one node
    struct NodeState
    {
        gab1::Smoother logFreq, logQ;   // smoothed in the log domain (even glide in octaves)
        gab1::Smoother gain;            // bells: gain x IMPACT (goes to 0 dB when switched off)
        gab1::Smoother onMix;           // cuts: crossfade when switched on/off
        std::array<gab1::Smoother, gab1::numSlopes> slopeMix; // cuts: crossfade between slopes
        gab1::Smoother shelfMix;        // bands 1 and 5: crossfade bell <-> shelf
        gab1::SvfCoeffs bell, shelf;
        gab1::CutCoeffs cut;
        bool dirty = true;
    };

    // Filter memory for one node on one channel
    struct ChannelState
    {
        gab1::Svf bell, shelf;
        gab1::CutState cut;
        void reset() { bell.reset(); shelf.reset(); cut.reset(); }
    };

    static constexpr int maxChannels = 2;

    void readTargets (bool snapToTargets);
    void process (juce::AudioBuffer<float>&, bool hostBypassed);
    void updateCoeffs (int node, double freq, double q, double gainDb, double fs);

    std::array<RawParams, gab1::numNodes> raw;
    std::atomic<float>* outGainRaw = nullptr;
    std::atomic<float>* inGainRaw = nullptr;
    std::atomic<float>* impactRaw = nullptr;
    std::atomic<float>* bypassRaw = nullptr;
    std::atomic<float>* modeRaw = nullptr;
    std::atomic<float>* intensityRaw = nullptr;
    std::atomic<float>* classicRaw = nullptr;
    juce::AudioProcessorParameter* bypassParam = nullptr;

    std::array<NodeState, gab1::numNodes> nodes;
    std::array<std::array<ChannelState, gab1::numNodes>, maxChannels> channels;
    gab1::Smoother outGain, inGain;
    std::array<std::atomic<float>, maxChannels> meterIn {}, meterOut {};   // peaks since the meter last looked
    gab1::Smoother wetMix;   // EQ on/off crossfade
    bool hostBypass = false;

    // Output level and EQ on/off are applied after the colour stage's delay, so their
    // smoothed values are delayed by the same amount and stay in step with the audio.
    struct LateControls { double gain = 1.0, wet = 1.0; };
    gab1::colour::Delay<LateControls> lateControls;
    std::array<gab1::colour::Delay<double>, 2> dryDelay;   // the untouched input, for EQ off
    gab1::Smoother analogAmount, tubeAmount; // colour stage: 0 = off, 1 = Intensity 50, 2 = Intensity 100
    gab1::ColourStage colourStage;
    std::array<gab1::ColourChannel, maxChannels> colourChannels;

    // Hidden tone curves (after the colour stage): 0 = off, 1 = Intensity 50, 2 = Intensity 100
    gab1::Smoother analogCurveAmount, tubeCurveAmount;
    gab1::ToneCurve analogTone, tubeTone;
    std::array<gab1::ToneCurve::Channel, maxChannels> analogToneChannels, tubeToneChannels;

    void setParamValue (const juce::String& id, float value);
    juce::ValueTree captureBands() const;
    void restoreBands (const juce::ValueTree&);
    void storeChild (const juce::Identifier&, juce::ValueTree);
    gab1::NodeSettings getRawNodeSettings (int node) const;

    std::atomic<double> currentSampleRate { 44100.0 };

    void setPresetInfo (const juce::String& name, const juce::File& file);
    juce::PropertiesFile& settings();
    std::unique_ptr<juce::PropertiesFile> settingsFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Gab1Processor)
};
