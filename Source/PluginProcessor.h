#pragma once
#include "Core.h"
#include <juce_audio_processors/juce_audio_processors.h>

class GabSampler : public juce::AudioProcessor
{
public:
    GabSampler();

    gab::Core core;

    void prepareToPlay (double rate, int) override { core.prepare (rate); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    bool canAddBus (bool isInput) const override { return ! isInput; }
    bool canRemoveBus (bool isInput) const override { return ! isInput; }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return JucePlugin_Name; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& b) override { core.save (b); }
    void setStateInformation (const void* d, int n) override { core.load (d, n); }

private:
    static BusesProperties outputs();
    juce::AudioBuffer<float> spare; // stands in for the main output should a host switch that off
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GabSampler)
};
