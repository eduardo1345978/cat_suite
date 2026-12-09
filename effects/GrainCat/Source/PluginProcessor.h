#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PresetBar.h"
#include "MidiLearn.h"
#include "GrainEngine.h"
#include <map>
#include "ModWheel.h"
#include "SustainPedal.h"

/** Grain-Cat: a granulator for any track (see GrainEngine.h). */
class GrainCatProcessor : public juce::AudioProcessor
{
public:
    cat::SustainPedal sustainPedal;   // CC 64: keys keep ringing while the pedal is down
    cat::ModWheel modWheel { *this, "spray", 0.0f, 0.6f };   // MOD WHEEL (CC 1) -> spray
    GrainCatProcessor();
    ~GrainCatProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return isInstrument() ? "Grain-Cat Keys" : "Grain-Cat"; }
    static bool isInstrument();   // Grain-Cat Keys: the same code built as an instrument (GRAINCAT_INSTRUMENT)
    void loadBuiltIn();
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentPreset.load()); }
    void setCurrentProgram (int i) override { applyPreset (i); }
    const juce::String getProgramName (int i) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    struct Preset { const char* name; const char* category; std::vector<std::pair<const char*, float>> values; };
    static const std::vector<Preset>& presets();
    void applyPreset (int index);
    void randomise();
    std::atomic<int> currentPreset { 0 };

    juce::AudioProcessorValueTreeState apvts;
    cat::MidiLearnManager midiLearn { *this };
    grain::Engine engine;
    cat::PresetManager presetManager { *this, "Grain-Cat",
        { [] { juce::StringArray n; for (auto& p : presets()) n.add (p.name); return n; },
          [this] (int i) { applyPreset (i); }, [this] { return currentPreset.load(); } } };
    float p (const char* id) const;

    // SAMPLE: a sound file in the memory instead of the track's input (saved with the project as its path)
    bool loadSampleFile (const juce::File&);
    void clearSampleFile();
    juce::String sampleName() const { const juce::ScopedLock sl (sampleLock); return samplePath.isEmpty() ? juce::String() : juce::File (samplePath).getFileName(); }

    // MOVE: two LFOs. Their present values (-1..1) and each target's modulated position (0..1, -1 = not moved) for the screen
    static const juce::StringArray& lfoTargets();
    std::array<std::atomic<float>, 2> lfoValue {};
    std::array<std::atomic<float>, 16> movedTo {};

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::map<std::string, std::atomic<float>*> refs;
    juce::String samplePath;
    juce::CriticalSection sampleLock;
    double lfoPhase[2] {}; float lfoHeld[2] {}, lfoFrom[2] {}, lfoTo[2] {};
    juce::Random lfoRnd;
    float modulated (const char* id, float moveNorm);
    float lfoShape (int k, int shape, bool wrapped);
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrainCatProcessor)
};
