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
#include "PluginProcessor.h"
#include "SpectrumView.h"
#include "TrackList.h"

#include <juce_audio_utils/juce_audio_utils.h>

//==============================================================================
class SimpleAnalyzerAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                                 private juce::Timer
{
public:
    explicit SimpleAnalyzerAudioProcessorEditor (SimpleAnalyzerAudioProcessor&);
    ~SimpleAnalyzerAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** One frame: refresh the list, analyse, repaint. The timer calls it; the snapshot
        test calls it by hand. `dtSeconds` < 0 means "measure it". */
    void tick (double dtSeconds = -1.0);

    const MultiAnalysis& getAnalysis() const noexcept   { return analysis; }
    SpectrumView& getSpectrumView() noexcept           { return spectrum; }

private:
    void timerCallback() override   { tick(); }

    void refreshList();
    void refreshPairBoxes();
    void toggle (const juce::Uuid&);
    std::vector<std::shared_ptr<Tap>> liveSelection() const;

    SimpleAnalyzerAudioProcessor& processor;
    TapRegistry& registry;

    MultiAnalysis analysis;

    juce::Label nameCaption, speedCaption, status, pairCaption, aCaption, bCaption;
    juce::TextEditor nameEditor;
    juce::ComboBox speedBox, pairA, pairB;
    juce::ToggleButton maskingToggle { "Overlap" };

    juce::Viewport listViewport;
    TrackList list;
    SpectrumView spectrum { analysis };
    PhaseView phase { analysis };

    juce::Rectangle<int> listPanel;

    uint32_t seenGeneration = 0xffffffff;
    juce::StringArray pairNames;
    double lastTickMs = 0.0, noticeUntilMs = 0.0;
    int ticks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SimpleAnalyzerAudioProcessorEditor)
};
