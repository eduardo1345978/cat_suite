#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 1320, designH = 780;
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
    addAndMakeVisible (presetBar);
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

    addAndMakeVisible (oled);
    addAndMakeVisible (matrix);
    addAndMakeVisible (seq);
    addAndMakeVisible (strip);
    keys.setLowestVisibleKey (36);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, orange);
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, orange.withAlpha (0.3f));
    addAndMakeVisible (keys);
    resized();
    oled.refresh();
    startTimerHz (30);
}

FatCatEditor::~FatCatEditor() { stopTimer(); }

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
        g.setColour (orange); g.fillRect (pr.getX() + 12.0f, pr.getY() + 9.0f, 3.0f, 12.0f);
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
    auto panel = [this] (const String& t, int x, int y, int w, int h) { panels.push_back ({ t, { x, y, w, h } }); return Rectangle<int> (x, y, w, h).reduced (12, 0).withTrimmedTop (28).withTrimmedBottom (10); };

    // top bar
    presetBar.setBounds (290, 10, 300, 30);
    for (int i = 0; i < 8; ++i) categoryButtons[(size_t) i].setBounds (600 + i * 70, 12, 66, 26);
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
        place ("fType", r.removeFromTop (24).withWidth (170));
        r.removeFromTop (8);
        const int kw = r.getWidth() / 5;
        for (auto id : { "cutoff", "reso", "fDrive", "envAmt", "keyTrack" }) place (id, r.removeFromLeft (kw).reduced (2, 0).withHeight (96));
    }
    auto env = [this, &panel] (const String& t, int x, const char* p)
    {
        auto r = panel (t, x, 286, 262, 170);
        r.removeFromTop (30);
        const int kw = r.getWidth() / 4;
        for (auto s : { "A", "D", "S", "R" }) place (String (p) + s, r.removeFromLeft (kw).reduced (1, 0).withHeight (96));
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

    // row 4: touch strip + keys
    strip.setBounds (12, 684, 150, 86);
    keys.setBounds (170, 684, 1138, 86);
    keys.setKeyWidth (1138.0f / 36.0f);
}
