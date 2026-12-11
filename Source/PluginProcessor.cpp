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
    inGainRaw  = apvts.getRawParameterValue (inputGainId);
    impactRaw  = apvts.getRawParameterValue (impactId);
    bypassRaw  = apvts.getRawParameterValue (bypassId);
    bypassParam = apvts.getParameter (bypassId);
    modeRaw      = apvts.getRawParameterValue (modeId);
    intensityRaw = apvts.getRawParameterValue (intensityId);
    classicRaw   = apvts.getRawParameterValue (classicId);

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
                                                                     StringArray { "Bell", node == lowShelfNode ? "Low Shelf" : "High Shelf" },
                                                                     1));   // Bands 1 and 5 start as shelves
        }
    }

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { outputGainId, 1 }, "Output",
                                                        NormalisableRange<float> (-maxOutputGainDb, maxOutputGainDb, 0.01f),
                                                        0.0f, gainAttr));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { inputGainId, 1 }, "Input",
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

    // 73 / PT ticks. Not automatable: ticking rearranges the bands (and unticking restores them),
    // which only makes sense as a click in the window.
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { classicId, 1 }, "Classic EQ",
                                                         StringArray { "Off", "73", "PT" }, classicNone,
                                                         AudioParameterChoiceAttributes().withAutomatable (false)));

    // (the bypass stays the last parameter, as in GAB-1 EQ)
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
    inGain.prepare (sampleRate, smoothingTimeConstant);
    wetMix.prepare (sampleRate, smoothingTimeConstant);
    analogAmount.prepare (sampleRate, smoothingTimeConstant);
    tubeAmount.prepare (sampleRate, smoothingTimeConstant);
    analogCurveAmount.prepare (sampleRate, smoothingTimeConstant);
    tubeCurveAmount.prepare (sampleRate, smoothingTimeConstant);
    colourStage.prepare (sampleRate);
    analogTone.prepare (tone::analogBands, tone::numAnalogBands, sampleRate);
    tubeTone.prepare (tone::tubeBands, tone::numTubeBands, sampleRate);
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
    for (auto& c : analogToneChannels) c.reset();
    for (auto& c : tubeToneChannels) c.reset();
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
        // The settings as they sound (identical to the raw parameters unless 73 / PT is ticked)
        const auto ns = getNodeSettings (node);
        auto& s = nodes[(size_t) node];

        setTarget (s.logFreq, std::log (ns.freq));
        setTarget (s.logQ,    std::log (ns.q));

        if (isCutNode (node))
        {
            setTarget (s.onMix, ns.enabled ? 1.0 : 0.0);
            for (int i = 0; i < numSlopes; ++i)
                setTarget (s.slopeMix[(size_t) i], i == ns.slopeIndex ? 1.0 : 0.0);
        }
        else
        {
            // A bell at 0 dB is a perfect pass-through, so switching a band off
            // simply glides its gain to 0 dB: no click, no phase jump.
            // IMPACT scales every bell's gain the same way, through the same smoothing.
            setTarget (s.gain, ns.enabled ? finalBandGainDb (ns.gainDb, impact) : 0.0);

            if (canBeShelf (node))
                setTarget (s.shelfMix, ns.shelf ? 1.0 : 0.0);
        }

        if (snapToTargets)
            s.dirty = true;
    }

    setTarget (outGain, (double) juce::Decibels::decibelsToGain (outGainRaw->load()));
    setTarget (inGain,  (double) juce::Decibels::decibelsToGain (inGainRaw->load()));
    setTarget (wetMix, (bypassRaw->load() > 0.5f || hostBypass) ? 0.0 : 1.0);

    // Mode and Intensity: each circuit fades in or out smoothly. Digital = both at exactly 0.
    const double intensity = (double) intensityRaw->load();
    const int mode = getMode();
    setTarget (analogAmount, mode == modeAnalog ? analogAmountFromIntensity (intensity) : 0.0);
    setTarget (tubeAmount,   mode == modeTube   ? tubeAmountFromIntensity (intensity) : 0.0);

    // Hidden tone curves: Intensity 50 = the curve as designed, 100 = double, 0 = gone
    setTarget (analogCurveAmount, mode == modeAnalog ? intensity / 50.0 : 0.0);
    setTarget (tubeCurveAmount,   mode == modeTube   ? intensity / 50.0 : 0.0);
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

    double peakIn[maxChannels] = {}, peakOut[maxChannels] = {};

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
        analogTone.setAmount (analogCurveAmount.next());   // (only recalculates while gliding)
        tubeTone.setAmount (tubeCurveAmount.next());
        const double inG = inGain.next();
        const double lowShelfMix  = nodes[(size_t) lowShelfNode].shelfMix.next();
        const double highShelfMix = nodes[(size_t) highShelfNode].shelfMix.next();

        for (int ch = 0; ch < numCh; ++ch)
        {
            auto& cs = channels[(size_t) ch];
            const double dry = data[ch][i];

            // INPUT level (the bypassed signal stays untouched). At 0 dB this is exactly x 1.
            const double in = dry * inG;
            peakIn[ch] = std::max (peakIn[ch], std::abs (in));

            double x = runCut (cs[(size_t) lowCutNode], lc, in, lcOn, lcW);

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

            // Hidden tone curves with their level trim (exactly nothing at amount 0)
            x = analogTone.process (analogToneChannels[(size_t) ch], x);
            x = tubeTone.process (tubeToneChannels[(size_t) ch], x);
            const double dryLate = dryDelay[(size_t) ch].push (dry);

            x *= late.gain;

            // EQ on/off: the filters keep running while off, so switching back
            // on is seamless; the change itself is a smooth crossfade
            data[ch][i] = (float) (dryLate + late.wet * (x - dryLate));
            peakOut[ch] = std::max (peakOut[ch], (double) std::abs (data[ch][i]));
        }
    }

    // Level meter (read by the window; never changes the sound)
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto raise = [] (std::atomic<float>& a, double v)
        {
            if ((float) v > a.load (std::memory_order_relaxed)) a.store ((float) v, std::memory_order_relaxed);
        };
        raise (meterIn[(size_t) ch], peakIn[ch]);
        raise (meterOut[(size_t) ch], peakOut[ch]);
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
NodeSettings Gab1Processor::getRawNodeSettings (int node) const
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

NodeSettings Gab1Processor::getNodeSettings (int node) const
{
    const int model = getClassicModel();
    const auto s = getRawNodeSettings (node);
    if (model == classicNone)
        return s;

    const double band1 = classic::snapFreq (classic::rule (model, 1).freqs, (double) raw[1].freq->load());
    return classic::conform (model, node, s, band1);
}

float Gab1Processor::snapParamValue (int node, const juce::String& name, float value) const
{
    const int model = getClassicModel();
    if (model == classicNone)
        return value;

    const auto r = classic::rule (model, node);
    if (! r.used)
        return value;

    if (name == "freq")
    {
        if (r.followsBand1)
            return (float) (getNodeSettings (1).freq * classic::pultecDipRatio);
        return (float) classic::snapFreq (r.freqs, value);
    }
    if (name == "gain")
        return juce::jlimit ((float) r.minGain, (float) r.maxGain, value);
    if (name == "q")
        return (float) classic::qFor (r, getNodeSettings (node).freq, value);
    if (name == "slope" && r.slopeIndex >= 0)
        return (float) r.slopeIndex;
    if (name == "type" && canBeShelf (node))
        return r.shelf ? 1.0f : 0.0f;
    return value;
}

void Gab1Processor::setParamValue (const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
    {
        const float norm = p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (value));
        if (std::abs (p->getValue() - norm) > 1e-7f)
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (norm);
            p->endChangeGesture();
        }
    }
}

namespace
{
    const char* const nodeParamNames[] = { "on", "freq", "gain", "q", "slope", "type" };
    const juce::Identifier savedId ("ClassicSaved");                       // your own settings
    const juce::Identifier lastIds[] = { "ClassicNone", "ClassicLast73", "ClassicLastPT" };   // each tick's last settings
}

juce::ValueTree Gab1Processor::captureBands() const
{
    juce::ValueTree t ("Bands");
    for (int node = 0; node < numNodes; ++node)
        for (auto* n : nodeParamNames)
            if (auto* p = apvts.getParameter (paramId (node, n)))
                t.setProperty (paramId (node, n), p->convertFrom0to1 (p->getValue()), nullptr);
    return t;
}

void Gab1Processor::restoreBands (const juce::ValueTree& t)
{
    for (int node = 0; node < numNodes; ++node)
        for (auto* n : nodeParamNames)
            if (t.hasProperty (paramId (node, n)))
                setParamValue (paramId (node, n), (float) t.getProperty (paramId (node, n)));
}

void Gab1Processor::storeChild (const juce::Identifier& id, juce::ValueTree t)
{
    apvts.state.removeChild (apvts.state.getChildWithName (id), nullptr);
    juce::ValueTree c (id);
    c.copyPropertiesFrom (t, nullptr);
    apvts.state.appendChild (c, nullptr);
}

void Gab1Processor::setClassicModel (int model)
{
    model = juce::jlimit (0, numClassicModels - 1, model);
    const int old = getClassicModel();
    if (model == old)
        return;

    // Leaving a setting keeps it: your own settings when you tick, or the tick's own settings
    // when you untick it (or switch to the other one), so each comes back as you left it
    storeChild (old == classicNone ? savedId : lastIds[old], captureBands());

    const auto saved = apvts.state.getChildWithName (savedId);
    auto savedValue = [&] (int node, const char* n)
    {
        const auto id = paramId (node, n);
        if (saved.hasProperty (id))
            return (float) saved.getProperty (id);
        auto* p = apvts.getParameter (id);
        return p != nullptr ? p->convertFrom0to1 (p->getValue()) : 0.0f;
    };

    if (auto* p = apvts.getParameter (classicId))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) model));
        p->endChangeGesture();
    }

    if (model == classicNone)
    {
        // Unticked: your own settings come back exactly
        if (saved.isValid())
            restoreBands (saved);
        return;
    }

    // The tick's mode: 73 -> Analog, PT -> Tube
    setParamValue (modeId, (float) (model == classic73 ? modeAnalog : modeTube));

    // Ticked again: the settings you last had with this tick
    const auto last = apvts.state.getChildWithName (lastIds[model]);
    if (last.isValid())
    {
        restoreBands (last);
        return;
    }

    // First time: set the bands up like the classic EQ, starting from your own settings (snapped / clamped)
    for (int node = 0; node < numNodes; ++node)
    {
        const auto r = classic::rule (model, node);
        if (! r.used)
        {
            setParamValue (paramId (node, "on"), 0.0f);
            continue;
        }
        setParamValue (paramId (node, "on"), 1.0f);
        setParamValue (paramId (node, "freq"), snapParamValue (node, "freq", savedValue (node, "freq")));
        setParamValue (paramId (node, "q"), snapParamValue (node, "q", savedValue (node, "q")));
        if (isCutNode (node))
            setParamValue (paramId (node, "slope"), snapParamValue (node, "slope", savedValue (node, "slope")));
        else
            setParamValue (paramId (node, "gain"), snapParamValue (node, "gain", savedValue (node, "gain")));
        if (canBeShelf (node))
            setParamValue (paramId (node, "type"), r.shelf ? 1.0f : 0.0f);
    }
}

void Gab1Processor::resetToDefaults()
{
    // Back to "as new": 73 / PT off and forgotten, every parameter at its default
    // (the EQ ON button too), the display range as new
    if (auto* p = apvts.getParameter (classicId))
        p->setValueNotifyingHost (p->getDefaultValue());
    for (auto& id : { savedId, lastIds[1], lastIds[2] })
        apvts.state.removeChild (apvts.state.getChildWithName (id), nullptr);

    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (std::abs (r->getValue() - r->getDefaultValue()) > 1e-7f)
            {
                r->beginChangeGesture();
                r->setValueNotifyingHost (r->getDefaultValue());
                r->endChangeGesture();
            }
    setDisplayRangeDb (defaultDisplayRangeDb);
    setPresetInfo ({}, {});
}

//==============================================================================
// Presets (the same way as GAB-1 COMP)
namespace
{
    const juce::Identifier presetNameProp ("presetName"), presetFileProp ("presetFile");
    const char* const presetTag = "GAB2EQPreset";
    bool isPresetParam (const juce::String& id) { return id != bypassId; }   // EQ ON stays as it is
}

juce::PropertiesFile& Gab1Processor::settings()
{
    if (settingsFile == nullptr)
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "GAB-2 EQ";
        o.filenameSuffix = "settings";
        o.folderName = "Elteko Sound Design";
        o.osxLibrarySubFolder = "Application Support";
        settingsFile = std::make_unique<juce::PropertiesFile> (o);
    }
    return *settingsFile;
}

juce::File Gab1Processor::getPresetFolder()
{
    const auto fallback = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("GAB-2 EQ Presets");
    const juce::File folder (settings().getValue ("presetFolder", fallback.getFullPathName()));
    return folder.isDirectory() ? folder : fallback;
}

void Gab1Processor::setPresetFolder (const juce::File& folder)
{
    settings().setValue ("presetFolder", folder.getFullPathName());
    settings().saveIfNeeded();
}

juce::Array<juce::File> Gab1Processor::listPresets()
{
    auto files = getPresetFolder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + presetExtension);
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
               { return a.getFileNameWithoutExtension().compareNatural (b.getFileNameWithoutExtension()) < 0; });
    return files;
}

void Gab1Processor::setPresetInfo (const juce::String& name, const juce::File& file)
{
    apvts.state.setProperty (presetNameProp, name, nullptr);
    apvts.state.setProperty (presetFileProp, file.getFullPathName(), nullptr);
}

juce::String Gab1Processor::getPresetName() const
{
    const auto n = apvts.state.getProperty (presetNameProp).toString();
    return n.isEmpty() ? juce::String ("Default") : n;
}

juce::File Gab1Processor::getPresetFile() const
{
    const auto path = apvts.state.getProperty (presetFileProp).toString();
    return juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
}

bool Gab1Processor::savePreset (const juce::File& target)
{
    const auto file = target.withFileExtension (presetExtension);
    juce::XmlElement xml (presetTag);
    xml.setAttribute ("version", 1);
    xml.setAttribute ("displayRangeDb", getDisplayRangeDb());
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (isPresetParam (r->getParameterID()))
            {
                auto* e = xml.createNewChildElement ("PARAM");
                e->setAttribute ("id", r->getParameterID());
                e->setAttribute ("value", (double) r->convertFrom0to1 (r->getValue()));
            }
    // 73 / PT memories, so ticking / unticking after loading works as it did when saved
    for (auto& id : { savedId, lastIds[1], lastIds[2] })
    {
        const auto c = apvts.state.getChildWithName (id);
        if (c.isValid())
            if (auto x = c.createXml())
                xml.addChildElement (x.release());
    }

    file.getParentDirectory().createDirectory();
    if (! xml.writeTo (file))
        return false;
    setPresetInfo (file.getFileNameWithoutExtension(), file);
    return true;
}

bool Gab1Processor::loadPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName (presetTag))
        return false;

    // 73 / PT memories: the preset's own (none if it had none)
    for (auto& id : { savedId, lastIds[1], lastIds[2] })
    {
        apvts.state.removeChild (apvts.state.getChildWithName (id), nullptr);
        if (auto* x = xml->getChildByName (id.toString()))
            apvts.state.appendChild (juce::ValueTree::fromXml (*x), nullptr);
    }

    // The 73 / PT tick first (set directly: its memories are already in place), then everything else
    auto valueFor = [&xml] (juce::RangedAudioParameter* r)
    {
        float v = r->getDefaultValue();   // anything missing from an older preset: default
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            if (e->getStringAttribute ("id") == r->getParameterID())
                v = r->convertTo0to1 ((float) e->getDoubleAttribute ("value"));
        return v;
    };
    auto apply = [&] (bool classicOnly)
    {
        for (auto* prm : getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                if (isPresetParam (r->getParameterID()) && (r->getParameterID() == classicId) == classicOnly)
                {
                    r->beginChangeGesture();
                    r->setValueNotifyingHost (valueFor (r));
                    r->endChangeGesture();
                }
    };
    apply (true);
    apply (false);

    setDisplayRangeDb (xml->getIntAttribute ("displayRangeDb", defaultDisplayRangeDb));
    setPresetInfo (file.getFileNameWithoutExtension(), file);
    return true;
}

bool Gab1Processor::deleteCurrentPreset()
{
    const auto file = getPresetFile();
    if (! file.existsAsFile())
        return false;
    if (! file.moveToTrash() && ! file.deleteFile())
        return false;
    setPresetInfo ("Untitled", {});
    return true;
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
