#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

/*  Meow-Cat's voice. A cat's meow is a tiny song: the mouth opens from "i" through "a" and closes to "u"
    (mi-a-u - the word is the sound), while the pitch rises and then falls. So each voice is:
      a throat (a soft pulse wave at the note's pitch, plus breath noise)
      -> three resonances (formants) that glide along the call's vowel path
      -> an envelope shaped like the call.
    SIZE moves all the resonances (a kitten's tiny mouth is high, a lion's big one low) and adds growl. */
namespace meow
{
    enum Call { Meow, Mew, Mrrp, Yowl, Purr, Hiss, Chirp, Chatter, RandomCall, numCalls };
    juce::StringArray callNames();

    struct Settings
    {
        int call = Meow;
        float size = 0.45f;      // 0 kitten .. 1 lion
        float drama = 0.5f;      // how far the pitch rises and falls
        float breath = 0.25f;    // air in the voice
        float choir = 0.0f;      // 0 one cat .. 1 four cats per key
        float length = 1.0f;     // multiplies every call's length
        float room = 0.3f;
        float outDb = 0.0f;
        float bend = 0.0f;       // pitch wheel, semitones
        float mod = 0.0f;        // mod wheel: a nervous vibrato
    };

    class Engine
    {
    public:
        void prepare (double sampleRate, int blockSize);
        void noteOn (int note, float velocity, const Settings&);
        void noteOff (int note);
        void allOff();
        void process (juce::AudioBuffer<float>&, int start, int n, const Settings&);

        std::atomic<float> level { 0.0f }, mouth { 0.0f }, pitchBend { 0.0f };   // for the face on the screen
        std::atomic<int> lastCall { Meow };

    private:
        struct Svf { float ic1 = 0, ic2 = 0; float band (float x, float g, float k)
            { const float a1 = 1.0f / (1.0f + g * (g + k)), v1 = a1 * (ic1 + g * (x - ic2)), v2 = ic2 + g * v1;
              ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2; return v1; } };
        struct Voice
        {
            bool active = false, released = false;
            int note = -1, call = Meow, delay = 0;
            float baseHz = 440, vel = 1, t = 0, len = 0.7f, rel = 1, size = 0.5f, drama = 0.5f, pan = 0, detune = 1;
            double phase = 0, subPhase = 0;
            float tilt = 0, noiseLp = 0, purrPh = 0, wander = 0, wanderTarget = 0, jit = 0, shim = 1, shimT = 1;
            Svf f[3];
            uint32_t seed = 1;
            float rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed & 0xffffff) / (float) 0x800000 - 1.0f; }
        };
        void start (Voice&, int note, float vel, int call, float sizeOffset, float detuneCents, int delaySamples, float pan, const Settings&);
        float render (Voice&, const Settings&, float& mouthOut, float& bendOut);
        std::array<Voice, 24> voices;
        double sr = 44100.0;
        float dt = 1.0f / 44100.0f;
        juce::Reverb reverb;
        juce::Random random;
        uint32_t seedCounter = 1;
        float meterSmooth = 0;
    };
}
