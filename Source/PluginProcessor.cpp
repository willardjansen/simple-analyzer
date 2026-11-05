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

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
SimpleAnalyzerAudioProcessor::SimpleAnalyzerAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      tap (std::make_shared<Tap>())
{
    registry->add (tap);
}

SimpleAnalyzerAudioProcessor::~SimpleAnalyzerAudioProcessor()
{
    registry->remove (tap.get());
}

bool SimpleAnalyzerAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void SimpleAnalyzerAudioProcessor::prepareToPlay (double sampleRate, int)
{
    tap->prepare (sampleRate);
}

void SimpleAnalyzerAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // The output is the input: this plugin only listens.
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    std::optional<int64_t> timeline;

    if (auto* head = getPlayHead())
    {
        if (const auto pos = head->getPosition())
        {
            if (pos->getIsPlaying())
                if (const auto samples = pos->getTimeInSamples())
                    timeline = (int64_t) *samples;
        }
    }

    tap->write (buffer.getArrayOfReadPointers(), getTotalNumInputChannels(), buffer.getNumSamples(), timeline);
}

//==============================================================================
void SimpleAnalyzerAudioProcessor::updateTrackProperties (const TrackProperties& properties)
{
    tap->setHostName (properties.name.value_or (juce::String()));
}

void SimpleAnalyzerAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree state ("SimpleAnalyzer");
    state.setProperty ("version", 1, nullptr);
    state.setProperty ("id", tap->getId().toString(), nullptr);
    state.setProperty ("name", tap->getNameOverride(), nullptr);
    state.setProperty ("colour", tap->getColourIndex(), nullptr);
    state.setProperty ("speed", view.speed, nullptr);
    state.setProperty ("pairA", view.pairA.isNull() ? juce::String() : view.pairA.toString(), nullptr);
    state.setProperty ("pairB", view.pairB.isNull() ? juce::String() : view.pairB.toString(), nullptr);

    juce::ValueTree selected ("Selected");
    for (auto& id : view.selected)
    {
        juce::ValueTree item ("Track");
        item.setProperty ("id", id.toString(), nullptr);
        selected.appendChild (item, nullptr);
    }
    state.appendChild (selected, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void SimpleAnalyzerAudioProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr)
        return;

    const auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType ("SimpleAnalyzer"))
        return;

    auto uuid = [] (const juce::var& v)
    {
        const auto s = v.toString();
        return s.isEmpty() ? juce::Uuid::null() : juce::Uuid (s);
    };

    const auto wanted = uuid (state["id"]);
    if (! wanted.isNull())
        registry->claimId (*tap, wanted);

    tap->setNameOverride (state["name"].toString());
    if (state.hasProperty ("colour"))
        tap->setColourIndex ((int) state["colour"]);

    view.speed = juce::jlimit (0, 2, (int) state.getProperty ("speed", 1));
    view.pairA = uuid (state["pairA"]);
    view.pairB = uuid (state["pairB"]);

    view.selected.clear();
    for (const auto& item : state.getChildWithName ("Selected"))
    {
        const auto id = uuid (item["id"]);
        if (! id.isNull() && view.selected.size() < 8)
            view.selected.addIfNotAlreadyThere (id);
    }
}

//==============================================================================
juce::AudioProcessorEditor* SimpleAnalyzerAudioProcessor::createEditor()
{
    return new SimpleAnalyzerAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SimpleAnalyzerAudioProcessor();
}
