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

#include "MultiAnalysis.h"

#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
/** Log-frequency x axis shared by both views, so their bands line up. */
struct FrequencyAxis
{
    static constexpr float lowHz = MultiAnalysis::minHz;
    static float highHz() noexcept   { return MultiAnalysis::bandLowHz (MultiAnalysis::numBands); }

    static float toX (float hz, float width) noexcept;
    static float toHz (float x, float width) noexcept;
    static void drawGrid (juce::Graphics&, juce::Rectangle<float> plot, bool labels);
};

//==============================================================================
/** The overlaid spectra, with the masking shade behind them and a hover readout. */
class SpectrumView final : public juce::Component
{
public:
    explicit SpectrumView (const MultiAnalysis&);

    static constexpr float topDb = 0.0f;
    static constexpr float bottomDb = -90.0f;

    bool showMasking = true;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    /** For the snapshot test: put the readout at x, -1 hides it. */
    void setHoverX (float x)   { hoverX = x; repaint(); }

private:
    juce::Rectangle<float> plotArea() const;
    float toY (float db, juce::Rectangle<float> plot) const noexcept;

    const MultiAnalysis& analysis;
    float hoverX = -1.0f;
};

//==============================================================================
/** The phase lane: per-band sum gain of the chosen pair, plus the low-end summary. */
class PhaseView final : public juce::Component
{
public:
    explicit PhaseView (const MultiAnalysis&);

    static constexpr float topDb = 6.0f;
    static constexpr float bottomDb = -18.0f;

    void paint (juce::Graphics&) override;

private:
    juce::Rectangle<float> plotArea() const;

    const MultiAnalysis& analysis;
};
