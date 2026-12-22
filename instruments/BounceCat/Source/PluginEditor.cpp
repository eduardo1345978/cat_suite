#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 900, designH = 620;
const Colour bgTop (0xff10131c), bgLow (0xff06070b), floorC (0xff2a3040), ink (0xffe9edf5), dim (0xff7d869c), accent (0xff5ee3c1);
Colour noteColour (int note) { return Colour::fromHSV ((float) ((note * 7) % 12) / 12.0f, 0.55f, 1.0f, 1.0f); }   // the circle of fifths as colours
constexpr int lowNote = 36, highNote = 96;
}

BounceView::BounceView (BounceCatProcessor& p) : processor (p)
{
    setTooltip ("Click (and hold) anywhere to drop a ball there - left is low, right is high. Or play the keys.");
}

float BounceView::xForNote (int note) const
{
    return 30.0f + (getWidth() - 60.0f) * (float) (jlimit (lowNote, highNote, note) - lowNote) / (float) (highNote - lowNote);
}

void BounceView::tick()
{
    time += 1.0f / 60.0f;
    float target = 0; int n = 0;
    for (int i = 0; i < bounce::maxBalls; ++i)
    {
        const float f = processor.engine.flash[(size_t) i].load();
        if (f > 0.0f && f != lastFlash[(size_t) i]) ring[(size_t) i] = f;                 // a new hit
        lastFlash[(size_t) i] = f;
        ring[(size_t) i] *= 0.9f;
        if (processor.engine.ballOn[(size_t) i].load()) { target += xForNote (processor.engine.ballNote[(size_t) i].load()); ++n; }
    }
    if (n > 0) catLook += ((target / (float) n) - catLook) * 0.08f;
    repaint();
}

void BounceView::mouseDown (const MouseEvent& e)
{
    clickNote = lowNote + roundToInt ((float) (highNote - lowNote) * jlimit (0.0f, 1.0f, (e.position.x - 30.0f) / (getWidth() - 60.0f)));
    processor.keyboard.noteOn (1, clickNote, jlimit (0.2f, 1.0f, 1.0f - e.position.y / (float) getHeight() + 0.2f));   // higher click = higher drop
}
void BounceView::mouseUp (const MouseEvent&) { if (clickNote >= 0) processor.keyboard.noteOff (1, clickNote, 0.0f); clickNote = -1; }

void BounceView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float floorY = b.getBottom() - 34.0f, top = 20.0f, span = floorY - top - 14.0f;
    // the floor, with a tick for every C
    g.setColour (floorC); g.fillRect (0.0f, floorY, b.getWidth(), 3.0f);
    g.setFont (cat::catFont (10.0f));
    for (int nn = lowNote; nn <= highNote; nn += 12)
    {
        g.setColour (dim.withAlpha (0.5f)); g.fillRect (xForNote (nn) - 0.5f, floorY + 4.0f, 1.0f, 6.0f);
        g.drawText ("C" + String (nn / 12 - 2), Rectangle<float> (xForNote (nn) - 15.0f, floorY + 10.0f, 30.0f, 14.0f), Justification::centred);
    }
    for (int i = 0; i < bounce::maxBalls; ++i)
    {
        const int note = processor.engine.ballNote[(size_t) i].load();
        const float x = xForNote (note), rr = ring[(size_t) i];
        const auto c = noteColour (note);
        if (rr > 0.02f)   // the splash where it hit
        {
            g.setColour (c.withAlpha (rr * 0.8f));
            const float w = 14.0f + (1.0f - rr) * 50.0f;
            g.drawEllipse (x - w, floorY - 4.0f, w * 2.0f, 8.0f, 2.0f);
        }
        if (! processor.engine.ballOn[(size_t) i].load()) continue;
        const float h = jlimit (0.0f, 1.2f, processor.engine.height[(size_t) i].load());
        const float y = floorY - 9.0f - h * span;
        // squash a little near the floor, like a real ball
        const float squash = h < 0.03f ? 1.35f : 1.0f;
        g.setColour (Colours::black.withAlpha (0.35f * (1.0f - h)));
        g.fillEllipse (x - 9.0f * (1.0f - 0.4f * h), floorY - 2.0f, 18.0f * (1.0f - 0.4f * h), 4.0f);   // its shadow
        g.setGradientFill (ColourGradient (c.brighter (0.6f), x - 3, y - 4, c.darker (0.4f), x + 6, y + 8, true));
        g.fillEllipse (x - 9.0f * squash, y - 9.0f / squash + (squash > 1 ? 3.0f : 0.0f), 18.0f * squash, 18.0f / squash);
    }
    // the cat, sitting on the right, watching the balls
    {
        const float cx = b.getRight() - 46.0f, cy = floorY - 34.0f;
        Path body; body.addEllipse (cx - 22, cy - 2, 44, 36);
        Path head; head.addEllipse (cx - 17, cy - 30, 34, 30);
        head.addTriangle (cx - 16, cy - 20, cx - 12, cy - 40, cx - 3, cy - 28);
        head.addTriangle (cx + 16, cy - 20, cx + 12, cy - 40, cx + 3, cy - 28);
        g.setColour (Colour (0xff2b2f3d)); g.fillPath (body); g.fillPath (head);
        Path tail; tail.startNewSubPath (cx + 18, cy + 28); tail.quadraticTo (cx + 40, cy + 20 + 8.0f * std::sin (time * 2.0f), cx + 34, cy - 4);
        g.strokePath (tail, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
        const float look = jlimit (-3.0f, 3.0f, (catLook - cx) / 120.0f);
        for (int sgn : { -1, 1 })
        {
            g.setColour (accent); g.fillEllipse (cx + sgn * 7.0f - 4.0f, cy - 19.0f, 8.0f, 8.0f);
            g.setColour (Colours::black); g.fillEllipse (cx + sgn * 7.0f - 1.5f + look, cy - 18.0f, 3.0f, 6.0f);
        }
    }
}

//==============================================================================
BounceCatEditor::BounceCatEditor (BounceCatProcessor& p) : processor (p)
{
    addAndMakeVisible (presetBar);
    addAndMakeVisible (view);
    addAndMakeVisible (material); addAndMakeVisible (scale); addAndMakeVisible (repeat);
    material.getCombo().setTooltip ("MATERIAL: what the ball hits - a wooden bar, glass, a bell, a string, a kalimba tine, a metal plate");
    scale.getCombo().setTooltip ("SCALE: the notes CLIMB walks along");
    repeat.setTooltip ("REPEAT: while you hold the key, a new ball drops when the old one stops bouncing");
    struct T { cat::LineSlider* s; const char* tip; };
    const T ts[] = {
        { &fall, "FALL: how long the first fall takes - short = a fast trrrr, long = slow, floating bounces" },
        { &bounce, "BOUNCE: how much speed the ball keeps after each hit - more = more bounces, a longer roll" },
        { &climb, "CLIMB: every bounce moves this many notes up (or down) the scale - one key plays a melody" },
        { &tone, "TONE: dark and soft .. bright and hard (hard hits are always a bit brighter)" },
        { &ring, "RING: how long each hit rings" },
        { &room, "ROOM: how big the room is" },
        { &output, "OUTPUT: the level" },
    };
    for (auto& t : ts) { t.s->setColours (accent.darker (0.3f), accent); t.s->getSlider().setTooltip (t.tip); addAndMakeVisible (*t.s); }
    keys.setLowestVisibleKey (36);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, accent.withAlpha (0.7f));
    keys.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xff1c1c20));
    keys.setColour (MidiKeyboardComponent::upDownButtonBackgroundColourId, Colour (0xff1a1a20));
    keys.setColour (MidiKeyboardComponent::upDownButtonArrowColourId, Colour (0xff8a8a94));
    keys.setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff3a3a40));
    keys.setColour (MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff111113));
    addAndMakeVisible (keys);
    setSize (designW, designH);
    startTimerHz (60);
}

BounceCatEditor::~BounceCatEditor() { stopTimer(); }

void BounceCatEditor::paint (Graphics& g)
{
    g.setGradientFill (ColourGradient (bgTop, 0, 0, bgLow, 0, (float) getHeight(), false));
    g.fillAll();
    g.setColour (accent); g.setFont (cat::displayFont (28.0f));
    g.drawText ("BOUNCE-CAT", 36, 20, 300, 36, Justification::centredLeft);
    g.setColour (dim); g.setFont (cat::catFont (11.0f));
    g.drawText ("every key drops a ball  -  every bounce is a note", 38, 54, 520, 16, Justification::centredLeft);
}

void BounceCatEditor::resized()
{
    presetBar.setBounds (getWidth() - 360, 24, 320, 34);
    view.setBounds (0, 74, getWidth(), 300);
    material.setBounds (40, 384, 170, 28); scale.setBounds (40, 418, 170, 28); repeat.setBounds (40, 452, 170, 28);
    int x = 230;
    for (auto* s : { &fall, &bounce, &climb, &tone }) { s->setBounds (x, 384, 150, 40); x += 160; }
    x = 230;
    for (auto* s : { &ring, &room, &output }) { s->setBounds (x, 436, 150, 40); x += 160; }
    keys.setBounds (40, 500, getWidth() - 80, 100);
}
