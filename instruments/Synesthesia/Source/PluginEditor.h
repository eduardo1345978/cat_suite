#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The picture with the scan line on it. Drag up / down: the line reads another part of the picture. */
class CanvasView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit CanvasView (SynesthesiaProcessor&);
    void update();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { setScan (e); }
    void mouseDrag (const juce::MouseEvent& e) override { setScan (e); }
    void mouseUp (const juce::MouseEvent&) override;

private:
    void setScan (const juce::MouseEvent&);
    SynesthesiaProcessor& processor;
    SynesthesiaProcessor::Picture pic;
    juce::Image image { juce::Image::RGB, 480, 210, true };
    int seen = -1;
    float pulse = 0;
    bool dragging = false;
};

/** A row of names (styles): the chosen one is lit. */
class ChoiceRow : public juce::Component
{
public:
    ChoiceRow (juce::RangedAudioParameter&, juce::StringArray names);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
    int current() const { return juce::roundToInt (param.convertFrom0to1 (param.getValue())); }
private:
    int indexAt (int x) const;
    juce::RangedAudioParameter& param;
    juce::StringArray names;
    int hover = -1;
};

/** The colour sets as little strips; the last one is your own (made by SURPRISE). */
class PaletteRow : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit PaletteRow (SynesthesiaProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    SynesthesiaProcessor& processor;
};

class SynesthesiaEditor : public juce::Component, private juce::Timer
{
public:
    explicit SynesthesiaEditor (SynesthesiaProcessor&);
    ~SynesthesiaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    SynesthesiaProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    CanvasView view { processor };
    ChoiceRow styles { *processor.apvts.getParameter ("style"), canvas::styleNames() };
    PaletteRow palettes { processor };
    juce::TextButton chordButton { "MOOD CHORD" }, shapeButton { "NEW SHAPE" }, surpriseButton { "SURPRISE" };
    juce::AudioProcessorValueTreeState::ButtonAttachment chordAttach { processor.apvts, "chord", chordButton };
    cat::LineSlider warp { processor.apvts, "warp", "WARP" }, detail { processor.apvts, "detail", "DETAIL" }, light { processor.apvts, "light", "LIGHT" },
                    scan { processor.apvts, "scan", "SCAN" }, drift { processor.apvts, "drift", "DRIFT" }, motion { processor.apvts, "motion", "MOTION" },
                    tone { processor.apvts, "tone", "TONE" }, attack { processor.apvts, "attack", "ATTACK" }, release { processor.apvts, "release", "RELEASE" },
                    glide { processor.apvts, "glide", "GLIDE" }, width { processor.apvts, "width", "WIDTH" }, space { processor.apvts, "space", "SPACE" },
                    react { processor.apvts, "react", "REACT" }, output { processor.apvts, "output", "OUTPUT" };
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };
    int lastStyle = -1, lastPalette = -1, lastMood = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynesthesiaEditor)
};
