# Next session

## Where things stand (2026-11-05)

Built in one session from his request: "a plugin on the Cubase mixbus where I select
tracks and superimpose their spectra in different colours, to see overlap and phasing
issues; MMultiAnalyzer stripped down to its core." He has Pro-Q (per-instance spectra)
and knows Cubase's 2-channel Spectral Comparison EQ; this is for quick mixbus checks.

- `8900ee7` scaffold: shared in-process taps, overlay of up to 8 tracks, amber overlap
  shading, hover readout, phase lane (per-band sum gain for a pair, low-end/overall,
  correlation, "flip B" hint).
- `b2db4d1` after his first Cubase run: many tracks were all lime. More instances
  than colours had wrapped onto the same index. The palette is now 10 colours, shown
  tracks are made distinct (`TapRegistry::makeDistinct`), and the "n / 8 shown" count
  repaints on toggle.
- He tried it in Cubase on a real project (17+ instances) and reported "It all seems
  to work perfectly." Installed locally (VST3 + CLAP). Local git only: no GitHub
  github.com/willardjansen/simple-analyzer (2026-11-05). v0.1.0 released for Windows the same day.

## Open

1. Not confirmed yet: the specific Cubase checks in SPEC.md "To check in a host"
   (polarity-inverted duplicate shows a solid red lane; latent plugin before the
   analyzer shows a false comb). Ask whether he ran them before changing anything.
2. Offered, not decided: an overlap mode that shades only the A/B pair. With 6+
   tracks shown, the shading covers nearly the whole spectrum.
3. Live 12 and Bitwig ("Within Bitwig" hosting) untested.
4. Ask before the next release or making the repo public.
5. Feature ideas in SPEC.md "Later" (time-offset estimate for the pair is the most
   useful one).
