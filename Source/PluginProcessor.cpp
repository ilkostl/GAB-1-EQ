// GAB-2 EQ - Parametric EQ by Elteko Sound Design

#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace gab1;

namespace
{
    // Two-pole smoother time constant: settles in about 50 ms. Measured with every
    // control slammed end to end, leftover click energy stays below -100 dB.
    constexpr double smoothingTimeConstant = 0.008;
}

Gab1Processor::Gab1Processor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GAB2EQ", createParameterLayout())
{
    for (int node = 0; node < numNodes; ++node)
    {
        auto& r = raw[(size_t) node];
        r.on   = apvts.getRawParameterValue (paramId (node, "on"));
        r.freq = apvts.getRawParameterValue (paramId (node, "freq"));
        r.q    = apvts.getRawParameterValue (paramId (node, "q"));

        if (isCutNode (node))
            r.slope = apvts.getRawParameterValue (paramId (node, "slope"));
        else
            r.gain = apvts.getRawParameterValue (paramId (node, "gain"));

        if (canBeShelf (node))
            r.type = apvts.getRawParameterValue (paramId (node, "type"));
    }

    outGainRaw = apvts.getRawParameterValue (outputGainId);
    impactRaw  = apvts.getRawParameterValue (impactId);
    bypassRaw  = apvts.getRawParameterValue (bypassId);
    bypassParam = apvts.getParameter (bypassId);
    modeRaw      = apvts.getRawParameterValue (modeId);
    intensityRaw = apvts.getRawParameterValue (intensityId);

    setLatencySamples (latencySamples);
}

juce::AudioProcessorValueTreeState::ParameterLayout Gab1Processor::createParameterLayout()
{
    using namespace juce;

    AudioProcessorValueTreeState::ParameterLayout layout;

    const auto freqAttr = AudioParameterFloatAttributes()
                              .withStringFromValueFunction ([] (float v, int) { return formatFreq (v); })
                              .withValueFromStringFunction ([] (const String& t) { return parseFreq (t); });

    const auto gainAttr = AudioParameterFloatAttributes()
                              .withStringFromValueFunction ([] (float v, int) { return formatGain (v); })
                              .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); });

    const auto qAttr = AudioParameterFloatAttributes()
                           .withStringFromValueFunction ([] (float v, int) { return String (v, 2); })
                           .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); });

    const float bellDefaults[numBells] = { 100.0f, 300.0f, 1000.0f, 3000.0f, 8000.0f };

    for (int node = 0; node < numNodes; ++node)
    {
        const auto name = nodeName (node);

        if (isCutNode (node))
        {
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramId (node, "on"), 1 },
                                                               name + " On", false));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { paramId (node, "freq"), 1 },
                                                                name + " Freq", logRange (minFreq, maxFreq),
                                                                node == lowCutNode ? 80.0f : 16000.0f, freqAttr));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { paramId (node, "q"), 1 },
                                                                name + " Q", logRange (0.5f, 10.0f),
                                                                (float) butterworthQ, qAttr));
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { paramId (node, "slope"), 1 },
                                                                 name + " Slope",
                                                                 StringArray { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct" }, 1));
        }
        else
        {
            layout.add (std::make_unique<AudioParameterBool> (ParameterID { paramId (node, "on"), 1 },
                                                               name + " On", true));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { paramId (node, "freq"), 1 },
                                                                name + " Freq", logRange (minFreq, maxFreq),
                                                                bellDefaults[node - 1], freqAttr));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { paramId (node, "gain"), 1 },
                                                                name + " Gain",
                                                                NormalisableRange<float> (-maxBandGainDb, maxBandGainDb, 0.01f),
                                                                0.0f, gainAttr));
            layout.add (std::make_unique<AudioParameterFloat> (ParameterID { paramId (node, "q"), 1 },
                                                                name + " Q", logRange (0.1f, 18.0f), 1.0f, qAttr));

            if (canBeShelf (node))
                layout.add (std::make_unique<AudioParameterChoice> (ParameterID { paramId (node, "type"), 1 }, name + " Shape",
                                                                     StringArray { "Bell", node == lowShelfNode ? "Low Shelf" : "High Shelf" }, 0));
        }
    }

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { outputGainId, 1 }, "Output",
                                                        NormalisableRange<float> (-maxOutputGainDb, maxOutputGainDb, 0.01f),
                                                        0.0f, gainAttr));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { impactId, 1 }, "Impact",
                                                        NormalisableRange<float> (-200.0f, 200.0f, 1.0f), 0.0f,
                                                        AudioParameterFloatAttributes()
                                                            .withStringFromValueFunction ([] (float v, int) { const int i = roundToInt (v); return (i > 0 ? "+" : "") + String (i) + "%"; })
                                                            .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); })));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { modeId, 1 }, "Mode",
                                                         StringArray { "Digital", "Analog", "Tube" }, modeDigital));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { intensityId, 1 }, "Intensity",
                                                        NormalisableRange<float> (0.0f, 100.0f, 1.0f), (float) intensityDefault,
                                                        AudioParameterFloatAttributes()
                                                            .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + "%"; })
                                                            .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { bypassId, 1 }, "Bypass", false));
    return layout;
}

//==============================================================================
bool Gab1Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return out == layouts.getMainInputChannelSet();
}

void Gab1Processor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate.store (sampleRate);

    for (auto& s : nodes)
    {
        for (auto* sm : { &s.logFreq, &s.logQ, &s.gain, &s.onMix, &s.shelfMix })
            sm->prepare (sampleRate, smoothingTimeConstant);
        for (auto& sm : s.slopeMix)
            sm.prepare (sampleRate, smoothingTimeConstant);
    }

    outGain.prepare (sampleRate, smoothingTimeConstant);
    wetMix.prepare (sampleRate, smoothingTimeConstant);
    analogAmount.prepare (sampleRate, smoothingTimeConstant);
    tubeAmount.prepare (sampleRate, smoothingTimeConstant);
    colourStage.prepare (sampleRate);
    setLatencySamples (latencySamples);

    readTargets (true);
    reset();
}

void Gab1Processor::reset()
{
    for (auto& ch : channels)
        for (auto& cs : ch)
            cs.reset();

    for (auto& c : colourChannels)
        c.reset();

    for (auto& d : dryDelay)
        d.reset();
    lateControls.reset ({ outGain.current(), wetMix.current() });
}

void Gab1Processor::readTargets (bool snapToTargets)
{
    auto setTarget = [snapToTargets] (Smoother& smoother, double value)
    {
        if (snapToTargets)
            smoother.snapTo (value);
        else
            smoother.setTarget (value);
    };

    const double impact = getImpact();

    for (int node = 0; node < numNodes; ++node)
    {
        const auto& r = raw[(size_t) node];
        auto& s = nodes[(size_t) node];
        const bool on = r.on->load() > 0.5f;

        setTarget (s.logFreq, std::log ((double) r.freq->load()));
        setTarget (s.logQ,    std::log ((double) r.q->load()));

        if (isCutNode (node))
        {
            setTarget (s.onMix, on ? 1.0 : 0.0);
            const int slope = juce::jlimit (0, numSlopes - 1, juce::roundToInt (r.slope->load()));
            for (int i = 0; i < numSlopes; ++i)
                setTarget (s.slopeMix[(size_t) i], i == slope ? 1.0 : 0.0);
        }
        else
        {
            // A bell at 0 dB is a perfect pass-through, so switching a band off
            // simply glides its gain to 0 dB: no click, no phase jump.
            // IMPACT scales every bell's gain the same way, through the same smoothing.
            setTarget (s.gain, on ? finalBandGainDb ((double) r.gain->load(), impact) : 0.0);

            if (r.type != nullptr)
                setTarget (s.shelfMix, r.type->load() > 0.5f ? 1.0 : 0.0);
        }

        if (snapToTargets)
            s.dirty = true;
    }

    setTarget (outGain, (double) juce::Decibels::decibelsToGain (outGainRaw->load()));
    setTarget (wetMix, (bypassRaw->load() > 0.5f || hostBypass) ? 0.0 : 1.0);

    // Mode and Intensity: each circuit fades in or out smoothly. Digital = both at exactly 0.
    const double intensity = (double) intensityRaw->load();
    const int mode = getMode();
    setTarget (analogAmount, mode == modeAnalog ? analogAmountFromIntensity (intensity) : 0.0);
    setTarget (tubeAmount,   mode == modeTube   ? tubeAmountFromIntensity (intensity) : 0.0);
}

void Gab1Processor::updateCoeffs (int node, double freq, double q, double gainDb, double fs)
{
    auto& s = nodes[(size_t) node];

    if (isCutNode (node))
        s.cut = cutCoeffs (node == lowCutNode, freq, q, fs);
    else
    {
        s.bell = bellCoeffs (freq, gainDb, q, fs);
        if (canBeShelf (node))
            s.shelf = shelfCoeffs (node, freq, gainDb, q, fs);
    }
}

void Gab1Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    process (buffer, false);
}

void Gab1Processor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    process (buffer, true);
}

void Gab1Processor::process (juce::AudioBuffer<float>& buffer, bool hostBypassed)
{
    juce::ScopedNoDenormals noDenormals;
    hostBypass = hostBypassed;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    const int numCh = juce::jmin (numIn, buffer.getNumChannels(), maxChannels);
    const double fs = currentSampleRate.load();

    readTargets (false);

    float* data[maxChannels] = {};
    for (int ch = 0; ch < numCh; ++ch)
        data[ch] = buffer.getWritePointer (ch);

    auto& lc = nodes[(size_t) lowCutNode];
    auto& hc = nodes[(size_t) highCutNode];

    // All four slopes always run, so switching slope (or switching the cut on)
    // crossfades cleanly instead of jumping
    auto runCut = [] (ChannelState& cs, const NodeState& s, double x, double onMix, const double* weights)
    {
        const double y = cs.cut.process (x, s.cut, weights);
        return x + onMix * (y - x);
    };

    for (int i = 0; i < numSamples; ++i)
    {
        // Settings glide sample by sample while they are changing
        for (int node = 0; node < numNodes; ++node)
        {
            auto& s = nodes[(size_t) node];

            if (s.dirty || s.logFreq.isSmoothing() || s.logQ.isSmoothing() || s.gain.isSmoothing())
            {
                updateCoeffs (node, std::exp (s.logFreq.next()), std::exp (s.logQ.next()), s.gain.next(), fs);
                s.dirty = false;
            }
        }

        const double lcOn = lc.onMix.next(), hcOn = hc.onMix.next();
        double lcW[numSlopes], hcW[numSlopes];
        for (int k = 0; k < numSlopes; ++k)
        {
            lcW[k] = lc.slopeMix[(size_t) k].next();
            hcW[k] = hc.slopeMix[(size_t) k].next();
        }
        // Output level and EQ on/off belong to the audio leaving the colour stage's delay
        const auto late = lateControls.push ({ outGain.next(), wetMix.next() });
        const double analogAmt = analogAmount.next(), tubeAmt = tubeAmount.next();
        const double lowShelfMix  = nodes[(size_t) lowShelfNode].shelfMix.next();
        const double highShelfMix = nodes[(size_t) highShelfNode].shelfMix.next();

        for (int ch = 0; ch < numCh; ++ch)
        {
            auto& cs = channels[(size_t) ch];
            const double dry = data[ch][i];

            double x = runCut (cs[(size_t) lowCutNode], lc, dry, lcOn, lcW);

            for (int b = 1; b <= numBells; ++b)
            {
                auto& st = cs[(size_t) b];
                const auto& n = nodes[(size_t) b];

                if (canBeShelf (b))
                {
                    // Bell and shelf both run, so switching shape is a smooth crossfade
                    const double m = (b == lowShelfNode) ? lowShelfMix : highShelfMix;
                    const double yBell = st.bell.process (x, n.bell);
                    const double yShelf = st.shelf.process (x, n.shelf);
                    x = yBell + m * (yShelf - yBell);
                }
                else
                {
                    x = st.bell.process (x, n.bell);
                }
            }

            x = runCut (cs[(size_t) highCutNode], hc, x, hcOn, hcW);

            // Colour (Analog / Tube), with its constant latency. In Digital this is only the
            // delay: the EQ'd audio comes out bit for bit as it went in, just later.
            x = colourStage.process (colourChannels[(size_t) ch], x, analogAmt, tubeAmt);
            const double dryLate = dryDelay[(size_t) ch].push (dry);

            x *= late.gain;

            // EQ on/off: the filters keep running while off, so switching back
            // on is seamless; the change itself is a smooth crossfade
            data[ch][i] = (float) (dryLate + late.wet * (x - dryLate));
        }
    }

    // Copy the finished audio (mono sum) for the analyzer. Read-only: this never
    // changes what you hear, and it neither locks nor allocates.
    if (numCh > 0 && analyzerActive.load (std::memory_order_relaxed))
    {
        constexpr int chunk = 256;
        float mono[chunk];
        const float scale = 1.0f / (float) numCh;

        for (int start = 0; start < numSamples; start += chunk)
        {
            const int len = juce::jmin (chunk, numSamples - start);
            for (int i = 0; i < len; ++i)
            {
                float sum = 0.0f;
                for (int ch = 0; ch < numCh; ++ch)
                    sum += data[ch][start + i];
                mono[i] = sum * scale;
            }
            analyzerFifo.push (mono, len);
        }
    }
}

//==============================================================================
NodeSettings Gab1Processor::getNodeSettings (int node) const
{
    const auto& r = raw[(size_t) node];
    NodeSettings s;
    s.enabled = r.on->load() > 0.5f;
    s.freq    = r.freq->load();
    s.q       = r.q->load();
    s.gainDb  = r.gain != nullptr ? (double) r.gain->load() : 0.0;
    s.shelf   = r.type != nullptr && r.type->load() > 0.5f;
    s.slopeIndex = r.slope != nullptr ? juce::jlimit (0, numSlopes - 1, juce::roundToInt (r.slope->load())) : 1;
    return s;
}

void Gab1Processor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void Gab1Processor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* Gab1Processor::createEditor()
{
    return new Gab1Editor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Gab1Processor();
}
