#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 1360, designH = 840;
const Colour bg (0xff0e1116), panel (0xff151920), panel2 (0xff10141a), edge (0xff252b35), textC (0xffe6e9ef), dim (0xff7d8694),
             cyan (0xff36c5f0), amber (0xffffb547), green (0xff4ade80), red (0xfff05454), violet (0xffa78bfa);

void card (Graphics& g, Rectangle<int> r, const String& title = {})
{
    g.setColour (panel); g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (edge); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (dim); g.setFont (cat::catFont (11.0f, true));
        g.drawText (title, r.reduced (14, 9).withHeight (14), Justification::topLeft);
    }
}

Colour loudColour (float lufs, float target)
{
    const float d = lufs - target;
    return std::abs (d) < 1.0f ? green : d > 0.0f ? amber : cyan;
}

void styleButton (TextButton& b, Colour on = cyan)
{
    b.setColour (TextButton::buttonColourId, Colour (0xff1b2029));
    b.setColour (TextButton::buttonOnColourId, on.withAlpha (0.25f));
    b.setColour (TextButton::textColourOffId, textC);
    b.setColour (TextButton::textColourOnId, on);
}

const char* const onIds[] = { "onEq", "onDyn", "onTr", "onSat", "onEx", "onImg", "onClip", "limOn" };
const char* const moduleHelp[] = {
    "8 bands - each on the whole sound (Stereo), only the middle (Mid: vocal, kick, bass) or only the sides (Side: width, reverb)",
    "3 bands, each with its own compressor: it evens the song out and glues it together",
    "the hits sharper (ATTACK +) or softer, the tails longer (SUSTAIN +) or shorter",
    "rounds the peaks like tape: thicker, warmer, a little louder",
    "makes new harmonics from the highs: sparkle and air without boosting the hiss",
    "the width of the lows, mids and highs - lows at 0 % = the bass in the middle (MONO BASS)",
    "shaves the sharpest peaks just before the limiter - louder with less limiting (a little crunch if pushed)",
    "loud without going over the ceiling: GAIN is the loudness, it looks 1.5 ms ahead and never goes over" };
String bid (int k, const char* what) { return "b" + String (k + 1) + what; }
}

Colour mcui::bandColour (int k)
{
    static const Colour c[] = { Colour (0xff9aa4b2), Colour (0xffff8a4c), Colour (0xffffc14d), Colour (0xff7bd88f), Colour (0xff4cc9f0),
                                Colour (0xffa78bfa), Colour (0xfff472b6), Colour (0xfff05454) };
    return c[jlimit (0, 7, k)];
}
using mcui::bandColour;

//==============================================================================
SpectrumView::SpectrumView (MasterCatProcessor& p) : processor (p)
{
    const int N = 4096;
    win.resize (N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) N);
    buf.resize (N * 2);
    setTooltip ("Grey: your mix coming in. Blue: after Master-Cat. The coloured dots are the 8 EQ bands: drag = where / how much, "
                "mouse wheel = narrow / wide (Q), double-click a dot = off, double-click empty space = a new band there, right-click = type and Mid / Side.");
}

float SpectrumView::xOf (float f) const { return (float) getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
float SpectrumView::fOf (float x) const { return 20.0f * std::pow (1000.0f, x / (float) getWidth()); }
float SpectrumView::yOfDb (float db) const { return (float) getHeight() * 0.5f - db / 12.0f * ((float) getHeight() * 0.5f - 14.0f); }

void SpectrumView::analyse (const std::array<float, MasterCatProcessor::ringSize>& ring, std::vector<float>& out)
{
    const int N = 4096, pos = processor.ringPos.load();
    std::fill (buf.begin(), buf.end(), 0.0f);
    for (int i = 0; i < N; ++i) buf[(size_t) i] = ring[(size_t) ((pos - N + i + MasterCatProcessor::ringSize) % MasterCatProcessor::ringSize)] * win[(size_t) i];
    fft.performFrequencyOnlyForwardTransform (buf.data());
    const int W = jmax (1, getWidth());
    if ((int) out.size() != W) out.assign ((size_t) W, -100.0f);
    const double sr = processor.getSr();
    for (int x = 0; x < W; ++x)
    {
        const double f0 = fOf ((float) x), f1 = fOf ((float) x + 1.0f);
        const int k0 = jlimit (1, N / 2 - 1, (int) (f0 * N / sr)), k1 = jlimit (k0, N / 2 - 1, (int) (f1 * N / sr));
        float m = 0.0f;
        for (int k = k0; k <= k1; ++k) m = jmax (m, buf[(size_t) k]);
        const float db = Decibels::gainToDecibels (m / (N * 0.25f), -120.0f) + 3.0f * std::log2 ((float) f0 / 1000.0f);
        out[(size_t) x] = db > out[(size_t) x] ? db : out[(size_t) x] * 0.85f + db * 0.15f;
    }
}

void SpectrumView::tick()
{
    analyse (processor.ringIn, specIn);
    analyse (processor.ringOut, specOut);
    if (highlightFrames > 0) --highlightFrames;
    repaint();
}

Point<float> SpectrumView::nodePos (int k) const
{
    auto& ap = processor.apvts;
    const int type = roundToInt (ap.getRawParameterValue (bid (k, "Type"))->load());
    const float g = (type == master::LowCut || type == master::HighCut) ? 0.0f : ap.getRawParameterValue (bid (k, "Gain"))->load();
    return { xOf (ap.getRawParameterValue (bid (k, "Freq"))->load()), yOfDb (g) };
}

int SpectrumView::nodeAt (Point<float> p) const
{
    int best = -1; float bd = 14.0f;
    for (int k = 0; k < master::numBands; ++k)
        if (processor.apvts.getRawParameterValue (bid (k, "On"))->load() > 0.5f)
            if (const float d = nodePos (k).getDistanceFrom (p); d < bd) { bd = d; best = k; }
    return best;
}

void SpectrumView::setParam (const String& id, float v)
{
    if (auto* prm = processor.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

void SpectrumView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (panel2); g.fillRoundedRectangle (b, 6.0f);
    g.setFont (cat::catFont (10.0f, false));
    for (float f : { 30.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xOf (f);
        g.setColour (edge); g.drawVerticalLine ((int) x, 0.0f, b.getBottom());
        g.setColour (dim); g.drawText (f >= 1000.0f ? String ((int) (f / 1000)) + "k" : String ((int) f), (int) x + 3, (int) b.getBottom() - 15, 30, 12, Justification::left);
    }
    for (float d : { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f })
    {
        const float y = yOfDb (d);
        g.setColour (d == 0.0f ? edge.brighter (0.4f) : edge); g.drawHorizontalLine ((int) y, 0.0f, b.getRight());
        g.setColour (dim); g.drawText ((d > 0 ? "+" : "") + String ((int) d), (int) b.getRight() - 28, (int) y - 12, 24, 11, Justification::right);
    }
    auto specPath = [&] (const std::vector<float>& s, bool close)
    {
        Path p;
        for (size_t x = 0; x < s.size(); ++x)
        {
            const float y = jmap (jlimit (-90.0f, -10.0f, s[x]), -90.0f, -10.0f, b.getBottom(), 6.0f);
            if (x == 0) p.startNewSubPath ((float) x, y); else p.lineTo ((float) x, y);
        }
        if (close && ! s.empty()) { p.lineTo ((float) s.size(), b.getBottom()); p.lineTo (0.0f, b.getBottom()); p.closeSubPath(); }
        return p;
    };
    if (! specIn.empty())
    {
        g.setColour (Colours::white.withAlpha (0.09f)); g.fillPath (specPath (specIn, true));
        g.setGradientFill (ColourGradient (cyan.withAlpha (0.22f), 0.0f, 0.0f, cyan.withAlpha (0.02f), 0.0f, b.getBottom(), false));
        g.fillPath (specPath (specOut, true));
        g.setColour (cyan.withAlpha (0.9f)); g.strokePath (specPath (specOut, false), PathStrokeType (1.3f));
    }

    // the EQ: each band's own curve (thin, coloured) and the sum for mid and for side
    const auto s = processor.settings();
    const double sr = processor.getSr();
    std::array<master::Biquad, master::numBands> f;
    for (int k = 0; k < master::numBands; ++k) master::Chain::bandFilter (sr, s.bands[(size_t) k], s.amount, f[(size_t) k]);
    for (int mode = 0; mode < 2; ++mode)
    {
        Path sum;
        bool anySide = false;
        for (int x = 0; x < getWidth(); x += 2)
        {
            double m = 1.0;
            for (int k = 0; k < master::numBands; ++k)
            {
                const auto& bd = s.bands[(size_t) k];
                if (! bd.on || ! s.on[master::EQ]) continue;
                if ((mode == 0 && bd.mode == 2) || (mode == 1 && bd.mode == 1)) continue;
                if (bd.mode != 0) anySide = true;
                m *= f[(size_t) k].magnitude (sr, fOf ((float) x));
            }
            const float y = yOfDb ((float) (20.0 * std::log10 (m)));
            if (x == 0) sum.startNewSubPath ((float) x, y); else sum.lineTo ((float) x, y);
        }
        if (mode == 1 && ! anySide) break;
        g.setColour ((mode == 0 ? amber : violet).withAlpha (s.on[master::EQ] ? 1.0f : 0.3f));
        g.strokePath (sum, PathStrokeType (mode == 0 ? 2.2f : 1.6f));
    }
    g.setFont (cat::catFont (11.0f, true));
    for (int k = 0; k < master::numBands; ++k)
    {
        const auto& bd = s.bands[(size_t) k];
        if (! bd.on) continue;
        const auto pnt = nodePos (k);
        const float r = k == selected ? 8.0f : 6.5f;
        g.setColour (bandColour (k));
        g.fillEllipse (pnt.x - r, pnt.y - r, r * 2, r * 2);
        g.setColour (k == selected ? Colours::white : panel2); g.drawEllipse (pnt.x - r, pnt.y - r, r * 2, r * 2, 1.5f);
        g.setColour (Colours::black); g.drawText (String (k + 1), (int) (pnt.x - r), (int) (pnt.y - r), (int) (r * 2), (int) (r * 2), Justification::centred);
        if (bd.mode != 0) { g.setColour (violet); g.drawText (bd.mode == 1 ? "M" : "S", (int) pnt.x + 8, (int) pnt.y - 18, 14, 12, Justification::left); }
        if (k == dragging || k == selected)
        {
            auto& ap = processor.apvts;
            g.setColour (textC);
            g.drawText (ap.getParameter (bid (k, "Freq"))->getCurrentValueAsText() + "  " + ap.getParameter (bid (k, "Gain"))->getCurrentValueAsText()
                            + "  " + ap.getParameter (bid (k, "Q"))->getCurrentValueAsText(), (int) pnt.x - 110, (int) pnt.y + 10, 220, 14, Justification::centred);
        }
    }
    if (highlightFrames > 0 && highlightFreq > 0.0f)
    {
        const float x = xOf (highlightFreq);
        g.setColour (red.withAlpha (jmin (1.0f, (float) highlightFrames / 30.0f)));
        g.fillRect (x - 1.0f, 0.0f, 2.0f, b.getBottom());
        g.drawText ("here", (int) x + 4, 22, 40, 12, Justification::left);
    }
    g.setColour (dim); g.setFont (cat::catFont (10.0f, true));
    g.drawText ("IN", 10, 8, 30, 12, Justification::left);
    g.setColour (cyan); g.drawText ("OUT", 30, 8, 40, 12, Justification::left);
    g.setColour (amber); g.drawText ("EQ", 62, 8, 30, 12, Justification::left);
    g.setColour (violet); g.drawText ("SIDE EQ", 84, 8, 60, 12, Justification::left);
}

void SpectrumView::mouseDown (const MouseEvent& e)
{
    dragging = nodeAt (e.position);
    if (dragging < 0) return;
    selected = dragging;
    if (onSelectBand) onSelectBand (dragging);
    if (e.mods.isPopupMenu())
    {
        const int k = dragging; dragging = -1;
        PopupMenu m, types, modes;
        for (int t = 0; t < 5; ++t) types.addItem (10 + t, master::bandTypeNames()[t], true, roundToInt (processor.apvts.getRawParameterValue (bid (k, "Type"))->load()) == t);
        for (int t = 0; t < 3; ++t) modes.addItem (20 + t, master::bandModeNames()[t], true, roundToInt (processor.apvts.getRawParameterValue (bid (k, "Mode"))->load()) == t);
        m.addSubMenu ("Type", types); m.addSubMenu ("Mid / Side", modes);
        m.addItem (1, "Gain to 0 dB"); m.addItem (2, "Turn off");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this, k] (int r)
        {
            if (r >= 10 && r < 15) setParam (bid (k, "Type"), (float) (r - 10));
            if (r >= 20 && r < 23) setParam (bid (k, "Mode"), (float) (r - 20));
            if (r == 1) setParam (bid (k, "Gain"), 0.0f);
            if (r == 2) setParam (bid (k, "On"), 0.0f);
        });
        return;
    }
    for (auto* w : { "Freq", "Gain" }) processor.apvts.getParameter (bid (dragging, w))->beginChangeGesture();
}

void SpectrumView::mouseDrag (const MouseEvent& e)
{
    if (dragging < 0) return;
    setParam (bid (dragging, "Freq"), fOf (jlimit (0.0f, (float) getWidth(), e.position.x)));
    const float db = ((float) getHeight() * 0.5f - e.position.y) / ((float) getHeight() * 0.5f - 14.0f) * 12.0f;
    setParam (bid (dragging, "Gain"), jlimit (-12.0f, 12.0f, e.mods.isShiftDown() ? std::round (db * 2.0f) / 2.0f : db));
    processor.currentPreset = -1;
    repaint();
}

void SpectrumView::mouseUp (const MouseEvent&)
{
    if (dragging >= 0) for (auto* w : { "Freq", "Gain" }) processor.apvts.getParameter (bid (dragging, w))->endChangeGesture();
    dragging = -1;
    repaint();
}

void SpectrumView::mouseDoubleClick (const MouseEvent& e)
{
    const int k = nodeAt (e.position);
    if (k >= 0) { setParam (bid (k, "On"), 0.0f); return; }
    // a new band where you clicked: the first one that is off
    for (int j = 0; j < master::numBands; ++j)
        if (processor.apvts.getRawParameterValue (bid (j, "On"))->load() < 0.5f)
        {
            setParam (bid (j, "Type"), (float) master::Bell); setParam (bid (j, "Q"), 1.0f); setParam (bid (j, "Mode"), 0.0f);
            setParam (bid (j, "Freq"), fOf (e.position.x));
            setParam (bid (j, "Gain"), jlimit (-12.0f, 12.0f, ((float) getHeight() * 0.5f - e.position.y) / ((float) getHeight() * 0.5f - 14.0f) * 12.0f));
            setParam (bid (j, "On"), 1.0f);
            selected = j;
            if (onSelectBand) onSelectBand (j);
            return;
        }
}

void SpectrumView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    int k = nodeAt (e.position);
    if (k < 0) k = selected;
    const auto id = bid (k, "Q");
    setParam (id, jlimit (0.2f, 12.0f, processor.apvts.getRawParameterValue (id)->load() * (w.deltaY > 0 ? 1.15f : 1.0f / 1.15f)));
}

//==============================================================================
MixView::MixView (MasterCatProcessor& p) : processor (p)
{
    setTooltip ("Your tracks as bubbles (put Master-Cat on a track and switch it to TRACK). Drag: left / right = pan, up / down = volume. "
                "Mouse wheel: width. Double-click: back to the middle at 0 dB. Right-click: mute / solo. Big bubble = loud now, colour = bright or deep.");
}

std::vector<MixView::Bubble> MixView::snapshot()
{
    std::vector<Bubble> v;
    TrackRegistry::get().forEachTrack ([&] (TrackNode& n)
    {
        v.push_back ({ n.id, n.getName(), n.colour, n.pan->convertFrom0to1 (n.pan->getValue()), n.gain->convertFrom0to1 (n.gain->getValue()),
                       n.width->convertFrom0to1 (n.width->getValue()), n.level.load(), n.bright.load(), n.mute->getValue() > 0.5f, n.solo->getValue() > 0.5f });
    });
    return v;
}

template <typename F> void MixView::withNode (int id, F&& f)
{
    TrackRegistry::get().forEachTrack ([&] (TrackNode& n) { if (n.id == id) f (n); });
}

Point<float> MixView::posOf (float pan, float gainDb) const
{
    const float mx = 50.0f, my = 40.0f;
    return { mx + (pan + 1.0f) * 0.5f * ((float) getWidth() - 2 * mx), my + (6.0f - gainDb) / 36.0f * ((float) getHeight() - 2 * my) };
}

int MixView::bubbleAt (Point<float> p)
{
    int best = -1; float bd = 1e9f;
    for (auto& b : snapshot())
    {
        const float r = 16.0f + 26.0f * b.level;
        const float d = posOf (b.pan, b.gainDb).getDistanceFrom (p);
        if (d < r + 6.0f && d < bd) { bd = d; best = b.id; }
    }
    return best;
}

void MixView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (panel2); g.fillRoundedRectangle (b, 6.0f);
    // the stage: left - centre - right, and the volume lines
    g.setFont (cat::catFont (10.0f, false));
    for (float d : { 6.0f, 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -30.0f })
    {
        const float y = posOf (0.0f, d).y;
        g.setColour (d == 0.0f ? edge.brighter (0.4f) : edge); g.drawHorizontalLine ((int) y, 40.0f, b.getRight() - 40.0f);
        g.setColour (dim); g.drawText ((d > 0 ? "+" : "") + String ((int) d) + " dB", 4, (int) y - 6, 40, 12, Justification::left);
    }
    for (float pn : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
    {
        const float x = posOf (pn, 0.0f).x;
        g.setColour (pn == 0.0f ? edge.brighter (0.4f) : edge); g.drawVerticalLine ((int) x, 30.0f, b.getBottom() - 30.0f);
    }
    g.setColour (dim); g.setFont (cat::catFont (11.0f, true));
    g.drawText ("LEFT", (int) posOf (-1, 0).x - 20, (int) b.getBottom() - 24, 40, 14, Justification::centred);
    g.drawText ("CENTRE", (int) posOf (0, 0).x - 30, (int) b.getBottom() - 24, 60, 14, Justification::centred);
    g.drawText ("RIGHT", (int) posOf (1, 0).x - 20, (int) b.getBottom() - 24, 40, 14, Justification::centred);

    const auto bubbles = snapshot();
    if (bubbles.empty())
    {
        g.setColour (textC); g.setFont (cat::catFont (15.0f, true));
        g.drawText ("No tracks yet", b.withTrimmedBottom (60).toNearestInt(), Justification::centred);
        g.setColour (dim); g.setFont (cat::catFont (12.0f, false));
        g.drawFittedText ("Put Master-Cat on your tracks too (drums, bass, vocal ...) and click TRACK at the top of each.\n"
                          "They appear here as bubbles - move them around to balance the mix.", b.reduced (60, 0).withTrimmedTop (60).toNearestInt(), Justification::centred, 3);
        return;
    }
    for (auto& bb : bubbles)
    {
        const auto c = posOf (bb.pan, bb.gainDb);
        const float r = 16.0f + 26.0f * bb.level;
        const Colour col = bb.colour.interpolatedWith (bb.bright > 0.5f ? Colour (0xfffff3c4) : Colour (0xff4338ca), std::abs (bb.bright - 0.5f) * 0.8f);
        const float alpha = bb.mute ? 0.25f : 1.0f;
        // the glow, the body, the width ring
        g.setColour (col.withAlpha (0.15f * alpha)); g.fillEllipse (c.x - r * 1.5f, c.y - r * 1.5f, r * 3.0f, r * 3.0f);
        g.setGradientFill (ColourGradient (col.brighter (0.4f).withAlpha (0.95f * alpha), c.x - r * 0.4f, c.y - r * 0.5f, col.darker (0.4f).withAlpha (0.9f * alpha), c.x + r, c.y + r, true));
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
        g.setColour ((bb.solo ? amber : Colours::white).withAlpha (0.8f * alpha));
        g.drawEllipse (c.x - r - 3.0f, c.y - r - 3.0f, (r + 3.0f) * 2, (r + 3.0f) * 2, 1.0f + bb.width * 2.0f);
        g.setColour (textC.withAlpha (alpha)); g.setFont (cat::catFont (12.0f, true));
        g.drawText (bb.name + (bb.mute ? "  (muted)" : bb.solo ? "  (solo)" : ""), (int) c.x - 80, (int) (c.y + r + 6), 160, 14, Justification::centred);
        if (bb.id == dragging)
        {
            g.setColour (dim); g.setFont (cat::catFont (11.0f, false));
            g.drawText (String (bb.gainDb, 1) + " dB   " + (std::abs (bb.pan) < 0.01f ? String ("C") : (bb.pan < 0 ? "L" : "R") + String (roundToInt (std::abs (bb.pan) * 100)))
                            + "   width " + String (roundToInt (bb.width * 100)) + "%", (int) c.x - 100, (int) (c.y - r - 20), 200, 14, Justification::centred);
        }
    }
}

void MixView::mouseDown (const MouseEvent& e)
{
    dragging = bubbleAt (e.position);
    if (dragging < 0) return;
    if (e.mods.isPopupMenu())
    {
        const int id = dragging; dragging = -1;
        bool mute = false, solo = false;
        withNode (id, [&] (TrackNode& n) { mute = n.mute->getValue() > 0.5f; solo = n.solo->getValue() > 0.5f; });
        PopupMenu m;
        m.addItem (1, "Mute", true, mute); m.addItem (2, "Solo", true, solo); m.addItem (3, "Reset (centre, 0 dB, 100 % width)");
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this, id, mute, solo] (int r)
        {
            withNode (id, [&] (TrackNode& n)
            {
                if (r == 1) n.mute->setValueNotifyingHost (mute ? 0.0f : 1.0f);
                if (r == 2) n.solo->setValueNotifyingHost (solo ? 0.0f : 1.0f);
                if (r == 3) { n.pan->setValueNotifyingHost (0.5f); n.gain->setValueNotifyingHost (n.gain->convertTo0to1 (0.0f)); n.width->setValueNotifyingHost (n.width->convertTo0to1 (1.0f)); }
            });
        });
        return;
    }
    withNode (dragging, [&] (TrackNode& n)
    {
        grabOffset = posOf (n.pan->convertFrom0to1 (n.pan->getValue()), n.gain->convertFrom0to1 (n.gain->getValue())) - e.position;
        n.pan->beginChangeGesture(); n.gain->beginChangeGesture();
    });
}

void MixView::mouseDrag (const MouseEvent& e)
{
    if (dragging < 0) return;
    const auto p = e.position + grabOffset;
    const float mx = 50.0f, my = 40.0f;
    const float pan = jlimit (-1.0f, 1.0f, (p.x - mx) / ((float) getWidth() - 2 * mx) * 2.0f - 1.0f);
    const float gain = jlimit (-30.0f, 6.0f, 6.0f - (p.y - my) / ((float) getHeight() - 2 * my) * 36.0f);
    withNode (dragging, [&] (TrackNode& n)
    {
        n.pan->setValueNotifyingHost (n.pan->convertTo0to1 (std::abs (pan) < 0.03f ? 0.0f : pan));    // it snaps to the centre
        n.gain->setValueNotifyingHost (n.gain->convertTo0to1 (gain));
    });
    repaint();
}

void MixView::mouseUp (const MouseEvent&)
{
    if (dragging >= 0) withNode (dragging, [] (TrackNode& n) { n.pan->endChangeGesture(); n.gain->endChangeGesture(); });
    dragging = -1;
}

void MixView::mouseDoubleClick (const MouseEvent& e)
{
    const int id = bubbleAt (e.position);
    withNode (id, [] (TrackNode& n) { n.pan->setValueNotifyingHost (0.5f); n.gain->setValueNotifyingHost (n.gain->convertTo0to1 (0.0f)); });
}

void MixView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const int id = bubbleAt (e.position);
    withNode (id, [&] (TrackNode& n)
    {
        const float v = n.width->convertFrom0to1 (n.width->getValue());
        n.width->setValueNotifyingHost (n.width->convertTo0to1 (jlimit (0.0f, 2.0f, v + (w.deltaY > 0 ? 0.05f : -0.05f))));
    });
}

//==============================================================================
Rectangle<float> ChainStrip::slot (int i) const
{
    const float gap = 6.0f, w = ((float) getWidth() - gap * 9.0f - 30.0f) / 8.0f;
    const float x = (float) i * (w + gap) + (i >= 6 ? 30.0f : 0.0f);
    return { x, 4.0f, w, (float) getHeight() - 8.0f };
}

int ChainStrip::slotAt (float x) const
{
    for (int i = 0; i < 8; ++i) if (x < slot (i).getRight() + 3.0f) return i;
    return 7;
}

void ChainStrip::paint (Graphics& g)
{
    // the arrows of the signal, then the modules
    g.setColour (edge);
    g.drawLine (0.0f, (float) getHeight() * 0.5f, (float) getWidth(), (float) getHeight() * 0.5f, 1.0f);
    g.setColour (dim); g.setFont (cat::catFont (10.0f, false));
    g.drawText ("then", (int) slot (5).getRight() + 2, 0, 30, getHeight(), Justification::centred);
    for (int i = 0; i < 8; ++i)
    {
        if (i == dragFrom && moved) continue;
        const int m = i < 6 ? processor.order[(size_t) i].load() : i;
        auto r = slot (i);
        if (moved && dragTo == i && dragFrom >= 0) r = r.translated (dragTo > dragFrom ? -8.0f : 8.0f, 0.0f);
        const bool on = processor.apvts.getRawParameterValue (onIds[m])->load() > 0.5f;
        const String name = m < 7 ? master::moduleNames()[m] : String ("LIMITER");
        g.setColour (m == selected ? Colour (0xff22303f) : Colour (0xff1a1f28)); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (m == selected ? cyan : edge); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, m == selected ? 1.5f : 1.0f);
        g.setColour (on ? green : Colour (0xff3a404b)); g.fillEllipse (r.getX() + 8.0f, r.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setColour (on ? textC : dim); g.setFont (cat::catFont (10.5f, true));
        g.drawFittedText (name, r.withTrimmedLeft (18).withTrimmedRight (12).toNearestInt(), Justification::centred, 1, 0.8f);
        if (i < 6) { g.setColour (dim.withAlpha (0.5f)); for (int d = 0; d < 3; ++d) g.fillRect (r.getRight() - 8.0f, r.getCentreY() - 4.0f + d * 3.0f, 4.0f, 1.0f); }
    }
    if (moved && dragFrom >= 0)
    {
        const int m = processor.order[(size_t) dragFrom].load();
        auto r = slot (dragFrom).withX (dragX - slot (0).getWidth() * 0.5f);
        g.setColour (cyan.withAlpha (0.25f)); g.fillRoundedRectangle (r, 6.0f);
        g.setColour (cyan); g.drawRoundedRectangle (r, 6.0f, 1.5f);
        g.setColour (textC); g.drawText (master::moduleNames()[m], r.toNearestInt(), Justification::centred);
    }
}

void ChainStrip::mouseDown (const MouseEvent& e)
{
    const int i = slotAt (e.position.x);
    const int m = i < 6 ? processor.order[(size_t) i].load() : i;
    // the little light: on / off
    if (e.position.x < slot (i).getX() + 22.0f)
    {
        auto* prm = processor.apvts.getParameter (onIds[m]);
        prm->setValueNotifyingHost (prm->getValue() > 0.5f ? 0.0f : 1.0f);
        repaint();
        return;
    }
    selected = m;
    if (onSelect) onSelect (m);
    dragFrom = i < 6 ? i : -1;
    dragTo = dragFrom; moved = false; dragX = e.position.x;
    repaint();
}

void ChainStrip::mouseDrag (const MouseEvent& e)
{
    if (dragFrom < 0) return;
    if (e.getDistanceFromDragStart() > 5) moved = true;
    dragX = e.position.x;
    dragTo = jlimit (0, 5, slotAt (e.position.x));
    repaint();
}

void ChainStrip::mouseUp (const MouseEvent&)
{
    if (moved && dragFrom >= 0 && dragTo >= 0) processor.moveModule (dragFrom, dragTo);
    dragFrom = dragTo = -1; moved = false;
    repaint();
}

//==============================================================================
void ModuleGraph::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (panel2); g.fillRoundedRectangle (b, 6.0f);
    const auto s = processor.settings();
    auto r = b.reduced (14.0f, 12.0f);
    g.setColour (edge);
    g.drawRect (r, 1.0f);
    g.setFont (cat::catFont (10.0f, false));
    auto curve = [&] (std::function<float (float)> f, float inLo, float inHi, float outLo, float outHi, Colour c)
    {
        Path p;
        for (int i = 0; i <= 120; ++i)
        {
            const float x = inLo + (inHi - inLo) * (float) i / 120.0f;
            const float y = jlimit (outLo, outHi, f (x));
            const float px = jmap (x, inLo, inHi, r.getX(), r.getRight()), py = jmap (y, outLo, outHi, r.getBottom(), r.getY());
            if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
        }
        g.setColour (c); g.strokePath (p, PathStrokeType (2.0f));
    };
    auto diag = [&] { g.setColour (edge.brighter (0.2f)); g.drawLine (r.getX(), r.getBottom(), r.getRight(), r.getY(), 1.0f); };
    switch (module)
    {
        case master::Dyn:
        {
            // in dB -> out dB: above each band's threshold the line bends down
            diag();
            const float th[3] = { s.thLow, s.thMid, s.thHigh };
            const Colour cs[3] = { amber, green, cyan };
            const float slope = 1.0f - 1.0f / jmax (1.0f, s.ratio);
            for (int k = 0; k < 3; ++k)
                curve ([&] (float x) { const float over = x - th[k]; float gr = 0.0f;
                                       if (over > 3.0f) gr = over * slope; else if (over > -3.0f) gr = slope * (over + 3.0f) * (over + 3.0f) / 12.0f;
                                       return x - gr * s.amount; }, -60.0f, 0.0f, -60.0f, 0.0f, cs[k]);
            const auto gr = processor.bandGrDb();
            g.setColour (dim);
            g.drawText ("in dB -> out dB   low -" + String (gr[0], 1) + "  mid -" + String (gr[1], 1) + "  high -" + String (gr[2], 1), r.toNearestInt().reduced (6), Justification::topLeft);
            break;
        }
        case master::Sat:
            diag();
            curve ([&] (float x) { const float m = s.sat * s.amount, gg = 1.0f + 3.0f * m; return (1.0f - m) * x + m * std::tanh (gg * x) / gg; }, -2.0f, 2.0f, -1.5f, 1.5f, amber);
            g.setColour (dim); g.drawText ("the louder, the rounder (in -> out)", r.toNearestInt().reduced (6), Justification::topLeft);
            break;
        case master::Clipper:
        {
            diag();
            const float t = 0.6f, soft = s.clipSoft;
            curve ([&] (float x) { if (std::abs (x) <= t * (1.0f - soft * 0.5f)) return x;
                                   return (1.0f - soft) * jlimit (-t, t, x) + soft * t * std::tanh (x / t); }, -1.5f, 1.5f, -1.0f, 1.0f, red);
            g.setColour (dim); g.drawText ("the top is cut off - now -" + String (processor.clipGrDb(), 1) + " dB", r.toNearestInt().reduced (6), Justification::topLeft);
            break;
        }
        case master::Transient:
        {
            // a drum hit, before (grey) and after (blue)
            auto hit = [] (float t) { return t < 0.02f ? t / 0.02f : std::exp (-(t - 0.02f) * 6.0f); };
            curve ([&] (float t) { return hit (t); }, 0.0f, 1.0f, 0.0f, 1.6f, dim);
            curve ([&] (float t) { const float base = hit (t); const float boost = t < 0.06f ? 1.0f + s.tAttack * 0.6f * s.amount : 1.0f + s.tSustain * 0.5f * s.amount * jmin (1.0f, (t - 0.06f) * 4.0f);
                                   return base * boost; }, 0.0f, 1.0f, 0.0f, 1.6f, cyan);
            g.setColour (dim); g.drawText ("one drum hit: before (grey), after (blue)", r.toNearestInt().reduced (6), Justification::topLeft);
            break;
        }
        case master::Imager:
        {
            const float ws[3] = { s.wLow, s.wMid, s.wHigh };
            const char* nm[3] = { "LOWS", "MIDS", "HIGHS" };
            for (int k = 0; k < 3; ++k)
            {
                auto col = r.withTrimmedTop (22.0f).withWidth (r.getWidth() / 3.0f).translated (r.getWidth() / 3.0f * (float) k, 0.0f).reduced (14.0f, 6.0f);
                const float w = (1.0f + (ws[k] - 1.0f) * s.amount) / 2.0f;
                auto bar = col.withSizeKeepingCentre (col.getWidth() * w, col.getHeight() * 0.5f);
                g.setColour (cyan.withAlpha (0.35f)); g.fillRoundedRectangle (bar, 4.0f);
                g.setColour (cyan); g.drawRoundedRectangle (bar, 4.0f, 1.0f);
                g.setColour (textC); g.drawText (String (nm[k]) + "  " + String (roundToInt (ws[k] * 100)) + "%", col.withHeight (14).toNearestInt(), Justification::centred);
            }
            g.setColour (dim); g.drawText ("how wide each part is", r.toNearestInt().reduced (6), Justification::topLeft);
            break;
        }
        case master::Exciter:
        {
            curve ([&] (float f) { const float hp = f / std::sqrt (f * f + s.exciteFreq * s.exciteFreq); return 1.0f + s.excite * s.amount * 2.0f * hp * hp; }, 200.0f, 20000.0f, 0.8f, 3.2f, amber);
            g.setColour (dim); g.drawText ("new harmonics above " + String (roundToInt (s.exciteFreq)) + " Hz", r.toNearestInt().reduced (6), Justification::topLeft);
            break;
        }
        default:
        {
            // the limiter: gain in, ceiling out
            g.setColour (dim);
            g.drawText ("GAIN +" + String (s.gainDb, 1) + " dB  ->  never above " + String (s.ceilingDb, 1) + " dB", r.toNearestInt().reduced (6), Justification::topLeft);
            const float gr = processor.limiterGrDb();
            auto bar = r.withTrimmedTop (40.0f).reduced (20.0f, 30.0f);
            g.setColour (edge); g.fillRoundedRectangle (bar, 4.0f);
            g.setColour (gr > 5.0f ? amber : cyan); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * jmin (1.0f, gr / 10.0f)), 4.0f);
            g.setColour (textC); g.setFont (cat::catFont (13.0f, true));
            g.drawText ("limiting now: -" + String (gr, 1) + " dB", bar.toNearestInt(), Justification::centred);
            break;
        }
    }
}

//==============================================================================
MeterPanel::MeterPanel (MasterCatProcessor& p) : processor (p)
{
    const char* names[] = { "LOUD", "SCOPE", "SPECTRO", "HISTORY" };
    for (int i = 0; i < 4; ++i)
    {
        tabs[(size_t) i].setButtonText (names[i]);
        tabs[(size_t) i].setClickingTogglesState (true);
        tabs[(size_t) i].setRadioGroupId (77);
        styleButton (tabs[(size_t) i]);
        tabs[(size_t) i].onClick = [this, i] { tab = i; repaint(); };
        addAndMakeVisible (tabs[(size_t) i]);
    }
    tabs[0].setToggleState (true, dontSendNotification);
    buf.resize (4096);
}

void MeterPanel::resized()
{
    const int w = (getWidth() - 24) / 4;
    for (int i = 0; i < 4; ++i) tabs[(size_t) i].setBounds (12 + i * w, 8, w - 2, 24);
}

void MeterPanel::tick()
{
    if (++frames % 15 == 0)
    {
        history.push_back (processor.outMeter.shortTerm());
        if (history.size() > 240) history.erase (history.begin());
    }
    // the spectrogram: one new column on the right every frame
    const int W = getWidth() - 24, H = 300;
    if (W > 0)
    {
        if (spectro.getWidth() != W) { spectro = Image (Image::RGB, W, H, true); Graphics (spectro).fillAll (panel2); }
        spectro.moveImageSection (0, 0, 1, 0, W - 1, H);
        const int N = 2048, pos = processor.ringPos.load();
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < N; ++i)
            buf[(size_t) i] = processor.ringOut[(size_t) ((pos - N + i + MasterCatProcessor::ringSize) % MasterCatProcessor::ringSize)]
                              * (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) N));
        fft.performFrequencyOnlyForwardTransform (buf.data());
        const double sr = processor.getSr();
        for (int y = 0; y < H; ++y)
        {
            const double f = 20.0 * std::pow (1000.0, 1.0 - (double) y / H);
            const int k = jlimit (1, N / 2 - 1, (int) (f * N / sr));
            const float db = Decibels::gainToDecibels (buf[(size_t) k] / (N * 0.25f), -120.0f) + 3.0f * std::log2 ((float) f / 1000.0f);
            const float v = jlimit (0.0f, 1.0f, (db + 90.0f) / 75.0f);
            // a "magma" colour: black - purple - orange - yellow
            const Colour c = v < 0.33f ? Colour (0xff07060f).interpolatedWith (Colour (0xff5b1a8c), v * 3.0f)
                           : v < 0.66f ? Colour (0xff5b1a8c).interpolatedWith (Colour (0xfff06a2a), (v - 0.33f) * 3.0f)
                                       : Colour (0xfff06a2a).interpolatedWith (Colour (0xfffff3a0), (v - 0.66f) * 3.0f);
            spectro.setPixelAt (W - 1, y, c);
        }
    }
    repaint();
}

void MeterPanel::paint (Graphics& g)
{
    card (g, getLocalBounds());
    const auto area = getLocalBounds().withTrimmedTop (40).reduced (12, 6);
    switch (tab)
    {
        case 1: paintScope (g, area); break;
        case 2: paintSpectrogram (g, area); break;
        case 3: paintHistory (g, area); break;
        default: paintLoudness (g, area); break;
    }
}

void MeterPanel::paintLoudness (Graphics& g, Rectangle<int> a)
{
    const float target = processor.target();
    const float integ = processor.outMeter.integrated(), st = processor.outMeter.shortTerm(), mo = processor.outMeter.momentary();
    g.setFont (cat::catFont (46.0f, true));
    g.setColour (integ < -60.0f ? dim : loudColour (integ, target));
    g.drawText (integ < -60.0f ? "--.-" : String (integ, 1), a.getX(), a.getY(), a.getWidth(), 50, Justification::centredLeft);
    g.setFont (cat::catFont (12.0f, true)); g.setColour (dim);
    g.drawText ("LUFS integrated  (target " + String (target, 0) + ")", a.getX(), a.getY() + 50, a.getWidth(), 14, Justification::centredLeft);
    int y = a.getY() + 76;
    auto row = [&] (const String& name, const String& value, Colour c)
    {
        g.setColour (dim); g.setFont (cat::catFont (12.0f, false)); g.drawText (name, a.getX(), y, 130, 16, Justification::centredLeft);
        g.setColour (c); g.setFont (cat::catFont (13.0f, true)); g.drawText (value, a.getX(), y, a.getWidth(), 16, Justification::centredRight);
        y += 21;
    };
    auto fmt = [] (float v, const char* u) { return v < -60.0f ? String ("--") : String (v, 1) + u; };
    row ("Short-term (3 s)", fmt (st, " LUFS"), st < -60.0f ? dim : loudColour (st, target));
    row ("Momentary", fmt (mo, " LUFS"), textC);
    const float tp = processor.outMeter.truePeakDb();
    row ("True peak", fmt (tp, " dBTP"), tp > -0.5f ? red : textC);
    row ("Loudness range (LRA)", String (processor.outMeter.range(), 1) + " LU", textC);
    const float inI = processor.inMeter.integrated();
    row ("Your mix (in)", fmt (inI, " LUFS"), dim);
    if (tp > -60.0f && integ > -60.0f) row ("Dynamics (PLR)", String (tp - integ, 1) + " dB", (tp - integ) < 7.0f ? amber : textC);
    y += 8;
    auto bar = [&] (const String& name, float grDb)
    {
        g.setColour (dim); g.setFont (cat::catFont (11.0f, false)); g.drawText (name, a.getX(), y, 80, 12, Justification::centredLeft);
        auto r = Rectangle<float> ((float) a.getX() + 82.0f, (float) y + 2.0f, (float) a.getWidth() - 130.0f, 8.0f);
        g.setColour (edge); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (grDb > 5.0f ? amber : cyan); g.fillRoundedRectangle (r.withWidth (r.getWidth() * jlimit (0.0f, 1.0f, grDb / 8.0f)), 3.0f);
        g.setColour (textC); g.drawText (grDb < 0.05f ? String ("0.0") : "-" + String (grDb, 1), a.getRight() - 44, y, 44, 12, Justification::centredRight);
        y += 18;
    };
    const auto gr = processor.bandGrDb();
    bar ("Comp low", gr[0]); bar ("Comp mid", gr[1]); bar ("Comp high", gr[2]);
    bar ("Clipper", processor.clipGrDb()); bar ("Limiter", processor.limiterGrDb());
    y += 6;
    const float c = processor.correlation.load();
    g.setColour (dim); g.setFont (cat::catFont (11.0f, false)); g.drawText ("Correlation", a.getX(), y, 80, 12, Justification::centredLeft);
    auto cr = Rectangle<float> ((float) a.getX() + 82.0f, (float) y + 3.0f, (float) a.getWidth() - 130.0f, 6.0f);
    g.setColour (edge); g.fillRoundedRectangle (cr, 3.0f);
    const float cx = cr.getX() + cr.getWidth() * (c + 1.0f) * 0.5f;
    g.setColour (c < 0.0f ? red : green); g.fillEllipse (cx - 5.0f, cr.getCentreY() - 5.0f, 10.0f, 10.0f);
    g.setColour (textC); g.drawText (String (c, 2), a.getRight() - 44, y, 44, 12, Justification::centredRight);
    y += 30;
    g.setColour (dim); g.setFont (cat::catFont (11.0f, false));
    g.drawFittedText ("LUFS = loudness the way ears hear it. Spotify / YouTube play everything at about -14, so louder masters only get turned down.",
                      Rectangle<int> (a.getX(), y, a.getWidth(), a.getBottom() - y), Justification::topLeft, 6);
}

void MeterPanel::paintScope (Graphics& g, Rectangle<int> a)
{
    // the vectorscope: mono goes straight up, wide spreads sideways, out of phase lies flat
    auto sq = a.removeFromTop (a.getWidth()).reduced (4).toFloat();
    g.setColour (panel2); g.fillEllipse (sq);
    g.setColour (edge); g.drawEllipse (sq, 1.0f);
    g.drawLine (sq.getCentreX(), sq.getY(), sq.getCentreX(), sq.getBottom(), 1.0f);
    g.drawLine (sq.getX(), sq.getCentreY(), sq.getRight(), sq.getCentreY(), 1.0f);
    g.setColour (dim); g.setFont (cat::catFont (10.0f, true));
    g.drawText ("M", (int) sq.getCentreX() - 6, (int) sq.getY() + 2, 12, 12, Justification::centred);
    g.drawText ("L", (int) sq.getX() + 14, (int) sq.getY() + 14, 12, 12, Justification::centred);
    g.drawText ("R", (int) sq.getRight() - 26, (int) sq.getY() + 14, 12, 12, Justification::centred);
    const int pos = processor.ringPos.load();
    const float k = sq.getWidth() * 0.35f;
    for (int i = 0; i < 2048; ++i)
    {
        const int idx = (pos - 2048 + i + MasterCatProcessor::ringSize) % MasterCatProcessor::ringSize;
        const float l = processor.ringL[(size_t) idx], r = processor.ringR[(size_t) idx];
        const float x = sq.getCentreX() + (r - l) * k, y = sq.getCentreY() - (l + r) * k;
        g.setColour (cyan.withAlpha (0.12f + 0.5f * (float) i / 2048.0f));
        g.fillRect (x, y, 1.6f, 1.6f);
    }
    const float c = processor.correlation.load();
    g.setColour (textC); g.setFont (cat::catFont (13.0f, true));
    g.drawText ("Correlation " + String (c, 2), a.removeFromTop (24), Justification::centredLeft);
    g.setColour (dim); g.setFont (cat::catFont (11.0f, false));
    g.drawFittedText ("Up and down = the middle (mono). Wider = more stereo. If it lies flat or the correlation goes below 0, it cancels out in mono (phones!).",
                      a, Justification::topLeft, 5);
}

void MeterPanel::paintSpectrogram (Graphics& g, Rectangle<int> a)
{
    if (spectro.isValid()) g.drawImage (spectro, a.removeFromTop (300).toFloat());
    g.setColour (dim); g.setFont (cat::catFont (11.0f, false));
    g.drawFittedText ("Time runs to the left, high notes at the top. Bright = loud. Bright lines that never move are often resonances.",
                      a.withTrimmedTop (8), Justification::topLeft, 4);
}

void MeterPanel::paintHistory (Graphics& g, Rectangle<int> a)
{
    const float target = processor.target();
    auto hr = a.removeFromTop (200).toFloat();
    g.setColour (panel2); g.fillRoundedRectangle (hr, 4.0f);
    auto yOf = [&] (float l) { return jmap (jlimit (-30.0f, -4.0f, l), -30.0f, -4.0f, hr.getBottom() - 2.0f, hr.getY() + 2.0f); };
    g.setColour (green.withAlpha (0.5f)); g.drawHorizontalLine ((int) yOf (target), hr.getX(), hr.getRight());
    Path p;
    for (size_t i = 0; i < history.size(); ++i)
    {
        const float x = hr.getRight() - (float) (history.size() - 1 - i) * hr.getWidth() / 239.0f;
        if (i == 0) p.startNewSubPath (x, yOf (history[i])); else p.lineTo (x, yOf (history[i]));
    }
    g.setColour (cyan); g.strokePath (p, PathStrokeType (1.5f));
    g.setColour (dim); g.setFont (cat::catFont (10.0f, false));
    g.drawText ("short-term loudness, last 2 minutes", hr.reduced (6, 4).toNearestInt(), Justification::topLeft);
    a.removeFromTop (12);
    // how often each loudness happened (the LRA is the width of the main hill)
    g.setColour (textC); g.setFont (cat::catFont (13.0f, true));
    g.drawText ("LRA " + String (processor.outMeter.range(), 1) + " LU", a.removeFromTop (20), Justification::centredLeft);
    auto hist = a.removeFromTop (150).toFloat();
    g.setColour (panel2); g.fillRoundedRectangle (hist, 4.0f);
    int maxC = 1;
    std::array<int, 40> col {};
    for (int b = 0; b < master::LoudnessMeter::bins; ++b)
    {
        const float l = -70.0f + (b + 0.5f) * 0.1f;
        if (l < -40.0f || l >= 0.0f) continue;
        const int c = (int) ((l + 40.0f));
        col[(size_t) c] += processor.outMeter.shortHist (b);
        maxC = jmax (maxC, col[(size_t) c]);
    }
    for (int c = 0; c < 40; ++c)
    {
        const float h = hist.getHeight() * (float) col[(size_t) c] / (float) maxC;
        g.setColour (std::abs ((float) c - 40.0f - target) < 1.0f ? green : cyan.withAlpha (0.7f));
        g.fillRect (hist.getX() + hist.getWidth() * (float) c / 40.0f, hist.getBottom() - h, hist.getWidth() / 40.0f - 1.0f, h);
    }
    g.setColour (dim); g.setFont (cat::catFont (10.0f, false));
    g.drawText ("-40", hist.toNearestInt().reduced (4), Justification::bottomLeft);
    g.drawText ("0 LUFS", hist.toNearestInt().reduced (4), Justification::bottomRight);
}

//==============================================================================
void ListenButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto b = getLocalBounds().toFloat().reduced (4.0f);
    const float d = jmin (b.getWidth(), b.getHeight());
    const auto c = Rectangle<float> (d, d).withCentre (b.getCentre());
    const auto st = processor.listenState();
    g.setGradientFill (ColourGradient (over ? Colour (0xff243040) : Colour (0xff1c232e), c.getCentreX(), c.getY(), Colour (0xff12161c), c.getCentreX(), c.getBottom(), false));
    g.fillEllipse (c);
    g.setColour (edge); g.drawEllipse (c.reduced (3.0f), 6.0f);
    if (st != MasterCatProcessor::Listen::idle)
    {
        Path ring;
        const float prog = st == MasterCatProcessor::Listen::thinking ? 1.0f : processor.listenProgress();
        ring.addCentredArc (c.getCentreX(), c.getCentreY(), d * 0.5f - 6.0f, d * 0.5f - 6.0f, 0.0f, 0.0f, MathConstants<float>::twoPi * prog, true);
        g.setColour (st == MasterCatProcessor::Listen::thinking ? amber : cyan);
        g.strokePath (ring, PathStrokeType (6.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    else if (down) { g.setColour (cyan.withAlpha (0.3f)); g.fillEllipse (c.reduced (10.0f)); }
    String a = "LISTEN", sub = "play the loudest part";
    if (st == MasterCatProcessor::Listen::listening) { const int secs = (int) (processor.listenProgress() * 20.0f); a = String (secs) + " s"; sub = secs >= 5 ? "click: enough" : "listening ..."; }
    else if (st == MasterCatProcessor::Listen::thinking) { a = "..."; sub = "making A, B, C"; }
    else if (processor.hasSuggestion) sub = "listen again";
    g.setColour (textC); g.setFont (cat::catFont (d * 0.16f, true));
    g.drawText (a, c.withTrimmedBottom (d * 0.12f).toNearestInt(), Justification::centred);
    g.setColour (dim); g.setFont (cat::catFont (10.5f, false));
    g.drawText (sub, c.withTrimmedTop (d * 0.42f).toNearestInt(), Justification::centred);
}

void SnapButton::paintButton (Graphics& g, bool over, bool)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool cur = processor.currentSnap.load() == index, has = processor.snaps[(size_t) index].isValid();
    g.setColour (cur ? cyan.withAlpha (0.3f) : has ? Colour (0xff1f2631) : Colour (0xff151920)); g.fillRoundedRectangle (r, 5.0f);
    g.setColour (cur ? cyan : over ? dim : edge); g.drawRoundedRectangle (r, 5.0f, 1.0f);
    g.setColour (has ? textC : dim); g.setFont (cat::catFont (14.0f, true));
    g.drawText (getName(), r.toNearestInt(), Justification::centred);
}

void SnapButton::mouseUp (const MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    if (e.mods.isPopupMenu()) processor.storeSnap (index);       // right-click: remember the sound now
    else if (processor.snaps[(size_t) index].isValid()) processor.recallSnap (index);
    else processor.storeSnap (index);                            // an empty letter: store into it
    if (auto* p = getParentComponent()) p->repaint();
}

//==============================================================================
int ProblemList::preferredHeight (int width) const
{
    int h = 28;
    for (auto& p : processor.problems) h += 14 * jmax (2, (int) std::ceil (GlyphArrangement::getStringWidth (cat::catFont (11.5f, false), p.text) / (float) (width - 36))) + 14;
    return h;
}

void ProblemList::paint (Graphics& g)
{
    card (g, getLocalBounds(), "PROBLEMS");
    rows.clear();
    int y = 30;
    if (processor.problems.empty())
    {
        g.setColour (dim); g.setFont (cat::catFont (11.5f, false));
        g.drawFittedText (processor.hasSuggestion ? "None found - nice mix!" : "After LISTEN I tell you here what is wrong in the mix (clipping, mono, resonances, harshness ...).",
                          getLocalBounds().reduced (14, 0).withTrimmedTop (y), Justification::topLeft, 4);
        return;
    }
    for (auto& p : processor.problems)
    {
        const int lines = jmax (2, (int) std::ceil (GlyphArrangement::getStringWidth (cat::catFont (11.5f, false), p.text) / (float) (getWidth() - 36)));
        auto r = Rectangle<int> (10, y, getWidth() - 20, lines * 14 + 8);
        const Colour c = p.severity >= 3 ? red : p.severity == 2 ? amber : cyan;
        g.setColour (c.withAlpha (0.1f)); g.fillRoundedRectangle (r.toFloat(), 5.0f);
        g.setColour (c); g.fillRoundedRectangle (r.toFloat().withWidth (4.0f), 2.0f);
        g.setColour (textC); g.setFont (cat::catFont (11.5f, false));
        g.drawFittedText (p.text, r.reduced (10, 4).withTrimmedLeft (2), Justification::topLeft, lines);
        rows.push_back (r);
        y += r.getHeight() + 6;
        if (y > getHeight() - 20) break;
    }
}

void ProblemList::mouseDown (const MouseEvent& e)
{
    for (size_t i = 0; i < rows.size() && i < processor.problems.size(); ++i)
        if (rows[i].contains (e.getPosition()) && processor.problems[i].freq > 0.0f && onShow) onShow (processor.problems[i].freq);
}

//==============================================================================
MasterCatEditor::MasterCatEditor (MasterCatProcessor& p) : processor (p)
{
    for (auto* b : { &roleMaster, &roleTrack })
    {
        styleButton (*b);
        b->setClickingTogglesState (true);
        b->setRadioGroupId (55);
        addAndMakeVisible (*b);
    }
    roleMaster.setTooltip ("MASTER: this Master-Cat masters (put it last on the master bus)");
    roleTrack.setTooltip ("TRACK: this Master-Cat is one track's bubble in the master's MIX view (volume, pan, width, mute, solo)");
    roleMaster.onClick = [this] { if (roleMaster.getToggleState()) processor.apvts.getParameter ("role")->setValueNotifyingHost (0.0f); };
    roleTrack.onClick = [this] { if (roleTrack.getToggleState()) processor.apvts.getParameter ("role")->setValueNotifyingHost (1.0f); };

    addAndMakeVisible (presetBar);
    for (int i = 0; i < 4; ++i)
    {
        snapButtons[(size_t) i] = std::make_unique<SnapButton> (processor, i);
        snapButtons[(size_t) i]->setTooltip ("Snapshot " + String::charToString ((juce_wchar) ('A' + i)) + ": click = listen to this version, right-click = store the sound now here");
        addAndMakeVisible (*snapButtons[(size_t) i]);
    }
    for (auto* b : { &exportB, &importB }) { styleButton (*b); addAndMakeVisible (*b); }
    exportB.setTooltip ("EXPORT: save this master (all settings, snapshots, notes) to a file - for another song or another computer");
    importB.setTooltip ("IMPORT: load a master saved with EXPORT");
    exportB.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Export the master", File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("My master.mastercat"), "*.mastercat");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f != File()) f.withFileExtension ("mastercat").replaceWithText (processor.exportState());
        });
    };
    importB.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Import a master", File::getSpecialLocation (File::userDocumentsDirectory), "*.mastercat");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f.existsAsFile() && ! processor.importState (f.loadFileAsString())) notes.setText ("That file is not a Master-Cat master.");
            refreshNotes();
        });
    };
    addAndMakeVisible (compare);
    compare.setTooltip ("COMPARE: your original mix at the SAME loudness - so you judge the sound, not the volume");

    for (auto* c : { &style, &target }) addAndMakeVisible (*c);
    style.getCombo().setTooltip ("What kind of song: the assistant aims for how that style usually sounds");
    target.getCombo().setTooltip ("How loud: Streaming -14 (Spotify, YouTube turn louder songs down), Loud -9 (club), Gentle -17 (calm)");
    listen.setTooltip ("LISTEN: play the loudest part (the drop / chorus). After 20 s (or click after 5 s) it sets everything, makes 3 versions (A gentle, B, C loud) and tells you why.");
    listen.onClick = [this] { processor.listenButton(); };
    addAndMakeVisible (listen);
    amount.setColours (Colour (0xff1f6f8b), cyan);
    amount.getSlider().setTooltip ("AMOUNT: how much of the master - 0 % = your mix (only louder), 100 % = all of it");
    addAndMakeVisible (amount);
    for (auto* b : { &match, &resetMeters }) { styleButton (*b); addAndMakeVisible (*b); }
    match.setTooltip ("MATCH LOUDNESS: sets GAIN so the integrated loudness hits the target (play the song a while first)");
    match.onClick = [this] { if (! processor.matchLoudness()) notes.setText ("Play the song first, then MATCH (I need to measure it)."); };
    resetMeters.onClick = [this] { processor.resetMeters(); };
    notes.setMultiLine (true, true); notes.setReadOnly (true); notes.setCaretVisible (false); notes.setScrollbarsShown (true);
    notes.setColour (TextEditor::backgroundColourId, panel2); notes.setColour (TextEditor::outlineColourId, edge); notes.setColour (TextEditor::textColourId, textC);
    notes.setFont (cat::catFont (12.0f, false));
    addAndMakeVisible (notes);
    addAndMakeVisible (problemList);
    problemList.onShow = [this] (float f) { viewSpec.triggerClick(); spectrum.highlightFreq = f; spectrum.highlightFrames = 120; };

    addAndMakeVisible (chainStrip);
    chainStrip.onSelect = [this] (int m) { selectModule (m); };
    for (auto* b : { &viewSpec, &viewMix }) { styleButton (*b); b->setClickingTogglesState (true); b->setRadioGroupId (66); addAndMakeVisible (*b); }
    viewSpec.setToggleState (true, dontSendNotification);
    viewSpec.onClick = [this] { spectrum.setVisible (viewSpec.getToggleState()); mix.setVisible (! viewSpec.getToggleState()); };
    viewMix.onClick = [this] { spectrum.setVisible (! viewMix.getToggleState()); mix.setVisible (viewMix.getToggleState()); };
    addAndMakeVisible (spectrum);
    addChildComponent (mix);
    spectrum.onSelectBand = [this] (int k) { if (module != master::EQ) { chainStrip.selected = master::EQ; selectModule (master::EQ); } selectBand (k); };
    addAndMakeVisible (graph);

    for (int k = 0; k < master::numBands; ++k)
    {
        auto& b = bandButtons[(size_t) k];
        b.setButtonText (String (k + 1));
        styleButton (b, bandColour (k));
        b.setClickingTogglesState (true); b.setRadioGroupId (88);
        b.onClick = [this, k] { selectBand (k); };
        addChildComponent (b);
    }
    addAndMakeVisible (meters);

    trackName.setFont (cat::catFont (28.0f, true));
    trackName.setColour (Label::textColourId, textC);
    trackName.setJustificationType (Justification::centred);
    trackName.setEditable (true);
    trackName.onTextChange = [this] { processor.node.setName (trackName.getText()); };
    addChildComponent (trackName);
    for (auto* s : { &tGain, &tPan, &tWidth }) { s->setColours (Colour (0xff1f6f8b), cyan); addChildComponent (*s); }
    for (auto* t : { &tMute, &tSolo }) addChildComponent (*t);

    selectModule (0);
    refreshNotes();
    setSize (designW, designH);
    updateRole();
    startTimerHz (30);
}

MasterCatEditor::~MasterCatEditor() { stopTimer(); }

void MasterCatEditor::selectBand (int k)
{
    band = k;
    spectrum.selected = k;
    bandButtons[(size_t) k].setToggleState (true, dontSendNotification);
    bOn = std::make_unique<cat::ParamToggle> (processor.apvts, bid (k, "On"), "BAND " + String (k + 1) + " ON");
    bType = std::make_unique<cat::ParamCombo> (processor.apvts, bid (k, "Type"), "type", nullptr, 34);
    bMode = std::make_unique<cat::ParamCombo> (processor.apvts, bid (k, "Mode"), "on", nullptr, 22);
    bMode->getCombo().setTooltip ("Stereo: the whole sound. Mid: only the middle (vocal, kick, bass, snare). Side: only the sides (width, reverb, wide synths)");
    bFreq = std::make_unique<cat::LineSlider> (processor.apvts, bid (k, "Freq"), "FREQUENCY");
    bGain = std::make_unique<cat::LineSlider> (processor.apvts, bid (k, "Gain"), "GAIN");
    bQ = std::make_unique<cat::LineSlider> (processor.apvts, bid (k, "Q"), "Q (narrow / wide)");
    for (auto* s : { bFreq.get(), bGain.get(), bQ.get() }) s->setColours (Colour (0xff2b3340), bandColour (k));
    for (Component* c : std::initializer_list<Component*> { bOn.get(), bType.get(), bMode.get(), bFreq.get(), bGain.get(), bQ.get() }) addAndMakeVisible (*c);
    layoutPanel();
}

void MasterCatEditor::selectModule (int m)
{
    module = m;
    chainStrip.selected = m;
    graph.module = m;
    modSliders.clear();
    modOn = std::make_unique<cat::ParamToggle> (processor.apvts, onIds[m], "ON");
    addAndMakeVisible (*modOn);
    struct S { const char* id; const char* cap; const char* tip; };
    std::vector<S> list;
    switch (m)
    {
        case master::Dyn: list = { { "thLow", "LOW THRESH", "above this the lows get squeezed" }, { "thMid", "MID THRESH", "above this the mids get squeezed" },
                                   { "thHigh", "HIGH THRESH", "above this the highs get squeezed" }, { "ratio", "RATIO", "2:1 = 2 dB over the threshold comes out as 1 dB" },
                                   { "speed", "SPEED", "fast = more control, slow = more punch" }, { "xLow", "LOW / MID SPLIT", "where the lows end" },
                                   { "xHigh", "MID / HIGH SPLIT", "where the highs start" } }; break;
        case master::Transient: list = { { "tAttack", "ATTACK", "+ = sharper hits, - = softer" }, { "tSustain", "SUSTAIN", "+ = longer tails (more room), - = tighter" } }; break;
        case master::Sat: list = { { "sat", "DRIVE", "how much tape rounding" } }; break;
        case master::Exciter: list = { { "excite", "AMOUNT", "how much new sparkle" }, { "exciteFreq", "FROM", "the sparkle is made above this frequency" } }; break;
        case master::Imager: list = { { "wLow", "LOWS WIDTH", "0 % = the bass in the middle (MONO BASS) - tight and club-safe" }, { "wMid", "MIDS WIDTH", "100 % = as it is" },
                                      { "wHigh", "HIGHS WIDTH", "a little wider highs sound open and expensive" }, { "ixLow", "LOWS UP TO", "where the lows end" },
                                      { "ixHigh", "HIGHS FROM", "where the highs start" } }; break;
        case master::Clipper: list = { { "clipDb", "HEADROOM", "how far above the ceiling the clipper starts (0 = it does all the work)" },
                                       { "clipSoft", "SOFTNESS", "hard = crisper, soft = smoother" } }; break;
        case 7: list = { { "gain", "GAIN (loudness)", "how much louder before the limiter - this IS the loudness" }, { "ceiling", "CEILING", "the highest the peaks may go (-1 dB is safe for streaming)" },
                         { "release", "RELEASE", "fast = louder, slow = cleaner" } }; break;
        default: break;
    }
    for (auto& s : list)
    {
        auto ls = std::make_unique<cat::LineSlider> (processor.apvts, s.id, s.cap);
        ls->setColours (Colour (0xff2b3340), m == 7 ? amber : cyan);
        ls->getSlider().setTooltip (String (s.cap) + ": " + s.tip);
        addAndMakeVisible (*ls);
        modSliders.push_back (std::move (ls));
    }
    const bool eq = m == master::EQ;
    for (auto& b : bandButtons) b.setVisible (eq);
    for (Component* c : std::initializer_list<Component*> { bOn.get(), bType.get(), bMode.get(), bFreq.get(), bGain.get(), bQ.get() }) if (c != nullptr) c->setVisible (eq);
    graph.setVisible (! eq);
    if (eq) selectBand (band);
    layoutPanel();
    repaint();
}

void MasterCatEditor::layoutPanel()
{
    const auto P = Rectangle<int> (324, 552, 776, 276);
    if (modOn != nullptr) modOn->setBounds (P.getRight() - 74, P.getY() + 10, 60, 24);
    if (module == master::EQ)
    {
        for (int k = 0; k < master::numBands; ++k) bandButtons[(size_t) k].setBounds (P.getX() + 14 + k * 46, P.getY() + 44, 42, 28);
        if (bOn == nullptr) return;
        const int x = P.getX() + 14, y = P.getY() + 84;
        bOn->setBounds (x, y, 140, 28);
        bType->setBounds (x + 150, y, 210, 28);
        bMode->setBounds (x + 370, y, 180, 28);
        bFreq->setBounds (x, y + 50, 240, 42);
        bGain->setBounds (x + 256, y + 50, 240, 42);
        bQ->setBounds (x + 512, y + 50, 234, 42);
        return;
    }
    graph.setBounds (P.getRight() - 330, P.getY() + 44, 316, P.getHeight() - 56);
    const int cols = 2, w = 196, h = 42;
    for (size_t i = 0; i < modSliders.size(); ++i)
        modSliders[i]->setBounds (P.getX() + 14 + (int) (i % cols) * (w + 12), P.getY() + 48 + (int) (i / cols) * (h + 10), w, h);
}

void MasterCatEditor::refreshNotes()
{
    String t;
    if (processor.notes.isEmpty())
        t = "How to master with me:\n\n1. Pick the STYLE and how loud (TARGET).\n2. Play the loudest part of the song.\n"
            "3. Press LISTEN. I set everything, make 3 versions (snapshots A gentle, B, C loud) and write here what I did and why.\n"
            "4. AMOUNT: less if it is too much. COMPARE: your original at the same loudness.\n5. Click a module in the chain to change it by hand, drag it to change the order.";
    else
        for (auto& n : processor.notes) t << "- " << n << "\n\n";
    notes.setText (t, false);
    lastNotesHash = processor.notes.joinIntoString ("|").hashCode();
}

void MasterCatEditor::updateRole()
{
    const bool track = processor.isTrack();
    lastTrack = track;
    roleMaster.setToggleState (! track, dontSendNotification);
    roleTrack.setToggleState (track, dontSendNotification);
    for (Component* c : std::initializer_list<Component*> { &presetBar, &exportB, &importB, &compare, &style, &target, &listen, &amount, &match, &resetMeters, &notes,
                                                             &problemList, &chainStrip, &viewSpec, &viewMix, &meters })
        c->setVisible (! track);
    for (auto& s : snapButtons) s->setVisible (! track);
    spectrum.setVisible (! track && viewSpec.getToggleState());
    mix.setVisible (! track && viewMix.getToggleState());
    if (track)
    {
        graph.setVisible (false);
        for (auto& b : bandButtons) b.setVisible (false);
        for (Component* c : std::initializer_list<Component*> { bOn.get(), bType.get(), bMode.get(), bFreq.get(), bGain.get(), bQ.get(), modOn.get() }) if (c != nullptr) c->setVisible (false);
        for (auto& s : modSliders) s->setVisible (false);
    }
    else selectModule (module);
    for (Component* c : std::initializer_list<Component*> { &trackName, &tGain, &tPan, &tWidth, &tMute, &tSolo }) c->setVisible (track);
    trackName.setText (processor.node.getName(), dontSendNotification);
    repaint();
}

void MasterCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (textC); g.setFont (cat::catFont (20.0f, true));
    g.drawText ("MASTER-CAT", 18, 14, 160, 28, Justification::centredLeft);
    if (processor.isTrack())
    {
        auto r = Rectangle<int> (330, 140, 700, 520);
        card (g, r, "TRACK");
        g.setColour (dim); g.setFont (cat::catFont (13.0f, false));
        g.drawFittedText ("This Master-Cat is a TRACK: it only sets this track's volume, pan and width.\n"
                          "Open the Master-Cat on your master bus and click MIX: this track is a bubble there - drag it around to balance the whole mix.\n"
                          "(The name comes from your DAW; click it to change it.)", r.reduced (30).withTrimmedTop (330), Justification::centredTop, 5);
        const float lvl = processor.node.level.load();
        auto m = Rectangle<float> ((float) r.getX() + 30.0f, (float) r.getY() + 300.0f, (float) r.getWidth() - 60.0f, 8.0f);
        g.setColour (edge); g.fillRoundedRectangle (m, 4.0f);
        g.setColour (cyan); g.fillRoundedRectangle (m.withWidth (m.getWidth() * lvl), 4.0f);
        return;
    }
    card (g, { 12, 60, 300, 290 }, "ASSISTANT");
    card (g, { 324, 552, 776, 276 }, module < 7 ? master::moduleNames()[module] : String ("LIMITER"));
    g.setColour (dim); g.setFont (cat::catFont (11.0f, false));
    g.drawText (moduleHelp[jlimit (0, 7, module)], 324 + 14, 552 + 24, 680, 14, Justification::centredLeft);
}

void MasterCatEditor::resized()
{
    roleMaster.setBounds (180, 16, 80, 26);
    roleTrack.setBounds (262, 16, 70, 26);
    presetBar.setBounds (350, 13, 380, 32);
    for (int i = 0; i < 4; ++i) snapButtons[(size_t) i]->setBounds (744 + i * 34, 15, 30, 28);
    exportB.setBounds (888, 16, 74, 26);
    importB.setBounds (966, 16, 74, 26);
    compare.setBounds (1110, 16, 238, 26);

    style.setBounds (24, 82, 276, 28);
    target.setBounds (24, 114, 276, 28);
    listen.setBounds (22, 148, 124, 124);
    amount.setBounds (156, 158, 144, 40);
    match.setBounds (156, 206, 144, 28);
    resetMeters.setBounds (156, 240, 144, 26);
    notes.setBounds (12, 356, 300, 250);
    problemList.setBounds (12, 612, 300, 216);

    chainStrip.setBounds (324, 60, 776, 50);
    viewSpec.setBounds (324, 116, 140, 26);
    viewMix.setBounds (468, 116, 140, 26);
    spectrum.setBounds (324, 146, 776, 398);
    mix.setBounds (324, 146, 776, 398);
    meters.setBounds (1110, 60, 238, 768);
    layoutPanel();

    trackName.setBounds (360, 190, 640, 44);
    tGain.setBounds (370, 260, 300, 44);
    tPan.setBounds (690, 260, 300, 44);
    tWidth.setBounds (370, 330, 300, 44);
    tMute.setBounds (690, 338, 140, 28);
    tSolo.setBounds (850, 338, 140, 28);
}

void MasterCatEditor::timerCallback()
{
    if (processor.isTrack() != lastTrack) updateRole();
    if (processor.isTrack()) { repaint(); return; }
    processor.poll();
    const auto st = processor.listenState();
    if (processor.notes.joinIntoString ("|").hashCode() != lastNotesHash || (st != lastState && st == MasterCatProcessor::Listen::idle)) { refreshNotes(); problemList.repaint(); }
    if (st == MasterCatProcessor::Listen::listening && lastState != st) notes.setText ("Listening ... keep the song playing (the loudest part is best).", false);
    lastState = st;
    listen.repaint();
    for (auto& s : snapButtons) s->repaint();
    if (spectrum.isVisible()) spectrum.tick();
    if (mix.isVisible()) mix.repaint();
    chainStrip.repaint();
    if (graph.isVisible()) graph.repaint();
    meters.tick();
}
