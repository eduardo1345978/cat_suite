#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"
#include <map>

class FatCatProcessor;

/** The OLED screen in the middle: both oscillators' waveforms, the output scope, the patch name, LFO / CYC lights. */
class OledView : public juce::Component
{
public:
    explicit OledView (FatCatProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void refresh();
private:
    FatCatProcessor& processor;
    std::array<float, 128> waveA {}, waveB {};
    std::array<float, 256> scope {};
    int frame = 0;
};

/** The mod matrix as a grid of dots: rows = sources, columns = targets.
    Click a cell = connect (drag up / down = amount), right-click = disconnect. Max 8 connections. */
class MatrixView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MatrixView (FatCatProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    juce::Rectangle<float> cell (int src, int dst) const;
    bool cellAt (juce::Point<float>, int& src, int& dst) const;
    int slotFor (int src, int dst) const;
    float get (const juce::String& id) const;
    void set (const juce::String& id, float v);
    FatCatProcessor& processor;
    int dragSlot = -1; float dragStart = 0.0f;
};

/** 16 steps: drag a step up / down = its note, click the bottom light = on / off, the top light = accent;
    the thin lane at the bottom = the SEQ LANE modulation (route it in the matrix). */
class SeqView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SeqView (FatCatProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    int stepAt (float x) const;
    void edit (const juce::MouseEvent&, bool first);
    FatCatProcessor& processor;
    int dragMode = 0;   // 1 note, 2 mod
};

/** The touch strip: slide your finger = PRESSURE (route it anywhere in the matrix). */
class TouchStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TouchStrip (FatCatProcessor& p) : processor (p) { setTooltip ("TOUCH STRIP: drag on it = PRESSURE (like pressing a key harder). Route PRESSURE in the matrix."); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    FatCatProcessor& processor;
};

class FatCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit FatCatEditor (FatCatProcessor&);
    ~FatCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showCategory (int category);
    struct Panel { juce::String title; juce::Rectangle<int> r; };
    std::vector<Panel> panels;

    FatCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    std::array<juce::TextButton, 8> categoryButtons;
    juce::TextButton randomButton { "RANDOM" }, undoButton { "UNDO" };
    OledView oled { processor };
    MatrixView matrix { processor };
    SeqView seq { processor };
    TouchStrip strip { processor };

    using K = cat::Knob;
    using L = cat::LineSlider;
    using C = cat::ParamCombo;
    juce::OwnedArray<K> knobs;
    juce::OwnedArray<L> lines;
    juce::OwnedArray<C> combos;
    juce::OwnedArray<cat::ParamToggle> toggles;
    std::map<juce::String, juce::Component*> byId;
    K* add (const juce::String& id, const juce::String& caption, juce::Colour col);
    L* addLine (const juce::String& id, const juce::String& caption);
    C* addCombo (const juce::String& id, const juce::String& caption, int captionW);
    void place (const juce::String& id, juce::Rectangle<int> r) { if (auto* c = byId[id]) c->setBounds (r); }

    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };
    int lastTypeA = -1, lastTypeB = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FatCatEditor)
};
