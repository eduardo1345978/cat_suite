#include "PluginEditor.h"
#include "CatTheme.h"

using namespace juce;

namespace
{
constexpr int designW = 1000, designH = 600;
const Colour night (0xff07081a), deep (0xff141a3d), star (0xffd9e2ff), dreamCol (0xffb58cff), wakeCol (0xffffc96b), dim (0xff8a90b8);
}

//==============================================================================
Point<float> DreamView::grainPos (int g, int n) const
{
    // a spiral: the oldest memories outside, the newest near the cat in the middle
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre();
    const float t = n > 1 ? (float) g / (float) (n - 1) : 0.0f;
    const float turns = 3.2f;
    const float a = t * turns * MathConstants<float>::twoPi;
    const float r = (0.18f + 0.80f * t) * 0.5f * jmin (b.getWidth(), b.getHeight()) * 0.92f;
    return { c.x + std::cos (a) * r, c.y + std::sin (a) * r };
}

void DreamView::paint (Graphics& g)
{
    auto& e = processor.engine;
    const auto b = getLocalBounds().toFloat();
    const float sleepAmt = e.uiSleep.load();
    g.setGradientFill (ColourGradient (deep.interpolatedWith (dreamCol, 0.12f * sleepAmt), b.getCentreX(), b.getCentreY(), night, b.getRight(), b.getBottom(), true));
    g.fillRoundedRectangle (b, 18.0f);

    const int n = jmax (2, e.uiGrains.load());
    const int writing = e.uiWrite.load();

    // the memory: one star per grain, brighter = louder; the one being written blinks warm
    for (int i = 0; i < n; ++i)
    {
        const float lv = e.uiGrainLevel[(size_t) i].load();
        const auto p = grainPos (i, n);
        if (i == writing)
        {
            g.setColour (wakeCol.withAlpha (0.5f + 0.5f * std::sin (phase * 10.0f)));
            g.fillEllipse (Rectangle<float> (7, 7).withCentre (p));
            continue;
        }
        if (lv <= 0.0f) { g.setColour (star.withAlpha (0.06f)); g.fillEllipse (Rectangle<float> (2, 2).withCentre (p)); continue; }
        const float twinkle = 0.75f + 0.25f * std::sin (phase * 2.0f + (float) i * 1.7f);
        g.setColour (star.withAlpha (jlimit (0.15f, 1.0f, 0.2f + lv) * twinkle));
        const float s = 2.0f + 5.0f * lv;
        g.fillEllipse (Rectangle<float> (s, s).withCentre (p));
    }

    // the dream's path: the last jumps, fading
    const int head = e.uiPathHead.load();
    Point<float> prev;
    bool have = false;
    for (int k = 15; k >= 0; --k)
    {
        const int gi = e.uiPath[(size_t) ((head - k + 16) % 16)].load();
        if (gi < 0 || gi >= n) { have = false; continue; }
        const auto p = grainPos (gi, n);
        if (have)
        {
            const float alpha = (1.0f - (float) k / 16.0f) * (0.25f + 0.6f * jmax (sleepAmt, processor.apvts.getRawParameterValue ("dream")->load()));
            g.setColour (dreamCol.withAlpha (alpha));
            g.drawLine ({ prev, p }, 1.0f + 1.5f * (1.0f - (float) k / 16.0f));
        }
        prev = p; have = true;
    }
    if (const int cur = e.uiCurrent.load(); cur >= 0 && cur < n)
    {
        const auto p = grainPos (cur, n);
        g.setColour (dreamCol.withAlpha (0.35f));
        g.fillEllipse (Rectangle<float> (22, 22).withCentre (p));
        g.setColour (dreamCol);
        g.fillEllipse (Rectangle<float> (9, 9).withCentre (p));
    }

    // the cat in the middle: awake (eyes open, following the input) or asleep (closed eyes, z z z)
    const auto c = b.getCentre();
    const float hr = jmin (b.getWidth(), b.getHeight()) * 0.085f;
    Path catHead;
    catHead.addEllipse (c.x - hr, c.y - hr * 0.85f, hr * 2, hr * 1.8f);
    catHead.addTriangle (c.x - hr * 0.95f, c.y - hr * 0.3f, c.x - hr * 0.75f, c.y - hr * 1.45f, c.x - hr * 0.2f, c.y - hr * 0.8f);
    catHead.addTriangle (c.x + hr * 0.95f, c.y - hr * 0.3f, c.x + hr * 0.75f, c.y - hr * 1.45f, c.x + hr * 0.2f, c.y - hr * 0.8f);
    g.setColour (Colour (0xff1c2147));
    g.fillPath (catHead);
    g.setColour (star.withAlpha (0.35f));
    g.strokePath (catHead, PathStrokeType (1.5f));
    const float eyeY = c.y - hr * 0.05f, eyeDx = hr * 0.42f;
    if (sleepAmt > 0.5f)
    {
        g.setColour (star.withAlpha (0.8f));
        for (int s = -1; s <= 1; s += 2)
        {
            Path lid; lid.startNewSubPath (c.x + s * eyeDx - hr * 0.22f, eyeY);
            lid.quadraticTo (c.x + s * eyeDx, eyeY + hr * 0.18f, c.x + s * eyeDx + hr * 0.22f, eyeY);
            g.strokePath (lid, PathStrokeType (2.0f));
        }
        g.setFont (cat::catFont (16.0f, true));
        for (int z = 0; z < 3; ++z)
        {
            const float up = std::fmod (phase * 0.5f + (float) z / 3.0f, 1.0f);
            g.setColour (dreamCol.withAlpha (1.0f - up));
            g.drawText ("z", Rectangle<float> (20, 20).withCentre ({ c.x + hr * (0.9f + up * 0.8f), c.y - hr * (1.0f + up * 1.6f) }), Justification::centred);
        }
    }
    else
    {
        const float open = 0.35f + 0.65f * jmin (1.0f, e.uiInLevel.load() * 3.0f);
        for (int s = -1; s <= 1; s += 2)
        {
            g.setColour (wakeCol);
            g.fillEllipse (Rectangle<float> (hr * 0.36f, hr * 0.36f * open + 2.0f).withCentre ({ c.x + s * eyeDx, eyeY }));
            g.setColour (night);
            g.fillEllipse (Rectangle<float> (hr * 0.08f, hr * 0.3f * open + 1.0f).withCentre ({ c.x + s * eyeDx, eyeY }));
        }
    }

    g.setColour (dim);
    g.setFont (cat::catFont (11.5f));
    g.drawText (sleepAmt > 0.5f ? "asleep - dreaming of what you played" : "awake - listening", b.reduced (16.0f, 12.0f).removeFromBottom (16.0f), Justification::centredLeft);
    g.drawText (String (n) + " memories", b.reduced (16.0f, 12.0f).removeFromBottom (16.0f), Justification::centredRight);
}

//==============================================================================
DreamCatEditor::DreamCatEditor (DreamCatProcessor& p) : processor (p)
{
    addAndMakeVisible (presetBar);
    addAndMakeVisible (view);
    for (auto* s : { &dream, &weird, &drift, &haze, &output })
    {
        s->setColours (Colour (0xff6d7cff), dreamCol);
        addAndMakeVisible (*s);
    }
    for (auto* c : { &grain, &memory }) addAndMakeVisible (*c);
    for (auto* t : { &freeze, &sleep }) addAndMakeVisible (*t);

    dream.getSlider().setTooltip ("DREAM: how much of the dream you hear while you play (0 = only you, 100 % = only the dream).");
    weird.getSlider().setTooltip ("WEIRD: 0 = the dream mostly follows what you really played; higher = stranger jumps, grains backwards and an octave away.");
    drift.getSlider().setTooltip ("DRIFT: a slow, tired-tape wobble of the dream's pitch.");
    haze.getSlider().setTooltip ("HAZE: a soft top and a cloud of reverb on the dream - more like a memory.");
    output.getSlider().setTooltip ("OUTPUT: the final level.");
    grain.getCombo().setTooltip ("GRAIN: how big the pieces of memory are. Short = glitchy and busy, long = whole phrases.");
    memory.getCombo().setTooltip ("MEMORY: how far back it remembers.");
    freeze.setTooltip ("FREEZE: stop learning - it dreams only of what it already remembers. Play something new on top.");
    sleep.setTooltip ("SLEEP: when you stop playing for a moment, the cat falls asleep and the dream fills the silence.");

    setSize (designW, designH);
    startTimerHz (30);
}

DreamCatEditor::~DreamCatEditor() { stopTimer(); }

void DreamCatEditor::paint (Graphics& g)
{
    g.fillAll (night);
    g.setColour (star);
    g.setFont (cat::displayFont (28.0f));
    g.drawText ("DREAM-CAT", 30, 22, 300, 36, Justification::centredLeft);
    g.setColour (dim);
    g.setFont (cat::catFont (12.0f));
    g.drawText ("it listens, remembers, and dreams", 32, 56, 360, 18, Justification::centredLeft);
}

void DreamCatEditor::resized()
{
    presetBar.setBounds (getWidth() - 330, 24, 300, 34);
    view.setBounds (30, 86, 600, 490);
    auto r = Rectangle<int> (660, 96, 310, 480);
    for (auto* s : { &dream, &weird })
    {
        s->setBounds (r.removeFromTop (44));
        r.removeFromTop (12);
    }
    grain.setBounds (r.removeFromTop (30)); r.removeFromTop (10);
    memory.setBounds (r.removeFromTop (30)); r.removeFromTop (18);
    for (auto* s : { &drift, &haze })
    {
        s->setBounds (r.removeFromTop (44));
        r.removeFromTop (12);
    }
    auto row = r.removeFromTop (30);
    freeze.setBounds (row.removeFromLeft (150).reduced (2, 0));
    sleep.setBounds (row.removeFromLeft (150).reduced (2, 0));
    r.removeFromTop (20);
    output.setBounds (r.removeFromTop (44));
}

void DreamCatEditor::timerCallback()
{
    const auto now = Time::getMillisecondCounter();
    const float dt = lastTick == 0 ? 1.0f / 30.0f : jlimit (0.005f, 0.1f, (float) (now - lastTick) / 1000.0f);
    lastTick = now;
    view.tick (dt);
}
