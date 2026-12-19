#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 900, designH = 620;
const Colour patina (0xff3f5a52), patinaDark (0xff22332e), rustC (0xffb8572a), rustLight (0xffd9874f), brass (0xffc9a45a),
             cream (0xffefe3c8), ink (0xff1b1712), lamp (0xffffd27a);

void drawGear (Graphics& g, Point<float> c, float r, int teeth, float angle, Colour col)
{
    Path p;
    for (int i = 0; i < teeth * 2; ++i)
    {
        const float a0 = angle + MathConstants<float>::twoPi * (float) i / (float) (teeth * 2);
        const float a1 = angle + MathConstants<float>::twoPi * (float) (i + 1) / (float) (teeth * 2);
        const float rr = i % 2 == 0 ? r : r * 0.82f;
        if (i == 0) p.startNewSubPath (c.getPointOnCircumference (rr, a0));
        p.lineTo (c.getPointOnCircumference (rr, a0)); p.lineTo (c.getPointOnCircumference (rr, a1));
    }
    p.closeSubPath();
    g.setColour (col); g.fillPath (p);
    g.setColour (col.darker (0.4f)); g.strokePath (p, PathStrokeType (1.5f));
    g.setColour (patinaDark); g.fillEllipse (Rectangle<float> (r * 0.5f, r * 0.5f).withCentre (c));
    for (int k = 0; k < 4; ++k)   // spokes
    {
        const float a = angle + MathConstants<float>::halfPi * (float) k;
        g.setColour (col.darker (0.25f));
        g.drawLine (Line<float> (c.getPointOnCircumference (r * 0.25f, a), c.getPointOnCircumference (r * 0.72f, a)), 3.0f);
    }
}
}

Workshop::Workshop (RustCatProcessor& p) : processor (p)
{
    setTooltip ("Click the tin cat and it plays you a little tune.");
}

void Workshop::tick()
{
    time += 1.0f / 30.0f;
    level += (jmin (1.0f, processor.engine.level.load() * 3.0f) - level) * 0.3f;
    wob += (processor.engine.wobble.load() * 40.0f - wob) * 0.2f;
    if (level > 0.15f) blink = 1.0f; else blink *= 0.85f;
    repaint();
}

void Workshop::mouseDown (const MouseEvent&) { phraseStep = 0; startTimer (260); timerCallback(); }

void Workshop::timerCallback()
{
    static const int phrase[] { 69, 72, 76, 74, 72, 71, 69, -1 };   // a little waltz-like tune in A minor
    if (lastNote >= 0) processor.keyboard.noteOff (1, lastNote, 0.0f);
    if (phraseStep < 0 || phrase[phraseStep] < 0) { stopTimer(); lastNote = -1; phraseStep = -1; return; }
    lastNote = phrase[phraseStep++];
    processor.keyboard.noteOn (1, lastNote, 0.7f);
}

void Workshop::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    // patina sheet metal with rivets and rust stains
    g.setGradientFill (ColourGradient (patina, 0, 0, patinaDark, 0, b.getHeight(), false)); g.fillRect (b);
    Random r (7);
    for (int i = 0; i < 14; ++i)
    {
        g.setColour (rustC.withAlpha (0.12f + 0.12f * r.nextFloat()));
        const float x = r.nextFloat() * b.getWidth(), y = r.nextFloat() * b.getHeight(), w = 30 + 90 * r.nextFloat();
        g.fillEllipse (x, y, w, w * (0.3f + 0.5f * r.nextFloat()));
    }
    g.setColour (Colours::black.withAlpha (0.25f));
    for (float y : { 14.0f, b.getHeight() - 14.0f })
        for (float x = 18.0f; x < b.getWidth(); x += 60.0f)
        {
            g.fillEllipse (x - 4, y - 4, 8, 8);
            g.setColour (cream.withAlpha (0.25f)); g.fillEllipse (x - 2.5f, y - 3, 3, 3); g.setColour (Colours::black.withAlpha (0.25f));
        }
    // gears: they turn while it plays (and creep when it does not)
    const float a = processor.engine.gear.load() * MathConstants<float>::twoPi;
    drawGear (g, { 120.0f, 150.0f }, 70.0f, 14, a, brass);
    drawGear (g, { 215.0f, 92.0f }, 42.0f, 9, -a * 14.0f / 9.0f + 0.2f, rustLight);
    drawGear (g, { 230.0f, 215.0f }, 36.0f, 8, -a * 14.0f / 8.0f, brass.darker (0.2f));

    // the tin robot cat
    const float cx = b.getCentreX() + 40.0f, cy = b.getCentreY() + 10.0f;
    const float bob = level * 4.0f * std::sin (time * 9.0f);
    g.setColour (Colour (0xff9aa3a0)); g.fillRoundedRectangle (cx - 60, cy, 120, 90, 14);              // body
    g.setColour (Colour (0xff7b8481));
    for (int i = 0; i < 3; ++i) g.fillRoundedRectangle (cx - 40 + 30 * (float) i, cy + 50, 18, 26, 4);  // a little grille
    const float hy = cy - 66 + bob;
    Path head; head.addRoundedRectangle (cx - 54, hy, 108, 72, 20);
    head.addTriangle (cx - 50, hy + 14, cx - 40, hy - 26, cx - 14, hy + 4);
    head.addTriangle (cx + 50, hy + 14, cx + 40, hy - 26, cx + 14, hy + 4);
    g.setColour (Colour (0xffb7bfbb)); g.fillPath (head);
    g.setColour (Colours::black.withAlpha (0.3f)); g.strokePath (head, PathStrokeType (2.0f));
    // rivets on the head
    g.setColour (Colour (0xff7b8481)); for (float rx : { -42.0f, 42.0f }) g.fillEllipse (cx + rx - 3, hy + 56, 6, 6);
    // eyes: two little lamps
    for (int sgn : { -1, 1 })
    {
        g.setColour (ink); g.fillEllipse (cx + sgn * 22.0f - 12, hy + 22, 24, 24);
        g.setColour (lamp.withAlpha (0.35f + 0.65f * blink)); g.fillEllipse (cx + sgn * 22.0f - 7, hy + 27, 14, 14);
    }
    // antenna with a light that blinks to the music
    g.setColour (Colour (0xff7b8481)); g.drawLine (cx, hy, cx + 6 * std::sin (time * 2.0f), hy - 34, 3.0f);
    g.setColour (rustC.brighter (blink)); g.fillEllipse (cx + 6 * std::sin (time * 2.0f) - 7, hy - 46, 14, 14);
    // whiskers made of wire
    g.setColour (ink.withAlpha (0.6f));
    for (int sgn : { -1, 1 }) for (int i = 0; i < 2; ++i) g.drawLine (cx + sgn * 30.0f, hy + 52 + 6 * (float) i, cx + sgn * 76.0f, hy + 46 + 12 * (float) i, 1.5f);

    // the wobble gauge
    const Point<float> gc (b.getRight() - 120.0f, 150.0f);
    g.setColour (cream); g.fillEllipse (Rectangle<float> (130, 130).withCentre (gc));
    g.setColour (brass); g.drawEllipse (Rectangle<float> (130, 130).withCentre (gc), 6.0f);
    g.setColour (ink.withAlpha (0.6f));
    for (int i = -4; i <= 4; ++i)
    {
        const float an = -MathConstants<float>::pi * 0.5f + (float) i * 0.22f;   // ticks across the top
        g.drawLine (Line<float> (gc.getPointOnCircumference (52, an + MathConstants<float>::halfPi), gc.getPointOnCircumference (60, an + MathConstants<float>::halfPi)), 1.5f);
    }
    g.setFont (cat::catFont (11.0f)); g.drawText ("WOBBLE", Rectangle<float> (gc.x - 40, gc.y + 18, 80, 14), Justification::centred);
    const float needle = jlimit (-1.0f, 1.0f, wob) * 0.9f;
    g.setColour (rustC); g.drawLine (Line<float> (gc, gc.getPointOnCircumference (52.0f, needle)), 3.0f);
    g.setColour (ink); g.fillEllipse (Rectangle<float> (10, 10).withCentre (gc));
}

//==============================================================================
RustCatEditor::RustCatEditor (RustCatProcessor& p) : processor (p)
{
    addAndMakeVisible (presetBar);
    addAndMakeVisible (shop);
    addAndMakeVisible (sound);
    sound.getCombo().setTooltip ("SOUND: Clarinet (reedy, hollow, breathy), Music Box (a steel comb), Pump Organ (two wheezing reeds), Tin Bells, Toy Piano");
    struct T { cat::LineSlider* s; const char* tip; };
    const T ts[] = {
        { &tone, "TONE: soft and dark .. bright and buzzy" },
        { &rust, "RUST: the old mechanism wobbles - slow wow and fast flutter of the pitch" },
        { &creak, "CREAK: every key clacks, something creaks now and then, a gear ticks while it plays" },
        { &lofi, "LO-FI: fewer bits and a lower sample rate - an old sampler, a cheap speaker" },
        { &air, "AIR: tape hiss and the hum of the room while it plays" },
        { &room, "ROOM: a small tin room .. a big old hall" },
        { &output, "OUTPUT: the level" },
    };
    for (auto& t : ts) { t.s->setColours (rustC, rustLight); t.s->getSlider().setTooltip (t.tip); addAndMakeVisible (*t.s); }
    keys.setLowestVisibleKey (48);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, rustLight.withAlpha (0.75f));
    addAndMakeVisible (keys);
    setSize (designW, designH);
    startTimerHz (30);
}

RustCatEditor::~RustCatEditor() { stopTimer(); }

void RustCatEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xff171310));
    g.setColour (rustLight); g.setFont (cat::displayFont (28.0f));
    g.drawText ("RUST-CAT", 36, 16, 300, 36, Justification::centredLeft);
    g.setColour (cream.withAlpha (0.55f)); g.setFont (cat::catFont (11.0f));
    g.drawText ("little old machines that play music", 38, 48, 520, 16, Justification::centredLeft);
}

void RustCatEditor::resized()
{
    presetBar.setBounds (getWidth() - 360, 20, 320, 34);
    shop.setBounds (20, 70, getWidth() - 40, 300);
    sound.setBounds (40, 384, 170, 28);
    int x = 230;
    for (auto* s : { &tone, &rust, &creak, &lofi }) { s->setBounds (x, 380, 150, 40); x += 160; }
    x = 230;
    for (auto* s : { &air, &room, &output }) { s->setBounds (x, 430, 150, 40); x += 160; }
    keys.setBounds (40, 490, getWidth() - 80, 110);
}
