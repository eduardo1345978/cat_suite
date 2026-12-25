#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"
#include <juce_audio_utils/juce_audio_utils.h>

/** The generator, visible: one ring per loop, a dot goes round it; at the top the loop plays a note (it flashes). */
class OrbitView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit OrbitView (DriftCatProcessor&);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    DriftCatProcessor& processor;
};

class DriftLaf : public cat::CatLookAndFeel
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
};

class DriftCatEditor : public juce::Component
{
public:
    explicit DriftCatEditor (DriftCatProcessor&);
    ~DriftCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Section { juce::String title; juce::Rectangle<int> r; };
    std::vector<Section> sections;
    DriftCatProcessor& processor;
    DriftLaf laf;
    cat::PresetBar presetBar { processor.presetManager, "" };
    OrbitView orbits { processor };
    juce::TextButton diceButton { "SURPRISE" };
    std::unique_ptr<cat::ParamToggle> genToggle;
    juce::OwnedArray<cat::Knob> knobs;
    juce::OwnedArray<cat::ParamCombo> combos;
    std::map<juce::String, juce::Component*> byId;
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };
    cat::Knob* knob (const char* id, const char* caption);
    cat::ParamCombo* combo (const char* id, const char* caption);
    void place (const juce::String& id, juce::Rectangle<int> r) { if (auto* c = byId[id]) c->setBounds (r); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DriftCatEditor)
};
