# Simple Analyzer: spec

Asked for (2026-11-05): "a plugin I can put on the mixbus in Cubase: select one or more
tracks and superimpose their spectra in different colours, to see where they overlap or
interfere and/or cause phasing issues. Like Melda MMultiAnalyzer stripped down to its
core." He has FabFilter Pro-Q (per-instance spectra and collisions) and knows Cubase's
two-channel Spectral Comparison EQ; he wants quick checks from the mix bus.

Choices: overlay + masking + phase in v1; up to 8 tracks at once.

## Done (v0.1)

- [x] One plugin for every role: pass-through tap on each track, any instance can view.
- [x] Shared in-process registry; names from host track properties; colours unique and
      clickable; UUID identity saved with the project, duplicates refused.
- [x] Timeline-aligned ring buffers; run tracking across jumps; stale-tap handling.
- [x] 1/24-octave power bands, 8192 FFT, Fast/Medium/Slow averaging.
- [x] Overlap shading + hover readout.
- [x] Phase lane: per-band sum gain for a pair, low-end and overall summaries,
      correlation, "flip B" hint.
- [x] Headless tests (alignment, phase maths, masking, state) and `--snapshot`.

## To check in a host

- [x] Cubase: names arrive, distinct colours, overlay and phase lane work on a real
      project (his report, 2026-11-05).
- [ ] Cubase: two instances on duplicated tracks with one polarity-inverted
      show a solid red lane; a stopped transport falls back to spectra only.
- [ ] Cubase: does an instance after a latent plugin see audio late against the timeline
      (expected), and does a latent plugin on *another* track affect it (expected not)?
- [ ] Live 12 and Bitwig (Within Bitwig hosting).

## Later

- Time offset estimate for the pair (GCC-PHAT): "B is 0.8 ms late", for nudging.
- Mid/side or left/right instead of the mono mid.
- Freeze/hold a snapshot to compare against.
- Resizable window.
- Cross-format sharing (VST3 <-> CLAP) through named shared memory.
