#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ComputerKeyboard.h"
#include "SafetyLimiter.h"
#include "PresetBar.h"
#include "MidiLearn.h"
#include "DriftEngine.h"
#include <map>
#include "ModWheel.h"
#include "SustainPedal.h"

/** Drift-Cat: an ambient machine. It plays by itself (loops of different lengths), and your keys play along. */
class DriftCatProcessor : public juce::AudioProcessor, public cat::ComputerKeyboardTarget, private juce::Timer
{
public:
    cat::SustainPedal sustainPedal;   // CC 64: keys keep ringing while the pedal is down
    cat::ModWheel modWheel { *this, "cutoff", 0.25f, 1.0f };   // MOD WHEEL (CC 1) -> cutoff
    DriftCatProcessor();
    ~DriftCatProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Drift-Cat"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 15.0; }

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
    drift::Engine engine;
    juce::MidiKeyboardState& keyboard = keyboardState;

    cat::PresetManager presetManager { *this, "Drift-Cat",
        { [] { juce::StringArray n; for (auto& p : presets()) n.add (p.name); return n; },
          [this] (int i) { applyPreset (i); }, [this] { return currentPreset.load(); } } };

    float p (const char* id) const;
    drift::Settings settingsNow() const;

private:
    void timerCallback() override { engine.updateRoom (p ("size")); }   // a new room when SIZE moved (built here, off the audio thread)
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::map<std::string, std::atomic<float>*> refs;
    cat::SafetyLimiter limiter;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DriftCatProcessor)
};
