// GAB-1 COMP - displays: transfer curve, gain reduction history, meters

#include "Displays.h"

namespace gabcomp
{

namespace
{
    void fillPanel (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (r, 7.0f);
    }

    void drawCaption (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text)
    {
        g.setColour (colours::textDim);
        g.setFont (uiFont (10.5f, true));
        g.drawText (text, r, juce::Justification::centredLeft);
    }
}

//==============================================================================
void TransferGraph::setLive (float detectorDb, float grDb, bool active)
{
    liveLevel = detectorDb;
    liveGr = grDb;
    live = active;
    repaint();
}

void TransferGraph::paint (juce::Graphics& g)
{
    using namespace juce;

    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    fillPanel (g, bounds);
    drawCaption (g, bounds.reduced (10.0f, 6.0f).withHeight (14.0f), "TRANSFER");

    // Square plot area, with room for scale numbers on the left and below
    auto area = bounds.reduced (10.0f).withTrimmedTop (16.0f).withTrimmedLeft (22.0f).withTrimmedBottom (14.0f);
    const float side = jmin (area.getWidth(), area.getHeight());
    const auto plot = area.withSizeKeepingCentre (side, side);

    constexpr float lo = levelFloorDb, hi = 0.0f;
    auto xOf = [&] (double db) { return plot.getX() + (float) ((db - lo) / (hi - lo)) * plot.getWidth(); };
    auto yOf = [&] (double db) { return plot.getBottom() - (float) ((db - lo) / (hi - lo)) * plot.getHeight(); };

    const double thr = proc.apvts.getRawParameterValue (thresholdId)->load();
    const double rat = proc.apvts.getRawParameterValue (ratioId)->load();
    const double kn  = proc.apvts.getRawParameterValue (kneeId)->load();
    const bool on = ! proc.isCompBypassed();

    g.setColour (colours::background.withAlpha (0.55f));
    g.fillRect (plot);

    // Grid every 12 dB
    g.setFont (uiFont (9.5f));
    for (int db = -48; db <= 0; db += 12)
    {
        g.setColour (db == 0 ? colours::gridStrong : colours::grid);
        g.drawHorizontalLine (roundToInt (yOf (db)), plot.getX(), plot.getRight());
        g.drawVerticalLine (roundToInt (xOf (db)), plot.getY(), plot.getBottom());

        g.setColour (colours::textDim);
        g.drawText (String (db), Rectangle<float> (22.0f, 12.0f).withCentre ({ plot.getX() - 13.0f, yOf (db) }),
                    Justification::centred);
        g.drawText (String (db), Rectangle<float> (26.0f, 12.0f).withCentre ({ xOf (db), plot.getBottom() + 8.0f }),
                    Justification::centred);
    }

    // 1:1 line for reference
    {
        Path unity;
        unity.startNewSubPath (xOf (lo), yOf (lo));
        unity.lineTo (xOf (hi), yOf (hi));
        const float dashes[] = { 3.0f, 4.0f };
        Path dashed;
        PathStrokeType (1.0f).createDashedStroke (dashed, unity, dashes, 2);
        g.setColour (colours::gridStrong.brighter (0.2f));
        g.fillPath (dashed);
    }

    // Knee zone and threshold
    if (kn > 0.05)
    {
        const float x0 = xOf (jmax ((double) lo, thr - kn * 0.5)), x1 = xOf (jmin ((double) hi, thr + kn * 0.5));
        g.setColour (accent::knee.withAlpha (0.09f));
        g.fillRect (Rectangle<float> (x0, plot.getY(), x1 - x0, plot.getHeight()));
    }
    g.setColour (accent::threshold.withAlpha (0.55f));
    g.drawVerticalLine (roundToInt (xOf (thr)), plot.getY(), plot.getBottom());

    // The curve
    Path curve;
    const int steps = jmax (60, roundToInt (plot.getWidth()));
    for (int i = 0; i <= steps; ++i)
    {
        const double in = lo + (hi - lo) * i / steps;
        const auto pt = Point<float> (xOf (in), yOf (staticOutputDb (in, thr, rat, kn)));
        if (i == 0) curve.startNewSubPath (pt); else curve.lineTo (pt);
    }
    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());
    g.setColour (on ? colours::curve : colours::textDim);
    g.strokePath (curve, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));

    // Live dot: where the signal is now (x) and where it ends up after the
    // gain reduction actually applied (y)
    if (live && on && liveLevel > lo)
    {
        const auto dot = Point<float> (xOf (liveLevel), yOf (liveLevel - liveGr));
        const auto c = liveGr > 0.1f ? accent::reduction : colours::curve;
        g.setColour (c.withAlpha (0.25f));
        g.fillEllipse (Rectangle<float> (16.0f, 16.0f).withCentre (dot));
        g.setColour (c);
        g.fillEllipse (Rectangle<float> (8.0f, 8.0f).withCentre (dot));
    }
    g.restoreState();

    g.setColour (colours::gridStrong);
    g.drawRect (plot, 1.0f);
}

//==============================================================================
GrHistory::GrHistory()
    : gr ((size_t) numPoints, 0.0f), input ((size_t) numPoints, -100.0f)
{
}

void GrHistory::push (float grDb, float inputDb)
{
    gr[(size_t) writePos] = grDb;
    input[(size_t) writePos] = inputDb;
    writePos = (writePos + 1) % numPoints;
    repaint();
}

void GrHistory::paint (juce::Graphics& g)
{
    using namespace juce;

    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    fillPanel (g, bounds);
    drawCaption (g, bounds.reduced (10.0f, 6.0f).withHeight (14.0f), "GAIN REDUCTION");

    const auto plot = bounds.reduced (10.0f).withTrimmedTop (16.0f).withTrimmedRight (24.0f);
    g.setColour (colours::background.withAlpha (0.55f));
    g.fillRect (plot);

    auto yOfGr = [&] (float db) { return plot.getY() + grToProportion (db) * plot.getHeight(); };
    auto xOf = [&] (int i) { return plot.getX() + plot.getWidth() * (float) i / (float) (numPoints - 1); };

    // Input level, faint, from the bottom (so you can see what triggers the compressor)
    {
        Path p;
        p.startNewSubPath (plot.getX(), plot.getBottom());
        for (int i = 0; i < numPoints; ++i)
        {
            const float v = input[(size_t) ((writePos + i) % numPoints)];
            p.lineTo (xOf (i), plot.getBottom() - levelToProportion (v) * plot.getHeight() * 0.85f);
        }
        p.lineTo (plot.getRight(), plot.getBottom());
        p.closeSubPath();
        g.setColour (colours::textDim.withAlpha (0.13f));
        g.fillPath (p);
    }

    // Scale lines
    g.setFont (uiFont (9.5f));
    for (float db : { 1.0f, 3.0f, 6.0f, 10.0f, 20.0f })
    {
        const float y = yOfGr (db);
        g.setColour (colours::grid);
        g.drawHorizontalLine (roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (colours::textDim);
        g.drawText (String (roundToInt (db)), Rectangle<float> (22.0f, 12.0f).withCentre ({ plot.getRight() + 13.0f, y }),
                    Justification::centred);
    }

    // Gain reduction, hanging from the top
    Path fill, line;
    fill.startNewSubPath (plot.getX(), plot.getY());
    for (int i = 0; i < numPoints; ++i)
    {
        const auto pt = Point<float> (xOf (i), yOfGr (gr[(size_t) ((writePos + i) % numPoints)]));
        fill.lineTo (pt);
        if (i == 0) line.startNewSubPath (pt); else line.lineTo (pt);
    }
    fill.lineTo (plot.getRight(), plot.getY());
    fill.closeSubPath();

    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());
    g.setGradientFill (ColourGradient (accent::reduction.withAlpha (0.32f), 0.0f, plot.getY(),
                                       accent::reduction.withAlpha (0.10f), 0.0f, plot.getBottom(), false));
    g.fillPath (fill);
    g.setColour (accent::reduction);
    g.strokePath (line, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    g.restoreState();

    g.setColour (colours::gridStrong);
    g.drawRect (plot, 1.0f);
}

//==============================================================================
Meter::Meter (Kind k, juce::String captionText, juce::Colour c)
    : kind (k), caption (std::move (captionText)), colour (c)
{
    const float rest = kind == Kind::reduction ? 0.0f : -100.0f;
    displayed = peakHold = readout = readoutPeak = rest;
}

void Meter::update (float raw, double dt)
{
    // Bar: follows rises almost at once, falls back smoothly (about 300 ms)
    const float riseCoeff = (float) std::exp (-dt / 0.012);
    const float fallCoeff = (float) std::exp (-dt / 0.300);

    if (kind == Kind::reduction)
    {
        raw = juce::jmax (0.0f, raw);
        displayed = raw + (raw > displayed ? riseCoeff : fallCoeff) * (displayed - raw);
    }
    else
    {
        // Level meters fall in dB at a steady rate (about 20 dB per second)
        raw = juce::jmax (-100.0f, raw);
        displayed = raw > displayed ? raw + riseCoeff * (displayed - raw)
                                    : juce::jmax (raw, displayed - (float) (dt * 20.0));
    }

    // Peak-hold line: holds 1.5 s, then drifts back
    peakAge += dt;
    if (displayed >= peakHold || peakAge > 1.5)
    {
        if (displayed >= peakHold)
        {
            peakHold = displayed;
            peakAge = 0.0;
        }
        else
        {
            peakHold = kind == Kind::reduction ? juce::jmax (displayed, peakHold - (float) (dt * 12.0))
                                               : juce::jmax (displayed, peakHold - (float) (dt * 25.0));
        }
    }

    // Number: the highest value over each quarter second, so it's steady enough to read
    readoutPeak = juce::jmax (readoutPeak, displayed);
    readoutAge += dt;
    if (readoutAge >= 0.25)
    {
        readout = readoutPeak;
        readoutPeak = kind == Kind::reduction ? 0.0f : -100.0f;
        readoutAge = 0.0;
    }

    repaint();
}

void Meter::paint (juce::Graphics& g)
{
    using namespace juce;

    const bool isGr = kind == Kind::reduction;
    auto area = getLocalBounds().toFloat();

    g.setColour (colours::textDim);
    g.setFont (uiFont (10.5f, true));
    g.drawText (caption, area.removeFromTop (16.0f), Justification::centred);

    // Number at the bottom
    auto numberArea = area.removeFromBottom (isGr ? 24.0f : 18.0f);
    String number;
    if (isGr)
        number = readout < 0.05f ? "0.0" : "-" + String (readout, 1);
    else
        number = readout <= -99.0f ? "-inf" : String (readout, 1);
    g.setColour (isGr && readout >= 0.05f ? colour : colours::text);
    g.setFont (uiFont (isGr ? 17.0f : 12.0f, true));
    g.drawText (number, numberArea, Justification::centred);

    area.removeFromBottom (4.0f);
    const float barWidth = isGr ? jmin (34.0f, area.getWidth() - 24.0f) : jmin (14.0f, area.getWidth() - 4.0f);
    const auto bar = (isGr ? area.withTrimmedLeft (22.0f) : area).withSizeKeepingCentre (barWidth, area.getHeight());

    g.setColour (colours::background);
    g.fillRoundedRectangle (bar, 3.0f);

    if (isGr)
    {
        // Scale numbers on the left
        g.setFont (uiFont (9.5f));
        for (float db : { 1.0f, 2.0f, 3.0f, 6.0f, 10.0f, 15.0f, 20.0f })
        {
            const float y = bar.getY() + grToProportion (db) * bar.getHeight();
            g.setColour (colours::grid);
            g.drawHorizontalLine (roundToInt (y), bar.getX(), bar.getRight());
            g.setColour (colours::textDim);
            g.drawText (String (roundToInt (db)), Rectangle<float> (20.0f, 12.0f).withCentre ({ bar.getX() - 12.0f, y }),
                        Justification::centred);
        }

        const float h = grToProportion (displayed) * bar.getHeight();
        if (h > 0.5f)
        {
            const auto fill = bar.withHeight (h);
            g.setGradientFill (ColourGradient (colour.brighter (0.15f), 0.0f, bar.getY(),
                                               colour.darker (0.2f), 0.0f, bar.getBottom(), false));
            g.fillRoundedRectangle (fill, 3.0f);
        }

        if (peakHold > 0.1f)
        {
            const float y = bar.getY() + grToProportion (peakHold) * bar.getHeight();
            g.setColour (colours::curve.withAlpha (0.9f));
            g.fillRect (Rectangle<float> (bar.getX(), y - 1.0f, bar.getWidth(), 2.0f));
        }
    }
    else
    {
        const float h = levelToProportion (displayed) * bar.getHeight();
        if (h > 0.5f)
        {
            const auto fill = bar.withTrimmedTop (bar.getHeight() - h);
            const auto c = displayed > -0.1f ? Colour (0xffff6b6b) : displayed > -6.0f ? Colour (0xffffd43b) : colour;
            g.setGradientFill (ColourGradient (c, 0.0f, bar.getY(), colour.darker (0.35f), 0.0f, bar.getBottom(), false));
            g.fillRoundedRectangle (fill, 3.0f);
        }

        if (peakHold > levelFloorDb)
        {
            const float y = bar.getBottom() - levelToProportion (peakHold) * bar.getHeight();
            g.setColour (colours::curve.withAlpha (0.8f));
            g.fillRect (Rectangle<float> (bar.getX(), y - 1.0f, bar.getWidth(), 1.5f));
        }

        for (float db : { -6.0f, -12.0f, -24.0f, -36.0f, -48.0f })
        {
            g.setColour (colours::panel.withAlpha (0.8f));
            g.drawHorizontalLine (roundToInt (bar.getBottom() - levelToProportion (db) * bar.getHeight()),
                                  bar.getX(), bar.getRight());
        }
    }

    g.setColour (Colours::black.withAlpha (0.45f));
    g.drawRoundedRectangle (bar, 3.0f, 1.0f);
}

} // namespace gabcomp
