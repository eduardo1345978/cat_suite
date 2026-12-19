#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The 8 lanes: a label strip (name, mute, solo, length, rate, dice) and the step grid. One component, painted by hand. */
class LaneGrid : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum Mode { Trig, Velocity, Probability, Ratchet, Pitch, Nudge, Decay, Tone, Fx };
    LaneGrid (BruteCatProcessor&, std::function<void (int)> onSelect);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int mode = Trig, page = 0, selected = 0;
    static constexpr int labelW = 250;
private:
    struct Hit { int lane = -1, step = -1, button = -1; };
    Hit hitTest (juce::Point<int>) const;
    juce::Rectangle<int> laneRect (int lane) const;
    juce::Rectangle<int> stepRect (int lane, int step) const;
    juce::Rectangle<int> button (int lane, int b) const;     // 0 play, 1 M, 2 S, 3 len-, 4 len+, 5 rate, 6 dice
    void setFromY (int lane, int step, int y);
    BruteCatProcessor& processor;
    std::function<void (int)> onSelect;
    bool dragPaint = false, dragValue = false; int dragLane = -1;
public:
    void tick();                                             // 60 times a second: glows fade, meters glide
private:
    float glow[8][64] {}, meter[8] {}; int lastStep[8] { -1, -1, -1, -1, -1, -1, -1, -1 };
};

// the XY pad: drag the dot - X is the master filter (low-pass left, high-pass right), Y is the heat (BRUTAL on top)
class XYPad : public juce::Component, public juce::SettableTooltipClient
{
public:
    XYPad (juce::AudioProcessorValueTreeState& s) : apvts (s) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    void set (juce::Point<float>);
    juce::AudioProcessorValueTreeState& apvts;
};

/** Teenage Engineering-ish: a light grey body, flat coloured knobs with a dark tick, keys with a little lip, a dark screen. */
class TeLookAndFeel : public cat::CatLookAndFeel
{
public:
    TeLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    void drawLabel (juce::Graphics&, juce::Label&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

class BruteCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit BruteCatEditor (BruteCatProcessor&);
    ~BruteCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void selectVoice (int v);
    BruteCatProcessor& processor;
    TeLookAndFeel laf;
    cat::PresetBar presetBar { processor.presetManager, "" };
    LaneGrid grid;
    std::unique_ptr<cat::ParamCombo> style;
    std::unique_ptr<cat::ParamToggle> play, drumsOnly, buzz;
    juce::Slider buzzAmount;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> buzzAmountAttach;
    juce::TextButton diceBeat { "DICE BEAT" }, mutateButton { "MUTATE" }, fillButton { "FILL" }, midiButton { "MIDI" }, wavButton { "WAV" };
    std::unique_ptr<cat::ParamCombo> autoFill, padKey, padChords;
    float catBob = 0;   // the dancing cat
    void mouseDrag (const juce::MouseEvent&) override;
    bool midiDragging = false, wavDragging = false;
    XYPad xy { processor.apvts };
    juce::OwnedArray<juce::TextButton> sceneButtons;
    juce::OwnedArray<cat::Knob> playKnobs;            // SPACE, LENGTH, MORPH
    int lastHeader = -1;
    float lastMorph = -1.0f;
    int voicePage = 0;                                 // 0 MAIN (sound), 1 EXTRA (layer, LFO, FX)
    juce::TextButton mainTab { "MAIN" }, extraTab { "EXTRA" };
    std::unique_ptr<cat::ParamCombo> lfoRate, lfoShape;
    std::unique_ptr<cat::ParamToggle> midiOut;
    juce::TextButton resampleButton { "RESAMPLE 2 BARS" };
    std::unique_ptr<cat::ParamToggle> songToggle; std::unique_ptr<cat::ParamCombo> songBars;
    juce::OwnedArray<juce::TextButton> patternButtons, modeButtons, pageButtons, perfButtons;
    juce::TextButton copyButton { "COPY >" };
    // master
    juce::OwnedArray<cat::Knob> masterKnobs;
    std::unique_ptr<cat::ParamCombo> clipMode, delayTime;
    // the selected voice
    juce::OwnedArray<cat::Knob> voiceKnobs;
    juce::OwnedArray<cat::ParamCombo> voiceCombos;
    juce::TextButton loadSample { "LOAD SAMPLE" }, diceSound { "DICE SOUND" }, euclidButton { "EUCLID" }, clearButton { "CLEAR" };
    juce::Slider euclidHits, euclidRot;
    juce::ComboBox library;
    std::vector<std::pair<int, juce::String>> sectionLabels;
    std::unique_ptr<juce::FileChooser> chooser;
    int voice = 0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BruteCatEditor)
};
