# Simple Analyzer

Put it on the tracks you want to compare and on the mix bus. Open any instance, tick
tracks, and their spectra are overlaid in different colours. Two extra layers show
where tracks get in each other's way:

- **Overlap** (amber shading): bands where two or more shown tracks are both loud. Full
  strength when the second-loudest is within 6 dB of the loudest, gone by 18 dB.
- **Phase** (the lane underneath): for a chosen pair A/B, how much louder or quieter
  A + B is than if the two were unrelated, per band. Green above 0 dB means they
  reinforce (+3 dB is identical and in phase). Red below 0 means they cancel when
  summed. The header gives the low end (below 150 Hz) and overall figures, and what
  flipping B's polarity would give when that would help.

A stripped-down take on Melda's MMultiAnalyzer, for quick checks from the mix bus.

## How it works

Each instance passes audio through untouched (no latency, no processing) and publishes
a mono (L+R)/2 copy to a ring buffer that the other instances in the same host process
can read. A plugin on the mix bus only ever gets the summed signal, so this is the only
way it can see individual tracks.

**Phase needs playback.** While the transport runs, every instance writes its audio
at the host's timeline sample position, so the instances line up sample-for-sample even
though the host runs tracks on different threads with different block sizes. While
stopped there is no shared clock: the spectra still work, but the phase lane waits.

## Using it

1. Insert **Simple Analyzer** on each track you want to compare (up to 8 at a time), and
   on the mix bus or wherever you want to look from.
2. Open any instance. Every live instance is listed with a colour swatch and a meter.
   Click a row to show or hide it. Click the swatch to change its colour.
3. Names come from the host's track names (Cubase passes them; others may not). Type in
   **This track** to override.
4. Pick the **Phase pair** at the bottom left and press play.
5. Hover over the spectrum for per-track levels at that frequency.

**Speed** sets how long the spectra and phase lane average: Fast about 0.1 s, Medium
0.3 s, Slow 1.2 s.

## Reading the levels

Each of the 240 bands (1/24 octave, 20 Hz to 20 kHz) shows the power inside it. Pink
noise reads flat and white noise rises 3 dB per octave. A full-scale sine reads 0 dB
above a few hundred Hz. In the low end, where a band is narrower than the 8192-point
FFT's resolution, a pure tone reads somewhat low. Every track goes through the same
maths, so comparisons between tracks are fair at every frequency.

## Host notes

- **Cubase**: plugins load in-process, and track names and colours are passed.
  - *Suspend VST3 plug-in processing when no audio signals are received* (Studio Setup >
    VST Audio System): a suspended track drops out of the view until it gets audio again.
- **Ableton Live 12**: in-process, so instances see each other. Untested so far.
- **Bitwig**: uses the CLAP. Instances only see each other when they share a process:
  set the plugin hosting mode to *Within Bitwig*, or put all of them in one sandbox.
  Untested so far.
- **Use one format everywhere.** VST3 and CLAP are separate binaries, so a VST3 instance
  cannot see a CLAP one.
- **Latency before the analyzer.** An instance placed after a latent plugin on the same
  track (a linear-phase EQ, a lookahead limiter) receives its audio late relative to the
  timeline. That can show up as false comb filtering in the phase lane. Put the
  analyzer before latent plugins when checking phase.

## Building

See `CLAUDE.md`. `.\build.ps1` builds, runs `AnalyzerTest.exe` and installs the VST3
and CLAP. `AnalyzerTest.exe --snapshot out.png` renders the editor without a host.

## Licence

AGPLv3, see `LICENSE`. Built with JUCE (AGPLv3) and clap-juce-extensions.
