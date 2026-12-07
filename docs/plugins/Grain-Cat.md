# Grain-Cat

A pure granulator. Put it on any track (vocal, guitar, synth, drums) and it cuts the sound into tiny
pieces, **grains**, and plays many of them at once: clouds, pads, stutters, reverse rain, choirs.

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

DICE makes a random cloud; Ctrl+Z brings the old one back.

## Presets

Cloud, Soft Fog, Octave Shimmer, Fifths Choir, Octave Down Fog, Reverse Rain, Half Backwards,
Stutter, Glitch Spray, Frozen Moment, Infinite Bloom, Tape Smear.

Tip: on a send/FX track at 100 % wet, Grain-Cat turns any part into an ambient pad behind it.
