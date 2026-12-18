## Simple Analyzer 0.1.1

The first macOS build. The plugin itself is unchanged from 0.1.0, so on Windows there is no
need to update.

- **macOS download**, VST3 and CLAP, universal (Apple Silicon and Intel), for macOS 11 or later.
  It is not notarised, so you need to clear the quarantine flag once: see `INSTALL.md`.

## Simple Analyzer 0.1.0

The first release: a free VST3/CLAP analyzer that overlays the spectra of several tracks
in one window. Use it for quick checks from the mix bus to see where tracks overlap or
cancel each other out. A stripped-down take on multi-track analyzers like Melda's
MMultiAnalyzer.

- **Overlay up to 8 tracks.** Put Simple Analyzer on each track you want to compare and
  on the mix bus. Open any instance and click tracks to show them, each in its own
  colour. In Cubase, track names fill in automatically.
- **Overlap.** Amber shading marks the bands where two or more shown tracks are both
  loud. Hover for each track's level at that frequency.
- **Phase.** Pick two tracks and press play. The lower lane shows, per band, whether
  they reinforce (green) or cancel (red) when summed, with a low-end figure and a hint
  when flipping one's polarity would help.
- **Changes nothing.** Audio passes through untouched, with no latency.

**Windows and macOS** (universal). The macOS build has not been
tested in a DAW yet. **Tested in Cubase on Windows.** Ableton Live and Bitwig should work but
are untested. In Bitwig, use the CLAP with plugin hosting set to *Within Bitwig*. Use the
same format (VST3 or CLAP) on every track. See `INSTALL.md` in the download.
