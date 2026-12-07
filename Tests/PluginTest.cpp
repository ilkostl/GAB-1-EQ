// Runs the real GAB-2 EQ processor without a DAW: audio accuracy, click tests,
// block-size independence, state save/restore, and renders the UI to a PNG.
//
// GAB-2 EQ has a constant latency of Gab1Processor::latencySamples (24) in every mode, so
// comparisons with the input are made against the input delayed by that much.

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ReferenceScenario.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace gab1;

static int failures = 0;

static void check (const char* what, bool ok, const juce::String& detail = {})
{
    std::printf ("%s %-58s %s\n", ok ? "  ok " : "FAIL ", what, detail.toRawUTF8());
    if (! ok) ++failures;
}

static void setParam (Gab1Processor& p, const juce::String& id, float value)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

static void resetToDefaults (Gab1Processor& p)
{
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            r->setValueNotifyingHost (r->getDefaultValue());
}

// Feeds a stereo sine through the processor and returns the output (left channel).
static std::vector<float> run (Gab1Processor& p, double freq, int numSamples, int blockSize,
                               std::function<void (int)> atSample = {})
{
    std::vector<float> out ((size_t) numSamples);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    for (int pos = 0; pos < numSamples; pos += blockSize)
    {
        if (atSample) atSample (pos);
        const int n = juce::jmin (blockSize, numSamples - pos);
        buffer.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (float) std::sin (2.0 * pi * freq * (pos + i) / 48000.0);
            buffer.setSample (0, i, x);
            buffer.setSample (1, i, x);
        }
        p.processBlock (buffer, midi);
        for (int i = 0; i < n; ++i)
            out[(size_t) (pos + i)] = buffer.getSample (0, i);
    }
    return out;
}

static constexpr int L = Gab1Processor::latencySamples;

// The test sine as it went in, delayed by the plugin's latency
static double inputSine (double freq, int i) { return i < L ? 0.0 : 0.5 * std::sin (2.0 * pi * freq * (i - L) / 48000.0); }

static double rmsDb (const std::vector<float>& v, size_t from)
{
    double sum = 0;
    for (size_t i = from; i < v.size(); ++i) sum += (double) v[i] * v[i];
    return 10.0 * std::log10 (sum / (double) (v.size() - from));
}

// Click detector: a 48 dB/oct high-pass at 3 kHz. A 100 Hz test tone (even while
// its level and tone glide) leaves almost nothing up there; a click is broadband
// and shows up clearly. Returns the high-frequency peak relative to the signal peak.
static double clickLevelDb (const std::vector<float>& v)
{
    Svf f1, f2, f3, f4;
    const auto c1 = highPassCoeffs (3000.0, butterworth4Q1, 48000.0);
    const auto c2 = highPassCoeffs (3000.0, butterworth4Q2, 48000.0);
    double hfPeak = 0, peak = 0;
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double y = f4.process (f3.process (f2.process (f1.process (v[i], c1), c2), c1), c2);
        if (i > 2000) hfPeak = std::max (hfPeak, std::abs (y));
        peak = std::max (peak, (double) std::abs (v[i]));
    }
    return 20.0 * std::log10 (std::max (hfPeak, 1e-12) / peak);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const double sineDb = 20.0 * std::log10 (0.5 / std::sqrt (2.0));

    Gab1Processor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);

    std::puts ("Default settings");
    {
        auto out = run (p, 1000.0, 48000, 512);
        double maxDiff = 0;
        for (int i = 0; i < 48000; ++i)
            maxDiff = std::max (maxDiff, std::abs (out[(size_t) i] - inputSine (1000.0, i)));
        check ("flat by default (output == input, 24 samples later)", maxDiff < 1e-6, juce::String (maxDiff, 9));
        check ("reports its latency (24 samples) to the host", p.getLatencySamples() == L, juce::String (p.getLatencySamples()));
    }

    std::puts ("Accuracy");
    {
        setParam (p, "b3_gain", 6.0f);
        auto out = run (p, 1000.0, 48000, 512);
        const double db = rmsDb (out, 24000) - sineDb;
        check ("band 3 +6 dB at 1 kHz measures +6 dB", std::abs (db - 6.0) < 0.02, juce::String (db, 3) + " dB");

        setParam (p, "b3_gain", -15.0f);
        out = run (p, 1000.0, 48000, 512);
        const double db2 = rmsDb (out, 24000) - sineDb;
        check ("band 3 -15 dB at 1 kHz measures -15 dB", std::abs (db2 + 15.0) < 0.02, juce::String (db2, 3) + " dB");

        // GAIN range is now +/-18 dB
        const auto* gainParam = p.apvts.getParameter ("b3_gain");
        check ("band GAIN range is -18 .. +18 dB", std::abs (gainParam->getNormalisableRange().start + 18.0f) < 1e-6f
                                                   && std::abs (gainParam->getNormalisableRange().end - 18.0f) < 1e-6f);
        for (float g : { 18.0f, -18.0f })
        {
            setParam (p, "b3_gain", g);
            out = run (p, 1000.0, 48000, 512);
            const double dbg = rmsDb (out, 24000) - sineDb;
            check ((juce::String ("band 3 ") + formatGain (g) + " at 1 kHz measures " + formatGain (g)).toRawUTF8(),
                   std::abs (dbg - g) < 0.02, juce::String (dbg, 3) + " dB");
        }

        // IMPACT can push a band to at most +/-24 dB (final gain = GAIN x IMPACT, capped)
        for (const auto& t : { std::pair<float, float> { 18.0f, 100.0f }, { -18.0f, 200.0f }, { 10.0f, 100.0f }, { 12.0f, 100.0f } })
        {
            setParam (p, "b3_gain", t.first);
            setParam (p, "impact", t.second);
            out = run (p, 1000.0, 48000, 512);
            const double dbi = rmsDb (out, 24000) - sineDb;
            const double want = juce::jlimit (-24.0, 24.0, t.first * (1.0 + t.second / 100.0));
            const juce::String label = "GAIN " + formatGain (t.first) + " with IMPACT +" + juce::String ((int) t.second) + "% measures " + formatGain ((float) want);
            check (label.toRawUTF8(), std::abs (dbi - want) < 0.03, juce::String (dbi, 3) + " dB");
        }
        check ("final band gain is capped at +/-24 dB", Gab1Processor::finalBandGainDb (18.0, 3.0) == 24.0
                                                         && Gab1Processor::finalBandGainDb (-18.0, 3.0) == -24.0
                                                         && Gab1Processor::finalBandGainDb (18.0, -1.0) == -18.0);
        resetToDefaults (p);

        setParam (p, "lc_on", 1.0f);
        setParam (p, "lc_freq", 100.0f);
        for (int slope = 0; slope < numSlopes; ++slope)
        {
            setParam (p, "lc_slope", (float) slope);
            out = run (p, 50.0, 96000, 512);
            const double db3 = rmsDb (out, 48000) - sineDb;
            const double want = nodeMagnitudeDb (lowCutNode, { true, 100.0, 0.0, butterworthQ, slope }, 50.0, 48000.0);
            const juce::String label = "low cut 100 Hz " + juce::String (slopeDbPerOct (slope)) + " dB/oct, one octave down";
            check (label.toRawUTF8(), std::abs (db3 - want) < 0.05, juce::String (db3, 2) + " dB (curve says " + juce::String (want, 2) + ")");
        }
        resetToDefaults (p);

        // IMPACT: scales every bell's gain in proportion
        setParam (p, "b3_gain", 6.0f);
        for (float impact : { 0.0f, 50.0f, 100.0f, -50.0f, -100.0f, -200.0f, 0.0f })
        {
            setParam (p, "impact", impact);
            out = run (p, 1000.0, 48000, 512);
            const double db = rmsDb (out, 24000) - sineDb;
            const double want = 6.0 * (1.0 + impact / 100.0);
            const juce::String label = "+6 dB band with IMPACT " + juce::String ((int) impact) + "% measures " + formatGain ((float) want);
            check (label.toRawUTF8(), std::abs (db - want) < 0.02, juce::String (db, 3) + " dB");
        }
        resetToDefaults (p);

        // Shelves on bands 1 and 5
        setParam (p, "b1_type", 1.0f); setParam (p, "b1_freq", 200.0f); setParam (p, "b1_gain", 6.0f);
        out = run (p, 40.0, 96000, 512);
        const double dbShelf = rmsDb (out, 48000) - sineDb;
        check ("band 1 low shelf +6 dB at 200 Hz: 40 Hz is lifted ~6 dB", std::abs (dbShelf - nodeMagnitudeDb (1, { true, 200.0, 6.0, 1.0, 1, true }, 40.0, 48000.0)) < 0.03,
               juce::String (dbShelf, 2) + " dB");
        setParam (p, "b5_type", 1.0f); setParam (p, "b5_freq", 6000.0f); setParam (p, "b5_gain", -4.0f); setParam (p, "b5_q", 0.707f);
        out = run (p, 16000.0, 48000, 512);
        const double dbHs = rmsDb (out, 24000) - sineDb;
        check ("band 5 high shelf -4 dB at 6 kHz: 16 kHz is ~-4 dB", std::abs (dbHs - nodeMagnitudeDb (5, { true, 6000.0, -4.0, 0.707, 1, true }, 16000.0, 48000.0)) < 0.03,
               juce::String (dbHs, 2) + " dB");
        resetToDefaults (p);

        // EQ on/off: off means the original signal, untouched
        setParam (p, "b2_gain", 9.0f); setParam (p, "b2_freq", 1000.0f); setParam (p, "out_gain", 4.0f);
        setParam (p, "bypass", 1.0f);
        out = run (p, 1000.0, 48000, 512);
        double maxDiff = 0;
        for (int i = 24000; i < 48000; ++i)
            maxDiff = std::max (maxDiff, std::abs (out[(size_t) i] - inputSine (1000.0, i)));
        check ("EQ off gives back the original signal (same latency)", maxDiff < 1e-6, juce::String (maxDiff, 9));

        // Same when the host bypasses through processBlockBypassed instead of our parameter
        setParam (p, "bypass", 0.0f);
        {
            std::vector<float> outB (48000);
            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            for (int pos = 0; pos < 48000; pos += 512)
            {
                const int n = juce::jmin (512, 48000 - pos);
                buffer.setSize (2, n, false, false, true);
                for (int i = 0; i < n; ++i)
                    for (int c = 0; c < 2; ++c)
                        buffer.setSample (c, i, (float) (0.5 * std::sin (2.0 * pi * 1000.0 * (pos + i) / 48000.0)));
                p.processBlockBypassed (buffer, midi);
                for (int i = 0; i < n; ++i) outB[(size_t) (pos + i)] = buffer.getSample (0, i);
            }
            double md = 0;
            for (int i = 24000; i < 48000; ++i) md = std::max (md, std::abs (outB[(size_t) i] - inputSine (1000.0, i)));
            check ("host bypass gives back the original signal, same latency", md < 1e-6 && p.getLatencySamples() == L, juce::String (md, 9));
        }
        resetToDefaults (p);

        setParam (p, "out_gain", -6.0f);
        out = run (p, 1000.0, 48000, 512);
        const double db4 = rmsDb (out, 24000) - sineDb;
        check ("output -6 dB measures -6 dB", std::abs (db4 + 6.0) < 0.01, juce::String (db4, 3) + " dB");
        resetToDefaults (p);
        run (p, 1000.0, 48000, 512);
    }

    std::puts ("Click tests (100 Hz sine, every control slammed end to end every 0.2 s,\n             including all slopes, shelf/bell switching, IMPACT and EQ on/off)");
    {
        // A 100 Hz sine at +15 dB moves at most ~0.037 per sample; a click would be far larger.
        auto out = run (p, 100.0, 48000 * 3, 512, [&] (int pos)
        {
            const int block = pos / 512;
            if (block % 20 != 0) return;
            const bool flip = (block / 20) % 2 == 0;
            setParam (p, "b1_gain", flip ? 18.0f : -18.0f);
            setParam (p, "b1_freq", flip ? 80.0f : 400.0f);
            setParam (p, "b1_q", flip ? 0.3f : 8.0f);
            setParam (p, "b2_on", flip ? 0.0f : 1.0f);
            setParam (p, "b2_gain", 12.0f);
            setParam (p, "b2_freq", 120.0f);
            setParam (p, "lc_on", flip ? 1.0f : 0.0f);
            setParam (p, "lc_freq", 90.0f);
            setParam (p, "lc_slope", (float) ((block / 20) % 4));
            setParam (p, "hc_slope", (float) (3 - (block / 20) % 4));
            setParam (p, "impact", flip ? 200.0f : -200.0f);
            setParam (p, "bypass", (block / 40) % 2 == 0 ? 1.0f : 0.0f);
            setParam (p, "b1_type", flip ? 1.0f : 0.0f);
            setParam (p, "b5_type", flip ? 0.0f : 1.0f);
            setParam (p, "b5_gain", 10.0f);
            setParam (p, "hc_on", flip ? 1.0f : 0.0f);
            setParam (p, "hc_freq", flip ? 150.0f : 20000.0f);
            setParam (p, "out_gain", flip ? 15.0f : -15.0f);
        });
        const double clickDb = clickLevelDb (out);
        check ("no clicks while slamming every control", clickDb < -80.0,
               "click energy " + juce::String (clickDb, 1) + " dB");

        // Prove the detector works: the same audio with one small jump (1% of peak) added
        auto broken = out;
        float peak = 0.0f;
        for (auto v : out) peak = std::max (peak, std::abs (v));
        for (size_t i = broken.size() / 2; i < broken.size(); ++i)
            broken[i] += 0.01f * peak;
        const double brokenDb = clickLevelDb (broken);
        check ("detector catches a deliberate 1% click", brokenDb > -80.0,
               "click energy " + juce::String (brokenDb, 1) + " dB");
        resetToDefaults (p);
        run (p, 100.0, 48000, 512);
    }

    std::puts ("Block size independence (host buffer size must not change the sound)");
    {
        auto automate = [&] (int pos) { if (pos == 4800) { setParam (p, "b2_gain", 9.0f); setParam (p, "b2_freq", 700.0f); } };
        setParam (p, "b2_gain", -6.0f);
        p.reset();
        p.prepareToPlay (48000.0, 512);
        auto a = run (p, 440.0, 24000, 480, automate);
        setParam (p, "b2_gain", -6.0f);
        setParam (p, "b2_freq", 300.0f);
        p.prepareToPlay (48000.0, 512);
        auto b = run (p, 440.0, 24000, 32, automate);
        double maxDiff = 0;
        for (size_t i = 0; i < a.size(); ++i) maxDiff = std::max (maxDiff, (double) std::abs (a[i] - b[i]));
        check ("480-sample and 32-sample blocks give identical output", maxDiff < 1e-6, juce::String (maxDiff, 9));
        resetToDefaults (p);
    }


    std::puts ("GAB-2 colour stage (Mode + Intensity)");
    {
        // Same stereo test material for all of these: loud, bass-heavy, with noise
        auto renderMusic = [&] (int blockSize, std::function<void (int)> atBlock = {}, int numBlocksTotal = 200, double rate = 48000.0)
        {
            p.setPlayConfigDetails (2, 2, rate, blockSize);
            p.prepareToPlay (rate, blockSize);
            juce::Random rng (7);
            juce::AudioBuffer<float> buffer (2, blockSize);
            juce::MidiBuffer midi;
            std::vector<float> out;
            long t = 0;
            for (int block = 0; block < numBlocksTotal * 480 / blockSize; ++block)
            {
                if (atBlock) atBlock (block * blockSize);
                for (int i = 0; i < blockSize; ++i, ++t)
                {
                    double x = 0.0;
                    for (double f0 : { 55.0, 110.0, 330.0, 1200.0 })
                        for (int h = 1; f0 * h < 18000.0; ++h)
                            x += 0.12 / std::pow ((double) h, 1.1) * std::sin (2.0 * pi * f0 * h * (double) t / rate + h);
                    x += 0.02 * (rng.nextFloat() * 2.0f - 1.0f);
                    buffer.setSample (0, i, (float) x);
                    buffer.setSample (1, i, (float) (0.9 * x));
                }
                p.processBlock (buffer, midi);
                for (int i = 0; i < blockSize; ++i)          // interleaved, so the order doesn't depend on block size
                    for (int ch = 0; ch < 2; ++ch)
                        out.push_back (buffer.getSample (ch, i));
            }
            return out;
        };

        resetToDefaults (p);
        check ("default Mode is Digital, Intensity 50", p.getMode() == modeDigital
               && std::abs (p.apvts.getRawParameterValue (intensityId)->load() - 50.0f) < 1e-6f);
        {
            bool same = true;
            for (int mode : { modeDigital, modeAnalog, modeTube })
            {
                setParam (p, "mode", (float) mode);
                p.prepareToPlay (48000.0, 512);
                same &= p.getLatencySamples() == L;
            }
            check ("reports the same latency (24 samples) in every mode", same);
            resetToDefaults (p);
        }

        // 1) Digital is bit-for-bit GAB-1 EQ 1.4
        if (const char* refPath = std::getenv ("GAB2_REFERENCE"))
        {
            juce::MemoryBlock refData;
            if (juce::File (refPath).loadFileAsData (refData))
            {
                Gab1Processor fresh;
                const auto mine = renderReferenceScenario (fresh);
                const auto* ref = static_cast<const float*> (refData.getData());
                const size_t refCount = refData.getSize() / sizeof (float);

                // Both files hold [left block][right block] per 480-sample block. Rebuild each
                // channel as one stream, then compare GAB-2 against GAB-1 shifted by the latency.
                auto channelStream = [] (const float* data, size_t count, int ch)
                {
                    std::vector<float> v;
                    for (size_t b = 0; b + 960 <= count; b += 960)
                        v.insert (v.end(), data + b + (size_t) ch * 480, data + b + (size_t) ch * 480 + 480);
                    return v;
                };
                bool same = refCount == mine.size();
                size_t compared = 0;
                for (int ch = 0; ch < 2 && same; ++ch)
                {
                    const auto a = channelStream (ref, refCount, ch), b = channelStream (mine.data(), mine.size(), ch);
                    for (size_t i = 0; i + (size_t) L < a.size(); ++i, ++compared)
                        if (std::memcmp (&a[i], &b[i + (size_t) L], sizeof (float)) != 0) { same = false; break; }
                }
                check ("Digital mode is bit-identical to GAB-1 EQ 1.4 (24 samples later)", same,
                       juce::String ((int) compared) + " samples compared");
            }
            else check ("reference file readable", false, refPath);
        }
        else std::puts ("  --  (set GAB2_REFERENCE=<v1.4 dump> to compare Digital against GAB-1 EQ 1.4)");

        resetToDefaults (p);
        const auto digital = renderMusic (480);

        // 2) Intensity 0 adds nothing, in either mode
        for (int mode : { modeAnalog, modeTube })
        {
            resetToDefaults (p);
            setParam (p, "mode", (float) mode);
            setParam (p, "intensity", 0.0f);
            const auto zero = renderMusic (480);
            check (mode == modeAnalog ? "Analog at Intensity 0 equals Digital exactly" : "Tube at Intensity 0 equals Digital exactly",
                   zero == digital);
        }

        // 3) Modes change the sound, as heard: more harmonics, same loudness
        for (int mode : { modeAnalog, modeTube })
            for (float intensity : { 50.0f, 100.0f })
            {
                resetToDefaults (p);
                setParam (p, "mode", (float) mode);
                setParam (p, "intensity", intensity);
                const auto out = renderMusic (480);
                double diffSum = 0, refSum = 0;
                for (size_t i = 24000; i < out.size(); ++i)
                {
                    diffSum += (double) (out[i] - digital[i]) * (out[i] - digital[i]);
                    refSum += (double) digital[i] * digital[i];
                }
                const double addedDb = 10.0 * std::log10 (diffSum / refSum);
                const double levelDb = rmsDb (out, 24000) - rmsDb (digital, 24000);
                bool finite = true;
                for (float v : out) if (! std::isfinite (v)) finite = false;
                check ((juce::String (mode == modeAnalog ? "Analog " : "Tube ") + juce::String ((int) intensity)
                        + ": audible change, loudness within 1 dB").toRawUTF8(),
                       finite && addedDb > -45.0 && addedDb < -8.0 && std::abs (levelDb) < 1.0,
                       "colour is " + juce::String (addedDb, 1) + " dB below the music, level " + juce::String (levelDb, 2) + " dB");
            }

        // 4) Block size must not change the sound
        {
            resetToDefaults (p);
            setParam (p, "mode", 1.0f);
            const auto a = renderMusic (480);
            const auto b = renderMusic (32);
            double maxDiff = 0;
            for (size_t i = 0; i < a.size(); ++i) maxDiff = std::max (maxDiff, (double) std::abs (a[i] - b[i]));
            check ("Analog: 480-sample and 32-sample blocks give identical output", maxDiff < 1e-6, juce::String (maxDiff, 9));
        }

        // 5) No clicks while slamming Mode and Intensity (100 Hz test tone, same detector as above)
        {
            resetToDefaults (p);
            auto out = run (p, 100.0, 48000 * 3, 512, [&] (int pos)
            {
                const int block = pos / 512;
                if (block % 10 != 0) return;
                setParam (p, "mode", (float) ((block / 10) % 3));
                setParam (p, "intensity", (block / 10) % 2 == 0 ? 100.0f : 0.0f);
            });
            const double clickDb = clickLevelDb (out);
            check ("no clicks while switching modes and slamming Intensity", clickDb < -100.0,
                   "click energy " + juce::String (clickDb, 1) + " dB");
            resetToDefaults (p);
            run (p, 100.0, 4800, 512);
        }

        // 6) Stable at other sample rates and with extreme input
        for (double rate : { 44100.0, 96000.0 })
        {
            resetToDefaults (p);
            setParam (p, "mode", 1.0f);
            setParam (p, "intensity", 100.0f);
            setParam (p, "impact", 200.0f);
            setParam (p, "b2_gain", 18.0f);   // x3 -> capped at +24 dB
            for (int mode : { modeAnalog, modeTube })
            {
                setParam (p, "mode", (float) mode);
                const auto out = renderMusic (512, {}, 40, rate);
                bool finite = true; float peak = 0;
                for (float v : out) { if (! std::isfinite (v)) finite = false; peak = std::max (peak, std::abs (v)); }
                check ((juce::String (mode == modeAnalog ? "Analog" : "Tube") + " 100 + band at +24 dB at " + juce::String ((int) rate) + " Hz: stable, no NaN").toRawUTF8(),
                       finite && peak < 40.0f, "peak " + juce::String (peak, 2));
            }
        }

        // 7) Left and right are processed identically (no variation between channels)
        for (int mode : { modeAnalog, modeTube })
        {
            resetToDefaults (p);
            setParam (p, "mode", (float) mode);
            setParam (p, "intensity", 100.0f);
            setParam (p, "b1_type", 1.0f); setParam (p, "b1_gain", 12.0f);
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            p.prepareToPlay (48000.0, 512);
            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            bool identical = true;
            juce::Random rng (3);
            for (int block = 0; block < 100; ++block)
            {
                for (int i = 0; i < 512; ++i)
                {
                    const float x = 0.9f * (float) std::sin (2.0 * pi * 60.0 * (block * 512 + i) / 48000.0) + 0.05f * (rng.nextFloat() - 0.5f);
                    buffer.setSample (0, i, x);
                    buffer.setSample (1, i, x);
                }
                p.processBlock (buffer, midi);
                identical &= std::memcmp (buffer.getReadPointer (0), buffer.getReadPointer (1), 512 * sizeof (float)) == 0;
            }
            check ((juce::String (mode == modeAnalog ? "Analog" : "Tube") + " 100: left and right come out bit-identical").toRawUTF8(), identical);
        }

        // 8) Mode and Intensity are saved with the session
        {
            resetToDefaults (p);
            setParam (p, "mode", 2.0f);
            setParam (p, "intensity", 73.0f);
            juce::MemoryBlock state;
            p.getStateInformation (state);
            resetToDefaults (p);
            p.setStateInformation (state.getData(), (int) state.getSize());
            check ("Mode and Intensity come back after save/restore",
                   p.getMode() == modeTube && std::abs (p.apvts.getRawParameterValue (intensityId)->load() - 73.0f) < 0.01f);
        }

        resetToDefaults (p);
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
    }

    std::puts ("Display range (view only)");
    {
        check ("default display range is +/-12 dB", p.getDisplayRangeDb() == 12, juce::String (p.getDisplayRangeDb()));
        bool all = true;
        for (int r : { 6, 12, 18, 24 }) { p.setDisplayRangeDb (r); all &= p.getDisplayRangeDb() == r; }
        p.setDisplayRangeDb (7);
        check ("+/-6, 12, 18 and 24 dB all selectable; anything else falls back to 12", all && p.getDisplayRangeDb() == 12);
        p.setDisplayRangeDb (24);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        p.setDisplayRangeDb (6);
        p.setStateInformation (state.getData(), (int) state.getSize());
        check ("display range is saved with the session", p.getDisplayRangeDb() == 24);
        p.setDisplayRangeDb (12);
    }

    std::puts ("Save / restore");
    {
        setParam (p, "b4_gain", 7.5f);
        setParam (p, "hc_slope", 2.0f);
        setParam (p, "impact", 50.0f);
        setParam (p, "lc_on", 1.0f);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        resetToDefaults (p);
        p.setStateInformation (state.getData(), (int) state.getSize());
        const auto b4 = p.getNodeSettings (4);
        const auto hc = p.getNodeSettings (highCutNode);
        const auto lc = p.getNodeSettings (lowCutNode);
        check ("settings come back after save/restore",
               std::abs (b4.gainDb - 7.5) < 0.01 && hc.slopeIndex == 2 && lc.enabled && std::abs (p.getImpact() - 1.5) < 0.001);
        resetToDefaults (p);
    }

    std::puts ("Analyzer");
    {
        // The analyzer must never change the audio
        auto signalAt = [] (int i) { return 0.3f * (float) std::sin (2.0 * pi * 220.0 * i / 48000.0); };
        auto render = [&] (bool analyzerOn)
        {
            p.analyzerActive.store (analyzerOn);
            p.prepareToPlay (48000.0, 512);
            std::vector<float> out;
            juce::AudioBuffer<float> buffer (2, 512);
            juce::MidiBuffer midi;
            for (int pos = 0; pos < 48000; pos += 512)
            {
                for (int i = 0; i < 512; ++i) { buffer.setSample (0, i, signalAt (pos + i)); buffer.setSample (1, i, signalAt (pos + i)); }
                p.processBlock (buffer, midi);
                for (int i = 0; i < 512; ++i) out.push_back (buffer.getSample (0, i));
            }
            return out;
        };
        setParam (p, "b2_gain", 5.0f);
        const auto off = render (false);
        const auto on  = render (true);
        check ("analyzer on/off gives bit-identical audio", off == on);
        p.analyzerActive.store (false);
        float drain[4096];
        while (p.analyzerFifo.pull (drain, 4096) > 0) {}
        resetToDefaults (p);
    }

    // Render the UI with an example curve and live analyzer
    if (argc > 1)
    {
        setParam (p, "lc_on", 1.0f);    setParam (p, "lc_freq", 60.0f);  setParam (p, "lc_slope", 2.0f);
        setParam (p, "b1_gain", 3.5f);  setParam (p, "b1_freq", 110.0f); setParam (p, "b1_q", 0.9f);
        setParam (p, "b2_gain", -4.5f); setParam (p, "b2_freq", 380.0f); setParam (p, "b2_q", 2.2f);
        setParam (p, "b3_on", 0.0f);    setParam (p, "b3_gain", 2.0f);
        setParam (p, "b4_gain", 2.5f);  setParam (p, "b4_freq", 2800.0f); setParam (p, "b4_q", 1.4f);
        setParam (p, "b5_gain", 4.0f);  setParam (p, "b5_freq", 9000.0f); setParam (p, "b5_q", 0.7f); setParam (p, "b5_type", 1.0f);
        setParam (p, "hc_on", 1.0f);    setParam (p, "hc_freq", 15000.0f);
        setParam (p, "out_gain", -1.5f);

        std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
        editor->setSize (1180, 700);
        auto* gabEditor = dynamic_cast<Gab1Editor*> (editor.get());

        // Feed a guitar-chord-like test signal (E, A, D with harmonics, plus a little noise)
        juce::Random rng (1);
        juce::AudioBuffer<float> buffer (2, 1600);
        juce::MidiBuffer midi;
        const double notes[] = { 82.41, 110.0, 146.83 };
        int t = 0;
        for (int frame = 0; frame < 40; ++frame)
        {
            for (int i = 0; i < 1600; ++i, ++t)
            {
                double x = 0.0;
                for (double f0 : notes)
                    for (int h = 1; f0 * h < 20000.0; ++h)
                        x += 0.08 / std::pow ((double) h, 1.15) * std::sin (2.0 * pi * f0 * h * t / 48000.0 + h);
                x += 0.002 * (rng.nextFloat() * 2.0 - 1.0);
                buffer.setSample (0, i, (float) x);
                buffer.setSample (1, i, (float) x);
            }
            p.processBlock (buffer, midi);
            gabEditor->getGraph().refresh();
        }

        auto snapshot = [&] (const juce::String& name)
        {
            gabEditor->updateColourControls();
            gabEditor->getGraph().refresh();
            auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
            const auto file = juce::File (juce::String (argv[1])).getChildFile (name);
            file.deleteFile();
            juce::FileOutputStream stream (file);
            juce::PNGImageFormat().writeImageToStream (image, stream);
            std::printf ("UI rendered to %s\n", file.getFullPathName().toRawUTF8());
        };

        snapshot ("gab2-digital.png");
        setParam (p, "mode", 1.0f);
        snapshot ("gab2-analog.png");
        setParam (p, "mode", 2.0f);
        setParam (p, "intensity", 75.0f);
        snapshot ("gab2-tube.png");
        setParam (p, "mode", 0.0f);
        setParam (p, "intensity", 50.0f);
        snapshot ("gab2-range12.png");
        gabEditor->setDisplayRange (24);
        setParam (p, "b4_gain", 18.0f);
        snapshot ("gab2-range24.png");
        gabEditor->setDisplayRange (6);
        snapshot ("gab2-range6-cutoff.png");   // the +18 dB band runs off the top of the graph
        setParam (p, "b4_gain", 1.5f); setParam (p, "b2_gain", -2.5f); setParam (p, "b1_gain", 2.0f);
        for (int i = 0; i < 3; ++i) { gabEditor->getGraph().refresh(); }
        snapshot ("gab2-range6.png");
        gabEditor->setDisplayRange (18);
        setParam (p, "b4_gain", 2.5f); setParam (p, "b2_gain", -4.5f); setParam (p, "b1_gain", 3.5f);
        setParam (p, "impact", -200.0f);
        snapshot ("gab1-impact-mirror.png");
        editor.reset();
    }

    std::printf ("\n%s (%d failures)\n", failures ? "TESTS FAILED" : "ALL PLUGIN TESTS PASSED", failures);
    return failures ? 1 : 0;
}
