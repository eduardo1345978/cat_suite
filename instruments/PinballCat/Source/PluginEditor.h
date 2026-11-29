#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The pinball table: neon bumpers (with their notes), the balls with trails, flippers, lights, the score.
    Drag a bumper to move it, mouse wheel = bigger / smaller, double-click empty space = a new bumper,
    right-click a bumper = remove it, click empty space = drop a ball. */
class TableView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TableView (PinballCatProcessor&);
    void paint (juce::Graphics&) override;
    void tick();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    juce::Point<float> toScreen (float x, float y) const;
    juce::Point<float> toTable (juce::Point<float>) const;
    float scale() const;
    int bumperAt (juce::Point<float>) const;
    PinballCatProcessor& processor;
    std::array<std::array<juce::Point<float>, 14>, pinball::maxBalls> trails {};
    int frame = 0, lastFlip = 0, flipFrames = 0, dragging = -1;
    float shownScore = 0.0f;
};

class PinballCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit PinballCatEditor (PinballCatProcessor&);
    ~PinballCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    PinballCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    TableView table { processor };
    juce::TextButton multiball { "+ BALL" }, tilt { "TILT!" };
    cat::ParamCombo layout { processor.apvts, "layout", "table", nullptr, 40 }, flip { processor.apvts, "flip", "flippers", nullptr, 58 },
                    key { processor.apvts, "key", "key", nullptr, 30 }, scale { processor.apvts, "scale", "scale", nullptr, 40 },
                    octave { processor.apvts, "octave", "oct", nullptr, 30 }, quantize { processor.apvts, "quantize", "quantize", nullptr, 60 },
                    sound { processor.apvts, "sound", "sound", nullptr, 44 };
    cat::LineSlider balls { processor.apvts, "balls", "BALLS" }, gravity { processor.apvts, "gravity", "GRAVITY" }, bounce { processor.apvts, "bounce", "BOUNCE" },
                    speed { processor.apvts, "speed", "SPEED" }, thump { processor.apvts, "thump", "THUMP" }, decay { processor.apvts, "decay", "DECAY" },
                    reverb { processor.apvts, "reverb", "REVERB" }, output { processor.apvts, "output", "OUTPUT" };
    cat::ParamToggle chordFollow { processor.apvts, "chordFollow", "CHORD FOLLOW" }, midiOut { processor.apvts, "midiOut", "MIDI OUT" };
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PinballCatEditor)
};
