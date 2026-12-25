#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

class FreakLaf : public cat::CatLookAndFeel
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
};

class FreakCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit FreakCatEditor (FreakCatProcessor&);
    ~FreakCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    struct Section { juce::String title; juce::Rectangle<int> r; juce::Colour colour; };
    std::vector<Section> sections;
    void tintKnobs();
    float lastModTargets = -1.0f;
    FreakCatProcessor& processor;
    FreakLaf laf;
    cat::PresetBar presetBar { processor.presetManager, "" };
    juce::TextButton randomButton { "SURPRISE" }, spicyButton { "SPICY" }, setA { "SET A" }, setB { "SET B" }, sendButton { "SEND ALL" };
    std::unique_ptr<cat::ParamToggle> morphToggle, thruToggle;
    juce::OwnedArray<cat::Knob> knobs;
    juce::OwnedArray<cat::ParamCombo> combos;
    std::map<juce::String, juce::Component*> byId;
    juce::String status;
    int lastSentCount = -1, lastReceived = -1;
    juce::uint32 lastInAt = 0;
    cat::Knob* knob (const char* id, const char* caption);
    cat::ParamCombo* combo (const char* id);
    void place (const juce::String& id, juce::Rectangle<int> r) { if (auto* c = byId[id]) c->setBounds (r); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FreakCatEditor)
};
