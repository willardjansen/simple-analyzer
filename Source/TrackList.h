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

#pragma once

#include "Tap.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

//==============================================================================
/**
    Every live instance, one row each: colour swatch, tick, name, level meter. Clicking a
    row shows or hides that track; clicking the swatch steps its colour.
*/
class TrackList final : public juce::Component
{
public:
    static constexpr int rowHeight = 26;

    TrackList();

    /** Replaces the rows. `own` is the instance this window belongs to. */
    void setTaps (std::vector<std::shared_ptr<Tap>> taps, const Tap* own);
    void setSelected (const juce::Array<juce::Uuid>&);

    /** Height the rows need, for the viewport. */
    int getContentHeight() const noexcept   { return (int) taps.size() * rowHeight; }

    std::function<void (const juce::Uuid&)> onToggle;
    std::function<void (Tap&)> onColourClicked;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    juce::Rectangle<int> swatchArea (int row) const;

    std::vector<std::shared_ptr<Tap>> taps;
    const Tap* own = nullptr;
    juce::Array<juce::Uuid> selected;
};
