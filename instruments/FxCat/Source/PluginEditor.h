#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"
#include <juce_audio_utils/juce_audio_utils.h>

/** One slot: its key, its name, a picture of the sound. Click = select + listen, drag out = a WAV for your DAW,
    drop a sample on it = that sample becomes the REAL part of the sound. */
class SlotPad : public juce::Component, public juce::SettableTooltipClient, public juce::FileDragAndDropTarget
{
public:
    SlotPad (FxCatProcessor&, int index, std::function<void (int)> onSelect);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropHover = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;
    juce::ToggleButton lock;
private:
    FxCatProcessor& processor;
    int index;
    std::function<void (int)> onSelect;
    bool dragging = false, dropHover = false;
};

class FxCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit FxCatEditor (FxCatProcessor&);
    ~FxCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Tweak { juce::Slider slider; juce::Label label; };
    void timerCallback() override;
    void select (int i);
    void showSlot();
    Tweak& tweak (const juce::String& id, const juce::String& caption, double lo, double hi, double def, const juce::String& tip,
                  std::function<void (fx::Recipe&, double)> set, std::function<double (const fx::Recipe&)> get,
                  std::function<juce::String (double)> text);

    FxCatProcessor& processor;
    cat::CatLookAndFeel laf;
    cat::PresetBar presetBar { processor.presetManager, "" };
    juce::TextButton generateButton { "GENERATE" }, allButton { "ALL 12" }, saveButton { "SAVE WAV" }, loadButton { "LOAD SAMPLE" };
    std::unique_ptr<cat::ParamCombo> genCombo, barsCombo;
    std::unique_ptr<cat::ParamToggle> syncToggle;
    std::unique_ptr<cat::Knob> toneKnob, volumeKnob;
    juce::OwnedArray<SlotPad> pads;
    juce::OwnedArray<Tweak> tweaks;
    std::vector<std::function<void()>> refreshers;
    std::map<juce::String, Tweak*> tweakById;
    juce::ComboBox source;
    juce::ToggleButton reverse { "REVERSE" };
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };
    std::unique_ptr<juce::FileChooser> chooser;
    uint32_t seenVersion = 0;
    bool updating = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FxCatEditor)
};
