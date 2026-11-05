/*
    Simple Analyzer -- headless tests.
    Copyright (C) 2026 Willard Jansen

    This program is free software: you can redistribute it and/or modify it under the
    terms of the GNU Affero General Public License as published by the Free Software
    Foundation, either version 3 of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
    PARTICULAR PURPOSE. See the GNU Affero General Public License for more details.

    You should have received a copy of the GNU Affero General Public License along with
    this program. If not, see <https://www.gnu.org/licenses/>.

    Unless a test says otherwise: 48 kHz, taps fed in 512-sample blocks on the timeline,
    and the analysis run once per 1600 samples (30 frames a second).
*/

#include "../Source/MultiAnalysis.h"
#include "../Source/PluginEditor.h"
#include "../Source/PluginProcessor.h"
#include "../Source/Tap.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>
#include <iostream>
#include <set>
#include <vector>

//==============================================================================
namespace
{

constexpr double sr = 48000.0;
constexpr int frame = 1600;

int failures = 0;

void check (bool condition, const juce::String& what)
{
    std::cout << (condition ? "  [ok]   " : "  [FAIL] ") << what << std::endl;

    if (! condition)
        ++failures;
}

void section (const char* name)
{
    std::cout << std::endl << name << std::endl;
}

juce::String db (float v)
{
    return juce::String (v, 2) + " dB";
}

using Signal = std::vector<float>;

Signal noise (int n, float amp, int seed)
{
    juce::Random r (seed);
    Signal s ((size_t) n);
    for (auto& x : s)
        x = amp * (r.nextFloat() * 2.0f - 1.0f);
    return s;
}

Signal sine (int n, double hz, float amp)
{
    Signal s ((size_t) n);
    for (int i = 0; i < n; ++i)
        s[(size_t) i] = amp * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr);
    return s;
}

Signal scaled (const Signal& in, float gain)
{
    Signal s (in);
    for (auto& x : s)
        x *= gain;
    return s;
}

Signal delayed (const Signal& in, int samples)
{
    Signal s (in.size(), 0.0f);
    for (size_t i = (size_t) samples; i < in.size(); ++i)
        s[i] = in[i - (size_t) samples];
    return s;
}

Signal mix (const Signal& a, const Signal& b)
{
    Signal s (a);
    for (size_t i = 0; i < s.size(); ++i)
        s[i] += b[i];
    return s;
}

/** Writes signal[from, to) to a tap in blocks, at timeline position `offset + i`. */
void feed (Tap& tap, const Signal& s, int from, int to, int block, bool timeline = true, int64_t offset = 0)
{
    for (int pos = from; pos < to; pos += block)
    {
        const int n = std::min (block, to - pos);
        const float* ch[] = { s.data() + pos };
        tap.write (ch, 1, n, timeline ? std::optional<int64_t> (offset + pos) : std::nullopt);
    }
}

struct Rig
{
    std::vector<std::shared_ptr<Tap>> taps;
    std::vector<Signal> signals;
    std::vector<int> blocks;
    MultiAnalysis analysis;
    int position = 0;

    explicit Rig (std::vector<Signal> s, MultiAnalysis::Speed speed = MultiAnalysis::Speed::medium)
        : signals (std::move (s))
    {
        for (size_t i = 0; i < signals.size(); ++i)
        {
            taps.push_back (std::make_shared<Tap>());
            taps.back()->prepare (sr);
            blocks.push_back (512);
        }
        analysis.setSpeed (speed);
    }

    /** Feeds `frames` analysis frames' worth of audio and analyses after each. */
    void run (int frames, int pairA = 0, int pairB = 1)
    {
        for (int f = 0; f < frames; ++f)
        {
            for (size_t i = 0; i < taps.size(); ++i)
                feed (*taps[i], signals[i], position, position + frame, blocks[i]);
            position += frame;

            analysis.process (taps, pairA, pairB, frame / sr, juce::Time::getMillisecondCounter());
        }
    }
};

int bandOf (double hz)
{
    return (int) std::floor (std::log2 (hz / MultiAnalysis::minHz) * MultiAnalysis::bandsPerOctave);
}

constexpr int seconds = (int) sr;

//==============================================================================
// Processor.

struct FakePlayHead final : public juce::AudioPlayHead
{
    int64_t time = 0;
    bool playing = false;

    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        info.setTimeInSamples (time);
        info.setIsPlaying (playing);
        return info;
    }
};

void prepare (SimpleAnalyzerAudioProcessor& p, int block)
{
    p.setRateAndBufferSizeDetails (sr, block);
    p.prepareToPlay (sr, block);
}

void testPassthrough()
{
    section ("Pass-through");

    SimpleAnalyzerAudioProcessor p;
    prepare (p, 512);

    const auto l = noise (512, 0.7f, 1), r = noise (512, 0.7f, 2);
    juce::AudioBuffer<float> buffer (2, 512);
    buffer.copyFrom (0, 0, l.data(), 512);
    buffer.copyFrom (1, 0, r.data(), 512);

    juce::MidiBuffer midi;
    p.processBlock (buffer, midi);

    bool same = true;
    for (int i = 0; i < 512; ++i)
        same = same && buffer.getSample (0, i) == l[(size_t) i] && buffer.getSample (1, i) == r[(size_t) i];

    check (same, "output is bit-identical to the input");
    check (p.getLatencySamples() == 0, "no latency");
}

void testTimelineFromPlayHead()
{
    section ("Processor follows the host timeline");

    SimpleAnalyzerAudioProcessor p;
    FakePlayHead head;
    p.setPlayHead (&head);
    prepare (p, 256);

    juce::AudioBuffer<float> buffer (2, 256);
    buffer.clear();
    juce::MidiBuffer midi;

    head.playing = true;
    head.time = 96000;
    p.processBlock (buffer, midi);
    auto s = p.getTap().getState();
    check (s.onTimeline && s.end == 96256, "playing: written at the timeline position (end " + juce::String (s.end) + ")");

    head.playing = false;
    p.processBlock (buffer, midi);
    s = p.getTap().getState();
    check (! s.onTimeline, "stopped: off the timeline");
    check (s.runStart == s.end - 256, "stopping starts a new run");

    p.setPlayHead (nullptr);
}

void testRegistry()
{
    section ("Instances find each other");

    juce::SharedResourcePointer<TapRegistry> registry;
    const auto before = registry->getAll().size();

    auto a = std::make_unique<SimpleAnalyzerAudioProcessor>();
    auto b = std::make_unique<SimpleAnalyzerAudioProcessor>();
    auto c = std::make_unique<SimpleAnalyzerAudioProcessor>();

    check (registry->getAll().size() == before + 3, "three instances, three taps");
    check (&a->getRegistry() == &registry.get(), "every instance shares one registry");
    check (a->getTap().getColourIndex() != b->getTap().getColourIndex()
           && b->getTap().getColourIndex() != c->getTap().getColourIndex()
           && a->getTap().getColourIndex() != c->getTap().getColourIndex(),
           "each gets its own colour");
    check (registry->find (b->getTap().getId()) != nullptr, "found by id");

    const auto gen = registry->getGeneration();
    const auto bId = b->getTap().getId();
    const int freed = b->getTap().getColourIndex();
    b.reset();
    check (registry->getAll().size() == before + 2, "deleting one removes its tap");
    check (registry->find (bId) == nullptr && registry->getGeneration() != gen, "and the list knows it changed");

    // A freed colour is reused (the lowest free one, which it is when no others exist).
    auto d = std::make_unique<SimpleAnalyzerAudioProcessor>();
    if (before == 0)
        check (d->getTap().getColourIndex() == freed, "the next instance takes the freed colour");
}

void testDistinctColours()
{
    section ("Colours of shown tracks");

    // More instances than colours, as in a real project.
    std::vector<std::unique_ptr<SimpleAnalyzerAudioProcessor>> procs;
    for (int i = 0; i < 14; ++i)
        procs.push_back (std::make_unique<SimpleAnalyzerAudioProcessor>());

    auto& registry = procs[0]->getRegistry();

    // Show eight, all forced onto the same colour.
    std::vector<std::shared_ptr<Tap>> shown;
    for (int i = 0; i < 8; ++i)
    {
        procs[(size_t) i]->getTap().setColourIndex (2);
        shown.push_back (registry.find (procs[(size_t) i]->getTap().getId()));
    }

    registry.makeDistinct (shown);

    std::set<int> colours;
    for (auto& t : shown)
        colours.insert (t->getColourIndex());
    check (colours.size() == 8, "eight shown tracks get eight different colours");
    check (shown[0]->getColourIndex() == 2, "the first keeps its colour");

    registry.makeDistinct (shown);
    std::set<int> again;
    for (auto& t : shown)
        again.insert (t->getColourIndex());
    check (again == colours, "once distinct, nothing changes");

    const int next = registry.nextFreeColour (*shown[0], shown);
    check (colours.count (next) == 0, "clicking a swatch skips colours other shown tracks use");
}

void testState()
{
    section ("State");

    juce::MemoryBlock saved;
    juce::Uuid id, other;

    {
        SimpleAnalyzerAudioProcessor p;
        other = juce::Uuid();
        p.getTap().setNameOverride ("Kick");
        p.getTap().setColourIndex (5);
        p.view.speed = 2;
        p.view.selected = { p.getTap().getId(), other };
        p.view.pairA = other;
        p.view.pairB = p.getTap().getId();
        id = p.getTap().getId();
        p.getStateInformation (saved);
    }

    SimpleAnalyzerAudioProcessor q;
    q.setStateInformation (saved.getData(), (int) saved.getSize());

    check (q.getTap().getId() == id, "id restored, so other instances' selections still find it");
    check (q.getTap().getDisplayName() == "Kick", "name restored");
    check (q.getTap().getColourIndex() == 5, "colour restored");
    check (q.view.speed == 2, "speed restored");
    check (q.view.selected.size() == 2 && q.view.selected[0] == id && q.view.selected[1] == other,
           "selection restored in order");
    check (q.view.pairA == other && q.view.pairB == id, "phase pair restored");

    // Duplicating a track copies the plugin state; the copy must not steal the id.
    SimpleAnalyzerAudioProcessor copy;
    copy.setStateInformation (saved.getData(), (int) saved.getSize());
    check (copy.getTap().getId() != id, "a duplicated instance keeps its own id");
    check (copy.getTap().getDisplayName() == "Kick", "but takes the rest of the state");
}

void testNames()
{
    section ("Names");

    SimpleAnalyzerAudioProcessor p;
    check (p.getTap().getDisplayName().startsWith ("Analyzer "), "unnamed: Analyzer N");

    juce::AudioProcessor::TrackProperties props;
    props.name = juce::String ("Bass");
    p.updateTrackProperties (props);
    check (p.getTap().getDisplayName() == "Bass", "takes the host's track name");

    p.getTap().setNameOverride ("Sub");
    check (p.getTap().getDisplayName() == "Sub", "a typed name wins");
    p.getTap().setNameOverride ("");
    check (p.getTap().getDisplayName() == "Bass", "clearing it falls back to the track name");
}

//==============================================================================
// Analysis.

void testSineLevel()
{
    section ("Levels");

    const int band = bandOf (1000.0);
    const double hz = MultiAnalysis::bandCentreHz (band);

    Rig rig ({ sine (4 * seconds, hz, 0.5f) });
    rig.run (60, -1, -1);

    const float level = rig.analysis.getTraces()[0].db[(size_t) band];
    check (std::abs (level - -6.02f) < 0.5f, "a 0.5 sine reads -6 dB in its band (" + db (level) + ")");

    const float far = rig.analysis.getTraces()[0].db[(size_t) bandOf (8000.0)];
    check (far < -90.0f, "and nothing three octaves up (" + db (far) + ")");

    // Pink-flat: white noise rises 3 dB per octave on this scale.
    Rig white ({ noise (6 * seconds, 0.5f, 3) }, MultiAnalysis::Speed::slow);
    white.run (150, -1, -1);
    const auto& w = white.analysis.getTraces()[0].db;
    const float lo = w[(size_t) bandOf (1000.0)], hi = w[(size_t) bandOf (4000.0)];
    check (std::abs ((hi - lo) - 6.0f) < 1.0f, "white noise rises 3 dB/octave (1k->4k: " + db (hi - lo) + ")");
}

void testMasking()
{
    section ("Masking");

    Rig same ({ sine (3 * seconds, 200.0, 0.5f), sine (3 * seconds, 200.0, 0.3f) });
    same.run (40, -1, -1);
    const float m = same.analysis.getMasking()[(size_t) bandOf (200.0)];
    check (m > 0.8f, "two tracks at 200 Hz overlap (" + juce::String (m, 2) + ")");

    Rig apart ({ sine (3 * seconds, 200.0, 0.5f), sine (3 * seconds, 3000.0, 0.5f) });
    apart.run (40, -1, -1);
    const float m200 = apart.analysis.getMasking()[(size_t) bandOf (200.0)];
    const float m3k = apart.analysis.getMasking()[(size_t) bandOf (3000.0)];
    check (m200 < 0.05f && m3k < 0.05f, "200 Hz vs 3 kHz: no overlap (" + juce::String (m200, 2) + ", " + juce::String (m3k, 2) + ")");

    Rig quiet ({ sine (3 * seconds, 200.0, 0.5f), sine (3 * seconds, 200.0, 0.02f) });
    quiet.run (40, -1, -1);
    const float mq = quiet.analysis.getMasking()[(size_t) bandOf (200.0)];
    check (mq < 0.1f, "one 28 dB below the other: not counted (" + juce::String (mq, 2) + ")");
}

void testPhase()
{
    section ("Phase: sum gain");

    // Low-passed-ish noise so there is plenty below 150 Hz, plus broadband.
    const auto base = mix (noise (8 * seconds, 0.3f, 10), sine (8 * seconds, 60.0, 0.4f));

    {
        Rig rig ({ base, base });
        rig.run (90);
        const auto& p = rig.analysis.getPair();
        check (p.valid, "aligned on the timeline: the pair is valid");
        check (std::abs (p.fullDb - 3.01f) < 0.2f, "identical tracks sum +3 dB (" + db (p.fullDb) + ")");
        check (std::abs (p.lowDb - 3.01f) < 0.2f, "in the low end too (" + db (p.lowDb) + ")");
        check (p.correlation > 0.99f, "correlation 1 (" + juce::String (p.correlation, 3) + ")");
    }

    {
        Rig rig ({ base, scaled (base, -1.0f) });
        rig.run (90);
        const auto& p = rig.analysis.getPair();
        check (p.lowDb < -20.0f && p.fullDb < -20.0f, "polarity-flipped copy cancels (low " + db (p.lowDb) + ", overall " + db (p.fullDb) + ")");
        check (std::abs (p.lowFlippedDb - 3.01f) < 0.3f, "and flipping B would give +3 dB (" + db (p.lowFlippedDb) + ")");
        check (p.correlation < -0.99f, "correlation -1");
    }

    {
        Rig rig ({ noise (8 * seconds, 0.3f, 20), noise (8 * seconds, 0.3f, 21) }, MultiAnalysis::Speed::slow);
        rig.run (200);
        const auto& p = rig.analysis.getPair();
        check (std::abs (p.fullDb) < 0.3f, "unrelated noise: about 0 dB (" + db (p.fullDb) + ")");
        check (std::abs (p.correlation) < 0.05f, "correlation about 0 (" + juce::String (p.correlation, 3) + ")");
    }

    {
        // B is A 1 ms late: a comb. Cancels at 500 Hz (half a cycle), adds at 1 kHz.
        const auto n = noise (8 * seconds, 0.3f, 30);
        Rig rig ({ n, delayed (n, 48) }, MultiAnalysis::Speed::slow);
        rig.run (150);
        const auto& g = rig.analysis.getPair().sumGainDb;
        const float at500 = g[(size_t) bandOf (500.0)], at1k = g[(size_t) bandOf (1000.0)];
        check (at500 < -8.0f, "1 ms offset: cancels around 500 Hz (" + db (at500) + ")");
        check (at1k > 2.0f, "and adds around 1 kHz (" + db (at1k) + ")");
    }

    {
        // Kick and bass at the same pitch, bass inverted and 3 dB down.
        Rig rig ({ sine (4 * seconds, 55.0, 0.5f), sine (4 * seconds, 55.0, -0.35f) });
        rig.run (60);
        const auto& p = rig.analysis.getPair();
        check (p.lowValid && p.lowDb < -5.0f, "opposed 55 Hz tones lose low end (" + db (p.lowDb) + ")");
        check (p.lowFlippedDb > 2.0f, "flipping B would fix it (" + db (p.lowFlippedDb) + ")");
    }
}

void testAlignment()
{
    section ("Alignment between taps");

    const auto base = noise (6 * seconds, 0.3f, 40);

    {
        Rig rig ({ base, base });
        rig.blocks = { 512, 37 };
        rig.run (60);
        check (std::abs (rig.analysis.getPair().fullDb - 3.01f) < 0.2f,
               "different block sizes still line up (" + db (rig.analysis.getPair().fullDb) + ")");
    }

    {
        // B's thread runs behind: it has only got to 3000 samples earlier than A.
        Rig rig ({ base, base });
        rig.run (40);
        feed (*rig.taps[0], base, rig.position, rig.position + 3000, 512);
        rig.analysis.process (rig.taps, 0, 1, frame / sr, juce::Time::getMillisecondCounter());
        check (rig.analysis.isAligned() && std::abs (rig.analysis.getPair().fullDb - 3.01f) < 0.2f,
               "one tap ahead of the other: read at the common position (" + db (rig.analysis.getPair().fullDb) + ")");
    }

    {
        Rig rig ({ base, base });
        for (int f = 0; f < 40; ++f)
        {
            for (auto& t : rig.taps)
                feed (*t, base, rig.position, rig.position + frame, 512, false);
            rig.position += frame;
            rig.analysis.process (rig.taps, 0, 1, frame / sr, juce::Time::getMillisecondCounter());
        }
        check (! rig.analysis.isAligned() && ! rig.analysis.getPair().valid, "stopped: no phase");
        check (rig.analysis.getTraces()[0].db[(size_t) bandOf (1000.0)] > -60.0f, "but the spectra still show");
    }

    {
        Rig rig ({ base, base });
        rig.run (40);
        // Locate: both jump to a new position. Until a full window has been written there,
        // the window would mix old and new audio.
        for (auto& t : rig.taps)
            feed (*t, base, 0, 2048, 512, true, 10 * (int64_t) sr);
        rig.analysis.process (rig.taps, 0, 1, frame / sr, juce::Time::getMillisecondCounter());
        check (! rig.analysis.getPair().valid, "right after a jump: waits for a full window");

        for (auto& t : rig.taps)
            feed (*t, base, 2048, 2048 + MultiAnalysis::fftSize, 512, true, 10 * (int64_t) sr);
        rig.analysis.process (rig.taps, 0, 1, frame / sr, juce::Time::getMillisecondCounter());
        check (rig.analysis.getPair().valid, "and resumes once it has one");
    }

    {
        Rig rig ({ base, base });
        rig.run (40);
        rig.analysis.process (rig.taps, 0, 1, frame / sr, juce::Time::getMillisecondCounter() + 1000);
        check (rig.analysis.isSilent() && ! rig.analysis.getTraces()[0].live,
               "taps that stopped writing count as silent");
    }
}

void testSelectionKeepsAverages()
{
    section ("Selection changes");

    Rig rig ({ sine (4 * seconds, 1000.0, 0.5f), sine (4 * seconds, 200.0, 0.5f) });
    rig.run (40);
    const float before = rig.analysis.getTraces()[0].db[(size_t) bandOf (1000.0)];

    // Swap the order: the 1 kHz trace keeps its average instead of restarting.
    std::vector<std::shared_ptr<Tap>> swapped { rig.taps[1], rig.taps[0] };
    rig.analysis.process (swapped, 0, 1, 0.0, juce::Time::getMillisecondCounter());
    const float after = rig.analysis.getTraces()[1].db[(size_t) bandOf (1000.0)];
    check (std::abs (after - before) < 0.1f, "reordering keeps each track's average");
}

//==============================================================================
/** AnalyzerTest --snapshot out.png: renders the editor with three tracks for layout checks. */
int snapshot (const juce::File& file)
{
    FakePlayHead head;
    head.playing = true;

    std::vector<std::unique_ptr<SimpleAnalyzerAudioProcessor>> procs;
    const char* names[] = { "Mix Bus", "Kick", "Bass", "Pad" };
    for (auto* name : names)
    {
        procs.push_back (std::make_unique<SimpleAnalyzerAudioProcessor>());
        procs.back()->setPlayHead (&head);
        prepare (*procs.back(), 512);
        juce::AudioProcessor::TrackProperties props;
        props.name = juce::String (name);
        procs.back()->updateTrackProperties (props);
    }

    const int n = 3 * seconds;

    // Kick: 55 Hz body with clicks. Bass: 55 Hz fighting the kick in opposite polarity, plus
    // harmonics. Pad: mid-range noise.
    Signal kick = mix (sine (n, 55.0, 0.5f), noise (n, 0.05f, 1));
    Signal bass = mix (sine (n, 55.0, -0.3f), mix (sine (n, 110.0, 0.2f), sine (n, 220.0, 0.1f)));
    Signal pad = noise (n, 0.08f, 2);
    {
        juce::IIRFilter lp, hp;
        lp.setCoefficients (juce::IIRCoefficients::makeLowPass (sr, 3000.0));
        hp.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 300.0));
        lp.processSamples (pad.data(), n);
        hp.processSamples (pad.data(), n);
    }
    Signal bus = mix (mix (kick, bass), pad);
    const Signal* signals[] = { &bus, &kick, &bass, &pad };

    auto& main = *procs[0];
    main.view.selected = { procs[1]->getTap().getId(), procs[2]->getTap().getId(), procs[3]->getTap().getId() };

    std::unique_ptr<SimpleAnalyzerAudioProcessorEditor> editor (
        dynamic_cast<SimpleAnalyzerAudioProcessorEditor*> (main.createEditor()));
    if (editor == nullptr)
        return 1;

    for (int pos = 0; pos + 512 <= n; pos += 512)
    {
        head.time = pos;
        for (size_t i = 0; i < procs.size(); ++i)
        {
            juce::AudioBuffer<float> buffer (2, 512);
            buffer.copyFrom (0, 0, signals[i]->data() + pos, 512);
            buffer.copyFrom (1, 0, signals[i]->data() + pos, 512);
            juce::MidiBuffer midi;
            procs[i]->processBlock (buffer, midi);
        }

        if (pos % frame < 512)
            editor->tick (frame / sr);
    }

    auto save = [&] (const juce::String& suffix)
    {
        const auto f = file.getSiblingFile (file.getFileNameWithoutExtension() + suffix + ".png");
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds());
        f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat png;
        return png.writeImageToStream (image, out);
    };

    bool ok = save ("-playing");

    editor->getSpectrumView().setHoverX (150.0f);
    ok = save ("-hover") && ok;

    for (auto& p : procs)
        p->setPlayHead (nullptr);

    return ok ? 0 : 1;
}

} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juce;

    if (argc == 3 && juce::String (argv[1]) == "--snapshot")
        return snapshot (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));

    testPassthrough();
    testTimelineFromPlayHead();
    testRegistry();
    testDistinctColours();
    testState();
    testNames();
    testSineLevel();
    testMasking();
    testPhase();
    testAlignment();
    testSelectionKeepsAverages();

    std::cout << std::endl << (failures == 0 ? "All tests passed." : juce::String (failures) + " test(s) FAILED.")
              << std::endl;
    return failures == 0 ? 0 : 1;
}
