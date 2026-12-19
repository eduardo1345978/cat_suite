#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 900, designH = 600;
const Colour wall (0xff111113), woodDark (0xff4a2a17), wood (0xff8a5230), woodLight (0xffb9773f), cream (0xfff3e2bf),
             glow (0xffffb347), glass (0xff2a1d10), green (0xff58f08c), ink (0xff1a120c);
// the numbers printed on the dial window, per band
struct Scale { const char* unit; float lo, hi; int decimals; };
const Scale scales[radio::numBands] { { "kHz", 540, 1600, 0 }, { "MHz", 88, 108, 0 }, { "MHz", 6, 18, 0 }, { "MHz", 150, 174, 0 }, { "CH", 1, 22, 0 } };
}

RadioFace::RadioFace (RadioCatProcessor& p) : processor (p)
{
    setTooltip ("Drag left and right to tune. The dots are stations; the line under the dial shows the signal.");
}

Rectangle<float> RadioFace::dialArea() const { return Rectangle<float> (90.0f, 150.0f, getWidth() - 180.0f, 80.0f); }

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
    // minimal: one thin dial line, the stations as dots, a needle, the frequency in big numbers - nothing else
    const int band = jlimit (0, radio::numBands - 1, roundToInt (processor.apvts.getRawParameterValue ("band")->load()));
    const auto d = dialArea();
    const float y = d.getCentreY(), dial = jlimit (0.0f, 1.0f, processor.engine.dial.load());
    const auto& sc = scales[band];
    g.setColour (cream.withAlpha (0.18f)); g.fillRect (d.getX(), y - 0.5f, d.getWidth(), 1.0f);
    for (int i = 0; i <= 20; ++i)
    {
        const float x = d.getX() + d.getWidth() * (float) i / 20.0f;
        g.fillRect (x - 0.5f, y - (i % 5 == 0 ? 7.0f : 3.0f), 1.0f, i % 5 == 0 ? 14.0f : 6.0f);
    }
    for (float st : radio::stations)
    {
        const float near = std::exp (-std::pow ((dial - st) / 0.03f, 2.0f));
        g.setColour (glow.withAlpha (0.25f + 0.75f * near));
        g.fillEllipse (d.getX() + d.getWidth() * st - 3.0f, y + 16.0f, 6.0f, 6.0f);
    }
    const float nx = d.getX() + d.getWidth() * dial;
    g.setColour (glow); g.fillRect (nx - 1.0f, y - 26.0f, 2.0f, 52.0f);
    // the frequency, big
    const float f = sc.lo + (sc.hi - sc.lo) * dial;
    g.setColour (cream.withAlpha (0.9f)); g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 56.0f, Font::plain));
    g.drawText (band == radio::AM || band == radio::Walkie ? String (roundToInt (f)) : String (f, 1), Rectangle<float> (d.getX(), d.getY() - 108.0f, d.getWidth(), 64.0f), Justification::centred);
    g.setColour (cream.withAlpha (0.4f)); g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 12.0f, Font::plain));
    g.drawText (String (sc.unit).toLowerCase() + "  /  " + radio::bandNames()[band].toLowerCase(), Rectangle<float> (d.getX(), d.getY() - 44.0f, d.getWidth(), 16.0f), Justification::centred);
    // the signal: one short bar under the dial
    g.setColour (cream.withAlpha (0.12f)); g.fillRect (d.getCentreX() - 60.0f, y + 48.0f, 120.0f, 2.0f);
    g.setColour (glow.withAlpha (0.8f)); g.fillRect (d.getCentreX() - 60.0f, y + 48.0f, 120.0f * signal, 2.0f);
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
    for (auto& t : ts) { t.s->setColours (cream.withAlpha (0.25f), glow); t.s->getSlider().setTooltip (t.tip); addAndMakeVisible (*t.s); }
    setSize (designW, designH);
    startTimerHz (30);
}

RadioCatEditor::~RadioCatEditor() { stopTimer(); }

void RadioCatEditor::paint (Graphics& g)
{
    g.fillAll (wall);
    g.setColour (cream.withAlpha (0.85f)); g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 18.0f, Font::plain));
    g.drawText ("radio-cat", 36, 24, 300, 24, Justification::centredLeft);
    g.setColour (glow); g.fillEllipse (36.0f, 54.0f, 6.0f, 6.0f);
}

void RadioCatEditor::resized()
{
    presetBar.setBounds (getWidth() - 360, 20, 320, 34);
    face.setBounds (0, 64, getWidth(), 320);
    // the big TUNE knob sits on the cabinet, right of the magic eye
    tuneKnob.setBounds (getWidth() / 2 - 40, 384, 80, 80);
    band.setBounds (60, 400, 160, 26); scan.setBounds (60, 432, 160, 26);
    int x = 60;
    for (auto* s : { &staticAmt, &fading, &speaker, &mix, &output }) { s->setBounds (x, 500, 150, 40); x += 158; }
}
