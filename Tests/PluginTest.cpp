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
#include <typeinfo>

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

// Runs any mono signal (both channels) through the processor; returns the left output aligned with
// the input (the plugin's latency removed)
static std::vector<double> runSignal (Gab1Processor& p, const std::vector<double>& in, int blockSize = 512)
{
    p.setPlayConfigDetails (2, 2, 48000.0, blockSize);
    p.prepareToPlay (48000.0, blockSize);
    std::vector<double> out;
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    const size_t total = in.size() + (size_t) Gab1Processor::latencySamples;
    for (size_t pos = 0; pos < total; pos += (size_t) blockSize)
    {
        const int n = (int) std::min ((size_t) blockSize, total - pos);
        buffer.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i)
        {
            const float x = pos + (size_t) i < in.size() ? (float) in[pos + (size_t) i] : 0.0f;
            buffer.setSample (0, i, x);
            buffer.setSample (1, i, x);
        }
        p.processBlock (buffer, midi);
        for (int i = 0; i < n; ++i) out.push_back (buffer.getSample (0, i));
    }
    out.erase (out.begin(), out.begin() + Gab1Processor::latencySamples);
    return out;
}

// The colour circuit alone (no hidden curve), as the plugin runs it: Digital output -> ColourStage
static std::vector<double> circuitOnly (const std::vector<double>& digitalOut, int mode, double intensity)
{
    ColourStage stage;
    stage.prepare (48000.0);
    ColourChannel ch;
    const double a = mode == modeAnalog ? analogAmountFromIntensity (intensity) : 0.0;
    const double t = mode == modeTube ? tubeAmountFromIntensity (intensity) : 0.0;
    std::vector<double> out (digitalOut.size());
    for (size_t i = 0; i < digitalOut.size() + (size_t) ColourStage::latencySamples; ++i)
    {
        const double y = stage.process (ch, i < digitalOut.size() ? digitalOut[i] : 0.0, a, t);
        if (i >= (size_t) ColourStage::latencySamples) out[i - (size_t) ColourStage::latencySamples] = y;
    }
    return out;
}

// K-weighted loudness (ITU-R BS.1770, as used for LUFS) in dB
static double loudnessDb (const std::vector<double>& v, size_t from = 9600)
{
    Svf shelf, hp;
    const auto cs = highShelfCoeffs (1681.97, 3.99984, 0.7071752, 48000.0);
    const auto ch = highPassCoeffs (38.13, 0.5003, 48000.0);
    double sum = 0.0;
    for (size_t i = 0; i < v.size(); ++i)
    {
        const double y = hp.process (shelf.process (v[i], cs), ch);
        if (i >= from) sum += y * y;
    }
    return 10.0 * std::log10 (sum / (double) (v.size() - from));
}

// Voice-like test signal: a gliding buzz (110-230 Hz) through changing vowel formants. Peaks about -12 dBFS.
static std::vector<double> voiceSignal (int length)
{
    std::vector<double> sig ((size_t) length);
    const double vowels[4][3] = { { 730, 1090, 2440 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
    Svf f1, f2, f3;
    double phase = 0.0;
    for (int i = 0; i < length; ++i)
    {
        const double t = i / 48000.0;
        const double f0 = 165.0 + 55.0 * std::sin (2.0 * pi * 0.7 * t) + 10.0 * std::sin (2.0 * pi * 5.5 * t);
        phase += f0 / 48000.0;
        phase -= std::floor (phase);
        double buzz = 0.0;
        for (int h = 1; h * f0 < 12000.0; ++h)
            buzz += std::sin (2.0 * pi * h * phase) / h;
        const auto& v = vowels[(i / 14400) % 4];
        const double y = f1.process (buzz, bellCoeffs (v[0], 14.0, 5.0, 48000.0));
        const double z = f2.process (y, bellCoeffs (v[1], 10.0, 6.0, 48000.0));
        const double w = f3.process (z, bellCoeffs (v[2], 8.0, 7.0, 48000.0));
        sig[(size_t) i] = 0.03 * w * (0.55 + 0.45 * std::sin (2.0 * pi * 3.0 * t));
    }
    return sig;
}

// Mix-like test signal: pink noise (a typical mix's long-term spectrum) plus bass and chords, about -18 dBFS RMS
static std::vector<double> mixSignal (int length)
{
    std::vector<double> sig ((size_t) length);
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    juce::Random rng (99);
    for (int i = 0; i < length; ++i)
    {
        const double w = rng.nextDouble() * 2.0 - 1.0;
        b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759;
        b2 = 0.96900 * b2 + w * 0.1538520; b3 = 0.86650 * b3 + w * 0.3104856;
        b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
        double x = 0.03 * (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362);
        b6 = w * 0.115926;
        for (double f0 : { 55.0, 110.0, 220.0, 277.2, 329.6 })
            for (int h = 1; f0 * h < 12000.0; ++h)
                x += 0.02 / std::pow ((double) h, 1.5) * std::sin (2.0 * pi * f0 * h * i / 48000.0 + h);
        sig[(size_t) i] = x;
    }
    return sig;
}

static juce::MouseEvent mouseEventFor (juce::Component& c, juce::Point<float> pos, juce::Point<float> downPos, juce::ModifierKeys mods)
{
    static juce::int64 fakeTime = juce::Time::currentTimeMillis();
    fakeTime += 100;   // every event gets its own time (a slider ignores a repeated wheel event)
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), pos, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                             &c, &c, juce::Time (fakeTime), downPos, juce::Time (fakeTime), 1, pos != downPos);
}

// Records what the host would be told about parameter changes
struct HostSpy : juce::AudioProcessorListener
{
    int watched = -1, gestureBegins = 0, gestureEnds = 0, changes = 0;
    float lastValue = -1.0f;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float v) override { if (index == watched) { ++changes; lastValue = v; } }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int index) override { if (index == watched) ++gestureBegins; }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int index) override { if (index == watched) ++gestureEnds; }
};

// No two visible siblings overlap, and every visible child lies inside its parent (recursively)
static int layoutProblems (juce::Component& parent, juce::StringArray& report, int depth = 0)
{
    int problems = 0;
    const auto inside = parent.getLocalBounds();
    std::vector<juce::Component*> kids;
    for (auto* c : parent.getChildren())
        if (c->isVisible() && ! c->getBounds().isEmpty())
            kids.push_back (c);
    for (size_t i = 0; i < kids.size(); ++i)
    {
        if (! inside.contains (kids[i]->getBounds()))
        {
            ++problems;
            report.add (parent.getName() + "/" + kids[i]->getName() + " " + kids[i]->getBounds().toString() + " outside " + inside.toString());
        }
        for (size_t j = i + 1; j < kids.size(); ++j)
            if (kids[i]->getBounds().intersects (kids[j]->getBounds()))
            {
                ++problems;
                report.add (kids[i]->getBounds().toString() + " overlaps " + kids[j]->getBounds().toString()
                            + " (" + juce::String (typeid (*kids[i]).name()) + " / " + juce::String (typeid (*kids[j]).name()) + ")");
            }
        if (depth < 3)
            problems += layoutProblems (*kids[i], report, depth + 1);
    }
    return problems;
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
        check ("default Mode is Digital, Intensity 0", p.getMode() == modeDigital
               && std::abs (p.apvts.getRawParameterValue (intensityId)->load() - 0.0f) < 1e-6f);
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

    std::puts ("Hidden tone curves (Analog / Tube): never in the graph, never in the bands");
    {
        // What the graph and the band strips show doesn't change with Mode / Intensity
        resetToDefaults (p);
        setParam (p, "b2_gain", 4.0f);
        std::vector<NodeSettings> before;
        for (int n = 0; n < numNodes; ++n) before.push_back (p.getNodeSettings (n));
        bool same = true;
        for (int mode : { modeAnalog, modeTube })
            for (float k : { 50.0f, 100.0f })
            {
                setParam (p, "mode", (float) mode); setParam (p, "intensity", k);
                for (int n = 0; n < numNodes; ++n)
                {
                    const auto a = p.getNodeSettings (n);
                    same &= a.enabled == before[(size_t) n].enabled && a.freq == before[(size_t) n].freq && a.gainDb == before[(size_t) n].gainDb && a.q == before[(size_t) n].q;
                }
            }
        check ("graph and bands are the same in every Mode / Intensity", same);

        // Quiet sines (-40 dBFS, where the circuits add next to nothing): Analog / Tube minus Digital
        // is exactly the hidden curve plus its trim
        resetToDefaults (p);
        struct Probe { int mode; float intensity; double freq; };
        double worst = 0.0;
        juce::String detail;
        for (const auto& pr : { Probe { modeTube, 50.0f, 134.0 }, Probe { modeTube, 50.0f, 466.0 }, Probe { modeTube, 100.0f, 6000.0 },
                                Probe { modeAnalog, 50.0f, 50.0 }, Probe { modeAnalog, 50.0f, 3200.0 }, Probe { modeAnalog, 100.0f, 220.0 } })
        {
            std::vector<double> sine (48000);
            for (size_t i = 0; i < sine.size(); ++i) sine[i] = 0.01 * std::sin (2.0 * pi * pr.freq * (double) i / 48000.0);
            resetToDefaults (p);
            const auto dig = runSignal (p, sine);
            setParam (p, "mode", (float) pr.mode); setParam (p, "intensity", pr.intensity);
            const auto col = runSignal (p, sine);
            auto rms = [] (const std::vector<double>& v) { double a = 0; for (size_t i = 24000; i < v.size(); ++i) a += v[i] * v[i]; return 10.0 * std::log10 (a / (double) (v.size() - 24000)); };
            // (what the circuit itself does to this sine is measured separately and taken out)
            const double got = rms (col) - rms (circuitOnly (dig, pr.mode, pr.intensity));
            ToneCurve model;
            const bool tube = pr.mode == modeTube;
            model.prepare (tube ? tone::tubeBands : tone::analogBands, tube ? tone::numTubeBands : tone::numAnalogBands, 48000.0);
            const double amount = pr.intensity / 50.0;
            double want = model.trimDbFor (amount);
            for (int b = 0; b < (tube ? tone::numTubeBands : tone::numAnalogBands); ++b)
                want += svfMagnitudeDb (tone::bandCoeffs ((tube ? tone::tubeBands : tone::analogBands)[b], amount, 48000.0), pr.freq, 48000.0);
            worst = std::max (worst, std::abs (got - want));
            detail << (tube ? "T" : "A") << (int) pr.intensity << "@" << (int) pr.freq << ": " << juce::String (got, 2) << "/" << juce::String (want, 2) << "  ";
        }
        check ("quiet sines: the hidden curve + trim is what you hear (within 0.15 dB)", worst < 0.15, detail);

        // Loudness on voice and on a mix: the hidden curve with its trim changes it by at most 0.5 dB at
        // any Intensity (measured against the same mode's circuit without the curve)
        const auto voice = voiceSignal (48000 * 3);
        const auto mix = mixSignal (48000 * 3);
        resetToDefaults (p);
        const auto voiceDigital = runSignal (p, voice), mixDigital = runSignal (p, mix);
        for (int mode : { modeAnalog, modeTube })
        {
            double w = 0.0;
            juce::String d, whole;
            for (float k : { 10.0f, 25.0f, 50.0f, 75.0f, 100.0f })
            {
                resetToDefaults (p);
                setParam (p, "mode", (float) mode); setParam (p, "intensity", k);
                const auto vOut = runSignal (p, voice), mOut = runSignal (p, mix);
                const double dv = loudnessDb (vOut) - loudnessDb (circuitOnly (voiceDigital, mode, k));
                const double dm = loudnessDb (mOut) - loudnessDb (circuitOnly (mixDigital, mode, k));
                w = std::max ({ w, std::abs (dv), std::abs (dm) });
                if (k >= 50.0f)
                    d << (int) k << ": voice " << juce::String (dv, 2) << " mix " << juce::String (dm, 2) << "  ";
                whole << (int) k << ": " << juce::String (loudnessDb (vOut) - loudnessDb (voiceDigital), 2) << " / "
                      << juce::String (loudnessDb (mOut) - loudnessDb (mixDigital), 2) << "  ";
            }
            check ((juce::String (mode == modeAnalog ? "Analog" : "Tube") + ": hidden curve + trim keeps voice and mix loudness within 0.5 dB").toRawUTF8(), w <= 0.5, d);
            std::printf ("        (whole %s mode against Digital, voice / mix, dB: %s)\n", mode == modeAnalog ? "Analog" : "Tube", whole.toRawUTF8());
        }
        resetToDefaults (p);
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
    }

    std::puts ("73 / PT ticks (Neve 1073 / Pultec EQP-1A)");
    {
        resetToDefaults (p);
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);

        // Some settings of your own, to be restored later
        setParam (p, "b1_gain", 5.0f);  setParam (p, "b1_freq", 70.0f);  setParam (p, "b1_q", 2.0f);
        setParam (p, "b2_gain", -3.0f); setParam (p, "b2_freq", 250.0f);
        setParam (p, "b3_gain", 7.0f);  setParam (p, "b3_freq", 1400.0f); setParam (p, "b3_q", 3.0f);
        setParam (p, "b4_gain", -18.0f); setParam (p, "b5_gain", 17.0f); setParam (p, "b5_freq", 9000.0f);
        setParam (p, "lc_freq", 95.0f); setParam (p, "lc_slope", 3.0f); setParam (p, "hc_on", 1.0f);
        setParam (p, "intensity", 63.0f);
        auto snapshot = [&]
        {
            std::vector<float> v;
            for (auto* prm : p.getParameters())
                if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                    if (r->getParameterID() != classicId && r->getParameterID() != modeId)
                        v.push_back (r->getValue());
            return v;
        };
        const auto mine = snapshot();

        p.setClassicModel (classic73);
        {
            const auto lc = p.getNodeSettings (lowCutNode), b1 = p.getNodeSettings (1), b3 = p.getNodeSettings (3), b5 = p.getNodeSettings (5);
            check ("73: ticking selects Analog", p.getMode() == modeAnalog);
            check ("73: Low Cut = high-pass 18 dB/oct at a 1073 position (95 Hz -> 80 Hz)", lc.enabled && lc.slopeIndex == 2 && lc.freq == 80.0, juce::String (lc.freq));
            check ("73: Band 1 = low shelf at a 1073 position (70 Hz -> 60 Hz), gain within +/-16 dB", b1.shelf && b1.freq == 60.0 && std::abs (b1.gainDb - 5.0) < 0.01, juce::String (b1.freq));
            check ("73: Band 3 = mid bell at a 1073 position (1.4 kHz -> 1.6 kHz), fixed broad Q", ! b3.shelf && b3.freq == 1600.0 && b3.q == classic::neveMidQ (1600.0), juce::String (b3.q));
            check ("73: Band 5 = 12 kHz high shelf, +17 dB held to +16 dB", b5.shelf && b5.freq == 12000.0 && b5.gainDb == 16.0, juce::String (b5.gainDb));
            check ("73: Band 2, Band 4 and High Cut are off", ! p.getNodeSettings (2).enabled && ! p.getNodeSettings (4).enabled && ! p.getNodeSettings (highCutNode).enabled
                                                             && ! p.isNodeUsed (2) && ! p.isNodeUsed (4) && ! p.isNodeUsed (highCutNode));
            // Snapping, as the knobs and the graph use it
            check ("73: frequencies snap (mid 2.5 kHz -> 3.2 kHz, low shelf 160 Hz -> 220 Hz / 110 Hz)",
                   p.snapParamValue (3, "freq", 2500.0f) == 3200.0f && p.snapParamValue (1, "freq", 170.0f) == 220.0f && p.snapParamValue (1, "freq", 150.0f) == 110.0f);
            // Even a value set by automation sounds snapped
            setParam (p, "b3_freq", 5000.0f);
            check ("73: an automated frequency still sounds at a 1073 position (5 kHz -> 4.8 kHz)", p.getNodeSettings (3).freq == 4800.0);

            // The sound: the mid bell +10 dB at 3.2 kHz measures +10 dB there (in Digital, to measure the EQ alone)
            setParam (p, "b3_freq", 3200.0f); setParam (p, "b3_gain", 10.0f);
            setParam (p, "b1_gain", 0.0f); setParam (p, "b5_gain", 0.0f); setParam (p, "lc_on", 0.0f);
            setParam (p, "mode", (float) modeDigital);
            auto out = run (p, 3200.0, 48000, 512);
            const double db = rmsDb (out, 24000) - sineDb;
            check ("73: mid +10 dB at 3.2 kHz measures +10 dB", std::abs (db - 10.0) < 0.05, juce::String (db, 3) + " dB");
            setParam (p, "lc_on", 1.0f); setParam (p, "lc_freq", 300.0f);
            out = run (p, 150.0, 96000, 512);
            const double hp = rmsDb (out, 48000) - sineDb;
            const double hpWant = nodeMagnitudeDb (lowCutNode, { true, 300.0, 0.0, butterworthQ, 2 }, 150.0, 48000.0) + nodeMagnitudeDb (3, p.getNodeSettings (3), 150.0, 48000.0);
            check ("73: 300 Hz high-pass, one octave down: 18 dB/oct", std::abs (hp - hpWant) < 0.1, juce::String (hp, 2) + " dB");
        }

        // Straight from 73 to PT
        p.setClassicModel (classicPultec);
        {
            const auto b1 = p.getNodeSettings (1), b2 = p.getNodeSettings (2), b4 = p.getNodeSettings (4), b5 = p.getNodeSettings (5);
            check ("PT: ticking selects Tube; the 73 tick goes off", p.getMode() == modeTube && p.getClassicModel() == classicPultec);
            check ("PT: Band 1 = low boost shelf at a Pultec position (your 70 Hz -> 60 Hz), boost only",
                   b1.shelf && b1.freq == 60.0 && b1.gainDb >= 0.0 && p.snapParamValue (1, "gain", -5.0f) == 0.0f && p.snapParamValue (1, "gain", 16.0f) == 13.5f);
            check ("PT: Band 2 = the attenuate dip, a bell cut 3x above Band 1 (180 Hz), cut only",
                   ! b2.shelf && b2.freq == 180.0 && b2.gainDb <= 0.0 && p.snapParamValue (2, "gain", 4.0f) == 0.0f && p.snapParamValue (2, "gain", -20.0f) == -17.5f);
            setParam (p, "b1_freq", 100.0f);
            check ("PT: the dip follows Band 1 (100 Hz -> 300 Hz)", p.getNodeSettings (2).freq == 300.0);
            check ("PT: Band 4 = high boost bell, 3/4/5/8/10/12/16 kHz, boost only, Q = Bandwidth 0.5..2.5",
                   ! b4.shelf && p.snapParamValue (4, "freq", 6000.0f) == 5000.0f && p.snapParamValue (4, "freq", 14500.0f) == 16000.0f
                   && p.snapParamValue (4, "gain", -3.0f) == 0.0f && p.snapParamValue (4, "q", 9.0f) == 2.5f && p.snapParamValue (4, "q", 0.2f) == 0.5f);
            check ("PT: Band 5 = high attenuate shelf 5/10/20 kHz, cut only (your +17 dB -> 0)",
                   b5.shelf && b5.gainDb == 0.0 && p.snapParamValue (5, "freq", 14000.0f) == 10000.0f && p.snapParamValue (5, "gain", -20.0f) == -16.0f);
            check ("PT: Low Cut, Band 3 and High Cut are off", ! p.getNodeSettings (lowCutNode).enabled && ! p.getNodeSettings (3).enabled && ! p.getNodeSettings (highCutNode).enabled);

            // The "Pultec trick": boost and dip together
            setParam (p, "mode", (float) modeDigital);
            setParam (p, "b1_freq", 60.0f); setParam (p, "b1_gain", 8.0f); setParam (p, "b2_gain", -6.0f);
            const double at30 = nodeMagnitudeDb (1, p.getNodeSettings (1), 30.0, 48000.0) + nodeMagnitudeDb (2, p.getNodeSettings (2), 30.0, 48000.0);
            const double at180 = nodeMagnitudeDb (1, p.getNodeSettings (1), 180.0, 48000.0) + nodeMagnitudeDb (2, p.getNodeSettings (2), 180.0, 48000.0);
            check ("PT: boost + attenuate at 60 Hz: lows up, a dip around 180 Hz", at30 > 4.0 && at180 < -1.0,
                   "30 Hz " + juce::String (at30, 1) + " dB, 180 Hz " + juce::String (at180, 1) + " dB");
        }

        // The settings stay through save / restore, and unticking still brings yours back afterwards
        {
            juce::MemoryBlock state;
            p.getStateInformation (state);
            resetToDefaults (p);
            p.setStateInformation (state.getData(), (int) state.getSize());
            check ("PT tick comes back after save / restore", p.getClassicModel() == classicPultec && p.getNodeSettings (2).freq == 180.0);
        }
        p.setClassicModel (classicNone);
        check ("unticking restores every band setting exactly as you had it", snapshot() == mine);

        // Ticking and unticking while music plays: no clicks
        {
            resetToDefaults (p);
            setParam (p, "b1_gain", 6.0f); setParam (p, "b3_gain", -5.0f); setParam (p, "b5_gain", 4.0f);
            auto out = run (p, 100.0, 48000 * 3, 512, [&] (int pos)
            {
                const int block = pos / 512;
                if (block % 15 == 0)
                    p.setClassicModel ((block / 15) % 3);
            });
            const double clickDb = clickLevelDb (out);
            check ("no clicks while switching 73 / PT / off", clickDb < -80.0, "click energy " + juce::String (clickDb, 1) + " dB");
            p.setClassicModel (classicNone);
            resetToDefaults (p);
            run (p, 100.0, 4800, 512);
        }
    }

    std::puts ("Defaults, INPUT, RESET, 73 / PT memory");
    {
        resetToDefaults (p);
        bool flat = true, cutsOff = true;
        for (int n = 1; n <= numBells; ++n) flat &= p.getNodeSettings (n).gainDb == 0.0;
        cutsOff = ! p.getNodeSettings (lowCutNode).enabled && ! p.getNodeSettings (highCutNode).enabled;
        check ("a new GAB-2 opens flat: all five band gains at 0 dB", flat);
        check ("a new GAB-2 opens with Low Cut and High Cut off", cutsOff);
        check ("a new GAB-2 opens with Band 1 as a low shelf and Band 5 as a high shelf", p.getNodeSettings (1).shelf && p.getNodeSettings (5).shelf);
        {
            auto* in = p.apvts.getParameter (inputGainId);
            auto* outP = p.apvts.getParameter (outputGainId);
            check ("INPUT and OUTPUT go from -24 to +24 dB",
                   in->convertFrom0to1 (0.0f) == -24.0f && in->convertFrom0to1 (1.0f) == 24.0f
                   && outP->convertFrom0to1 (0.0f) == -24.0f && outP->convertFrom0to1 (1.0f) == 24.0f);
        }

        // INPUT: +6 dB in = +6 dB out (Digital); the bypassed signal is untouched by it
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        setParam (p, "input", 6.0f);
        auto out = run (p, 1000.0, 48000, 512);
        const double up = rmsDb (out, 24000) - sineDb;
        check ("INPUT +6 dB raises the level by 6 dB", std::abs (up - 6.0) < 0.02, juce::String (up, 3) + " dB");
        setParam (p, "bypass", 1.0f);
        out = run (p, 1000.0, 48000, 512);
        const double byp = rmsDb (out, 24000) - sineDb;
        check ("EQ OFF: the signal passes untouched (INPUT doesn't apply)", std::abs (byp) < 0.01, juce::String (byp, 3) + " dB");
        setParam (p, "bypass", 0.0f);
        setParam (p, "input", -12.0f);
        // (a 100 Hz tone, like the other click tests: anything above 3 kHz is a click)
        out = run (p, 100.0, 48000, 512, [&] (int pos) { if (pos == 24064) setParam (p, "input", 6.0f); });
        check ("turning INPUT (-12 -> +6 dB) is click-free", clickLevelDb (out) < -80.0, juce::String (clickLevelDb (out), 1) + " dB");

        // Meter peaks: what goes in (after INPUT) and what comes out
        setParam (p, "input", 0.0f); setParam (p, "out_gain", -6.0f);
        run (p, 1000.0, 9600, 512);                       // (let OUTPUT settle first)
        p.takeMeterPeak (true, 0); p.takeMeterPeak (false, 0);
        run (p, 1000.0, 9600, 512);
        const double inPk = juce::Decibels::gainToDecibels (p.takeMeterPeak (true, 0));
        const double outPk = juce::Decibels::gainToDecibels (p.takeMeterPeak (false, 0));
        check ("meter: IN shows the level into the EQ, OUT the level leaving (-6 dB OUTPUT)",
               std::abs (inPk - (sineDb + 3.01)) < 0.1 && std::abs (outPk - (sineDb + 3.01 - 6.0)) < 0.1,
               "in " + juce::String (inPk, 2) + " dB, out " + juce::String (outPk, 2) + " dB peak");

        // 73 / PT remember their own settings
        resetToDefaults (p);
        setParam (p, "b3_gain", 2.0f);
        p.setClassicModel (classic73);
        setParam (p, "b3_gain", 9.0f); setParam (p, "b3_freq", 700.0f); setParam (p, "b1_freq", 220.0f);
        p.setClassicModel (classicNone);
        const bool mineBack = p.getNodeSettings (3).gainDb == 2.0;
        p.setClassicModel (classicPultec);
        setParam (p, "b4_gain", 7.0f); setParam (p, "b4_freq", 12000.0f);
        p.setClassicModel (classic73);
        const auto b3 = p.getNodeSettings (3);
        check ("73 remembers its own last settings (mid +9 dB at 700 Hz, low shelf 220 Hz)",
               mineBack && b3.gainDb == 9.0 && b3.freq == 700.0 && p.getNodeSettings (1).freq == 220.0);
        p.setClassicModel (classicPultec);
        check ("PT remembers its own last settings (high boost +7 dB at 12 kHz)",
               p.getNodeSettings (4).gainDb == 7.0 && p.getNodeSettings (4).freq == 12000.0);
        {
            juce::MemoryBlock state;
            p.getStateInformation (state);
            resetToDefaults (p);
            p.setStateInformation (state.getData(), (int) state.getSize());
            p.setClassicModel (classic73);
            const bool keeps73 = p.getNodeSettings (3).gainDb == 9.0;
            p.setClassicModel (classicNone);
            check ("... also after saving and reopening the session; unticking still gives yours back",
                   keeps73 && p.getNodeSettings (3).gainDb == 2.0 && p.getNodeSettings (4).gainDb == 0.0);
        }

        // RESET: everything back to how a new GAB-2 starts, the memories too
        setParam (p, "mode", (float) modeTube); setParam (p, "intensity", 80.0f); setParam (p, "input", 4.0f);
        setParam (p, "impact", 50.0f); setParam (p, "out_gain", -3.0f); setParam (p, "lc_on", 1.0f);
        p.setClassicModel (classicPultec);
        p.setDisplayRangeDb (24);
        p.resetToDefaults();
        bool allDefault = true;
        for (auto* prm : p.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
                allDefault &= std::abs (r->getValue() - r->getDefaultValue()) < 1e-6f;
        p.setClassicModel (classic73);
        const bool fresh73 = p.getNodeSettings (3).gainDb == 0.0;   // no memory left: set up from the (flat) defaults
        p.setClassicModel (classicNone);
        check ("RESET puts every setting back to its default and forgets the 73 / PT memories",
               allDefault && fresh73 && p.getDisplayRangeDb() == Gab1Processor::defaultDisplayRangeDb);
        resetToDefaults (p);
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

    std::puts ("Presets");
    {
        const auto folder = juce::File::createTempFile ("gab2presets");
        folder.createDirectory();
        resetToDefaults (p);
        check ("a new GAB-2 EQ shows the preset name \"Default\" and has no preset file",
               p.getPresetName() == "Default" && ! p.getPresetFile().existsAsFile());

        // Some settings with 73 ticked, and your own settings in its memory
        setParam (p, "b3_gain", 2.0f);
        p.setClassicModel (classic73);
        setParam (p, "b3_gain", 9.0f);
        setParam (p, "intensity", 70.0f); setParam (p, "input", 3.0f); setParam (p, "impact", 40.0f);
        setParam (p, "out_gain", -2.0f); setParam (p, "b2_freq", 400.0f);
        p.setDisplayRangeDb (18);
        setParam (p, "bypass", 0.0f);
        const auto file = folder.getChildFile ("Warm vocal");
        const bool saved = p.savePreset (file);
        const auto savedFile = folder.getChildFile ("Warm vocal.gab2eq");
        check ("Save as writes \"Warm vocal.gab2eq\" and the name box shows \"Warm vocal\"",
               saved && savedFile.existsAsFile() && p.getPresetName() == "Warm vocal" && p.getPresetFile() == savedFile);
        p.setPresetFolder (folder);   // (the editor's Save as does this)
        check ("the preset folder lists it", p.getPresetFolder() == folder && p.listPresets().contains (savedFile));

        std::vector<float> before;
        for (auto* prm : p.getParameters()) before.push_back (prm->getValue());

        // Change everything, switch the EQ off, then load the preset
        p.resetToDefaults();
        setParam (p, "mode", (float) modeTube); setParam (p, "b5_gain", -6.0f);
        p.setDisplayRangeDb (6);
        setParam (p, "bypass", 1.0f);
        const bool loaded = p.loadPreset (savedFile);
        bool same = true;
        size_t i = 0;
        for (auto* prm : p.getParameters())
        {
            const bool isBypass = dynamic_cast<juce::RangedAudioParameter*> (prm) != nullptr
                               && dynamic_cast<juce::RangedAudioParameter*> (prm)->getParameterID() == "bypass";
            if (! isBypass) same &= std::abs (prm->getValue() - before[i]) < 1e-5f;
            ++i;
        }
        check ("loading brings back every control, 73 / PT and the display range", loaded && same
               && p.getClassicModel() == classic73 && p.getDisplayRangeDb() == 18 && p.getPresetName() == "Warm vocal");
        check ("loading a preset doesn't switch EQ ON / off", p.isEqBypassed());
        setParam (p, "bypass", 0.0f);
        p.setClassicModel (classicNone);
        check ("... and its 73 memory: unticking gives that preset's own settings back", p.getNodeSettings (3).gainDb == 2.0,
               juce::String (p.getNodeSettings (3).gainDb));

        // Save over it
        setParam (p, "b4_gain", 5.0f);
        p.savePreset (p.getPresetFile());
        p.resetToDefaults();
        check ("RESET shows \"Default\" again", p.getPresetName() == "Default" && ! p.getPresetFile().existsAsFile());
        p.loadPreset (savedFile);
        check ("Save writes over the loaded preset", p.getNodeSettings (4).gainDb == 5.0);

        juce::MemoryBlock state;
        p.getStateInformation (state);
        p.resetToDefaults();
        p.setStateInformation (state.getData(), (int) state.getSize());
        check ("the preset name is saved with the session", p.getPresetName() == "Warm vocal");

        check ("a file that isn't a GAB-2 EQ preset is refused", ! p.loadPreset (folder.getChildFile ("nothing.gab2eq")));
        const bool deleted = p.deleteCurrentPreset();
        check ("Delete removes the file; the name box shows \"Untitled\"",
               deleted && ! savedFile.existsAsFile() && p.getPresetName() == "Untitled" && ! p.getPresetFile().existsAsFile());
        folder.deleteRecursively();
        p.resetToDefaults();
        resetToDefaults (p);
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

    std::puts ("Editor: Shift = fine on knobs, EQ ON <-> host bypass, 73 / PT, smallest window");
    {
        resetToDefaults (p);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        ed->setSize (1100, 780);
        auto* gab = dynamic_cast<Gab1Editor*> (ed.get());

        // Shift-drag and Shift + wheel: about 10x finer, on every knob (tested on OUTPUT)
        {
            auto& knob = gab->getOutputKnob();
            auto drag = [&] (std::vector<std::pair<float, bool>> moves)
            {
                knob.setValue (0.0, juce::sendNotificationSync);
                const juce::Point<float> start (20.0f, 30.0f);
                knob.mouseDown (mouseEventFor (knob, start, start, {}));
                float y = start.y;
                for (auto [dy, shift] : moves)
                {
                    y -= dy;
                    knob.mouseDrag (mouseEventFor (knob, { start.x, y }, start, shift ? juce::ModifierKeys::shiftModifier : juce::ModifierKeys()));
                }
                knob.mouseUp (mouseEventFor (knob, { start.x, y }, start, {}));
                return knob.getValue();
            };
            const double coarse = drag ({ { 20.0f, false } });
            const double fine = drag ({ { 20.0f, true } });
            check ("Shift-drag moves a knob 10x finer", fine > 0.0 && std::abs (coarse / fine - 10.0) < 0.5,
                   juce::String (coarse, 3) + " dB vs " + juce::String (fine, 3) + " dB for the same 20 px");
            const double mixed = drag ({ { 10.0f, false }, { 10.0f, true } });
            check ("pressing Shift in the middle of a drag never jumps", std::abs (mixed - (coarse * 0.5 + fine * 0.5)) < 0.02, juce::String (mixed, 3) + " dB");

            auto wheel = [&] (bool shift, bool sideways)
            {
                knob.setValue (0.0, juce::sendNotificationSync);
                juce::MouseWheelDetails w {};
                (sideways ? w.deltaX : w.deltaY) = 0.25f;
                knob.mouseWheelMove (mouseEventFor (knob, { 20.0f, 30.0f }, { 20.0f, 30.0f }, shift ? juce::ModifierKeys::shiftModifier : juce::ModifierKeys()), w);
                return knob.getValue();
            };
            const double wc = wheel (false, false), wf = wheel (true, false), ws = wheel (true, true);
            check ("Shift + mouse wheel moves a knob 10x finer (also as a sideways scroll on Mac)",
                   wf > 0.0 && std::abs (wc / wf - 10.0) < 0.5 && std::abs (ws - wf) < 1e-9,
                   juce::String (wc, 3) + " dB vs " + juce::String (wf, 3) + " dB");
            knob.setValue (0.0, juce::sendNotificationSync);
        }

        // EQ ON button <-> the DAW's bypass button, both ways
        {
            auto* bypassParam = p.getBypassParameter();
            check ("the EQ ON button's parameter is the one the DAW uses as its bypass (and the last one)",
                   bypassParam == p.apvts.getParameter (bypassId) && p.getParameters().getLast() == bypassParam);
            HostSpy spy;
            spy.watched = bypassParam->getParameterIndex();
            p.addListener (&spy);
            auto& button = gab->getEqOnButton();
            button.setToggleState (! button.getToggleState(), juce::dontSendNotification);   // what a click does
            button.onClick();
            check ("clicking EQ ON tells the DAW: bypass on (as one gesture)", spy.changes >= 1 && spy.lastValue == 1.0f && spy.gestureBegins == 1 && spy.gestureEnds == 1 && p.isEqBypassed(),
                   juce::String (spy.changes) + " change(s), value " + juce::String (spy.lastValue));
            button.setToggleState (! button.getToggleState(), juce::dontSendNotification);
            button.onClick();
            check ("clicking it again tells the DAW: bypass off", spy.lastValue == 0.0f && ! p.isEqBypassed() && spy.gestureEnds == 2);
            p.removeListener (&spy);

            bypassParam->setValueNotifyingHost (1.0f);   // the DAW's bypass button
            gab->syncNow();
            const bool showsOff = ! button.getToggleState() && button.getButtonText() == "EQ OFF";
            bypassParam->setValueNotifyingHost (0.0f);
            gab->syncNow();
            check ("the DAW's bypass button switches EQ ON / EQ OFF", showsOff && button.getToggleState() && button.getButtonText() == "EQ ON");
        }

        // 73 / PT ticks in the window
        {
            auto& t73 = gab->getClassicTick (classic73);
            auto& tPT = gab->getClassicTick (classicPultec);
            t73.onClick();
            gab->syncNow();
            check ("clicking the 73 tick turns 73 on (ticked)", p.getClassicModel() == classic73 && t73.getToggleState() && ! tPT.getToggleState());
            tPT.onClick();
            gab->syncNow();
            check ("clicking PT switches to PT", p.getClassicModel() == classicPultec && ! t73.getToggleState() && tPT.getToggleState());
            tPT.onClick();
            gab->syncNow();
            check ("clicking PT again unticks it", p.getClassicModel() == classicNone && ! tPT.getToggleState());
        }

        // Default window size: the smallest, 15% wider (same shape)
        {
            std::unique_ptr<juce::AudioProcessorEditor> fresh (p.createEditor());
            check ("a new window opens at the smallest size + 15% (886 x 628)",
                   fresh->getWidth() == 886 && fresh->getHeight() == 628 && Gab1Editor::defaultSize() == juce::Point<int> (886, 628),
                   juce::String (fresh->getWidth()) + " x " + juce::String (fresh->getHeight()));
        }

        // Header: title moved up with the byline below; four groups (RESET | PRESET | DISPLAY | EQ ON),
        // all buttons lined up, equal gaps between the groups, EQ ON's right edge where the graph box's
        // rounded corner ends, RESET 15 px left of where it was in 2.3
        for (auto size : { juce::Point<int> (1100, 780), juce::Point<int> (886, 628), juce::Point<int> (770, 546), juce::Point<int> (1980, 1404) })
        {
            ed->setSize (size.x, size.y);
            const float fs = juce::jmin (1.0f, size.x / 1100.0f);
            auto px = [fs] (float v) { return juce::roundToInt (v * fs); };
            const auto reset = gab->getResetButton().getBounds(), range = gab->getRangeButtonBounds();
            const auto title = gab->getTitleArea(), byline = gab->getBylineArea();
            const auto presetLabel = gab->getPresetsTitle(), del = gab->getDeleteButton().getBounds();
            const auto displayLabel = gab->getRangeLabelArea(), lastRange = gab->getLastRangeButtonBounds();
            const auto eqOn = gab->getEqOnButton().getBounds();
            const int headerMid = juce::roundToInt (12.0f * fs) + juce::roundToInt (34.0f * fs) / 2;
            const int g1 = presetLabel.getX() - reset.getRight(), g2 = displayLabel.getX() - del.getRight(), g3 = eqOn.getX() - lastRange.getRight();
            bool lined = true;
            for (auto* b : { &gab->getPresetsButton(), &gab->getSaveButton(), &gab->getSaveAsButton(), &gab->getDeleteButton(), &gab->getEqOnButton() })
                lined &= b->getY() == range.getY() && b->getHeight() == range.getHeight();
            const int graphRight = gab->getGraph().getRight();

            // Where RESET was in 2.3
            const int headerRight = size.x - px (12.0f) - px (2.0f);
            const int oldEqOnX = headerRight - 4 * px (54.0f) - 3 * px (4.0f) - px (8.0f) - px (56.0f) - px (18.0f) - px (92.0f);
            const int from = juce::jmax (title.getRight(), byline.getRight());
            const int oldHintW = juce::roundToInt (juce::GlyphArrangement::getStringWidth (gab1::uiFont (11.0f * fs),
                                     "Drag: freq & gain    Wheel: Q    Double-click: on/off    Shift: fine")) + 2;
            const int oldResetX = from + juce::jmax (px (8.0f), (oldEqOnX - px (10.0f) - from - px (66.0f) - oldHintW) / 3);

            const bool ok = lined && reset.getY() == range.getY() && reset.getHeight() == range.getHeight()
                         && title.getCentreY() <= headerMid - juce::roundToInt (7.0f * fs)
                         && byline.getY() >= title.getBottom() - juce::roundToInt (3.0f * fs)
                         && reset.getX() == oldResetX - px (15.0f) && reset.getX() > from
                         && std::abs (g1 - g2) <= 1 && std::abs (g2 - g3) <= 1 && std::abs (g1 - g3) <= 1 && g1 >= px (8.0f)
                         && eqOn.getRight() == graphRight - 8
                         && gab->getPresetsButton().getWidth() == px (126.0f);
            check (("header: four groups, equal gaps, EQ ON at the graph corner, RESET 15 px left ("
                    + juce::String (size.x) + " x " + juce::String (size.y) + ")").toRawUTF8(), ok,
                   "gaps " + juce::String (g1) + " / " + juce::String (g2) + " / " + juce::String (g3)
                   + ", EQ ON right " + juce::String (eqOn.getRight()) + " (graph " + juce::String (graphRight) + ")"
                   + ", RESET " + juce::String (reset.getX()) + " (2.3: " + juce::String (oldResetX) + ")");
        }

        // PRESET buttons: Delete only when the settings come from a preset file; Delete asks first
        {
            gab->syncNow();
            const bool defaultState = gab->getPresetsButton().getButtonText() == "Default" && ! gab->getDeleteButton().isEnabled();
            const auto folder = juce::File::createTempFile ("gab2presetsui");
            folder.createDirectory();
            p.savePreset (folder.getChildFile ("Bright"));
            gab->syncNow();
            const bool named = gab->getPresetsButton().getButtonText() == "Bright" && gab->getDeleteButton().isEnabled();
            gab->getDeleteButton().onClick();
            const bool asks = gab->getConfirm().isVisible() && folder.getChildFile ("Bright.gab2eq").existsAsFile();
            gab->getConfirm().cancelButton.onClick();
            const bool kept = folder.getChildFile ("Bright.gab2eq").existsAsFile();
            gab->getDeleteButton().onClick();
            gab->getConfirm().resetButton.onClick();
            const bool gone = ! folder.getChildFile ("Bright.gab2eq").existsAsFile()
                           && gab->getPresetsButton().getButtonText() == "Untitled" && ! gab->getDeleteButton().isEnabled();
            check ("PRESET box shows the name; Delete is off for \"Default\", asks first, Cancel keeps the file",
                   defaultState && named && asks && kept && gone);
            folder.deleteRecursively();
            p.resetToDefaults();
            gab->syncNow();
        }

        // Right-hand column lines up with the band strips
        for (auto size : { juce::Point<int> (1100, 780), juce::Point<int> (886, 628), juce::Point<int> (770, 546), juce::Point<int> (1650, 1170) })
        {
            ed->setSize (size.x, size.y);
            auto& strip = gab->getStrip (1);
            const int qBottom = strip.getY() + strip.getLastValueBottom();
            const int headerMid = strip.getY() + strip.getHeaderBounds().getCentreY();
            const int impactCaptionMid = gab->getImpactKnob().getY() - juce::roundToInt (14.0f * juce::jmin (1.0f, size.x / 1100.0f)) / 2;
            const bool ok = std::abs (gab->getOutputKnob().getBottom() - qBottom) <= 1
                         && std::abs (gab->getIntensityKnob().getBottom() - qBottom) <= 1
                         && std::abs (impactCaptionMid - headerMid) <= 2
                         && gab->getInputKnob().getY() > gab->getImpactKnob().getBottom()
                         && gab->getInputKnob().getBottom() < gab->getOutputKnob().getY()
                         && gab->getMeter().getX() > gab->getOutputKnob().getRight() - 4;
            check (("IMPACT on the BAND headers' line, OUTPUT and INTENSITY values on the Q values' line, INPUT between, meter beside ("
                    + juce::String (size.x) + " x " + juce::String (size.y) + ")").toRawUTF8(), ok,
                   "output bottom " + juce::String (gab->getOutputKnob().getBottom()) + " / Q " + juce::String (qBottom)
                   + ", impact caption " + juce::String (impactCaptionMid) + " / header " + juce::String (headerMid));
        }
        ed->setSize (1100, 780);

        // Meter IN / OUT buttons
        {
            auto& m = gab->getMeter();
            m.getButton (true).onClick();
            const bool in = m.showsInput() && m.getButton (true).getToggleState() && ! m.getButton (false).getToggleState()
                         && p.apvts.state.getProperty ("meterSource").toString() == "in";
            m.getButton (false).onClick();
            check ("meter: IN / OUT buttons choose what it shows (and the choice is saved)", in && ! m.showsInput()
                   && p.apvts.state.getProperty ("meterSource").toString() == "out");
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            p.prepareToPlay (48000.0, 512);
            setParam (p, "out_gain", -6.0f);
            run (p, 1000.0, 9600, 512);                   // (let OUTPUT settle, and the meter fall)
            for (int i = 0; i < 120; ++i) m.poll();
            run (p, 1000.0, 9600, 512);
            m.poll();
            check ("meter: both pillars show the output level (with OUTPUT at -6 dB)",
                   std::abs (m.getLevelDb (0) - (sineDb + 3.01 - 6.0)) < 0.2 && std::abs (m.getLevelDb (1) - m.getLevelDb (0)) < 0.01,
                   juce::String (m.getLevelDb (0), 2) + " / " + juce::String (m.getLevelDb (1), 2) + " dB");
            setParam (p, "out_gain", 0.0f);
        }

        // Picking Analog: Intensity stays at 0 (and so does the sound); only its ring sweeps as a hint
        {
            setParam (p, "mode", (float) modeDigital);
            gab->syncNow();
            gab->getModeButton (modeAnalog).onClick();
            const float intensity = p.apvts.getRawParameterValue (intensityId)->load();
            juce::Thread::sleep (300);
            gab->getIntensityKnob().getProperties().remove ("hintPos");
            check ("picking Analog: Intensity stays at 0, the hint sweep starts", p.getMode() == modeAnalog && intensity == 0.0f);
            setParam (p, "mode", (float) modeDigital);
            gab->syncNow();
        }

        // RESET asks first
        {
            setParam (p, "b2_gain", 5.0f);
            gab->getResetButton().onClick();
            const bool asks = gab->getConfirm().isVisible() && p.getNodeSettings (2).gainDb == 5.0;
            gab->getConfirm().cancelButton.onClick();
            const bool cancelled = ! gab->getConfirm().isVisible() && p.getNodeSettings (2).gainDb == 5.0;
            gab->getResetButton().onClick();
            gab->getConfirm().resetButton.onClick();
            check ("RESET asks first; Cancel changes nothing; Reset resets", asks && cancelled && ! gab->getConfirm().isVisible()
                   && p.getNodeSettings (2).gainDb == 0.0);
        }

        // Smallest window: 70% of 1100 x 780 (the base size is 40 px wider now, for the level meter), nothing overlapping or cut off
        for (int model : { classicNone, classic73, classicPultec })
        {
            p.setClassicModel (model);
            gab->syncNow();
            ed->setSize (770, 546);
            juce::StringArray report;
            const int problems = layoutProblems (*ed, report);
            check ((juce::String ("smallest window (770 x 546") + (model == classicNone ? "" : model == classic73 ? ", 73" : ", PT")
                    + "): nothing overlaps or sticks out").toRawUTF8(), problems == 0, report.joinIntoString ("; ").substring (0, 300));
        }
        if (auto* c = ed->getConstrainer())
            check ("the window can be made as small as 70% (770 x 546), same shape", c->getMinimumWidth() == 770 && c->getMinimumHeight() == 546
                   && std::abs (c->getFixedAspectRatio() - 1100.0 / 780.0) < 1e-9, juce::String (c->getMinimumWidth()) + " x " + juce::String (c->getMinimumHeight()));
        p.setClassicModel (classicNone);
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
        editor->setSize (1100, 780);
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
        setParam (p, "impact", 0.0f);
        gabEditor->setDisplayRange (12);

        // 73 and PT, then the smallest and the largest window
        p.setClassicModel (classic73);
        setParam (p, "b3_freq", 3200.0f); setParam (p, "b3_gain", 4.0f); setParam (p, "b1_freq", 110.0f);
        gabEditor->syncNow();
        snapshot ("gab2-73.png");
        p.setClassicModel (classicPultec);
        setParam (p, "b1_gain", 6.0f); setParam (p, "b2_gain", -4.0f); setParam (p, "b4_gain", 5.0f); setParam (p, "b4_freq", 10000.0f);
        setParam (p, "b5_gain", -3.0f); setParam (p, "b5_freq", 20000.0f);
        gabEditor->syncNow();
        snapshot ("gab2-pt.png");
        editor->setSize (770, 546);
        snapshot ("gab2-pt-smallest.png");
        p.setClassicModel (classicNone);
        gabEditor->syncNow();
        setParam (p, "mode", 1.0f);
        snapshot ("gab2-smallest.png");
        editor->setSize (1980, 1404);
        snapshot ("gab2-largest.png");
        editor->setSize (886, 628);
        snapshot ("gab2-default-size.png");
        setParam (p, "mode", 2.0f);
        snapshot ("gab2-default-size-tube.png");
        gabEditor->getResetButton().onClick();
        snapshot ("gab2-reset-confirm.png");
        gabEditor->getConfirm().cancelButton.onClick();
        editor.reset();
    }

    std::printf ("\n%s (%d failures)\n", failures ? "TESTS FAILED" : "ALL PLUGIN TESTS PASSED", failures);
    return failures ? 1 : 0;
}
