# Working in this repo

A JUCE 9 VST3/CLAP analyzer. Every instance publishes its track's audio to a shared
in-process registry, and any instance's window overlays the spectra of the tracks you
pick, with overlap shading and a pair-wise phase (sum gain) lane. Read `README.md` for
the model and `SPEC.md` for what is done and planned.

## Build and test

```powershell
.\build.ps1          # configure if needed, build Release, run tests, install
```

CMake is **not on PATH**. Use `C:\Program Files\CMake\bin\cmake.exe` if invoking it
directly. Generator `Visual Studio 17 2022 -A x64`.

**Run `AnalyzerTest.exe` after every change to Tap, MultiAnalysis or the processor.**
`AnalyzerTest.exe --snapshot out.png` renders the editor with four instances (Mix Bus,
Kick, Bass, Pad: the bass is a polarity-flipped 55 Hz against the kick) for layout checks.

Installing fails while a host has the plugin open. Ask for the host to be closed rather
than retrying.

Releases follow the other Simple plugins: bump `project(... VERSION ...)`, write
`RELEASE_NOTES.md` (the workflow reads it), tag `v*` and push the tag.

## Layout

- `Tap` is one instance's published audio: a lock-free mono ring buffer plus identity
  (UUID, name, colour). `TapRegistry` is every live tap, shared through
  `juce::SharedResourcePointer`.
- `MultiAnalysis` (message thread only) reads taps, runs the FFTs and produces levels,
  masking and the pair result.
- `SpectrumView` / `PhaseView` draw it. `TrackList` is the instance list.
- `ViewSettings` lives in the processor, so the window can close and reopen and keeps
  its selection. It is saved with the project.

## Conventions

- JUCE house style: `juce::` qualified, no `using namespace`, Allman braces, space before
  the argument paren, 4 spaces.
- Keep `juce_recommended_warning_flags` clean (C4459: no namespace-scope names like
  `mask`, `width` that JUCE headers shadow).
- Audio-thread code allocates nothing and takes no locks. `Tap::write` is all it does.
- No namespace-scope objects initialised from another file's statics (an editor bug in
  Simple Transient only showed in the DLL). `--snapshot` cannot catch this; check in a host.

## Invariants: do not "simplify" these away

- **Audio passes through bit-identical with zero latency.** `testPassthrough` pins it.
- **Taps write at the host timeline position while playing.** That is the only thing that
  aligns tracks for phase; the host runs them on different threads with different block
  sizes. While stopped there is no shared clock: spectra yes, phase no.
- **Analysis reads all taps at one common end position** (the minimum written) and only
  inside every tap's current unbroken run. A jump (locate, cycle wrap) starts a new run.
- **Taps not written for 300 ms are silent**, not aligned-to (Cubase suspends plugins on
  silent tracks; a stalled tap would otherwise freeze the common position).
- **Instance identity is a UUID saved in the plugin state**, so selections survive project
  reloads. A restored id that another live instance already has (a duplicated track) is
  refused: `TapRegistry::claimId`.
- **Sum gain uses averaged auto and cross spectra**:
  10 log10 ((Saa + Sbb + 2 Re Sab) / (Saa + Sbb)). Average the spectra, not the dB values.
- Band levels are power within the band (pink reads flat). Bands narrower than a bin
  interpolate between two bins. Don't switch to per-bin peaks: the masking floor and the
  tests assume this scale.
- `speed` is stored by index; the CLAP_ID and plugin codes are stored in users' projects:
  never change them.
