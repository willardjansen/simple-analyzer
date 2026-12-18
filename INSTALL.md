# Simple Analyzer: installing and using

Overlay the spectra of several tracks and see where they overlap or cancel.

---

## Install

### Windows

Unzip and put `Simple Analyzer.vst3` in:

```
C:\Program Files\Common Files\VST3\
```

For **Bitwig** (and Reaper, Studio One and other CLAP hosts), you can use
`Simple Analyzer.clap` instead. Put it in:

```
C:\Program Files\Common Files\CLAP\
```

Then rescan plugins in your DAW.

### macOS

The build is universal (Apple Silicon and Intel) and needs macOS 11 or later. It has not
been tested in a DAW on macOS yet. Unzip and put `Simple Analyzer.vst3` in:

```
/Library/Audio/Plug-Ins/VST3/
```

For CLAP hosts, put `Simple Analyzer.clap` in:

```
/Library/Audio/Plug-Ins/CLAP/
```

To install for your user only, use the same folders under `~/Library/Audio/Plug-Ins/`.

The build is not signed with a Developer ID or notarised, so macOS blocks a downloaded
copy and your DAW may report it as broken. Clear the quarantine flag once, in Terminal:

```
xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/VST3/Simple Analyzer.vst3"
xattr -dr com.apple.quarantine "/Library/Audio/Plug-Ins/CLAP/Simple Analyzer.clap"
```

Then rescan plugins in your DAW.

---

## Basic use

1. Insert **Simple Analyzer** on every track you want to compare, and on the mix bus
   (or any track you want to look from). It does not change the sound.
2. Open any instance and click tracks in the list to overlay them (up to 8).
3. Amber shading marks bands where shown tracks are both loud.
4. Choose a **Phase pair** (A and B) and press play. The lower lane turns red where
   A + B lose level by cancelling, and green where they reinforce.

Use the same format on every track: VST3 instances only see VST3 instances, and CLAP
only CLAP.

- **Cubase**: track names fill in automatically. Tested: not yet.
- **Ableton Live** (untested): type a name in **This track** in each instance.
- **Bitwig** (untested): set the plugin hosting mode to **Within Bitwig**, or the
  instances run in separate processes and cannot see each other.

## Fixing a phase problem it finds

- **Red low end, "flip B" shows a gain**: invert B's polarity (Cubase: the Phase button
  in the channel's Pre section; Live: Utility's Phz buttons) and check again.
- **Red bands repeating up the spectrum (a comb)**: the tracks are the same sound a few
  milliseconds apart, as with multi-miked or layered sources. Nudge one in time or
  delay it until the comb goes away.
- Put the analyzer **before** any plugin that adds latency (linear-phase EQ, lookahead
  limiter), or it compares the tracks at slightly different times.

---

## Controls

| Control | What it does |
| --- | --- |
| **This track** | Name the other instances see. Empty uses the host's track name. |
| **Speed** | Averaging: Fast (~0.1 s), Medium (~0.3 s), Slow (~1.2 s). |
| **Overlap** | Shows or hides the amber overlap shading. |
| **Track list** | Click a row to show or hide it; click the swatch to change its colour. |
| **Phase pair** | The two tracks the phase lane compares. |

---

Free and open source under the GNU AGPLv3.
