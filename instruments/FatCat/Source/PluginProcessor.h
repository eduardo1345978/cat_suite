#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PresetBar.h"
#include "SafetyLimiter.h"
#include "FatEngine.h"

/** Fat-Cat: a big, fat hybrid synth - 11 oscillator kinds, unison, a ladder filter, a mod matrix, arp / sequencer, 66 presets. */
class FatCatProcessor : public juce::AudioProcessor
{
public:
    FatCatProcessor();
    ~FatCatProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Fat-Cat"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return (int) presets().size(); }
    int getCurrentProgram() override { return juce::jmax (0, currentPreset.load()); }
    void setCurrentProgram (int i) override { if (i != currentPreset.load()) applyPreset (i); }
    const juce::String getProgramName (int i) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    fat::Engine engine;
    juce::MidiKeyboardState keyboard;

    struct Preset { const char* name; int category; std::vector<std::pair<juce::String, float>> values; };
    static const std::vector<Preset>& presets();
    void applyPreset (int index);
    std::atomic<int> currentPreset { -1 };
    cat::PresetManager presetManager { *this, "Fat-Cat",
        { [] { juce::StringArray n; for (auto& p : presets()) n.add (fat::categoryNames()[p.category] + ": " + p.name); return n; },
          [this] (int i) { applyPreset (i); updateHostDisplay (ChangeDetails().withProgramChanged (true)); },
          [this] { return currentPreset.load(); } } };

    /** RANDOM: a whole new patch that still sounds like an instrument; UNDO goes back */
    juce::String randomPatch (juce::Random&);
    bool undo();
    bool canUndo() const { return undoState.isValid(); }
    juce::String patchName;

    fat::Settings settings() const;
    static juce::String slotId (int k, const char* what) { return "m" + juce::String (k + 1) + what; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float p (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    int c (const juce::String& id) const { return juce::roundToInt (p (id)); }
    void setP (const juce::String& id, float v) { if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v)); }
    cat::SafetyLimiter limiter;
    double lastBpm = 120.0;
    juce::ValueTree undoState;
    juce::String undoName;
    int undoPreset = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FatCatProcessor)
};
