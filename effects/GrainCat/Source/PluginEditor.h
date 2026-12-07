#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The memory (the last 8 s, newest on the right) and every grain as a glowing dot where it reads. */
class MemoryView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit MemoryView (GrainCatProcessor& p) : processor (p)
    {
        setTooltip ("THE MEMORY: the last 8 seconds of the input, newest on the right. Every dot is a grain reading there. FREEZE stops the recording.");
        startTimerHz (30);
    }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    GrainCatProcessor& processor;
};

class GrainLaf : public cat::CatLookAndFeel
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
};

class GrainCatEditor : public juce::Component
{
public:
    explicit GrainCatEditor (GrainCatProcessor&);
    ~GrainCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    struct Section { juce::String title; juce::Rectangle<int> r; };
    std::vector<Section> sections;
    GrainCatProcessor& processor;
    GrainLaf laf;
    cat::PresetBar presetBar { processor.presetManager, "" };
    MemoryView memory { processor };
    juce::TextButton diceButton { "DICE" };
    std::unique_ptr<cat::ParamToggle> freezeToggle;
    juce::OwnedArray<cat::Knob> knobs;
    std::unique_ptr<cat::ParamCombo> modeCombo;
    std::map<juce::String, juce::Component*> byId;
    void place (const juce::String& id, juce::Rectangle<int> r) { if (auto* c = byId[id]) c->setBounds (r); }
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrainCatEditor)
};
