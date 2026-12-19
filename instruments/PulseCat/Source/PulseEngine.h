#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>

/*  Pulse-Cat: a small rhythmic organism.
    Four voices - KICK, BASS, SNARE, METAL - made from oscillators and noise (no samples).
    Each has its own CLOCK (1/4, 1/8, 1/16, triplets, or odd 3/16 and 5/16 that drift against the others) and a
    CHANCE to fire on it. Then the voices talk to each other:
      TRIGGER matrix   when voice A hits, it fires voice B a sixteenth later, with this probability (a chain reaction)
      MOD matrix       voice A's envelope bends voice B's pitch while it rings (they pull at each other)
    LIFE lets everything drift - pitch, timing, decay - so no two bars are the same. SPACE is a delay with dirt in
    its feedback loop. Notes C1 D1 E1 F#1 play the voices by hand. */
namespace pulse
{
    constexpr int numVoices = 4;
    enum Voice { Kick, Bass, Snare, Metal };
    juce::StringArray voiceNames();
    juce::StringArray rateNames();

    struct VoiceSettings { float pitch = 0.5f, decay = 0.4f, tone = 0.5f, level = 0.8f, chance = 0.8f; int rate = 0; };
    struct Settings
    {
        std::array<VoiceSettings, numVoices> v;
        float trig[numVoices][numVoices] {};   // [from][to]
        float mod[numVoices][numVoices] {};
        float life = 0.3f, drive = 0.3f, space = 0.25f, feedback = 0.45f, outDb = 0.0f;
        bool run = false;
        double bpm = 120.0, ppq = 0.0; bool playing = false;
    };

    class Engine
    {
    public:
        void prepare (double sampleRate);
        void hit (int voice, float vel);                    // from MIDI or the screen
        void process (juce::AudioBuffer<float>&, int start, int n, const Settings&, double ppqAtStart, double ppqPerSample, bool clocked);
        void reset();
        std::array<std::atomic<float>, numVoices> glow {};  // for the screen: each voice's envelope
        std::array<std::atomic<int>, numVoices * numVoices> fired {};   // counts how often A fired B

    private:
        struct V { float env = 0, envDecay = 0.999f, pitchEnv = 0, ph = 0, ph2 = 0, hz = 60, vel = 1, refractory = 0, drift = 0, driftT = 0;
                   float noiseLp = 0, bp1 = 0, bp2 = 0, hp = 0; std::array<float, 6> mph {}; };
        struct Pending { int voice = -1, depth = 0; double at = 0; float vel = 0; };
        void start (int v, float vel, const Settings&, int depth);
        float rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed & 0xffffff) / (float) 0x800000 - 1.0f; }
        float rnd01() { return 0.5f + 0.5f * rnd(); }

        double sr = 44100.0; float dt = 1.0f / 44100.0f;
        std::array<V, numVoices> voices;
        std::array<double, numVoices> nextTick {};
        std::array<Pending, 64> pending;
        double now = 0;                 // in beats
        std::array<float, 1 << 17> dl {}, dr {};
        int dpos = 0; float fbLp = 0, fbLpR = 0;
        uint32_t seed = 9001;
        int depthOf[numVoices] {};
    };
}
