#include "PluginEditor.h"
#include "CatTheme.h"

using namespace juce;

namespace
{
constexpr int designW = 300, designH = 336, rowH = 36;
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
    const float r = size * 0.36f;
    const float v = sauce.getValue();
    const float angle = startAngle + v * (endAngle - startAngle);

    // the knob itself: a plain dark disc with one line
    const float kr = r;
    g.setColour (Colour (0xff1a1513));
    g.fillEllipse (Rectangle<float> (kr * 2, kr * 2).withCentre (c));
    g.setColour (faint);
    g.drawEllipse (Rectangle<float> (kr * 2, kr * 2).withCentre (c), 1.5f);
    const Point<float> tip (c.x + std::sin (angle) * kr * 0.82f, c.y - std::cos (angle) * kr * 0.82f);
    const Point<float> base (c.x + std::sin (angle) * kr * 0.45f, c.y - std::cos (angle) * kr * 0.45f);
    g.setColour (sauceRed.interpolatedWith (ink, 0.25f * glow));
    g.drawLine ({ base, tip }, 5.0f);

    // the range around the knob: a faint track and the amount of sauce in red (it glows with the music)
    const float ar = r + size * 0.06f;
    Path track, amount;
    track.addCentredArc (c.x, c.y, ar, ar, 0.0f, startAngle, endAngle, true);
    g.setColour (faint);
    g.strokePath (track, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    if (v > 0.001f)
    {
        amount.addCentredArc (c.x, c.y, ar, ar, 0.0f, startAngle, angle, true);
        g.setColour (sauceRed.withAlpha (0.25f + 0.35f * glow));
        g.strokePath (amount, PathStrokeType (7.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (sauceRed);
        g.strokePath (amount, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // what it is and how much: the name on top, the amount in the middle
    g.setColour (ink.withAlpha (0.55f));
    g.setFont (FontOptions (size * 0.045f).withStyle ("Bold"));
    g.drawText ("S A U C E - C A T", Rectangle<float> (b.getX(), c.y - r - size * 0.135f, b.getWidth(), size * 0.05f), Justification::centred);
    g.setColour (ink);
    g.setFont (FontOptions (size * 0.11f));
    g.drawText (String (roundToInt (v * 100.0f)) + "%", Rectangle<float> (r * 0.85f, size * 0.12f).withCentre (c.translated (0.0f, r * 0.05f)), Justification::centred);
    g.setColour (ink.withAlpha (0.4f));
    g.setFont (FontOptions (size * 0.04f));
    g.drawText ("drag up for more", Rectangle<float> (b.getX(), c.y + r + size * 0.07f, b.getWidth(), size * 0.05f), Justification::centred);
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
RecipeRow::RecipeRow (SauceCatProcessor& p) : processor (p), recipe (*p.apvts.getParameter ("recipe")),
    names (sauce::recipeNames()), hints (sauce::recipeHints())
{
    setMouseCursor (MouseCursor::PointingHandCursor);
}

int RecipeRow::current() const { return roundToInt (recipe.convertFrom0to1 (recipe.getValue())); }

int RecipeRow::indexAt (float x) const
{
    return jlimit (0, names.size() - 1, (int) (x / ((float) getWidth() / (float) names.size())));
}

void RecipeRow::paint (Graphics& g)
{
    const int n = names.size(), cur = current();
    const float w = (float) getWidth() / (float) n;
    g.setFont (FontOptions (12.0f).withStyle ("Bold"));
    for (int i = 0; i < n; ++i)
    {
        auto r = Rectangle<float> (w * (float) i, 0.0f, w, (float) getHeight());
        g.setColour (i == cur ? sauceRed : ink.withAlpha (i == hover ? 0.75f : 0.4f));
        g.drawFittedText (names[i].toLowerCase(), r.toNearestInt(), Justification::centred, 1, 0.7f);
        if (i == cur) g.fillRect (r.getCentreX() - 8.0f, r.getBottom() - 7.0f, 16.0f, 2.0f);
    }
}

void RecipeRow::mouseMove (const MouseEvent& e)
{
    hover = indexAt ((float) e.x);
    setTooltip (hints[hover]);
    repaint();
}

void RecipeRow::mouseDown (const MouseEvent& e)
{
    const int i = indexAt ((float) e.x);
    recipe.beginChangeGesture();
    recipe.setValueNotifyingHost (recipe.convertTo0to1 ((float) i));
    recipe.endChangeGesture();
    repaint();
}

//==============================================================================
SauceCatEditor::SauceCatEditor (SauceCatProcessor& p) : processor (p)
{
    addAndMakeVisible (knob);
    addAndMakeVisible (recipes);
    setSize (designW, designH);
    startTimerHz (30);
}

SauceCatEditor::~SauceCatEditor() { stopTimer(); }

void SauceCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
}

void SauceCatEditor::resized()
{
    auto r = getLocalBounds();
    recipes.setBounds (r.removeFromBottom (rowH).reduced (10, 0));
    knob.setBounds (r);
}

void SauceCatEditor::timerCallback()
{
    const auto now = Time::getMillisecondCounter();
    const float dt = lastTick == 0 ? 1.0f / 30.0f : jlimit (0.005f, 0.1f, (float) (now - lastTick) / 1000.0f);
    lastTick = now;
    knob.tick (dt);
    if (recipes.current() != lastRecipe) { lastRecipe = recipes.current(); recipes.repaint(); }   // a preset or the host changed it
}
