#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ComputerKeyboard.h"
#include "SafetyLimiter.h"
#include "PresetBar.h"
#include "MidiLearn.h"
#include "ModWheel.h"
#include "BruteVoice.h"
#include <array>

/*  Brute-Cat: an 8-voice drum machine. Every voice = a synth engine blended with a sampler, drive, filter, sends.
    A step sequencer with velocity, probability, ratchets, pitch per step, nudge, per-lane length and rate, swing,
    8 patterns, euclid and DICE. A BRUTAL master (3-band OTT-style squash + saturation + clipper, sidechain pump),
    delay and reverb buses, and performance effects (stutter, tape stop, filter sweep, reverse, brutalize).
    MIDI: C1..G1 (36..43) play the voices, C2..G2 (48..55) hold the performance effects.
*/
class BruteCatProcessor : public juce::AudioProcessor, public cat::ComputerKeyboardTarget
{
public:
    static constexpr int numVoices = 8, maxSteps = 64, numPatterns = 8, numPerf = 9;
    cat::ModWheel modWheel { *this, "brutal", 0.0f, 1.0f };   // MOD WHEEL (CC 1) and aftertouch -> BRUTAL

    struct Step { bool on = false; float vel = 0.8f, prob = 1.0f; int ratchet = 1; float pitch = 0.0f, nudge = 0.0f, lockDecay = -1.0f, lockTone = -1.0f; int fx = 0; };   // fx: StepFx   // locks: -1 = use the knob
    struct Track { std::array<Step, maxSteps> steps; int length = 16; int rate = 1; };   // rate: 0 1/32, 1 1/16, 2 1/8, 3 1/16T, 4 1/8T
    enum StepFx { FxNone, FxEcho, FxSpace, FxOctUp, FxOctDown, FxCrush, FxRing, FxReverse, numStepFx };   // one effect on one step
    static juce::StringArray stepFxNames() { return { "-", "ECHO", "SPACE", "OCT+", "OCT-", "CRUSH", "RING", "REV" }; }
    struct Pattern { std::array<Track, numVoices> tracks; };
    enum Style { Hardstyle, Gabber, Industrial, Trap, Phonk, Breakcore, Aphex, LoFi, DrillBass, CleanIDM, HyperDrill, AcidIDM, GlitchFunk, IndustrialBreaks, AmbientAnalog, Footwork, Jungle, UKGarage, Techno, Braindance, DubTechno, Downtempo, GlitchAmbient, Ritual, Generative, numStyles };
    static juce::StringArray styleNames();
    static juce::StringArray perfNames();

    BruteCatProcessor();
    ~BruteCatProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Brute-Cat"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentPreset.load()); }
    void setCurrentProgram (int i) override { applyPreset (i); }
    const juce::String getProgramName (int i) override;
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- presets: a style and a seed make a whole kit and beat ----
    struct Preset { const char* name; const char* category; int style; int seed; float tempo; };
    static const std::vector<Preset>& presets();
    void applyPreset (int index);
    std::atomic<int> currentPreset { 0 };

    // ---- message thread: editing ----
    Pattern& pattern (int i) { return patterns[(size_t) juce::jlimit (0, numPatterns - 1, i)]; }
    Track& track (int voice) { return pattern (editPattern.load()).tracks[(size_t) juce::jlimit (0, numVoices - 1, voice)]; }
    void diceSound (int voice);                       // a new sound for one voice, in the current style
    void diceRhythm (int voice);                      // a new rhythm for one lane
    void diceBeat();                                  // everything new: kit, every lane, tempo
    void euclid (int voice, int hits, int rotate);
    void clearLane (int voice);
    void mutate();
    juce::File exportMidi (int pattern);
    /** WAV: renders the pattern (or the whole SONG) offline, 'Song Bars' long, as a seamless loop (the tail of the end
        wraps around to the start) - drag the file straight into the DAW. Message thread; takes a second or two. */
    juce::File renderWav();              // the pattern as a .mid file (drums on GM notes) - drag it into the DAW
    std::atomic<bool> fillHeld { false };
    // SCENES: 4 snapshots of every sound knob (not the patterns). MORPH glides from scene 1 to scene 2.
    void storeScene (int i);
    void recallScene (int i);
    void morphScenes (float amount);                  // between scene 1 and 2, on the message thread
    bool hasScene (int i) const { return scenes[(size_t) juce::jlimit (0, 3, i)].size() > 0; }
    std::array<std::map<juce::String, float>, 4> scenes;            // FILL: while held, the snare and hats play a build-up                                    // the same beat, a few hits moved: a variation, not a new beat
    void copyPattern (int from, int to) { pattern (to) = pattern (from); }
    bool loadUserSample (int voice, const juce::File&);
    void applyFlavour (int voice, int engine, int flavour);
    void hit (int voice, float vel = 0.9f) { const juce::SpinLock::ScopedLockType sl (padLock); padHits.push_back ({ voice, vel }); }
    void setPerf (int i, bool on) { perfHeld[(size_t) juce::jlimit (0, numPerf - 1, i)] = on; }

    std::atomic<int> playPattern { 0 }, editPattern { 0 }, queuedPattern { -1 };
    std::array<std::atomic<int>, numVoices> playStep {};   // the step each lane is on (for the UI), -1 stopped
    std::array<std::atomic<float>, numVoices> voiceMeter {};
    std::array<std::atomic<bool>, numPerf> perfHeld {};
    std::array<juce::String, numVoices> userSamplePath;

    juce::AudioProcessorValueTreeState apvts;
    cat::MidiLearnManager midiLearn { *this };
    juce::MidiKeyboardState& keyboard = keyboardState;
    cat::PresetManager presetManager { *this, "Brute-Cat",
        { [] { juce::StringArray n; for (auto& p : presets()) n.add (p.name); return n; },
          [this] (int i) { applyPreset (i); }, [this] { return currentPreset.load(); } } };

    static juce::String vid (int v, const char* name) { return "v" + juce::String (v + 1) + "_" + name; }
    float p (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void setParam (const juce::String& id, float value);
    void makeKit (int style, juce::Random&);
    void makeSound (int voice, int style, juce::Random&);
    void makeLane (Track&, int voice, int style, juce::Random&);
    brute::VoiceSettings settingsFor (int v) const;
    void triggerVoice (int v, float vel, float pitch, float lockDecay = -1.0f, float lockTone = -1.0f, int fx = 0);
    void renderPad (float* L, float* R, float* rL, float* rR, int n, double ppqStart, double ppqPerSample, bool playing);
    // PAD: a soft chord in the key under the beat (4 notes, 2 detuned saws each, a slow filter)
    struct PadNote { double phase[2] {}; float freq = 0, target = 0; };
    std::array<PadNote, 4> padNotes; float padLevel = 0, padLp[2] {}, padLp2[2] {};
    bool isPitched (int v) const;
    int midiNoteFor (int v, float stepPitch) const;
    struct PendingOff { int chn, note; juce::int64 due; };
    std::vector<PendingOff> pendingOffs;
    void master (juce::AudioBuffer<float>&, int n, double bpm);

    std::array<Pattern, numPatterns> patterns;
    std::array<brute::Voice, numVoices> voices, layers;   // layers: a second synth sound stacked on each voice
    double eventPpq = 0;
public:
    // RESAMPLE: record 2 bars of the output, save it as a WAV and load it into a voice's sampler
    void armResample (int voice) { resampleVoice = voice; resampleState = 1; }
    std::atomic<bool> hostPlaying { false };      // the DAW's transport is running (for the UI)
    std::atomic<int> resampleState { 0 };          // 0 idle, 1 waiting for the bar, 2 recording, 3 done (the editor installs it)
    int resampleVoice = 0;
    juce::File finishResample();                    // message thread: write the WAV, load it, return the file
private:
    juce::AudioBuffer<float> recBuf; int recPos = 0, recLen = 0;                                       // where the hit being triggered sits (for the LFO)
    std::array<std::shared_ptr<brute::Sample>, numVoices> userSamples;
    juce::SpinLock padLock, sampleLock;
    std::vector<std::pair<int, float>> padHits;
    juce::Random rng;
    double sr = 44100.0, internalPpq = 0.0, lastPpq = -1.0;
    bool wasPlaying = false;
    uint32_t hitSeed = 1, evolveSeed = 12345;

    // buses and master
    juce::AudioBuffer<float> delayBus, reverbBus;
    std::vector<float> dlyL, dlyR; int dlyPos = 0;
    static constexpr int fdnLines = 8;
    std::vector<float> fdn[fdnLines]; int fdnPos[fdnLines] {}; float fdnLP[fdnLines] {};
    float pumpEnv = 0;
    struct Band { float env = 0; };
    float xo[2][4] {};                 // crossover filter states
    float bandEnv[3] {};
    float xyLp[2][2] {}, xyHp[2][2] {};          // the XY pad's master filter (2 one-poles per channel)
    // performance
    std::vector<float> ringL, ringR; int ringPos = 0;
    int perfActive = -1; int perfStart = 0; double perfRead = 0, perfRate = 1; int perfCount = 0;
    float sweepState[2][2] {}, sweepCut = 1.0f;
    float destroyLast[2] {}, destroyFlip[2] { 1.0f, 1.0f };
    cat::SafetyLimiter limiter;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BruteCatProcessor)
};
