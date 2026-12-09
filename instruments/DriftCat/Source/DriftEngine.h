#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

/**
    Drift-Cat: an ambient machine in one plug-in.

      GENERATOR  several loops of different lengths (Brian Eno, "Music for Airports"); each one, when it comes
                 round, plays one note of the scale. The lengths do not divide into each other, so the notes keep
                 meeting in new ways and the music never repeats.
      DRONE      4 oscillators that never stop (the root, a fifth, an octave...), each drifting a few cents,
                 breathing in level and wandering in space.
      VOICES     4 oscillator types the generator (and your own keys) play as slow swells.
      EFFECTS    a breathing low-pass, SMEAR (the sound blurred into a cloud), SHIMMER (an octave above, into the
                 room), TAPE (wow, flutter) and LO-FI, and a long room (convolution with a decaying noise burst).
    12 oscillator types: off, sine, triangle, saw, square, PWM, supersaw, FM, fold, formant (a choir),
    glass (inharmonic partials), organ, noise (tuned to the note).
*/
namespace drift
{
constexpr int numTypes = 13;      // including "off"
constexpr int maxVoices = 24;
constexpr int numDrones = 4, numVoiceTypes = 4, maxLoops = 6;
juce::StringArray typeNames();
juce::StringArray scaleNames();

/** A slow random curve -1..1: a new random point every 1/rate seconds, straight lines in between (as in the prototype). */
struct SlowRandom
{
    void reset (juce::Random& r, float rate);
    float next (int samples);                // advances by `samples`, returns the value
    float value = 0.0f, from = 0.0f, to = 0.0f, pos = 0.0f, len = 1.0f;
    juce::Random* rnd = nullptr;
};

/** One oscillator of any type, band-limited (polyBLEP for the edges). */
struct Osc
{
    void start (int type, juce::Random&, double sampleRate);
    float tick (double freq);                // one sample
    int type = 0;
    double sr = 48000.0, ph = 0.0, ph2 = 0.0;
    std::array<double, 7> sp {};             // supersaw phases
    std::array<double, 4> gp {};             // glass partial phases
    std::array<double, 5> op {};             // organ partial phases
    float s1[3] {}, s2[3] {};                // state-variable filters (formant bands / noise band)
    float fmIdx = 1.2f, foldAmt = 1.6f, width = 0.25f, formantShift = 1.0f;
    SlowRandom wobble;
    juce::uint32 seed = 1;
    int count = 0;
};

struct Settings
{
    bool generator = true;
    int scale = 0, root = 45, loops = 5;
    float length = 8.0f, density = 0.85f, octJump = 0.3f;
    std::array<int, numDrones> droneType { 3, 2, 5, 0 };
    std::array<float, numDrones> droneInterval { -12.0f, -5.0f, 0.0f, 7.0f }, droneLevel { 0.18f, 0.15f, 0.12f, 0.0f };
    std::array<int, numVoiceTypes> voiceType { 3, 5, 6, 2 };
    std::array<float, numVoiceTypes> voiceLevel { 1.0f, 1.0f, 1.0f, 1.0f };
    float voiceGain = 0.22f, attack = 2.5f, hold = 2.0f, release = 3.0f, drift = 1.0f;
    float cutoff = 1300.0f, breath = 0.3f, smear = 0.5f, shimmer = 0.0f, warp = 1.0f, lofi = 0.65f;
    float size = 6.0f, mix = 0.45f, level = 0.0f;
};

class Engine
{
public:
    Engine();
    void prepare (double sampleRate, int blockSize);
    void setSettings (const Settings& s) noexcept { settings = s; }
    void process (juce::AudioBuffer<float>&, const juce::MidiBuffer&);
    void reset();
    int latency() const noexcept { return (int) limL.size(); }

    /** Builds the room for the current SIZE if it changed (call off the audio thread; a timer does it). */
    void updateRoom (float size, bool force = false);

    // for the screen
    std::array<std::atomic<float>, maxLoops> loopPos {}, loopFlash {};
    std::array<std::atomic<int>, maxLoops> loopNote {};
    std::atomic<float> outLevel { 0.0f };
    float bendSemis = 0.0f, bendRange = 2.0f;   // PITCH BEND (+- 2 semitones), from the MIDI in process()

private:
    struct Voice
    {
        bool on = false, held = false, fromKey = false;
        int note = 0;
        float level = 0, pan = 0.5f, att = 1, hold = 1, rel = 1, t = 0, relStart = -1, relFrom = 0;
        Osc osc;
        SlowRandom drift;
    };
    struct Drone { Osc osc; SlowRandom drift, breathe, pan; int type = -1; float fade = 0; };

    void startVoice (int note, float velocity, int type, bool fromKey);
    void renderSynth (float* l, float* r, int n);
    void effects (float* l, float* r, int n);

    Settings settings;
    double sr = 48000.0;
    juce::Random rnd { 0x2026 };
    std::array<Voice, maxVoices> voices;
    std::array<Drone, numDrones> drones;
    std::array<double, maxLoops> loopTime {};
    std::array<bool, 128> keyDown {};

    // effects
    juce::dsp::StateVariableTPTFilter<float> lowpass, highpass, shimmerLp;
    SlowRandom breathCurve;
    std::vector<float> smearL, smearR; int smearPos = 0;
    std::array<float, 10> smearDelay {}; std::array<SlowRandom, 10> smearMod;
    std::vector<float> shimBufL, shimBufR; int shimPos = 0; double shimRead = 0.0;
    std::vector<float> tapeL, tapeR; int tapePos = 0; double tapeT = 0.0; SlowRandom tapeRand;
    float lofiL = 0, lofiR = 0; juce::uint32 hissSeed = 99;
    juce::dsp::Convolution room { juce::dsp::Convolution::NonUniform { 4096 } };
    float roomSize = -1.0f;
    juce::SpinLock irLock;                                  // a finished room waits here for the audio thread
    std::unique_ptr<juce::AudioBuffer<float>> pendingIr;     // (JUCE's convolution queue allows only one thread to feed it)
    std::atomic<float> builtSize { -1.0f };
    juce::AudioBuffer<float> wet;
    std::vector<float> limL, limR; int limPos = 0;
    float limGain = 1, limHold = 1, limAttack = 0.1f, limRelease = 0.0001f; int limHoldCount = 0;
    float polyGain = 1.0f;
    int blockSize = 512;
};
} // namespace drift
