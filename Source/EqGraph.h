// GAB-2 EQ - the EQ curve display with draggable nodes and spectrum analyzer

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"

class EqGraph : public juce::Component, private juce::Timer
{
public:
    explicit EqGraph (Gab1Processor&);
    ~EqGraph() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    void setSelectedNode (int node);
    int getSelectedNode() const { return selected; }

    // Curve line widths follow the window: 1 = the smallest window size (the base widths)
    void setLineScale (float s) { if (s != lineScale) { lineScale = s; repaint(); } }

    // Picks up new settings and analyzer audio; called 30 times a second.
    void refresh();

    std::function<void (int)> onNodeSelected;

private:
    void timerCallback() override { refresh(); }

    juce::Rectangle<float> plotArea() const;
    float freqToX (double freq) const;
    double xToFreq (float x) const;
    float dbToY (double db) const;
    float analyzerDbToY (float db) const;

    juce::Point<float> nodePosition (int node) const;
    int findNodeAt (juce::Point<float> pos) const;

    juce::RangedAudioParameter* param (int node, const juce::String& name) const;
    void setParam (int node, const juce::String& name, float value);
    void setDragGesture (int node, bool starting);
    void startDragFrom (int node, juce::Point<float> pos);
    gab1::NodeSettings displaySettings (int node) const; // what you hear: gain x IMPACT

    bool updateAnalyzer();
    void updateCurveCache();

    void drawGrid (juce::Graphics&, juce::Rectangle<float> area);
    void drawAnalyzer (juce::Graphics&, juce::Rectangle<float> area);
    void drawCurves (juce::Graphics&, juce::Rectangle<float> area);
    void drawNodes (juce::Graphics&);
    void drawReadout (juce::Graphics&, int node, juce::Rectangle<float> area);

    Gab1Processor& proc;
    std::array<gab1::NodeSettings, gab1::numNodes> settings;
    double sampleRate = 44100.0;
    double displayRangeDb = 18.0;

    int selected = -1, hovered = -1, dragging = -1;
    juce::Point<float> dragStart;
    double dragStartFreq = 1000.0, dragStartGain = 0.0;
    bool dragFine = false;

    // Cached EQ curve, recalculated only when settings change
    std::vector<float> totalCurveDb;
    std::array<std::vector<float>, gab1::numNodes> bandCurveDb;   // each band's own curve
    bool curveDirty = true;

    // Spectrum analyzer (runs on the UI thread only)
    static constexpr int fftOrder = 13;
    static constexpr int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    std::vector<float> ring = std::vector<float> ((size_t) fftSize, 0.0f);
    std::vector<float> fftData = std::vector<float> ((size_t) fftSize * 2, 0.0f);
    std::vector<float> pullBuffer = std::vector<float> (4096, 0.0f);
    std::vector<float> spectrumDb;   // one value per pixel column
    std::vector<float> rawDb, blurTemp;
    int ringPos = 0;
    bool analyzerVisible = false;
    bool eqBypassed = false;
    float lineScale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqGraph)
};
