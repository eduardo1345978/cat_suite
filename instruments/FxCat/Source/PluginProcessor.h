#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ComputerKeyboard.h"
#include "SafetyLimiter.h"
#include "PresetBar.h"
#include "MidiLearn.h"
#include "ModWheel.h"
#include "FxSynth.h"
#include <array>

/** FX-Cat: a sound-effects generator. 12 slots, one per key (C..B); GENERATE makes a new random sound in a slot.
    Every octave plays the same 12 sounds an octave higher or lower. Sounds are one-shots. */
class FxCatProcessor : public juce::AudioProcessor, public cat::ComputerKeyboardTarget, private juce::Timer
{
public:
    static constexpr int numSlots = 12;
    cat::ModWheel modWheel { *this, "tone", 1.0f, 0.15f };   // MOD WHEEL (CC 1) closes a master filter: wheel up = darker / further away

    FxCatProcessor();
    ~FxCatProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "FX-Cat"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return juce::jmax (0, currentKit.load()); }
    void setCurrentProgram (int i) override { applyKit (i); }
    const juce::String getProgramName (int i) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    struct Kit { const char* name; const char* category; std::array<int, numSlots> kinds; };
    static const std::vector<Kit>& kits();
    void applyKit (int index);
    std::atomic<int> currentKit { 0 };

    struct Slot
    {
        fx::Recipe recipe;
        bool locked = false;
        std::shared_ptr<juce::AudioBuffer<float>> sound;   // what the audio thread plays
        std::vector<float> peaks;                          // the picture (message thread)
        bool dirty = true;
        std::shared_ptr<juce::AudioBuffer<float>> user;    // your own sample for the REAL part
        double userRate = 44100.0;
    };
    // message thread
    Slot& slot (int i) { return slots[(size_t) juce::jlimit (0, numSlots - 1, i)]; }
    void generate (int slotIndex);              // a new random sound (unless locked)
    void generateAll();
    void changed (int slotIndex);               // a tweak moved: render again soon
    void audition (int slotIndex) { auditionRequest = slotIndex; }
    /** Your own sample becomes the REAL part of a slot. False if the file can't be read. */
    bool loadUserSample (int slotIndex, const juce::File&);
    juce::File writeWav (int slotIndex, juce::File target = {});   // export; empty target = a temp file
    std::atomic<int> selected { 0 };
    std::atomic<uint32_t> version { 1 };        // bumps when any slot's sound changes (the editor redraws)
    std::array<std::atomic<float>, numSlots> playing {};   // 0..1 per slot (the pads light up)

    juce::AudioProcessorValueTreeState apvts;
    cat::MidiLearnManager midiLearn { *this };
    juce::MidiKeyboardState& keyboard = keyboardState;

    cat::PresetManager presetManager { *this, "FX-Cat",
        { [] { juce::StringArray n; for (auto& k : kits()) n.add (k.name); return n; },
          [this] (int i) { applyKit (i); }, [this] { return currentKit.load(); } } };

private:
    void timerCallback() override;
    void renderSlot (int i);
    double tempo() const { return bpm.load(); }
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    std::array<Slot, numSlots> slots;
    juce::SpinLock soundLock;
    std::vector<std::shared_ptr<juce::AudioBuffer<float>>> graveyard;   // old sounds die here, not on the audio thread
    juce::Random random;
    std::atomic<double> bpm { 120.0 }, sampleRateNow { 44100.0 };
    double renderedBpm = 120.0, renderedRate = 0.0; bool renderedSync = false; int renderedBars = 2;
    std::atomic<int> auditionRequest { -1 };

    struct Voice { std::shared_ptr<juce::AudioBuffer<float>> sound; int slot = -1, note = -1; double pos = 0, rate = 1; float gain = 1, fade = 1, fadeStep = 0; };
    std::array<Voice, 16> voices;
    float bend = 0, toneState[2][2] {}, levelSmoothed = 1;
    void startVoice (int slotIndex, int note, double rate, float gain);

    cat::SafetyLimiter limiter;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxCatProcessor)
};
