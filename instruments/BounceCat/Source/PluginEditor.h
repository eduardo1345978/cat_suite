#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The room: every ball bounces over its key, flashes when it hits the floor, and a cat watches. */
class BounceView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit BounceView (BounceCatProcessor&);
    void paint (juce::Graphics&) override;
    void tick();
    void mouseDown (const juce::MouseEvent&) override;   // click anywhere: drop a ball there
    void mouseUp (const juce::MouseEvent&) override;

private:
    float xForNote (int note) const;
    BounceCatProcessor& processor;
    std::array<float, bounce::maxBalls> ring {}, lastFlash {};
    float catLook = 0, time = 0;
    int clickNote = -1;
};

class BounceCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit BounceCatEditor (BounceCatProcessor&);
    ~BounceCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { view.tick(); }

    BounceCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    BounceView view { processor };
    cat::ParamCombo material { processor.apvts, "material", "material", nullptr, 40 }, scale { processor.apvts, "scale", "scale", nullptr, 40 };
    cat::ParamToggle repeat { processor.apvts, "repeat", "REPEAT" };
    cat::LineSlider fall { processor.apvts, "fall", "FALL" }, bounce { processor.apvts, "bounce", "BOUNCE" }, climb { processor.apvts, "climb", "CLIMB" },
                    tone { processor.apvts, "tone", "TONE" }, ring { processor.apvts, "decay", "RING" }, room { processor.apvts, "room", "ROOM" },
                    output { processor.apvts, "output", "OUTPUT" };
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BounceCatEditor)
};
