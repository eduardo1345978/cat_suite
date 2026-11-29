#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"
#include <juce_dsp/juce_dsp.h>

/**
    Master-Cat's window, a clean studio look:
      left   - the ASSISTANT: style, loudness target, LISTEN, AMOUNT, MATCH, and its notes (what it did and why)
      middle - the SPECTRUM: the mix before (grey) and after (blue), the EQ curve with 5 handles you can drag
      right  - the METERS: LUFS (integrated, short-term, momentary), true peak, how hard the limiter works, width
      bottom - the five modules by hand (PRO): EQ, DYNAMICS, SATURATION, STEREO, LIMITER
*/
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

private:
    float xOf (float f) const;
    float fOf (float x) const;
    float yOfDb (float db, float range) const;
    void analyse (const std::array<float, MasterCatProcessor::ringSize>&, std::vector<float>& out);
    juce::Point<float> nodePos (int k) const;
    MasterCatProcessor& processor;
    juce::dsp::FFT fft { 12 };
    std::vector<float> win, buf, specIn, specOut;
    int dragging = -1;
    static constexpr const char* freqIds[5] = { "lsFreq", "b1Freq", "b2Freq", "b3Freq", "hsFreq" };
    static constexpr const char* gainIds[5] = { "lsGain", "b1Gain", "b2Gain", "b3Gain", "hsGain" };
};

class MeterView : public juce::Component
{
public:
    explicit MeterView (MasterCatProcessor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void tick();

private:
    MasterCatProcessor& processor;
    std::vector<float> history;      // short-term loudness, every 0.5 s
    int frames = 0;
};

/** the big round LISTEN button: a ring fills while it listens */
class ListenButton : public juce::Button
{
public:
    explicit ListenButton (MasterCatProcessor& p) : juce::Button ("LISTEN"), processor (p) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    MasterCatProcessor& processor;
};

/** a module's card: a title, an on / off switch, a one-line "what it does" */
class ModuleCard : public juce::Component
{
public:
    ModuleCard (MasterCatProcessor& p, const juce::String& title, const char* onId, const juce::String& help);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Rectangle<int> content() const { return getLocalBounds().withTrimmedTop (52).reduced (12, 4); }

private:
    juce::String title, help;
    cat::ParamToggle onOff;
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

    MasterCatProcessor& processor;
    cat::PresetBar presetBar { processor.presetManager, "" };
    cat::ParamToggle compare { processor.apvts, "compare", "COMPARE (same loudness)" };
    cat::ParamCombo style { processor.apvts, "style", "style", nullptr, 44 }, target { processor.apvts, "target", "target", nullptr, 44 };
    ListenButton listen { processor };
    cat::LineSlider amount { processor.apvts, "amount", "AMOUNT" };
    juce::TextButton match { "MATCH LOUDNESS" }, resetMeters { "RESET" };
    juce::TextEditor notes;
    SpectrumView spectrum { processor };
    MeterView meters { processor };

    ModuleCard eqCard { processor, "EQ", "eqOn", "the tone: drag the handles above" },
               dynCard { processor, "DYNAMICS", "dynOn", "3 bands, each squeezed on its own" },
               satCard { processor, "SATURATION", "satOn", "tape-like warmth and thickness" },
               stCard { processor, "STEREO", "stereoOn", "width, and the bass in the middle" },
               limCard { processor, "LIMITER", "limOn", "loud, never over the ceiling" };
    cat::LineSlider hp { processor.apvts, "hpFreq", "LOW CUT" }, ls { processor.apvts, "lsGain", "LOW" }, b1 { processor.apvts, "b1Gain", "LOW MID" },
                    b2 { processor.apvts, "b2Gain", "MID" }, b3 { processor.apvts, "b3Gain", "HIGH MID" }, hs { processor.apvts, "hsGain", "HIGH" },
                    thL { processor.apvts, "thLow", "LOW THRESH" }, thM { processor.apvts, "thMid", "MID THRESH" }, thH { processor.apvts, "thHigh", "HIGH THRESH" },
                    ratio { processor.apvts, "ratio", "RATIO" }, speed { processor.apvts, "speed", "SPEED" },
                    sat { processor.apvts, "sat", "DRIVE" },
                    width { processor.apvts, "width", "WIDTH" }, mono { processor.apvts, "monoBass", "MONO BASS" },
                    gain { processor.apvts, "gain", "GAIN" }, ceiling { processor.apvts, "ceiling", "CEILING" }, release { processor.apvts, "release", "RELEASE" };
    int lastNotesHash = -1;
    MasterCatProcessor::Listen lastState = MasterCatProcessor::Listen::idle;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterCatEditor)
};
