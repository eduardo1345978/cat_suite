#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

/**
    Pinball-Cat's engine: music from a pinball table.

    Balls fall (GRAVITY) and bounce around a table. Every BUMPER they hit plays a note - high bumpers play high
    notes, low bumpers low ones, always from the chosen KEY and SCALE (or from the chord you hold: CHORD FOLLOW).
    How hard the ball hits is how loud the note is; where it hits is where it sits left / right.
    On every beat the FLIPPERS kick the balls back up (and THUMP can play a soft kick with them). A ball that falls
    through the gap comes back on the next bar. QUANTIZE moves the notes onto the 1/16 (or 1/8) grid.
    The physics runs inside the audio, 1000 steps a second - so it is always in time with the DAW.
*/
namespace pinball
{
juce::StringArray soundNames();
juce::StringArray scaleNames();
juce::StringArray keyNames();
juce::StringArray quantizeNames();
juce::StringArray flipNames();

constexpr int maxBalls = 8;
constexpr int maxBumpers = 24;
constexpr float tableW = 1.0f, tableH = 1.4f, ballR = 0.018f, gapHalf = 0.07f;

struct Settings
{
    int balls = 2, sound = 0, key = 0, scale = 0, octave = 0, quantize = 1, flip = 0;
    float gravity = 1.2f, bounce = 0.85f, speed = 1.0f, decay = 0.5f, reverb = 0.35f, outDb = 0.0f, thump = 0.0f;
    bool chordFollow = true;
    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
};

class Engine
{
public:
    Engine();
    void prepare (double sampleRate, int blockSize);
    void reset();
    void process (juce::AudioBuffer<float>&, const juce::MidiBuffer& in, juce::MidiBuffer* out, const Settings&);

    /** the table (the screen edits the bumpers, the audio plays them) */
    struct Bumper { std::atomic<float> x { 0.5f }, y { 0.5f }, r { 0.05f }; std::atomic<bool> on { false }; std::atomic<float> flash { 0.0f }; std::atomic<int> note { 60 }; };
    std::array<Bumper, maxBumpers> bumpers;
    void setLayout (int layout);                  // one of the built-in tables
    static juce::StringArray layoutNames();

    /** for the screen */
    struct BallView { std::atomic<float> x { -1.0f }, y { -1.0f }; std::atomic<bool> alive { false }; };
    std::array<BallView, maxBalls> ballView;
    std::atomic<int> score { 0 }, combo { 0 }, flipFlash { 0 };
    std::atomic<float> level { 0.0f };
    void tilt() { tiltRequest = true; }
    void dropBall() { dropRequest = true; }

    /** the note a bumper at height y plays (for tests and the screen) */
    int noteForHeight (float y, const Settings&, const std::vector<int>& held) const;
    long long hitsTotal() const { return hits; }

private:
    struct Ball { float x = 0, y = 0, vx = 0, vy = 0; bool alive = false; int respawnBar = -1; };
    struct Voice { bool active = false; int note = 60; float vel = 1, pan = 0.5f, env = 0, amp = 0; double ph = 0, ph2 = 0, ph3 = 0, hz = 440; float decay = 0.9999f; int sound = 0;
                   std::array<float, 2048> ks {}; int ksLen = 0, ksPos = 0; float ksLast = 0; };
    struct Pending { bool on = false; int wait = 0, note = 60; float vel = 1, pan = 0.5f; };

    void physicsStep (const Settings&, float dt, juce::MidiBuffer* out, int pos, int stepSamples);
    void hit (int note, float vel, float pan, const Settings&, juce::MidiBuffer* out, int pos, int stepSamples);
    void startVoice (int note, float vel, float pan, const Settings&);
    void launch (Ball&, bool plunger);

    double sr = 48000.0;
    std::array<Ball, maxBalls> balls;
    std::array<float, maxBumpers> cooldown {};
    std::array<Voice, 16> voices;
    std::array<Pending, 64> pending;
    std::vector<int> held;                         // (reserved in prepare: no allocation while playing)
    std::array<std::pair<int, int>, 64> noteOffs {}; int numOffs = 0;   // (samples left, note) for MIDI out
    double beats = 0.0, stepAcc = 0.0;
    long long lastBeat = -1;
    long long hits = 0;
    int comboT = 0;
    juce::Random rng { 1977 };
    std::atomic<bool> tiltRequest { false }, dropRequest { false };
    // the thump (a soft kick)
    float thumpEnv = 0.0f; double thumpPh = 0.0;
    juce::Reverb verb;
    juce::SmoothedValue<float> outS;
};
} // namespace pinball
