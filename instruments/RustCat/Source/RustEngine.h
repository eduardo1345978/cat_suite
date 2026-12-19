#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

/*  Rust-Cat: little old machines that play music.
    SOUND     Clarinet (a reedy, hollow tone: mostly odd harmonics, with breath), Music Box (a steel comb plucked by
              a pin), Pump Organ (two slightly different reeds, wheezing), Tin Bells, Toy Piano (struck metal rods).
    Then the machine itself, on top of every sound:
      RUST    the tape / the mechanism wobbles - the pitch sways slowly (wow) and trembles fast (flutter)
      CREAK   every key clacks the mechanism, and now and then something creaks or a gear ticks
      LO-FI   fewer bits, a lower sample rate - an old sampler, a cheap speaker
      AIR     tape hiss and the hum of the room, only while it plays
      ROOM    a small tin-walled room .. a big old hall */
namespace rust
{
    enum Sound { Clarinet, MusicBox, PumpOrgan, TinBells, ToyPiano, numSounds };
    juce::StringArray soundNames();

    struct Settings
    {
        int sound = Clarinet;
        float tone = 0.5f, rust = 0.35f, creak = 0.3f, lofi = 0.25f, air = 0.25f, room = 0.35f, outDb = 0.0f;
    };

    class Engine
    {
    public:
        void prepare (double sampleRate);
        void noteOn (int note, float vel, const Settings&);
        void noteOff (int note);
        void allOff();
        void process (juce::AudioBuffer<float>&, int start, int n, const Settings&);
        std::atomic<float> level { 0.0f }, wobble { 0.0f }, gear { 0.0f };   // for the screen
        std::atomic<int> activeVoices { 0 };

    private:
        struct Partial { float re = 0, im = 0, cr = 1, ci = 0, decay = 1; };
        struct Voice
        {
            bool active = false, released = false;
            int note = 0, sound = 0;
            float hz = 440, vel = 1, t = 0, env = 0, rel = 1, vib = 0, pan = 0;
            double ph1 = 0, ph2 = 0;
            float breathLp = 0, toneLp = 0;
            std::array<Partial, 4> p;
        };
        float rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed & 0xffffff) / (float) 0x800000 - 1.0f; }
        float renderVoice (Voice&, float pitchMul, const Settings&);

        std::array<Voice, 16> voices;
        double sr = 44100.0; float dt = 1.0f / 44100.0f;
        juce::Reverb reverb;
        uint32_t seed = 4242;
        // the machine
        float wowPh = 0, flutter = 0, flutterT = 0, click = 0, clickLp = 0, creakT = 0, creakHz = 0, creakLeft = 0, creakPh = 0,
              tickT = 0.7f, tick = 0, airGate = 0, hissLp = 0, humPh = 0, holdL = 0, holdR = 0, holdCount = 0, outLpL = 0, outLpR = 0;
        juce::dsp::IIR::Filter<float> clickBp;
    };
}
