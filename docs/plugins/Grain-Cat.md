# Grain-Cat

A pure granulator. Put it on any track (vocal, guitar, synth, drums) and it cuts the sound into tiny
pieces, **grains**, and plays many of them at once: clouds, pads, stutters, reverse rain, choirs.

## Two versions

- **Grain-Cat** (effect): put it on any track, it grains what plays there. Or drop a sound file on its memory.
- **Grain-Cat Keys** (instrument): Cubase > Add Instrument Track > Grain-Cat Keys. Play it from the keys straight away
  (it has its own built-in sound), or drop any sample onto the memory and play that. C4 = the sample's own pitch.

## How it works

Grain-Cat always remembers the **last 8 seconds** of the input (the MEMORY at the top). Every grain
reads a short piece of that memory, fades in and out, and plays. Many grains together = a cloud.

| Knob | What it does |
|---|---|
| DENSITY | how many grains per second (0.5 to 100) |
| SIZE | how long each grain is (10 ms clicks to 1 s smears) |
| POSITION | how far back in the memory the grains read (0 = now) |
| SPRAY | random scatter around POSITION - more = blurrier, less = more rhythmic |
| PITCH | transposes every grain (±24 semitones) |
| SPREAD + mode | random pitch per grain: Free, Octaves only, or Octaves + Fifths (always in tune) |
| REVERSE | how many grains play backwards |
| WIDTH | how far grains spread left and right |
| SHAPE | the grain envelope: Soft (smooth pads) to Punchy (rhythmic) |
| FREEZE | stops recording: the grains keep playing the frozen moment forever |
| FEEDBACK | grains are fed back into the memory: endless, blooming tails |
| TONE | darkens the grains |
| DRY/WET, VOLUME | the mix and the output level |

| SPACE, ROOM | a reverb only on the grains (the dry track stays clear) |

### Pitch by scale
PITCH MODE **Scale** + a SCALE (Major, Minor, Pentatonic, Dorian, Japanese, Whole Tone): SPREAD picks
random pitches, but only notes of that scale.

### MOVE 1 and MOVE 2
Two LFOs. Pick a TARGET (Position, Size, Density, Spray, Pitch, Spread, Reverse, Width, Tone, Feedback,
Dry/Wet, Space), a SHAPE (Sine, Triangle, Drift = glides between random points, Steps = jumps), RATE and
DEPTH. The knob being moved shows a pink dot where the LFO has pushed it right now.

### RHYTHM & KEYS
- **SYNC**: grains fire exactly on the song's grid (1/4 ... 1/32, triplets), locked to Cubase's tempo.
- **KEYS**: grains play only while you hold MIDI notes, at the notes' pitch (C4 = original pitch).
  Chords work: every grain picks one of the held notes. RELEASE = how long the cloud fades after you let go.
  In Cubase: on a MIDI track set the output to Grain-Cat.

DICE makes a random cloud (with movement); Ctrl+Z brings the old one back.

## Presets

Cloud, Soft Fog, Octave Shimmer, Fifths Choir, Octave Down Fog, Reverse Rain, Half Backwards,
Stutter, Glitch Spray, Frozen Moment, Infinite Bloom, Tape Smear, Wandering Cloud, Breathing Pad,
Scale Sparkles, Dorian Mist, 16th Chop, Triplet Stars, Granular Keys, Frozen Keys, Cathedral.

Tip: on a send/FX track at 100 % wet, Grain-Cat turns any part into an ambient pad behind it.
