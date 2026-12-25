#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"

/** The memory (the last 8 s, newest on the right) and every grain: left/right = where it reads, up/down = its pitch,
    a tail = its direction (pink = backwards), brightness = how loud it is right now. */
class MemoryView : public juce::Component, public juce::SettableTooltipClient, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit MemoryView (GrainCatProcessor& p) : processor (p)
    {
        setTooltip ("THE MEMORY: the last 8 seconds of the input, newest on the right. Every dot is a grain: "
                    "where it reads (left / right), its pitch (up / down), pink = backwards. FREEZE stops the recording.");
        startTimerHz (40);
    }
    void paint (juce::Graphics&) override;
    // drop a sound file on the memory = load it as the SAMPLE
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragging = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragging = false; repaint(); }
private:
    void timerCallback() override;
    GrainCatProcessor& processor;
    bool dragging = false;
    struct Spark { juce::Point<float> p; float life, size; bool rev; };
    std::vector<Spark> sparks;
    float shownPos = -1.0f;
};

/** A tiny picture of one LFO: its shape scrolling past. */
class LfoScope : public juce::Component, private juce::Timer
{
public:
    LfoScope (GrainCatProcessor& p, int index) : processor (p), k (index) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { history[(size_t) head] = processor.lfoValue[(size_t) k].load(); head = (head + 1) % (int) history.size(); repaint(); }
    GrainCatProcessor& processor;
    int k, head = 0;
    std::array<float, 90> history {};
};

class GrainLaf : public cat::CatLookAndFeel
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
};

class GrainCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit GrainCatEditor (GrainCatProcessor&);
    ~GrainCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    struct Section { juce::String title; juce::Rectangle<int> r; };
    std::vector<Section> sections;
    GrainCatProcessor& processor;
    GrainLaf laf;
    cat::PresetBar presetBar { processor.presetManager, "" };
    MemoryView memory { processor };
    LfoScope scope1 { processor, 0 }, scope2 { processor, 1 };
    juce::TextButton diceButton { "SURPRISE" };
    juce::TextButton sampleButton { "LOAD SAMPLE" }, clearButton { "LIVE INPUT" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::OwnedArray<cat::ParamToggle> toggles;
    juce::OwnedArray<cat::Knob> knobs;
    juce::OwnedArray<cat::ParamCombo> combos;
    std::map<juce::String, juce::Component*> byId;
    void place (const juce::String& id, juce::Rectangle<int> r) { if (auto* c = byId[id]) c->setBounds (r); }
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrainCatEditor)
};
