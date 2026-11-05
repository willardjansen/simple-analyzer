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

#include "PluginEditor.h"

namespace
{
const juce::Colour background { 0xff1e2226 };
const juce::Colour panel      { 0xff2a3036 };
const juce::Colour accent     { 0xffe8b04a };
const juce::Colour textDim    { 0xff9aa4ad };

constexpr int editorWidth = 1040;
constexpr int editorHeight = 640;
constexpr int headerHeight = 46;
constexpr int listWidth = 250;
constexpr int phaseHeight = 170;

void styleCaption (juce::Label& l, const juce::String& text)
{
    l.setText (text, juce::dontSendNotification);
    l.setFont (juce::FontOptions (13.0f));
    l.setColour (juce::Label::textColourId, textDim);
    l.setJustificationType (juce::Justification::centredRight);
}

void styleCombo (juce::ComboBox& box)
{
    box.setColour (juce::ComboBox::backgroundColourId, panel);
    box.setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff434c56));
}
} // namespace

//==============================================================================
SimpleAnalyzerAudioProcessorEditor::SimpleAnalyzerAudioProcessorEditor (SimpleAnalyzerAudioProcessor& p)
    : AudioProcessorEditor (p),
      processor (p),
      registry (p.getRegistry())
{
    styleCaption (nameCaption, "This track");
    addAndMakeVisible (nameCaption);

    nameEditor.setText (processor.getTap().getNameOverride(), juce::dontSendNotification);
    nameEditor.setColour (juce::TextEditor::backgroundColourId, panel);
    nameEditor.setColour (juce::TextEditor::outlineColourId, juce::Colour (0xff434c56));
    nameEditor.setTooltip ("The name other instances see. Leave empty to use the track name from the host.");
    nameEditor.onTextChange = [this]
    {
        processor.getTap().setNameOverride (nameEditor.getText());
        refreshList();
    };
    addAndMakeVisible (nameEditor);

    styleCaption (speedCaption, "Speed");
    addAndMakeVisible (speedCaption);
    speedBox.addItemList ({ "Fast", "Medium", "Slow" }, 1);
    speedBox.setSelectedItemIndex (processor.view.speed, juce::dontSendNotification);
    speedBox.setTooltip ("How long the spectra and the phase lane average over.");
    speedBox.onChange = [this]
    {
        processor.view.speed = speedBox.getSelectedItemIndex();
        analysis.setSpeed ((MultiAnalysis::Speed) processor.view.speed);
    };
    styleCombo (speedBox);
    addAndMakeVisible (speedBox);
    analysis.setSpeed ((MultiAnalysis::Speed) processor.view.speed);

    maskingToggle.setToggleState (true, juce::dontSendNotification);
    maskingToggle.setColour (juce::ToggleButton::tickColourId, accent);
    maskingToggle.setTooltip ("Shade the bands where two or more shown tracks are both loud.");
    maskingToggle.onClick = [this]
    {
        spectrum.showMasking = maskingToggle.getToggleState();
        spectrum.repaint();
    };
    addAndMakeVisible (maskingToggle);

    status.setFont (juce::FontOptions (12.0f));
    status.setColour (juce::Label::textColourId, textDim);
    status.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (status);

    list.onToggle = [this] (const juce::Uuid& id) { toggle (id); };
    list.onColourClicked = [this] (Tap& tap)
    {
        tap.setColourIndex (registry.nextFreeColour (tap, liveSelection()));
        list.repaint();
    };
    listViewport.setViewedComponent (&list, false);
    listViewport.setScrollBarsShown (true, false);
    addAndMakeVisible (listViewport);

    pairCaption.setText ("Phase pair", juce::dontSendNotification);
    pairCaption.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    pairCaption.setColour (juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible (pairCaption);

    for (auto* c : { &aCaption, &bCaption })
    {
        styleCaption (*c, c == &aCaption ? "A" : "B");
        addAndMakeVisible (*c);
    }

    auto pairChanged = [this] (juce::ComboBox& box, juce::Uuid& target)
    {
        const auto live = liveSelection();
        const int i = box.getSelectedItemIndex();
        if (i >= 0 && i < (int) live.size())
            target = live[(size_t) i]->getId();
    };

    pairA.onChange = [this, pairChanged] { pairChanged (pairA, processor.view.pairA); };
    pairB.onChange = [this, pairChanged] { pairChanged (pairB, processor.view.pairB); };
    pairA.setTooltip ("The two tracks the phase lane compares.");
    pairB.setTooltip ("The two tracks the phase lane compares.");
    styleCombo (pairA);
    styleCombo (pairB);
    addAndMakeVisible (pairA);
    addAndMakeVisible (pairB);

    addAndMakeVisible (spectrum);
    addAndMakeVisible (phase);

    setSize (editorWidth, editorHeight);
    refreshList();
    tick (0.0);
    startTimerHz (30);
}

//==============================================================================
std::vector<std::shared_ptr<Tap>> SimpleAnalyzerAudioProcessorEditor::liveSelection() const
{
    std::vector<std::shared_ptr<Tap>> live;

    for (auto& id : processor.view.selected)
        if (auto tap = registry.find (id))
            if ((int) live.size() < MultiAnalysis::maxTraces)
                live.push_back (tap);

    return live;
}

void SimpleAnalyzerAudioProcessorEditor::toggle (const juce::Uuid& id)
{
    auto& selected = processor.view.selected;

    // Forget tracks that are gone, so they don't hold places in the eight.
    for (int i = selected.size(); --i >= 0;)
        if (registry.find (selected[i]) == nullptr)
            selected.remove (i);

    if (selected.contains (id))
        selected.removeFirstMatchingValue (id);
    else if (selected.size() < MultiAnalysis::maxTraces)
        selected.add (id);
    else
    {
        status.setText ("Eight tracks at most: hide one first.", juce::dontSendNotification);
        noticeUntilMs = juce::Time::getMillisecondCounterHiRes() + 2500.0;
    }

    list.setSelected (selected);
    refreshPairBoxes();
    repaint (listPanel.withHeight (32));   // the "n / 8 shown" count
}

void SimpleAnalyzerAudioProcessorEditor::refreshList()
{
    list.setTaps (registry.getAll(), &processor.getTap());
    list.setSelected (processor.view.selected);
    list.setSize (listViewport.getMaximumVisibleWidth(), std::max (list.getContentHeight(), 1));
    seenGeneration = registry.getGeneration();

    nameEditor.setTextToShowWhenEmpty (processor.getTap().getDisplayName(), textDim);
    refreshPairBoxes();
}

void SimpleAnalyzerAudioProcessorEditor::refreshPairBoxes()
{
    const auto live = liveSelection();

    juce::StringArray names;
    for (auto& t : live)
        names.add (t->getDisplayName());

    // Default pair: the first two shown.
    auto indexOf = [&live] (const juce::Uuid& id)
    {
        for (int i = 0; i < (int) live.size(); ++i)
            if (live[(size_t) i]->getId() == id)
                return i;
        return -1;
    };

    int a = indexOf (processor.view.pairA);
    int b = indexOf (processor.view.pairB);
    if (a < 0)
        a = (b == 0 && live.size() > 1) ? 1 : 0;
    if (b < 0 || b == a)
        b = a == 1 ? 0 : 1;

    if (names != pairNames)
    {
        pairNames = names;
        for (auto* box : { &pairA, &pairB })
        {
            box->clear (juce::dontSendNotification);
            box->addItemList (names, 1);
        }
    }

    pairA.setSelectedItemIndex (a < (int) live.size() ? a : -1, juce::dontSendNotification);
    pairB.setSelectedItemIndex (b < (int) live.size() ? b : -1, juce::dontSendNotification);
}

//==============================================================================
void SimpleAnalyzerAudioProcessorEditor::tick (double dtSeconds)
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (dtSeconds < 0.0)
        dtSeconds = lastTickMs > 0.0 ? juce::jlimit (0.0, 0.25, (now - lastTickMs) / 1000.0) : 0.0;
    lastTickMs = now;

    // Names change when the host tells an instance its track name; check twice a second.
    if (registry.getGeneration() != seenGeneration || ++ticks % 15 == 0)
        refreshList();

    registry.makeDistinct (liveSelection());

    const auto live = liveSelection();
    analysis.process (live, pairA.getSelectedItemIndex(), pairB.getSelectedItemIndex(),
                      dtSeconds, juce::Time::getMillisecondCounter());

    juce::String text;
    if (live.empty())
        text = "Nothing shown";
    else if (analysis.isSilent())
        text = "No audio from the shown tracks";
    else if (analysis.isAligned())
        text = "Playing: tracks aligned";
    else
        text = "Stopped: spectra only";

    if (now > noticeUntilMs)
        status.setText (text, juce::dontSendNotification);

    list.repaint();
    spectrum.repaint();
    phase.repaint();
}

//==============================================================================
void SimpleAnalyzerAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (background);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("Simple Analyzer", 14, 0, 200, headerHeight, juce::Justification::centredLeft);

    g.setColour (panel);
    g.fillRoundedRectangle (listPanel.toFloat(), 6.0f);

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("Tracks", listPanel.getX() + 10, listPanel.getY() + 4, 100, 22, juce::Justification::centredLeft);

    g.setColour (textDim);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (juce::String (liveSelection().size()) + " / 8 shown", listPanel.getRight() - 110, listPanel.getY() + 4, 100, 22,
                juce::Justification::centredRight);
}

void SimpleAnalyzerAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (10, 0);
    auto header = area.removeFromTop (headerHeight).reduced (0, 9);

    header.removeFromLeft (170);
    nameCaption.setBounds (header.removeFromLeft (80));
    nameEditor.setBounds (header.removeFromLeft (180).reduced (4, 0));
    speedCaption.setBounds (header.removeFromLeft (60));
    speedBox.setBounds (header.removeFromLeft (100).reduced (4, 0));
    header.removeFromLeft (10);
    maskingToggle.setBounds (header.removeFromLeft (90));
    status.setBounds (header);

    area.removeFromBottom (10);

    listPanel = area.removeFromLeft (listWidth);
    auto inner = listPanel.reduced (6);
    inner.removeFromTop (24);

    auto pairArea = inner.removeFromBottom (92);
    pairCaption.setBounds (pairArea.removeFromTop (24).withTrimmedLeft (4));
    auto rowA = pairArea.removeFromTop (32).reduced (0, 3);
    aCaption.setBounds (rowA.removeFromLeft (22));
    pairA.setBounds (rowA.withTrimmedLeft (4));
    auto rowB = pairArea.removeFromTop (32).reduced (0, 3);
    bCaption.setBounds (rowB.removeFromLeft (22));
    pairB.setBounds (rowB.withTrimmedLeft (4));

    listViewport.setBounds (inner);
    list.setSize (listViewport.getMaximumVisibleWidth(), std::max (list.getContentHeight(), 1));

    area.removeFromLeft (10);
    phase.setBounds (area.removeFromBottom (phaseHeight));
    area.removeFromBottom (8);
    spectrum.setBounds (area);
}
