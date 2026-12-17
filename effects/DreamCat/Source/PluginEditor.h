#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The memory as a spiral of stars (one per grain, brighter = louder), the dream's path jumping between them,
    and in the middle the cat: eyes open while you play, asleep when the dream takes over. */
class DreamView : public juce::Component
{
public:
    explicit DreamView (DreamCatProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void tick (float dt) { phase += dt; repaint(); }

private:
    juce::Point<float> grainPos (int g, int n) const;
    DreamCatProcessor& processor;
    float phase = 0.0f;
};

class DreamCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit DreamCatEditor (DreamCatProcessor&);
    ~DreamCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    DreamCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    DreamView view { processor };
    cat::LineSlider dream { processor.apvts, "dream", "DREAM" }, weird { processor.apvts, "weird", "WEIRD" },
                    drift { processor.apvts, "drift", "DRIFT" }, haze { processor.apvts, "haze", "HAZE" },
                    output { processor.apvts, "output", "OUTPUT" };
    cat::ParamCombo grain { processor.apvts, "grain", "GRAIN", nullptr, 70 }, memory { processor.apvts, "memory", "MEMORY", nullptr, 70 };
    cat::ParamToggle freeze { processor.apvts, "freeze", "FREEZE" }, sleep { processor.apvts, "sleep", "SLEEP" };
    juce::uint32 lastTick = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DreamCatEditor)
};
