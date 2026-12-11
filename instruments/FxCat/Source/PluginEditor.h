#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"
#include <juce_audio_utils/juce_audio_utils.h>

class FxCatEditor;

/** One slot: its key, its name, a picture of the sound. Click = select + listen, drag = drop the WAV into your DAW. */
class SlotPad : public juce::Component, public juce::SettableTooltipClient
{
public:
    SlotPad (FxCatProcessor&, int index, std::function<void (int)> onSelect);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void resized() override;
    juce::ToggleButton lock;
private:
    FxCatProcessor& processor;
    int index;
    std::function<void (int)> onSelect;
    bool dragging = false;
};

class FxCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit FxCatEditor (FxCatProcessor&);
    ~FxCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void select (int i);
    void showSlot();
    FxCatProcessor& processor;
    cat::CatLookAndFeel laf;
    cat::PresetBar presetBar { processor.presetManager, "" };
    juce::TextButton generateButton { "GENERATE" }, allButton { "ALL 12" }, saveButton { "SAVE WAV" };
    std::unique_ptr<cat::ParamCombo> genCombo, barsCombo;
    std::unique_ptr<cat::ParamToggle> syncToggle;
    std::unique_ptr<cat::Knob> toneKnob, volumeKnob;
    juce::OwnedArray<SlotPad> pads;
    // the selected sound's tweaks (they belong to the slot, not to the host)
    juce::Slider length, pitch, tone, grit, space;
    juce::Label lengthL, pitchL, toneL, gritL, spaceL;
    juce::ToggleButton reverse { "REVERSE" };
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };
    std::unique_ptr<juce::FileChooser> chooser;
    uint32_t seenVersion = 0;
    bool updating = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxCatEditor)
};
