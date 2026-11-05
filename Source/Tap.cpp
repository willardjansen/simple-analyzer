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

#include "Tap.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr int64_t ringMask = Tap::capacity - 1;

inline size_t slot (int64_t pos) noexcept
{
    return (size_t) (pos & ringMask);
}
} // namespace

//==============================================================================
Tap::Tap()
    : ring (new std::atomic<float>[(size_t) capacity])
{
    for (int i = 0; i < capacity; ++i)
        ring[(size_t) i].store (0.0f, std::memory_order_relaxed);
}

void Tap::prepare (double sampleRate)
{
    rate.store (sampleRate);
}

void Tap::write (const float* const* channels, int numChannels, int numSamples,
                 std::optional<int64_t> timelinePos)
{
    if (numSamples <= 0)
        return;

    const bool timeline = timelinePos.has_value();
    const int64_t start = timeline ? *timelinePos : freeCounter;

    // A jump (locate, cycle wrap, start/stop) begins a new run. Readers never analyse a
    // window that reaches back before the run started, because that part is stale.
    if (start != writeEnd.load (std::memory_order_relaxed) || timeline != onTimeline.load (std::memory_order_relaxed))
    {
        runStart.store (start, std::memory_order_release);
        onTimeline.store (timeline, std::memory_order_release);
    }

    const float gain = numChannels > 1 ? 1.0f / (float) numChannels : 1.0f;
    float peak = 0.0f;

    for (int i = 0; i < numSamples; ++i)
    {
        float mid = 0.0f;
        for (int c = 0; c < numChannels; ++c)
            mid += channels[c][i];
        mid *= gain;

        peak = std::max (peak, std::abs (mid));
        ring[slot (start + i)].store (mid, std::memory_order_relaxed);
    }

    writeEnd.store (start + numSamples, std::memory_order_release);
    freeCounter = start + numSamples;
    lastWriteMs.store (juce::Time::getMillisecondCounter(), std::memory_order_relaxed);

    // Meter: instant attack, ~0.3 s release at typical block rates.
    const float previous = meter.load (std::memory_order_relaxed);
    const float release = std::pow (0.001f, (float) numSamples / (float) std::max (1.0, rate.load() * 0.3));
    meter.store (std::max (peak, previous * release), std::memory_order_relaxed);
}

Tap::State Tap::getState() const noexcept
{
    State s;
    s.end = writeEnd.load (std::memory_order_acquire);
    s.runStart = runStart.load (std::memory_order_acquire);
    s.onTimeline = onTimeline.load (std::memory_order_acquire);
    s.sampleRate = rate.load();
    s.lastWriteMs = lastWriteMs.load (std::memory_order_relaxed);
    return s;
}

void Tap::read (int64_t end, int n, float* dest) const noexcept
{
    const int64_t start = end - n;

    for (int i = 0; i < n; ++i)
        dest[i] = ring[slot (start + i)].load (std::memory_order_relaxed);
}

//==============================================================================
juce::Uuid Tap::getId() const
{
    std::lock_guard<std::mutex> g (nameLock);
    return id;
}

void Tap::setId (const juce::Uuid& newId)
{
    std::lock_guard<std::mutex> g (nameLock);
    id = newId;
}

void Tap::setHostName (const juce::String& name)
{
    std::lock_guard<std::mutex> g (nameLock);
    hostName = name.trim();
}

void Tap::setNameOverride (const juce::String& name)
{
    std::lock_guard<std::mutex> g (nameLock);
    nameOverride = name.trim();
}

juce::String Tap::getNameOverride() const
{
    std::lock_guard<std::mutex> g (nameLock);
    return nameOverride;
}

juce::String Tap::getDisplayName() const
{
    std::lock_guard<std::mutex> g (nameLock);

    if (nameOverride.isNotEmpty())
        return nameOverride;

    if (hostName.isNotEmpty())
        return hostName;

    return "Analyzer " + juce::String (ordinal);
}

juce::Colour Tap::colourFor (int index)
{
    // Chosen to stay apart from each other on a dark background, and away from the amber
    // the masking shade uses.
    static const juce::uint32 palette[numColours] = {
        0xff4fc3f7,   // sky
        0xffff6e7f,   // coral
        0xff9ccc65,   // lime
        0xffba68c8,   // violet
        0xffffd54f,   // yellow
        0xff4db6ac,   // teal
        0xffff9e40,   // orange
        0xfff0f0f0,   // white
        0xffff4fd8,   // magenta
        0xff5c7cff,   // royal blue
    };

    return juce::Colour (palette[((index % numColours) + numColours) % numColours]);
}

//==============================================================================
void TapRegistry::add (std::shared_ptr<Tap> tap)
{
    std::lock_guard<std::mutex> g (lock);

    bool used[Tap::numColours] = {};
    for (auto& t : taps)
        used[t->getColourIndex()] = true;

    int colour = (int) taps.size() % Tap::numColours;
    for (int i = 0; i < Tap::numColours; ++i)
    {
        if (! used[i])
        {
            colour = i;
            break;
        }
    }

    tap->setColourIndex (colour);
    tap->ordinal = nextOrdinal++;
    taps.push_back (std::move (tap));
    ++generation;
}

void TapRegistry::remove (const Tap* tap)
{
    std::lock_guard<std::mutex> g (lock);
    taps.erase (std::remove_if (taps.begin(), taps.end(),
                                [tap] (const std::shared_ptr<Tap>& t) { return t.get() == tap; }),
                taps.end());
    ++generation;
}

juce::Uuid TapRegistry::claimId (Tap& tap, const juce::Uuid& wanted)
{
    std::lock_guard<std::mutex> g (lock);

    for (auto& t : taps)
        if (t.get() != &tap && t->getId() == wanted)
            return tap.getId();

    tap.setId (wanted);
    ++generation;
    return wanted;
}

std::vector<std::shared_ptr<Tap>> TapRegistry::getAll() const
{
    std::lock_guard<std::mutex> g (lock);
    return taps;
}

std::shared_ptr<Tap> TapRegistry::find (const juce::Uuid& wanted) const
{
    std::lock_guard<std::mutex> g (lock);

    for (auto& t : taps)
        if (t->getId() == wanted)
            return t;

    return nullptr;
}

void TapRegistry::makeDistinct (const std::vector<std::shared_ptr<Tap>>& shown) const
{
    bool taken[Tap::numColours] = {};

    for (auto& t : shown)
    {
        if (taken[t->getColourIndex()])
        {
            bool usedAnywhere[Tap::numColours] = {};
            {
                std::lock_guard<std::mutex> g (lock);
                for (auto& other : taps)
                    if (other != t)
                        usedAnywhere[other->getColourIndex()] = true;
            }

            int pick = -1;
            for (int i = 0; i < Tap::numColours && pick < 0; ++i)
                if (! taken[i] && ! usedAnywhere[i])
                    pick = i;
            for (int i = 0; i < Tap::numColours && pick < 0; ++i)
                if (! taken[i])
                    pick = i;

            if (pick >= 0)
                t->setColourIndex (pick);
        }

        taken[t->getColourIndex()] = true;
    }
}

int TapRegistry::nextFreeColour (const Tap& tap, const std::vector<std::shared_ptr<Tap>>& shown) const
{
    bool taken[Tap::numColours] = {};
    for (auto& t : shown)
        if (t.get() != &tap)
            taken[t->getColourIndex()] = true;

    for (int step = 1; step <= Tap::numColours; ++step)
    {
        const int i = (tap.getColourIndex() + step) % Tap::numColours;
        if (! taken[i])
            return i;
    }

    return tap.getColourIndex();
}
