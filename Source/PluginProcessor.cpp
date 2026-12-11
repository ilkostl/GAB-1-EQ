// GAB-1 COMP - Compressor by Elteko Sound Design

#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace gabcomp;

namespace
{
    // Settings glide over about 50 ms (two-stage smoother), so moving any knob,
    // even quickly, never clicks.
    constexpr double smoothingTimeConstant = 0.008;

    constexpr double ln10over20 = 0.11512925464970228; // ln(10) / 20

    // "Off" on the sidechain filter: a 2 Hz high-pass, which the detector can't hear
    double effectiveHpf (float hz) { return hpfIsOff (hz) ? 2.0 : (double) hz; }
    double effectiveLpf (float hz) { return lpfIsOff (hz) ? 30000.0 : (double) hz; }
}

CompProcessor::CompProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "GAB1COMP", createParameterLayout())
{
    thresholdRaw = apvts.getRawParameterValue (thresholdId);
    ratioRaw     = apvts.getRawParameterValue (ratioId);
    kneeRaw      = apvts.getRawParameterValue (kneeId);
    attackRaw    = apvts.getRawParameterValue (attackId);
    releaseRaw   = apvts.getRawParameterValue (releaseId);
    autoRelRaw   = apvts.getRawParameterValue (autoRelId);
    scHpfRaw     = apvts.getRawParameterValue (scHpfId);
    makeupRaw    = apvts.getRawParameterValue (makeupId);
    mixRaw       = apvts.getRawParameterValue (mixId);
    bypassRaw    = apvts.getRawParameterValue (bypassId);
    bypassParam  = apvts.getParameter (bypassId);
    scExtRaw     = apvts.getRawParameterValue (scExtId);
    scListenRaw  = apvts.getRawParameterValue (scListenId);
    scLpfRaw     = apvts.getRawParameterValue (scLpfId);
    ratioInfRaw  = apvts.getRawParameterValue (ratioInfId);
}

juce::AudioProcessorValueTreeState::ParameterLayout CompProcessor::createParameterLayout()
{
    using namespace juce;

    AudioProcessorValueTreeState::ParameterLayout layout;

    auto attr = [] (std::function<String (float)> toText)
    {
        return AudioParameterFloatAttributes()
                   .withStringFromValueFunction ([toText] (float v, int) { return toText (v); })
                   .withValueFromStringFunction ([] (const String& t) { return parseNumber (t); });
    };
    auto attrMs = [] (std::function<String (float)> toText)
    {
        return AudioParameterFloatAttributes()
                   .withStringFromValueFunction ([toText] (float v, int) { return toText (v); })
                   .withValueFromStringFunction ([] (const String& t) { return parseMs (t); });
    };

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { thresholdId, 1 }, "Threshold",
                    NormalisableRange<float> (minThresholdDb, maxThresholdDb, 0.1f), -18.0f,
                    attr ([] (float v) { return formatDb (v); })));

    NormalisableRange<float> ratioRange (1.0f, maxRatio, 0.01f);
    ratioRange.setSkewForCentre (4.0f);   // 1:1 to 4:1 on the left half, 4:1 to 20:1 on the right
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ratioId, 1 }, "Ratio",
                    ratioRange, 4.0f, attr ([] (float v) { return formatRatio (v); })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { kneeId, 1 }, "Knee",
                    NormalisableRange<float> (0.0f, maxKneeDb, 0.1f), 6.0f,
                    attr ([] (float v) { return v < 0.05f ? String ("Hard") : String (v, 1) + " dB"; })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { attackId, 1 }, "Attack",
                    logRange (0.1f, maxAttackMs), 10.0f, attrMs ([] (float v) { return formatMsOnly (v); })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { releaseId, 1 }, "Release",
                    logRange (10.0f, 2000.0f), 150.0f, attrMs ([] (float v) { return formatMs (v); })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { autoRelId, 1 }, "Auto Release", false));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { scHpfId, 1 }, "Sidechain HPF",
                    logRange (minHpf, maxHpf), minHpf, attr ([] (float v) { return formatHpf (v); })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { scLpfId, 1 }, "Sidechain LPF",
                    logRange (minLpf, maxLpf), maxLpf, attr ([] (float v) { return formatLpf (v); })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { ratioInfId, 1 }, "Ratio Infinity", false));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { makeupId, 1 }, "Makeup",
                    NormalisableRange<float> (0.0f, maxMakeupDb, 0.1f), 0.0f,
                    attr ([] (float v) { return formatDb (v); })));

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { mixId, 1 }, "Mix",
                    NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
                    attr ([] (float v) { return String (roundToInt (v)) + "%"; })));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { bypassId, 1 }, "Bypass", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { scExtId, 1 }, "Sidechain External", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { scListenId, 1 }, "Sidechain Listen", false));
    return layout;
}

//==============================================================================
bool CompProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    if (out != layouts.getMainInputChannelSet())
        return false;

    // Sidechain input: off, mono or stereo
    const auto sc = layouts.inputBuses.size() > 1 ? layouts.inputBuses[1] : juce::AudioChannelSet::disabled();
    return sc.isDisabled() || sc == juce::AudioChannelSet::mono() || sc == juce::AudioChannelSet::stereo();
}

void CompProcessor::prepareToPlay (double newSampleRate, int)
{
    sampleRate = newSampleRate;
    setLatencySamples (wetLatencySamples);

    for (auto* s : { &threshold, &ratio, &knee, &logAttack, &logRelease, &autoMix, &logHpf, &logLpf, &makeup, &mix, &onMix, &extMix, &listenMix })
        s->prepare (sampleRate, smoothingTimeConstant);

    fastRelCoeff = timeCoeff (AutoRelease::fastRelease, sampleRate);
    slowAttCoeff = timeCoeff (AutoRelease::slowAttack, sampleRate);
    slowRelCoeff = timeCoeff (AutoRelease::slowRelease, sampleRate);

    readTargets (true);
    reset();
}

void CompProcessor::reset()
{
    for (auto& s : hpfState)
        s.reset();
    for (auto& s : scHpfState)
        s.reset();
    for (auto& s : lpState)
        s.reset();
    for (auto& s : scLpState)
        s.reset();
    scSilentSamples = 0.0;
    scNoSignal = false;
    manualEnv.reset();
    autoEnv.reset();
}

void CompProcessor::readTargets (bool snap)
{
    auto set = [snap] (Smoother& s, double v) { if (snap) s.snapTo (v); else s.setTarget (v); };

    set (threshold,  thresholdRaw->load());
    set (ratio,      ratioInfRaw->load() > 0.5f ? infiniteRatio : (double) ratioRaw->load());
    set (knee,       kneeRaw->load());
    set (logAttack,  std::log (attackRaw->load() * 0.001));
    set (logRelease, std::log (releaseRaw->load() * 0.001));
    set (autoMix,    autoRelRaw->load() > 0.5f ? 1.0 : 0.0);
    {
        // The two sidechain filters never get closer than an octave (the editor also pushes the knobs)
        double hp = effectiveHpf (scHpfRaw->load());
        const double lp = effectiveLpf (scLpfRaw->load());
        if (! lpfIsOff (scLpfRaw->load()))
            hp = std::min (hp, lp / std::pow (2.0, (double) minFilterGapOctaves));
        set (logHpf, std::log (hp));
        set (logLpf, std::log (lp));
    }
    set (makeup,     makeupRaw->load());
    set (mix,        mixRaw->load() * 0.01);
    set (onMix,      bypassRaw->load() > 0.5f ? 0.0 : 1.0);
    set (extMix,     scExtRaw->load() > 0.5f ? 1.0 : 0.0);
    set (listenMix,  scListenRaw->load() > 0.5f ? 1.0 : 0.0);
}

void CompProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();

    // Main audio (bus 0) and the optional sidechain input (bus 1)
    auto mainBuf = getBusBuffer (buffer, true, 0);
    const int numCh = juce::jmin (mainBuf.getNumChannels(), maxChannels);
    if (numCh == 0 || numSamples == 0)
        return;

    int scCh = 0;
    const float* sc[maxChannels] = {};
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto scBuf = getBusBuffer (buffer, true, 1);
        scCh = juce::jmin (scBuf.getNumChannels(), maxChannels);
        for (int ch = 0; ch < scCh; ++ch)
            sc[ch] = scBuf.getReadPointer (ch);
    }

    readTargets (false);

    float* data[maxChannels] = {};
    for (int ch = 0; ch < numCh; ++ch)
        data[ch] = mainBuf.getWritePointer (ch);

    // Time constants: recalculated only while their knob is moving
    double attackCoeff  = timeCoeff (std::exp (logAttack.current()), sampleRate);
    double releaseCoeff = timeCoeff (std::exp (logRelease.current()), sampleRate);
    hpf.set (std::exp (logHpf.current()), sampleRate);
    lpf.set (std::exp (logLpf.current()), sampleRate);
    float maxInCh[maxChannels] = {}, maxOutCh[maxChannels] = {};
    float maxScRaw = 0.0f;

    float maxGr = 0.0f, maxIn = 0.0f, maxOut = 0.0f, maxDet = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        if (logAttack.isSmoothing())  attackCoeff  = timeCoeff (std::exp (logAttack.next()), sampleRate);
        if (logRelease.isSmoothing()) releaseCoeff = timeCoeff (std::exp (logRelease.next()), sampleRate);
        if (logHpf.isSmoothing())     hpf.set (std::exp (logHpf.next()), sampleRate);
        if (logLpf.isSmoothing())     lpf.set (std::exp (logLpf.next()), sampleRate);

        const double thr = threshold.next();
        const double rat = ratio.next();
        const double kn  = knee.next();
        const double am  = autoMix.next();
        const double mk  = makeup.next();
        const double mx  = mix.next();
        const double on  = onMix.next();

        const double em  = extMix.next();
        const double lm  = listenMix.next();

        // Detector: stereo-linked peak (both channels get the same gain, so the
        // stereo image never shifts), after the sidechain high-pass. EXT: it
        // listens to the sidechain input (another track) instead.
        double hpIn[maxChannels] = {}, hpSc[maxChannels] = {};
        double peakIn = 0.0, peakSc = 0.0, inPeak = 0.0;
        for (int ch = 0; ch < numCh; ++ch)
        {
            const double x = data[ch][i];
            inPeak = std::max (inPeak, std::abs (x));
            maxInCh[ch] = std::max (maxInCh[ch], (float) std::abs (x));
            hpIn[ch] = lpState[(size_t) ch].process (hpfState[(size_t) ch].process (x, hpf), lpf);
            peakIn = std::max (peakIn, std::abs (hpIn[ch]));
        }
        for (int ch = 0; ch < scCh; ++ch)
        {
            maxScRaw = std::max (maxScRaw, std::abs (sc[ch][i]));
            hpSc[ch] = scLpState[(size_t) ch].process (scHpfState[(size_t) ch].process (sc[ch][i], hpf), lpf);
            peakSc = std::max (peakSc, std::abs (hpSc[ch]));
        }
        const double peak = peakIn + em * (peakSc - peakIn);

        const double levelDb = gainToDb (peak);
        const double target = gainReductionDb (levelDb, thr, rat, kn);

        // Both release styles always run, so switching AUTO crossfades smoothly
        const double grManual = manualEnv.process (target, attackCoeff, releaseCoeff);
        const double grAuto = autoEnv.process (target, attackCoeff, fastRelCoeff, slowAttCoeff, slowRelCoeff);
        const double gr = grManual + am * (grAuto - grManual);

        const double gain = std::exp ((mk - gr) * ln10over20);

        double outPeak = 0.0;
        for (int ch = 0; ch < numCh; ++ch)
        {
            // Dry path: delayed by wetLatencySamples (0), so dry and wet stay aligned
            const double dry = data[ch][i];
            const double wet = dry * gain;
            const double mixed = dry + mx * (wet - dry);
            double y = mixed;

            // LISTEN: hear what the detector hears instead
            const double heard = hpIn[ch] + em * ((scCh > 0 ? hpSc[juce::jmin (ch, scCh - 1)] : 0.0) - hpIn[ch]);
            y += lm * (heard - y);

            y = dry + on * (y - dry);   // COMP ON/OFF crossfade
            data[ch][i] = (float) y;
            outPeak = std::max (outPeak, std::abs (y));
            maxOutCh[ch] = std::max (maxOutCh[ch], (float) std::abs (y));
        }

        maxGr  = std::max (maxGr, (float) (gr * on));
        maxIn  = std::max (maxIn, (float) inPeak);
        maxOut = std::max (maxOut, (float) outPeak);
        maxDet = std::max (maxDet, (float) peak);
    }

    meterGainReduction.push (maxGr);
    const int right = numCh > 1 ? 1 : 0;
    meterInput.push ((float) gainToDb (maxInCh[0]));
    meterInputR.push ((float) gainToDb (maxInCh[right]));
    meterOutput.push ((float) gainToDb (maxOutCh[0]));
    meterOutputR.push ((float) gainToDb (maxOutCh[right]));

    // EXT hint: has anything arrived on the sidechain input in the last 4 seconds?
    if (maxScRaw > 3.0e-4f) scSilentSamples = 0.0; else scSilentSamples += numSamples;
    scNoSignal = scSilentSamples > 4.0 * sampleRate;
    meterDetector.push ((float) gainToDb (maxDet));
}

void CompProcessor::resetToDefaults()
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            r->beginChangeGesture();
            r->setValueNotifyingHost (r->getDefaultValue());
            r->endChangeGesture();
        }
}

//==============================================================================
void CompProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void CompProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* CompProcessor::createEditor()
{
    return new CompEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CompProcessor();
}
