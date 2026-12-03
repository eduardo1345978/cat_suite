#pragma once

#include "PluginProcessor.h"
#include "CatLookAndFeel.h"
#include "CatWidgets.h"
#include "PresetBar.h"
#include <juce_audio_utils/juce_audio_utils.h>

/** A tiny 3D vector (just what the crystal needs). */
struct V3
{
    float x = 0, y = 0, z = 0;
    V3() = default;
    V3 (float a, float b, float c) : x (a), y (b), z (c) {}
    V3 operator+ (V3 o) const { return { x + o.x, y + o.y, z + o.z }; }
    V3 operator- (V3 o) const { return { x - o.x, y - o.y, z - o.z }; }
    V3 operator* (float s) const { return { x * s, y * s, z * s }; }
    bool operator== (const V3&) const = default;
};

/** One Platonic solid: faces as ordered 3D points on the unit sphere. */
struct Solid
{
    std::vector<std::vector<V3>> faces;
};

/** The stage: a 3D glass crystal that turns with the sound, a white beam going in and a rainbow fan coming out.
    Drag left / right = turn it (ANGLE), up / down = bend the light (REFRACT). Double-click = back to the start. */
class CrystalView : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit CrystalView (PrismCatProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void themeChanged();
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void drawSolid (juce::Graphics&, const Solid&, float alpha, float yaw, float pitch, juce::Point<float> c, float radius, bool reflection);
    void setParam (const char* id, float value);
    PrismCatProcessor& processor;
    std::array<Solid, 5> solids;
    juce::Image backdrop;
    std::array<float, prism::maxPartials> lv {};
    float time = 0.0f, pulse = 0.0f, startAngle = 0.0f, startRefract = 0.0f;
    juce::Point<float> centre;
    float radius = 100.0f;
};

/** The spectrum: every partial as a beam of its own colour. */
class SpectrumView : public juce::Component, private juce::Timer
{
public:
    explicit SpectrumView (PrismCatProcessor& p) : processor (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    PrismCatProcessor& processor;
    std::array<float, prism::maxPartials> lv {};
};

/** Glass knobs: a dark glass disc, a rainbow arc for the value. */
class PrismLaf : public cat::CatLookAndFeel
{
public:
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
};

class PrismCatEditor : public juce::Component
{
public:
    explicit PrismCatEditor (PrismCatProcessor&);
    ~PrismCatEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Group { juce::String title; juce::Colour colour; juce::Rectangle<int> r; };
    std::vector<Group> groups;
    PrismCatProcessor& processor;
    PrismLaf laf;
    cat::PresetBar presetBar { processor.presetManager, "" };
    CrystalView crystal { processor };
    SpectrumView spectrum { processor };
    juce::TextButton diceButton { "DICE" };
    juce::OwnedArray<juce::TextButton> lookButtons;
    void setLook (int);
    juce::OwnedArray<cat::Knob> knobs;
    std::map<juce::String, cat::Knob*> byId;
    juce::MidiKeyboardComponent keys { processor.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard };
    cat::Knob* add (const juce::String& id, const juce::String& caption, juce::Colour c);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismCatEditor)
};
