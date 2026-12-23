#include <set>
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
    auto label = [this] (const char* w, int t) { return String (w) + " " + (t >= fat::SampleOsc ? fat::oscTypeNames()[t].toUpperCase() + ": " + processor.engine.sampleName().toUpperCase() : fat::oscTypeNames()[t].toUpperCase()); };
    drawWave (waves.removeFromLeft (waves.getWidth() * 0.5f - 3.0f), waveA, oledInk, label ("A", s.a.type), s.a.level);
    waves.removeFromLeft (6.0f);
    drawWave (waves, waveB, amber, label ("B", s.b.type), s.b.level);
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
        // the 2 MOD LANES: green = lane 1, cyan = lane 2 (each a bar from its middle line)
        for (int ln = 0; ln < 2; ++ln)
        {
            auto lane = Rectangle<float> (col.getX() + 3.0f, h - 18.0f + ln * 9.0f, col.getWidth() - 6.0f, 8.0f);
            g.setColour (Colour (0xff121114)); g.fillRect (lane);
            const float m = ln == 0 ? st.mod.load() : st.mod2.load();
            g.setColour ((ln == 0 ? green : Colour (0xff4fd8ff)).withAlpha (0.85f));
            g.fillRect (m >= 0 ? lane.withTrimmedTop (lane.getHeight() * 0.5f * (1.0f - m)).withHeight (lane.getHeight() * 0.5f * m)
                               : lane.withTrimmedTop (lane.getHeight() * 0.5f).withHeight (lane.getHeight() * 0.5f * -m));
        }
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
        dragMode = e.position.y >= h - 9.0f ? 3 : e.position.y >= h - 18.0f ? 2 : 1;
    }
    if (dragMode == 1)
    {
        const float top = 16.0f, bottom = h - 34.0f, mid = (top + bottom) * 0.5f, unit = (bottom - top) / 50.0f;
        st.note = jlimit (-24, 24, roundToInt ((mid - e.position.y) / unit));
        st.on = true;
    }
    if (dragMode == 2) st.mod = jlimit (-1.0f, 1.0f, ((h - 14.0f) - e.position.y) / 4.0f);
    if (dragMode == 3) st.mod2 = jlimit (-1.0f, 1.0f, ((h - 5.0f) - e.position.y) / 4.0f);
    repaint();
}

void SeqView::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { auto& st = processor.engine.steps[(size_t) stepAt (e.position.x)]; st.note = 0; st.mod = 0.0f; st.mod2 = 0.0f; repaint(); return; }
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
    // filter 2 (if on): its own curve in amber, and what you hear (serial = both multiplied) in orange
    const int t2 = roundToInt (get ("f2Type"));
    if (t2 > 0)
    {
        const float fc2 = 20.0f * std::pow (2.0f, get ("f2Cutoff") * 10.0f), r2 = get ("f2Reso");
        const bool serial = roundToInt (get ("f2Route")) == 0;
        Path p2, both;
        for (int i = 0; i <= 120; ++i)
        {
            const float f = 20.0f * std::pow (2.0f, 10.0f * (float) i / 120.0f);
            const std::complex<float> s1 (0.0f, f / fc), s2 (0.0f, f / fc2);
            std::complex<float> h1, h2;
            if (type == 0) h1 = 1.0f / (std::pow (1.0f + s1, 4.0f) + reso * 3.9f) * (1.0f + reso * 0.8f);
            else { const float K = 2.0f - 1.95f * reso; const auto den = s1 * s1 + K * s1 + 1.0f; h1 = type == 2 ? K * s1 / den : type == 3 ? s1 * s1 / den : type == 4 ? (s1 * s1 + 1.0f) / den : 1.0f / den; }
            const float K2 = 2.0f - 1.95f * r2; const auto d2 = s2 * s2 + K2 * s2 + 1.0f;
            h2 = t2 == 5 ? std::complex<float> (0.6f + 0.4f * std::cos (MathConstants<float>::twoPi * f / fc2), 0.0f)
               : t2 == 2 ? K2 * s2 / d2 * 1.4f : t2 == 3 ? s2 * s2 / d2 : t2 == 4 ? (s2 * s2 + 1.0f) / d2 : 1.0f / d2;
            auto toY = [&] (std::complex<float> h) { const float db = jlimit (-36.0f, 18.0f, 20.0f * std::log10 (std::abs (h) + 1e-6f)); return in.getY() + in.getHeight() * (18.0f - db) / 54.0f; };
            const float x = in.getX() + in.getWidth() * (float) i / 120.0f;
            const float yb = toY (serial ? h1 * h2 : (h1 + h2) * 0.6f);
            if (i == 0) { p2.startNewSubPath (x, toY (h2)); both.startNewSubPath (x, yb); } else { p2.lineTo (x, toY (h2)); both.lineTo (x, yb); }
        }
        g.setColour (amber.withAlpha (0.6f)); g.strokePath (p2, PathStrokeType (1.2f));
        p = both;
    }
    Path fill (p); fill.lineTo (in.getRight(), in.getBottom()); fill.lineTo (in.getX(), in.getBottom()); fill.closeSubPath();
    g.setGradientFill (ColourGradient (orange.withAlpha (0.35f), 0, in.getY(), orange.withAlpha (0.02f), 0, in.getBottom(), false));
    g.fillPath (fill);
    g.setColour (orange); g.strokePath (p, PathStrokeType (1.8f));
    g.setColour (dim); g.setFont (cat::catFont (9.0f, true));
    g.drawText (fc < 1000.0f ? String (roundToInt (fc)) + " Hz" : String (fc / 1000.0f, 1) + " kHz", in.removeFromTop (11.0f), Justification::topRight);
}

void XYPad::setParam (const char* id, float v)
{
    if (auto* prm = processor.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (jlimit (0.0f, 1.0f, v)));
}
void XYPad::mouseDown (const MouseEvent& e)
{
    for (auto id : { "xyX", "xyY" }) if (auto* prm = processor.apvts.getParameter (id)) prm->beginChangeGesture();
    move (e);
}
void XYPad::mouseUp (const MouseEvent&) { for (auto id : { "xyX", "xyY" }) if (auto* prm = processor.apvts.getParameter (id)) prm->endChangeGesture(); }
void XYPad::mouseDoubleClick (const MouseEvent&) { setParam ("xyX", 0.0f); setParam ("xyY", 0.0f); repaint(); }
void XYPad::move (const MouseEvent& e)
{
    setParam ("xyX", e.position.x / (float) getWidth());
    setParam ("xyY", 1.0f - e.position.y / (float) getHeight());
    repaint();
}
void XYPad::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff0f0e11)); g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colour (0xff222025));
    for (int i = 1; i < 4; ++i) { g.drawVerticalLine ((int) (r.getWidth() * i / 4), 2.0f, r.getBottom() - 2.0f); g.drawHorizontalLine ((int) (r.getHeight() * i / 4), 2.0f, r.getRight() - 2.0f); }
    const float x = processor.apvts.getRawParameterValue ("xyX")->load(), y = processor.apvts.getRawParameterValue ("xyY")->load();
    const Point<float> p (r.getX() + x * r.getWidth(), r.getBottom() - y * r.getHeight());
    g.setColour (green.withAlpha (0.25f));
    g.drawHorizontalLine ((int) p.y, r.getX(), r.getRight()); g.drawVerticalLine ((int) p.x, r.getY(), r.getBottom());
    g.setColour (green.withAlpha (0.3f)); g.fillEllipse (p.x - 11, p.y - 11, 22, 22);
    g.setColour (green); g.fillEllipse (p.x - 6, p.y - 6, 12, 12);
    static const char* names[] = { "BRIGHT", "FAT", "MOTION", "SPACE" };
    g.setFont (cat::catFont (9.0f, true)); g.setColour (dim);
    g.drawText (String ("X: ") + names[roundToInt (processor.apvts.getRawParameterValue ("xyXDest")->load())], r.reduced (5.0f, 3.0f), Justification::bottomRight);
    g.drawText (String ("Y: ") + names[roundToInt (processor.apvts.getRawParameterValue ("xyYDest")->load())], r.reduced (5.0f, 3.0f), Justification::topLeft);
    g.setColour (edgeC); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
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
    spicyButton.setButtonText (String::fromUTF8 ("SPICY \xf0\x9f\x8c\xb6"));
    spicyButton.setColour (TextButton::buttonColourId, Colour (0xffd9261c));
    spicyButton.setColour (TextButton::textColourOffId, Colours::white);
    spicyButton.setTooltip ("SPICY: every press makes THIS sound a step hotter - drive, unison, bite, movement (a bit different every time). UNDO = one step back.");
    spicyButton.onClick = [this] { Random r; processor.makeSpicy (r); oled.refresh(); };
    addAndMakeVisible (spicyButton);
    browseButton.setColour (TextButton::buttonColourId, Colour (0xff3a3540));
    browseButton.setColour (TextButton::textColourOffId, amber);
    browseButton.setTooltip ("BROWSE: search, favourites, tags, save your own sound into a category");
    browseButton.onClick = [this] { browser.refresh(); browser.setVisible (true); browser.toFront (true); };
    addAndMakeVisible (browseButton);
    addChildComponent (browser);
    browser.onClose = [this] { browser.setVisible (false); oled.refresh(); };
    if (SystemStats::getEnvironmentVariable ("FAT_SHOW_BROWSER", {}).isNotEmpty()) { browser.refresh(); browser.setVisible (true); }   // for the docs screenshot
    addAndMakeVisible (undoButton);
    simpleButton.setClickingTogglesState (false);
    simpleButton.setColour (TextButton::buttonColourId, body2);
    simpleButton.setColour (TextButton::textColourOffId, amber);
    simpleButton.setTooltip ("SIMPLE: only the big knobs (macros, filter, envelope, effects). FULL: every control of the synth.");
    simpleButton.onClick = [this] { setSimple (! simple); };
    addAndMakeVisible (simpleButton);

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
    // FILTER 2 (behind the F2 tab)
    addCombo ("f2Type", "", 0); addCombo ("f2Route", "", 0);
    add ("f2Cutoff", "CUTOFF 2", amber); add ("f2Reso", "RESO 2", amber);
    for (auto* b : { &f1Tab, &f2Tab })
    {
        b->setClickingTogglesState (false);
        b->setColour (TextButton::buttonColourId, Colour (0xff1a191c)); b->setColour (TextButton::buttonOnColourId, amber);
        b->setColour (TextButton::textColourOffId, dim); b->setColour (TextButton::textColourOnId, Colours::black);
        addAndMakeVisible (b);
    }
    f1Tab.onClick = [this] { showFilter (false); };
    f2Tab.onClick = [this] { showFilter (true); };
    f2Tab.setTooltip ("FILTER 2: a second filter after (serial) or next to (parallel) the first - e.g. LP + band pass like an Oberheim");
    // SCALE LOCK, XY targets
    addCombo ("scale", "SCALE", 40)->getCombo().setTooltip ("SCALE LOCK: every note snaps into the scale - you cannot play a wrong note");
    addCombo ("scaleRoot", "", 0);
    addCombo ("xyXDest", "X", 14); addCombo ("xyYDest", "Y", 14);
    addAndMakeVisible (xy);
    // MORPH
    add ("morph", "MORPH", Colour (0xffc792ff))->getSlider().setTooltip ("MORPH: SET A on one sound, SET B on another, then slide between them");
    for (auto* b : { &setA, &setB, &morphOnButton })
    {
        b->setColour (TextButton::buttonColourId, Colour (0xff2a282d)); b->setColour (TextButton::buttonOnColourId, Colour (0xffc792ff));
        b->setColour (TextButton::textColourOffId, cream); b->setColour (TextButton::textColourOnId, Colours::black);
        addAndMakeVisible (b);
    }
    setA.onClick = [this] { processor.captureMorph (false); };
    setB.onClick = [this] { processor.captureMorph (true); };
    morphOnButton.onClick = [this] { if (processor.morphHas (false) && processor.morphHas (true)) processor.morphOn = ! processor.morphOn.load(); };
    morphOnButton.setTooltip ("MORPH on / off (loading a preset turns it off; A and B stay)");
    // SEQ lanes, MPE
    addCombo ("lane1Dst", "LANE 1", 46); addLine ("lane1Amt", "AMT");
    addCombo ("lane2Dst", "LANE 2", 46); addLine ("lane2Amt", "AMT");
    toggles.add (new cat::ParamToggle (processor.apvts, "mpe", "MPE")); addAndMakeVisible (toggles.getLast()); byId["mpe"] = toggles.getLast();
    // more effects
    add ("tape", "TAPE", Colour (0xff4fd8ff))->getSlider().setTooltip ("TAPE: the delay becomes a worn tape echo - wobbling, darker, saturating repeats (turn DELAY up)");
    add ("shimmer", "SHIMMER", Colour (0xff4fd8ff))->getSlider().setTooltip ("SHIMMER: a reverb whose tail climbs an octave - angels");
    add ("comp", "COMP", Colour (0xff4fd8ff))->getSlider().setTooltip ("COMP: glues the sound together (with make-up gain)");
    add ("eqLow", "LOW", Colour (0xff4fd8ff)); add ("eqHigh", "HIGH", Colour (0xff4fd8ff));
    // SAMPLE
    for (auto* b : { &loadA, &loadB })
    {
        b->setColour (TextButton::buttonColourId, Colour (0xff2a282d)); b->setColour (TextButton::textColourOffId, amber);
        b->setTooltip ("LOAD SAMPLE: a WAV / AIFF / FLAC for the SAMPLE and GRANULAR oscillators (C4 plays it as recorded)");
        b->onClick = [this] { loadSample(); };
        addAndMakeVisible (b);
    }
    add ("phaser", "PHASER", Colour (0xff4fd8ff))->getSlider().setTooltip ("PHASER: moving notches - the 70s swoosh");
    add ("crush", "CRUSH", Colour (0xff4fd8ff))->getSlider().setTooltip ("CRUSH: fewer samples, fewer steps - old samplers and game consoles");
    addAndMakeVisible (oled);
    addAndMakeVisible (matrix);
    addAndMakeVisible (seq);
    addAndMakeVisible (strip);
    keys.setLowestVisibleKey (36);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, orange);
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, orange.withAlpha (0.3f));
    // dark keys, like the rest of the screen
    keys.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, juce::Colour (0xff1a1a20));
    keys.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, juce::Colour (0xff8a8a94));
    keys.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xff202026));
    keys.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff3c3c44));
    keys.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff111114));
    keys.setColour (juce::MidiKeyboardComponent::textLabelColourId, juce::Colour (0xff8a8a94));
    addAndMakeVisible (keys);
    resized();
    showFilter (false);
    if ((bool) processor.apvts.state.getProperty ("simpleUi", false)) setSimple (true);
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

void FatCatEditor::loadSample()
{
    chooser = std::make_unique<FileChooser> ("A sound for the SAMPLE / GRANULAR oscillators", File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        if (fc.getResult().existsAsFile() && processor.engine.loadSample (fc.getResult()))
        {
            // switch osc A to SAMPLE if neither oscillator plays it yet, so you hear it straight away
            const int ta = roundToInt (processor.apvts.getRawParameterValue ("aType")->load()), tb = roundToInt (processor.apvts.getRawParameterValue ("bType")->load());
            if (ta < fat::SampleOsc && tb < fat::SampleOsc)
                if (auto* prm = processor.apvts.getParameter ("aType")) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) fat::SampleOsc));
            oled.refresh();
        }
    });
}

void FatCatEditor::showFilter (bool two)
{
    filterTwo = two;
    for (auto id : { "fType", "cutoff", "reso", "fDrive", "envAmt", "keyTrack" }) if (auto* c = byId[id]) c->setVisible (! two);
    for (auto id : { "f2Type", "f2Route", "f2Cutoff", "f2Reso" }) if (auto* c = byId[id]) c->setVisible (two);
    f1Tab.setToggleState (! two, dontSendNotification);
    f2Tab.setToggleState (two, dontSendNotification);
}

void FatCatEditor::setSimple (bool on)
{
    if (on == simple) return;
    simple = on;
    if (on)
    {
        // what stays on the simple page; everything else hides (and comes back exactly as it was)
        std::set<Component*> keep { &presetBar, &browseButton, &spicyButton, &meter, &randomButton, &undoButton, &simpleButton,
                                    &keys, &strip, &oled, &ampView, &filterView, &xy, &diceButton, &setA, &setB, &morphOnButton, &browser };
        for (auto& b : categoryButtons) keep.insert (&b);
        for (auto id : { "macroBright", "macroFat", "macroMotion", "macroSpace", "morph", "fType", "cutoff", "reso", "fDrive", "envAmt",
                         "aA", "aD", "aS", "aR", "chorus", "delay", "reverb", "width", "output", "spice", "chord", "scale", "scaleRoot", "xyXDest", "xyYDest" })
            if (auto* c = byId[id]) keep.insert (c);
        showFilter (false);
        for (auto* c : getChildren())
            if (c->isVisible() && keep.count (c) == 0) { c->setVisible (false); hiddenBySimple.add (c); }
    }
    else
    {
        for (auto* c : hiddenBySimple) c->setVisible (true);
        hiddenBySimple.clear();
        showFilter (filterTwo);
    }
    simpleButton.setButtonText (on ? "FULL" : "SIMPLE");
    processor.apvts.state.setProperty ("simpleUi", on, nullptr);
    resized();
    repaint();
}

void FatCatEditor::timerCallback()
{
    oled.refresh();
    seq.repaint();
    meter.tick();
    xy.repaint();
    const bool hasBoth = processor.morphHas (false) && processor.morphHas (true);
    setA.setToggleState (processor.morphHas (false), dontSendNotification);
    setB.setToggleState (processor.morphHas (true), dontSendNotification);
    morphOnButton.setToggleState (processor.morphActive(), dontSendNotification);
    morphOnButton.setEnabled (hasBoth);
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
    // (subtitle removed)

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
            if (auto* c = byId[w + id]; c != nullptr && c->isVisible()) g.drawText (names[i++], c->getBounds().translated (0, -13).withHeight (12).expanded (14, 0), Justification::centred);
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
                         : t == "MACROS" ? cream : t == "MORPH" ? Colour (0xffc792ff) : Colour (0xff4fd8ff);
        panels.push_back ({ t, { x, y, w, h }, acc }); return Rectangle<int> (x, y, w, h).reduced (12, 0).withTrimmedTop (28).withTrimmedBottom (10); };

    // top bar
    presetBar.setBounds (290, 10, 300, 30);
    browseButton.setBounds (598, 12, 70, 26);
    for (int i = 0; i < 8; ++i) categoryButtons[(size_t) i].setBounds (672 + i * 48, 12, 45, 26);
    spicyButton.setBounds (1058, 10, 70, 30);
    browser.setBounds (getLocalBounds());
    meter.setBounds (1132, 17, 34, 16);
    randomButton.setBounds (1170, 10, 80, 30);
    undoButton.setBounds (1254, 10, 56, 30);

    simpleButton.setBounds (160, 12, 90, 26);
    if (simple)
    {
        oled.setBounds (12, 52, 560, 250);
        {
            auto r = panel ("MACROS", 580, 52, 728, 250);
            r.removeFromTop (10);
            const int kw = r.getWidth() / 4;
            for (auto id : { "macroBright", "macroFat", "macroMotion", "macroSpace" }) place (id, r.removeFromLeft (kw).reduced (16, 0));
        }
        {
            auto r = panel ("FILTER", 12, 310, 420, 250);
            place ("fType", r.removeFromTop (24).withWidth (170));
            r.removeFromTop (6);
            filterView.setBounds (r.removeFromTop (66));
            r.removeFromTop (8);
            const int kw = r.getWidth() / 4;
            for (auto id : { "cutoff", "reso", "fDrive", "envAmt" }) place (id, r.removeFromLeft (kw).reduced (3, 0));
        }
        {
            auto r = panel ("AMP ENVELOPE", 440, 310, 440, 250);
            ampView.setBounds (r.removeFromTop (96));
            r.removeFromTop (8);
            const int kw = r.getWidth() / 4;
            for (auto id : { "aA", "aD", "aS", "aR" }) place (id, r.removeFromLeft (kw).reduced (3, 0));
        }
        {
            auto r = panel ("EFFECTS", 888, 310, 420, 250);
            r.removeFromTop (6);
            for (auto id : { "chorus", "delay", "reverb", "width", "output" }) { place (id, r.removeFromTop (32)); r.removeFromTop (8); }
        }
        {
            auto r = panel ("MORPH", 12, 568, 300, 248);
            auto col = r.removeFromLeft (76);
            setA.setBounds (col.removeFromTop (34).reduced (0, 3)); setB.setBounds (col.removeFromTop (34).reduced (0, 3)); morphOnButton.setBounds (col.removeFromTop (34).reduced (0, 3));
            place ("morph", r.withTrimmedLeft (8));
        }
        {
            auto r = panel ("PLAY", 320, 568, 988, 248);
            auto left = r.removeFromLeft (250);
            left.removeFromTop (6);
            place ("chord", left.removeFromTop (26)); left.removeFromTop (10);
            auto sc = left.removeFromTop (26); place ("scaleRoot", sc.removeFromRight (56)); place ("scale", sc.withTrimmedRight (4)); left.removeFromTop (10);
            auto xyRow = left.removeFromTop (26); place ("xyXDest", xyRow.removeFromLeft (xyRow.getWidth() / 2).withTrimmedRight (2)); place ("xyYDest", xyRow.withTrimmedLeft (2)); left.removeFromTop (10);
            diceButton.setBounds (left.removeFromTop (28).withWidth (100));
            place ("spice", r.removeFromLeft (150).reduced (10, 0));
            r.removeFromLeft (10);
            xy.setBounds (r.reduced (0, 2));
        }
        strip.setBounds (12, 824, 120, 66);
        keys.setBounds (140, 824, 1168, 66);
        keys.setKeyWidth (1168.0f / 36.0f);
        return;
    }

    // row 1: OSC A | screen | OSC B | MIX
    for (auto w : { String ("a"), String ("b") })
    {
        auto r = panel (w == "a" ? "OSC A" : "OSC B", w == "a" ? 12 : 768, 52, 380, 226);
        auto typeRow = r.removeFromTop (24);
        (w == "a" ? loadA : loadB).setBounds (typeRow.removeFromRight (104));
        place (w + "Type", typeRow.withTrimmedRight (8));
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
        f2Tab.setBounds (r.getRight() - 40, 290, 40, 20); f1Tab.setBounds (r.getRight() - 84, 290, 40, 20);
        auto top = r.removeFromTop (46);
        auto left = top.removeFromLeft (130);
        place ("fType", left.withHeight (24));
        place ("f2Type", left.removeFromTop (22)); left.removeFromTop (2); place ("f2Route", left.removeFromTop (22));
        filterView.setBounds (top.withTrimmedLeft (8));
        r.removeFromTop (2);
        auto r2 = r;
        const int kw = r.getWidth() / 5;
        for (auto id : { "cutoff", "reso", "fDrive", "envAmt", "keyTrack" }) place (id, r.removeFromLeft (kw).reduced (2, 0));
        place ("f2Cutoff", r2.removeFromLeft (kw).reduced (2, 0)); place ("f2Reso", r2.removeFromLeft (kw).reduced (2, 0));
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
        auto lanes = r.removeFromTop (24);
        const int lw = lanes.getWidth() / 2;
        auto l1 = lanes.removeFromLeft (lw).reduced (3, 0), l2 = lanes.reduced (3, 0);
        place ("lane1Dst", l1.removeFromLeft (130)); place ("lane1Amt", l1.withTrimmedLeft (6));
        place ("lane2Dst", l2.removeFromLeft (130)); place ("lane2Amt", l2.withTrimmedLeft (6));
        r.removeFromTop (4);
        seq.setBounds (r);
    }
    {
        auto r = panel ("VOICE", 988, 464, 154, 210);
        auto vrow = r.removeFromTop (24);
        place ("mpe", vrow.removeFromRight (50)); place ("voiceMode", vrow.withTrimmedRight (4)); r.removeFromTop (6);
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
        auto r = panel ("MACROS", 12, 682, 312, 134);
        const int kw = r.getWidth() / 4;
        for (auto id : { "macroBright", "macroFat", "macroMotion", "macroSpace" }) place (id, r.removeFromLeft (kw).reduced (1, 0));
    }
    {
        auto r = panel ("MORPH", 332, 682, 148, 134);
        auto col = r.removeFromLeft (54);
        setA.setBounds (col.removeFromTop (26).reduced (0, 2)); setB.setBounds (col.removeFromTop (26).reduced (0, 2)); morphOnButton.setBounds (col.removeFromTop (26).reduced (0, 2));
        place ("morph", r.withTrimmedLeft (4));
    }
    {
        auto r = panel ("PLAY", 488, 682, 400, 134);
        auto left = r.removeFromLeft (170);
        place ("chord", left.removeFromTop (22)); left.removeFromTop (2);
        auto sc = left.removeFromTop (22); place ("scaleRoot", sc.removeFromRight (50)); place ("scale", sc.withTrimmedRight (3)); left.removeFromTop (2);
        auto xyRow = left.removeFromTop (22); place ("xyXDest", xyRow.removeFromLeft (xyRow.getWidth() / 2).withTrimmedRight (2)); place ("xyYDest", xyRow.withTrimmedLeft (2)); left.removeFromTop (2);
        diceButton.setBounds (left.removeFromTop (22).withWidth (80));
        place ("spice", r.removeFromLeft (76));
        r.removeFromLeft (4);
        xy.setBounds (r.reduced (0, 2));
    }
    {
        auto r = panel ("COLOUR FX", 896, 682, 412, 134);
        const int kw = r.getWidth() / 7;
        for (auto id : { "phaser", "crush", "tape", "shimmer", "comp", "eqLow", "eqHigh" }) place (id, r.removeFromLeft (kw).reduced (1, 0));
    }

    // row 5: keys
    strip.setBounds (12, 824, 120, 66);
    keys.setBounds (140, 824, 1168, 66);
    keys.setKeyWidth (1168.0f / 36.0f);
}
