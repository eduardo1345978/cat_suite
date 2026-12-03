#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

/**
    Prism-Cat: an additive "crystal" synth.

    Every voice is up to 48 pure sine partials (harmonics). The crystal decides how loud each one is:
      SHAPE    morphs between 5 crystals: tetrahedron (soft, triangle-like), cube (hollow, square-like),
               octahedron (bright, saw-like), dodecahedron (a vocal glow) and icosahedron (bells).
      FACETS   how many partials there are (4 = glassy flute ... 48 = full and rich).
      REFRACT  stretches the partials apart (f_k = f * k * sqrt(1 + B k^2)), like real glass / bells.
      CLARITY  dark ... brilliant (a tilt over the partials).
      SPIN     the crystal turns; every partial lights up when "its face" turns to the light (DEPTH = how much).
      SPARKLE  partials flicker on their own, like light in a gem.
      GLOW     partials are spread left / right and detuned a little = width and shimmer.
      BLOOM    high partials grow in later than low ones (the sound "crystallises").
      DAMP     high partials die away sooner (glass -> felt).
    The oscillators are rotating complex phasors (no sin() per sample), the amplitudes glide per sample
    (no zipper noise), every voice is normalised so a bright crystal is not louder than a soft one.
*/
namespace prism
{
constexpr int maxPartials = 48;
constexpr int maxVoices = 12;

struct Settings
{
    float shape = 2.0f, facets = 32.0f, refract = 0.1f, clarity = 0.55f;
    float spin = 0.25f, depth = 0.4f, angle = 0.0f, sparkle = 0.2f, glow = 0.4f;
    float bloom = 0.3f, damp = 0.3f;
    float attack = 0.02f, decay = 1.2f, sustain = 0.7f, release = 1.2f;
    float velBright = 0.5f, bendRange = 2.0f, level = 0.0f;
    float space = 0.35f, echo = 0.15f, echoTime = 0.375f;
    float body = 0.3f, air = 0.3f;
    float cutoff = 18000.0f, reso = 0.0f, fenv = 0.0f, fdecay = 0.6f;   // FILTER over the partials, with its own envelope
    float unison = 0.3f, drive = 0.15f;
};

/** Base amplitude of partial k (1-based) for a (fractional) crystal shape 0..4. */
float shapeAmp (float shape, int k) noexcept;

class Voice
{
public:
    void prepare (double sr);
    void start (int note, float velocity, int channel, juce::uint32 order);
    void release();
    void kill();
    bool active() const noexcept { return env.isActive(); }
    bool held = false, sustained = false;
    int note = -1, channel = 1;
    juce::uint32 order = 0;
    float velocity = 0.0f;

    /** Adds this voice into l / r. theta = the crystal's rotation (radians), shared by all voices. */
    void render (float* l, float* r, int n, const Settings&, float theta, float bendSemis, float modWheel,
                 std::array<float, maxPartials>& levels, juce::Random&);

private:
    void prepareChunk (const Settings&, float theta, float bendSemis, float modWheel, int chunk, juce::Random&);
    double sr = 48000.0;
    juce::ADSR env;
    std::array<std::array<double, maxPartials>, 3> re {}, im {}, cs {}, sn {};   // 3 unison copies
    std::array<float, maxPartials> amp {}, target {}, spark {}, sparkTo {};
    std::array<std::array<float, maxPartials>, 3> panL {}, panR {};
    int copies = 1;
    float drift = 0.0f, driftTo = 0.0f;   // a few cents of slow analog wander
    double time = 0.0;          // seconds since the note started
    // BODY: a sine an octave below; AIR: band-passed noise, a breath / strike at the start of the note
    double subRe = 1.0, subIm = 0.0, subC = 1.0, subS = 0.0;
    float subAmp = 0.0f, subTarget = 0.0f;
    float airAmp = 0.0f, airTarget = 0.0f, bpLow = 0.0f, bpBand = 0.0f, bpF = 0.3f;
    juce::uint32 noiseSeed = 1;
    int partials = 0;
    bool fresh = true;
};

class Engine
{
public:
    void prepare (double sampleRate, int blockSize);
    void setSettings (const Settings& s) noexcept { settings = s; }
    void process (juce::AudioBuffer<float>&, const juce::MidiBuffer&);
    void allNotesOff();

    // for the screen
    std::atomic<float> rotation { 0.0f };                     // radians
    std::array<std::atomic<float>, maxPartials> uiLevels {};  // 0..1 per partial
    std::atomic<int> voicesOn { 0 };
    std::atomic<float> outLevel { 0.0f };

private:
    void handle (const juce::MidiMessage&);
    void renderRange (float* l, float* r, int n);
    Voice* findFree();

    Settings settings;
    std::array<Voice, maxVoices> voices;
    double sr = 48000.0;
    juce::uint32 orderCounter = 0;
    float theta = 0.0f, bend = 0.0f, modWheel = 0.0f, polyGain = 1.0f;
    bool pedal = false;
    juce::Random random { 0x5072 };
    std::array<float, maxPartials> levels {};

    // effects: a ping-pong echo and a big soft reverb
    juce::Reverb reverb;
    std::vector<float> echoL, echoR;
    int echoPos = 0;
    float echoLp = 0.0f, echoLpR = 0.0f, echoTimeNow = 0.375f;
};
} // namespace prism
