// A fixed, repeatable session: music-like signal plus noise through a busy EQ setting with
// automation. Used to prove that GAB-2 EQ in Digital mode is bit-for-bit the same as GAB-1 EQ 1.4.
// Works with either plugin version (uses only the EQ parameters both have).

#pragma once

#include "PluginProcessor.h"
#include <vector>

template <typename Processor>
std::vector<float> renderReferenceScenario (Processor& p)
{
    auto set = [&] (const char* id, float v)
    {
        auto* prm = p.apvts.getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };

    const double fs = 48000.0;
    const int blockSize = 480, numBlocks = 400;

    // Start from GAB-1 EQ 1.4's defaults: Bands 1 and 5 as bells (GAB-2 now opens with them as
    // shelves). Without this the reference would begin with a bell-to-shelf glide that GAB-2
    // skips, which is a difference in where the session starts, not in the sound of Digital.
    set ("b1_type", 0.0f);
    set ("b5_type", 0.0f);

    p.setPlayConfigDetails (2, 2, fs, blockSize);
    p.prepareToPlay (fs, blockSize);

    set ("lc_on", 1.0f);  set ("lc_freq", 70.0f);  set ("lc_slope", 2.0f);
    set ("hc_on", 1.0f);  set ("hc_freq", 14000.0f); set ("hc_slope", 3.0f);
    set ("b1_gain", 4.0f); set ("b1_freq", 110.0f); set ("b1_type", 1.0f);
    set ("b2_gain", -3.5f); set ("b2_freq", 400.0f); set ("b2_q", 2.0f);
    set ("b3_gain", 2.0f); set ("b3_freq", 1500.0f);
    set ("b4_gain", 5.0f); set ("b4_freq", 3200.0f); set ("b4_q", 3.0f);
    set ("b5_gain", -2.0f); set ("b5_freq", 9000.0f); set ("b5_type", 1.0f);
    set ("out_gain", -1.0f);

    juce::Random rng (42);
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    std::vector<float> out;
    out.reserve ((size_t) (numBlocks * blockSize * 2));
    long t = 0;

    for (int block = 0; block < numBlocks; ++block)
    {
        if (block == 100) { set ("impact", 80.0f); set ("b3_gain", -4.0f); }
        if (block == 200) { set ("bypass", 1.0f); }
        if (block == 230) { set ("bypass", 0.0f); set ("b2_freq", 900.0f); set ("lc_slope", 0.0f); }
        if (block == 300) { set ("impact", -120.0f); set ("b5_type", 0.0f); }

        for (int i = 0; i < blockSize; ++i, ++t)
        {
            double x = 0.0;
            for (double f0 : { 82.41, 110.0, 196.0 })
                for (int h = 1; f0 * h < 18000.0; ++h)
                    x += 0.07 / std::pow ((double) h, 1.2) * std::sin (6.283185307179586 * f0 * h * (double) t / fs + h);
            x += 0.01 * (rng.nextFloat() * 2.0f - 1.0f);
            buffer.setSample (0, i, (float) x);
            buffer.setSample (1, i, (float) (0.8 * x));
        }
        p.processBlock (buffer, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < blockSize; ++i)
                out.push_back (buffer.getSample (ch, i));
    }
    return out;
}
