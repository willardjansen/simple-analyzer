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

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <memory>
#include <vector>

//==============================================================================
/**
    Turns a handful of taps into what the editor draws. Runs on the message thread, once
    per editor frame; nothing here touches the audio thread.

    **Levels.** 240 bands, 1/24 octave each, 20 Hz to 20.5 kHz. A band's value is the
    signal power inside it (FFT bins split by overlap), so pink noise reads flat and a
    full-scale sine reads 0 dB once its band is wider than the FFT's main lobe (above
    roughly 300 Hz at 48 kHz; lower, a sine reads a little under its level). Every track
    goes through the same maths, so comparisons are fair everywhere.

    **Masking** is how strongly two or more tracks are both loud in a band: the
    second-loudest counts fully within 6 dB of the loudest, fading out by 18 dB, and must be well above the quiet floor.

    **Sum gain** (phase) is, for a pair A/B, how much louder or quieter A+B is than it would
    be if the two were unrelated: 10 log10 (|A+B|^2 / (|A|^2 + |B|^2)), from time-averaged
    auto and cross spectra. +3 dB is identical and in phase, 0 dB unrelated, strongly
    negative means they cancel when summed. It is only computed while both taps are on the
    host timeline, because it needs them sample-aligned.
*/
class MultiAnalysis final
{
public:
    static constexpr int fftOrder = 13;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int bandsPerOctave = 24;
    static constexpr int numBands = 240;
    static constexpr float minHz = 20.0f;
    static constexpr int maxTraces = 8;

    /** Below this, a band counts as "low end" for the pair summary. */
    static constexpr float lowEndHz = 150.0f;

    enum class Speed { fast = 0, medium, slow };

    using Bands = std::array<float, numBands>;

    struct Trace
    {
        juce::Uuid id;
        juce::String name;
        juce::Colour colour;
        Bands db {};
        bool live = false;   // got audio this frame
    };

    struct PairResult
    {
        bool valid = false;        // both taps aligned; the arrays mean something
        int a = -1, b = -1;        // indices into getTraces()
        Bands sumGainDb {};        // per band
        Bands weight {};           // 0..1: how much both tracks are present in the band
        bool lowValid = false, fullValid = false;
        float lowDb = 0.0f;        // sum gain below lowEndHz
        float lowFlippedDb = 0.0f; // the same with B's polarity flipped
        float fullDb = 0.0f;
        float correlation = 0.0f;  // -1..1, whole band
    };

    MultiAnalysis();

    void setSpeed (Speed s) noexcept   { speed = s; }

    /** Analyses one frame. `selected` is in display order (at most maxTraces are used);
        `pairA`/`pairB` index into it, -1 for none. `dtSeconds` is the time since the last
        call, for the averaging; `nowMs` is juce::Time::getMillisecondCounter(). */
    void process (const std::vector<std::shared_ptr<Tap>>& selected, int pairA, int pairB,
                  double dtSeconds, uint32_t nowMs);

    void reset();

    const std::vector<Trace>& getTraces() const noexcept   { return traces; }
    const Bands& getMasking() const noexcept               { return masking; }
    const PairResult& getPair() const noexcept             { return pair; }

    /** All live taps were on the host timeline and could be read at one position. */
    bool isAligned() const noexcept   { return aligned; }
    /** True when nothing selected got audio this frame. */
    bool isSilent() const noexcept    { return silent; }

    /** The loudest band of any trace, for the masking floor. */
    float getPeakDb() const noexcept  { return peakDb; }

    static float bandLowHz (int band) noexcept;
    static float bandCentreHz (int band) noexcept;

    /** Dropped below this, a trace is drawn as silent. */
    static constexpr float floorDb = -150.0f;

private:
    struct BinWeight
    {
        int bin;
        float weight;
    };

    void layout (double sampleRate);
    void transform (const float* samples, std::vector<float>& spectrum);
    void bandPowers (const std::vector<float>& spectrum, std::array<double, numBands>& out) const;
    void crossPowers (const std::vector<float>& a, const std::vector<float>& b, std::array<double, numBands>& out) const;
    double tauSeconds() const noexcept;

    juce::dsp::FFT fft { fftOrder };
    std::vector<float> window, samples;
    std::vector<std::vector<float>> spectra;   // per trace, interleaved re/im, 2 * fftSize
    double norm = 0.0;

    double layoutRate = 0.0;
    std::vector<std::vector<BinWeight>> bandBins;

    struct TraceState
    {
        juce::Uuid id;
        std::array<double, numBands> power {};
    };
    std::vector<TraceState> states;

    juce::Uuid pairIdA, pairIdB;
    std::array<double, numBands> pairAA {}, pairBB {}, pairAB {};
    bool pairPrimed = false;

    std::vector<Trace> traces;
    Bands masking {};
    PairResult pair;
    bool aligned = false, silent = true;
    float peakDb = floorDb;
    Speed speed = Speed::medium;
};
