# Cat Suite 1.0 – the MIDI Cats

The first stable release. The nine MIDI Cats write notes for any synth in your DAW, and they are now finished, tested and ready to use in real songs.

![The nine MIDI Cats](screenshots/midi-cats-1.0.jpg)

| | |
|---|---|
| [**Chord-Cat**](plugins/Chord-Cat.md) | One-finger chord progressions: 16 pads, voice leading, strum, a progression generator. |
| [**Patt-Cat**](plugins/Patt-Cat.md) | A 4-layer step sequencer for held chords, plus bouncing notes. |
| [**Bend-Cat**](plugins/Bend-Cat.md) | Per-voice pitch bends over MPE: glides, shapes, LFOs, human drift. |
| [**Drum-Cat**](plugins/Drum-Cat.md) | Drum patterns in 13 styles with hand-played timing and ghost notes. |
| [**Orbit-Cat**](plugins/Orbit-Cat.md) | An arpeggiator where every note is a planet on an orbit. |
| [**Bass-Cat**](plugins/Bass-Cat.md) | Bass lines that follow your chords, in 18 styles. |
| [**Micro-Cat**](plugins/Micro-Cat.md) | Microtonal tunings: 37 tunings, its own sound, MPE and an MTS-ESP master (Windows, Mac and Linux). |
| [**Hum-Cat**](plugins/Hum-Cat.md) | Sing or hum a tune and get lead, chords, bass and drums. |
| [**Phase-Cat**](plugins/Phase-Cat.md) | Drifting, phasing rhythms (Steve Reich, Risset) for drums. |

## New in 1.0

- **Undo / Redo everywhere**: ↶ ↷ in every Cat's preset bar, or Ctrl+Z / Ctrl+Shift+Z (Ctrl+Y). Every knob, pad, step and preset change can be taken back (up to 100 steps).
- **No stuck notes**: every Cat was tested with floods of notes, preset changes during playback, block sizes from 1 to 4096 samples, transport jumps, and 44.1 / 48 / 96 kHz. All Notes Off from the DAW now always ends every note.
- **No clipping**: Micro-Cat's own sound has a safety limiter, so big chords never go over 0 dB.

## Download

- **Windows**: `Cat-Suite-Setup.exe` (installs everything) or `Cat-Suite-Windows.zip` (VST3 files to copy yourself).
- **Mac / Linux**: see [Install](Install.md).

Found a bug? [Open an issue](https://github.com/eduardo1345978/cat_suite/issues) – thank you!

---
[All plug-ins](README.md) · [Install](Install.md) · [FAQ](FAQ.md)
