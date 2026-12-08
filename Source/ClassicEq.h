// GAB-2 EQ - the "73" and "PT" ticks: the five bands and the two cuts behave like the EQ section
// of a Neve 1073 or a Pultec EQP-1A. Plain C++ (no JUCE), so it can be tested on its own.
//
// Values checked against the makers' and dealers' published specifications:
//
// Neve 1073 (AMS Neve, BAE, Vintage King):
//   high-pass 50 / 80 / 160 / 300 Hz, 18 dB/oct
//   low shelf 35 / 60 / 110 / 220 Hz, +/-16 dB
//   mid bell 0.36 / 0.7 / 1.6 / 3.2 / 4.8 / 7.2 kHz, +/-18 dB, fixed Q (broad; Universal Audio's
//     analysis notes the Q rises at the higher centre frequencies, so it does here too)
//   high shelf fixed at 12 kHz, +/-16 dB
//
// Pultec EQP-1A (Pulse Techniques manual):
//   low boost shelf 20 / 30 / 60 / 100 Hz, 0..13.5 dB; low attenuate at the same switch, 0..17.5 dB
//   (attenuating together with the boost leaves the boost below and makes a dip above it: the
//   "Pultec trick"; the dip sits about 3x above the selected frequency, e.g. 200-400 Hz at 100 Hz)
//   high boost bell 3 / 4 / 5 / 8 / 10 / 12 / 16 kHz, 0..18 dB, with a Bandwidth control
//   high attenuate shelf 5 / 10 / 20 kHz, 0..16 dB
//
// Mapping onto GAB-2:
//   73: Low Cut = HPF, Band 1 = low shelf, Band 3 = mid bell, Band 5 = 12 kHz shelf;
//       Band 2, Band 4 and High Cut off.
//   PT: Band 1 = low boost shelf, Band 2 = the attenuate dip (a bell cut that follows Band 1's
//       frequency), Band 4 = high boost bell (its Q is the Bandwidth), Band 5 = high attenuate
//       shelf; Low Cut, Band 3 and High Cut off.

#pragma once

#include "EqMath.h"
#include <vector>

namespace gab1
{

enum ClassicModel { classicNone = 0, classic73 = 1, classicPultec = 2 };
constexpr int numClassicModels = 3;

namespace classic
{
    struct BandRule
    {
        bool used = false;
        std::vector<double> freqs;      // allowed frequencies (empty: free)
        double minGain = -18.0, maxGain = 18.0;
        bool shelf = false;             // bands 1 and 5: shelf (true) or bell
        double fixedQ = 0.0;            // > 0: Q is fixed (per frequency: see qFor)
        double minQ = 0.1, maxQ = 18.0; // when not fixed
        int slopeIndex = -1;            // cuts: forced slope (-1 = free)
        bool followsBand1 = false;      // PT band 2: frequency follows band 1
    };

    constexpr double pultecDipRatio = 3.0;

    // 1073 mid: broad, a little narrower towards the top (fixed per position)
    inline double neveMidQ (double freq)
    {
        if (freq < 500.0)  return 0.70;
        if (freq < 1000.0) return 0.75;
        if (freq < 2400.0) return 0.85;
        if (freq < 4000.0) return 1.00;
        if (freq < 6000.0) return 1.10;
        return 1.20;
    }

    inline BandRule rule (int model, int node)
    {
        BandRule r;
        if (model == classic73)
        {
            switch (node)
            {
                case lowCutNode:  r.used = true; r.freqs = { 50.0, 80.0, 160.0, 300.0 }; r.fixedQ = butterworthQ; r.slopeIndex = 2; break;
                case 1:           r.used = true; r.freqs = { 35.0, 60.0, 110.0, 220.0 }; r.minGain = -16.0; r.maxGain = 16.0; r.shelf = true; r.fixedQ = butterworthQ; break;
                case 3:           r.used = true; r.freqs = { 360.0, 700.0, 1600.0, 3200.0, 4800.0, 7200.0 }; r.fixedQ = -1.0; break; // -1: neveMidQ
                case highShelfNode: r.used = true; r.freqs = { 12000.0 }; r.minGain = -16.0; r.maxGain = 16.0; r.shelf = true; r.fixedQ = butterworthQ; break;
                default: break;
            }
        }
        else if (model == classicPultec)
        {
            switch (node)
            {
                case 1:           r.used = true; r.freqs = { 20.0, 30.0, 60.0, 100.0 }; r.minGain = 0.0; r.maxGain = 13.5; r.shelf = true; r.fixedQ = 1.0; break;
                case 2:           r.used = true; r.followsBand1 = true; r.minGain = -17.5; r.maxGain = 0.0; r.fixedQ = 0.8; break;
                case 4:           r.used = true; r.freqs = { 3000.0, 4000.0, 5000.0, 8000.0, 10000.0, 12000.0, 16000.0 }; r.minGain = 0.0; r.maxGain = 18.0; r.minQ = 0.5; r.maxQ = 2.5; break;
                case highShelfNode: r.used = true; r.freqs = { 5000.0, 10000.0, 20000.0 }; r.minGain = -16.0; r.maxGain = 0.0; r.shelf = true; r.fixedQ = butterworthQ; break;
                default: break;
            }
        }
        return r;
    }

    // Nearest allowed frequency (in octaves)
    inline double snapFreq (const std::vector<double>& freqs, double f)
    {
        if (freqs.empty()) return f;
        double best = freqs.front(), bestDist = 1e9;
        for (double c : freqs)
        {
            const double d = std::abs (std::log (std::max (f, 1.0) / c));
            if (d < bestDist) { bestDist = d; best = c; }
        }
        return best;
    }

    inline int nearestIndex (const std::vector<double>& freqs, double f)
    {
        int best = 0;
        double bestDist = 1e9;
        for (size_t i = 0; i < freqs.size(); ++i)
        {
            const double d = std::abs (std::log (std::max (f, 1.0) / freqs[i]));
            if (d < bestDist) { bestDist = d; best = (int) i; }
        }
        return best;
    }

    inline double qFor (const BandRule& r, double freq, double userQ)
    {
        if (r.fixedQ < 0.0) return neveMidQ (freq);
        if (r.fixedQ > 0.0) return r.fixedQ;
        return std::clamp (userQ, r.minQ, r.maxQ);
    }

    // The settings a node really has under a model. band1Freq: band 1's own (snapped) frequency.
    // With classicNone the settings come back exactly as given.
    inline NodeSettings conform (int model, int node, NodeSettings s, double band1Freq)
    {
        if (model == classicNone)
            return s;

        const auto r = rule (model, node);
        if (! r.used)
        {
            s.enabled = false;
            return s;
        }

        s.freq = r.followsBand1 ? band1Freq * pultecDipRatio : snapFreq (r.freqs, s.freq);
        s.q = qFor (r, s.freq, s.q);
        if (isCutNode (node))
        {
            if (r.slopeIndex >= 0) s.slopeIndex = r.slopeIndex;
        }
        else
        {
            s.gainDb = std::clamp (s.gainDb, r.minGain, r.maxGain);
            if (canBeShelf (node)) s.shelf = r.shelf;
        }
        return s;
    }
}

} // namespace gab1
