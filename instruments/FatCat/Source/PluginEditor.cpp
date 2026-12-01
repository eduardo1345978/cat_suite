#include "PluginEditor.h"
#include <complex>

using namespace juce;

namespace
{
constexpr int designW = 1320, designH = 898;
const Colour body (0xff1d1c1f), body2 (0xff2a282d), panelC (0xff242226), edgeC (0xff3b383f), orange (0xffff7a1a), amber (0xffffb347),
             cream (0xfff1e9dc), dim (0xff9a9298), oledBg (0xff05070a), oledInk (0xff8ff7ff), pinkC (0xffff4f8b), green (0xff7dff8a);

const char* dstShort[] = { "", "PIT", "AWV", "ATM", "ASH", "BTM", "BSH", "CUT", "RES", "AMP", "PAN", "RATE", "DET", "NOI" };
const char* srcShort[] = { "", "LFO1", "LFO2", "ENV2", "CYC", "VEL", "KEY", "WHEEL", "PRESS", "RAND", "SEQ" };

String noteName (int n)
{
    static const char* names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return String (names[((n % 12) + 12) % 12]) + String (n / 12 - 1);
}

void screws (Graphics& g, Rectangle<float> r)
{
    for (auto p : { r.getTopLeft() + Point<float> (7, 7), r.getTopRight() + Point<float> (-7, 7), r.getBottomLeft() + Point<float> (7, -7), r.getBottomRight() + Point<float> (-7, -7) })
    {
        g.setColour (Colour (0xff4a464e)); g.fillEllipse (p.x - 3, p.y - 3, 6, 6);
        g.setColour (Colour (0xff141316)); g.drawLine (p.x - 2, p.y, p.x + 2, p.y, 1.0f);
    }
}
}

//==============================================================================
void OledView::refresh()
{
    auto s = processor.settings();
    processor.engine.drawCycle (s.a, waveA);
    processor.engine.drawCycle (s.b, waveB);
    const int pos = processor.engine.scopePos.load();
    for (int i = 0; i < 256; ++i) scope[(size_t) i] = processor.engine.scope[(size_t) ((pos - 256 + i + 512) % 512)].load();
    ++frame;
    repaint();
}

void OledView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff0e0d10)); g.fillRoundedRectangle (r, 8.0f);
    auto screen = r.reduced (8.0f);
    g.setColour (oledBg); g.fillRoundedRectangle (screen, 5.0f);
    g.setColour (oledInk.withAlpha (0.08f));
    for (float y = screen.getY(); y < screen.getBottom(); y += 3.0f) g.drawHorizontalLine ((int) y, screen.getX(), screen.getRight());

    auto in = screen.reduced (10.0f, 8.0f);
    // the patch name and where it is from
    const int cur = processor.currentPreset.load();
    String name = processor.patchName.isNotEmpty() ? processor.patchName
                : (cur >= 0 ? String (FatCatProcessor::presets()[(size_t) cur].name) : String ("Init"));
    String cat = processor.patchName.isNotEmpty() ? "RANDOM" : (cur >= 0 ? fat::categoryNames()[FatCatProcessor::presets()[(size_t) cur].category].toUpperCase() : String ("-"));
    g.setFont (cat::lcdFont (17.0f)); g.setColour (oledInk.withAlpha (0.6f));
    g.drawText (cat + (cur >= 0 && processor.patchName.isEmpty() ? "  #" + String (cur + 1) : String()), in.removeFromTop (16.0f), Justification::centredLeft);
    g.setFont (cat::lcdFont (30.0f)); g.setColour (oledInk);
    g.drawText (name.toUpperCase(), in.removeFromTop (28.0f), Justification::centredLeft);
    in.removeFromTop (4.0f);

    // the two oscillators, side by side
    auto waves = in.removeFromTop (in.getHeight() * 0.48f);
    auto drawWave = [&g] (Rectangle<float> box, const std::array<float, 128>& w, Colour col, const String& label, float level)
    {
        g.setColour (col.withAlpha (0.18f)); g.drawRoundedRectangle (box, 3.0f, 1.0f);
        g.setFont (cat::lcdFont (14.0f)); g.setColour (col.withAlpha (0.8f));
        g.drawText (label, box.reduced (4.0f, 1.0f), Justification::topLeft);
        float peak = 0.001f; for (auto v : w) peak = jmax (peak, std::abs (v));
        Path p;
        for (int i = 0; i < 128; ++i)
        {
            const float x = box.getX() + 4.0f + (box.getWidth() - 8.0f) * (float) i / 127.0f;
            const float y = box.getCentreY() + 6.0f - w[(size_t) i] / peak * (box.getHeight() * 0.36f);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (col.withAlpha (level > 0.01f ? 1.0f : 0.25f));
        g.strokePath (p, PathStrokeType (1.8f));
    };
    auto s = processor.settings();
    drawWave (waves.removeFromLeft (waves.getWidth() * 0.5f - 3.0f), waveA, oledInk, "A " + fat::oscTypeNames()[s.a.type].toUpperCase(), s.a.level);
    waves.removeFromLeft (6.0f);
    drawWave (waves, waveB, amber, "B " + fat::oscTypeNames()[s.b.type].toUpperCase(), s.b.level);
    in.removeFromTop (6.0f);

    // the output scope
    auto sc = in.removeFromTop (in.getHeight() - 18.0f);
    g.setColour (oledInk.withAlpha (0.12f)); g.drawHorizontalLine ((int) sc.getCentreY(), sc.getX(), sc.getRight());
    Path p;
    for (int i = 0; i < 256; ++i)
    {
        const float x = sc.getX() + sc.getWidth() * (float) i / 255.0f;
        const float y = sc.getCentreY() - jlimit (-1.0f, 1.0f, scope[(size_t) i] * 1.6f) * sc.getHeight() * 0.48f;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (green.withAlpha (0.9f)); g.strokePath (p, PathStrokeType (1.3f));

    // the lights: LFO 1, LFO 2, CYC, voices, the sequencer step
    g.setFont (cat::lcdFont (15.0f));
    auto lights = in;
    auto light = [&] (const String& t, float v, Colour col)
    {
        auto b = lights.removeFromLeft (70.0f);
        g.setColour (col.withAlpha (0.25f + 0.75f * jlimit (0.0f, 1.0f, std::abs (v))));
        g.fillEllipse (b.getX(), b.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setColour (oledInk.withAlpha (0.7f)); g.drawText (t, b.withTrimmedLeft (12.0f), Justification::centredLeft);
    };
    light ("LFO1", processor.engine.lfo1Now.load(), pinkC);
    light ("LFO2", processor.engine.lfo2Now.load(), pinkC);
    light ("CYC", processor.engine.cycNow.load(), amber);
    g.setColour (oledInk.withAlpha (0.7f));
    const int sp = processor.engine.seqPos.load();
    g.drawText ("VOICES " + String (processor.engine.voicesActive.load()) + (sp >= 0 ? "   STEP " + String (sp + 1) : String()), lights, Justification::centredRight);
}

//==============================================================================
MatrixView::MatrixView (FatCatProcessor& p) : processor (p)
{
    setTooltip ("MOD MATRIX: rows = what moves (sources), columns = what gets moved (targets). Click a dot = connect, drag up / down = how much "
                "(+ or -), right-click = disconnect. 8 connections at most.");
}

float MatrixView::get (const String& id) const { return processor.apvts.getRawParameterValue (id)->load(); }
void MatrixView::set (const String& id, float v)
{
    if (auto* prm = processor.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

Rectangle<float> MatrixView::cell (int src, int dst) const
{
    const float left = 50.0f, top = 18.0f;
    const float cw = ((float) getWidth() - left) / (float) (fat::numDests - 1), ch = ((float) getHeight() - top) / (float) (fat::numSources - 1);
    return { left + (float) (dst - 1) * cw, top + (float) (src - 1) * ch, cw, ch };
}

bool MatrixView::cellAt (Point<float> p, int& src, int& dst) const
{
    for (src = 1; src < fat::numSources; ++src)
        for (dst = 1; dst < fat::numDests; ++dst)
            if (cell (src, dst).contains (p)) return true;
    return false;
}

int MatrixView::slotFor (int src, int dst) const
{
    for (int k = 0; k < fat::numSlots; ++k)
        if (roundToInt (get (FatCatProcessor::slotId (k, "src"))) == src && roundToInt (get (FatCatProcessor::slotId (k, "dst"))) == dst) return k;
    return -1;
}

void MatrixView::paint (Graphics& g)
{
    g.setFont (cat::catFont (10.0f, true));
    for (int d = 1; d < fat::numDests; ++d)
    {
        g.setColour (dim);
        g.drawText (dstShort[d], cell (1, d).withY (0).withHeight (16.0f), Justification::centred);
    }
    for (int s = 1; s < fat::numSources; ++s)
    {
        g.setColour (dim);
        g.drawText (srcShort[s], Rectangle<float> (0, cell (s, 1).getY(), 48.0f, cell (s, 1).getHeight()), Justification::centredLeft);
        for (int d = 1; d < fat::numDests; ++d)
        {
            auto c = cell (s, d);
            const int k = slotFor (s, d);
            const float amt = k >= 0 ? get (FatCatProcessor::slotId (k, "amt")) : 0.0f;
            const auto ctr = c.getCentre();
            if (k < 0)
            {
                g.setColour (Colour (0xff4a464e)); g.fillEllipse (ctr.x - 2.0f, ctr.y - 2.0f, 4.0f, 4.0f);
                continue;
            }
            const float rad = 3.5f + std::abs (amt) * jmin (c.getWidth(), c.getHeight()) * 0.32f;
            const Colour col = amt >= 0.0f ? orange : Colour (0xff4fc3ff);
            g.setColour (col.withAlpha (0.25f)); g.fillEllipse (ctr.x - rad - 2, ctr.y - rad - 2, rad * 2 + 4, rad * 2 + 4);
            g.setColour (col); g.fillEllipse (ctr.x - rad, ctr.y - rad, rad * 2, rad * 2);
            g.setColour (Colours::black); g.setFont (cat::catFont (9.0f, true));
            g.drawText (String (k + 1), c, Justification::centred);
        }
    }
}

void MatrixView::mouseDown (const MouseEvent& e)
{
    dragSlot = -1;
    int s, d;
    if (! cellAt (e.position, s, d)) return;
    int k = slotFor (s, d);
    if (e.mods.isPopupMenu())
    {
        if (k >= 0) { set (FatCatProcessor::slotId (k, "src"), 0); set (FatCatProcessor::slotId (k, "dst"), 0); set (FatCatProcessor::slotId (k, "amt"), 0); }
        repaint();
        return;
    }
    if (k < 0)
    {
        for (int j = 0; j < fat::numSlots && k < 0; ++j)
            if (roundToInt (get (FatCatProcessor::slotId (j, "src"))) == 0 || roundToInt (get (FatCatProcessor::slotId (j, "dst"))) == 0) k = j;
        if (k < 0) return;   // all 8 used
        set (FatCatProcessor::slotId (k, "src"), (float) s);
        set (FatCatProcessor::slotId (k, "dst"), (float) d);
        set (FatCatProcessor::slotId (k, "amt"), d == fat::DstPitch ? 0.05f : 0.4f);
    }
    dragSlot = k;
    dragStart = get (FatCatProcessor::slotId (k, "amt"));
    repaint();
}

void MatrixView::mouseDrag (const MouseEvent& e)
{
    if (dragSlot < 0) return;
    set (FatCatProcessor::slotId (dragSlot, "amt"), jlimit (-1.0f, 1.0f, dragStart - (float) e.getDistanceFromDragStartY() / 120.0f));
    repaint();
}

//==============================================================================
SeqView::SeqView (FatCatProcessor& p) : processor (p)
{
    setTooltip ("SEQUENCER (set ARP/SEQ to Sequencer, hold a key - it transposes): drag a step up / down = its note, "
                "bottom light = step on / off, top light = accent, the thin lane = SEQ LANE modulation (route it in the matrix).");
}

int SeqView::stepAt (float x) const { return jlimit (0, fat::numSteps - 1, (int) (x / ((float) getWidth() / (float) fat::numSteps))); }

void SeqView::paint (Graphics& g)
{
    const float w = (float) getWidth() / (float) fat::numSteps, h = (float) getHeight();
    const int len = processor.engine.seqLength.load(), pos = processor.engine.seqPos.load();
    for (int i = 0; i < fat::numSteps; ++i)
    {
        auto& st = processor.engine.steps[(size_t) i];
        Rectangle<float> col (i * w + 2.0f, 0.0f, w - 4.0f, h);
        const bool inLen = i < len;
        g.setColour ((i / 4) % 2 == 0 ? Colour (0xff1a191c) : Colour (0xff201e23));
        g.fillRoundedRectangle (col, 3.0f);
        if (i == pos) { g.setColour (orange.withAlpha (0.25f)); g.fillRoundedRectangle (col, 3.0f); }
        // the note: a bar from the middle
        auto noteArea = col.withTrimmedTop (16.0f).withTrimmedBottom (34.0f);
        const float mid = noteArea.getCentreY(), unit = noteArea.getHeight() / 50.0f;
        const int n = st.note.load();
        const float y = mid - (float) n * unit;
        g.setColour ((st.on.load() && inLen ? orange : dim).withAlpha (inLen ? 1.0f : 0.3f));
        g.fillRect (Rectangle<float> (col.getX() + 3.0f, jmin (y, mid) - 1.5f, col.getWidth() - 6.0f, std::abs (y - mid) + 3.0f));
        g.setFont (cat::catFont (9.5f, true)); g.setColour (cream.withAlpha (inLen ? 0.8f : 0.3f));
        g.drawText ((n > 0 ? "+" : "") + String (n), col.withHeight (14.0f).translated (0, 14.0f), Justification::centred);
        // accent (top), on (bottom), mod lane
        auto acc = col.withHeight (10.0f).reduced (4.0f, 1.0f);
        g.setColour (st.accent.load() ? pinkC : Colour (0xff3a373e)); g.fillRoundedRectangle (acc, 2.0f);
        auto on = Rectangle<float> (col.getX() + 4.0f, h - 30.0f, col.getWidth() - 8.0f, 10.0f);
        g.setColour (st.on.load() ? (i == pos ? cream : orange) : Colour (0xff3a373e)); g.fillRoundedRectangle (on, 2.0f);
        auto lane = Rectangle<float> (col.getX() + 3.0f, h - 16.0f, col.getWidth() - 6.0f, 14.0f);
        g.setColour (Colour (0xff121114)); g.fillRect (lane);
        const float m = st.mod.load();
        g.setColour (green.withAlpha (0.8f));
        g.fillRect (m >= 0 ? lane.withTrimmedTop (lane.getHeight() * 0.5f * (1.0f - m)).withHeight (lane.getHeight() * 0.5f * m)
                           : lane.withTrimmedTop (lane.getHeight() * 0.5f).withHeight (lane.getHeight() * 0.5f * -m));
    }
}

void SeqView::edit (const MouseEvent& e, bool first)
{
    const int i = stepAt (e.position.x);
    auto& st = processor.engine.steps[(size_t) i];
    const float h = (float) getHeight();
    if (first)
    {
        if (e.position.y < 12.0f) { st.accent = ! st.accent.load(); dragMode = 0; repaint(); return; }
        if (e.position.y > h - 32.0f && e.position.y < h - 18.0f) { st.on = ! st.on.load(); dragMode = 0; repaint(); return; }
        dragMode = e.position.y >= h - 18.0f ? 2 : 1;
    }
    if (dragMode == 1)
    {
        const float top = 16.0f, bottom = h - 34.0f, mid = (top + bottom) * 0.5f, unit = (bottom - top) / 50.0f;
        st.note = jlimit (-24, 24, roundToInt ((mid - e.position.y) / unit));
        st.on = true;
    }
    if (dragMode == 2) st.mod = jlimit (-1.0f, 1.0f, ((h - 9.0f) - e.position.y) / 7.0f);
    repaint();
}

void SeqView::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { auto& st = processor.engine.steps[(size_t) stepAt (e.position.x)]; st.note = 0; st.mod = 0.0f; repaint(); return; }
    edit (e, true);
}
void SeqView::mouseDrag (const MouseEvent& e) { if (dragMode != 0) edit (e, false); }

//==============================================================================
void TouchStrip::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff0f0e11)); g.fillRoundedRectangle (r, 6.0f);
    const float t = processor.engine.touch.load();
    ColourGradient grad (orange.withAlpha (0.1f), r.getX(), 0, orange, r.getRight(), 0, false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (r.reduced (3.0f).withWidth ((r.getWidth() - 6.0f) * t), 4.0f);
    g.setColour (edgeC); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    g.setColour (cream.withAlpha (0.6f)); g.setFont (cat::catFont (10.0f, true));
    g.drawText ("TOUCH", r, Justification::centred);
}
void TouchStrip::mouseDrag (const MouseEvent& e) { processor.engine.touch = jlimit (0.0f, 1.0f, e.position.x / (float) getWidth()); repaint(); }
void TouchStrip::mouseUp (const MouseEvent&) { processor.engine.touch = 0.0f; repaint(); }


//==============================================================================
void FatLaf::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& sl)
{
    const auto col = sl.findColour (Slider::rotarySliderFillColourId);
    const float d = (float) jmin (w, h) - 6.0f;
    const Point<float> c ((float) x + (float) w * 0.5f, (float) y + (float) h * 0.5f);
    const float r = d * 0.5f, ang = start + pos * (end - start);
    // the scale: 11 ticks round the knob
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (float) i / 10.0f * (end - start);
        g.setColour (Colour (0xff57525c));
        g.drawLine (c.x + std::sin (a) * (r + 1.0f), c.y - std::cos (a) * (r + 1.0f), c.x + std::sin (a) * (r + 3.5f), c.y - std::cos (a) * (r + 3.5f), 1.0f);
    }
    // the track and the value arc (from the middle for knobs that go - / +)
    const bool bipolar = sl.getMinimum() < 0.0 && sl.getMaximum() > 0.0;
    const float from = bipolar ? (start + end) * 0.5f : start;
    Path track; track.addCentredArc (c.x, c.y, r - 2.0f, r - 2.0f, 0, start, end, true);
    g.setColour (Colour (0xff141316)); g.strokePath (track, PathStrokeType (3.5f, PathStrokeType::curved, PathStrokeType::rounded));
    Path arc; arc.addCentredArc (c.x, c.y, r - 2.0f, r - 2.0f, 0, jmin (from, ang), jmax (from, ang), true);
    g.setColour (col.withAlpha (0.3f)); g.strokePath (arc, PathStrokeType (7.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (col); g.strokePath (arc, PathStrokeType (3.5f, PathStrokeType::curved, PathStrokeType::rounded));
    // the cap: shadow, knurled rim, a slightly lit top
    const float cr = r - 7.0f;
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillEllipse (c.x - cr, c.y - cr + 2.0f, cr * 2, cr * 2);
    g.setGradientFill (ColourGradient (Colour (0xff4a4650), c.x, c.y - cr, Colour (0xff1c1b1f), c.x, c.y + cr, false));
    g.fillEllipse (c.x - cr, c.y - cr, cr * 2, cr * 2);
    g.setColour (Colour (0xff111013));
    for (int i = 0; i < 24; ++i)
    {
        const float a = (float) i / 24.0f * MathConstants<float>::twoPi;
        g.drawLine (c.x + std::sin (a) * (cr - 2.0f), c.y - std::cos (a) * (cr - 2.0f), c.x + std::sin (a) * cr, c.y - std::cos (a) * cr, 1.0f);
    }
    const float tr = cr * 0.72f;
    g.setGradientFill (ColourGradient (Colour (0xff3d3a42), c.x, c.y - tr, Colour (0xff262429), c.x, c.y + tr, false));
    g.fillEllipse (c.x - tr, c.y - tr, tr * 2, tr * 2);
    // the pointer
    g.setColour (Colour (0xfff1e9dc));
    g.drawLine (c.x + std::sin (ang) * cr * 0.25f, c.y - std::cos (ang) * cr * 0.25f, c.x + std::sin (ang) * (cr - 1.5f), c.y - std::cos (ang) * (cr - 1.5f), 2.2f);
}

void FatLaf::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (Colour (0xff141316)); g.fillRoundedRectangle (r, 4.0f);
    g.setColour (box.hasKeyboardFocus (false) ? orange : edgeC); g.drawRoundedRectangle (r, 4.0f, 1.0f);
    Path arrow; const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (orange); g.fillPath (arrow);
}

//==============================================================================
void EnvView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff121114)); g.fillRoundedRectangle (r, 4.0f);
    auto get = [this] (const char* k) { return processor.apvts.getRawParameterValue (pre + k)->load(); };
    auto secs = [] (float x, float mx) { return 0.001f + x * x * mx; };
    const float a = secs (get ("A"), 8.0f), d = secs (get ("D"), 8.0f), sus = get ("S"), rel = secs (get ("R"), 10.0f);
    const float hold = 0.25f * (a + d + rel) + 0.05f;           // how long the key stays down, in the picture
    const float total = a + d + hold + rel;
    auto in = r.reduced (6.0f, 5.0f);
    auto X = [&] (float t) { return in.getX() + in.getWidth() * std::sqrt (t / total); };   // a square-root time axis: short attacks stay visible
    auto Y = [&] (float v) { return in.getBottom() - in.getHeight() * v; };
    Path p;
    p.startNewSubPath (X (0), Y (0));
    p.lineTo (X (a), Y (1));
    for (int i = 1; i <= 20; ++i) { const float t = d * (float) i / 20.0f; p.lineTo (X (a + t), Y (sus + (1.0f - sus) * std::exp (-4.0f * t / d))); }
    p.lineTo (X (a + d + hold), Y (sus));
    for (int i = 1; i <= 20; ++i) { const float t = rel * (float) i / 20.0f; p.lineTo (X (a + d + hold + t), Y (sus * std::exp (-5.0f * t / rel))); }
    Path fill (p); fill.lineTo (X (total), Y (0)); fill.closeSubPath();
    g.setGradientFill (ColourGradient (col.withAlpha (0.35f), 0, in.getY(), col.withAlpha (0.02f), 0, in.getBottom(), false));
    g.fillPath (fill);
    g.setColour (col); g.strokePath (p, PathStrokeType (1.8f));
    g.setColour (dim.withAlpha (0.6f)); g.setFont (cat::catFont (9.0f, true));
    g.drawText ("KEY UP", Rectangle<float> (X (a + d + hold) - 20.0f, in.getY(), 40.0f, 10.0f), Justification::centred);
    g.drawVerticalLine ((int) X (a + d + hold), in.getY() + 11.0f, in.getBottom());
}

void FilterView::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff121114)); g.fillRoundedRectangle (r, 4.0f);
    auto get = [this] (const char* k) { return processor.apvts.getRawParameterValue (k)->load(); };
    const float fc = 20.0f * std::pow (2.0f, get ("cutoff") * 10.0f), reso = get ("reso");
    const int type = roundToInt (get ("fType"));
    auto in = r.reduced (4.0f);
    // grid: 100 Hz, 1 kHz, 10 kHz
    g.setColour (Colour (0xff222025));
    for (float f : { 100.0f, 1000.0f, 10000.0f }) { const float x = in.getX() + in.getWidth() * std::log2 (f / 20.0f) / 10.0f; g.drawVerticalLine ((int) x, in.getY(), in.getBottom()); }
    Path p;
    for (int i = 0; i <= 120; ++i)
    {
        const float f = 20.0f * std::pow (2.0f, 10.0f * (float) i / 120.0f);
        const std::complex<float> s (0.0f, f / fc);
        std::complex<float> h;
        if (type == 0) h = 1.0f / (std::pow (1.0f + s, 4.0f) + reso * 3.9f) * (1.0f + reso * 0.8f);
        else
        {
            const float K = 2.0f - 1.95f * reso;
            const auto den = s * s + K * s + 1.0f;
            h = type == 2 ? K * s / den : type == 3 ? s * s / den : type == 4 ? (s * s + 1.0f) / den : 1.0f / den;
        }
        const float db = jlimit (-36.0f, 18.0f, 20.0f * std::log10 (std::abs (h) + 1e-6f));
        const float x = in.getX() + in.getWidth() * (float) i / 120.0f, y = in.getY() + in.getHeight() * (18.0f - db) / 54.0f;
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    Path fill (p); fill.lineTo (in.getRight(), in.getBottom()); fill.lineTo (in.getX(), in.getBottom()); fill.closeSubPath();
    g.setGradientFill (ColourGradient (orange.withAlpha (0.35f), 0, in.getY(), orange.withAlpha (0.02f), 0, in.getBottom(), false));
    g.fillPath (fill);
    g.setColour (orange); g.strokePath (p, PathStrokeType (1.8f));
    g.setColour (dim); g.setFont (cat::catFont (9.0f, true));
    g.drawText (fc < 1000.0f ? String (roundToInt (fc)) + " Hz" : String (fc / 1000.0f, 1) + " kHz", in.removeFromTop (11.0f), Justification::topRight);
}

void OutMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff121114)); g.fillRoundedRectangle (r, 3.0f);
    auto bar = r.reduced (3.0f);
    auto toX = [&] (float lin) { const float db = Decibels::gainToDecibels (lin, -48.0f); return bar.getWidth() * (db + 48.0f) / 48.0f; };
    const int segs = 24;
    for (int i = 0; i < segs; ++i)
    {
        const float x0 = bar.getX() + bar.getWidth() * (float) i / segs;
        const bool lit = x0 - bar.getX() < toX (shown);
        const Colour c = i >= segs - 2 ? Colour (0xffff3b3b) : i >= segs - 6 ? amber : green;
        g.setColour (lit ? c : c.withAlpha (0.12f));
        g.fillRect (x0 + 0.5f, bar.getY(), bar.getWidth() / segs - 1.5f, bar.getHeight());
    }
    g.setColour (cream); g.fillRect (bar.getX() + toX (hold) - 1.0f, bar.getY(), 2.0f, bar.getHeight());
}

static String getFactoryName (int i) { return fat::categoryNames()[FatCatProcessor::presets()[(size_t) i].category] + ": " + FatCatProcessor::presets()[(size_t) i].name; }

//==============================================================================
StringArray PresetBrowser::tagNames() { return { "Dark", "Bright", "Hard", "Soft", "Wide", "Lo-Fi", "Moving", "Mono", "Chord", "Arp" }; }

StringArray PresetBrowser::tagsFor (const std::vector<std::pair<String, float>>& values)
{
    // the tags come from the sound's own settings - nobody has to tag 100 presets by hand
    auto get = [&values] (const char* id, float def) { float v = def; for (auto& [k, x] : values) if (k == id) v = x; return v; };
    StringArray t;
    const float cut = get ("cutoff", 0.7f) + get ("macroBright", 0.0f) * 0.35f;
    if (cut < 0.42f) t.add ("Dark");
    if (cut > 0.78f || get ("eqHigh", 0.0f) > 3.0f) t.add ("Bright");
    if (get ("fDrive", 0.2f) > 0.45f || get ("fxDrive", 0.0f) > 0.25f || get ("reso", 0.2f) > 0.7f) t.add ("Hard");
    if (get ("aA", 0.03f) > 0.2f) t.add ("Soft");
    if (get ("unison", 1.0f) >= 3.0f || get ("chorus", 0.2f) > 0.45f || get ("macroFat", 0.0f) > 0.3f || get ("macroSpace", 0.0f) > 0.3f) t.add ("Wide");
    if (get ("crush", 0.0f) > 0.1f || get ("tape", 0.0f) > 0.2f || get ("aType", 0.0f) == 7.0f) t.add ("Lo-Fi");
    if (get ("m2src", 0.0f) > 0.0f || get ("macroMotion", 0.0f) > 0.2f || get ("phaser", 0.0f) > 0.2f) t.add ("Moving");
    if (get ("voiceMode", 0.0f) > 0.5f) t.add ("Mono");
    if (get ("chord", 0.0f) > 0.5f) t.add ("Chord");
    if (get ("arpMode", 0.0f) > 0.5f) t.add ("Arp");
    return t;
}

PresetBrowser::PresetBrowser (FatCatProcessor& p) : processor (p)
{
    auto chip = [this] (OwnedArray<TextButton>& arr, const String& text)
    {
        auto* b = arr.add (new TextButton (text));
        b->setClickingTogglesState (false);
        b->setColour (TextButton::buttonColourId, Colour (0xff2a282d));
        b->setColour (TextButton::buttonOnColourId, orange);
        b->setColour (TextButton::textColourOffId, cream);
        b->setColour (TextButton::textColourOnId, Colours::black);
        addAndMakeVisible (b);
        return b;
    };
    auto* allChip = chip (catChips, "ALL");
    allChip->onClick = [this] { category = -1; refresh(); };
    for (int i = 0; i < 8; ++i) chip (catChips, fat::categoryNames()[i].toUpperCase())->onClick = [this, i] { category = category == i ? -1 : i; refresh(); };
    chip (catChips, String::fromUTF8 ("\xe2\x98\x85 FAVOURITES"))->onClick = [this] { category = category == 8 ? -1 : 8; refresh(); };
    chip (catChips, "YOURS")->onClick = [this] { category = category == 9 ? -1 : 9; refresh(); };
    for (auto& t : tagNames())
        chip (tagChips, t)->onClick = [this, t] { if (activeTags.contains (t)) activeTags.removeString (t); else activeTags.add (t); refresh(); };

    for (auto* ed : { &search, &saveName })
    {
        ed->setColour (TextEditor::backgroundColourId, Colour (0xff141316));
        ed->setColour (TextEditor::outlineColourId, edgeC);
        ed->setColour (TextEditor::focusedOutlineColourId, orange);
        ed->setColour (TextEditor::textColourId, cream);
        ed->setFont (cat::catFont (15.0f, false));
        addAndMakeVisible (ed);
    }
    search.setTextToShowWhenEmpty ("search...  (name, category or tag)", dim);
    search.onTextChange = [this] { refresh(); };
    saveName.setTextToShowWhenEmpty ("name of your sound", dim);
    for (int i = 0; i < 8; ++i) saveCategory.addItem (fat::categoryNames()[i], i + 1);
    saveCategory.setSelectedId (2, dontSendNotification);
    addAndMakeVisible (saveCategory);
    saveButton.setColour (TextButton::buttonColourId, orange);
    saveButton.setColour (TextButton::textColourOffId, Colours::black);
    saveButton.onClick = [this]
    {
        const auto nm = saveName.getText().trim();
        if (nm.isEmpty()) { saveName.grabKeyboardFocus(); return; }
        processor.presetManager.saveUser (saveCategory.getText() + "- " + nm);   // the category goes into the file name, so it survives anywhere
        saveName.clear();
        category = 9;
        refresh();
    };
    addAndMakeVisible (saveButton);
    closeButton.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeButton);
    list.setRowHeight (26);
    list.setColour (ListBox::backgroundColourId, Colour (0xff141316));
    addAndMakeVisible (list);
}

void PresetBrowser::refresh()
{
    all.clear();
    const auto& ps = FatCatProcessor::presets();
    for (int i = 0; i < (int) ps.size(); ++i)
        all.push_back ({ ps[(size_t) i].name, fat::categoryNames()[ps[(size_t) i].category], cat::PresetManager::factoryKey (getFactoryName (i)), i, {}, tagsFor (ps[(size_t) i].values) });
    for (auto& f : processor.presetManager.userPresets())
    {
        auto n = f.getFileNameWithoutExtension();
        String c = "Yours";
        if (n.contains ("- ") && fat::categoryNames().contains (n.upToFirstOccurrenceOf ("- ", false, false))) { c = n.upToFirstOccurrenceOf ("- ", false, false); n = n.fromFirstOccurrenceOf ("- ", false, false); }
        all.push_back ({ n, c, cat::PresetManager::userKey (f), -1, f, {} });
    }
    shown.clear();
    const auto q = search.getText().trim().toLowerCase();
    for (auto& r : all)
    {
        if (category >= 0 && category < 8 && r.category != fat::categoryNames()[category]) continue;
        if (category == 8 && ! processor.presetManager.isFavourite (r.key)) continue;
        if (category == 9 && r.factory >= 0) continue;
        bool tagsOk = true; for (auto& t : activeTags) tagsOk = tagsOk && r.tags.contains (t);
        if (! tagsOk) continue;
        if (q.isNotEmpty() && ! (r.name.toLowerCase().contains (q) || r.category.toLowerCase().contains (q) || r.tags.joinIntoString (" ").toLowerCase().contains (q))) continue;
        shown.push_back (r);
    }
    for (int i = 0; i < catChips.size(); ++i) catChips[i]->setToggleState (i == 0 ? category < 0 : category == i - 1, dontSendNotification);
    for (auto* t : tagChips) t->setToggleState (activeTags.contains (t->getButtonText()), dontSendNotification);
    list.updateContent();
    repaint();
}

void PresetBrowser::paint (Graphics& g)
{
    g.fillAll (Colours::black.withAlpha (0.6f));
    auto r = getLocalBounds().reduced (60, 40).toFloat();
    g.setColour (panelC); g.fillRoundedRectangle (r, 10.0f);
    g.setColour (orange); g.drawRoundedRectangle (r, 10.0f, 1.5f);
    g.setFont (cat::catFont (20.0f, true)); g.setColour (cream);
    g.drawText ("PRESETS", r.reduced (20.0f, 12.0f).removeFromTop (26.0f), Justification::centredLeft);
    g.setFont (cat::catFont (12.0f, false)); g.setColour (dim);
    g.drawText (String ((int) shown.size()) + " of " + String ((int) all.size()) + " sounds", r.reduced (130.0f, 12.0f).removeFromTop (26.0f), Justification::centredLeft);
    g.drawText ("SAVE YOUR SOUND:", r.reduced (20.0f, 14.0f).removeFromBottom (28.0f), Justification::centredLeft);
}

void PresetBrowser::resized()
{
    auto r = getLocalBounds().reduced (60, 40).reduced (20, 12);
    auto top = r.removeFromTop (28);
    closeButton.setBounds (top.removeFromRight (80));
    search.setBounds (top.removeFromRight (360).reduced (10, 0));
    r.removeFromTop (8);
    auto cats = r.removeFromTop (26);
    for (auto* c : catChips) { c->setBounds (cats.removeFromLeft (c->getBestWidthForHeight (26) + 14)); cats.removeFromLeft (4); }
    r.removeFromTop (6);
    auto tags = r.removeFromTop (24);
    for (auto* t : tagChips) { t->setBounds (tags.removeFromLeft (t->getBestWidthForHeight (24) + 10)); tags.removeFromLeft (4); }
    r.removeFromTop (8);
    auto bottom = r.removeFromBottom (30);
    bottom.removeFromLeft (140);
    saveName.setBounds (bottom.removeFromLeft (280)); bottom.removeFromLeft (8);
    saveCategory.setBounds (bottom.removeFromLeft (120)); bottom.removeFromLeft (8);
    saveButton.setBounds (bottom.removeFromLeft (90));
    r.removeFromBottom (8);
    list.setBounds (r);
}

void PresetBrowser::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (! isPositiveAndBelow (row, (int) shown.size())) return;
    const auto& it = shown[(size_t) row];
    const bool current = (it.factory >= 0 && it.factory == processor.currentPreset.load() && processor.patchName.isEmpty());
    g.setColour (selected || current ? orange.withAlpha (0.25f) : (row % 2 ? Colour (0xff19181b) : Colour (0xff141316)));
    g.fillRect (0, 0, w, h);
    const bool fav = processor.presetManager.isFavourite (it.key);
    g.setFont (cat::catFont (16.0f, true)); g.setColour (fav ? amber : Colour (0xff4a464e));
    g.drawText (String::fromUTF8 (fav ? "\xe2\x98\x85" : "\xe2\x98\x86"), 4, 0, 24, h, Justification::centred);
    g.setFont (cat::catFont (14.0f, true)); g.setColour (cream);
    g.drawText (it.name, 34, 0, 260, h, Justification::centredLeft);
    g.setFont (cat::catFont (12.0f, false)); g.setColour (it.factory < 0 ? green : dim);
    g.drawText (it.factory < 0 ? it.category + "  (yours)" : it.category, 300, 0, 140, h, Justification::centredLeft);
    int x = 450;
    g.setFont (cat::catFont (11.0f, true));
    for (auto& t : it.tags)
    {
        const int tw = (int) GlyphArrangement::getStringWidth (g.getCurrentFont(), t) + 12;
        g.setColour (Colour (0xff2e2b32)); g.fillRoundedRectangle ((float) x, 5.0f, (float) tw, (float) h - 10.0f, 4.0f);
        g.setColour (dim); g.drawText (t, x, 0, tw, h, Justification::centred);
        x += tw + 4;
    }
}

void PresetBrowser::listBoxItemClicked (int row, const MouseEvent& e)
{
    if (! isPositiveAndBelow (row, (int) shown.size())) return;
    const auto it = shown[(size_t) row];
    if (e.x < 30) { processor.presetManager.toggleFavourite (it.key); refresh(); return; }   // the star
    if (it.factory >= 0) { processor.applyPreset (it.factory); processor.updateHostDisplay (AudioProcessor::ChangeDetails().withProgramChanged (true)); }
    else processor.presetManager.loadUser (it.file);
    list.repaint();
}

void PresetBrowser::listBoxItemDoubleClicked (int row, const MouseEvent& e)
{
    listBoxItemClicked (row, e);
    if (e.x >= 30 && onClose) onClose();
}
//==============================================================================
FatCatEditor::K* FatCatEditor::add (const String& id, const String& caption, Colour col)
{
    auto* k = knobs.add (new K (processor.apvts, id, caption, nullptr, col));
    k->setTextColour (cream);
    addAndMakeVisible (k);
    byId[id] = k;
    return k;
}
FatCatEditor::L* FatCatEditor::addLine (const String& id, const String& caption)
{
    auto* l = lines.add (new L (processor.apvts, id, caption, nullptr, amber, orange));
    addAndMakeVisible (l);
    byId[id] = l;
    return l;
}
FatCatEditor::C* FatCatEditor::addCombo (const String& id, const String& caption, int captionW)
{
    auto* c = combos.add (new C (processor.apvts, id, caption, nullptr, captionW));
    addAndMakeVisible (c);
    byId[id] = c;
    return c;
}

FatCatEditor::FatCatEditor (FatCatProcessor& p) : processor (p)
{
    setSize (designW, designH);
    setLookAndFeel (&laf);
    addAndMakeVisible (presetBar);
    for (auto* c : std::initializer_list<Component*> { &ampView, &modView, &filterView, &meter }) addAndMakeVisible (c);
    meter.setTooltip ("OUTPUT: green is fine, yellow is loud, red is the limit (a safety limiter catches it)");
    for (int i = 0; i < 8; ++i)
    {
        auto& b = categoryButtons[(size_t) i];
        b.setButtonText (fat::categoryNames()[i].toUpperCase());
        b.setColour (TextButton::buttonColourId, body2);
        b.setColour (TextButton::textColourOffId, cream);
        b.setTooltip ("All " + fat::categoryNames()[i] + " presets");
        b.onClick = [this, i] { showCategory (i); };
        addAndMakeVisible (b);
    }
    randomButton.setColour (TextButton::buttonColourId, orange);
    randomButton.setColour (TextButton::textColourOffId, Colours::black);
    randomButton.setTooltip ("RANDOM: a brand new patch - still a playable bass / lead / pad / pluck / keys. UNDO brings the old one back.");
    randomButton.onClick = [this] { Random r; processor.randomPatch (r); oled.refresh(); };
    undoButton.setColour (TextButton::buttonColourId, body2);
    undoButton.setColour (TextButton::textColourOffId, cream);
    undoButton.onClick = [this] { processor.undo(); oled.refresh(); };
    addAndMakeVisible (randomButton);
    browseButton.setColour (TextButton::buttonColourId, Colour (0xff3a3540));
    browseButton.setColour (TextButton::textColourOffId, amber);
    browseButton.setTooltip ("BROWSE: search, favourites, tags, save your own sound into a category");
    browseButton.onClick = [this] { browser.refresh(); browser.setVisible (true); browser.toFront (true); };
    addAndMakeVisible (browseButton);
    addChildComponent (browser);
    browser.onClose = [this] { browser.setVisible (false); oled.refresh(); };
    if (SystemStats::getEnvironmentVariable ("FAT_SHOW_BROWSER", {}).isNotEmpty()) { browser.refresh(); browser.setVisible (true); }   // for the docs screenshot
    addAndMakeVisible (undoButton);

    for (auto w : { String ("a"), String ("b") })
    {
        addCombo (w + "Type", "TYPE", 40)->getCombo().setTooltip ("The kind of oscillator. The 3 knobs below do something different for each kind (see the orange labels).");
        add (w + "Wave", "WAVE", orange); add (w + "Timbre", "TIMBRE", orange); add (w + "Shape", "SHAPE", orange);
        add (w + "Level", "LEVEL", amber); addLine (w + "Oct", "OCT"); addLine (w + "Semi", "SEMI"); addLine (w + "Fine", "FINE");
    }
    for (auto& [id, cap] : std::vector<std::pair<String, String>> { { "unison", "UNISON" }, { "detune", "DETUNE" }, { "spread", "SPREAD" }, { "sub", "SUB" }, { "noise", "NOISE" } })
        addLine (id, cap);
    addCombo ("fType", "", 0);
    add ("cutoff", "CUTOFF", orange); add ("reso", "RESO", orange); add ("fDrive", "DRIVE", orange); add ("envAmt", "ENV2 AMT", amber); add ("keyTrack", "KEY TRK", amber);
    for (auto id : { "aA", "aD", "aS", "aR", "eA", "eD", "eS", "eR" }) add (id, String (id).substring (1), String (id)[0] == 'a' ? orange : amber);
    add ("cycRise", "RISE", amber); add ("cycFall", "FALL", amber); add ("cycShape", "CURVE", amber);
    toggles.add (new cat::ParamToggle (processor.apvts, "cycLoop", "LOOP")); addAndMakeVisible (toggles.getLast()); byId["cycLoop"] = toggles.getLast();
    addCombo ("lfo1Shape", "LFO1", 34); addLine ("lfo1Rate", "RATE 1");
    addCombo ("lfo2Shape", "LFO2", 34); addLine ("lfo2Rate", "RATE 2");
    addCombo ("arpMode", "", 0); addCombo ("arpRate", "", 0);
    addLine ("arpOct", "OCTAVES"); addLine ("arpGate", "GATE"); addLine ("swing", "SWING"); addLine ("seqLength", "LENGTH");
    toggles.add (new cat::ParamToggle (processor.apvts, "latch", "LATCH")); addAndMakeVisible (toggles.getLast()); byId["latch"] = toggles.getLast();
    addCombo ("voiceMode", "", 0);
    addLine ("voices", "VOICES"); addLine ("glide", "GLIDE"); addLine ("velAmt", "VELOCITY"); addLine ("bendRange", "BEND");
    addLine ("fxDrive", "DRIVE"); addLine ("chorus", "CHORUS"); addLine ("delay", "DELAY"); addCombo ("delayTime", "TIME", 34);
    addLine ("reverb", "REVERB"); addLine ("width", "WIDTH"); addLine ("output", "OUTPUT");

    // PERFORMANCE: the 4 macros, CHORD, SPICE / DICE, the colour effects
    add ("macroBright", "BRIGHT", Colour (0xfffff0a0))->getSlider().setTooltip ("BRIGHT: opens the filter, more envelope, a touch of resonance");
    add ("macroFat", "FAT", orange)->getSlider().setTooltip ("FAT: more unison copies, wider, more sub and chorus - fuller, not louder");
    add ("macroMotion", "MOTION", pinkC)->getSlider().setTooltip ("MOTION: LFO 1 breathes the filter, LFO 2 turns the timbre and sways the voices");
    add ("macroSpace", "SPACE", Colour (0xff4fd8ff))->getSlider().setTooltip ("SPACE: reverb, delay and stereo width together");
    addCombo ("chord", "CHORD", 46)->getCombo().setTooltip ("CHORD: one key plays a whole chord (also into the arp!)");
    add ("spice", "SPICE", green)->getSlider().setTooltip ("SPICE: the arp / sequencer varies itself - note lengths, loudness, rests, octave jumps");
    diceButton.setColour (TextButton::buttonColourId, green.darker (0.6f));
    diceButton.setColour (TextButton::textColourOffId, cream);
    diceButton.setTooltip ("DICE: a brand new sequence (notes from a minor pentatonic). Set ARP / SEQ to Sequencer and hold a key.");
    diceButton.onClick = [this] { Random r; processor.engine.dice (r); seq.repaint(); };
    addAndMakeVisible (diceButton);
    add ("phaser", "PHASER", Colour (0xff4fd8ff))->getSlider().setTooltip ("PHASER: moving notches - the 70s swoosh");
    add ("crush", "CRUSH", Colour (0xff4fd8ff))->getSlider().setTooltip ("CRUSH: fewer samples, fewer steps - old samplers and game consoles");
    addAndMakeVisible (oled);
    addAndMakeVisible (matrix);
    addAndMakeVisible (seq);
    addAndMakeVisible (strip);
    keys.setLowestVisibleKey (36);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, orange);
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, orange.withAlpha (0.3f));
    addAndMakeVisible (keys);
    resized();
    browser.toFront (false);   // the browser lies over everything when it is open
    oled.refresh();
    startTimerHz (30);
}

FatCatEditor::~FatCatEditor() { stopTimer(); setLookAndFeel (nullptr); }

void FatCatEditor::showCategory (int category)
{
    PopupMenu m;
    const auto& ps = FatCatProcessor::presets();
    for (int i = 0; i < (int) ps.size(); ++i)
        if (ps[(size_t) i].category == category)
            m.addItem (i + 1, ps[(size_t) i].name, true, i == processor.currentPreset.load() && processor.patchName.isEmpty());
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (categoryButtons[(size_t) category]),
                     [this] (int r) { if (r > 0) { processor.applyPreset (r - 1); processor.updateHostDisplay (AudioProcessor::ChangeDetails().withProgramChanged (true)); oled.refresh(); } });
}

void FatCatEditor::timerCallback()
{
    oled.refresh();
    seq.repaint();
    meter.tick();
    ampView.repaint(); modView.repaint(); filterView.repaint();
    undoButton.setEnabled (processor.canUndo());
    const int ta = roundToInt (processor.apvts.getRawParameterValue ("aType")->load()), tb = roundToInt (processor.apvts.getRawParameterValue ("bType")->load());
    if (ta != lastTypeA || tb != lastTypeB) { lastTypeA = ta; lastTypeB = tb; repaint(); }
}

void FatCatEditor::paint (Graphics& g)
{
    g.setGradientFill (ColourGradient (body2, 0, 0, body, 0, (float) designH, false));
    g.fillAll();
    // brushed metal
    Random r (7);
    for (int y = 0; y < designH; y += 2) { g.setColour (Colours::white.withAlpha (0.006f + r.nextFloat() * 0.01f)); g.drawHorizontalLine (y, 0, (float) designW); }
    // the top bar: the name
    g.setFont (cat::catFont (30.0f, true));
    g.setColour (orange); g.drawText ("FAT", 16, 6, 70, 36, Justification::centredLeft);
    g.setColour (cream); g.drawText ("CAT", 76, 6, 70, 36, Justification::centredLeft);
    g.setFont (cat::catFont (10.0f, true)); g.setColour (dim);
    g.drawText ("HYBRID SYNTHESIZER", 140, 18, 140, 14, Justification::centredLeft);

    for (auto& pnl : panels)
    {
        auto pr = pnl.r.toFloat();
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (pr.translated (0, 2), 7.0f);
        g.setColour (panelC); g.fillRoundedRectangle (pr, 7.0f);
        g.setColour (edgeC); g.drawRoundedRectangle (pr.reduced (0.5f), 7.0f, 1.0f);
        g.setColour (pnl.accent); g.fillRect (pr.getX() + 12.0f, pr.getY() + 9.0f, 3.0f, 12.0f);
        g.setColour (pnl.accent.withAlpha (0.55f)); g.fillRect (pr.getX() + 7.0f, pr.getY(), pr.getWidth() - 14.0f, 1.5f);
        g.setColour (Colours::black.withAlpha (0.25f)); g.drawHorizontalLine ((int) pr.getY() + 28, pr.getX() + 8.0f, pr.getRight() - 8.0f);
        g.setColour (cream); g.setFont (cat::catFont (12.5f, true));
        g.drawText (pnl.title, pr.getX() + 20.0f, pr.getY() + 6.0f, 200.0f, 18.0f, Justification::centredLeft);
        screws (g, pr);
    }
    // what WAVE / TIMBRE / SHAPE mean for this kind of oscillator
    g.setFont (cat::catFont (10.0f, true)); g.setColour (orange);
    for (auto w : { String ("a"), String ("b") })
    {
        const auto names = fat::oscKnobNames (roundToInt (processor.apvts.getRawParameterValue (w + "Type")->load()));
        int i = 0;
        for (auto id : { "Wave", "Timbre", "Shape" })
            if (auto* c = byId[w + id]) g.drawText (names[i++], c->getBounds().translated (0, -13).withHeight (12).expanded (14, 0), Justification::centred);
    }
}

void FatCatEditor::resized()
{
    panels.clear();
    auto panel = [this] (const String& t, int x, int y, int w, int h)
    {
        // a colour per job: sound sources orange, shaping amber, movement pink, playing green, effects cyan
        const Colour acc = t.startsWith ("OSC") || t.startsWith ("UNISON") ? orange : t == "FILTER" || t.contains ("ENVELOPE") ? amber
                         : t.startsWith ("CYC") || t.startsWith ("LFO") || t.startsWith ("MOD") ? pinkC : t.startsWith ("ARP") || t == "VOICE" || t == "PLAY" ? green
                         : t == "MACROS" ? cream : Colour (0xff4fd8ff);
        panels.push_back ({ t, { x, y, w, h }, acc }); return Rectangle<int> (x, y, w, h).reduced (12, 0).withTrimmedTop (28).withTrimmedBottom (10); };

    // top bar
    presetBar.setBounds (290, 10, 300, 30);
    browseButton.setBounds (598, 12, 70, 26);
    for (int i = 0; i < 8; ++i) categoryButtons[(size_t) i].setBounds (672 + i * 52, 12, 49, 26);
    browser.setBounds (getLocalBounds());
    meter.setBounds (1092, 17, 72, 16);
    randomButton.setBounds (1170, 10, 80, 30);
    undoButton.setBounds (1254, 10, 56, 30);

    // row 1: OSC A | screen | OSC B | MIX
    for (auto w : { String ("a"), String ("b") })
    {
        auto r = panel (w == "a" ? "OSC A" : "OSC B", w == "a" ? 12 : 768, 52, 380, 226);
        place (w + "Type", r.removeFromTop (24).withTrimmedRight (120));
        r.removeFromTop (18);
        auto row1 = r.removeFromTop (88);
        const int kw = row1.getWidth() / 4;
        for (auto id : { "Wave", "Timbre", "Shape", "Level" }) place (w + id, row1.removeFromLeft (kw).reduced (4, 0));
        r.removeFromTop (14);
        auto row2 = r.removeFromTop (30);
        const int lw = row2.getWidth() / 3;
        for (auto id : { "Oct", "Semi", "Fine" }) place (w + id, row2.removeFromLeft (lw).reduced (6, 0));
    }
    oled.setBounds (400, 52, 360, 226);
    {
        auto r = panel ("UNISON / MIX", 1156, 52, 152, 226);
        for (auto id : { "unison", "detune", "spread", "sub", "noise" }) { place (id, r.removeFromTop (34)); r.removeFromTop (3); }
    }

    // row 2: FILTER | AMP | ENV 2 | CYCLING | LFOs
    {
        auto r = panel ("FILTER", 12, 286, 372, 170);
        auto top = r.removeFromTop (46);
        place ("fType", top.removeFromLeft (130).withHeight (24));
        filterView.setBounds (top.withTrimmedLeft (8));
        r.removeFromTop (2);
        const int kw = r.getWidth() / 5;
        for (auto id : { "cutoff", "reso", "fDrive", "envAmt", "keyTrack" }) place (id, r.removeFromLeft (kw).reduced (2, 0));
    }
    auto env = [this, &panel] (const String& t, int x, const char* p)
    {
        auto r = panel (t, x, 286, 262, 170);
        (String (p) == "a" ? ampView : modView).setBounds (r.removeFromTop (44));
        r.removeFromTop (2);
        const int kw = r.getWidth() / 4;
        for (auto s : { "A", "D", "S", "R" }) place (String (p) + s, r.removeFromLeft (kw).reduced (1, 0));
    };
    env ("AMP ENVELOPE", 392, "a");
    env ("ENVELOPE 2", 662, "e");
    {
        auto r = panel ("CYCLING ENV", 932, 286, 200, 170);
        place ("cycLoop", r.removeFromTop (22).withWidth (60).withX (r.getRight() - 60));
        r.removeFromTop (8);
        const int kw = r.getWidth() / 3;
        for (auto id : { "cycRise", "cycFall", "cycShape" }) place (id, r.removeFromLeft (kw).reduced (1, 0).withHeight (96));
    }
    {
        auto r = panel ("LFOs", 1140, 286, 168, 170);
        place ("lfo1Shape", r.removeFromTop (24)); r.removeFromTop (3); place ("lfo1Rate", r.removeFromTop (30)); r.removeFromTop (10);
        place ("lfo2Shape", r.removeFromTop (24)); r.removeFromTop (3); place ("lfo2Rate", r.removeFromTop (30));
    }

    // row 3: MATRIX | ARP / SEQ | VOICE | FX
    matrix.setBounds (panel ("MOD MATRIX", 12, 464, 440, 210).withTrimmedTop (-4));
    {
        auto r = panel ("ARP / SEQUENCER", 460, 464, 520, 210);
        auto top = r.removeFromTop (24);
        place ("arpMode", top.removeFromLeft (130)); top.removeFromLeft (6);
        place ("arpRate", top.removeFromLeft (70)); top.removeFromLeft (6);
        place ("latch", top.removeFromLeft (60)); top.removeFromLeft (6);
        place ("seqLength", top);
        r.removeFromTop (4);
        auto mid = r.removeFromTop (28);
        const int w3 = mid.getWidth() / 3;
        place ("arpOct", mid.removeFromLeft (w3).reduced (3, 0)); place ("arpGate", mid.removeFromLeft (w3).reduced (3, 0)); place ("swing", mid.reduced (3, 0));
        r.removeFromTop (4);
        seq.setBounds (r);
    }
    {
        auto r = panel ("VOICE", 988, 464, 154, 210);
        place ("voiceMode", r.removeFromTop (24)); r.removeFromTop (6);
        for (auto id : { "voices", "glide", "velAmt", "bendRange" }) { place (id, r.removeFromTop (32)); r.removeFromTop (4); }
    }
    {
        auto r = panel ("EFFECTS", 1150, 464, 158, 210);
        for (auto id : { "fxDrive", "chorus", "delay" }) place (id, r.removeFromTop (25));
        place ("delayTime", r.removeFromTop (22)); r.removeFromTop (2);
        for (auto id : { "reverb", "width", "output" }) place (id, r.removeFromTop (25));
    }

    // row 4: PERFORMANCE
    {
        auto r = panel ("MACROS", 12, 682, 520, 134);
        const int kw = r.getWidth() / 4;
        for (auto id : { "macroBright", "macroFat", "macroMotion", "macroSpace" }) place (id, r.removeFromLeft (kw).reduced (14, 0));
    }
    {
        auto r = panel ("PLAY", 540, 682, 440, 134);
        auto left = r.removeFromLeft (170);
        place ("chord", left.removeFromTop (24)); left.removeFromTop (10);
        diceButton.setBounds (left.removeFromTop (30).withWidth (90));
        place ("spice", r.removeFromLeft (90));
        r.removeFromLeft (10);
        strip.setBounds (r.reduced (0, 6));
    }
    {
        auto r = panel ("COLOUR FX", 988, 682, 320, 134);
        const int kw = r.getWidth() / 2;
        place ("phaser", r.removeFromLeft (kw).reduced (20, 0)); place ("crush", r.reduced (20, 0));
    }

    // row 5: keys
    keys.setBounds (12, 824, 1296, 66);
    keys.setKeyWidth (1296.0f / 36.0f);
}
