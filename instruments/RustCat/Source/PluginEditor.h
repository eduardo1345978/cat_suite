#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The workshop: riveted patina metal, gears that turn while it plays, a tin robot cat whose antenna lights up,
    and a gauge whose needle shows how much the old machine wobbles. Click the cat: it plays a little phrase. */
class Workshop : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit Workshop (RustCatProcessor&);
    void paint (juce::Graphics&) override;
    void tick();
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;   // plays the little phrase
    RustCatProcessor& processor;
    float level = 0, wob = 0, time = 0, blink = 0;
    int phraseStep = -1, lastNote = -1;
};

class RustCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit RustCatEditor (RustCatProcessor&);
    ~RustCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { shop.tick(); }
    RustCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    Workshop shop { processor };
    cat::ParamCombo sound { processor.apvts, "sound", "sound", nullptr, 40 };
    cat::LineSlider tone { processor.apvts, "tone", "TONE" }, rust { processor.apvts, "rust", "RUST" }, creak { processor.apvts, "creak", "CREAK" },
                    lofi { processor.apvts, "lofi", "LO-FI" }, air { processor.apvts, "air", "AIR" }, room { processor.apvts, "room", "ROOM" },
                    output { processor.apvts, "output", "OUTPUT" };
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RustCatEditor)
};
