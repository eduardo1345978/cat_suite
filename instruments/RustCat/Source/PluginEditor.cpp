#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 900, designH = 620;
const Colour patina (0xff3f5a52), patinaDark (0xff22332e), rustC (0xffb8572a), rustLight (0xffd9874f), brass (0xffc9a45a),
             cream (0xffefe3c8), ink (0xff1b1712), lamp (0xffffd27a);
}

Workshop::Workshop (RustCatProcessor& p) : processor (p)
{
    setTooltip ("Click the gear and the machine plays you a little tune.");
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
    // minimal: one gear drawn in a thin line, turning while it plays, and a line that wobbles with the machine
    const auto b = getLocalBounds().toFloat();
    const Point<float> c (b.getCentreX(), b.getCentreY() - 20.0f);
    const float a = processor.engine.gear.load() * MathConstants<float>::twoPi, r = 80.0f;
    Path p;
    const int teeth = 12;
    for (int i = 0; i < teeth * 2; ++i)
    {
        const float a0 = a + MathConstants<float>::twoPi * (float) i / (float) (teeth * 2), a1 = a + MathConstants<float>::twoPi * (float) (i + 1) / (float) (teeth * 2);
        const float rr = i % 2 == 0 ? r : r * 0.86f;
        if (i == 0) p.startNewSubPath (c.getPointOnCircumference (rr, a0));
        p.lineTo (c.getPointOnCircumference (rr, a0)); p.lineTo (c.getPointOnCircumference (rr, a1));
    }
    p.closeSubPath();
    g.setColour (rustLight.withAlpha (0.35f + 0.65f * level)); g.strokePath (p, PathStrokeType (1.5f));
    g.drawEllipse (Rectangle<float> (r * 0.5f, r * 0.5f).withCentre (c), 1.5f);
    // the wobble: a thin line under it that sways with the rust and swells with the sound
    Path w;
    const float y0 = b.getBottom() - 46.0f, x0 = b.getCentreX() - 200.0f;
    for (int i = 0; i <= 100; ++i)
    {
        const float x = x0 + 4.0f * (float) i;
        const float y = y0 + std::sin ((float) i * 0.18f + time * 3.0f) * (2.0f + 26.0f * std::abs (wob) + 12.0f * level);
        if (i == 0) w.startNewSubPath (x, y); else w.lineTo (x, y);
    }
    g.setColour (cream.withAlpha (0.35f)); g.strokePath (w, PathStrokeType (1.2f));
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
    for (auto& t : ts) { t.s->setColours (cream.withAlpha (0.25f), rustLight); t.s->getSlider().setTooltip (t.tip); addAndMakeVisible (*t.s); }
    keys.setLowestVisibleKey (48);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, rustLight.withAlpha (0.75f));
    keys.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xff1c1c20));
    keys.setColour (MidiKeyboardComponent::upDownButtonBackgroundColourId, Colour (0xff1a1a20));
    keys.setColour (MidiKeyboardComponent::upDownButtonArrowColourId, Colour (0xff8a8a94));
    keys.setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff3a3a40));
    keys.setColour (MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff111113));
    addAndMakeVisible (keys);
    setSize (designW, designH);
    startTimerHz (30);
}

RustCatEditor::~RustCatEditor() { stopTimer(); }

void RustCatEditor::paint (Graphics& g)
{
    g.fillAll (Colour (0xff111113));
    g.setColour (cream.withAlpha (0.85f)); g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 18.0f, Font::plain));
    g.drawText ("rust-cat", 36, 24, 300, 24, Justification::centredLeft);
    g.setColour (rustLight); g.fillEllipse (36.0f, 54.0f, 6.0f, 6.0f);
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
