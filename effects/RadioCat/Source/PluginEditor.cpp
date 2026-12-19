#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 900, designH = 600;
const Colour wall (0xff1d1512), woodDark (0xff4a2a17), wood (0xff8a5230), woodLight (0xffb9773f), cream (0xfff3e2bf),
             glow (0xffffc46b), glass (0xff2a1d10), green (0xff58f08c), ink (0xff1a120c);
// the numbers printed on the dial window, per band
struct Scale { const char* unit; float lo, hi; int decimals; };
const Scale scales[radio::numBands] { { "kHz", 540, 1600, 0 }, { "MHz", 88, 108, 0 }, { "MHz", 6, 18, 0 }, { "MHz", 150, 174, 0 }, { "CH", 1, 22, 0 } };
}

RadioFace::RadioFace (RadioCatProcessor& p) : processor (p)
{
    setTooltip ("Drag the dial window left and right to tune. The little marks are stations; the green eye closes when one comes in.");
}

Rectangle<float> RadioFace::dialArea() const { return Rectangle<float> (70.0f, 70.0f, getWidth() - 140.0f, 78.0f); }

void RadioFace::tuneTo (float x)
{
    const auto d = dialArea();
    if (auto* prm = processor.apvts.getParameter ("tune")) prm->setValueNotifyingHost (jlimit (0.0f, 1.0f, (x - d.getX()) / d.getWidth()));
}
void RadioFace::mouseDown (const MouseEvent& e) { if (auto* p = processor.apvts.getParameter ("tune")) p->beginChangeGesture(); tuneTo (e.position.x); }
void RadioFace::mouseDrag (const MouseEvent& e) { tuneTo (e.position.x); }
void RadioFace::mouseUp (const MouseEvent&) { if (auto* p = processor.apvts.getParameter ("tune")) p->endChangeGesture(); }

void RadioFace::tick()
{
    time += 1.0f / 30.0f;
    level += (jmin (1.0f, processor.engine.level.load() * 1.5f) - level) * 0.4f;
    signal += (processor.engine.signal.load() - signal) * 0.25f;
    repaint();
}

void RadioFace::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat().reduced (20.0f, 8.0f).withTrimmedTop (22.0f);
    const int band = jlimit (0, radio::numBands - 1, roundToInt (processor.apvts.getRawParameterValue ("band")->load()));
    // cat ears on the cabinet
    for (int sgn : { -1, 1 })
    {
        Path ear; const float ex = b.getCentreX() + sgn * b.getWidth() * 0.32f;
        ear.addTriangle (ex - 38, b.getY() + 6, ex + 38, b.getY() + 6, ex + sgn * 14.0f, b.getY() - 26);
        g.setColour (woodDark); g.fillPath (ear);
        Path in; in.addTriangle (ex - 20, b.getY() + 4, ex + 20, b.getY() + 4, ex + sgn * 10.0f, b.getY() - 14);
        g.setColour (Colour (0xffd88a8a).withAlpha (0.6f)); g.fillPath (in);
    }
    // the wooden cabinet
    g.setGradientFill (ColourGradient (woodLight, b.getX(), b.getY(), woodDark, b.getRight(), b.getBottom(), false));
    g.fillRoundedRectangle (b, 26.0f);
    g.setColour (Colours::black.withAlpha (0.35f)); g.drawRoundedRectangle (b.reduced (6.0f), 22.0f, 2.0f);
    // wood grain
    g.setColour (woodDark.withAlpha (0.18f));
    for (int i = 0; i < 9; ++i)
    {
        Path grain; const float y = b.getY() + 20.0f + (float) i * (b.getHeight() - 40.0f) / 9.0f;
        grain.startNewSubPath (b.getX() + 20, y);
        grain.cubicTo (b.getX() + b.getWidth() * 0.3f, y + 6, b.getX() + b.getWidth() * 0.6f, y - 6, b.getRight() - 20, y + 3);
        g.strokePath (grain, PathStrokeType (1.2f));
    }

    // ---- the dial window ----
    const auto d = dialArea();
    g.setColour (glass); g.fillRoundedRectangle (d, 10.0f);
    g.setGradientFill (ColourGradient (glow.withAlpha (0.25f + 0.15f * signal), d.getCentreX(), d.getCentreY(), glow.withAlpha (0.03f), d.getX(), d.getY(), true));
    g.fillRoundedRectangle (d, 10.0f);
    const auto& sc = scales[band];
    g.setFont (cat::catFont (11.0f));
    for (int i = 0; i <= 20; ++i)
    {
        const float x = d.getX() + 14.0f + (d.getWidth() - 28.0f) * (float) i / 20.0f;
        g.setColour (cream.withAlpha (0.55f));
        g.fillRect (x - 0.5f, d.getY() + 8.0f, 1.0f, i % 5 == 0 ? 14.0f : 7.0f);
        if (i % 5 == 0)
            g.drawText (String (sc.lo + (sc.hi - sc.lo) * (float) i / 20.0f, sc.decimals), Rectangle<float> (x - 26, d.getY() + 22, 52, 14), Justification::centred);
    }
    g.setColour (cream.withAlpha (0.5f)); g.drawText (String (sc.unit) + "   " + radio::bandNames()[band], d.withTrimmedTop (d.getHeight() - 20.0f), Justification::centred);
    for (float st : radio::stations)   // the stations: little marks that glow when you are on one
    {
        const float x = d.getX() + d.getWidth() * st, near = std::exp (-std::pow ((processor.engine.dial.load() - st) / 0.03f, 2.0f));
        g.setColour (glow.withAlpha (0.35f + 0.65f * near)); g.fillEllipse (x - 3.5f, d.getY() + 44.0f, 7.0f, 7.0f);
    }
    const float nx = d.getX() + d.getWidth() * jlimit (0.0f, 1.0f, processor.engine.dial.load());
    g.setColour (Colour (0xffff4a2a)); g.fillRect (nx - 1.2f, d.getY() + 4.0f, 2.4f, d.getHeight() - 8.0f);   // the needle
    g.setColour (Colours::black.withAlpha (0.5f)); g.drawRoundedRectangle (d, 10.0f, 3.0f);

    // ---- the speaker grille: its slats breathe with the sound ----
    const auto grille = Rectangle<float> (b.getX() + 50.0f, d.getBottom() + 24.0f, b.getWidth() * 0.55f, b.getBottom() - d.getBottom() - 44.0f);
    g.setColour (Colour (0xff2b1a10)); g.fillRoundedRectangle (grille, 12.0f);
    for (int i = 0; i < 11; ++i)
    {
        const float y = grille.getY() + 10.0f + (float) i * (grille.getHeight() - 20.0f) / 10.0f;
        const float push = level * 3.0f * std::sin (time * 30.0f + (float) i);
        g.setColour (cream.withAlpha (0.12f + 0.25f * level));
        g.fillRoundedRectangle (grille.getX() + 12.0f - push, y - 2.0f, grille.getWidth() - 24.0f + 2 * push, 4.0f, 2.0f);
    }
    // ---- the magic eye: a green fan that closes when a station comes in clearly ----
    const auto eye = Rectangle<float> (grille.getRight() + 40.0f, grille.getY() + 6.0f, 84.0f, 84.0f);
    g.setColour (Colour (0xff0b0f0b)); g.fillEllipse (eye);
    const float shadow = (1.0f - signal) * 1.4f + 0.12f;   // the dark wedge: wide when nothing comes in
    Path fan; fan.addPieSegment (eye.reduced (6.0f), shadow, MathConstants<float>::twoPi - shadow, 0.28f);
    g.setColour (green.withAlpha (0.85f)); g.fillPath (fan);
    g.setColour (green.withAlpha (0.25f)); g.drawEllipse (eye.reduced (2.0f), 2.0f);
    g.setColour (cream.withAlpha (0.7f)); g.setFont (cat::catFont (10.0f));
    g.drawText ("SIGNAL", eye.translated (0, eye.getHeight() + 2.0f).withHeight (14.0f), Justification::centred);
    g.setFont (cat::catFont (12.0f)); g.setColour (glow.withAlpha (0.8f));
    g.drawText ("TUNE", Rectangle<float> ((float) getWidth() - 200.0f, 372.0f, 130.0f, 16.0f), Justification::centred);
}

//==============================================================================
RadioCatEditor::RadioCatEditor (RadioCatProcessor& p) : processor (p)
{
    addAndMakeVisible (presetBar);
    addAndMakeVisible (face);
    tuneKnob.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    tuneKnob.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    tuneKnob.setColour (Slider::rotarySliderFillColourId, glow);
    tuneKnob.setTooltip ("TUNE: turn to move the needle (or drag the dial window, or use the mod wheel)");
    tuneAttach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "tune", tuneKnob);
    addAndMakeVisible (tuneKnob);
    band.getCombo().setTooltip ("BAND: AM (warm, whistles), FM (clean, hissy off-station), Shortwave (fading, morse), Police (squelch), Walkie (8-bit, roger beep)");
    scan.getCombo().setTooltip ("SCAN: the needle sweeps across the dial by itself, once every 1, 2, 4 or 8 bars, in time with the song");
    addAndMakeVisible (band); addAndMakeVisible (scan);
    struct T { cat::LineSlider* s; const char* tip; };
    const T ts[] = {
        { &staticAmt, "STATIC: how bad the reception is - hiss, crackle, whistles" },
        { &fading, "FADING: the weather - the signal slowly swells and sinks" },
        { &speaker, "SPEAKER: a tiny pocket radio .. a big old wooden cabinet" },
        { &mix, "MIX: radio against your clean sound" },
        { &output, "OUTPUT: the level" },
    };
    for (auto& t : ts) { t.s->setColours (wood, glow); t.s->getSlider().setTooltip (t.tip); addAndMakeVisible (*t.s); }
    setSize (designW, designH);
    startTimerHz (30);
}

RadioCatEditor::~RadioCatEditor() { stopTimer(); }

void RadioCatEditor::paint (Graphics& g)
{
    g.fillAll (wall);
    g.setColour (glow); g.setFont (cat::displayFont (28.0f));
    g.drawText ("RADIO-CAT", 36, 16, 300, 36, Justification::centredLeft);
    g.setColour (cream.withAlpha (0.55f)); g.setFont (cat::catFont (11.0f));
    g.drawText ("your sound on an old radio  -  tune between the stations", 38, 48, 520, 16, Justification::centredLeft);
}

void RadioCatEditor::resized()
{
    presetBar.setBounds (getWidth() - 360, 20, 320, 34);
    face.setBounds (0, 64, getWidth(), 400);
    // the big TUNE knob sits on the cabinet, right of the magic eye
    tuneKnob.setBounds (getWidth() - 200, 300, 130, 130);
    band.setBounds (40, 478, 170, 28); scan.setBounds (40, 514, 170, 28);
    int x = 230;
    for (auto* s : { &staticAmt, &fading, &speaker }) { s->setBounds (x, 476, 200, 40); x += 210; }
    x = 230;
    for (auto* s : { &mix, &output }) { s->setBounds (x, 524, 200, 40); x += 210; }
}
