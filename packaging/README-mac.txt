CAT SUITE - Mac plug-ins (VST3)
===============================

Works on every Mac with macOS 11 (Big Sur) or newer: Apple Silicon (M1, M2, M3, M4) and Intel.

How to install
1. Quit your DAW (Cubase, Ableton, Reaper ...).
2. Right-click (or Control-click) "Install Cat Suite.command" and choose Open, then Open again.
   (The first time macOS asks because the Cats are not from the App Store. Double-clicking
   only works after this.)
3. Open your DAW and rescan the plug-ins (Cubase: Studio > VST Plug-in Manager > Rescan).

The plug-ins are copied to your own VST3 folder (no password needed):
    ~/Library/Audio/Plug-Ins/VST3

If macOS still says a Cat "is damaged" or "can't be opened", open Terminal and run:
    xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/*-Cat.vst3

The live looper program Cat Loop (folder Apps): drag Cat-Loop.app into Applications, then right-click it >
Open > Open the first time. Allow the microphone when it asks (that is how it records). Pick your sound card in
SETUP > Sound card & MIDI.

Install by hand instead: copy the .vst3 folders from VST3 into ~/Library/Audio/Plug-Ins/VST3
(in Finder: Go > Go to Folder..., paste that path).

What is inside (folder VST3):
    Chord-Cat, Patt-Cat, Bend-Cat, Drum-Cat, Orbit-Cat, Bass-Cat   - MIDI generators
    Sing-Cat   - choir of cats and people
    Glide-Cat  - gliding poly synth
    Talk-Cat   - singer with lyrics (English, Slovak, Japanese, Cat)
    Muse-Cat   - writes whole songs (your own words and chords too)
    Life-Cat   - a living ecosystem that makes music
    Echo-Cat   - echo and shimmer space for vocals and instruments (an audio effect)
    Micro-Cat  - microtonal tunings (37 + your own) for any MPE synth
    Phase-Cat  - drifting, phasing rhythms (Steve Reich, Risset) for drums
                 (Glide/Sing/Talk-Cat follow it over Cat Link; MTS-ESP synths too, with
                 the free MTS-ESP library the installer offers)
    Hum-Cat    - sing or hum a tune: get the melody, chords, bass and drums as MIDI
                 (put it on the audio track with your microphone, or drop a recording on it)
    Glitch-Cat - every note falls apart into bugs: one MADNESS knob from a warm wobbly pad to rolls,
                 stutters, reversed bits and broken rhythms (an instrument, with its own beat)
    Molten     - an effect that melts the sound: HEAT from warm to molten (fat, dirty, never
                 louder - auto gain), drips that fall lower and lower, a tape-like wobble
    Swarm      - a granular effect that lives: the sound becomes a cloud of grains (dreamy, dark,
                 chopped in time, wild - drag the point on the nebula), LIFE, FREEZE, the dice
    Vortex     - an effect that never stops rising (or falling): copies of the sound an octave apart
    Gate-Cat   - an effect that chops any sound into a rhythm you draw (16 steps, swing)
    Halo-Cat   - a singing choir with planets that ring bells (hold one key: a whole progression)
    Hero-Cat   - a lead synth for game / anime melodies: chord lock, a waterfall arp, guitar / strings / flute / choir models
    Chop-Cat   - glitches drums in time: stutter, rolls, reverse, tape stop, scatter (live pads / MIDI keys, sequencer, chaos)
    Master-Cat - mastering with an assistant: it listens, sets EQ, dynamics, width and loudness, and explains why
    Pinball-Cat - music from a pinball table: balls hit bumpers, every bumper is a note, the flippers kick on the beat
    Fat-Cat - a big fat hybrid synth like a hardware box: 11 oscillator kinds, unison, a ladder filter, a mod matrix, arp and sequencer
    Prism-Cat - strike or bow a real 3D object: physical modelling of glass, metal, wood and stone
    Drift-Cat - an ambient machine: loops of different lengths that never repeat, drones, smear, shimmer, tape and a long room
    Pad-Cat - a pad synth with soul: warm, glass, dark and dreamy pads that are never quite the same twice
    FX-Cat - a sound-effects generator: risers, impacts, lasers, coins, wind, drones, meows and impossible noises, one per key; drag them out as WAV
    Brute-Cat - a brutal (and soft) drum machine: 8 voices (44 synth engines, 660 library sounds + a sampler), a deep step sequencer, DICE in 7 styles, a crushing master, live stutters
                 glide up forever (a Shepard spiral), or filters sweep through it; in time with the song, its own endless tone
    Negative   - a photo you can hear: a photo becomes sound (its spectrogram shows the photo),
                 exact / musical / texture, paint and write text on it, hide it in a song; an instrument, and a program (Negative.exe)
