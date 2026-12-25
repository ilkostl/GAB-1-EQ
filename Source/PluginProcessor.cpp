#include "PluginProcessor.h"
#include "BinaryData.h"
#include "PluginEditor.h"

using namespace juce;

AudioProcessor::BusesProperties GabSampler::outputs()
{
    // the first is always there; the others are for hosts that give single drums or instruments their own channel
    BusesProperties b;
    for (int i = 0; i < gab::MAXPAIRS; ++i) b.addBus (false, i == 0 ? String ("Main 1-2") : "Out " + String (i * 2 + 1) + "-" + String (i * 2 + 2), AudioChannelSet::stereo(), i == 0);
    return b;
}

GabSampler::GabSampler() : AudioProcessor (outputs())
{
    core.loadDefault (String::fromUTF8 (BinaryData::default_json, BinaryData::default_jsonSize));
    core.changed = [this] { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); };
}

bool GabSampler::isBusesLayoutSupported (const BusesLayout& l) const
{
    if (! l.inputBuses.isEmpty() || l.outputBuses.isEmpty() || l.getMainOutputChannelSet() != AudioChannelSet::stereo()) return false;
    for (const auto& b : l.outputBuses) if (! b.isDisabled() && b != AudioChannelSet::stereo()) return false;
    return true;
}

void GabSampler::processBlock (AudioBuffer<float>& b, MidiBuffer& midi)
{
    const ScopedNoDenormals nd;
    const int n = b.getNumSamples(), pairs = jmin (gab::MAXPAIRS, getBusCount (false));
    if (n <= 0) { midi.clear(); return; }
    float* out[gab::MAXPAIRS * 2] {};
    for (int i = 0; i < pairs; ++i)
        if (const auto* bus = getBus (false, i); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() == 2)
            for (int c = 0; c < 2; ++c)
                if (const int x = getChannelIndexInProcessBlockBuffer (false, i, c); x >= 0 && x < b.getNumChannels()) out[i * 2 + c] = b.getWritePointer (x);
    if (out[0] == nullptr || out[1] == nullptr)
    {
        spare.setSize (2, n, false, false, true);
        out[0] = spare.getWritePointer (0); out[1] = spare.getWritePointer (1);
    }
    double bpm = 0;
    if (auto* ph = getPlayHead()) if (const auto pos = ph->getPosition()) if (const auto t = pos->getBpm()) bpm = *t;
    core.process (out, jmax (1, pairs), n, midi, bpm > 1 ? bpm : 0, isNonRealtime());
    midi.clear();
}
void GabSampler::processBlockBypassed (AudioBuffer<float>& b, MidiBuffer& midi)
{
    // keys that are let go meanwhile must not sound for ever afterwards
    processBlock (b, midi);
    b.clear();
}

AudioProcessorEditor* GabSampler::createEditor() { return new GabEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GabSampler(); }
