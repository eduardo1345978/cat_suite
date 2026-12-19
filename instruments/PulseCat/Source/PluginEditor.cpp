#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 900, designH = 664;
const Colour bg (0xff111113), ink (0xffeceae4);
const Colour voiceCol[pulse::numVoices] { Colour (0xffff5a3c), Colour (0xffffb000), Colour (0xff4fd6c4), Colour (0xffa58bff) };
const char* vid[pulse::numVoices] { "kick", "bass", "snare", "metal" };
FontOptions mono (float h) { return FontOptions (Font::getDefaultMonospacedFontName(), h, Font::plain); }
}

//==============================================================================
OrganismView::OrganismView (PulseCatProcessor& p) : processor (p)
{
    setTooltip ("The organism: each circle is a voice and pulses when it hits. A line from one to another is as strong as the chance "
                "that the first fires the second; it flashes when it does. Click a circle to hit it.");
}

Point<float> OrganismView::centreOf (int v) const
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const float r = jmin (getWidth(), getHeight()) * 0.32f;
    static const float ang[pulse::numVoices] { MathConstants<float>::pi, -MathConstants<float>::halfPi, MathConstants<float>::halfPi, 0.0f };   // kick low, bass left, snare right, metal top
    return c.getPointOnCircumference (r, ang[v]);
}

void OrganismView::tick()
{
    for (int v = 0; v < pulse::numVoices; ++v) glow[(size_t) v] = jmax (processor.engine.glow[(size_t) v].load(), glow[(size_t) v] * 0.85f);
    for (int k = 0; k < pulse::numVoices * pulse::numVoices; ++k)
    {
        const int f = processor.engine.fired[(size_t) k].load();
        if (f != lastFired[(size_t) k]) { lastFired[(size_t) k] = f; flash[(size_t) k] = 1.0f; }
        flash[(size_t) k] *= 0.85f;
    }
    repaint();
}

void OrganismView::mouseDown (const MouseEvent& e)
{
    for (int v = 0; v < pulse::numVoices; ++v)
        if (e.position.getDistanceFrom (centreOf (v)) < 34.0f) processor.engine.hit (v, 0.9f);
}

void OrganismView::paint (Graphics& g)
{
    // the connections: "A fires B" as a line from A towards B, thicker the more likely
    for (int i = 0; i < pulse::numVoices; ++i)
        for (int j = 0; j < pulse::numVoices; ++j)
        {
            const float pr = processor.apvts.getRawParameterValue ("trig" + String (i) + String (j))->load();
            if (pr < 0.01f) continue;
            const float fl = flash[(size_t) (i * pulse::numVoices + j)];
            g.setColour (voiceCol[i].withAlpha (0.15f + 0.35f * pr + 0.5f * fl));
            if (i == j)   // a voice firing itself: a little loop
                g.drawEllipse (Rectangle<float> (26, 26).withCentre (centreOf (i).translated (0, -34)), 1.0f + 2.0f * pr);
            else
            {
                const auto a = centreOf (i), b = centreOf (j);
                const auto off = (b - a).rotatedAboutOrigin (MathConstants<float>::halfPi) / (b - a).getDistanceFromOrigin() * 5.0f;   // two lanes, one per direction
                g.drawArrow (Line<float> (a + off + (b - a) * 0.18f, b + off - (b - a) * 0.18f), 1.0f + 2.5f * pr, 8.0f, 8.0f);
            }
        }
    for (int v = 0; v < pulse::numVoices; ++v)
    {
        const auto c = centreOf (v);
        const float gl = jmin (1.0f, glow[(size_t) v]), r = 22.0f + 10.0f * gl;
        g.setColour (voiceCol[v].withAlpha (0.12f + 0.6f * gl)); g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c));
        g.setColour (voiceCol[v]); g.drawEllipse (Rectangle<float> (44, 44).withCentre (c), 1.4f);
        g.setColour (ink.withAlpha (0.8f)); g.setFont (mono (11.0f));
        g.drawText (pulse::voiceNames()[v].toLowerCase(), Rectangle<float> (80, 14).withCentre (c.translated (0, 38)), Justification::centred);
    }
}

//==============================================================================
MatrixGrid::MatrixGrid (PulseCatProcessor& p, const char* pre, bool bi, String t) : processor (p), prefix (pre), title (t), bipolar (bi)
{
    setTooltip (bipolar ? "BENDS: drag a cell up/down - the row's envelope bends the column's pitch (up = higher, down = lower). Double-click = 0."
                        : "FIRES: drag a cell up/down - the chance that the row's hit fires the column a sixteenth later. The diagonal = a voice repeating itself. Double-click = 0.");
}

Rectangle<float> MatrixGrid::cell (int i, int j) const
{
    const float s = (float) jmin ((getWidth() - 50) / 4, (getHeight() - 40) / 4);
    return { 46.0f + s * (float) j, 30.0f + s * (float) i, s - 4.0f, s - 4.0f };
}

RangedAudioParameter* MatrixGrid::paramAt (Point<float> pt, int& i, int& j) const
{
    for (i = 0; i < 4; ++i) for (j = 0; j < 4; ++j)
        if (cell (i, j).contains (pt)) return processor.apvts.getParameter (prefix + String (i) + String (j));
    return nullptr;
}

void MatrixGrid::mouseDown (const MouseEvent& e)
{
    int i, j;
    dragging = paramAt (e.position, i, j);
    if (dragging != nullptr) { dragging->beginChangeGesture(); startValue = dragging->getValue(); }
}
void MatrixGrid::mouseDrag (const MouseEvent& e)
{
    if (dragging != nullptr) dragging->setValueNotifyingHost (jlimit (0.0f, 1.0f, startValue - (float) e.getDistanceFromDragStartY() / 120.0f));
}
void MatrixGrid::mouseUp (const MouseEvent&) { if (dragging != nullptr) dragging->endChangeGesture(); dragging = nullptr; }
void MatrixGrid::mouseDoubleClick (const MouseEvent& e)
{
    int i, j;
    if (auto* prm = paramAt (e.position, i, j)) { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (0.0f)); prm->endChangeGesture(); }
}

void MatrixGrid::paint (Graphics& g)
{
    g.setColour (ink.withAlpha (0.7f)); g.setFont (mono (12.0f));
    g.drawText (title, 46, 4, 200, 18, Justification::left);
    g.setFont (mono (10.0f));
    for (int k = 0; k < 4; ++k)
    {
        const auto row = cell (k, 0), col = cell (0, k);
        g.setColour (voiceCol[k]);
        g.drawText (pulse::voiceNames()[k].substring (0, 1).toLowerCase(), Rectangle<float> (26, row.getY(), 16, row.getHeight()), Justification::centred);
        g.drawText (pulse::voiceNames()[k].substring (0, 1).toLowerCase(), Rectangle<float> (col.getX(), 16, col.getWidth(), 12), Justification::centred);
    }
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
        {
            const auto r = cell (i, j);
            const float v = processor.apvts.getRawParameterValue (prefix + String (i) + String (j))->load();
            g.setColour (ink.withAlpha (0.08f)); g.fillRoundedRectangle (r, 3.0f);
            const float a = std::abs (v);
            if (a > 0.005f)
            {
                g.setColour (voiceCol[i].withAlpha (0.3f + 0.7f * a));
                if (bipolar)   // up from the middle (+) or down (-)
                {
                    const float h = r.getHeight() * 0.5f * a;
                    g.fillRect (v > 0 ? r.withTop (r.getCentreY() - h).withBottom (r.getCentreY()) : r.withTop (r.getCentreY()).withHeight (h));
                }
                else g.fillRect (r.withTop (r.getBottom() - r.getHeight() * a));
            }
            if (bipolar) { g.setColour (ink.withAlpha (0.15f)); g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.0f); }
        }
}

//==============================================================================
PulseCatEditor::PulseCatEditor (PulseCatProcessor& p) : processor (p)
{
    addAndMakeVisible (presetBar);
    addAndMakeVisible (organism); addAndMakeVisible (trig); addAndMakeVisible (mod);
    run.setTooltip ("RUN: play on its own clock without the DAW. Leave it off in Cubase: then it follows Cubase's play button and tempo.");
    addAndMakeVisible (run);
    struct G { cat::LineSlider* s; const char* tip; };
    const G gs[] = {
        { &tempo, "OWN TEMPO: the speed when it runs on its own (in Cubase it follows the song)" },
        { &life, "LIFE: everything drifts a little - pitch, timing, length, strength. No two bars the same." },
        { &drive, "DRIVE: pushes the whole organism into warm saturation" },
        { &space, "SPACE: a dotted-eighth echo, bouncing left and right" },
        { &feedback, "FEEDBACK: how long the echo lives - it gets darker and dirtier as it repeats" },
        { &output, "OUTPUT: the level" },
    };
    for (auto& gg : gs) { gg.s->setColours (ink.withAlpha (0.25f), ink); gg.s->getSlider().setTooltip (gg.tip); addAndMakeVisible (*gg.s); }
    static const char* names[] { "_chance", "_pitch", "_decay", "_tone", "_level" };
    static const char* caps[] { "CHANCE", "PITCH", "DECAY", "TONE", "LEVEL" };
    for (int v = 0; v < pulse::numVoices; ++v)
    {
        auto* rc = rates.add (new cat::ParamCombo (processor.apvts, String (vid[v]) + "_rate", "", nullptr, 0));
        rc->getCombo().setTooltip ("CLOCK: how often " + pulse::voiceNames()[v] + " gets a chance to hit. 3/16 and 5/16 drift against the beat.");
        addAndMakeVisible (rc);
        for (int k = 0; k < 5; ++k)
        {
            auto* ls = voiceSliders.add (new cat::LineSlider (processor.apvts, String (vid[v]) + names[k], caps[k]));
            ls->setColours (voiceCol[v].withAlpha (0.3f), voiceCol[v]);
            addAndMakeVisible (ls);
        }
    }
    setSize (designW, designH);
    startTimerHz (30);
}

PulseCatEditor::~PulseCatEditor() { stopTimer(); }

void PulseCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (ink.withAlpha (0.85f)); g.setFont (mono (18.0f));
    g.drawText ("pulse-cat", 36, 24, 300, 24, Justification::centredLeft);
    g.setColour (voiceCol[0]); g.fillEllipse (36.0f, 54.0f, 6.0f, 6.0f);
    g.setColour (ink.withAlpha (0.08f)); g.fillRect (20, 420, getWidth() - 40, 1);
    for (int v = 0; v < pulse::numVoices; ++v)
    {
        g.setColour (voiceCol[v]); g.setFont (mono (12.0f));
        g.drawText (pulse::voiceNames()[v].toLowerCase(), 28 + v * 216, 430, 120, 18, Justification::left);
    }
}

void PulseCatEditor::resized()
{
    presetBar.setBounds (getWidth() - 360, 20, 320, 34);
    run.setBounds (200, 26, 70, 26);
    organism.setBounds (10, 70, 420, 340);
    trig.setBounds (440, 70, 220, 200);
    mod.setBounds (660, 70, 220, 200);
    int y = 284;
    for (auto* s : { &life, &drive, &space }) { s->setBounds (486, y, 180, 38); y += 42; }
    y = 284;
    for (auto* s : { &feedback, &tempo, &output }) { s->setBounds (690, y, 180, 38); y += 42; }
    for (int v = 0; v < pulse::numVoices; ++v)
    {
        const int x = 24 + v * 216;
        rates[v]->setBounds (x + 110, 428, 96, 22);
        for (int k = 0; k < 5; ++k) voiceSliders[v * 5 + k]->setBounds (x, 456 + k * 36, 200, 34);
    }
}
