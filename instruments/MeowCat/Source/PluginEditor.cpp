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
    // minimal: a cat drawn in one thin line - ears, two eyes, a mouth that opens with the vowel
    const auto b = getLocalBounds().toFloat();
    const auto c = b.getCentre().translated (0, 10.0f);
    const float R = jmin (b.getWidth(), b.getHeight()) * 0.3f;
    const int call = processor.engine.lastCall.load();
    const bool purring = call == meow::Purr && level > 0.02f, hissing = call == meow::Hiss && level > 0.02f;
    const auto line = cream.withAlpha (0.85f);
    const PathStrokeType stroke (1.6f, PathStrokeType::curved, PathStrokeType::rounded);

    Graphics::ScopedSaveState ss (g);
    g.addTransform (AffineTransform::rotation (tilt * 0.015f, c.x, c.y + R));
    // the head and ears in one line (the ears fold back when it hisses)
    const float ear = hissing ? 0.55f : 1.0f;
    Path head;
    head.startNewSubPath (c.x - R * 0.92f, c.y - R * 0.2f);
    head.lineTo (c.x - R * 0.78f, c.y - R * (0.2f + 0.95f * ear));
    head.lineTo (c.x - R * 0.32f, c.y - R * 0.72f);
    head.quadraticTo (c.x, c.y - R * 0.82f, c.x + R * 0.32f, c.y - R * 0.72f);
    head.lineTo (c.x + R * 0.78f, c.y - R * (0.2f + 0.95f * ear));
    head.lineTo (c.x + R * 0.92f, c.y - R * 0.2f);
    head.cubicTo (c.x + R * 1.05f, c.y + R * 0.75f, c.x - R * 1.05f, c.y + R * 0.75f, c.x - R * 0.92f, c.y - R * 0.2f);
    g.setColour (line); g.strokePath (head, stroke);
    // eyes: dots, happy arcs when it purrs, a short line when it blinks
    for (int sgn : { -1, 1 })
    {
        const Point<float> e (c.x + sgn * R * 0.38f, c.y - R * 0.12f);
        if (purring) { Path a; a.addCentredArc (e.x, e.y + 4.0f, 9.0f, 7.0f, 0.0f, -1.2f, 1.2f, true); g.strokePath (a, stroke); }
        else if (blink > 0.5f) g.drawLine (e.x - 8.0f, e.y, e.x + 8.0f, e.y, 1.6f);
        else { g.setColour (fur); g.fillEllipse (Rectangle<float> (hissing ? 5.0f : 8.0f + 4.0f * level, 8.0f + 4.0f * level).withCentre (e)); g.setColour (line); }
    }
    // the mouth: a line when quiet, an open oval when it sings (wide on "a", small and round on "u")
    const Point<float> m (c.x, c.y + R * 0.32f);
    if (mouth > 0.03f) { g.setColour (fur); g.drawEllipse (Rectangle<float> (R * (0.14f + 0.12f * mouth), R * (0.04f + 0.3f * mouth)).withCentre (m), 1.8f); }
    else { Path w; w.startNewSubPath (m.x - 10.0f, m.y - 2.0f); w.quadraticTo (m.x - 5.0f, m.y + 4.0f, m.x, m.y - 1.0f); w.quadraticTo (m.x + 5.0f, m.y + 4.0f, m.x + 10.0f, m.y - 2.0f); g.strokePath (w, stroke); }
    // whiskers
    g.setColour (line.withAlpha (0.4f));
    for (int sgn : { -1, 1 }) for (int i = 0; i < 2; ++i)
        g.drawLine (c.x + sgn * R * 0.3f, c.y + R * (0.22f + 0.08f * (float) i), c.x + sgn * R * 1.05f, c.y + R * (0.12f + 0.16f * (float) i), 1.0f);
    // the sound: one thin ring that grows out of it while it sings
    const float ph = std::fmod (time * 0.8f, 1.0f);
    g.setColour (fur.withAlpha (0.5f * level * (1.0f - ph)));
    g.drawEllipse (Rectangle<float> (R * (2.4f + ph), R * (2.0f + ph)).withCentre (c), 1.0f);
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
        t.s->setColours (cream.withAlpha (0.25f), fur);
        t.s->getSlider().setTooltip (t.tip);
        addAndMakeVisible (*t.s);
    }
    keys.setLowestVisibleKey (48);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, fur.withAlpha (0.75f));
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, fur.withAlpha (0.25f));
    keys.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xff1c1c20));
    keys.setColour (MidiKeyboardComponent::upDownButtonBackgroundColourId, Colour (0xff1a1a20));
    keys.setColour (MidiKeyboardComponent::upDownButtonArrowColourId, Colour (0xff8a8a94));
    keys.setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff3a3a40));
    keys.setColour (MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff111113));
    addAndMakeVisible (keys);
    setSize (designW, designH);
    startTimerHz (30);
}

MeowCatEditor::~MeowCatEditor() { stopTimer(); }

void MeowCatEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xff111113));
    g.setColour (cream.withAlpha (0.85f)); g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 18.0f, Font::plain));
    g.drawText ("meow-cat", 36, 24, 300, 24, Justification::centredLeft);
    g.setColour (fur); g.fillEllipse (36.0f, 54.0f, 6.0f, 6.0f);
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
