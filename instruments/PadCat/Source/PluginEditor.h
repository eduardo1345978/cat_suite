#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"
#include <juce_audio_utils/juce_audio_utils.h>

/** The pad, visible: every held note is a soft ribbon of light that breathes with the sound. Colours follow the mood. */
class AuroraView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit AuroraView (PadCatProcessor&);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    PadCatProcessor& processor;
    float t = 0.0f;
    std::array<float, pad::Engine::maxVoices> shown {};
};

class PadLaf : public cat::CatLookAndFeel
{
public:
    juce::Colour accent { 0xffffb38a };
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
};

class PadCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit PadCatEditor (PadCatProcessor&);
    ~PadCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    struct Section { juce::String title; juce::Rectangle<int> r; };
    std::vector<Section> sections;
    PadCatProcessor& processor;
    PadLaf laf;
    cat::PresetBar presetBar { processor.presetManager, "" };
    AuroraView aurora { processor };
    juce::TextButton diceButton { "SURPRISE" };
    juce::OwnedArray<cat::Knob> knobs;
    juce::OwnedArray<cat::ParamCombo> combos;
    std::map<juce::String, juce::Component*> byId;
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };
    juce::String mood;
    cat::Knob* knob (const char* id, const char* caption);
    cat::ParamCombo* combo (const char* id, const char* caption);
    void place (const juce::String& id, juce::Rectangle<int> r) { if (auto* c = byId[id]) c->setBounds (r); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PadCatEditor)
};
