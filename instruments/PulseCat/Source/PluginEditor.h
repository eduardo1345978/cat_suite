#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The organism: four circles that pulse when their voice hits, joined by lines as thick as the chance that one fires
    the other; a line flashes when it does. Click a circle to hit that voice. */
class OrganismView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OrganismView (PulseCatProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void tick();
private:
    juce::Point<float> centreOf (int v) const;
    PulseCatProcessor& processor;
    std::array<float, pulse::numVoices> glow {};
    std::array<float, pulse::numVoices * pulse::numVoices> flash {};
    std::array<int, pulse::numVoices * pulse::numVoices> lastFired {};
};

/** A 4 x 4 grid of little cells: drag a cell up or down to set "row -> column". Bipolar for the MOD matrix. */
class MatrixGrid : public juce::Component, public juce::SettableTooltipClient
{
public:
    MatrixGrid (PulseCatProcessor&, const char* prefix, bool bipolar, juce::String title);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> cell (int i, int j) const;
    juce::RangedAudioParameter* paramAt (juce::Point<float>, int& i, int& j) const;
    PulseCatProcessor& processor;
    juce::String prefix, title;
    bool bipolar;
    juce::RangedAudioParameter* dragging = nullptr;
    float startValue = 0;
};

class PulseCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit PulseCatEditor (PulseCatProcessor&);
    ~PulseCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override { organism.tick(); trig.repaint(); mod.repaint(); }
    PulseCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    OrganismView organism { processor };
    MatrixGrid trig { processor, "trig", false, "fires" }, mod { processor, "mod", true, "bends" };
    cat::ParamToggle run { processor.apvts, "run", "RUN" };
    cat::LineSlider tempo { processor.apvts, "tempo", "OWN TEMPO" }, life { processor.apvts, "life", "LIFE" }, drive { processor.apvts, "drive", "DRIVE" },
                    space { processor.apvts, "space", "SPACE" }, feedback { processor.apvts, "feedback", "FEEDBACK" }, output { processor.apvts, "output", "OUTPUT" };
    juce::OwnedArray<cat::LineSlider> voiceSliders;
    juce::OwnedArray<cat::ParamCombo> rates;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PulseCatEditor)
};
