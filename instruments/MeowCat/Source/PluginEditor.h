#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The cat: its mouth opens with the vowel, its head tilts with the pitch, it blinks, it squints when it purrs. */
class CatFace : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit CatFace (MeowCatProcessor&);
    void paint (juce::Graphics&) override;
    void tick();
    void mouseDown (const juce::MouseEvent&) override;   // pet the cat: it meows
    void mouseUp (const juce::MouseEvent&) override;

private:
    MeowCatProcessor& processor;
    float mouth = 0, tilt = 0, level = 0, time = 0, blink = 0, nextBlink = 2.0f;
    int petNote = -1;
};

class MeowCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit MeowCatEditor (MeowCatProcessor&);
    ~MeowCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    MeowCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    CatFace face { processor };
    cat::ParamCombo call { processor.apvts, "call", "call", nullptr, 40 };
    cat::LineSlider size { processor.apvts, "size", "SIZE" }, drama { processor.apvts, "drama", "DRAMA" },
                    breath { processor.apvts, "breath", "BREATH" }, choir { processor.apvts, "choir", "CATS" },
                    length { processor.apvts, "length", "LENGTH" }, room { processor.apvts, "room", "ROOM" },
                    output { processor.apvts, "output", "OUTPUT" };
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowCatEditor)
};
