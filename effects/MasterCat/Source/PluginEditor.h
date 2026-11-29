#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"
#include <juce_dsp/juce_dsp.h>

/**
    Master-Cat's window (a clean studio look):
      top     - MASTER / TRACK, presets, snapshots A-D, export / import, COMPARE
      left    - the ASSISTANT (LISTEN, AMOUNT, MATCH), its notes and the PROBLEMS it found
      middle  - the CHAIN (drag the modules to reorder, click one to edit it), the SPECTRUM with the 8-band EQ, or the MIX
                (the tracks as bubbles), and below the selected module's controls with its own graph
      right   - the METERS: loudness, vectorscope, spectrogram, history
*/
namespace mcui
{
juce::Colour bandColour (int k);
}

class SpectrumView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SpectrumView (MasterCatProcessor&);
    void paint (juce::Graphics&) override;
    void tick();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::function<void (int)> onSelectBand;
    int selected = 0;
    float highlightFreq = 0.0f;     // a problem's frequency, shown with a red marker
    int highlightFrames = 0;

private:
    float xOf (float f) const;
    float fOf (float x) const;
    float yOfDb (float db) const;
    void analyse (const std::array<float, MasterCatProcessor::ringSize>&, std::vector<float>& out);
    juce::Point<float> nodePos (int k) const;
    int nodeAt (juce::Point<float>) const;
    void setParam (const juce::String& id, float v);
    MasterCatProcessor& processor;
    juce::dsp::FFT fft { 12 };
    std::vector<float> win, buf, specIn, specOut;
    int dragging = -1;
};

/** the tracks (Master-Cat set to TRACK on them) as bubbles: left / right = pan, up / down = volume, wheel = width */
class MixView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MixView (MasterCatProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct Bubble { int id; juce::String name; juce::Colour colour; float pan, gainDb, width, level, bright; bool mute, solo; };
    std::vector<Bubble> snapshot();
    juce::Point<float> posOf (float pan, float gainDb) const;
    int bubbleAt (juce::Point<float>);
    template <typename F> void withNode (int id, F&& f);
    MasterCatProcessor& processor;
    int dragging = -1;
    juce::Point<float> grabOffset;
};

/** the chain: 6 modules in their order (drag to move), then the clipper and the limiter */
class ChainStrip : public juce::Component
{
public:
    explicit ChainStrip (MasterCatProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void (int)> onSelect;      // module index (0..6), 7 = limiter
    int selected = 0;

private:
    juce::Rectangle<float> slot (int i) const;
    int slotAt (float x) const;
    MasterCatProcessor& processor;
    int dragFrom = -1, dragTo = -1;
    float dragX = 0.0f;
    bool moved = false;
};

/** a small picture of what the selected module does */
class ModuleGraph : public juce::Component
{
public:
    explicit ModuleGraph (MasterCatProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    int module = 1;

private:
    MasterCatProcessor& processor;
};

class MeterPanel : public juce::Component
{
public:
    explicit MeterPanel (MasterCatProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void tick();

private:
    void paintLoudness (juce::Graphics&, juce::Rectangle<int>);
    void paintScope (juce::Graphics&, juce::Rectangle<int>);
    void paintSpectrogram (juce::Graphics&, juce::Rectangle<int>);
    void paintHistory (juce::Graphics&, juce::Rectangle<int>);
    MasterCatProcessor& processor;
    std::array<juce::TextButton, 4> tabs;
    int tab = 0;
    std::vector<float> history;
    int frames = 0;
    juce::Image spectro;
    juce::dsp::FFT fft { 11 };
    std::vector<float> buf;
};

class ListenButton : public juce::Button
{
public:
    explicit ListenButton (MasterCatProcessor& p) : juce::Button ("LISTEN"), processor (p) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    MasterCatProcessor& processor;
};

/** a snapshot letter: click = recall, right-click = store */
class SnapButton : public juce::Button
{
public:
    SnapButton (MasterCatProcessor& p, int i) : juce::Button (juce::String::charToString ((juce::juce_wchar) ('A' + i))), processor (p), index (i) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    MasterCatProcessor& processor;
    int index;
};

/** the problems the assistant found; clicking one with a frequency shows it on the spectrum */
class ProblemList : public juce::Component
{
public:
    explicit ProblemList (MasterCatProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (float)> onShow;
    int preferredHeight (int width) const;

private:
    std::vector<juce::Rectangle<int>> rows;
    MasterCatProcessor& processor;
};

class MasterCatEditor : public juce::Component, private juce::Timer
{
public:
    explicit MasterCatEditor (MasterCatProcessor&);
    ~MasterCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void refreshNotes();
    void selectModule (int m);
    void selectBand (int k);
    void layoutPanel();
    void updateRole();

    MasterCatProcessor& processor;
    juce::TextButton roleMaster { "MASTER" }, roleTrack { "TRACK" };
    cat::PresetBar presetBar { processor.presetManager, "" };
    std::array<std::unique_ptr<SnapButton>, 4> snapButtons;
    juce::TextButton exportB { "EXPORT" }, importB { "IMPORT" };
    cat::ParamToggle compare { processor.apvts, "compare", "COMPARE" };
    std::unique_ptr<juce::FileChooser> chooser;

    // assistant
    cat::ParamCombo style { processor.apvts, "style", "style", nullptr, 40 }, target { processor.apvts, "target", "target", nullptr, 40 };
    ListenButton listen { processor };
    cat::LineSlider amount { processor.apvts, "amount", "AMOUNT" };
    juce::TextButton match { "MATCH LOUDNESS" }, resetMeters { "RESET METERS" };
    juce::TextEditor notes;
    ProblemList problemList { processor };

    // middle
    ChainStrip chainStrip { processor };
    juce::TextButton viewSpec { "SPECTRUM / EQ" }, viewMix { "MIX (tracks)" };
    SpectrumView spectrum { processor };
    MixView mix { processor };
    ModuleGraph graph { processor };
    int module = 0, band = 1;

    // the module panel: the controls of the selected module
    std::array<juce::TextButton, master::numBands> bandButtons;
    std::unique_ptr<cat::ParamToggle> bOn;
    std::unique_ptr<cat::ParamCombo> bType, bMode;
    std::unique_ptr<cat::LineSlider> bFreq, bGain, bQ;
    std::unique_ptr<cat::ParamToggle> modOn;
    std::vector<std::unique_ptr<cat::LineSlider>> modSliders;

    MeterPanel meters { processor };

    // TRACK role
    juce::Label trackName;
    cat::LineSlider tGain { processor.apvts, "tGain", "VOLUME" }, tPan { processor.apvts, "tPan", "PAN" }, tWidth { processor.apvts, "tWidth", "WIDTH" };
    cat::ParamToggle tMute { processor.apvts, "tMute", "MUTE" }, tSolo { processor.apvts, "tSolo", "SOLO" };

    int lastNotesHash = -1;
    bool lastTrack = false;
    MasterCatProcessor::Listen lastState = MasterCatProcessor::Listen::idle;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterCatEditor)
};
