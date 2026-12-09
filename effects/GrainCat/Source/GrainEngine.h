#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

/**
    Grain-Cat: a granulator for any track.

    The input runs into an 8-second circular memory (like a tape loop that keeps overwriting the oldest sound).
    A scheduler fires grains at random moments around DENSITY per second. Every grain is a short slice of the
    memory (SIZE), taken from POSITION seconds back (+ SPRAY at random), played at its own speed
    (PITCH, PITCH SPREAD, maybe backwards = REVERSE), faded in and out by a window so it never clicks,
    and placed somewhere left / right (WIDTH).
    FREEZE stops the recording: the grains keep playing what is in the memory, forever.
    FEEDBACK sends the grains back into the memory: the cloud grows and changes.
*/
namespace grain
{
constexpr int maxGrains = 160;
constexpr double memorySeconds = 8.0;

struct Settings
{
    float density = 20.0f, size = 0.12f, position = 0.3f, spray = 0.2f;
    float pitch = 0.0f, pitchSpread = 0.0f; int pitchMode = 0;      // 0 free, 1 octaves, 2 octaves + fifths
    float reverse = 0.0f, width = 0.7f, window = 0.5f;               // window: 0 soft (hann) .. 1 punchy (flat top)
    bool freeze = false;
    float feedback = 0.0f, tone = 1.0f, mix = 0.6f, level = 0.0f;
    int scale = 0;                   // pitchMode 3 (Scale): 0 major, 1 minor, 2 pentatonic, 3 dorian, 4 japanese, 5 whole tone
    bool sync = false;               // grains on the beat grid instead of at random
    float division = 0.25f;          // grid step in beats (0.25 = 1/16)
    double bpm = 120.0, ppq = -1.0;  // the host's tempo and beat position at the block start (-1 = not playing)
    bool keys = false;               // KEYS: grains play only while MIDI notes are held, at the notes' pitch
    float release = 0.8f;            // KEYS: how long the cloud fades after the last key
    float space = 0.0f, spaceSize = 0.75f;   // the built-in reverb on the grains
};

class Engine
{
public:
    void prepare (double sampleRate, int blockSize);
    void reset();
    void setSettings (const Settings& s) noexcept { settings = s; }
    void process (juce::AudioBuffer<float>&);
    /** SAMPLE: put a sound into the memory (any thread but the audio one); it is held there like FREEZE until clearSample().
        A short sample is repeated to fill the 8 s. */
    void loadSample (const juce::AudioBuffer<float>& audio, double audioRate);
    void clearSample() { clearPending.store (true); }
    std::atomic<bool> sampleHeld { false };
    void noteOn (int note, float velocity);
    void noteOff (int note);
    void pitchBend (float semis) { bend = std::pow (2.0, semis / 12.0); }   // every grain plays this much higher / lower
    void allNotesOff() { held.clear(); }

    // for the screen
    static constexpr int overviewSize = 256;
    std::array<std::atomic<float>, overviewSize> overview {};       // the memory's loudness, newest on the right
    std::array<std::atomic<float>, 48> grainPos {};                  // where some grains read (0 = oldest .. 1 = now), -1 = none
    std::array<std::atomic<float>, 48> grainAmp {};
    std::array<std::atomic<float>, 48> grainPitch {};                // semitones
    std::array<std::atomic<float>, 48> grainRate {};                 // < 0 = backwards
    std::atomic<float> gateLevel { 1.0f };
    std::atomic<int> activeGrains { 0 }, overviewNewest { 0 };

private:
    struct Grain
    {
        bool on = false;
        double pos = 0.0, rate = 1.0;      // read position in the memory (samples), step per sample
        int age = 0, length = 1;
        float gl = 0.7f, gr = 0.7f, semis = 0.0f;
    };
    struct Held { int note; float vel; };
    std::vector<Held> held;
    void spawn();
    float read (const std::vector<float>& buf, double pos) const;
    float windowAt (float x) const;

    Settings settings;
    double sr = 48000.0;
    std::vector<float> memL, memR;
    int writePos = 0, memLen = 1;
    struct Pending { std::vector<float> l, r; };
    std::unique_ptr<Pending> pending;
    juce::SpinLock pendingLock;
    std::atomic<bool> clearPending { false };
    void takePending();
    int filled = 0;   // samples recorded since prepare; FREEZE holds only once there is 2 s to hold
    std::array<Grain, maxGrains> grains;
    double untilNext = 0.0;
    juce::Random rnd { 0x6a17 };
    juce::dsp::StateVariableTPTFilter<float> toneFilter;
    float fbL = 0.0f, fbR = 0.0f;
    float gate = 0.0f;
    double bend = 1.0;
    double syncPpq = 0.0; long long lastSlot = -1;
    std::vector<float> wetL, wetR;
    juce::dsp::Reverb reverb;
    float quantise (float semis) const;
    int overviewCounter = 0;
    float overviewPeak = 0.0f;
    int overviewHead = 0;
};
} // namespace grain
