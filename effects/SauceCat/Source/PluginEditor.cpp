#include "PluginEditor.h"
#include "CatTheme.h"

using namespace juce;

namespace
{
constexpr int designW = 1000, designH = 620;
const Colour cream (0xfffff1dc), dim (0xffbfae9c);

// every recipe has its colour (the sauce in the pot)
Colour recipeColour (int r)
{
    static const Colour c[] { Colour (0xffe0442f), Colour (0xfff2c65a), Colour (0xffffa62b), Colour (0xffff2d1f), Colour (0xff8a4a2b), Colour (0xff5b4636) };
    return c[jlimit (0, 5, r)];
}
}

//==============================================================================
SaucePot::SaucePot (SauceCatProcessor& p) : processor (p), sauce (*p.apvts.getParameter ("sauce"))
{
    setTooltip ("SAUCE: drag up / down to pour more in or take some out. Double-click = half a pot. Shift = fine.");
    setMouseCursor (MouseCursor::UpDownResizeCursor);
}

void SaucePot::tick (float dt)
{
    phase += dt;
    const float in = jlimit (0.0f, 1.0f, std::sqrt (processor.engine.inLevel.load()) * 1.4f);
    level += (in - level) * jmin (1.0f, dt * 8.0f);
    // the sauce bubbles: more with the music and with more sauce
    const float amount = sauce.getValue();
    if (rng.nextFloat() < (0.08f + 0.9f * level) * (0.2f + amount) * dt * 30.0f)
        bubbles.push_back ({ rng.nextFloat(), 0.0f, 3.0f + rng.nextFloat() * 9.0f * (0.4f + level), 0.25f + rng.nextFloat() * 0.5f });
    for (auto& b : bubbles) b.y += b.speed * dt;
    bubbles.erase (std::remove_if (bubbles.begin(), bubbles.end(), [] (const Bubble& b) { return b.y > 1.0f; }), bubbles.end());
    repaint();
}

void SaucePot::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float amount = sauce.getValue();
    const int recipe = roundToInt (processor.apvts.getRawParameterValue ("recipe")->load());
    const Colour col = recipeColour (recipe);

    // the pot
    auto pot = b.reduced (b.getWidth() * 0.12f, b.getHeight() * 0.1f).withTrimmedTop (b.getHeight() * 0.08f);
    Path body;
    body.addRoundedRectangle (pot.getX(), pot.getY(), pot.getWidth(), pot.getHeight(), 46.0f, 46.0f, false, false, true, true);
    g.setColour (Colour (0xff1b1512));
    g.fillPath (body);

    // the sauce inside, with a wavy top that moves with the music
    const float fillTop = pot.getBottom() - pot.getHeight() * (0.08f + 0.84f * amount);
    Path liquid;
    liquid.startNewSubPath (pot.getX(), pot.getBottom());
    const int steps = 48;
    for (int i = 0; i <= steps; ++i)
    {
        const float x = pot.getX() + pot.getWidth() * (float) i / steps;
        const float wave = std::sin ((float) i * 0.45f + phase * 2.2f) * (3.0f + 10.0f * level) + std::sin ((float) i * 0.17f - phase * 1.3f) * 4.0f;
        liquid.lineTo (x, fillTop + wave);
    }
    liquid.lineTo (pot.getRight(), pot.getBottom());
    liquid.closeSubPath();
    g.saveState();
    g.reduceClipRegion (body);
    g.setGradientFill (ColourGradient (col.brighter (0.25f), pot.getCentreX(), fillTop, col.darker (0.6f), pot.getCentreX(), pot.getBottom(), false));
    g.fillPath (liquid);
    // the bubbles rising in it
    for (auto& bb : bubbles)
    {
        const float y = pot.getBottom() - (pot.getBottom() - fillTop) * bb.y;
        const float x = pot.getX() + 20.0f + (pot.getWidth() - 40.0f) * bb.x;
        g.setColour (Colours::white.withAlpha (0.25f * (1.0f - bb.y)));
        g.drawEllipse (Rectangle<float> (bb.r * 2, bb.r * 2).withCentre ({ x, y }), 1.5f);
    }
    // a shine on the glass
    g.setColour (Colours::white.withAlpha (0.06f));
    g.fillRoundedRectangle (pot.getX() + 18, pot.getY() + 10, 18, pot.getHeight() - 40, 9.0f);
    g.restoreState();
    g.setColour (cream.withAlpha (0.25f));
    g.strokePath (body, PathStrokeType (3.0f));
    // the rim
    g.setColour (Colour (0xff3a2e27));
    g.fillRoundedRectangle (pot.getX() - 14, pot.getY() - 10, pot.getWidth() + 28, 16, 8.0f);

    // the steam: more sauce, more heat, more steam
    const float heat = processor.engine.heat.load();
    g.setColour (cream.withAlpha (0.05f + 0.18f * heat));
    for (int i = 0; i < 3; ++i)
    {
        Path s;
        const float x0 = pot.getCentreX() + (float) (i - 1) * pot.getWidth() * 0.22f;
        s.startNewSubPath (x0, pot.getY() - 16);
        for (int k = 1; k <= 12; ++k)
            s.lineTo (x0 + std::sin ((float) k * 0.7f + phase * 1.6f + (float) i) * 10.0f, pot.getY() - 16 - (float) k * 6.0f * (0.4f + heat));
        g.strokePath (s, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // the amount, written on the sauce
    g.setFont (cat::displayFont (78.0f));
    const auto num = String (roundToInt (amount * 100.0f)) + "%";
    const auto box = Rectangle<float> (300.0f, 90.0f).withCentre (pot.getCentre().translated (0, 20));
    g.setColour (Colours::black.withAlpha (0.25f));
    g.drawText (num, box.translated (2, 3), Justification::centred);
    g.setColour (cream);
    g.drawText (num, box, Justification::centred);
}

void SaucePot::mouseDown (const MouseEvent&) { startValue = sauce.getValue(); dragging = false; }

void SaucePot::mouseDrag (const MouseEvent& e)
{
    if (! dragging && std::abs (e.getDistanceFromDragStartY()) > 2) { dragging = true; sauce.beginChangeGesture(); }
    if (dragging)
    {
        const float sens = e.mods.isShiftDown() ? 0.0008f : 0.004f;
        sauce.setValueNotifyingHost (jlimit (0.0f, 1.0f, startValue - (float) e.getDistanceFromDragStartY() * sens));
    }
}

void SaucePot::mouseUp (const MouseEvent&)
{
    if (dragging) sauce.endChangeGesture();
    dragging = false;
}

void SaucePot::mouseDoubleClick (const MouseEvent&)
{
    sauce.beginChangeGesture();
    sauce.setValueNotifyingHost (sauce.getDefaultValue());
    sauce.endChangeGesture();
}

//==============================================================================
SauceCatEditor::SauceCatEditor (SauceCatProcessor& p) : processor (p)
{
    addAndMakeVisible (presetBar);
    addAndMakeVisible (pot);
    const auto names = sauce::recipeNames(), hints = sauce::recipeHints();
    for (int i = 0; i < names.size(); ++i)
    {
        auto* b = recipeButtons.add (new TextButton (names[i].toUpperCase()));
        b->setTooltip (names[i].toUpperCase() + ": " + hints[i]);
        b->onClick = [this, i] { selectRecipe (i); };
        addAndMakeVisible (b);
    }
    for (auto* s : { &mix, &output })
    {
        s->setColours (Colour (0xffffa62b), Colour (0xffe0442f));
        addAndMakeVisible (*s);
    }
    mix.getSlider().setTooltip ("MIX: 100 % = all sauce. Lower it to blend the sauced sound with the original (parallel processing).");
    output.getSlider().setTooltip ("OUTPUT: the final level.");
    autoGain.setTooltip ("AUTO GAIN: Sauce-Cat comes out as loud as it went in - so you judge 'better', not just 'louder'. Keep it on.");
    addAndMakeVisible (autoGain);
    setSize (designW, designH);
    startTimerHz (30);
}

SauceCatEditor::~SauceCatEditor() { stopTimer(); }

void SauceCatEditor::selectRecipe (int i)
{
    if (auto* prm = processor.apvts.getParameter ("recipe"))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
        prm->endChangeGesture();
    }
}

void SauceCatEditor::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const int recipe = roundToInt (processor.apvts.getRawParameterValue ("recipe")->load());
    ColourGradient bg (recipeColour (recipe).withMultipliedBrightness (0.22f), b.getCentreX(), b.getHeight() * 0.45f, Colour (0xff0b0807),
                       b.getCentreX() + b.getWidth() * 0.65f, b.getHeight() * 0.45f, true);
    g.setGradientFill (bg);
    g.fillAll();

    g.setColour (cream);
    g.setFont (cat::displayFont (28.0f));
    g.drawText ("SAUCE-CAT", 40, 28, 300, 40, Justification::centredLeft);
    g.setFont (cat::catFont (12.0f));
    g.setColour (dim);
    g.drawText ("the secret sauce", 42, 62, 300, 18, Justification::centredLeft);

    // what the recipe does, under the buttons
    g.setFont (cat::catFont (12.5f));
    g.setColour (dim);
    g.drawFittedText (sauce::recipeHints()[recipe], 60, 520, getWidth() - 120, 20, Justification::centred, 1);

    // what it is doing right now
    g.setFont (cat::catFont (11.0f));
    g.setColour (dim.withAlpha (0.75f));
    const float glue = processor.engine.glueDb.load(), ag = processor.engine.autoGainDb.load();
    g.drawText ("glue " + String (glue, 1) + " dB   auto gain " + String (ag >= 0.0f ? "+" : "") + String (ag, 1) + " dB",
                getWidth() - 340, 586, 300, 18, Justification::centredRight);
}

void SauceCatEditor::resized()
{
    presetBar.setBounds (getWidth() - 340, 30, 300, 34);
    pot.setBounds (300, 80, 400, 370);
    const int bw = 120, gap = 10, n = recipeButtons.size();
    int x = (getWidth() - (n * bw + (n - 1) * gap)) / 2;
    for (auto* b : recipeButtons) { b->setBounds (x, 470, bw, 38); x += bw + gap; }
    mix.setBounds (60, 560, 220, 40);
    output.setBounds (310, 560, 220, 40);
    autoGain.setBounds (560, 568, 120, 26);
}

void SauceCatEditor::timerCallback()
{
    const auto now = Time::getMillisecondCounter();
    const float dt = lastTick == 0 ? 1.0f / 30.0f : jlimit (0.005f, 0.1f, (float) (now - lastTick) / 1000.0f);
    lastTick = now;
    pot.tick (dt);
    const int recipe = roundToInt (processor.apvts.getRawParameterValue ("recipe")->load());
    for (int i = 0; i < recipeButtons.size(); ++i)
        recipeButtons[i]->setColour (TextButton::buttonColourId, i == recipe ? recipeColour (i).withMultipliedBrightness (0.8f) : Colour (0xff221a16));
    repaint (0, 510, getWidth(), 110);
    repaint (0, 0, getWidth(), 80);
}
