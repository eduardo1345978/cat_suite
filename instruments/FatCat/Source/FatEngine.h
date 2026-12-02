#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <vector>

/**
    Fat-Cat's engine: a big, fat hybrid synth (a MicroFreak-style box with more of everything).

    2 OSCILLATORS, each one of 11 kinds (Basic, SuperSaw, Wavetable, FM, Harmonic, String, Vocal, Chip, Fold, Sync, Noise),
    each with 3 knobs that do different things per kind (WAVE, TIMBRE, SHAPE), plus a SUB and NOISE.
    UNISON: up to 7 copies of every oscillator, detuned and spread across the stereo field - that is the "fat".
    FILTER: a Moog-style ladder (with drive) or a state-variable LP / BP / HP / notch.
    2 ENVELOPES (amp, mod), a CYCLING envelope (rise / fall, loops like an LFO or runs once), 2 LFOs.
    MATRIX: 8 connections from 10 sources to 13 destinations.
    VOICES: poly (up to 8), mono, legato - with glide.
    ARP / SEQ: an arpeggiator, or a 16-step sequencer (notes, accents and a modulation lane) transposed by the key you hold.
    FX: drive, chorus, delay, reverb, width.
*/
namespace fat
{
enum OscType { Basic = 0, SuperSaw, Wavetable, FM, Harmonic, String, Vocal, Chip, Fold, Sync, NoiseOsc, SampleOsc, GranularOsc, numOscTypes };
juce::StringArray oscTypeNames();
/** what WAVE / TIMBRE / SHAPE do for each kind, for the screen */
juce::StringArray oscKnobNames (int type);
juce::StringArray filterNames();
juce::StringArray voiceModeNames();
juce::StringArray lfoShapeNames();
juce::StringArray sourceNames();
juce::StringArray destNames();
juce::StringArray arpModeNames();
juce::StringArray rateNames();
juce::StringArray delayTimeNames();
juce::StringArray categoryNames();
juce::StringArray chordNames();
juce::StringArray scaleNames();
/** the nearest note of the scale at or below n (scale 0 = no lock) */
int snapToScale (int n, int scale, int root);
juce::StringArray filter2Names();
juce::StringArray filterRouteNames();

enum Source { SrcNone = 0, SrcLfo1, SrcLfo2, SrcEnv2, SrcCyc, SrcVel, SrcKey, SrcWheel, SrcPressure, SrcRandom, SrcSeq, numSources };
enum Dest { DstNone = 0, DstPitch, DstAWave, DstATimbre, DstAShape, DstBTimbre, DstBShape, DstCutoff, DstReso, DstAmp, DstPan, DstLfoRate, DstDetune, DstNoise, numDests };
enum ArpMode { ArpOff = 0, ArpUp, ArpDown, ArpUpDown, ArpRandom, ArpPlayed, ArpSeq };
constexpr int numSlots = 8, numSteps = 16, maxVoices = 8, maxUnison = 7;

struct OscSettings { int type = Basic; float wave = 0.0f, timbre = 0.5f, shape = 0.0f, level = 0.8f; int oct = 0, semi = 0; float fine = 0.0f; };
struct Slot { int src = 0, dst = 0; float amt = 0.0f; };

struct Settings
{
    OscSettings a, b;
    int unison = 1; float detune = 0.3f, spread = 0.6f, sub = 0.0f, noise = 0.0f;
    int filterType = 0; float cutoff = 0.7f, reso = 0.2f, drive = 0.2f, envAmt = 0.3f, keyTrack = 0.5f;
    int f2Type = 0, f2Route = 0; float f2Cutoff = 0.6f, f2Reso = 0.3f;   // FILTER 2: off / LP / BP / HP / notch / comb; serial or parallel
    float aA = 0.005f, aD = 0.3f, aS = 0.8f, aR = 0.3f;
    float eA = 0.01f, eD = 0.4f, eS = 0.3f, eR = 0.4f;
    float cycRise = 0.3f, cycFall = 0.3f, cycShape = 0.5f; bool cycLoop = true;
    int lfo1Shape = 0, lfo2Shape = 1; float lfo1Rate = 3.0f, lfo2Rate = 0.4f;
    std::array<Slot, numSlots> slots {};
    int voiceMode = 0, voices = 8; float glide = 0.0f, velAmt = 0.6f; int bendRange = 2;
    int arpMode = 0, arpRate = 2, arpOct = 1; float arpGate = 0.6f, swing = 0.0f; bool latch = false;
    int chord = 0; float spice = 0.0f, motion = 0.0f;
    int scale = 0, scaleRoot = 0;
    int lane1Dst = 0, lane2Dst = 0; float lane1Amt = 0.0f, lane2Amt = 0.0f;   // the sequencer's 2 MOD LANES, each straight to a target
    bool mpe = false;                              // MPE: every note on its own channel - its own bend, pressure and slide                 // SCALE LOCK: every note snaps to the scale (0 = off)          // CHORD: one key plays a chord; SPICE: the arp / seq varies itself
    float phaser = 0.0f, crush = 0.0f;
    float tape = 0.0f, shimmer = 0.0f, comp = 0.0f, eqLow = 0.0f, eqHigh = 0.0f;   // tape echo, shimmer reverb, bus compressor, EQ (dB)
    float fxDrive = 0.0f, chorus = 0.2f, delay = 0.15f, reverb = 0.25f, width = 0.3f, outDb = 0.0f; int delayTime = 2;
    double bpm = 120.0, ppq = 0.0; bool playing = false;
};

class Engine
{
public:
    Engine();
    void prepare (double sampleRate, int blockSize);
    void reset();
    void process (juce::AudioBuffer<float>&, const juce::MidiBuffer&, const Settings&);

    /** the sequencer (the screen edits, the audio plays) */
    struct Step { std::atomic<bool> on { true }; std::atomic<int> note { 0 }; std::atomic<bool> accent { false }; std::atomic<float> mod { 0.0f }, mod2 { 0.0f }; };
    std::array<Step, numSteps> steps;
    std::atomic<int> seqLength { 16 };
    std::atomic<float> touch { 0.0f };      // the touch strip on the screen (like aftertouch)

    /** for the screen */
    std::atomic<int> seqPos { -1 };
    std::array<std::atomic<float>, 512> scope;   // the last output (mono), for the OLED
    std::atomic<int> scopePos { 0 };
    std::atomic<float> level { 0.0f }, lfo1Now { 0.0f }, lfo2Now { 0.0f }, cycNow { 0.0f };
    std::atomic<int> voicesActive { 0 };

    /** one oscillator's waveform (one cycle, 128 points) as it sounds - for drawing */
    void drawCycle (const OscSettings&, std::array<float, 128>& out);
    /** DICE: a new random sequence (notes from a minor pentatonic, some rests, some accents, a mod lane) */
    void dice (juce::Random&);
    int activeVoices() const;

    /** SAMPLE + GRANULAR oscillators play this sound. Loading happens on the message thread: the new sound is
        built completely, then swapped in with one atomic pointer (the old ones are kept, so the audio never reads freed memory). */
    struct SampleData { std::vector<float> d; double rate = 48000.0; int rootNote = 60; juce::String name; };
    bool loadSample (const juce::File&);
    void useBuiltInSample();
    juce::String sampleName() const { return sample.load()->name; }
    juce::File samplePath;
    const SampleData& currentSample() const { return *sample.load(); }

private:
    struct Osc
    {
        std::array<double, maxUnison> ph {}, ph2 {}, ph3 {};
        std::array<float, maxUnison> fb {};
        std::vector<float> ks; int ksPos = 0; float ksLast = 0.0f;
        float n1 = 0.0f, n2 = 0.0f, f1a = 0, f1b = 0, f2a = 0, f2b = 0, f3a = 0, f3b = 0;
        int chipStep = 0;
        struct Grain { double pos = 0.0; int age = 0, len = 0; bool on = false; };
        std::array<Grain, maxUnison * 4> grains {};
        std::array<int, maxUnison> nextGrain {};
    };
    struct Voice
    {
        bool active = false, released = false;
        int note = 60, channel = 1; float vel = 1.0f, rnd = 0.0f;
        double hz = 261.6, targetHz = 261.6;
        float ampEnv = 0.0f, modEnv = 0.0f; int ampStage = 0, modStage = 0;
        float cyc = 0.0f; int cycStage = 0;
        Osc a, b;
        double subPh = 0.0;
        float gNow = -1.0f, g2Now = -1.0f;
        float f2a = 0, f2b = 0, f2aR = 0, f2bR = 0;
        std::array<float, 2048> combL {}, combR {}; int combW = 0;                          // the filter coefficient, glided sample by sample (no zipper)
        std::array<float, maxUnison * 2> drift {}, driftTo {};   // each copy's slowly wandering tuning (analog)
        float cutDrift = 0.0f; int driftIn = 0;
        float s[4] {}, svf1 = 0, svf2 = 0, svfR1 = 0, svfR2 = 0, sR[4] {};
        long long age = 0;
        float mods[numDests] {};
        float modsPrev[numDests] {}; bool modsInit = false;   // the last chunk's values: each sample glides between the two (no steps = no whistle)
    };

    void noteOn (int note, float vel, const Settings&);
    void noteOff (int note, const Settings&);
    void startVoice (Voice&, int note, float vel, const Settings&, bool legato);
    void renderVoice (Voice&, float* L, float* R, int n, const Settings&);
    float oscSample (Osc&, const OscSettings&, int u, double dt, float wave, float timbre, float shape, double hz);
    void initOsc (Osc&, const OscSettings&, double hz, float vel);
    std::atomic<SampleData*> sample { nullptr };
    std::vector<std::unique_ptr<SampleData>> samples;     // every sound ever loaded (never freed while running)
    void arpStep (const Settings&, int pos, int stepSamples);
    float modSource (int src, const Voice&) const;

    double sr = 48000.0;
    std::array<Voice, maxVoices> voices;
    std::vector<int> held, stack;              // keys held; mono note stack
    long long voiceCounter = 0;
    float bend = 0.0f, wheel = 0.0f, pressure = 0.0f;
    double lfo1Ph = 0.0, lfo2Ph = 0.0; float lfo1 = 0, lfo2 = 0, lfo1Hold = 0, lfo2Hold = 0, wander1 = 0, wander2 = 0;
    float seqMod = 0.0f, seqMod2 = 0.0f;
    float polyGain = 1.0f;
public:
    /** for listening tests (A/B): switch the 'analog' extras off */
    bool useAnalog = true;
private:
    int curChannel = 1;
    std::array<float, 17> chBend {}, chPress {}, chSlide {};   // MPE: per MIDI channel
    std::array<int8_t, 128> chordOf {}, scaleOf {}, rootOf {};          // which chord each key started (so its note-off ends the same notes)
    void key (int note, float vel, bool on, const Settings&);
    // phaser + crusher
    std::array<float, 8> apL {}, apR {}; double phPh = 0.0; float phFbL = 0, phFbR = 0; float crL = 0, crR = 0, crCount = 0;
    // arp / seq
    double beats = 0.0, nextStep = 0.0; long long stepIdx = 0; int arpIndex = 0, arpDir = 1;
    int arpNote = -1, arpOffIn = 0;
    bool latched = false;
    juce::Random rng { 31337 };
    // fx
    std::vector<float> chL, chR, dlL, dlR;
    int chW = 0, dlW = 0; double chPh = 0.0, chPh2 = 0.0; float dlLp = 0, dlLp2 = 0;
    juce::Reverb verb;
    juce::SmoothedValue<float> outS;
    float dcXL = 0, dcYL = 0, dcXR = 0, dcYR = 0;
    double wowPh = 0.0, flutPh = 0.0; float tapeSatL = 0, tapeSatR = 0;
    std::vector<float> shL, shR; int shW = 0; double shPh = 0.0;   // shimmer: the reverb's tail, an octave up
    std::vector<float> wetL, wetR;                                 // what the reverb added (for the shimmer)
    float compEnv = 0.0f, compGain = 1.0f;
    float eqLoL = 0, eqLoR = 0, eqHiL = 0, eqHiR = 0;
    std::vector<float> tmpL, tmpR;
};
} // namespace fat
