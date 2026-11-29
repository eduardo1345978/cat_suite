# Master-Cat

**Effect** · Mastering with an assistant that listens, sets everything, makes 3 versions, finds problems in the mix and tells you why - and a bubble mixer for your tracks.

![Master-Cat](../screenshots/master.jpg)

## How to master

> Put it LAST on the master (stereo out) bus and leave it on **MASTER**.

1. Pick the **STYLE** and how loud (**TARGET**: Streaming -14 LUFS, Loud / Club -9, Gentle -17).
2. Play the loudest part of the song and press **LISTEN**. After 20 s (or click after 5 s) it sets the whole chain, writes what it did and why, and makes **3 versions**: snapshot **A** gentle, **B** as you asked, **C** loud.
3. **PROBLEMS**: what the master can't fix alone - clipping in the mix, things that vanish in mono, resonances (it puts a narrow cut there and shows where), harshness, sharp S sounds, too much low end, an already-limited mix. Click one to see it on the spectrum.
4. **AMOUNT**: less of everything. **COMPARE**: your original at the *same loudness*. **A B C D**: click to switch versions, right-click to store your own.
5. **EXPORT / IMPORT**: the whole master (settings, snapshots, notes) as a file.

## The chain

Drag the modules in the **CHAIN** to change their order, click one to edit it, click its light to turn it on / off.

| Module | What it does |
|---|---|
| **EQ** | 8 bands (bell, shelves, low / high cut), each on the whole sound, only the **MID** or only the **SIDE**. Drag the dots on the spectrum, mouse wheel = Q, double-click empty space = a new band, right-click = type / mid-side |
| **Dynamics** | 3 bands (lows / mids / highs), each with its own compressor - glue and evenness |
| **Transient** | sharper or softer drum hits, longer or shorter tails |
| **Saturation** | tape-like rounding: thickness and warmth |
| **Exciter** | new high harmonics: sparkle without boosting hiss |
| **Imager** | the width of lows / mids / highs (lows at 0 % = **mono bass**) |
| **Clipper** | shaves the sharpest peaks before the limiter (louder with less limiting) |
| **Limiter** | loud without going over the ceiling (looks 1.5 ms ahead, true-peak aware) |

**Meters:** LOUD (LUFS integrated / short-term / momentary, true peak, LRA, PLR, how hard every module works, correlation), SCOPE (vectorscope), SPECTRO (spectrogram), HISTORY (2 minutes of loudness + the loudness histogram).

## The bubble mixer (MIX)

Put Master-Cat on your tracks too and switch each one to **TRACK**. On the master, click **MIX**: every track is a bubble (its DAW name and colour). Drag left / right = pan, up / down = volume, mouse wheel = width, right-click = mute / solo, double-click = reset. Big bubble = loud right now, colour = bright or deep sound. The moves are the track's own parameters, so the DAW can automate them.

13 presets (Start Here, Balanced Polish, EDM / Club Punch, Hip-hop Weight, Rock Glue, Lo-fi Warmth, Acoustic Clarity, Ambient Space, Loud & Proud, Warm Tape, Wide & Airy, Punchy Drums, Just Limit).

---
[All plug-ins](../README.md) · [Install](../Install.md) · [Every Cat can ...](../Every-Cat.md)
