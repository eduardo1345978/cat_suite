#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <thread>
#include <mutex>
#include "PresetBar.h"
#include "MasterDsp.h"

/**
    Master-Cat: mastering with an assistant.
    LISTEN: play the loudest part of the song; the assistant measures the tone, dynamics, width and loudness,
    sets the whole chain for the chosen style and loudness target, and writes down why. AMOUNT: how much of it.
    PRO: every module by hand. COMPARE: the original at the same loudness (louder always sounds "better" - this is fair).
*/
class MasterCatProcessor : public juce::AudioProcessor
{
public:
    MasterCatProcessor();
    ~MasterCatProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Master-Cat"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return (int) presets().size(); }
    int getCurrentProgram() override { return juce::jmax (0, currentPreset.load()); }
    void setCurrentProgram (int i) override { if (i != currentPreset.load()) applyPreset (i); }
    const juce::String getProgramName (int i) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    struct Preset { const char* name; std::vector<std::pair<juce::String, float>> values; };
    static const std::vector<Preset>& presets();
    void applyPreset (int index);
    std::atomic<int> currentPreset { -1 };
    cat::PresetManager presetManager { *this, "Master-Cat",
        { [] { juce::StringArray n; for (auto& p : presets()) n.add (p.name); return n; },
          [this] (int i) { applyPreset (i); updateHostDisplay (ChangeDetails().withProgramChanged (true)); },
          [this] { return currentPreset.load(); } } };

    master::ChainSettings settings() const;
    void applySettings (const master::ChainSettings&);

    // --- the assistant
    enum class Listen { idle, listening, thinking };
    void listenButton();                         // start, or stop early (after 5 s) and think
    Listen listenState() const { return state.load(); }
    float listenProgress() const;                // 0..1 of the 20 s it wants
    void poll();                                 // (message thread) picks up a finished analysis and applies it
    juce::StringArray notes;                     // what it did and why (message thread)
    master::Suggestion lastSuggestion;
    bool hasSuggestion = false;

    // --- meters (any thread reads)
    master::LoudnessMeter inMeter, outMeter;
    std::atomic<float> correlation { 1.0f };
    float limiterGrDb() const { return chain.limiterGrDb(); }
    std::array<float, 3> bandGrDb() const { return chain.bandGrDb(); }
    void resetMeters() { resetRequested = true; }
    /** MATCH: turn GAIN so the integrated loudness hits the target */
    bool matchLoudness();
    float target() const;

    // --- the analyser: the last 8192 samples before and after (mono), for the screen
    static constexpr int ringSize = 8192;
    std::array<float, ringSize> ringIn {}, ringOut {};
    std::atomic<int> ringPos { 0 };
    double getSr() const { return sr; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float p (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void startThinking();

    master::Chain chain;
    double sr = 48000.0;
    std::vector<float> capL, capR;
    std::atomic<int> capCount { 0 };
    std::atomic<Listen> state { Listen::idle };
    std::unique_ptr<std::thread> worker;
    std::atomic<bool> workerDone { false };
    master::Suggestion pending;
    std::vector<float> dryL, dryR; int dryPos = 0;
    juce::SmoothedValue<float> matchGain;
    std::atomic<bool> resetRequested { false };
    double corrLR = 0, corrLL = 0, corrRR = 0;
    std::array<float, 4> tpL {}, tpR {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterCatProcessor)
};
