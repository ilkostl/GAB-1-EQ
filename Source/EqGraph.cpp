// GAB-2 EQ - the EQ curve display with draggable nodes and spectrum analyzer

#include "EqGraph.h"
#include "LookAndFeel.h"

using namespace gab1;

namespace
{
    constexpr float nodeRadius = 8.0f;
    constexpr float nodeHitRadius = 13.0f;

    // Analyzer scale (independent of the EQ gain scale)
    constexpr float analyzerTopDb = -6.0f;
    constexpr float analyzerBottomDb = -96.0f;
    constexpr float analyzerSilentDb = -150.0f;
    constexpr float analyzerTiltDbPerOct = 4.5f;   // like Pro-Q: makes typical music look level
    constexpr float analyzerReleaseDb = 1.5f;      // fall per frame (45 dB/s at 30 fps)
    constexpr float analyzerAttack = 0.6f;

    const juce::Colour analyzerColour { 0xff7f93b2 };

    bool sameSettings (const NodeSettings& a, const NodeSettings& b)
    {
        return a.enabled == b.enabled && juce::exactlyEqual (a.freq, b.freq) && juce::exactlyEqual (a.gainDb, b.gainDb)
            && juce::exactlyEqual (a.q, b.q) && a.slopeIndex == b.slopeIndex && a.shelf == b.shelf;
    }
}

EqGraph::EqGraph (Gab1Processor& p) : proc (p)
{
    for (int n = 0; n < numNodes; ++n)
        settings[(size_t) n] = displaySettings (n);

    sampleRate = proc.getCurrentSampleRate();
    displayRangeDb = proc.getDisplayRangeDb();

    proc.analyzerActive.store (true);
    startTimerHz (30);
}

EqGraph::~EqGraph()
{
    stopTimer();
    proc.analyzerActive.store (false);

    if (dragging >= 0)
        setDragGesture (dragging, false);
}

void EqGraph::resized()
{
    curveDirty = true;
    spectrumDb.assign ((size_t) juce::jmax (1, (int) plotArea().getWidth()), analyzerSilentDb);
}

void EqGraph::refresh()
{
    bool changed = false;

    for (int n = 0; n < numNodes; ++n)
    {
        const auto s = displaySettings (n);
        if (! sameSettings (s, settings[(size_t) n]))
        {
            settings[(size_t) n] = s;
            changed = true;
        }
    }

    const double sr = proc.getCurrentSampleRate();
    if (! juce::exactlyEqual (sr, sampleRate))
    {
        sampleRate = sr;
        changed = true;
    }

    if (changed)
        curveDirty = true;

    const bool bypassed = proc.isEqBypassed();
    if (bypassed != eqBypassed)
    {
        eqBypassed = bypassed;
        changed = true;
    }

    const double range = proc.getDisplayRangeDb();
    if (! juce::exactlyEqual (range, displayRangeDb))
    {
        displayRangeDb = range;
        changed = true;
    }

    if (updateAnalyzer() || changed)
        repaint();
}

//==============================================================================
bool EqGraph::updateAnalyzer()
{
    // 1. Collect whatever audio arrived since last time
    bool fresh = false;
    for (;;)
    {
        const int got = proc.analyzerFifo.pull (pullBuffer.data(), (int) pullBuffer.size());
        if (got <= 0)
            break;

        for (int i = 0; i < got; ++i)
        {
            ring[(size_t) ringPos] = pullBuffer[(size_t) i];
            ringPos = (ringPos + 1) & (fftSize - 1);
        }
        fresh = true;
    }

    if (! fresh && ! analyzerVisible)
        return false;

    const auto area = plotArea();
    const int columns = (int) spectrumDb.size();
    if (columns <= 1)
        return false;

    // 2. FFT of the most recent block
    if (fresh)
    {
        for (int i = 0; i < fftSize; ++i)
            fftData[(size_t) i] = ring[(size_t) ((ringPos + i) & (fftSize - 1))];
        std::fill (fftData.begin() + fftSize, fftData.end(), 0.0f);

        window.multiplyWithWindowingTable (fftData.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (fftData.data());
    }

    // 3. Map bins to pixel columns (log frequency), add tilt, smooth over time
    const double binsPerHz = fftSize / sampleRate;
    const float fullScale = (float) fftSize * 0.25f; // Hann window: 0 dBFS sine reads 0 dB
    const int maxBin = fftSize / 2 - 1;
    bool visible = false;

    rawDb.assign ((size_t) columns, analyzerSilentDb);

    for (int c = 0; fresh && c < columns; ++c)
    {
        {
            const double f0 = xToFreq (area.getX() + (float) c);
            const double f1 = xToFreq (area.getX() + (float) c + 1.0f);
            const double b0 = f0 * binsPerHz, b1 = f1 * binsPerHz;

            float mag = 0.0f;
            if (b1 - b0 < 1.0)
            {
                // Low end: fewer bins than pixels, so interpolate between bins
                const double bc = juce::jlimit (0.0, (double) maxBin - 1.0, 0.5 * (b0 + b1));
                const int i = (int) bc;
                const float frac = (float) (bc - i);
                mag = fftData[(size_t) i] + frac * (fftData[(size_t) i + 1] - fftData[(size_t) i]);
            }
            else
            {
                // High end: several bins per pixel, so take the loudest
                const int i0 = juce::jlimit (0, maxBin, (int) std::ceil (b0));
                const int i1 = juce::jlimit (0, maxBin, (int) std::floor (b1));
                for (int i = i0; i <= i1; ++i)
                    mag = juce::jmax (mag, fftData[(size_t) i]);
            }

            const double fc = std::sqrt (f0 * f1);
            rawDb[(size_t) c] = juce::Decibels::gainToDecibels (mag / fullScale, analyzerSilentDb)
                              + analyzerTiltDbPerOct * (float) std::log2 (fc / 1000.0);
        }
    }

    // Light smoothing across frequency so dense harmonics read as a clean shape
    if (fresh)
    {
        blurTemp.resize ((size_t) columns);
        for (int pass = 0; pass < 3; ++pass)
        {
            for (int c = 0; c < columns; ++c)
            {
                const float l = rawDb[(size_t) juce::jmax (0, c - 1)];
                const float r = rawDb[(size_t) juce::jmin (columns - 1, c + 1)];
                blurTemp[(size_t) c] = 0.25f * l + 0.5f * rawDb[(size_t) c] + 0.25f * r;
            }
            std::swap (rawDb, blurTemp);
        }
    }

    for (int c = 0; c < columns; ++c)
    {
        const float db = rawDb[(size_t) c];
        auto& v = spectrumDb[(size_t) c];
        v = db > v ? v + analyzerAttack * (db - v)
                   : juce::jmax (db, v - analyzerReleaseDb);

        visible = visible || v > analyzerBottomDb;
    }

    const bool wasVisible = analyzerVisible;
    analyzerVisible = visible;
    return visible || wasVisible;
}

//==============================================================================
juce::Rectangle<float> EqGraph::plotArea() const
{
    return getLocalBounds().toFloat().reduced (10.0f).withTrimmedRight (26.0f).withTrimmedBottom (16.0f);
}

float EqGraph::freqToX (double freq) const
{
    const auto a = plotArea();
    const double norm = std::log (freq / minFreq) / std::log ((double) maxFreq / minFreq);
    return a.getX() + (float) norm * a.getWidth();
}

double EqGraph::xToFreq (float x) const
{
    const auto a = plotArea();
    const double norm = (x - a.getX()) / a.getWidth();
    return minFreq * std::pow ((double) maxFreq / minFreq, norm);
}

float EqGraph::dbToY (double db) const
{
    const auto a = plotArea();
    return a.getY() + (float) (0.5 - db / (2.0 * displayRangeDb)) * a.getHeight();
}

float EqGraph::analyzerDbToY (float db) const
{
    const auto a = plotArea();
    const float norm = (analyzerTopDb - db) / (analyzerTopDb - analyzerBottomDb);
    return a.getY() + juce::jlimit (0.0f, 1.0f, norm) * a.getHeight();
}

juce::Point<float> EqGraph::nodePosition (int node) const
{
    const auto& s = settings[(size_t) node];
    const double db = isCutNode (node) ? 0.0 : s.gainDb;
    const auto a = plotArea();
    // Nodes beyond the visible range sit on the edge so they can still be grabbed
    return { freqToX (s.freq), juce::jlimit (a.getY(), a.getBottom(), dbToY (db)) };
}

int EqGraph::findNodeAt (juce::Point<float> pos) const
{
    int best = -1;
    float bestDist = nodeHitRadius;

    for (int n = 0; n < numNodes; ++n)
    {
        if (! proc.isNodeUsed (n))
            continue;   // 73 / PT: bands the classic EQ doesn't have can't be grabbed
        const float d = nodePosition (n).getDistanceFrom (pos);
        if (d < bestDist || (d <= bestDist && n == selected))
        {
            best = n;
            bestDist = d;
        }
    }
    return best;
}

//==============================================================================
juce::RangedAudioParameter* EqGraph::param (int node, const juce::String& name) const
{
    return proc.apvts.getParameter (paramId (node, name));
}

void EqGraph::setParam (int node, const juce::String& name, float value)
{
    if (auto* p = param (node, name))
    {
        // 73 / PT: frequencies snap to the classic positions, gains stay in its range
        const auto legal = p->getNormalisableRange().snapToLegalValue (proc.snapParamValue (node, name, value));
        p->setValueNotifyingHost (p->convertTo0to1 (legal));
    }
}

void EqGraph::setDragGesture (int node, bool starting)
{
    for (auto* name : { "freq", "gain" })
    {
        if (isCutNode (node) && juce::String (name) == "gain")
            continue;

        if (auto* p = param (node, name))
        {
            if (starting) p->beginChangeGesture();
            else          p->endChangeGesture();
        }
    }
}

void EqGraph::setSelectedNode (int node)
{
    if (selected != node)
    {
        selected = node;
        curveDirty = true;
        repaint();
    }
}

//==============================================================================
void EqGraph::mouseMove (const juce::MouseEvent& e)
{
    const int n = findNodeAt (e.position);
    if (n != hovered)
    {
        hovered = n;
        setMouseCursor (n >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void EqGraph::mouseExit (const juce::MouseEvent&)
{
    if (hovered >= 0)
    {
        hovered = -1;
        repaint();
    }
}

NodeSettings EqGraph::displaySettings (int node) const
{
    auto s = proc.getNodeSettings (node);
    if (! isCutNode (node))
        s.gainDb = Gab1Processor::finalBandGainDb (s.gainDb, proc.getImpact());
    return s;
}

void EqGraph::startDragFrom (int node, juce::Point<float> pos)
{
    const auto s = proc.getNodeSettings (node);
    dragStart = pos;
    dragStartFreq = s.freq;
    dragStartGain = s.gainDb;
}

void EqGraph::mouseDown (const juce::MouseEvent& e)
{
    const int n = findNodeAt (e.position);
    if (n < 0)
        return;

    setSelectedNode (n);
    if (onNodeSelected)
        onNodeSelected (n);

    dragging = n;
    dragFine = e.mods.isShiftDown();
    startDragFrom (n, e.position);
    setDragGesture (n, true);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void EqGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0)
        return;

    // Hold Shift for fine adjustment. Restart the drag reference when it changes
    // so the node never jumps.
    const bool fine = e.mods.isShiftDown();
    if (fine != dragFine)
    {
        dragFine = fine;
        startDragFrom (dragging, e.position);
    }

    const auto area = plotArea();
    const double scale = fine ? 0.15 : 1.0;
    const double dx = e.position.x - dragStart.x;
    const double dy = e.position.y - dragStart.y;

    const double octavesPerPixel = std::log2 ((double) maxFreq / minFreq) / area.getWidth();
    setParam (dragging, "freq", (float) (dragStartFreq * std::pow (2.0, dx * octavesPerPixel * scale)));

    if (! isCutNode (dragging))
    {
        // Follows the display range: the more zoomed in the view, the finer the same mouse move
        // (+/-6 dB view: 4x finer than +/-24, 2x finer than +/-12)
        const double dbPerPixel = 2.0 * displayRangeDb / area.getHeight();
        const double deltaDb = -dy * dbPerPixel * scale;

        // The node sits where you hear it (gain x IMPACT), so convert the move
        // back to the band's own gain setting
        const double impact = proc.getImpact();
        const double rawDelta = std::abs (impact) >= 0.1 ? deltaDb / impact : deltaDb;
        setParam (dragging, "gain", (float) (dragStartGain + rawDelta));
    }

    settings[(size_t) dragging] = displaySettings (dragging);
    curveDirty = true;
    repaint();
}

void EqGraph::mouseUp (const juce::MouseEvent& e)
{
    if (dragging >= 0)
    {
        setDragGesture (dragging, false);
        dragging = -1;
        hovered = findNodeAt (e.position);
        setMouseCursor (hovered >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void EqGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int n = findNodeAt (e.position);
    if (n < 0)
        return;

    if (auto* p = param (n, "on"))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
}

void EqGraph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    int n = findNodeAt (e.position);
    if (n < 0)
        n = selected;
    if (n < 0)
        return;

    if (auto* p = param (n, "q"))
    {
        const float current = p->convertFrom0to1 (p->getValue());
        const float next = current * (float) std::pow (2.0, wheel.deltaY * 2.0);
        p->beginChangeGesture();
        setParam (n, "q", next);
        p->endChangeGesture();
    }
}

//==============================================================================
void EqGraph::updateCurveCache()
{
    const auto area = plotArea();
    const int numPoints = juce::jmax (2, (int) area.getWidth());

    totalCurveDb.assign ((size_t) numPoints + 1, 0.0f);
    for (auto& c : bandCurveDb)
        c.assign ((size_t) numPoints + 1, 0.0f);

    for (int i = 0; i <= numPoints; ++i)
    {
        const float x = area.getX() + area.getWidth() * (float) i / (float) numPoints;
        const double f = xToFreq (x);

        double sum = 0.0;
        for (int n = 0; n < numNodes; ++n)
        {
            const double db = nodeMagnitudeDb (n, settings[(size_t) n], f, sampleRate);
            sum += db;
            bandCurveDb[(size_t) n][(size_t) i] = (float) db;
        }
        totalCurveDb[(size_t) i] = (float) sum;
    }

    curveDirty = false;
}

void EqGraph::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (colours::panel);
    g.fillRoundedRectangle (bounds, 8.0f);

    const auto area = plotArea();
    g.setColour (colours::background.withAlpha (0.55f));
    g.fillRect (area);

    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area.toNearestInt());
        drawAnalyzer (g, area);
    }

    drawGrid (g, area);

    {
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area.expanded (1.0f).toNearestInt());
        drawCurves (g, area);
    }

    drawNodes (g);

    const int readoutNode = dragging >= 0 ? dragging : hovered;
    if (readoutNode >= 0)
        drawReadout (g, readoutNode, area);
}

void EqGraph::drawAnalyzer (juce::Graphics& g, juce::Rectangle<float> area)
{
    if (! analyzerVisible || spectrumDb.empty())
        return;

    juce::Path fill;
    fill.startNewSubPath (area.getX(), area.getBottom());
    for (size_t c = 0; c < spectrumDb.size(); ++c)
        fill.lineTo (area.getX() + (float) c + 0.5f, analyzerDbToY (spectrumDb[c]));
    fill.lineTo (area.getRight(), area.getBottom());
    fill.closeSubPath();

    g.setGradientFill (juce::ColourGradient (analyzerColour.withAlpha (0.32f), 0.0f, area.getY(),
                                             analyzerColour.withAlpha (0.06f), 0.0f, area.getBottom(), false));
    g.fillPath (fill);
}

void EqGraph::drawGrid (juce::Graphics& g, juce::Rectangle<float> area)
{
    // Vertical frequency lines
    for (double decade = 10.0; decade <= 10000.0; decade *= 10.0)
    {
        for (int m = 1; m <= 9; ++m)
        {
            const double f = decade * m;
            if (f < minFreq || f > maxFreq)
                continue;

            const float x = freqToX (f);
            g.setColour ((m == 1 ? colours::gridStrong : colours::grid).withAlpha (0.8f));
            g.drawVerticalLine (juce::roundToInt (x), area.getY(), area.getBottom());
        }
    }

    g.setFont (uiFont (10.5f));
    g.setColour (colours::textDim);
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
    {
        const float x = freqToX (f);
        const auto label = f >= 1000.0 ? juce::String ((int) (f / 1000.0)) + "k" : juce::String ((int) f);
        g.drawText (label, juce::Rectangle<float> (x - 20.0f, area.getBottom() + 2.0f, 40.0f, 14.0f),
                    juce::Justification::centred);
    }

    // Horizontal gain lines: every 2 dB (+/-6 view), 4 dB (+/-12), 6 dB (+/-18 and +/-24)
    const int range = juce::roundToInt (displayRangeDb);
    const int step = range <= 6 ? 2 : (range <= 12 ? 4 : 6);
    for (int db = -range; db <= range; db += step)
    {
        const float y = dbToY (db);
        g.setColour (db == 0 ? colours::gridStrong.brighter (0.25f) : colours::grid.withAlpha (0.8f));
        g.drawHorizontalLine (juce::roundToInt (y), area.getX(), area.getRight());

        g.setColour (colours::textDim);
        const auto label = db > 0 ? "+" + juce::String (db) : juce::String (db);
        g.drawText (label, juce::Rectangle<float> (area.getRight() + 3.0f, y - 7.0f, 24.0f, 14.0f),
                    juce::Justification::centredLeft);
    }

    g.setColour (colours::gridStrong);
    g.drawRect (area, 1.0f);
}

void EqGraph::drawCurves (juce::Graphics& g, juce::Rectangle<float> area)
{
    if (curveDirty || totalCurveDb.size() != (size_t) juce::jmax (2, (int) area.getWidth()) + 1)
        updateCurveCache();

    const int numPoints = (int) totalCurveDb.size() - 1;
    const float zeroY = dbToY (0.0);

    // A curve beyond the display range is simply cut off at the graph's edge
    juce::Graphics::ScopedSaveState clipState (g);
    g.reduceClipRegion (area.expanded (0.0f, 1.0f).getSmallestIntegerContainer());
    const float top = area.getY() - area.getHeight(), bottom = area.getBottom() + area.getHeight();
    juce::Path total;
    for (int i = 0; i <= numPoints; ++i)
    {
        const float x = area.getX() + area.getWidth() * (float) i / (float) numPoints;
        const float yTotal = juce::jlimit (top, bottom, dbToY (totalCurveDb[(size_t) i]));
        if (i == 0) total.startNewSubPath (x, yTotal);
        else        total.lineTo (x, yTotal);
    }

    // Every band's own curve, all at once: a thin line in its colour, no fill.
    // A dotted line marks where each band's frequency lands (from its tag to the 0 dB line).
    if (! eqBypassed)
    {
        for (int n = 0; n < numNodes; ++n)
        {
            if (! proc.isNodeUsed (n) || ! settings[(size_t) n].enabled)
                continue;

            const auto colour = nodeColour (n);
            const auto pos = nodePosition (n);
            const float dashes[] = { 2.0f, 3.0f };
            g.setColour (colour.withAlpha (0.55f));
            g.drawDashedLine (juce::Line<float> (pos.x, pos.y, pos.x, zeroY), dashes, 2, 1.0f);

            const auto& c = bandCurveDb[(size_t) n];
            juce::Path band;
            for (int i = 0; i <= numPoints; ++i)
            {
                const float x = area.getX() + area.getWidth() * (float) i / (float) numPoints;
                const float y = juce::jlimit (top, bottom, dbToY (c[(size_t) i]));
                if (i == 0) band.startNewSubPath (x, y);
                else        band.lineTo (x, y);
            }
            const bool isSel = (n == selected);
            g.setColour (colour.withAlpha (isSel ? 0.85f : 0.55f));
            g.strokePath (band, juce::PathStrokeType (isSel ? 1.5f : 1.2f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }
    }

    // Overall EQ curve
    juce::Path totalFill (total);
    totalFill.lineTo (area.getRight(), zeroY);
    totalFill.lineTo (area.getX(), zeroY);
    totalFill.closeSubPath();
    g.setColour (colours::curve.withAlpha (0.072f));   // 20% stronger than 2.0 (0.06), still see-through
    g.fillPath (totalFill);

    g.setColour (colours::curve.withAlpha (eqBypassed ? 0.3f : 1.0f));
    g.strokePath (total, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (eqBypassed)
    {
        g.setColour (colours::text.withAlpha (0.85f));
        g.setFont (uiFont (13.0f, true));
        g.drawText ("EQ OFF", area.reduced (12.0f, 8.0f), juce::Justification::topLeft);
    }
}

void EqGraph::drawNodes (juce::Graphics& g)
{
    // Draw the selected node last so it sits on top
    std::array<int, numNodes> order {};
    for (int i = 0; i < numNodes; ++i)
        order[(size_t) i] = i;
    if (selected >= 0)
        std::swap (order[(size_t) selected], order[(size_t) numNodes - 1]);

    for (int n : order)
    {
        if (! proc.isNodeUsed (n))
            continue;   // 73 / PT: hidden while the classic EQ doesn't have this band
        const auto& s = settings[(size_t) n];
        const auto pos = nodePosition (n);
        const auto colour = nodeColour (n);
        const bool active = (n == hovered || n == dragging || n == selected);
        const float r = active ? nodeRadius + 1.5f : nodeRadius;
        const auto circle = juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (pos);

        if (n == selected)
        {
            g.setColour (colours::curve.withAlpha (0.85f));
            g.drawEllipse (circle.expanded (3.0f), 1.5f);
        }

        if (s.enabled)
        {
            g.setColour (colour);
            g.fillEllipse (circle);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.drawEllipse (circle, 1.0f);
            g.setColour (juce::Colours::black.withAlpha (0.85f));
        }
        else
        {
            g.setColour (colours::panel);
            g.fillEllipse (circle);
            g.setColour (colour.withAlpha (0.6f));
            g.drawEllipse (circle, 1.5f);
        }

        g.setFont (uiFont (isCutNode (n) ? 8.5f : 10.5f, true));
        g.drawText (nodeShortName (n), circle, juce::Justification::centred);
    }
}

void EqGraph::drawReadout (juce::Graphics& g, int node, juce::Rectangle<float> area)
{
    const auto& s = settings[(size_t) node];

    const juce::String shape = s.shelf ? (node == lowShelfNode ? " - low shelf" : " - high shelf") : "";
    juce::String text = nodeName (node) + shape + (s.enabled ? "" : " (off)") + "\n" + formatFreq ((float) s.freq);
    if (isCutNode (node))
        text << "   " << slopeDbPerOct (s.slopeIndex) << " dB/oct";
    else
        text << "   " << formatGain ((float) s.gainDb);

    const int impactPercent = juce::roundToInt ((proc.getImpact() - 1.0) * 100.0);
    if (! isCutNode (node) && impactPercent != 0)
        text << " (impact " << (impactPercent > 0 ? "+" : "") << juce::String (impactPercent) << "%)";
    text << "   Q " << juce::String (s.q, 2);

    const auto pos = nodePosition (node);
    const float w = 168.0f, h = 36.0f;
    auto box = juce::Rectangle<float> (w, h).withPosition (pos.x + 14.0f, pos.y - h - 10.0f);
    if (box.getRight() > area.getRight()) box.setX (pos.x - w - 14.0f);
    if (box.getY() < area.getY())         box.setY (pos.y + 14.0f);

    g.setColour (colours::background.withAlpha (0.92f));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (nodeColour (node).withAlpha (0.8f));
    g.drawRoundedRectangle (box, 5.0f, 1.0f);

    g.setColour (colours::text);
    g.setFont (uiFont (11.5f));
    g.drawFittedText (text, box.reduced (8.0f, 3.0f).toNearestInt(), juce::Justification::centredLeft, 2);
}
