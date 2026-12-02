# Fat-Cat

**Instrument** · A big, fat hybrid synth that looks and plays like a hardware box.

![Fat-Cat](../screenshots/fat.jpg)

## What it does

> Instrument (VST3 > Synth). Load it, pick a preset from the category buttons (BASS, LEAD, PAD, KEYS, PLUCK, SEQ, FX, WEIRD) and play.

- **2 oscillators**, each one of **13 kinds**: Basic, SuperSaw, Wavetable, FM, Harmonic, String (a plucked string), Vocal (vowels), Chip, Fold, Sync, Noise, **Sample** (your own WAV / AIFF / FLAC, played at the key's pitch, with start, loop and reverse) and **Granular** (tiny overlapping slices of the sample = clouds). Without a file, both play a built-in synthetic **meow**. Each kind has 3 knobs (WAVE, TIMBRE, SHAPE) that do something different; the orange labels above them tell you what.
- **UNISON** (up to 7 copies, detuned and spread across left / right) + **SUB** + **NOISE**. This is the fat part.
- **FILTER**: a Moog-style ladder with drive, or LP 12 / band pass / high pass / notch. ENV 2 and key tracking move it. **FILTER 2** (the F2 tab): LP / band pass / high pass / notch / comb, after the first one (serial) or next to it (parallel). The curve shows what you hear.
- **AMP ENVELOPE**, **ENVELOPE 2**, a **CYCLING ENVELOPE** (rise and fall, looping like an LFO or running once), **2 LFOs** (sine, triangle, saw, square, random, wander).
- **MOD MATRIX**: a grid of dots. Rows are what moves (LFO, envelope, velocity, wheel, pressure, random, the sequencer lane...), columns are what gets moved (pitch, wave, timbre, cutoff, pan, detune...). Click a dot to connect it, drag up / down to set how much, right-click to remove it. You can have up to 8 connections.
- **VOICE**: Poly (up to 8 voices), Mono or Legato, with glide, velocity and bend range. **MPE**: every note gets its own bend (+-48 semitones), pressure and slide (for Roli / Seaboard / Linnstrument).
- **ARP / SEQUENCER**: up, down, up-down, random or as played, 1 to 4 octaves, gate, swing and latch. Or a **16-step sequencer**: drag a step for its note, top light for accent, bottom light for on / off, and two **mod lanes** (green and cyan) each go straight to a target of your choice (cutoff, timbre, pitch...). Hold a key and it transposes.
- **TOUCH** strip: slide on it to send PRESSURE.
- **EFFECTS**: drive, an ensemble chorus (3 swaying copies per side, like a Juno), delay (synced to the tempo), reverb, width. **COLOUR FX**: a **phaser** (the 70s swoosh), **crush** (fewer samples and steps, like old samplers and game consoles), **tape** (the delay becomes a worn tape echo), **shimmer** (a reverb whose tail climbs an octave), a bus **compressor** and a low / high **EQ**.
- **XY PAD**: one finger moves two macros at once. **SCALE LOCK**: pick a scale and root, and every note (and every chord note) snaps into it, so there are no wrong notes.
- **MORPH**: press SET A on one sound and SET B on another, then the MORPH knob slides between them (knobs blend, switches flip in the middle).
- **4 MACROS**: **BRIGHT** (filter, envelope, a touch of resonance), **FAT** (more unison, wider, more sub and chorus, but not louder), **MOTION** (the LFOs breathe the filter and turn the timbre) and **SPACE** (reverb, delay and width together). One knob moves many things, so you can perform with one hand.
- **CHORD**: one key plays a whole chord (octave, fifth, major, minor, sus4, maj7, min7, add9, power). It works with the arp too.
- **SPICE** (like on the MicroFreak): the arp or sequencer varies itself, with different note lengths and loudness, a rest now and then, and an octave jump. **DICE**: a brand new sequence from a minor pentatonic scale, where step 1 always stays your key.
- **BROWSE**: search, favourites, categories and tags that are worked out from the sound itself (Dark, Bright, Hard, Soft, Wide, Lo-Fi, Moving, Mono, Chord, Arp). Save your own sound into a category.
- **SPICY**: every press makes the current sound a step hotter (more drive, unison, bite and movement, a bit different each time). UNDO takes back one press.
- **RANDOM** makes a brand new patch that is still a playable bass, lead, pad, pluck or keys sound. **UNDO** brings the old one back.
- The screen shows both waveforms, the output, the LFOs and the step that is playing.

141 presets in 8 categories, every one measured to the same loudness, from *Fat Saw Bass*, *Reese* and *Acid Line* to *Fat Supersaw Lead*, *Glass Wavetable*, *EP Tines*, *Berlin School*, *Laser*, *Alien Talk*, *Insect Swarm*, *Hyper Saw*, *Phaser Strings*, *Chord Stab*, *Spice Machine*, *Space Cat*, *Shimmer Heaven*, *Granular Meow Cloud*, *Tape Keys* and *Cat Choir*.

**Tip:** set ARP / SEQ to *Sequencer*, route **SEQ** to **CUT** in the matrix and draw the green lane. That gives you a Berlin-school filter line with one finger.

---
[All plug-ins](../README.md) · [Install](../Install.md) · [Every Cat can ...](../Every-Cat.md)
