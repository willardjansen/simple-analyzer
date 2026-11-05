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

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

//==============================================================================
/**
    One plugin instance's published audio: a mono (mid) ring buffer that any other
    instance in the same process can read.

    Samples are written at their **timeline** position while the host is playing, so two
    taps that saw the same moment of the song hold it at the same index. That is what lets
    the phase view compare tracks sample-for-sample even though the host processes them on
    different threads with different block sizes. While stopped there is no shared clock,
    so each tap counts on its own and only the spectra are meaningful.

    The audio thread is the only writer. Readers copy out with relaxed atomic loads; a read
    that races a write produces at most one glitched analysis frame, never a crash.
*/
class Tap final
{
public:
    static constexpr int capacityOrder = 16;
    static constexpr int capacity = 1 << capacityOrder;   // ~1.4 s at 48 kHz
    static constexpr int numColours = 10;

    Tap();

    //==============================================================================
    // Audio thread.

    /** Publishes one block. `timelinePos` is the host's sample position of the block's
        first sample; pass it only while the transport is playing. */
    void write (const float* const* channels, int numChannels, int numSamples,
                std::optional<int64_t> timelinePos);

    //==============================================================================
    // Any thread.

    struct State
    {
        int64_t end = 0;          // one past the newest sample
        int64_t runStart = 0;     // first sample of the current unbroken run
        bool onTimeline = false;
        double sampleRate = 0.0;
        uint32_t lastWriteMs = 0;
    };

    State getState() const noexcept;

    /** Copies samples [end - n, end) into dest. */
    void read (int64_t end, int n, float* dest) const noexcept;

    /** Peak level of recent blocks, 0..1, decaying. For the list's meters. */
    float getMeter() const noexcept   { return meter.load (std::memory_order_relaxed); }

    //==============================================================================
    // Message thread.

    void prepare (double sampleRate);

    juce::Uuid getId() const;
    void setId (const juce::Uuid&);

    /** The track name the host told us, if any. */
    void setHostName (const juce::String&);
    /** A name typed into the plugin; wins over the host's. Empty clears it. */
    void setNameOverride (const juce::String&);
    juce::String getNameOverride() const;
    juce::String getDisplayName() const;

    int getColourIndex() const noexcept      { return colourIndex.load(); }
    void setColourIndex (int i) noexcept     { colourIndex.store (((i % numColours) + numColours) % numColours); }

    /** Registration order, used for "Analyzer 3" when nothing names the track. */
    int ordinal = 0;

    static juce::Colour colourFor (int index);

private:
    std::unique_ptr<std::atomic<float>[]> ring;

    std::atomic<int64_t> writeEnd { 0 };
    std::atomic<int64_t> runStart { 0 };
    std::atomic<bool> onTimeline { false };
    std::atomic<double> rate { 0.0 };
    std::atomic<uint32_t> lastWriteMs { 0 };
    std::atomic<float> meter { 0.0f };
    std::atomic<int> colourIndex { 0 };

    // Audio thread only.
    int64_t freeCounter = 0;

    mutable std::mutex nameLock;
    juce::Uuid id;
    juce::String hostName, nameOverride;

    JUCE_DECLARE_NON_COPYABLE (Tap)
};

//==============================================================================
/**
    Every live tap in the process. Shared by all instances through a
    juce::SharedResourcePointer, so it exists while any instance does.

    VST3 and CLAP are separate binaries and so have separate registries: instances only
    see others of the same format.
*/
class TapRegistry final
{
public:
    /** Adds a tap and gives it the lowest colour no other live tap is using. */
    void add (std::shared_ptr<Tap>);
    void remove (const Tap*);

    /** Gives `tap` the id a saved project asked for, unless another live tap already has
        it (a duplicated track copies its plugin state, id and all). Returns the id the
        tap ended up with. */
    juce::Uuid claimId (Tap& tap, const juce::Uuid& wanted);

    std::vector<std::shared_ptr<Tap>> getAll() const;
    std::shared_ptr<Tap> find (const juce::Uuid&) const;

    /** Gives every tap in `shown` its own colour. Where one repeats a colour shown earlier
        in the list, it moves to a free one, preferring a colour no live tap uses. The
        change sticks (it is saved with that instance), so it happens once, not per frame. */
    void makeDistinct (const std::vector<std::shared_ptr<Tap>>& shown) const;

    /** The next colour after `tap`'s own that none of `shown` (other than itself) uses. */
    int nextFreeColour (const Tap& tap, const std::vector<std::shared_ptr<Tap>>& shown) const;

    /** Bumped on every add/remove, so a view knows when to rebuild its list. */
    uint32_t getGeneration() const noexcept   { return generation.load(); }

private:
    mutable std::mutex lock;
    std::vector<std::shared_ptr<Tap>> taps;
    int nextOrdinal = 1;
    std::atomic<uint32_t> generation { 0 };
};
