#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace cat
{

/** SUSTAIN PEDAL (CC 64) for an instrument that has none: while the pedal is down, a key you let go keeps sounding -
    its note-off is held back and sent when the pedal comes up (or when the same key is played again).
    Put it first in processBlock:   sustainPedal.process (midi);   It only rewrites the MIDI, so any engine gets a pedal. */
class SustainPedal
{
public:
    void process (juce::MidiBuffer& midi)
    {
        out.clear();
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            const int ch = juce::jlimit (1, 16, msg.getChannel()) - 1;
            if (msg.isSustainPedalOn()) { down[(size_t) ch] = true; continue; }
            if (msg.isSustainPedalOff())
            {
                down[(size_t) ch] = false;
                for (int n = 0; n < 128; ++n)
                    if (held[(size_t) ch][(size_t) n]) { held[(size_t) ch][(size_t) n] = false; out.addEvent (juce::MidiMessage::noteOff (ch + 1, n), m.samplePosition); }
                continue;
            }
            if (msg.isNoteOff() && down[(size_t) ch]) { held[(size_t) ch][(size_t) msg.getNoteNumber()] = true; continue; }
            if (msg.isNoteOn() && held[(size_t) ch][(size_t) msg.getNoteNumber()])
            {
                // the same key again while it rings on the pedal: end the old one first
                held[(size_t) ch][(size_t) msg.getNoteNumber()] = false;
                out.addEvent (juce::MidiMessage::noteOff (ch + 1, msg.getNoteNumber()), m.samplePosition);
            }
            if (msg.isAllNotesOff() || msg.isAllSoundOff()) { for (auto& h : held[(size_t) ch]) h = false; down[(size_t) ch] = false; }
            out.addEvent (msg, m.samplePosition);
        }
        midi.swapWith (out);
    }

private:
    std::array<bool, 16> down {};
    std::array<std::array<bool, 128>, 16> held {};
    juce::MidiBuffer out;
};

} // namespace cat
