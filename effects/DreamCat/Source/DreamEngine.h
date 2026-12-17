#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <vector>

/**
    Dream-Cat: an effect that listens, remembers, and dreams.

    Everything you play is cut into small GRAINS and kept in a MEMORY (a few seconds up to half a minute). For each grain
    it remembers how it starts and how it ends (how loud, how bright). When it dreams, it plays the memory back - but
    not in order: after each grain it jumps to another grain that STARTS the way this one ENDS. That is a Markov chain:
    the dream is made only of things you played, stitched together where they fit, so it sounds like a new
    variation of your own playing. WEIRD lets it make stranger jumps (and play grains backwards or an octave away).

    Stop playing and the cat falls asleep: the dream fills the silence. Play again and it wakes up.
*/
namespace dream
{
struct Settings
{
    float dream = 0.5f;       // 0..1: how much of the dream you hear (the rest is the live sound)
    float weird = 0.3f;       // 0 = faithful (mostly the real order) .. 1 = strange jumps, reversed, octaves
    float grainMs = 180.0f;   // grain length
    float memorySec = 8.0f;   // how far back it remembers
    float drift = 0.2f;       // slow tape-like pitch wander of the dream
    float haze = 0.35f;       // dreamy blur: soft top and a cloud of reverb on the dream
    bool freeze = false;      // stop learning: dream only of what is already remembered
    bool sleep = true;        // when you stop playing, the dream takes over
};

class Engine
{
public:
    static constexpr int maxGrains = 1024;
    static constexpr double maxMemorySec = 32.0;

    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (juce::AudioBuffer<float>&, const Settings&);

    // for the screen
    std::array<std::atomic<float>, maxGrains> uiGrainLevel {};
    std::atomic<int> uiGrains { 0 }, uiCurrent { -1 }, uiWrite { 0 };
    std::array<std::atomic<int>, 16> uiPath {};       // the last 16 grains the dream jumped through
    std::atomic<int> uiPathHead { 0 };
    std::atomic<float> uiSleep { 0.0f }, uiInLevel { 0.0f };

private:
    struct Features { float rms = 0, zcr = 0, headRms = 0, headZcr = 0, tailRms = 0, tailZcr = 0; bool valid = false; };
    struct Voice
    {
        int grain = -1;
        double pos = 0.0;        // samples into the grain (can be fractional: pitch)
        double rate = 1.0;       // 1 normal, 2 octave up, 0.5 down; negative = backwards
        int len = 0;             // samples it plays (grain + overlap)
        bool active = false;
    };

    void analyseGrain (int g);
    int chooseNext (int from, float weird);
    void startVoice (Voice&, int grain, float weird);
    float voiceSample (Voice&, int ch) const;
    int grainStart (int g) const noexcept { return g * grainLen; }

    double sr = 48000.0;
    juce::AudioBuffer<float> memory;
    int memLen = 1, writePos = 0, grainLen = 8000, numGrains = 1, lastGrainSettingLen = 0;
    float lastMemorySec = 0.0f;
    std::array<Features, maxGrains> feat {};
    // running analysis of the grain being recorded
    double accSq = 0, headSq = 0, tailSq = 0; int accZc = 0, headZc = 0, tailZc = 0; float lastIn = 0;

    Voice voices[2];
    int nextVoice = 0;
    int samplesToNext = 0;
    int current = -1;
    float sleepAmt = 0.0f, inEnv = 0.0f;
    int quietSamples = 0;
    juce::Random rng;
    float driftPhase = 0, driftValue = 0, driftTarget = 0;

    // haze: a one-pole low-pass and a small diffuse reverb (4 combs + 2 all-passes per side)
    struct Comb { std::vector<float> b; int p = 0; float lp = 0; float run (float x, float fb, float damp)
                  { float y = b[(size_t) p]; lp += (y - lp) * damp; b[(size_t) p] = x + lp * fb; if (++p >= (int) b.size()) p = 0; return y; } };
    struct AllPass { std::vector<float> b; int p = 0; float run (float x)
                     { float y = b[(size_t) p]; float v = x + y * 0.5f; b[(size_t) p] = v; if (++p >= (int) b.size()) p = 0; return y - v * 0.5f; } };
    Comb combs[2][4];
    AllPass aps[2][2];
    float hazeLp[2] {};
    juce::SmoothedValue<float> dreamSm;
};
}
