#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>

/*  Pad-Cat's sound engine.

    One voice = BODY (a stack of 1-7 detuned oscillators that morph sine > triangle > saw > square)
              + AIR  (glassy partials, a breathy choir or tape hiss, on top)
              + SUB  (a sine an octave down)
    -> a warm low-pass filter that BLOOMS open with its own slow envelope
    -> a soft tube (warmth) -> the amp envelope.

    What gives it soul: every voice drifts in pitch on its own slow random walk, every note starts a
    little differently (attack, filter, stereo place), vibrato only arrives after the note has settled,
    and the filter breathes. Nothing is exactly the same twice, like a real analogue string machine.

    After the voices: an ensemble chorus and a big, soft stereo room (an 8-line feedback delay network).
*/
namespace pad
{
    struct Settings
    {
        float shape = 0.55f;       // 0 sine .. 0.33 triangle .. 0.66 saw .. 1 square
        int   unison = 5;          // 1..7 oscillators per voice
        float detune = 0.25f;      // 0..1 (up to +-35 cents)
        float spread = 0.7f;       // stereo width of the stack
        float sub = 0.15f;
        float air = 0.25f;         // level of the air layer
        int   airType = 0;         // 0 glass, 1 choir, 2 breath
        float cutoff = 2200.0f;
        float reso = 0.15f;
        float bloom = 0.5f;        // how far the filter opens on each note
        float bloomTime = 2.5f;    // seconds it takes to open
        float attack = 1.2f, decay = 2.0f, sustain = 0.85f, release = 3.0f;
        float motion = 0.35f;      // filter breathing + vibrato after the note settles
        float drift = 0.4f;        // per-voice analogue pitch wander
        float warmth = 0.3f;       // soft tube saturation
        float chorus = 0.4f;
        float size = 0.6f;         // room size 0..1
        float damp = 0.5f;         // room darkness
        float mix = 0.35f;         // room wet
        float level = -6.0f;       // dB
        float bendRange = 2.0f;
    };

    class Engine
    {
    public:
        Engine();
        void prepare (double sampleRate, int maxBlock);
        void setSettings (const Settings& s) { set = s; }
        /** Renders into the stereo buffer (replaces its content); notes come from the MIDI. */
        void process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi);
        void allOff();

        // for the editor
        static constexpr int maxVoices = 12;
        std::array<std::atomic<float>, maxVoices> uiLevel {};     // each voice's loudness 0..1
        std::array<std::atomic<int>, maxVoices> uiNote {};
        std::atomic<float> uiOut { 0.0f };

    private:
        struct Voice
        {
            bool active = false, releasing = false;
            int note = 0; float vel = 0; uint64_t age = 0;
            double phase[7] {}, subPhase = 0, airPhase[6] {};
            float env = 0, envStage = 0;  // 0 attack, 1 decay/sustain, 2 release
            float fenv = 0;               // the bloom 0..1
            float ic1[2] {}, ic2[2] {};   // two SVF states per channel (24 dB)
            float driftVal = 0, driftTarget = 0; int driftCount = 0;
            float vibAge = 0, lfoPhase = 0, lfoRate = 0.2f;
            float attackMul = 1, cutMul = 1, pan = 0;    // this note's own little differences
            float noiseLP[2] {}, formant[3][2][2] {};
            float fade = 1;               // quick fade when a voice is stolen
            bool stealing = false; int pendingNote = -1; float pendingVel = 0;
        };

        void noteOn (int note, float vel);
        void noteOff (int note);
        void start (Voice&, int note, float vel);
        void renderVoice (Voice&, float* l, float* r, int n);
        void effects (float* l, float* r, int n);

        Settings set;
        double sr = 44100.0;
        std::array<Voice, maxVoices> voices;
        uint64_t counter = 0;
        float bend = 0;                   // semitones
        bool held[128] {};
        juce::Random rng { 0x9ad };

        // chorus
        std::vector<float> chBuf[2]; int chPos = 0; float chPhase = 0;
        // room: 8-line FDN
        static constexpr int lines = 8;
        std::vector<float> dl[lines]; int dlPos[lines] {}; int dlLen[lines] {};
        float dlLP[lines] {}; float roomModPhase = 0;
        std::vector<float> preL, preR; int prePos = 0;
        float levelSmoothed = 0.5f, outPeak = 0;
    };
}
