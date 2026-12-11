#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ComputerKeyboard.h"
#include "SafetyLimiter.h"
#include "PresetBar.h"
#include "MidiLearn.h"
#include "ModWheel.h"
#include "SustainPedal.h"
#include "PadEngine.h"
#include <map>

/** Pad-Cat: a pad synth with soul. Four moods (warm, glass, dark, dreamy), notes that are never quite the same twice. */
class PadCatProcessor : public juce::AudioProcessor, public cat::ComputerKeyboardTarget
{
public:
    cat::SustainPedal sustainPedal;                          // CC 64: chords keep ringing while the pedal is down
    cat::ModWheel modWheel { *this, "motion", 0.0f, 1.0f };   // MOD WHEEL (CC 1) and aftertouch -> motion (vibrato + breathing)

    PadCatProcessor();
    ~PadCatProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Pad-Cat"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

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
    pad::Engine engine;
    juce::MidiKeyboardState& keyboard = keyboardState;

    cat::PresetManager presetManager { *this, "Pad-Cat",
        { [] { juce::StringArray n; for (auto& p : presets()) n.add (p.name); return n; },
          [this] (int i) { applyPreset (i); }, [this] { return currentPreset.load(); } } };

    float p (const char* id) const;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::map<std::string, std::atomic<float>*> refs;
    cat::SafetyLimiter limiter;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadCatProcessor)
};
