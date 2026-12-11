#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_data_structures/juce_data_structures.h>

/*  FX-Cat's sound maker. A sound is a RECIPE: a kind (riser, laser, meow...), a seed and a few tweaks.
    The seed decides every hidden detail (pitches, sweeps, layers), so a recipe is tiny to save and always
    renders the same sound again. render() turns a recipe into a stereo sample (done off the audio thread).
*/
namespace fx
{
    enum Kind
    {
        Riser, Downlifter, Whoosh, Impact, Sweep,                 // transitions
        Laser, Coin, Explosion, PowerUp, Jump, Beeps, Glitch,     // game
        Wind, Drone, Metal, Space,                                // atmosphere
        Meow, Purr, Hiss,                                         // cat
        Impossible,                                               // anything goes
        numKinds
    };
    juce::StringArray kindNames();
    /** The generator menu: kinds, then the groups. */
    juce::StringArray generatorChoices();
    /** A random kind from menu entry i (a group or "Anything"). */
    int pickKind (int menuIndex, juce::Random&);
    bool isTransition (int kind);          // can follow the song tempo

    struct Recipe
    {
        int kind = Riser;
        juce::int64 seed = 1;
        // tweaks (1 / 0 = as generated)
        float length = 1.0f;       // x0.25..x4
        float pitch = 0.0f;        // semitones
        float tone = 0.0f;         // -1 dark .. +1 bright
        float grit = 0.0f;         // 0..1 bit crush + drive
        float space = -1.0f;       // -1 = as generated, else 0..1 reverb
        bool reverse = false;
        bool sync = false; int bars = 2;    // transitions: length in bars at the song tempo
        juce::String name() const;
        juce::ValueTree toTree() const;
        static Recipe fromTree (const juce::ValueTree&);
    };

    /** Renders the sound (peak about -1 dBFS). bpm is used when the recipe follows the tempo. */
    juce::AudioBuffer<float> render (const Recipe&, double sampleRate, double bpm);
}
