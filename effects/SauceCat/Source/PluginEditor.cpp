#include "PluginEditor.h"
#include "CatTheme.h"

using namespace juce;

namespace
{
constexpr int designW = 420, designH = 460;
const Colour bg (0xff0e0b0a), ink (0xfff3e6d8), faint (0xff3a302b), sauceRed (0xffe0442f);
constexpr float startAngle = MathConstants<float>::pi * 1.25f, endAngle = MathConstants<float>::pi * 2.75f;
}

//==============================================================================
SauceKnob::SauceKnob (SauceCatProcessor& p) : processor (p), sauce (*p.apvts.getParameter ("sauce"))
{
    setTooltip ("SAUCE: drag up / down (Shift = fine, double-click = 50 %)");
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

void SauceKnob::tick (float dt)
{
    // the ring breathes a little with the music
    const float in = jlimit (0.0f, 1.0f, std::sqrt (processor.engine.inLevel.load()) * 1.3f);
    glow += (in - glow) * jmin (1.0f, dt * 10.0f);
    repaint();
}

void SauceKnob::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float size = jmin (b.getWidth(), b.getHeight());
    const auto c = b.getCentre();
    const float r = size * 0.40f;
    const float v = sauce.getValue();
    const float angle = startAngle + v * (endAngle - startAngle);

    // the track and the amount
    Path track; track.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
    g.setColour (faint);
    g.strokePath (track, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
    if (v > 0.002f)
    {
        Path arc; arc.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, angle, true);
        g.setColour (sauceRed.withAlpha (0.18f + 0.25f * glow));
        g.strokePath (arc, PathStrokeType (14.0f + 8.0f * glow, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (sauceRed);
        g.strokePath (arc, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // the knob itself: a plain dark disc with one line
    const float kr = r * 0.72f;
    g.setColour (Colour (0xff1a1513));
    g.fillEllipse (Rectangle<float> (kr * 2, kr * 2).withCentre (c));
    g.setColour (faint);
    g.drawEllipse (Rectangle<float> (kr * 2, kr * 2).withCentre (c), 1.5f);
    const Point<float> tip (c.x + std::sin (angle) * kr * 0.82f, c.y - std::cos (angle) * kr * 0.82f);
    const Point<float> base (c.x + std::sin (angle) * kr * 0.45f, c.y - std::cos (angle) * kr * 0.45f);
    g.setColour (ink);
    g.drawLine ({ base, tip }, 4.0f);

    // the number, quietly under it
    g.setFont (cat::catFont (15.0f));
    g.setColour (ink.withAlpha (0.55f));
    g.drawText (String (roundToInt (v * 100.0f)) + "%", Rectangle<float> (120.0f, 22.0f).withCentre ({ c.x, c.y + r + 22.0f }), Justification::centred);
}

void SauceKnob::mouseDown (const MouseEvent&) { startValue = sauce.getValue(); dragging = false; }

void SauceKnob::mouseDrag (const MouseEvent& e)
{
    if (! dragging && std::abs (e.getDistanceFromDragStartY()) > 2) { dragging = true; sauce.beginChangeGesture(); }
    if (dragging)
    {
        const float sens = e.mods.isShiftDown() ? 0.0008f : 0.004f;
        sauce.setValueNotifyingHost (jlimit (0.0f, 1.0f, startValue - (float) e.getDistanceFromDragStartY() * sens));
    }
}

void SauceKnob::mouseUp (const MouseEvent&)
{
    if (dragging) sauce.endChangeGesture();
    dragging = false;
}

void SauceKnob::mouseDoubleClick (const MouseEvent&)
{
    sauce.beginChangeGesture();
    sauce.setValueNotifyingHost (sauce.getDefaultValue());
    sauce.endChangeGesture();
}

void SauceKnob::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    sauce.beginChangeGesture();
    sauce.setValueNotifyingHost (jlimit (0.0f, 1.0f, sauce.getValue() + w.deltaY * 0.05f));
    sauce.endChangeGesture();
}

//==============================================================================
SauceCatEditor::SauceCatEditor (SauceCatProcessor& p) : processor (p)
{
    addAndMakeVisible (knob);
    setSize (designW, designH);
    startTimerHz (30);
}

SauceCatEditor::~SauceCatEditor() { stopTimer(); }

void SauceCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setFont (cat::catFont (13.0f).withExtraKerningFactor (0.45f));
    g.setColour (ink.withAlpha (0.6f));
    g.drawText ("SAUCE", getLocalBounds().removeFromTop (64), Justification::centred);
}

void SauceCatEditor::resized()
{
    knob.setBounds (getLocalBounds().withTrimmedTop (40).reduced (20));
}

void SauceCatEditor::timerCallback()
{
    const auto now = Time::getMillisecondCounter();
    const float dt = lastTick == 0 ? 1.0f / 30.0f : jlimit (0.005f, 0.1f, (float) (now - lastTick) / 1000.0f);
    lastTick = now;
    knob.tick (dt);
}
