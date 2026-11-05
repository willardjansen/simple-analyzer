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

#include "TrackList.h"

#include <algorithm>
#include <cmath>

TrackList::TrackList()
{
    setRepaintsOnMouseActivity (false);
}

void TrackList::setTaps (std::vector<std::shared_ptr<Tap>> newTaps, const Tap* ownTap)
{
    taps = std::move (newTaps);
    own = ownTap;
    setSize (getWidth(), std::max (getContentHeight(), 1));
    repaint();
}

void TrackList::setSelected (const juce::Array<juce::Uuid>& ids)
{
    selected = ids;
    repaint();
}

juce::Rectangle<int> TrackList::swatchArea (int row) const
{
    return { 6, row * rowHeight + 6, 14, 14 };
}

void TrackList::paint (juce::Graphics& g)
{
    const auto textDim = juce::Colour (0xff9aa4ad);

    if (taps.empty())
    {
        g.setColour (textDim);
        g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText ("No instances yet.\nPut Simple Analyzer on the tracks you want to compare.",
                          getLocalBounds().reduced (8), juce::Justification::centredTop, 4);
        return;
    }

    for (int row = 0; row < (int) taps.size(); ++row)
    {
        auto& tap = *taps[(size_t) row];
        const auto r = juce::Rectangle<int> (0, row * rowHeight, getWidth(), rowHeight);
        const auto id = tap.getId();
        const bool on = selected.contains (id);
        const int order = selected.indexOf (id);
        const auto colour = Tap::colourFor (tap.getColourIndex());

        if (on)
        {
            g.setColour (colour.withAlpha (0.12f));
            g.fillRect (r.reduced (2, 1));
        }

        // Swatch: filled when shown, outlined when not.
        const auto sw = swatchArea (row).toFloat();
        g.setColour (colour);
        if (on)
            g.fillRoundedRectangle (sw, 3.0f);
        else
            g.drawRoundedRectangle (sw.reduced (0.5f), 3.0f, 1.5f);

        if (on && order >= 0)
        {
            g.setColour (juce::Colours::black);
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (juce::String (order + 1), sw.toNearestInt(), juce::Justification::centred);
        }

        // Name.
        const auto meterArea = juce::Rectangle<int> (r.getRight() - 44, r.getCentreY() - 3, 36, 6);
        auto nameArea = r.withLeft (28).withRight (meterArea.getX() - 6);

        g.setColour (on ? juce::Colours::white : textDim);
        g.setFont (juce::FontOptions (13.0f, &tap == own ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (tap.getDisplayName() + (&tap == own ? "  (this)" : ""),
                          nameArea, juce::Justification::centredLeft, 1, 0.9f);

        // Meter: -60..0 dB.
        g.setColour (juce::Colour (0xff3a424a));
        g.fillRect (meterArea);

        const float peak = tap.getMeter();
        if (peak > 0.0f)
        {
            const float db = 20.0f * std::log10 (peak);
            const float fill = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            g.setColour (db > -0.5f ? juce::Colour (0xffff5252) : colour.withAlpha (on ? 1.0f : 0.5f));
            g.fillRect (meterArea.withWidth (juce::roundToInt ((float) meterArea.getWidth() * fill)));
        }
    }
}

void TrackList::mouseUp (const juce::MouseEvent& e)
{
    const int row = e.y / rowHeight;
    if (row < 0 || row >= (int) taps.size() || e.mouseWasDraggedSinceMouseDown())
        return;

    auto& tap = *taps[(size_t) row];

    if (swatchArea (row).expanded (4).contains (e.getPosition()))
    {
        if (onColourClicked)
            onColourClicked (tap);
        return;
    }

    if (onToggle)
        onToggle (tap.getId());
}
