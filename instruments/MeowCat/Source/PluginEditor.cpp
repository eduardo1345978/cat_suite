#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 900, designH = 620;
// a warm evening on a windowsill: plum night, a ginger cat, cream and pink
const Colour sky (0xff2a1838), skyLow (0xff120a1a), fur (0xffff9a3c), furDark (0xffd96a1c), stripe (0xffc4560f),
             cream (0xfffff1dc), pink (0xffff8fa8), eye (0xff9be36a), ink (0xff1b0f14), dim (0xffb79fc2);
}

//==============================================================================
CatFace::CatFace (MeowCatProcessor& p) : processor (p)
{
    setTooltip ("Click the cat to pet it: it answers in the CALL you chose.");
}

void CatFace::tick()
{
    const float dtt = 1.0f / 30.0f;
    time += dtt;
    level += (jmin (1.0f, processor.engine.level.load() * 2.5f) - level) * 0.35f;
    const float targetMouth = level > 0.02f ? (0.25f + 0.75f * processor.engine.mouth.load()) * jmin (1.0f, level * 3.0f) : 0.0f;
    mouth += (targetMouth - mouth) * 0.4f;
    tilt += (jlimit (-8.0f, 8.0f, processor.engine.pitchBend.load()) * (level > 0.02f ? 1.0f : 0.0f) - tilt) * 0.15f;
    nextBlink -= dtt;
    if (nextBlink <= 0) { blink = 1.0f; nextBlink = 2.0f + Random::getSystemRandom().nextFloat() * 4.0f; }
    blink = jmax (0.0f, blink - dtt * 7.0f);
    repaint();
}

void CatFace::mouseDown (const MouseEvent&)
{
    petNote = 60 + Random::getSystemRandom().nextInt (8);
    processor.keyboard.noteOn (1, petNote, 0.8f);
}
void CatFace::mouseUp (const MouseEvent&) { if (petNote >= 0) processor.keyboard.noteOff (1, petNote, 0.0f); petNote = -1; }

void CatFace::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre().translated (0, 18.0f);
    const float R = jmin (b.getWidth(), b.getHeight()) * 0.36f;
    const int call = processor.engine.lastCall.load();
    const bool purring = call == meow::Purr && level > 0.02f, hissing = call == meow::Hiss && level > 0.02f;

    // sound rings coming out of the mouth
    for (int i = 0; i < 3; ++i)
    {
        const float ph = std::fmod (time * 0.9f + (float) i / 3.0f, 1.0f);
        g.setColour (cream.withAlpha (0.25f * level * (1.0f - ph)));
        const float rr = R * (1.05f + ph * 0.9f);
        g.drawEllipse (c.x - rr, c.y - rr * 0.8f, rr * 2, rr * 1.6f, 2.0f);
    }

    Graphics::ScopedSaveState ss (g);
    g.addTransform (AffineTransform::rotation (tilt * 0.018f, c.x, c.y + R));   // the head tilts with the melody

    // ears (they flatten when it hisses)
    const float earUp = hissing ? 0.45f : 1.0f;
    for (int sgn : { -1, 1 })
    {
        Path ear;
        ear.addTriangle (c.x + sgn * R * 0.85f, c.y - R * 0.35f,
                         c.x + sgn * R * 0.72f, c.y - R * (0.35f + 0.85f * earUp),
                         c.x + sgn * R * 0.2f, c.y - R * 0.8f);
        g.setColour (fur); g.fillPath (ear);
        Path inner;
        inner.addTriangle (c.x + sgn * R * 0.72f, c.y - R * 0.45f, c.x + sgn * R * 0.68f, c.y - R * (0.4f + 0.62f * earUp), c.x + sgn * R * 0.35f, c.y - R * 0.75f);
        g.setColour (pink.withAlpha (0.8f)); g.fillPath (inner);
    }
    // head
    g.setColour (fur); g.fillEllipse (c.x - R, c.y - R * 0.85f, R * 2, R * 1.75f);
    // tabby stripes on the forehead
    g.setColour (stripe.withAlpha (0.7f));
    for (int i = -1; i <= 1; ++i)
        g.fillRoundedRectangle (c.x + (float) i * R * 0.18f - R * 0.04f, c.y - R * 0.82f, R * 0.08f, R * (i == 0 ? 0.36f : 0.26f), R * 0.04f);
    // cheeks
    g.setColour (cream); g.fillEllipse (c.x - R * 0.62f, c.y + R * 0.05f, R * 1.24f, R * 0.72f);

    // eyes: open, blinking, or happy slits when it purrs
    for (int sgn : { -1, 1 })
    {
        const auto ec = Point<float> (c.x + sgn * R * 0.42f, c.y - R * 0.18f);
        const float er = R * 0.19f;
        if (purring || blink > 0.5f)
        {
            Path lid; lid.startNewSubPath (ec.x - er, ec.y); lid.quadraticTo (ec.x, ec.y + (purring ? -er * 0.7f : er * 0.2f), ec.x + er, ec.y);
            g.setColour (ink); g.strokePath (lid, PathStrokeType (R * 0.045f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        else
        {
            g.setColour (eye); g.fillEllipse (ec.x - er, ec.y - er, er * 2, er * 2);
            const float pw = er * (hissing ? 0.18f : 0.35f + 0.4f * level);          // pupils open wide when it sings
            g.setColour (ink); g.fillEllipse (ec.x - pw, ec.y - er * 0.85f, pw * 2, er * 1.7f);
            g.setColour (Colours::white.withAlpha (0.85f)); g.fillEllipse (ec.x + er * 0.25f, ec.y - er * 0.55f, er * 0.35f, er * 0.35f);
        }
    }
    // nose
    Path nose; nose.addTriangle (c.x - R * 0.09f, c.y + R * 0.12f, c.x + R * 0.09f, c.y + R * 0.12f, c.x, c.y + R * 0.23f);
    g.setColour (pink); g.fillPath (nose);
    // mouth: opens with the vowel (i: a slit, a: wide open, u: a small round o)
    const float open = jlimit (0.0f, 1.0f, mouth);
    const auto mc = Point<float> (c.x, c.y + R * 0.38f);
    if (open > 0.03f)
    {
        const float mw = R * (0.16f + 0.12f * open), mh = R * (0.05f + 0.33f * open);
        g.setColour (ink); g.fillEllipse (mc.x - mw, mc.y - mh * 0.3f, mw * 2, mh);
        g.setColour (pink.darker (0.2f)); g.fillEllipse (mc.x - mw * 0.55f, mc.y + mh * 0.25f, mw * 1.1f, mh * 0.42f);   // the tongue
        if (hissing) { g.setColour (cream); g.fillRect (mc.x - mw * 0.7f, mc.y - mh * 0.3f, mw * 0.25f, mh * 0.35f); g.fillRect (mc.x + mw * 0.45f, mc.y - mh * 0.3f, mw * 0.25f, mh * 0.35f); }
    }
    else
    {
        Path m; m.startNewSubPath (mc.x - R * 0.2f, mc.y - R * 0.02f);
        m.quadraticTo (mc.x - R * 0.1f, mc.y + R * 0.08f, mc.x, mc.y - R * 0.05f);
        m.quadraticTo (mc.x + R * 0.1f, mc.y + R * 0.08f, mc.x + R * 0.2f, mc.y - R * 0.02f);
        g.setColour (ink); g.strokePath (m, PathStrokeType (R * 0.03f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    // whiskers (they tremble when it purrs)
    const float tremble = purring ? std::sin (time * 60.0f) * R * 0.01f : 0.0f;
    g.setColour (cream.withAlpha (0.9f));
    for (int sgn : { -1, 1 })
        for (int i = 0; i < 3; ++i)
            g.drawLine (c.x + sgn * R * 0.35f, c.y + R * (0.2f + 0.07f * (float) i) + tremble,
                        c.x + sgn * R * 1.15f, c.y + R * (0.05f + 0.15f * (float) i) - tremble, 1.6f);

    if (purring)   // little zzz-like purr marks
    {
        g.setColour (cream.withAlpha (0.7f)); g.setFont (cat::catFont (16.0f));
        g.drawText ("prrr", Rectangle<float> (c.x + R * 0.9f, c.y - R * 0.9f, 80, 24), Justification::left);
    }
}

//==============================================================================
MeowCatEditor::MeowCatEditor (MeowCatProcessor& p) : processor (p)
{
    addAndMakeVisible (presetBar);
    addAndMakeVisible (face);
    addAndMakeVisible (call);
    call.getCombo().setTooltip ("CALL: what the cat says - Meow (mi-a-u), Mew (short and high), Mrrp (the rolled hello), Yowl (the long night song), Purr (while you hold), Hiss, Chirp (the 'brrp' at birds), Chatter (ek-ek-ek at the window, while you hold), or Random. Pitch wheel bends, mod wheel trembles");
    struct T { cat::LineSlider* s; const char* tip; };
    const T ts[] = {
        { &size, "SIZE: from a tiny kitten (a small mouth: high and squeaky) to a lion (a big, low, growly mouth)" },
        { &drama, "DRAMA: how far the voice rises and falls inside each call (0 = a robot)" },
        { &breath, "BREATH: air in the voice" },
        { &choir, "CATS: 1 to 4 cats per key, each a bit different, a bit late and out of tune - a choir of cats" },
        { &length, "LENGTH: shorter or longer calls" },
        { &room, "ROOM: from a small kitchen to a big hall" },
        { &output, "OUTPUT: the level that comes out" },
    };
    for (auto& t : ts)
    {
        t.s->setColours (furDark, fur);
        t.s->getSlider().setTooltip (t.tip);
        addAndMakeVisible (*t.s);
    }
    keys.setLowestVisibleKey (48);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, fur.withAlpha (0.75f));
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, fur.withAlpha (0.25f));
    addAndMakeVisible (keys);
    setSize (designW, designH);
    startTimerHz (30);
}

MeowCatEditor::~MeowCatEditor() { stopTimer(); }

void MeowCatEditor::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (ColourGradient (sky, b.getCentreX(), 0.0f, skyLow, b.getCentreX(), b.getBottom(), false));
    g.fillAll();
    // a moon in the window
    g.setColour (cream.withAlpha (0.08f)); g.fillEllipse (720, 90, 120, 120);
    g.setColour (cream.withAlpha (0.18f)); g.fillEllipse (745, 115, 70, 70);
    g.setColour (fur);
    g.setFont (cat::displayFont (28.0f));
    g.drawText ("MEOW-CAT", 36, 20, 300, 36, Justification::centredLeft);
    g.setColour (dim);
    g.setFont (cat::catFont (11.0f));
    g.drawText ("every key is a cat  -  play a melody, or click the cat to pet it", 38, 54, 520, 16, Justification::centredLeft);
}

void MeowCatEditor::resized()
{
    presetBar.setBounds (getWidth() - 360, 24, 320, 34);
    face.setBounds (0, 70, getWidth(), 330);
    call.setBounds (40, 404, 220, 28);
    const int w = 112, gap = 10, y = 404;
    int x = 280;
    for (auto* s : { &size, &drama, &breath, &choir }) { s->setBounds (x, y, w, 40); x += w + gap; }
    x = 40;
    for (auto* s : { &length, &room, &output }) { s->setBounds (x, y + 46, w, 40); x += w + gap; }
    keys.setBounds (40, 500, getWidth() - 80, 100);
}

void MeowCatEditor::timerCallback() { face.tick(); }
