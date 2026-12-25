#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PresetBar.h"
#include "SafetyLimiter.h"
#include "CanvasEngine.h"

/** Synesthesia: plays a picture. A scan line runs across an abstract picture (8 styles from the background generator);
    the line is the wave, the colours are the mood (chord, brightness, width), and the picture breathes with the sound. */
class SynesthesiaProcessor : public juce::AudioProcessor, private juce::Thread
{
public:
    SynesthesiaProcessor();
    ~SynesthesiaProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Synesthesia"; }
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
    canvas::Engine engine;
    juce::MidiKeyboardState keyboard;

    struct Preset { const char* name; std::vector<std::pair<juce::String, float>> values; };
    static const std::vector<Preset>& presets();
    void applyPreset (int index);
    std::atomic<int> currentPreset { -1 };
    cat::PresetManager presetManager { *this, "Synesthesia",
        { [] { juce::StringArray n; for (auto& p : presets()) n.add (p.name); return n; },
          [this] (int i) { applyPreset (i); updateHostDisplay (ChangeDetails().withProgramChanged (true)); },
          [this] { return currentPreset.load(); } } };

    /** SURPRISE: a new style, shape, colours and look */
    void surprise();
    void setCustomColours (const std::array<canvas::Rgb, 5>&);
    std::array<canvas::Rgb, 5> customColours() { const juce::SpinLock::ScopedLockType sl (customLock); return custom; }

    // for the screen: the painter thread paints the picture here when the editor is open
    struct Picture { int w = 480, h = 210; std::vector<canvas::Rgb> rgb; std::vector<canvas::Rgb> row; float scanY = 0.5f; };
    void copyPicture (Picture&);
    std::atomic<int> pictureVersion { 0 };
    std::atomic<bool> editorOpen { false };
    std::atomic<int> wantWidth { 960 };   // how many real pixels wide the picture is on the screen (4K, window size)
    std::atomic<float> scanNow { 0.5f }, pulse { 0.0f };
    std::atomic<int> moodChord { 0 };
    std::atomic<float> moodBright { 0.5f }, moodColourful { 0.5f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    float p (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    canvas::Settings settings() const;
    void run() override;   // the painter

    cat::SafetyLimiter limiter;
    canvas::TableMaker maker;
    std::array<canvas::Rgb, 5> custom = canvas::styleColours (0);
    juce::SpinLock customLock, pictureLock;
    Picture picture;
    juce::Random random;
    juce::ThreadPool pool { juce::jmax (1, juce::SystemStats::getNumCpus() - 1) };
    void paintParallel (const canvas::Look&, int w, int h, std::vector<canvas::Rgb>&);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynesthesiaProcessor)
};
