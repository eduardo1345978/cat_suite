#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The radio itself: a wooden cabinet with cat ears, a glowing dial window (drag it to tune), a magic-eye signal
    meter and a speaker grille that breathes with the sound. */
class RadioFace : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit RadioFace (RadioCatProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void tick();
    juce::Rectangle<float> dialArea() const;

private:
    void tuneTo (float x);
    RadioCatProcessor& processor;
    float level = 0, signal = 0, time = 0;
};

class RadioCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit RadioCatEditor (RadioCatProcessor&);
    ~RadioCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { face.tick(); }
    RadioCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    RadioFace face { processor };
    juce::Slider tuneKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> tuneAttach;
    cat::ParamCombo band { processor.apvts, "band", "band", nullptr, 40 }, scan { processor.apvts, "scan", "scan", nullptr, 40 };
    cat::LineSlider staticAmt { processor.apvts, "static", "STATIC" }, fading { processor.apvts, "fading", "FADING" },
                    speaker { processor.apvts, "speaker", "SPEAKER" }, mix { processor.apvts, "mix", "MIX" }, output { processor.apvts, "output", "OUTPUT" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RadioCatEditor)
};
