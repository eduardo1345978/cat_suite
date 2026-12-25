#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"
#include <juce_audio_utils/juce_audio_utils.h>

/** The object: drawn from the real (deformed) model. The net's points glow as much as they vibrate.
    Click = strike it right there (and POSITION moves there). Drag = turn the view. */
class CrystalView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit CrystalView (PrismCatProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    struct Proj { float x, y, z; };
    Proj project (modal::P3) const;
    PrismCatProcessor& processor;
    std::array<float, modal::maxModes> lv {};
    std::vector<float> glow;
    float time = 0.0f, yaw = 0.6f, pitch = 0.45f, dragYaw = 0.0f, dragPitch = 0.0f, flash = 0.0f;
    int lastStrikes = 0, flashNode = -1;
    bool dragged = false;
    juce::Point<float> centre;
    float radius = 100.0f;
};

/** Thin-line knobs, drawn like the object. */
class PrismLaf : public cat::CatLookAndFeel
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
};

class PrismCatEditor : public juce::Component
{
public:
    explicit PrismCatEditor (PrismCatProcessor&);
    ~PrismCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    PrismCatProcessor& processor;
    PrismLaf laf;
    cat::PresetBar presetBar { processor.presetManager, "" };
    CrystalView crystal { processor };
    juce::TextButton diceButton { "SURPRISE" };
    juce::OwnedArray<cat::Knob> knobs;
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };
    void add (const char* id, const char* caption);
    int mainCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismCatEditor)
};
