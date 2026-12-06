# Freak-Cat

**MIDI** · A remote and a brain for the **Arturia MicroFreak**.

![Freak-Cat](../screenshots/freak.jpg)

## What it does

- **Every MicroFreak control on screen**: oscillator type (all 22 engines), Wave, Timbre, Shape, filter cutoff, resonance, envelope amount, attack, decay, sustain, the cycling envelope (rise, fall, hold, amount), LFO rate, arp / seq rate, glide and Spice. Turn one here and the MicroFreak follows; turn one **on the MicroFreak** and the screen follows. Cubase records every move as automation.
- **RANDOM** – a new, playable sound (pads, plucks, basses ... no noise). **SPICY** – the current sound a step hotter. **Undo** (↶) takes either back.
- **MORPH** – press SET A on one sound, make another, press SET B. Turn MORPH ON and the MORPH knob slides the MicroFreak between them, live (the oscillator type flips in the middle).
- **3 MODULATORS** – a slow sine, triangle, drift or steps on any control: Timbre that breathes, a filter that wanders. More motion than the MicroFreak has on its own – great for ambient.
- **SEND ALL** – sends the whole sound to the MicroFreak at once (after switching it on or changing its patch). A loaded Cubase project sends it automatically.
- It only sends a control when its value really changes (modulated ones at most every 8 ms), so the MIDI is never flooded. When you turn a knob on the MicroFreak, the screen follows and nothing is sent back to fight your hand.

## Connecting it (Cubase, MicroFreak on USB)

1. **Instrument track 1:** *Freak-Cat*. MIDI input = **MicroFreak** (so its knobs reach the screen), Monitor on.
2. **MIDI track 2:** MIDI input = **Freak-Cat - MIDI Out**, MIDI output = **MicroFreak**, Monitor on.
3. Press **SEND ALL**. The top line shows what goes *to* the MicroFreak and what comes *from* it.

The MicroFreak listens on MIDI channel 1 by default (Utility > MIDI on the MicroFreak); set CHANNEL to the same.
**NOTES THRU** passes notes on to the MicroFreak (to play recorded parts). If notes sound twice while you play its keys, turn its *Local Control* off or NOTES THRU off.

---
[All plug-ins](../README.md) · [Install](../Install.md) · [Using it in your DAW](../DAW.md)
