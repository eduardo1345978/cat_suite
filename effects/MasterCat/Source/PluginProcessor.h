#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <thread>
#include "PresetBar.h"
#include "MasterDsp.h"
#include "TrackRegistry.h"
#include "ModWheel.h"

/**
    Master-Cat: mastering with an assistant (and, set to TRACK on your tracks, a bubble mixer).

    MASTER (on the master bus): LISTEN - the assistant measures tone, dynamics, width, loudness and problems, sets the
    chain for a style and target, makes 3 versions (A gentle, B as chosen, C loud) and writes why. 8-band mid/side EQ,
    7 modules in your order + limiter, meters, snapshots A-D, export / import.
    TRACK (on a track): gain, pan, width, mute, solo - moved from the master's MIX view as a bubble.
*/
class MasterCatProcessor : public juce::AudioProcessor
{
public:
    cat::ModWheel modWheel { *this, "amount", 0.0f, 1.0f };   // MOD WHEEL (CC 1) -> amount
    MasterCatProcessor();
    ~MasterCatProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    void updateTrackProperties (const TrackProperties&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Master-Cat"; }
    bool acceptsMidi() const override  { return true; }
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
    bool isTrack() const { return p ("role") > 0.5f; }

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

    // --- the module order (6 movable modules; the clipper and the limiter stay at the end)
    std::array<std::atomic<int>, 6> order;
    void moveModule (int from, int to);

    // --- snapshots A-D
    std::array<juce::ValueTree, 4> snaps;
    std::atomic<int> currentSnap { -1 };
    void storeSnap (int i);
    void recallSnap (int i);
    juce::String exportState();
    bool importState (const juce::String& xml);

    // --- the assistant
    enum class Listen { idle, listening, thinking };
    void listenButton();
    Listen listenState() const { return state.load(); }
    float listenProgress() const;
    void poll();                          // (message thread) picks up a finished analysis and applies it
    juce::StringArray notes;
    std::vector<master::Problem> problems;
    master::Suggestion lastSuggestion;
    bool hasSuggestion = false;

    // --- meters
    master::LoudnessMeter inMeter, outMeter;
    std::atomic<float> correlation { 1.0f };
    float limiterGrDb() const { return chain.limiterGrDb(); }
    float clipGrDb() const { return chain.clipGrDb(); }
    std::array<float, 3> bandGrDb() const { return chain.bandGrDb(); }
    void resetMeters() { resetRequested = true; }
    bool matchLoudness();
    float target() const;

    static constexpr int ringSize = 8192;
    std::array<float, ringSize> ringIn {}, ringOut {}, ringL {}, ringR {};
    std::atomic<int> ringPos { 0 };
    double getSr() const { return sr; }

    // --- TRACK role
    TrackNode node;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float p (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void startThinking();
    void processTrack (juce::AudioBuffer<float>&);

    master::Chain chain;
    double sr = 48000.0;
    std::vector<float> capL, capR;
    std::atomic<int> capCount { 0 };
    std::atomic<Listen> state { Listen::idle };
    std::unique_ptr<std::thread> worker;
    std::atomic<bool> workerDone { false };
    std::array<master::Suggestion, 3> pending;
    std::vector<float> dryL, dryR; int dryPos = 0;
    juce::SmoothedValue<float> matchGain, tGainS, tPanS, tWidthS;
    std::atomic<bool> resetRequested { false };
    double corrLR = 0, corrLL = 0, corrRR = 0;
    std::array<float, 4> tpL {}, tpR {};
    int lastRole = -1;
    float trackLp = 0.0f, trackLevelHi = 0.0f, trackLevelAll = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterCatProcessor)
};
