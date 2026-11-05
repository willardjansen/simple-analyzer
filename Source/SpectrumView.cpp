/*
    Simple Analyzer -- overlay the spectra of several tracks and see where they collide.
    Copyright (C) 2026 Willard Jansen

    This program is free software: you can redistribute it and/or modify it under the
    terms of the GNU Affero General Public License as published by the Free Software
    Foundation, either version 3 of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
    PARTICULAR PURPOSE. See the GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License along with
    this program. If not, see <https://www.gnu.org/licenses/>.
*/

#include "SpectrumView.h"

#include <cmath>

namespace
{
const juce::Colour plotBackground { 0xff15181b };
const juce::Colour gridColour     { 0xff2c3238 };
const juce::Colour labelColour    { 0xff7d8791 };
const juce::Colour maskColour     { 0xffe8b04a };
const juce::Colour cancelColour   { 0xffff4d5e };
const juce::Colour boostColour    { 0xff63d297 };

constexpr int labelGutter = 30;   // left, for dB labels
constexpr int axisGutter = 16;    // bottom, for Hz labels

juce::String hzLabel (float hz)
{
    if (hz >= 1000.0f)
        return juce::String (hz / 1000.0f, hz >= 10000.0f || std::fmod (hz, 1000.0f) == 0.0f ? 0 : 1) + "k";
    return juce::String (juce::roundToInt (hz));
}

juce::String signedDb (float db, int decimals = 1)
{
    return (db > 0.0f ? "+" : "") + juce::String (db, decimals) + " dB";
}
} // namespace

//==============================================================================
float FrequencyAxis::toX (float hz, float width) noexcept
{
    return width * std::log2 (hz / lowHz) / std::log2 (highHz() / lowHz);
}

float FrequencyAxis::toHz (float x, float width) noexcept
{
    return lowHz * std::pow (highHz() / lowHz, x / width);
}

void FrequencyAxis::drawGrid (juce::Graphics& g, juce::Rectangle<float> plot, bool labels)
{
    static const float lines[] = { 20, 30, 40, 50, 60, 80, 100, 200, 300, 400, 500, 600, 800,
                                   1000, 2000, 3000, 4000, 5000, 6000, 8000, 10000, 20000 };
    static const float labelled[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };

    for (float hz : lines)
    {
        const float x = plot.getX() + toX (hz, plot.getWidth());
        const bool major = hz == 100.0f || hz == 1000.0f || hz == 10000.0f;
        g.setColour (major ? gridColour.brighter (0.25f) : gridColour);
        g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
    }

    if (! labels)
        return;

    g.setColour (labelColour);
    g.setFont (juce::FontOptions (11.0f));

    for (float hz : labelled)
    {
        const float x = plot.getX() + toX (hz, plot.getWidth());
        g.drawText (hzLabel (hz), juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 1.0f, 40.0f, (float) axisGutter - 2.0f),
                    hz <= 20.0f ? juce::Justification::centredLeft : juce::Justification::centred);
    }
}

//==============================================================================
SpectrumView::SpectrumView (const MultiAnalysis& a)
    : analysis (a)
{
}

juce::Rectangle<float> SpectrumView::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft ((float) labelGutter).withTrimmedBottom ((float) axisGutter).withTrimmedRight (6.0f).withTrimmedTop (6.0f);
}

float SpectrumView::toY (float db, juce::Rectangle<float> plot) const noexcept
{
    const float t = (topDb - db) / (topDb - bottomDb);
    return plot.getY() + plot.getHeight() * juce::jlimit (0.0f, 1.05f, t);
}

void SpectrumView::paint (juce::Graphics& g)
{
    const auto plot = plotArea();

    g.setColour (plotBackground);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

    // Masking, behind everything.
    const auto& traces = analysis.getTraces();
    if (showMasking && traces.size() >= 2)
    {
        const auto& mask = analysis.getMasking();

        for (int b = 0; b < MultiAnalysis::numBands; ++b)
        {
            const float m = mask[(size_t) b];
            if (m < 0.02f)
                continue;

            const float x0 = std::round (plot.getX() + FrequencyAxis::toX (MultiAnalysis::bandLowHz (b), plot.getWidth()));   // whole pixels: no overlap, no stripes
            const float x1 = std::round (plot.getX() + FrequencyAxis::toX (MultiAnalysis::bandLowHz (b + 1), plot.getWidth()));   // whole pixels: no overlap, no stripes

            g.setColour (maskColour.withAlpha (0.22f * m));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x0, plot.getY(), x1, plot.getBottom()));
            g.setColour (maskColour.withAlpha (0.85f * m));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x0, plot.getBottom() - 4.0f, x1, plot.getBottom()));
        }
    }

    // Grid.
    FrequencyAxis::drawGrid (g, plot, true);

    g.setFont (juce::FontOptions (11.0f));
    for (float db = topDb; db >= bottomDb; db -= 12.0f)
    {
        const float y = toY (db, plot);
        g.setColour (gridColour);
        g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (labelColour);
        g.drawText (juce::String (juce::roundToInt (db)), juce::Rectangle<float> (0.0f, y - 7.0f, (float) labelGutter - 4.0f, 14.0f),
                    juce::Justification::centredRight);
    }

    // Traces, last first so track 1 is on top.
    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());

    for (int i = (int) traces.size() - 1; i >= 0; --i)
    {
        const auto& t = traces[(size_t) i];

        juce::Path line;
        for (int b = 0; b < MultiAnalysis::numBands; ++b)
        {
            const float x = plot.getX() + FrequencyAxis::toX (MultiAnalysis::bandCentreHz (b), plot.getWidth());
            const float y = toY (t.db[(size_t) b], plot);

            if (b == 0)
                line.startNewSubPath (x, y);
            else
                line.lineTo (x, y);
        }

        juce::Path fill (line);
        fill.lineTo (plot.getRight(), plot.getBottom() + 2.0f);
        fill.lineTo (plot.getX(), plot.getBottom() + 2.0f);
        fill.closeSubPath();

        const float alpha = t.live ? 1.0f : 0.45f;
        g.setColour (t.colour.withAlpha (0.07f * alpha));
        g.fillPath (fill);
        g.setColour (t.colour.withAlpha (alpha));
        g.strokePath (line, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.restoreState();

    if (traces.empty())
    {
        g.setColour (labelColour);
        g.setFont (juce::FontOptions (15.0f));
        g.drawFittedText ("Pick tracks on the left to overlay them.", plot.toNearestInt(), juce::Justification::centred, 2);
    }

    // Hover readout.
    if (hoverX >= plot.getX() && hoverX <= plot.getRight() && ! traces.empty())
    {
        const float hz = FrequencyAxis::toHz (hoverX - plot.getX(), plot.getWidth());
        const int band = juce::jlimit (0, MultiAnalysis::numBands - 1,
                                       (int) std::floor (std::log2 (hz / MultiAnalysis::minHz) * MultiAnalysis::bandsPerOctave));

        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawVerticalLine (juce::roundToInt (hoverX), plot.getY(), plot.getBottom());

        const int rows = (int) traces.size() + 1 + (showMasking && traces.size() >= 2 ? 1 : 0);
        const float w = 170.0f, h = 8.0f + 16.0f * (float) rows;
        auto box = juce::Rectangle<float> (hoverX + 10.0f, plot.getY() + 8.0f, w, h);
        if (box.getRight() > plot.getRight())
            box.setX (hoverX - 10.0f - w);

        g.setColour (juce::Colour (0xee1e2226));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (gridColour.brighter (0.4f));
        g.drawRoundedRectangle (box, 4.0f, 1.0f);

        auto text = box.reduced (8.0f, 4.0f);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.setColour (juce::Colours::white);
        g.drawText (hzLabel (hz) + " Hz", text.removeFromTop (16.0f), juce::Justification::centredLeft);

        g.setFont (juce::FontOptions (12.0f));
        for (const auto& t : traces)
        {
            auto row = text.removeFromTop (16.0f);
            g.setColour (t.colour);
            g.drawText (t.name, row.withTrimmedRight (56.0f), juce::Justification::centredLeft);
            const float db = t.db[(size_t) band];
            g.drawText (db <= MultiAnalysis::floorDb + 1.0f ? juce::String ("-inf") : juce::String (db, 1),
                        row, juce::Justification::centredRight);
        }

        if (showMasking && traces.size() >= 2)
        {
            auto row = text.removeFromTop (16.0f);
            g.setColour (maskColour);
            g.drawText ("Overlap", row, juce::Justification::centredLeft);
            g.drawText (juce::String (juce::roundToInt (analysis.getMasking()[(size_t) band] * 100.0f)) + "%",
                        row, juce::Justification::centredRight);
        }
    }
}

void SpectrumView::mouseMove (const juce::MouseEvent& e)
{
    hoverX = (float) e.x;
    repaint();
}

void SpectrumView::mouseExit (const juce::MouseEvent&)
{
    hoverX = -1.0f;
    repaint();
}

//==============================================================================
PhaseView::PhaseView (const MultiAnalysis& a)
    : analysis (a)
{
}

juce::Rectangle<float> PhaseView::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft ((float) labelGutter).withTrimmedTop (24.0f).withTrimmedRight (6.0f).withTrimmedBottom (6.0f);
}

void PhaseView::paint (juce::Graphics& g)
{
    const auto plot = plotArea();
    const auto& pair = analysis.getPair();
    const auto& traces = analysis.getTraces();

    g.setColour (plotBackground);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

    auto toY = [&] (float db)
    {
        const float t = (topDb - juce::jlimit (bottomDb, topDb, db)) / (topDb - bottomDb);
        return plot.getY() + plot.getHeight() * t;
    };

    FrequencyAxis::drawGrid (g, plot, false);

    g.setFont (juce::FontOptions (11.0f));
    for (float db : { 6.0f, 0.0f, -6.0f, -12.0f, -18.0f })
    {
        const float y = toY (db);
        g.setColour (db == 0.0f ? labelColour : gridColour);
        g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
        g.setColour (labelColour);
        g.drawText ((db > 0 ? "+" : "") + juce::String (juce::roundToInt (db)),
                    juce::Rectangle<float> (0.0f, y - 7.0f, (float) labelGutter - 4.0f, 14.0f), juce::Justification::centredRight);
    }

    // Title: "Phase  A + B".
    auto header = getLocalBounds().toFloat().withHeight (24.0f).withTrimmedLeft (10.0f).withTrimmedRight (10.0f);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.setColour (juce::Colours::white);
    g.drawText ("Phase", header.removeFromLeft (52.0f), juce::Justification::centredLeft);

    const bool havePair = pair.a >= 0 && pair.b >= 0 && (size_t) pair.a < traces.size() && (size_t) pair.b < traces.size();

    if (havePair)
    {
        const auto& ta = traces[(size_t) pair.a];
        const auto& tb = traces[(size_t) pair.b];
        g.setFont (juce::FontOptions (13.0f));

        auto put = [&] (const juce::String& s, juce::Colour c)
        {
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), s) + 6.0f;
            g.setColour (c);
            g.drawText (s, header.removeFromLeft (w), juce::Justification::centredLeft);
        };

        put (ta.name, ta.colour);
        put ("+", labelColour);
        put (tb.name, tb.colour);
    }

    if (! pair.valid)
    {
        g.setColour (labelColour);
        g.setFont (juce::FontOptions (13.0f));

        juce::String why;
        if (traces.size() < 2)
            why = "Show two tracks to compare their phase.";
        else if (! havePair)
            why = "Pick a pair (A and B) to compare.";
        else if (! analysis.isAligned())
            why = "Start playback: phase needs the tracks lined up on the timeline.";
        else
            why = "Waiting for audio on both tracks.";

        g.drawFittedText (why, plot.toNearestInt(), juce::Justification::centred, 2);
        return;
    }

    // Bars from 0 dB: red where the sum loses level (cancellation), green where it gains.
    const float zero = toY (0.0f);

    for (int b = 0; b < MultiAnalysis::numBands; ++b)
    {
        const float w = pair.weight[(size_t) b];
        if (w < 0.03f)
            continue;

        const float gain = pair.sumGainDb[(size_t) b];
        const float x0 = std::round (plot.getX() + FrequencyAxis::toX (MultiAnalysis::bandLowHz (b), plot.getWidth()));   // whole pixels: no overlap, no stripes
        const float x1 = std::round (plot.getX() + FrequencyAxis::toX (MultiAnalysis::bandLowHz (b + 1), plot.getWidth()));   // whole pixels: no overlap, no stripes
        const float y = toY (gain);

        g.setColour ((gain < 0.0f ? cancelColour : boostColour).withAlpha (0.2f + 0.8f * w));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x0, std::min (y, zero), x1, std::max (y, zero) + 0.5f));
    }

    // Summary on the right of the header.
    juce::String summary;
    if (pair.lowValid)
    {
        summary << "Low end " << signedDb (pair.lowDb);
        if (pair.lowFlippedDb > pair.lowDb + 1.0f)
            summary << "  (flip B: " << signedDb (pair.lowFlippedDb) << ")";
        summary << "   ";
    }
    if (pair.fullValid)
        summary << "Overall " << signedDb (pair.fullDb) << "   Corr " << juce::String (pair.correlation, 2);

    g.setFont (juce::FontOptions (12.0f));
    g.setColour (pair.lowValid && pair.lowDb < -1.5f ? cancelColour : labelColour);
    g.drawText (summary, header, juce::Justification::centredRight);
}
