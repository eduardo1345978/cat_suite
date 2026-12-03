#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "ModalModel.h"
#include <array>
#include <atomic>

/**
    The sound: every voice is the object ringing. 96 modes = 96 decaying resonators (a complex number that
    turns and shrinks every sample). The mallet pushes them for a few ms (STRIKE), or a friction noise keeps
    feeding them while the key is held (BOW, like a wet finger on a glass or a stick on a singing bowl).
    Each mode is pushed as much as the object moves at the struck point, and heard as much as it moves at
    the two microphones. The material decides how fast every mode dies and how far apart the modes sit.
*/
namespace modal
{
constexpr int maxVoices = 24;          // 16 sound, the rest are for notes fading out after being stolen
constexpr int maxSounding = 16;
constexpr int numMaterials = 10;

struct Material { const char* name; float t60, loss, stiff, split; };   // ring time (s), how much faster highs die (per kHz), skin..plate, imperfection
const Material& material (int i);
juce::StringArray materialNames();

struct Settings
{
    Shape shape;
    float material = 0.0f;                 // 0..9, blends neighbours
    float decay = 0.5f, damping = 0.5f, stiffness = 0.5f, imperfection = 0.5f;   // 0.5 = as the material is
    float tune = 0.6f;                     // pull the object's tones towards the harmonic series (like tuning a marimba bar)
    float hardness = 0.5f, velHard = 0.5f, position = 0.3f, spread = 0.2f;
    float bow = 0.0f, bowPressure = 0.5f;
    float damper = 0.3f, stereo = 0.6f;
    float tail = 0.35f, chime = 0.0f;
    float warp = 0.0f, lofi = 0.0f;
    float strum = 0.0f, move = 0.0f;      // STRUM = a chord's notes one after another; MOVE = the strike point wanders over the object       // WARP = worn tape: wow, flutter, every note drifting; LOFI = tape warmth, darker, hiss      // TAIL = how long the room rings; CHIME = the object strikes itself while held (wind)
    float space = 0.3f, echo = 0.0f, echoTime = 0.375f, level = 0.0f, bendRange = 2.0f;
};

class Engine
{
public:
    Engine();
    void prepare (double sampleRate, int blockSize);
    int latency() const noexcept { return (int) limL.size(); }   // the limiter's look-ahead
    void setSettings (const Settings& s) noexcept { settings = s; if (! (s.shape == requested)) { requested = s.shape; builder.request (s.shape); } }
    void process (juce::AudioBuffer<float>&, const juce::MidiBuffer&);
    void strikeAt (int node, float velocity);      // from the screen: hit the object right there (thread safe)
    std::shared_ptr<const Model> model() const { return builder.latest(); }
    void buildNow (const Shape& s) { builder.buildNow (s); }   // message thread: e.g. right after a preset, so its first notes are already right

    // for the screen
    std::array<std::atomic<float>, maxModes> modeLevel {};
    std::atomic<int> lastNode { -1 }, strikes { 0 };
    std::atomic<int> modelSwapsWhileRinging { 0 }, steals { 0 };   // diagnostics
    std::atomic<float> lastHit { 0.0f };
    std::atomic<float> outLevel { 0.0f };

private:
    struct Voice
    {
        bool on = false, held = false, sustained = false, fading = false;
        int note = -1, channel = 1, node = 0;
        juce::uint32 order = 0;
        float velocity = 0, bowAmt = 0, bowTarget = 0, hard = 0.5f;
        float drift = 0.0f, driftTo = 0.0f;       // WARP: this note's own slow wander (cents)
        int contactPos = 0, contactLen = 0;
        float contactSum = 1.0f, tickPrev = 0.0f;
        std::array<float, maxModes> re {}, im {}, cr {}, ci {}, gl {}, gr {}, push {};
        int modes = 0;
        juce::uint32 seed = 1;
        float lp = 0.0f;
        std::shared_ptr<const Model> model;     // the shape this note was struck on (a ringing note never changes shape)
    };

    void handle (const juce::MidiMessage&);
    void start (Voice&, int note, float velocity, int channel, int node);
    void updateVoice (Voice&);
    void restrike (Voice&, float velocity);   // CHIME: hit a ringing voice again at a new spot
    void renderVoice (Voice&, float* l, float* r, int n);
    void renderRange (float* l, float* r, int n);
    void renderSegment (float* l, float* r, int n);
    struct Pending { int note, channel, wait; float velocity; bool released; };
    std::vector<Pending> pending;
    juce::int64 clock = 0, lastOnAt = -1000000;
    int chordIndex = 0;
    double movePhase = 0.0;
    Voice* voiceFor (int note, int channel);

    Settings settings;
    Shape requested;
    Builder builder;
    std::shared_ptr<const Model> current;
    std::array<Voice, maxVoices> voices;
    double sr = 48000.0;
    juce::uint32 orderCounter = 0;
    float bend = 0.0f, wheel = 0.0f, pressure = 0.0f, polyGain = 1.0f;
    bool pedal = false;
    juce::Random rnd { 0x51 };
    std::atomic<int> pendingNode { -1 };
    std::atomic<float> pendingVel { 0.0f };

    // the room: an 8-line feedback delay network (smooth, dense, darker tail)
    struct Fdn
    {
        void prepare (double sr);
        void process (float* l, float* r, int n, float amount, float tail);
        std::array<std::vector<float>, 8> line;
        std::array<int, 8> pos {}, len {};
        std::array<float, 8> damp {};
        std::array<float, 2> diff1 {}, diff2 {};
        std::vector<float> ap1, ap2; int ap1p = 0, ap2p = 0;
        double rate = 48000.0;
        float t60 = 2.5f;
        std::array<float, 8> modPhase {};
    } fdn;
    double wowPhase = 0.0, flutterPhase = 0.0;
    float tapeCents = 0.0f, lofiL = 0.0f, lofiR = 0.0f;
    juce::uint32 hissSeed = 77;
    std::vector<float> limL, limR;
    int limPos = 0;
    float limGain = 1.0f, limAttack = 0.1f, limRelease = 0.0001f, limHold = 1.0f;
    int limHoldCount = 0;
    std::vector<float> echoL, echoR;
    int echoPos = 0;
    float echoLp = 0.0f, echoLpR = 0.0f, echoTimeNow = 0.375f;
};
} // namespace modal
