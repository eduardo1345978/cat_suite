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

/** Hardware-style knobs: a dark knurled cap with a light pointer, the value as a coloured arc around it. */
class FatLaf : public cat::CatLookAndFeel
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
};

/** The shape of an envelope, drawn from its 4 knobs (so you SEE what A D S R do). */
class EnvView : public juce::Component
{
public:
    EnvView (FatCatProcessor& p, juce::String prefix, juce::Colour c) : processor (p), pre (prefix), col (c) {}
    void paint (juce::Graphics&) override;
private:
    FatCatProcessor& processor; juce::String pre; juce::Colour col;
};

/** The filter's response: which frequencies pass, with the resonance peak. */
class FilterView : public juce::Component
{
public:
    explicit FilterView (FatCatProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
private:
    FatCatProcessor& processor;
};

/** XY PAD: one finger moves two macros at once (the targets are picked next to it). Double-click = back to 0. */
class XYPad : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit XYPad (FatCatProcessor& p) : processor (p) { setTooltip ("XY PAD: drag = 2 macros at once (pick X and Y targets on the left). Double-click = reset."); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override { move (e); }
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
private:
    void move (const juce::MouseEvent&);
    void setParam (const char* id, float v);
    FatCatProcessor& processor;
};

/** The output meter (top right). */
class OutMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutMeter (FatCatProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void tick() { const float l = processor.engine.level.load(); shown = juce::jmax (l, shown * 0.88f); hold = l > hold ? l : hold * 0.995f; repaint(); }
private:
    FatCatProcessor& processor; float shown = 0, hold = 0;
};

/** BROWSE: every preset (factory + yours) with search, categories, favourites and tags worked out from the sound itself. */
class PresetBrowser : public juce::Component, private juce::ListBoxModel
{
public:
    explicit PresetBrowser (FatCatProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    std::function<void()> onClose;
    static juce::StringArray tagNames();
private:
    struct Row { juce::String name, category, key; int factory = -1; juce::File file; juce::StringArray tags; };
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    static juce::StringArray tagsFor (const std::vector<std::pair<juce::String, float>>& values);
    FatCatProcessor& processor;
    std::vector<Row> all, shown;
    juce::TextEditor search, saveName;
    juce::ComboBox saveCategory;
    juce::TextButton closeButton { "CLOSE" }, saveButton { "SAVE" };
    juce::OwnedArray<juce::TextButton> catChips, tagChips;
    juce::ListBox list { "presets", this };
    int category = -1;       // -1 all, 0..7, 8 favourites, 9 yours
    juce::StringArray activeTags;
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
    struct Panel { juce::String title; juce::Rectangle<int> r; juce::Colour accent; };
    std::vector<Panel> panels;

    FatCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    std::array<juce::TextButton, 8> categoryButtons;
    juce::TextButton randomButton { "SURPRISE" }, undoButton { "UNDO" }, diceButton { "DICE" }, browseButton { "BROWSE" }, spicyButton { "SPICY" };
    juce::TextButton f1Tab { "F1" }, f2Tab { "F2" }, setA { "SET A" }, setB { "SET B" }, morphOnButton { "MORPH" };
    juce::TextButton loadA { "LOAD SAMPLE" }, loadB { "LOAD SAMPLE" };
    std::unique_ptr<juce::FileChooser> chooser;
    void loadSample();
    void showFilter (bool two);
    bool filterTwo = false;
    // SIMPLE: only the big things (macros, filter, envelope, effects, playing) - less to look at
    juce::TextButton simpleButton { "SIMPLE" };
    bool simple = false;
    juce::Array<juce::Component*> hiddenBySimple;
    void setSimple (bool on);
    XYPad xy { processor };
    PresetBrowser browser { processor };
    OledView oled { processor };
    MatrixView matrix { processor };
    SeqView seq { processor };
    TouchStrip strip { processor };
    FatLaf laf;
    EnvView ampView { processor, "a", juce::Colour (0xffff7a1a) }, modView { processor, "e", juce::Colour (0xffffb347) };
    FilterView filterView { processor };
    OutMeter meter { processor };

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
