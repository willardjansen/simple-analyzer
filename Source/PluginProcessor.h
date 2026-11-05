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

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

//==============================================================================
/** What one instance's window shows. Message thread only; saved with the project. */
struct ViewSettings
{
    juce::Array<juce::Uuid> selected;   // display order
    juce::Uuid pairA, pairB;            // the phase pair; null = first two selected
    int speed = 1;                      // MultiAnalysis::Speed
};

//==============================================================================
/**
    Every instance is the same plugin. It passes audio through untouched (no latency) and
    publishes it to a Tap; its window can show any instance's tap, its own included. Put
    one on each track you want to compare and one on the mix bus to look from.
*/
class SimpleAnalyzerAudioProcessor final : public juce::AudioProcessor
{
public:
    SimpleAnalyzerAudioProcessor();
    ~SimpleAnalyzerAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout&) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override   { return true; }

    const juce::String getName() const override   { return JucePlugin_Name; }

    bool acceptsMidi() const override   { return false; }
    bool producesMidi() const override  { return false; }
    bool isMidiEffect() const override  { return false; }
    double getTailLengthSeconds() const override   { return 0.0; }

    int getNumPrograms() override   { return 1; }
    int getCurrentProgram() override   { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override   { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void updateTrackProperties (const TrackProperties&) override;

    //==============================================================================
    Tap& getTap() noexcept                 { return *tap; }
    TapRegistry& getRegistry() noexcept    { return *registry; }

    ViewSettings view;

private:
    juce::SharedResourcePointer<TapRegistry> registry;
    std::shared_ptr<Tap> tap;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SimpleAnalyzerAudioProcessor)
};
