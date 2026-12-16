#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The pot of sauce: drag up / down to pour more in (SAUCE). It bubbles with the music. */
class SaucePot : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SaucePot (SauceCatProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void tick (float dt);

private:
    SauceCatProcessor& processor;
    juce::RangedAudioParameter& sauce;
    float startValue = 0.0f, phase = 0.0f, level = 0.0f;
    bool dragging = false;
    struct Bubble { float x, y, r, speed; };
    std::vector<Bubble> bubbles;
    juce::Random rng;
};

class SauceCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit SauceCatEditor (SauceCatProcessor&);
    ~SauceCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectRecipe (int);

    SauceCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    SaucePot pot { processor };
    juce::OwnedArray<juce::TextButton> recipeButtons;
    cat::LineSlider mix { processor.apvts, "mix", "MIX" }, output { processor.apvts, "output", "OUTPUT" };
    cat::ParamToggle autoGain { processor.apvts, "autogain", "auto gain" };
    juce::uint32 lastTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SauceCatEditor)
};
