#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <map>
#include "PresetBar.h"
#include "MidiLearn.h"
#include "FreakMap.h"

/**
    Freak-Cat: a remote and a brain for the Arturia MicroFreak.
      - every MicroFreak control on screen; turn one here and the MicroFreak follows (MIDI CC),
        turn one on the MicroFreak and the screen follows (when its MIDI comes in here)
      - RANDOM (a new, playable sound), SPICY (a step hotter), Undo
      - MORPH: store A and B, one knob slides between them
      - 3 modulators: slow LFOs or a random drift on any control
    It only sends a control when its value really changes (and modulated ones at most every 8 ms), so the
    MicroFreak never gets flooded.
*/
class FreakCatProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    FreakCatProcessor();
    ~FreakCatProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Freak-Cat"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return JucePlugin_IsMidiEffect != 0; }
    double getTailLengthSeconds() const override { return 0.0; }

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
    std::atomic<int> currentPreset { 0 };

    juce::AudioProcessorValueTreeState apvts;
    cat::MidiLearnManager midiLearn { *this };
    cat::PresetManager presetManager { *this, "Freak-Cat",
        { [] { juce::StringArray n; for (auto& p : presets()) n.add (p.name); return n; },
          [this] (int i) { applyPreset (i); }, [this] { return currentPreset.load(); } } };

    // sound design
    void randomise();               // a new, playable sound
    void spicy();                   // the current sound a step hotter
    void setMorph (bool b);         // SET A / SET B: store the current sound
    void sendAll() { sendAllRequest.store (true); }

    /** 0..1 value of control i as it is sent right now (morph and modulators included), for the screen. */
    float sentValue (int i) const { return (float) lastSent[(size_t) i].load() / 127.0f; }
    std::atomic<int> lastCc { -1 }, lastValue { 0 }, sentCount { 0 }, received { 0 };

    float p (const char* id) const;
    static juce::String modTargetName (int i);

private:
    void timerCallback() override;          // values the MicroFreak sent: written into the parameters here (message thread)
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float controlValue (int i) const;       // 0..1 from the parameter
    std::map<std::string, std::atomic<float>*> refs;
    std::array<std::atomic<float>, freak::numControls> snapA {}, snapB {};
    std::array<std::atomic<int>, freak::numControls> lastSent {};
    std::array<std::atomic<int>, freak::numControls> incoming {};
    std::array<int, freak::numControls> sinceSent {};
    std::array<int, freak::numControls> handHold {};      // samples left during which the MicroFreak's own knob wins
    std::array<double, 3> modPhase {};
    std::array<float, 3> driftNow {}, driftTo {};
    juce::Random rnd;
    std::atomic<bool> sendAllRequest { true };
    double sr = 48000.0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FreakCatProcessor)
};
