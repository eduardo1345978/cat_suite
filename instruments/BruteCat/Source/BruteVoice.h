#pragma once
#include <array>

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <memory>

/*  One Brute-Cat voice (a drum lane): a SYNTH engine and a SAMPLER, blended, then DRIVE, FILTER, the amp envelope,
    pan and sends. Each hit is rendered sample by sample on the audio thread; nothing allocates while playing.
*/
namespace brute
{
    enum Engine
    {
        Kick808, HardKick, RumbleKick, Snare, Clap, HatClosed, HatOpen, Tom, Cowbell, Rim,
        FmPerc, Metal, Zap, NoiseHit, Glitch, Bass808, Stab, Screech,
        Kick909, Uptempo, Zaag, Snap, Crash, Ride, Shaker, Conga, Clave, Pipe,
        VoxChop, Hoover, Reese, Siren, Laser, Pluck, Crusher, Boom,
        SoftKick, Brush, Kalimba, Marimba, Bongo, Tick, Woodblock, Bell,
        numEngines
    };
    juce::StringArray engineNames();

    /** The sound library: every engine in 10 flavours. */
    constexpr int flavours = 15;
    juce::StringArray flavourNames();
    struct Flavour { float tone, character, decay, driveAmt; int drive; int filter; float cutoff, reso, pitch; };
    Flavour flavour (int engine, int index);

    enum SampleMode { Classic, PhaseWarp, Granular, Cloner };
    juce::StringArray sampleModeNames();

    enum DriveType { Tube, Tape, Fold, Crush, RateCrush, HardClip, PhaseDist };
    juce::StringArray driveNames();

    juce::StringArray filterNames();     // Off, LP, HP, BP

    /** The built-in samples: first the REAL KIT (real drums, several takes each), then the odd ones; numBuiltIn = the user's own. */
    juce::StringArray sampleNames();
    constexpr int numKit = 104, numOdd = 10, numBuiltIn = numKit + numOdd;
    struct Sample { std::vector<float> data; double rate = 22050.0; };
    int numTakes (int sample);
    /** A take of a built-in sample. For kit sounds the takes go from soft to hard (and alternate), pick by velocity. */
    const Sample& builtInSample (int sample, int take = 0);
    /** Which kit sound suits an engine best (-1 = none). */
    int kitFor (int engine, int variant = 0);

    struct VoiceSettings
    {
        int engine = Kick808;
        float pitch = 0;          // semitones
        float decay = 0.5f;       // 0..1
        float tone = 0.5f;        // engine colour
        float character = 0.5f;   // engine's second macro
        float blend = 0.0f;       // 0 synth .. 1 sampler
        int sampleMode = Classic;
        float sampleStart = 0.0f; // 0..1 of the sample
        int filter = 0; float cutoff = 1.0f, reso = 0.1f;   // cutoff 0..1 (20 Hz..20 kHz)
        int drive = Tube; float driveAmt = 0.0f;
        float pan = 0, level = 0.8f, delaySend = 0, reverbSend = 0;
        int choke = 0;            // voices in the same choke group (1..4) cut each other
        int fx = 0; float fxAmt = 0.5f;   // the voice's own effect: Off, Bitcrush, Chorus, Flanger, Gate, Ring
        bool reverse = false;     // this hit plays backwards: it swells up and stops dead (a sample really plays in reverse)
    };

    class Voice
    {
    public:
        void prepare (double sampleRate);
        /** Start a hit. pitchOffset: semitones from the step; ratchet hits come through here too. */
        void trigger (const VoiceSettings&, float velocity, float pitchOffset, const Sample* sample, uint32_t seed);
        void choke();                                     // a quick fade (choke groups, open hat cut by closed)
        /** Adds this voice into the main, delay and reverb buses. */
        void render (float* L, float* R, float* dL, float* dR, float* rL, float* rR, int n);
        bool isActive() const { return active; }
        float meter = 0;                                  // for the UI
    private:
        float synth();                                    // one sample of the synth engine
        float sampler();                                  // one sample of the sampler
        VoiceSettings s;
        const Sample* smp = nullptr;
        double sr = 44100.0;
        bool active = false;
        float vel = 1, t = 0, dt = 0, baseHz = 50, env = 0, decaySec = 0.5f, revLen = 0;
        double ph[6] {}, fmPh = 0, sPos = 0, sStep = 1;
        float formS[2][2] {};
        float noiseLP = 0, nState1 = 0, nState2 = 0, bp1[2] {}, bp2[2] {}, hp1[2] {};
        float f1[2] {}, f2[2] {};                         // the voice filter (stereo)
        float crushHold = 0; int crushCount = 0;
        float fadeOut = 1, fadeStep = 0;
        juce::Random rng;
        // glitch engine: little random fragments
        int glitchLeft = 0; float glitchHz = 200, glitchWave = 0;
        // the voice effect
        std::array<float, 2048> fxBuf[2] {}; int fxPos = 0; float fxLfo = 0, fxHold[2] {}; int fxCount = 0; float fxRing = 0;
        // granular / cloner
        struct Grain { double pos = 0, step = 1; int left = 0, len = 1; };
        Grain grains[8]; int grainTimer = 0;
    };
}
