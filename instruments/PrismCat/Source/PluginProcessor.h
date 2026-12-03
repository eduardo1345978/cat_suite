#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ComputerKeyboard.h"
#include "SafetyLimiter.h"
#include "PresetBar.h"
#include "MidiLearn.h"
#include "ModalEngine.h"
#include <map>

/** Prism-Cat: strike (or bow) a real 3D object. MIDI in -> 16 voices x 96 physical modes -> echo -> room -> stereo out. */
class PrismCatProcessor : public juce::AudioProcessor, public cat::ComputerKeyboardTarget
{
public:
    PrismCatProcessor();
    ~PrismCatProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Prism-Cat"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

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
    void randomise();                      // DICE: a fresh crystal that still sounds good
    std::atomic<int> currentPreset { 0 };
    std::atomic<int> look { 0 };          // the window's skin (Cosmic, Ice, Neon Void, Gold)

    juce::AudioProcessorValueTreeState apvts;
    cat::MidiLearnManager midiLearn { *this };
    modal::Engine engine;
    juce::MidiKeyboardState& keyboard = keyboardState;

    cat::PresetManager presetManager { *this, "Prism-Cat",
        { [] { juce::StringArray n; for (auto& p : presets()) n.add (p.name); return n; },
          [this] (int i) { applyPreset (i); }, [this] { return currentPreset.load(); } } };

    float p (const char* id) const;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::map<std::string, std::atomic<float>*> refs;
    cat::SafetyLimiter limiter;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismCatProcessor)
};
