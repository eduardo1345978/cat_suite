#pragma once

#include <juce_core/juce_core.h>
#include <array>

/**
    The MicroFreak's MIDI map (Arturia MicroFreak manual, Quick Reference; oscillator-type values measured by users
    on the Arturia forum). All CCs are 0..127, on the MicroFreak's MIDI channel (1 by default).

    The oscillator type is special: the MicroFreak SENDS one value per type but ACCEPTS a range, and on newer
    firmware some sent values lie outside the accepted range (it sends 87 for Bass, but 87 received = SawX).
    So there are two tables: one to send (the middle of each accepted range) and one to read what it sends.
*/
namespace freak
{
struct Control { const char* id; const char* name; int cc; float def; };

constexpr int numControls = 18;
inline const std::array<Control, numControls>& controls()
{
    static const std::array<Control, numControls> c { {
        { "type",    "Oscillator Type",   9,  0.0f  },   // a choice, see the tables below
        { "wave",    "Wave",              10, 0.5f  },
        { "timbre",  "Timbre",            12, 0.5f  },
        { "shape",   "Shape",             13, 0.5f  },
        { "cutoff",  "Filter Cutoff",     23, 0.7f  },
        { "reso",    "Resonance",         83, 0.2f  },
        { "fenv",    "Filter Env Amount", 26, 0.5f  },
        { "attack",  "Attack",            105, 0.0f },
        { "decay",   "Decay",             106, 0.4f },
        { "sustain", "Sustain",           29, 0.7f  },
        { "cycrise", "Cycling Rise",      102, 0.3f },
        { "cycfall", "Cycling Fall",      103, 0.3f },
        { "cychold", "Cycling Hold",      28, 0.0f  },
        { "cycamt",  "Cycling Amount",    24, 0.0f  },
        { "lfo",     "LFO Rate",          93, 0.4f  },
        { "arp",     "Arp / Seq Rate",    91, 0.5f  },
        { "glide",   "Glide",             5,  0.0f  },
        { "spice",   "Spice",             2,  0.0f  },
    } };
    return c;
}

constexpr int numTypes = 22;
inline const juce::StringArray& typeNames()
{
    static const juce::StringArray n { "Basic Waves", "SuperWave", "Wavetable", "Harmo", "Karplus Strong", "V. Analog", "Waveshaper",
                                       "Two Op. FM", "Formant", "Chords", "Speech", "Modal", "Noise", "Bass", "SawX", "Harm",
                                       "WaveUser", "Sample", "Scan Grains", "Cloud Grains", "Hit Grains", "Vocoder" };
    return n;
}
// what we SEND for each type: the middle of the range the MicroFreak accepts
inline int typeToCc (int type)
{
    static const int send[numTypes] { 6, 14, 19, 25, 30, 36, 41, 47, 52, 58, 63, 69, 74, 80, 85, 91, 96, 102, 107, 113, 118, 124 };
    return send[juce::jlimit (0, numTypes - 1, type)];
}
// the type whose SEND value is nearest (to go back from a stored / morphed value to a type)
inline int typeFromSendCc (int value)
{
    int best = 0, bestD = 1000;
    for (int i = 0; i < numTypes; ++i)
        if (std::abs (typeToCc (i) - value) < bestD) { bestD = std::abs (typeToCc (i) - value); best = i; }
    return best;
}
// what the MicroFreak SENDS for each type (to read its knob back)
inline int ccToType (int value)
{
    static const int sent[numTypes] { 5, 11, 17, 23, 29, 34, 40, 46, 52, 58, 64, 69, 75, 87, 93, 98, 104, 110, 116, 122, 127, 81 };
    int best = 0, bestD = 1000;
    for (int i = 0; i < numTypes; ++i)
        if (std::abs (sent[i] - value) < bestD) { bestD = std::abs (sent[i] - value); best = i; }
    return best;
}
inline int indexOfCc (int cc)
{
    for (int i = 0; i < numControls; ++i) if (controls()[(size_t) i].cc == cc) return i;
    return -1;
}
} // namespace freak
