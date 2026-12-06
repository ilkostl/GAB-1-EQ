// Standalone test for GAB-2 EQ's filter math. Build and run with:
//   c++ -std=c++17 -O2 -I../Source EqMathTest.cpp -o eqtest && ./eqtest

#include "EqMath.h"
#include <cstdio>
#include <vector>

using namespace gab1;

static int failures = 0;

static void expectNear (const char* what, double got, double want, double tol)
{
    const bool ok = std::abs (got - want) <= tol;
    std::printf ("%s %-56s got %9.3f  want %9.3f\n", ok ? "  ok " : "FAIL ", what, got, want);
    if (! ok) ++failures;
}

static void expectTrue (const char* what, bool cond, const char* detail = "")
{
    std::printf ("%s %-56s %s\n", cond ? "  ok " : "FAIL ", what, detail);
    if (! cond) ++failures;
}

static NodeSettings bell (double f, double g, double q) { return { true, f, g, q, 1 }; }
static NodeSettings cut  (double f, double q, int slope) { return { true, f, 0.0, q, slope }; }

// Worst difference (dB) between a digital bell and the ideal analog bell, 20 Hz - 20 kHz
static double worstErrorVsAnalog (const SvfCoeffs& c, double f0, double g, double q, double fs)
{
    double worst = 0.0;
    for (double f = 20.0; f <= 20000.0; f *= 1.005)
        worst = std::max (worst, std::abs (svfMagnitudeDb (c, f, fs) - bellAnalogMagnitudeDb (f0, g, q, f)));
    return worst;
}

// Bandwidth in octaves between the points where the bell reaches half its dB gain
static double halfGainBandwidth (const SvfCoeffs& c, double f0, double g, double fs)
{
    auto m = [&] (double f) { return std::abs (svfMagnitudeDb (c, f, fs)); };
    double lo = 1.0, hi = f0;
    for (int i = 0; i < 200; ++i) { const double mid = std::sqrt (lo * hi); (m (mid) < std::abs (g) / 2 ? lo : hi) = mid; }
    const double fl = std::sqrt (lo * hi);
    lo = f0; hi = fs * 0.49999;
    for (int i = 0; i < 200; ++i) { const double mid = std::sqrt (lo * hi); (m (mid) > std::abs (g) / 2 ? lo : hi) = mid; }
    const double fh = std::sqrt (lo * hi);
    return std::log2 (fh / fl);
}

// Runs a sine through a filter callback and measures its gain in dB.
template <typename Fn>
static double measuredDb (Fn&& process, double testFreq, double fs = 48000.0)
{
    const int n = (int) fs;
    double inPow = 0, outPow = 0;
    for (int i = 0; i < n; ++i)
    {
        const double x = std::sin (2.0 * pi * testFreq * i / fs);
        const double y = process (x);
        if (i > n / 2) { inPow += x * x; outPow += y * y; }
    }
    return 10.0 * std::log10 (outPow / inPow);
}

int main()
{
    const double fs = 48000.0;

    std::puts ("Bell bands: exact gain at the centre");
    expectNear ("bell 1k +6 dB Q1 at 1k",         nodeMagnitudeDb (1, bell (1000, 6, 1), 1000, fs), 6.0, 0.001);
    expectNear ("bell 1k -15 dB Q4 at 1k",        nodeMagnitudeDb (1, bell (1000, -15, 4), 1000, fs), -15.0, 0.001);
    expectNear ("bell 15k +6 dB Q1 at 15k (48k)", nodeMagnitudeDb (5, bell (15000, 6, 1), 15000, fs), 6.0, 0.001);
    expectNear ("bell 18k -12 dB Q2 at 18k (44.1k)", nodeMagnitudeDb (5, bell (18000, -12, 2), 18000, 44100), -12.0, 0.001);
    expectNear ("bell at 0 dB is perfectly flat", nodeMagnitudeDb (3, bell (1000, 0, 1), 3000, fs), 0.0, 1e-9);
    expectNear ("bell 30 Hz +15 dB at 30 Hz (192k)", nodeMagnitudeDb (1, bell (30, 15, 1), 30, 192000), 15.0, 0.001);

    std::puts ("\nCramping: worst difference from the ideal analog bell, 20 Hz-20 kHz (dB)");
    std::puts ("   (old = classic bilinear design most EQs use, new = GAB-2 matched design)");
    double worstNew = 0.0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (double f0 : { 1000.0, 5000.0, 10000.0, 15000.0 })
            for (double q : { 0.7, 2.0 })
            {
                const double g = 9.0;
                const double oldErr = worstErrorVsAnalog (bellCoeffsBilinear (f0, g, q, sr), f0, g, q, sr);
                const double newErr = worstErrorVsAnalog (bellCoeffs (f0, g, q, sr), f0, g, q, sr);
                worstNew = std::max (worstNew, newErr);
                std::printf ("       %6.0f Hz  %5.0f Hz bell  Q %.1f  +9 dB:  old %5.2f dB   new %5.2f dB\n", sr, f0, q, oldErr, newErr);
            }
    expectTrue ("matched bells stay within 1 dB of analog everywhere", worstNew < 1.0);

    std::puts ("\nBandwidth stays the same up the spectrum (Q1, +6 dB, 48 kHz, octaves)");
    {
        const double ref = 2.0 / std::log (2.0) * std::asinh (0.5);
        for (double f0 : { 1000.0, 5000.0, 10000.0, 15000.0 })
        {
            char label[96];
            std::snprintf (label, sizeof label, "bandwidth at %5.0f Hz (old design: %.2f oct)", f0,
                           halfGainBandwidth (bellCoeffsBilinear (f0, 6, 1, fs), f0, 6, fs));
            expectNear (label, halfGainBandwidth (bellCoeffs (f0, 6, 1, fs), f0, 6, fs), ref, 0.12); // within 9%
        }
    }

    std::puts ("\nQ follows the textbook definition, at any gain");
    for (double q : { 0.5, 1.0, 2.0, 4.0, 10.0 })
        for (double g : { 3.0, 15.0, -15.0 })
        {
            char label[96];
            std::snprintf (label, sizeof label, "Q %.1f at %+.0f dB, 1 kHz: bandwidth (octaves)", q, g);
            expectNear (label, halfGainBandwidth (bellCoeffs (1000, g, q, fs), 1000, g, fs),
                        2.0 / std::log (2.0) * std::asinh (1.0 / (2.0 * q)),
                        0.01 * 2.0 / std::log (2.0) * std::asinh (1.0 / (2.0 * q)) + 0.002); // within 1%
        }

    std::puts ("\nShelves (band 1 low shelf, band 5 high shelf)");
    {
        auto shelf = [] (double f, double g, double q) { NodeSettings s { true, f, g, q, 1, true }; return s; };
        expectNear ("low shelf 100 Hz +6 dB, far below (20 Hz)",  nodeMagnitudeDb (lowShelfNode, shelf (100, 6, butterworthQ), 20, fs), 6.0, 0.25);
        expectNear ("low shelf 100 Hz +6 dB, at 100 Hz (half)",   nodeMagnitudeDb (lowShelfNode, shelf (100, 6, butterworthQ), 100, fs), 3.0, 0.01);
        expectNear ("low shelf 100 Hz +6 dB, far above (5 kHz)",  nodeMagnitudeDb (lowShelfNode, shelf (100, 6, butterworthQ), 5000, fs), 0.0, 0.02);
        expectNear ("low shelf 200 Hz -12 dB, at 30 Hz",          nodeMagnitudeDb (lowShelfNode, shelf (200, -12, butterworthQ), 30, fs), -12.0, 0.3);
        expectNear ("high shelf 8 kHz +6 dB, at 20 kHz",          nodeMagnitudeDb (highShelfNode, shelf (8000, 6, butterworthQ), 20000, fs), 6.0, 0.3);
        expectNear ("high shelf 8 kHz +6 dB, at 8 kHz (half)",    nodeMagnitudeDb (highShelfNode, shelf (8000, 6, butterworthQ), 8000, fs), 3.0, 0.01);
        expectNear ("high shelf 8 kHz +6 dB, far below (300 Hz)", nodeMagnitudeDb (highShelfNode, shelf (8000, 6, butterworthQ), 300, fs), 0.0, 0.02);
        expectNear ("shelf at 0 dB is perfectly flat",            nodeMagnitudeDb (highShelfNode, shelf (8000, 0, 1.0), 3000, fs), 0.0, 1e-9);
        double worst = 0;
        for (double f = 20; f < 20000; f *= 1.01)
            worst = std::max (worst, std::abs (nodeMagnitudeDb (lowShelfNode, shelf (300, 9, 1.0), f, fs) + nodeMagnitudeDb (lowShelfNode, shelf (300, -9, 1.0), f, fs)));
        expectNear ("shelf boost and cut are mirror images", worst, 0.0, 1e-9);
        const auto c = highShelfCoeffs (6000, 7.5, 0.9, fs);
        Svf f;
        expectNear ("high shelf: real processing matches the curve",
                    measuredDb ([&] (double x) { return f.process (x, c); }, 11000), svfMagnitudeDb (c, 11000, fs), 0.02);
    }

    std::puts ("\nLow cut / high cut: -3 dB at the cutoff, correct slope");
    for (int si = 0; si < numSlopes; ++si)
    {
        const int dbOct = slopeDbPerOct (si);
        char label[96];
        std::snprintf (label, sizeof label, "low cut 100 Hz %d dB/oct at 100 Hz", dbOct);
        expectNear (label, nodeMagnitudeDb (lowCutNode, cut (100, butterworthQ, si), 100, fs), -3.01, 0.02);
        std::snprintf (label, sizeof label, "low cut 100 Hz %d dB/oct two octaves down", dbOct);
        expectNear (label, nodeMagnitudeDb (lowCutNode, cut (100, butterworthQ, si), 25, fs), -2.0 * dbOct - 0.1, 0.35);
        std::snprintf (label, sizeof label, "high cut 8k %d dB/oct at 8k", dbOct);
        expectNear (label, nodeMagnitudeDb (highCutNode, cut (8000, butterworthQ, si), 8000, fs), -3.01, 0.02);
        std::snprintf (label, sizeof label, "high cut 8k %d dB/oct passband at 500 Hz", dbOct);
        expectNear (label, nodeMagnitudeDb (highCutNode, cut (8000, butterworthQ, si), 500, fs), 0.0, 0.02);
    }

    std::puts ("\nReal per-sample processing matches the drawn curve");
    {
        const auto c = bellCoeffs (14000, 9, 1.5, fs);
        Svf f;
        expectNear ("matched bell 14 kHz, sine at 16 kHz",
                    measuredDb ([&] (double x) { return f.process (x, c); }, 16000),
                    svfMagnitudeDb (c, 16000, fs), 0.02);
    }
    for (int si = 0; si < numSlopes; ++si)
    {
        const auto c = cutCoeffs (true, 200, 1.2, fs);
        CutState st;
        double w[numSlopes] = {};
        w[si] = 1.0;
        char label[96];
        std::snprintf (label, sizeof label, "low cut %d dB/oct, sine at 130 Hz", slopeDbPerOct (si));
        expectNear (label, measuredDb ([&] (double x) { return st.process (x, c, w); }, 130),
                    cutMagnitudeDb (c, si, 130, fs), 0.05);
    }

    std::puts ("\nClick test: slam a matched bell -15 <-> +15 dB and 100 Hz <-> 16 kHz, smoothed");
    {
        Svf f;
        Smoother g, lf;
        g.prepare (fs, 0.008); lf.prepare (fs, 0.008);
        g.snapTo (-15); lf.snapTo (std::log (100.0));
        Svf h1, h2, h3, h4;
        const auto c1 = highPassCoeffs (3000, butterworth4Q1, fs), c2 = highPassCoeffs (3000, butterworth4Q2, fs);
        double hfPeak = 0, peak = 0;
        for (int i = 0; i < 3 * (int) fs; ++i)
        {
            if (i % 9600 == 0) { const bool up = (i / 9600) % 2 == 0; g.setTarget (up ? 15 : -15); lf.setTarget (std::log (up ? 16000.0 : 100.0)); }
            const auto c = bellCoeffs (std::exp (lf.next()), g.next(), 1.0, fs);
            const double y = f.process (0.5 * std::sin (2.0 * pi * 100.0 * i / fs), c);
            const double hf = h4.process (h3.process (h2.process (h1.process (y, c1), c2), c1), c2);
            if (i > 2000) hfPeak = std::max (hfPeak, std::abs (hf));
            peak = std::max (peak, std::abs (y));
        }
        const double clickDb = 20.0 * std::log10 (hfPeak / peak);
        char detail[64];
        std::snprintf (detail, sizeof detail, "click energy %.1f dB", clickDb);
        expectTrue ("no clicks with the matched design", clickDb < -90.0, detail);
    }

    std::printf ("\n%s (%d failures)\n", failures ? "TESTS FAILED" : "ALL TESTS PASSED", failures);
    return failures ? 1 : 0;
}
