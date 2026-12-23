#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"

/** The whole plug-in: one knob. Drag up / down, Shift = fine, double-click = back to the middle. */
class SauceKnob : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SauceKnob (SauceCatProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void tick (float dt);

private:
    SauceCatProcessor& processor;
    juce::RangedAudioParameter& sauce;
    float startValue = 0.0f, glow = 0.0f;
    bool dragging = false;
};

/** The recipes in one quiet row under the knob: the one cooking now is red. Click to switch. */
class RecipeRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit RecipeRow (SauceCatProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    int current() const;

private:
    int indexAt (float x) const;
    SauceCatProcessor& processor;
    juce::RangedAudioParameter& recipe;
    juce::StringArray names, hints;
    int hover = -1;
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

    SauceCatProcessor& processor;
    SauceKnob knob { processor };
    RecipeRow recipes { processor };
    int lastRecipe = -1;
    juce::uint32 lastTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SauceCatEditor)
};
