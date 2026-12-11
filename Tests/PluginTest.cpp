// Runs the real GAB-1 COMP processor without a DAW: gain curve accuracy, knee,
// timing, auto release, dry/wet alignment, sidechain filter, clicks, block-size
// independence, state save/restore, and renders the UI to PNGs.

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cstdio>

using namespace gabcomp;

static int failures = 0;
static constexpr double fs = 48000.0;

static void check (const char* what, bool ok, const juce::String& detail = {})
{
    std::printf ("%s %-62s %s\n", ok ? "  ok " : "FAIL ", what, detail.toRawUTF8());
    if (! ok) ++failures;
}

static void setParam (CompProcessor& p, const juce::String& id, float value)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

static void resetToDefaults (CompProcessor& p)
{
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            r->setValueNotifyingHost (r->getDefaultValue());
    p.prepareToPlay (fs, 512);
}

using Signal = std::function<double (int)>;

static Signal sine (double freq, double amp)
{
    return [=] (int n) { return amp * std::sin (2.0 * pi * freq * n / fs); };
}

// Runs a stereo signal through the processor, returns the left output
static std::vector<float> run (CompProcessor& p, const Signal& sig, int numSamples, int blockSize = 512,
                               std::function<void (int)> atBlock = {}, std::vector<float>* input = nullptr)
{
    std::vector<float> out ((size_t) numSamples);
    if (input) input->assign ((size_t) numSamples, 0.0f);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    for (int pos = 0; pos < numSamples; pos += blockSize)
    {
        if (atBlock) atBlock (pos);
        const int n = juce::jmin (blockSize, numSamples - pos);
        buffer.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i)
        {
            const float x = (float) sig (pos + i);
            buffer.setSample (0, i, x);
            buffer.setSample (1, i, x);
            if (input) (*input)[(size_t) (pos + i)] = x;
        }
        p.processBlock (buffer, midi);
        for (int i = 0; i < n; ++i)
            out[(size_t) (pos + i)] = buffer.getSample (0, i);
    }
    return out;
}

static double peakDb (const std::vector<float>& v, size_t from, size_t to)
{
    double pk = 0;
    for (size_t i = from; i < std::min (to, v.size()); ++i) pk = std::max (pk, (double) std::abs (v[i]));
    return gainToDb (pk);
}

static double maxDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double d = 0;
    for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i]));
    return d;
}

// Gain (dB) the compressor applies over time, from output / input peak in 5 ms windows
static std::vector<double> gainTrace (const std::vector<float>& in, const std::vector<float>& out)
{
    const size_t w = 240;
    std::vector<double> g;
    for (size_t s = 0; s + w <= in.size(); s += w)
        g.push_back (peakDb (out, s, s + w) - peakDb (in, s, s + w));
    return g;
}

// High-frequency spike detector (clicks): 4th-order high-pass at 4 kHz, peak
// relative to the signal peak
static double clickLevelDb (const std::vector<float>& v)
{
    HighPass c; c.set (4000.0, fs);
    HighPassState a, b;
    double hf = 0, pk = 0;
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double y = b.process (a.process (v[i], c), c);
        if (i > 4000) hf = std::max (hf, std::abs (y));
        pk = std::max (pk, (double) std::abs (v[i]));
    }
    return gainToDb (hf / pk);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    CompProcessor p;
    p.prepareToPlay (fs, 512);

    std::printf ("\n-- Gain curve (maths) --\n");
    {
        check ("Below threshold: no reduction (hard knee)", gainReductionDb (-30, -20, 4, 0) == 0.0);
        check ("Hard knee 4:1, 10 dB over -> 7.5 dB reduction", std::abs (gainReductionDb (-10, -20, 4, 0) - 7.5) < 1e-9);
        check ("10:1, 10 dB over -> 9 dB reduction", std::abs (gainReductionDb (-10, -20, 10, 0) - 9.0) < 1e-9);
        check ("1:1 never reduces", gainReductionDb (0, -60, 1, 12) == 0.0);
        const double atT = gainReductionDb (-20, -20, 4, 12);
        check ("12 dB knee, at threshold: 1.125 dB (gradual)", std::abs (atT - 1.125) < 1e-9, juce::String (atT, 3));
        check ("Soft knee meets the hard curve above the knee", std::abs (gainReductionDb (-14, -20, 4, 12) - 4.5) < 1e-9);
        check ("Soft knee starts below the threshold", gainReductionDb (-25, -20, 4, 12) > 0.0 && gainReductionDb (-26.01, -20, 4, 12) == 0.0);

        // Smooth: no jumps or kinks anywhere on the curve
        double worstJump = 0;
        for (double k : { 0.0, 3.0, 6.0, 12.0 })
            for (double x = -60; x < 0; x += 0.001)
                worstJump = std::max (worstJump, std::abs (gainReductionDb (x + 0.001, -20, 10, k) - gainReductionDb (x, -20, 10, k)));
        check ("Curve is continuous for every knee", worstJump < 0.001, juce::String (worstJump, 6));
    }

    std::printf ("\n-- Transparency --\n");
    {
        resetToDefaults (p);
        setParam (p, ratioId, 1.0f);
        p.prepareToPlay (fs, 512);
        std::vector<float> in;
        const auto out = run (p, sine (1000, 0.9), 48000, 512, {}, &in);
        check ("Ratio 1:1 -> output equals input", maxDiff (in, out) < 1e-6, juce::String (maxDiff (in, out)));

        resetToDefaults (p);
        setParam (p, thresholdId, 0.0f); setParam (p, kneeId, 0.0f);
        p.prepareToPlay (fs, 512);
        const auto out2 = run (p, sine (1000, 0.5), 48000, 512, {}, &in);
        check ("Signal below threshold -> untouched", maxDiff (in, out2) < 1e-6);

        resetToDefaults (p);
        setParam (p, ratioId, 1.0f); setParam (p, makeupId, 6.0f);
        const auto out3 = run (p, sine (1000, 0.25), 48000, 512, {}, &in);
        const double g = peakDb (out3, 24000, 48000) - peakDb (in, 24000, 48000);
        check ("Makeup +6 dB -> exactly +6 dB", std::abs (g - 6.0) < 0.01, juce::String (g, 3));
    }

    std::printf ("\n-- Compression on real audio --\n");
    {
        for (float ratio : { 2.0f, 4.0f, 10.0f })
        {
            resetToDefaults (p);
            setParam (p, thresholdId, -20.0f); setParam (p, ratioId, ratio); setParam (p, kneeId, 0.0f);
            setParam (p, attackId, 1.0f); setParam (p, releaseId, 300.0f);
            const auto out = run (p, sine (1000, 0.5), 96000);
            const double inDb = gainToDb (0.5);
            const double expected = -20.0 + (inDb + 20.0) / ratio;
            const double got = peakDb (out, 72000, 96000);
            check (("Steady sine, hard knee " + juce::String (ratio, 0) + ":1 -> output on the curve").toRawUTF8(),
                   std::abs (got - expected) < 0.3, juce::String (got, 2) + " dB, expected " + juce::String (expected, 2));
        }

        // Knee audible: a level right at threshold gets a little reduction with a soft knee
        resetToDefaults (p);
        setParam (p, thresholdId, -6.0f); setParam (p, ratioId, 4.0f); setParam (p, kneeId, 12.0f);
        setParam (p, attackId, 1.0f); setParam (p, releaseId, 500.0f);
        std::vector<float> in;
        const auto out = run (p, sine (1000, dbToGain (-6.0)), 96000, 512, {}, &in);
        const double gr = peakDb (in, 72000, 96000) - peakDb (out, 72000, 96000);
        check ("Soft knee 12 dB at threshold -> about 1.1 dB reduction", std::abs (gr - 1.125) < 0.25, juce::String (gr, 2) + " dB");

        p.meterGainReduction.take (0);
        run (p, sine (1000, dbToGain (-6.0)), 4800);
        const float meter = p.meterGainReduction.take (0);
        check ("Meter reports the reduction", std::abs (meter - gr) < 0.3, juce::String (meter, 2) + " dB");
    }

    std::printf ("\n-- Timing --\n");
    {
        // Quiet -> loud step: reduction builds up at the attack speed
        auto step = [] (int n) { return (n < 24000 ? 0.01 : 0.5) * std::sin (2.0 * pi * 1000.0 * n / fs); };

        auto attackTime = [&] (float attackMs)
        {
            resetToDefaults (p);
            setParam (p, thresholdId, -30.0f); setParam (p, ratioId, 10.0f); setParam (p, kneeId, 0.0f);
            setParam (p, attackId, attackMs); setParam (p, releaseId, 500.0f);
            std::vector<float> in;
            const auto out = run (p, step, 48000, 512, {}, &in);
            const auto g = gainTrace (in, out);
            const double finalG = g.back();
            for (size_t i = 100; i < g.size(); ++i)
                if (g[i] < finalG * 0.63) return (double) (i - 100) * 5.0;   // ms after the step
            return 1e9;
        };
        const double fast = attackTime (1.0f), slow = attackTime (30.0f);
        check ("Attack 1 ms grabs within about 5 ms", fast <= 5.0, juce::String (fast) + " ms");
        check ("Attack 30 ms takes about 30 ms", slow >= 20.0 && slow <= 60.0, juce::String (slow) + " ms");

        // Loud -> quiet: reduction lets go at the release speed
        auto releaseTime = [&] (bool autoRel, int burstSamples)
        {
            resetToDefaults (p);
            setParam (p, thresholdId, -30.0f); setParam (p, ratioId, 10.0f); setParam (p, kneeId, 0.0f);
            setParam (p, attackId, 1.0f); setParam (p, releaseId, 400.0f);
            setParam (p, autoRelId, autoRel ? 1.0f : 0.0f);
            p.prepareToPlay (fs, 512);
            auto sig = [burstSamples] (int n) { return (n < burstSamples ? 0.5 : 0.01) * std::sin (2.0 * pi * 1000.0 * n / fs); };
            std::vector<float> in;
            const int total = burstSamples + 2 * 48000;
            const auto out = run (p, sig, total, 512, {}, &in);
            const auto g = gainTrace (in, out);
            const size_t start = (size_t) burstSamples / 240;
            for (size_t i = start; i < g.size(); ++i)
                if (g[i] > -3.0) return (double) (i - start) * 5.0;   // ms until within 3 dB of no reduction
            return 1e9;
        };
        const double manualRel = releaseTime (false, 48000);
        const double autoShort = releaseTime (true, 1200);     // 25 ms hit
        const double autoLong  = releaseTime (true, 96000);    // 2 s of steady compression
        check ("Release 400 ms: recovers in a few hundred ms", manualRel > 300 && manualRel < 1500, juce::String (manualRel) + " ms");
        check ("Auto release after a short hit: quick", autoShort < 250, juce::String (autoShort) + " ms");
        check ("Auto release after long compression: slower", autoLong > 2.0 * autoShort, juce::String (autoLong) + " ms");
    }

    std::printf ("\n-- Dry/wet mix --\n");
    {
        auto setup = [&] (float mixPct)
        {
            resetToDefaults (p);
            setParam (p, thresholdId, -30.0f); setParam (p, ratioId, 6.0f); setParam (p, attackId, 0.5f);
            setParam (p, mixId, mixPct);
            p.prepareToPlay (fs, 512);
        };
        auto drums = [] (int n) { const int ph = n % 12000; return (ph < 2400 ? 0.8 : 0.05) * std::sin (2.0 * pi * 180.0 * n / fs) * std::exp (-ph / 4000.0); };

        std::vector<float> in;
        setup (100.0f); const auto wet = run (p, drums, 96000, 512, {}, &in);
        setup (0.0f);   const auto dry = run (p, drums, 96000);
        setup (50.0f);  const auto half = run (p, drums, 96000);

        check ("Mix 0% -> exactly the input", maxDiff (in, dry) < 1e-7);
        std::vector<float> avg (wet.size());
        for (size_t i = 0; i < wet.size(); ++i) avg[i] = 0.5f * (in[i] + wet[i]);
        check ("Mix 50% = dry + wet, sample-aligned (no comb filtering)", maxDiff (avg, half) < 1e-6, juce::String (maxDiff (avg, half)));
        check ("Plugin reports zero latency (nothing to compensate)", p.getLatencySamples() == 0);
    }

    std::printf ("\n-- Sidechain high-pass --\n");
    {
        auto grWith = [&] (float hpf)
        {
            resetToDefaults (p);
            setParam (p, thresholdId, -20.0f); setParam (p, ratioId, 4.0f); setParam (p, scHpfId, hpf);
            p.prepareToPlay (fs, 512);
            std::vector<float> in;
            const auto out = run (p, sine (50, 0.5), 96000, 512, {}, &in);
            return peakDb (in, 72000, 96000) - peakDb (out, 72000, 96000);
        };
        const double off = grWith (20.0f), on = grWith (200.0f);
        check ("50 Hz bass: HPF at 200 Hz cuts the reduction a lot", off > 6.0 && on < off - 5.0,
               "off " + juce::String (off, 1) + " dB, 200 Hz " + juce::String (on, 1) + " dB");
    }

    std::printf ("\n-- Smoothness --\n");
    {
        resetToDefaults (p);
        setParam (p, attackId, 5.0f);
        const auto ref = run (p, sine (100, 0.5), 96000);

        resetToDefaults (p);
        setParam (p, attackId, 5.0f);
        const auto moved = run (p, sine (100, 0.5), 96000, 512, [&] (int pos)
        {
            if (pos == 24064) { setParam (p, thresholdId, -50.0f); setParam (p, ratioId, 10.0f); setParam (p, kneeId, 0.0f); setParam (p, makeupId, 20.0f); }
            if (pos == 48128) { setParam (p, mixId, 0.0f); setParam (p, autoRelId, 1.0f); setParam (p, scHpfId, 500.0f); }
            if (pos == 72192) { setParam (p, bypassId, 1.0f); setParam (p, thresholdId, 0.0f); }
        });
        const double refClick = clickLevelDb (ref), movedClick = clickLevelDb (moved);
        check ("Slamming knobs while playing: no clicks (below -80 dB)", movedClick < -80.0,
               juce::String (movedClick, 1) + " dB (steady tone: " + juce::String (refClick, 1) + " dB)");

        // Bypass: back to the exact input once the crossfade is done
        resetToDefaults (p);
        setParam (p, thresholdId, -40.0f); setParam (p, bypassId, 1.0f);
        p.prepareToPlay (fs, 512);
        std::vector<float> in;
        const auto out = run (p, sine (1000, 0.5), 48000, 512, {}, &in);
        check ("COMP OFF -> output equals input", maxDiff (in, out) < 1e-7);
    }

    std::printf ("\n-- Block size --\n");
    {
        auto withBlock = [&] (int bs)
        {
            resetToDefaults (p);
            setParam (p, thresholdId, -30.0f); setParam (p, ratioId, 5.0f); setParam (p, autoRelId, 1.0f);
            p.prepareToPlay (fs, bs);
            auto sig = [] (int n) { return (0.1 + 0.6 * ((n / 7000) % 2)) * std::sin (2.0 * pi * 440.0 * n / fs); };
            return run (p, sig, 96000, bs);
        };
        const auto a = withBlock (32), b = withBlock (1024), c = withBlock (333);
        check ("Same sound at any buffer size", maxDiff (a, b) < 1e-6 && maxDiff (a, c) < 1e-6,
               juce::String (std::max (maxDiff (a, b), maxDiff (a, c))));
    }

    std::printf ("\n-- Mono --\n");
    {
        resetToDefaults (p);
        setParam (p, thresholdId, -30.0f);
        CompProcessor::BusesLayout mono;
        mono.inputBuses.add (juce::AudioChannelSet::mono());
        mono.inputBuses.add (juce::AudioChannelSet::disabled());
        mono.outputBuses.add (juce::AudioChannelSet::mono());
        check ("Mono supported", p.checkBusesLayoutSupported (mono));
    }

    std::printf ("\n-- Sidechain input (EXT) and LISTEN --\n");
    {
        resetToDefaults (p);
        CompProcessor::BusesLayout withSc;
        withSc.inputBuses.add (juce::AudioChannelSet::stereo());
        withSc.inputBuses.add (juce::AudioChannelSet::stereo());
        withSc.outputBuses.add (juce::AudioChannelSet::stereo());
        check ("Stereo sidechain input accepted", p.setBusesLayout (withSc));

        // Main: quiet 1 kHz (-40 dB, under the threshold). Sidechain: loud 100 Hz for 1 s, then silence.
        auto runSc = [&] (bool ext, bool listen, float hpf, std::function<double (int)> mainSig, std::function<double (int)> scSig, int total)
        {
            setParam (p, thresholdId, -30.0f); setParam (p, ratioId, 10.0f); setParam (p, kneeId, 0.0f);
            setParam (p, attackId, 1.0f); setParam (p, releaseId, 100.0f); setParam (p, scHpfId, hpf);
            setParam (p, scExtId, ext ? 1.0f : 0.0f); setParam (p, scListenId, listen ? 1.0f : 0.0f);
            p.prepareToPlay (fs, 512);
            std::vector<float> out ((size_t) total);
            juce::AudioBuffer<float> buf (4, 512);
            juce::MidiBuffer midi;
            for (int pos = 0; pos < total; pos += 512)
            {
                for (int i = 0; i < 512; ++i)
                {
                    buf.setSample (0, i, (float) mainSig (pos + i)); buf.setSample (1, i, (float) mainSig (pos + i));
                    buf.setSample (2, i, (float) scSig (pos + i));   buf.setSample (3, i, (float) scSig (pos + i));
                }
                p.processBlock (buf, midi);
                for (int i = 0; i < 512 && pos + i < total; ++i) out[(size_t) (pos + i)] = buf.getSample (0, i);
            }
            return out;
        };
        auto quiet = [] (int n) { return 0.01 * std::sin (2.0 * pi * 1000.0 * n / fs); };
        auto kick  = [] (int n) { return (n < 48000 ? 0.5 : 0.0) * std::sin (2.0 * pi * 100.0 * n / fs); };

        const auto ext = runSc (true, false, 20.0f, quiet, kick, 96000);
        const double during = peakDb (ext, 24000, 48000), after = peakDb (ext, 84000, 96000);
        check ("EXT: loud sidechain turns the quiet track down (ducking)", during < -40.0 - 15.0, juce::String (during, 1) + " dBFS");
        check ("EXT: sidechain silent -> track back to normal", std::abs (after + 40.0) < 0.5, juce::String (after, 1) + " dBFS");

        const auto intern = runSc (false, false, 20.0f, quiet, kick, 48000);
        check ("EXT off: the sidechain input is ignored", std::abs (peakDb (intern, 24000, 48000) + 40.0) < 0.2);

        const auto ext200 = runSc (true, false, 300.0f, quiet, kick, 48000);
        check ("EXT + high-pass 300 Hz: 100 Hz kick ducks much less", peakDb (ext200, 24000, 48000) > during + 10.0,
               juce::String (peakDb (ext200, 24000, 48000), 1) + " dBFS");

        auto loud = [] (int n) { return 0.5 * std::sin (2.0 * pi * 1000.0 * n / fs); };
        auto bass = [] (int n) { return 0.5 * std::sin (2.0 * pi * 50.0 * n / fs); };
        auto none = [] (int) { return 0.0; };
        const auto l1 = runSc (false, true, 20.0f, loud, none, 48000);
        check ("LISTEN, filter off: you hear the track, not compressed", std::abs (peakDb (l1, 24000, 48000) - gainToDb (0.5)) < 0.2);
        const auto l2 = runSc (false, true, 500.0f, bass, none, 48000);
        check ("LISTEN, filter 500 Hz: 50 Hz bass mostly gone", peakDb (l2, 24000, 48000) < gainToDb (0.5) - 30.0,
               juce::String (peakDb (l2, 24000, 48000), 1) + " dBFS");
        const auto l3 = runSc (true, true, 20.0f, quiet, kick, 48000);
        check ("LISTEN + EXT: you hear the sidechain input", std::abs (peakDb (l3, 24000, 48000) - gainToDb (0.5)) < 0.3);

        CompProcessor::BusesLayout noSc;
        noSc.inputBuses.add (juce::AudioChannelSet::stereo());
        noSc.inputBuses.add (juce::AudioChannelSet::disabled());
        noSc.outputBuses.add (juce::AudioChannelSet::stereo());
        p.setBusesLayout (noSc);
        resetToDefaults (p);
    }

    std::printf ("\n-- Ranges --\n");
    {
        auto* mk = p.apvts.getParameter (makeupId);
        auto* hp = p.apvts.getParameter (scHpfId);
        check ("Makeup goes to +48 dB", std::abs (mk->convertFrom0to1 (1.0f) - 48.0f) < 0.01f);
        check ("High-pass goes to 2 kHz", std::abs (hp->convertFrom0to1 (1.0f) - 2000.0f) < 0.5f);
        check ("High-pass at 12 o'clock = 200 Hz", std::abs (hp->convertFrom0to1 (0.5f) - 200.0f) < 1.0f);
        resetToDefaults (p);
        setParam (p, ratioId, 1.0f); setParam (p, makeupId, 48.0f);
        p.prepareToPlay (fs, 512);
        std::vector<float> in;
        const auto out = run (p, sine (1000, 0.001), 48000, 512, {}, &in);
        const double g = peakDb (out, 24000, 48000) - peakDb (in, 24000, 48000);
        check ("Makeup +48 dB -> exactly +48 dB", std::abs (g - 48.0) < 0.05, juce::String (g, 2));
        resetToDefaults (p);
    }

    std::printf ("\n-- Value text --\n");
    {
        auto* att = p.apvts.getParameter (attackId);
        auto* rel = p.apvts.getParameter (releaseId);
        const auto a = att->getText (att->convertTo0to1 (600.0f), 32);
        const auto r1 = rel->getText (rel->convertTo0to1 (900.0f), 32), r2 = rel->getText (rel->convertTo0to1 (1500.0f), 32);
        check ("Attack 600 shows in ms", a == "600 ms", a);
        check ("Release 900 shows in ms (as before)", r1 == "900 ms", r1);
        check ("Release 1500 shows in seconds", r2 == "1.50 s", r2);
        check ("Typing 0.6 s into Attack -> 600 ms", std::abs (att->convertFrom0to1 (att->getValueForText ("0.6 s")) - 600.0f) < 1.0f);
    }

    std::printf ("\n-- Save / restore --\n");
    {
        resetToDefaults (p);
        setParam (p, thresholdId, -27.5f); setParam (p, ratioId, 6.0f); setParam (p, kneeId, 2.0f);
        setParam (p, attackId, 3.0f); setParam (p, releaseId, 800.0f); setParam (p, autoRelId, 1.0f);
        setParam (p, scHpfId, 120.0f); setParam (p, makeupId, 4.5f); setParam (p, mixId, 60.0f);
        juce::MemoryBlock state;
        p.getStateInformation (state);

        CompProcessor q;
        q.setStateInformation (state.getData(), (int) state.getSize());
        bool same = true;
        for (auto id : { thresholdId, ratioId, kneeId, attackId, releaseId, autoRelId, scHpfId, makeupId, mixId })
            same = same && std::abs (q.apvts.getRawParameterValue (id)->load() - p.apvts.getRawParameterValue (id)->load()) < 1e-4;
        check ("All settings come back after save/restore", same);
    }

    // UI snapshots
    if (argc > 1)
    {
        std::printf ("\n-- UI --\n");
        resetToDefaults (p);
        setParam (p, thresholdId, -24.0f);
        setParam (p, ratioId, 4.0f);
        setParam (p, makeupId, 4.0f);
        setParam (p, scHpfId, 80.0f);

        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        auto* ed = dynamic_cast<CompEditor*> (editor.get());

        auto drums = [] (int n) { const int ph = n % 14000; return (0.08 + (ph < 3000 ? 0.75 : 0.0) * std::exp (-ph / 2500.0)) * std::sin (2.0 * pi * 140.0 * n / fs); };
        // Run audio and the display together: 512 samples ~ one 60 fps frame at 48 kHz (close enough)
        int pos = 0;
        auto play = [&] (int frames)
        {
            for (int f = 0; f < frames; ++f)
            {
                const int start = pos;
                run (p, [&] (int n) { return drums (start + n); }, 800);
                pos += 800;
                ed->tickForTest (1);
            }
        };

        auto snapshot = [&] (const juce::String& name, int w)
        {
            editor->setSize (w, w * 533 / 1000);
            auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.5f);
            const auto file = juce::File (juce::String (argv[1])).getChildFile (name);
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (image, stream);
            std::printf ("UI rendered to %s\n", file.getFullPathName().toRawUTF8());
        };

        play (300);
        snapshot ("comp-default.png", 800);

        // Other states: infinity ratio, EXT on with nothing coming in, long attack, low-pass set
        setParam (p, ratioInfId, 1.0f); setParam (p, scExtId, 1.0f); setParam (p, attackId, 600.0f); setParam (p, scLpfId, 4000.0f);
        play (300);
        snapshot ("comp-states.png", 800);
        setParam (p, ratioInfId, 0.0f); setParam (p, scExtId, 0.0f); setParam (p, attackId, 10.0f); setParam (p, scLpfId, 20000.0f);

        setParam (p, autoRelId, 1.0f); setParam (p, kneeId, 0.0f); setParam (p, ratioId, 10.0f);
        play (200);
        snapshot ("comp-auto.png", 1000);
        ed->showConfirmForTest();
        snapshot ("comp-reset.png", 800);
        ed->fillMetersForTest();
        snapshot ("comp-meters-full.png", 1000);
        editor.reset();
    }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL TESTS PASSED" : "SOME TESTS FAILED",
                 failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
