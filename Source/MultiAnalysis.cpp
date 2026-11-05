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

#include "MultiAnalysis.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace
{
/** A tap that has not written for this long is treated as silent: its track was removed
    from processing (Cubase suspends plugins on silent tracks) or the host stalled. */
constexpr uint32_t staleMs = 300;

constexpr double tiny = 1.0e-15;

float toDb (double power) noexcept
{
    return power > tiny ? (float) (10.0 * std::log10 (power)) : MultiAnalysis::floorDb;
}

float ramp (float x) noexcept
{
    return juce::jlimit (0.0f, 1.0f, x);
}

/** How far above the masking floor a level is, 0..1 over the 15 dB above it. */
float presence (float db, float floor) noexcept
{
    return ramp ((db - floor) / 15.0f);
}

/** 10 log10 of how much louder the sum is than the unrelated sum. */
float sumGain (double aa, double bb, double ab) noexcept
{
    const double independent = aa + bb;
    if (independent <= tiny)
        return 0.0f;

    const double together = std::max (independent + 2.0 * ab, independent * 1.0e-3);   // floor at -30 dB
    return (float) (10.0 * std::log10 (together / independent));
}
} // namespace

//==============================================================================
MultiAnalysis::MultiAnalysis()
{
    window.resize ((size_t) fftSize);
    double sumSquares = 0.0;

    for (int i = 0; i < fftSize; ++i)
    {
        // Periodic Hann.
        const double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / fftSize);
        window[(size_t) i] = (float) w;
        sumSquares += w * w;
    }

    // One-sided power, scaled so a sine of amplitude 1 sums to 1 over its bins:
    // Parseval gives sum |X_k|^2 over positive bins = N * sum (w x)^2 / 2 = N * sum w^2 / 4.
    norm = 4.0 / ((double) fftSize * sumSquares);

    samples.resize ((size_t) fftSize);
    spectra.resize ((size_t) maxTraces);
    for (auto& s : spectra)
        s.resize ((size_t) fftSize * 2);
}

float MultiAnalysis::bandLowHz (int band) noexcept
{
    return minHz * std::pow (2.0f, (float) band / (float) bandsPerOctave);
}

float MultiAnalysis::bandCentreHz (int band) noexcept
{
    return minHz * std::pow (2.0f, ((float) band + 0.5f) / (float) bandsPerOctave);
}

void MultiAnalysis::reset()
{
    states.clear();
    traces.clear();
    masking.fill (0.0f);
    pair = {};
    pairPrimed = false;
    aligned = false;
    silent = true;
    peakDb = floorDb;
}

double MultiAnalysis::tauSeconds() const noexcept
{
    switch (speed)
    {
        case Speed::fast:   return 0.08;
        case Speed::slow:   return 1.2;
        case Speed::medium:
        default:            return 0.3;
    }
}

//==============================================================================
void MultiAnalysis::layout (double sampleRate)
{
    layoutRate = sampleRate;
    bandBins.assign ((size_t) numBands, {});

    const double binHz = sampleRate / fftSize;
    const int lastBin = fftSize / 2 - 1;   // leave out Nyquist

    for (int b = 0; b < numBands; ++b)
    {
        const double lo = bandLowHz (b);
        const double hi = bandLowHz (b + 1);

        // Narrower than a bin (below ~140 Hz at 48 kHz): interpolate between the two bins
        // either side of the band centre, scaled by the band's share of a bin. Taking the
        // one bin it overlaps would draw a staircase, several bands to a step.
        if (hi - lo < binHz)
        {
            const double pos = std::sqrt (lo * hi) / binHz;
            const int k0 = juce::jlimit (1, lastBin - 1, (int) std::floor (pos));
            const double frac = juce::jlimit (0.0, 1.0, pos - k0);
            const double share = (hi - lo) / binHz;

            bandBins[(size_t) b].push_back ({ k0, (float) ((1.0 - frac) * share) });
            bandBins[(size_t) b].push_back ({ k0 + 1, (float) (frac * share) });
            continue;
        }

        // Bin k covers [k - 1/2, k + 1/2) bin widths; a band takes each bin in proportion
        // to how much of it the band covers, so the density stays honest.
        const int first = std::max (1, (int) std::floor (lo / binHz + 0.5));
        const int last = std::min (lastBin, (int) std::floor (hi / binHz + 0.5));

        for (int k = first; k <= last; ++k)
        {
            const double overlap = std::min (hi, (k + 0.5) * binHz) - std::max (lo, (k - 0.5) * binHz);
            if (overlap > 0.0)
                bandBins[(size_t) b].push_back ({ k, (float) (overlap / binHz) });
        }
    }
}

void MultiAnalysis::transform (const float* in, std::vector<float>& spectrum)
{
    std::fill (spectrum.begin(), spectrum.end(), 0.0f);

    for (int i = 0; i < fftSize; ++i)
        spectrum[(size_t) i] = in[i] * window[(size_t) i];

    fft.performRealOnlyForwardTransform (spectrum.data(), true);
}

void MultiAnalysis::bandPowers (const std::vector<float>& s, std::array<double, numBands>& out) const
{
    for (int b = 0; b < numBands; ++b)
    {
        double sum = 0.0;

        for (const auto& bw : bandBins[(size_t) b])
        {
            const double re = s[(size_t) bw.bin * 2];
            const double im = s[(size_t) bw.bin * 2 + 1];
            sum += bw.weight * (re * re + im * im);
        }

        out[(size_t) b] = sum * norm;
    }
}

void MultiAnalysis::crossPowers (const std::vector<float>& a, const std::vector<float>& b,
                                 std::array<double, numBands>& out) const
{
    for (int band = 0; band < numBands; ++band)
    {
        double sum = 0.0;

        // Re (A conj B) = ar br + ai bi.
        for (const auto& bw : bandBins[(size_t) band])
        {
            const size_t i = (size_t) bw.bin * 2;
            sum += bw.weight * ((double) a[i] * b[i] + (double) a[i + 1] * b[i + 1]);
        }

        out[(size_t) band] = sum * norm;
    }
}

//==============================================================================
void MultiAnalysis::process (const std::vector<std::shared_ptr<Tap>>& selectedIn, int pairA, int pairB,
                             double dtSeconds, uint32_t nowMs)
{
    const size_t count = std::min (selectedIn.size(), (size_t) maxTraces);

    // Sample rate: the first tap that knows one. Taps at another rate are left out.
    double rate = 0.0;
    for (size_t i = 0; i < count; ++i)
        if (selectedIn[i] != nullptr && (rate = selectedIn[i]->getState().sampleRate) > 0.0)
            break;

    if (rate > 0.0 && rate != layoutRate)
        layout (rate);

    // Keep the averages of tracks that stay selected; start the others from silence.
    std::vector<TraceState> nextStates (count);
    for (size_t i = 0; i < count; ++i)
    {
        nextStates[i].id = selectedIn[i] != nullptr ? selectedIn[i]->getId() : juce::Uuid::null();
        for (auto& old : states)
            if (old.id == nextStates[i].id)
                nextStates[i].power = old.power;
    }
    states = std::move (nextStates);

    // Which taps have audio we can use, and can they all be read at one timeline position?
    std::vector<Tap::State> st (count);
    std::vector<bool> fresh (count, false);
    int64_t commonEnd = std::numeric_limits<int64_t>::max();
    bool allOnTimeline = true;
    int freshCount = 0;

    for (size_t i = 0; i < count; ++i)
    {
        if (selectedIn[i] == nullptr || layoutRate <= 0.0)
            continue;

        st[i] = selectedIn[i]->getState();
        fresh[i] = st[i].sampleRate == layoutRate
                && (uint32_t) (nowMs - st[i].lastWriteMs) < staleMs
                && st[i].end - st[i].runStart >= fftSize;

        if (fresh[i])
        {
            ++freshCount;
            allOnTimeline = allOnTimeline && st[i].onTimeline;
            commonEnd = std::min (commonEnd, st[i].end);
        }
    }

    aligned = freshCount > 0 && allOnTimeline;

    if (aligned)
    {
        for (size_t i = 0; i < count; ++i)
        {
            if (! fresh[i])
                continue;

            // The window has to be inside this tap's current run, and not yet overwritten.
            const bool inRun = commonEnd - fftSize >= st[i].runStart;
            const bool notLapped = st[i].end - commonEnd <= Tap::capacity - fftSize - 4096;
            aligned = aligned && inRun && notLapped;
        }
    }

    // Read and transform.
    const double alpha = std::exp (-std::max (0.0, dtSeconds) / tauSeconds());
    std::array<double, numBands> fresh_power {};

    traces.resize (count);
    silent = true;
    peakDb = floorDb;

    for (size_t i = 0; i < count; ++i)
    {
        auto& trace = traces[i];
        auto& state = states[i];

        trace.id = state.id;
        trace.live = fresh[i];

        if (selectedIn[i] != nullptr)
        {
            trace.name = selectedIn[i]->getDisplayName();
            trace.colour = Tap::colourFor (selectedIn[i]->getColourIndex());
        }

        if (fresh[i])
        {
            selectedIn[i]->read (aligned ? commonEnd : st[i].end, fftSize, samples.data());
            transform (samples.data(), spectra[i]);
            bandPowers (spectra[i], fresh_power);
            silent = false;
        }
        else
        {
            fresh_power.fill (0.0);
        }

        for (int b = 0; b < numBands; ++b)
        {
            auto& p = state.power[(size_t) b];
            p = alpha * p + (1.0 - alpha) * fresh_power[(size_t) b];
            trace.db[(size_t) b] = toDb (p);
            peakDb = std::max (peakDb, trace.db[(size_t) b]);
        }
    }

    // Masking: second loudest close to the loudest, and both clear of the floor.
    const float floor = peakDb - 40.0f;
    masking.fill (0.0f);

    if (count >= 2)
    {
        for (int b = 0; b < numBands; ++b)
        {
            float first = floorDb, second = floorDb;

            for (auto& t : traces)
            {
                const float l = t.db[(size_t) b];
                if (l > first)
                {
                    second = first;
                    first = l;
                }
                else if (l > second)
                {
                    second = l;
                }
            }

            masking[(size_t) b] = presence (second, floor) * ramp (1.0f - (first - second - 6.0f) / 12.0f);
        }
    }

    // Phase: the chosen pair, only while aligned.
    const bool pairChosen = pairA >= 0 && pairB >= 0 && pairA != pairB
                         && (size_t) pairA < count && (size_t) pairB < count;
    const juce::Uuid idA = pairChosen ? states[(size_t) pairA].id : juce::Uuid::null();
    const juce::Uuid idB = pairChosen ? states[(size_t) pairB].id : juce::Uuid::null();

    if (idA != pairIdA || idB != pairIdB)
    {
        pairIdA = idA;
        pairIdB = idB;
        pairPrimed = false;
    }

    pair.a = pairChosen ? pairA : -1;
    pair.b = pairChosen ? pairB : -1;
    pair.valid = pairChosen && aligned && fresh[(size_t) pairA] && fresh[(size_t) pairB];

    if (! pair.valid)
    {
        // A stopped transport or a jump breaks the alignment; the old averages describe
        // audio from before it, so start over when it comes back.
        pairPrimed = false;
        pair.lowValid = pair.fullValid = false;
        pair.weight.fill (0.0f);
        pair.sumGainDb.fill (0.0f);
        return;
    }

    std::array<double, numBands> aa {}, bb {}, ab {};
    bandPowers (spectra[(size_t) pairA], aa);
    bandPowers (spectra[(size_t) pairB], bb);
    crossPowers (spectra[(size_t) pairA], spectra[(size_t) pairB], ab);

    const double pairAlpha = pairPrimed ? alpha : 0.0;
    pairPrimed = true;

    double lowAA = 0, lowBB = 0, lowAB = 0, fullAA = 0, fullBB = 0, fullAB = 0;

    for (int b = 0; b < numBands; ++b)
    {
        const size_t i = (size_t) b;
        pairAA[i] = pairAlpha * pairAA[i] + (1.0 - pairAlpha) * aa[i];
        pairBB[i] = pairAlpha * pairBB[i] + (1.0 - pairAlpha) * bb[i];
        pairAB[i] = pairAlpha * pairAB[i] + (1.0 - pairAlpha) * ab[i];

        pair.sumGainDb[i] = sumGain (pairAA[i], pairBB[i], pairAB[i]);

        const float la = toDb (pairAA[i]), lb = toDb (pairBB[i]);
        pair.weight[i] = presence (std::min (la, lb), floor) * ramp (1.0f - std::abs (la - lb) / 30.0f);

        if (bandCentreHz (b) < lowEndHz)
        {
            lowAA += pairAA[i];
            lowBB += pairBB[i];
            lowAB += pairAB[i];
        }

        fullAA += pairAA[i];
        fullBB += pairBB[i];
        fullAB += pairAB[i];
    }

    pair.lowValid = presence (std::min (toDb (lowAA), toDb (lowBB)), floor) > 0.0f;
    pair.lowDb = sumGain (lowAA, lowBB, lowAB);
    pair.lowFlippedDb = sumGain (lowAA, lowBB, -lowAB);

    pair.fullValid = presence (std::min (toDb (fullAA), toDb (fullBB)), floor) > 0.0f;
    pair.fullDb = sumGain (fullAA, fullBB, fullAB);
    pair.correlation = (fullAA > tiny && fullBB > tiny)
                         ? (float) juce::jlimit (-1.0, 1.0, fullAB / std::sqrt (fullAA * fullBB))
                         : 0.0f;
}
