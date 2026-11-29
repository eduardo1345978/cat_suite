#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 1200, designH = 760;
const Colour bg (0xff0f1217), panel (0xff161a21), edge (0xff262c36), textC (0xffe6e9ef), dim (0xff7d8694),
             cyan (0xff36c5f0), amber (0xffffb547), green (0xff4ade80), red (0xfff05454);

void card (Graphics& g, Rectangle<int> r, const String& title = {})
{
    g.setColour (panel); g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (edge); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (dim); g.setFont (cat::catFont (11.0f, true));
        g.drawText (title, r.reduced (14, 8).withHeight (16), Justification::topLeft);
    }
}

Colour loudColour (float lufs, float target)
{
    const float d = lufs - target;
    return std::abs (d) < 1.0f ? green : d > 0.0f ? amber : cyan;
}
}

//==============================================================================
constexpr const char* SpectrumView::freqIds[5];
constexpr const char* SpectrumView::gainIds[5];

SpectrumView::SpectrumView (MasterCatProcessor& p) : processor (p)
{
    const int N = 4096;
    win.resize (N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) N);
    buf.resize (N * 2);
    setTooltip ("Grey: your mix as it comes in. Blue: after Master-Cat. Orange: the EQ - drag a handle (left / right = where, up / down = how much), double-click: back to 0 dB.");
}

float SpectrumView::xOf (float f) const { return (float) getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
float SpectrumView::fOf (float x) const { return 20.0f * std::pow (1000.0f, x / (float) getWidth()); }
float SpectrumView::yOfDb (float db, float range) const { return (float) getHeight() * 0.5f - db / range * (float) getHeight() * 0.5f; }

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
        // each pixel column: the loudest bin between its frequency and the next column's (so the highs don't flicker)
        const double f0 = fOf ((float) x), f1 = fOf ((float) x + 1.0f);
        int k0 = jlimit (1, N / 2 - 1, (int) (f0 * N / sr)), k1 = jlimit (k0, N / 2 - 1, (int) (f1 * N / sr));
        float m = 0.0f;
        for (int k = k0; k <= k1; ++k) m = jmax (m, buf[(size_t) k]);
        // + 3 dB per octave so a balanced mix looks flat (music has less energy up high)
        const float db = Decibels::gainToDecibels (m / (N * 0.25f), -120.0f) + 3.0f * std::log2 ((float) f0 / 1000.0f);
        out[(size_t) x] = db > out[(size_t) x] ? db : out[(size_t) x] * 0.85f + db * 0.15f;
    }
}

void SpectrumView::tick()
{
    analyse (processor.ringIn, specIn);
    analyse (processor.ringOut, specOut);
    repaint();
}

Point<float> SpectrumView::nodePos (int k) const
{
    auto& ap = processor.apvts;
    return { xOf (ap.getRawParameterValue (freqIds[k])->load()), yOfDb (ap.getRawParameterValue (gainIds[k])->load(), 8.0f) };
}

void SpectrumView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (Colour (0xff0b0e12)); g.fillRoundedRectangle (b, 6.0f);
    // the grid: frequencies and dB
    g.setFont (cat::catFont (10.0f, false));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xOf (f);
        g.setColour (edge); g.drawVerticalLine ((int) x, 0.0f, b.getBottom());
        g.setColour (dim); g.drawText (f >= 1000.0f ? String ((int) (f / 1000)) + "k" : String ((int) f), (int) x + 3, (int) b.getBottom() - 15, 30, 12, Justification::left);
    }
    for (float d : { -6.0f, 0.0f, 6.0f })
    {
        const float y = yOfDb (d, 8.0f);
        g.setColour (d == 0.0f ? edge.brighter (0.3f) : edge); g.drawHorizontalLine ((int) y, 0.0f, b.getRight());
    }
    // the spectra (in: grey fill, out: blue line); -90 .. -10 dB over the height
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
        g.setColour (Colours::white.withAlpha (0.10f)); g.fillPath (specPath (specIn, true));
        g.setColour (cyan.withAlpha (0.12f)); g.fillPath (specPath (specOut, true));
        g.setColour (cyan); g.strokePath (specPath (specOut, false), PathStrokeType (1.4f));
    }
    // the EQ curve (as it sounds, with AMOUNT)
    std::array<master::Biquad, 6> f;
    const auto s = processor.settings();
    master::Chain::eqFilters (processor.getSr(), s, f);
    Path eq;
    for (int x = 0; x < getWidth(); x += 2)
    {
        double m = 1.0;
        if (s.eqOn) for (auto& q : f) m *= q.magnitude (processor.getSr(), fOf ((float) x));
        const float y = yOfDb ((float) (20.0 * std::log10 (m)), 8.0f);
        if (x == 0) eq.startNewSubPath ((float) x, y); else eq.lineTo ((float) x, y);
    }
    g.setColour (amber.withAlpha (s.eqOn ? 1.0f : 0.3f)); g.strokePath (eq, PathStrokeType (2.0f));
    static const char* names[] = { "LOW", "LOW MID", "MID", "HIGH MID", "HIGH" };
    for (int k = 0; k < 5; ++k)
    {
        const auto pnt = nodePos (k);
        g.setColour (k == dragging ? Colours::white : amber);
        g.fillEllipse (pnt.x - 6.0f, pnt.y - 6.0f, 12.0f, 12.0f);
        g.setColour (Colour (0xff0b0e12)); g.drawEllipse (pnt.x - 6.0f, pnt.y - 6.0f, 12.0f, 12.0f, 1.5f);
        if (k == dragging)
        {
            auto& ap = processor.apvts;
            g.setColour (textC); g.setFont (cat::catFont (11.0f, true));
            g.drawText (String (names[k]) + "  " + ap.getParameter (freqIds[k])->getCurrentValueAsText() + "  " + ap.getParameter (gainIds[k])->getCurrentValueAsText(),
                        (int) pnt.x - 90, (int) pnt.y - 26, 180, 14, Justification::centred);
        }
    }
    g.setColour (dim); g.setFont (cat::catFont (10.0f, true));
    g.drawText ("IN", 10, 8, 30, 12, Justification::left);
    g.setColour (cyan); g.drawText ("OUT", 32, 8, 40, 12, Justification::left);
    g.setColour (amber); g.drawText ("EQ", 66, 8, 30, 12, Justification::left);
}

void SpectrumView::mouseDown (const MouseEvent& e)
{
    dragging = -1;
    float best = 14.0f;
    for (int k = 0; k < 5; ++k) { const float d = nodePos (k).getDistanceFrom (e.position); if (d < best) { best = d; dragging = k; } }
    if (dragging >= 0)
    {
        processor.apvts.getParameter (freqIds[dragging])->beginChangeGesture();
        processor.apvts.getParameter (gainIds[dragging])->beginChangeGesture();
    }
}

void SpectrumView::mouseDrag (const MouseEvent& e)
{
    if (dragging < 0) return;
    auto* fp = processor.apvts.getParameter (freqIds[dragging]);
    auto* gp = processor.apvts.getParameter (gainIds[dragging]);
    fp->setValueNotifyingHost (fp->convertTo0to1 (fOf (jlimit (0.0f, (float) getWidth(), e.position.x))));
    gp->setValueNotifyingHost (gp->convertTo0to1 (jlimit (-6.0f, 6.0f, ((float) getHeight() * 0.5f - e.position.y) / ((float) getHeight() * 0.5f) * 8.0f)));
    processor.currentPreset = -1;
    repaint();
}

void SpectrumView::mouseUp (const MouseEvent&)
{
    if (dragging >= 0)
    {
        processor.apvts.getParameter (freqIds[dragging])->endChangeGesture();
        processor.apvts.getParameter (gainIds[dragging])->endChangeGesture();
    }
    dragging = -1;
    repaint();
}

void SpectrumView::mouseDoubleClick (const MouseEvent& e)
{
    for (int k = 0; k < 5; ++k)
        if (nodePos (k).getDistanceFrom (e.position) < 14.0f)
        {
            auto* gp = processor.apvts.getParameter (gainIds[k]);
            gp->setValueNotifyingHost (gp->convertTo0to1 (0.0f));
        }
}

//==============================================================================
void MeterView::tick()
{
    if (++frames % 15 == 0)
    {
        history.push_back (processor.outMeter.shortTerm());
        if (history.size() > 120) history.erase (history.begin());
    }
    repaint();
}

void MeterView::paint (Graphics& g)
{
    const auto b = getLocalBounds();
    card (g, b, "LOUDNESS");
    const float target = processor.target();
    const float integ = processor.outMeter.integrated(), st = processor.outMeter.shortTerm(), mo = processor.outMeter.momentary();
    // the big number
    g.setFont (cat::catFont (44.0f, true));
    g.setColour (integ < -60.0f ? dim : loudColour (integ, target));
    g.drawText (integ < -60.0f ? "--.-" : String (integ, 1), 14, 26, b.getWidth() - 28, 50, Justification::centredLeft);
    g.setFont (cat::catFont (12.0f, true));
    g.setColour (dim);
    g.drawText ("LUFS integrated   (target " + String (target, 0) + ")", 14, 74, b.getWidth() - 28, 14, Justification::centredLeft);

    auto row = [&] (int y, const String& name, const String& value, Colour c)
    {
        g.setColour (dim); g.setFont (cat::catFont (12.0f, false)); g.drawText (name, 14, y, 120, 16, Justification::centredLeft);
        g.setColour (c); g.setFont (cat::catFont (13.0f, true)); g.drawText (value, 14, y, b.getWidth() - 28, 16, Justification::centredRight);
    };
    auto fmt = [] (float v, const char* unit) { return v < -60.0f ? String ("--") : String (v, 1) + unit; };
    row (98, "Short-term (3 s)", fmt (st, " LUFS"), st < -60.0f ? dim : loudColour (st, target));
    row (118, "Momentary", fmt (mo, " LUFS"), textC);
    const float tp = processor.outMeter.truePeakDb();
    row (138, "True peak", fmt (tp, " dBTP"), tp > -0.5f ? red : textC);
    const float inI = processor.inMeter.integrated();
    row (158, "Your mix (in)", fmt (inI, " LUFS"), dim);
    if (inI > -60.0f && integ > -60.0f && tp > -60.0f) row (178, "Dynamics (PLR)", String (tp - integ, 1) + " dB", (tp - integ) < 7.0f ? amber : textC);

    // the limiter and the 3 compressors: how much they turn down now
    auto bar = [&] (int y, const String& name, float grDb, float maxDb)
    {
        g.setColour (dim); g.setFont (cat::catFont (11.0f, false)); g.drawText (name, 14, y, 80, 12, Justification::centredLeft);
        auto r = Rectangle<float> (96.0f, (float) y + 2.0f, (float) b.getWidth() - 150.0f, 8.0f);
        g.setColour (edge); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (grDb > maxDb * 0.6f ? amber : cyan);
        g.fillRoundedRectangle (r.withWidth (r.getWidth() * jlimit (0.0f, 1.0f, grDb / maxDb)), 3.0f);
        g.setColour (textC); g.drawText (grDb < 0.05f ? String ("0.0") : "-" + String (grDb, 1), b.getWidth() - 50, y, 36, 12, Justification::centredRight);
    };
    const auto gr = processor.bandGrDb();
    bar (206, "Limiter", processor.limiterGrDb(), 8.0f);
    bar (224, "Comp low", gr[0], 8.0f);
    bar (242, "Comp mid", gr[1], 8.0f);
    bar (260, "Comp high", gr[2], 8.0f);

    // width: correlation -1 .. +1 (+1 = mono, 0 = very wide, below 0 = it would cancel out in mono)
    const float c = processor.correlation.load();
    g.setColour (dim); g.setFont (cat::catFont (11.0f, false)); g.drawText ("Correlation", 14, 282, 80, 12, Justification::centredLeft);
    auto cr = Rectangle<float> (96.0f, 286.0f, (float) b.getWidth() - 150.0f, 6.0f);
    g.setColour (edge); g.fillRoundedRectangle (cr, 3.0f);
    const float cx = cr.getX() + cr.getWidth() * (c + 1.0f) * 0.5f;
    g.setColour (c < 0.0f ? red : green); g.fillEllipse (cx - 5.0f, cr.getCentreY() - 5.0f, 10.0f, 10.0f);
    g.setColour (textC); g.drawText (String (c, 2), b.getWidth() - 50, 282, 36, 12, Justification::centredRight);

    // the last minute of loudness, with the target line
    auto hr = Rectangle<float> (14.0f, 306.0f, (float) b.getWidth() - 28.0f, (float) b.getHeight() - 318.0f);
    g.setColour (Colour (0xff0b0e12)); g.fillRoundedRectangle (hr, 4.0f);
    auto yOf = [&] (float l) { return jmap (jlimit (-30.0f, -4.0f, l), -30.0f, -4.0f, hr.getBottom() - 2.0f, hr.getY() + 2.0f); };
    g.setColour (green.withAlpha (0.5f)); g.drawHorizontalLine ((int) yOf (target), hr.getX(), hr.getRight());
    Path p;
    for (size_t i = 0; i < history.size(); ++i)
    {
        const float x = hr.getRight() - (float) (history.size() - 1 - i) * hr.getWidth() / 119.0f;
        if (i == 0) p.startNewSubPath (x, yOf (history[i])); else p.lineTo (x, yOf (history[i]));
    }
    g.setColour (cyan); g.strokePath (p, PathStrokeType (1.5f));
    g.setColour (dim); g.setFont (cat::catFont (10.0f, false));
    g.drawText ("last minute", hr.reduced (6, 4).toNearestInt(), Justification::topLeft);
}

//==============================================================================
void ListenButton::paintButton (Graphics& g, bool over, bool down)
{
    const auto b = getLocalBounds().toFloat().reduced (4.0f);
    const float d = jmin (b.getWidth(), b.getHeight());
    const auto c = Rectangle<float> (d, d).withCentre (b.getCentre());
    const auto st = processor.listenState();
    g.setColour (over ? Colour (0xff1d2430) : Colour (0xff181d26)); g.fillEllipse (c);
    g.setColour (edge); g.drawEllipse (c.reduced (3.0f), 6.0f);
    // the ring: how much it has heard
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
    if (st == MasterCatProcessor::Listen::listening)
    {
        const int secs = (int) (processor.listenProgress() * 20.0f);
        a = String (secs) + " s"; sub = secs >= 5 ? "click: enough" : "listening ...";
    }
    else if (st == MasterCatProcessor::Listen::thinking) { a = "..."; sub = "thinking"; }
    else if (processor.hasSuggestion) sub = "listen again";
    g.setColour (textC); g.setFont (cat::catFont (d * 0.17f, true));
    g.drawText (a, c.withTrimmedBottom (d * 0.12f).toNearestInt(), Justification::centred);
    g.setColour (dim); g.setFont (cat::catFont (11.0f, false));
    g.drawText (sub, c.withTrimmedTop (d * 0.42f).toNearestInt(), Justification::centred);
}

//==============================================================================
ModuleCard::ModuleCard (MasterCatProcessor& p, const String& t, const char* onId, const String& h)
    : title (t), help (h), onOff (p.apvts, onId, "ON")
{
    addAndMakeVisible (onOff);
}

void ModuleCard::paint (Graphics& g)
{
    card (g, getLocalBounds());
    g.setColour (textC); g.setFont (cat::catFont (13.0f, true));
    g.drawText (title, 14, 10, getWidth() - 80, 16, Justification::centredLeft);
    g.setColour (dim); g.setFont (cat::catFont (11.0f, false));
    g.drawText (help, 14, 28, getWidth() - 20, 14, Justification::centredLeft);
}

void ModuleCard::resized() { onOff.setBounds (getWidth() - 64, 8, 54, 22); }

//==============================================================================
MasterCatEditor::MasterCatEditor (MasterCatProcessor& p) : processor (p)
{
    addAndMakeVisible (presetBar);
    addAndMakeVisible (compare);
    compare.setTooltip ("COMPARE: hear your original mix - turned to the SAME loudness, so you judge the sound and not the volume");
    style.getCombo().setTooltip ("What kind of song: the assistant aims for how that style usually sounds");
    target.getCombo().setTooltip ("How loud: Streaming -14 (Spotify, YouTube turn louder songs down), Loud -9 (club, SoundCloud), Gentle -17 (calm, dynamic)");
    for (auto* c : { &style, &target }) addAndMakeVisible (*c);
    listen.setTooltip ("LISTEN: play the loudest part of your song (the drop or the chorus). After 20 s (or click after 5 s) it sets everything and tells you why.");
    listen.onClick = [this] { processor.listenButton(); };
    addAndMakeVisible (listen);
    amount.setColours (Colour (0xff1f6f8b), cyan);
    amount.getSlider().setTooltip ("AMOUNT: how much of the master you hear - 0 % = your mix (only louder), 100 % = all of it");
    addAndMakeVisible (amount);
    match.setTooltip ("MATCH LOUDNESS: sets GAIN so the integrated loudness hits the target (play the song for a while first)");
    match.onClick = [this] { if (! processor.matchLoudness()) notes.setText ("Play the song first, then MATCH (I need to measure it)."); };
    resetMeters.setTooltip ("RESET the loudness meters (start measuring again)");
    resetMeters.onClick = [this] { processor.resetMeters(); };
    for (auto* b : { &match, &resetMeters }) addAndMakeVisible (*b);

    notes.setMultiLine (true, true);
    notes.setReadOnly (true);
    notes.setCaretVisible (false);
    notes.setScrollbarsShown (true);
    notes.setColour (TextEditor::backgroundColourId, Colour (0xff0b0e12));
    notes.setColour (TextEditor::outlineColourId, edge);
    notes.setColour (TextEditor::textColourId, textC);
    notes.setFont (cat::catFont (12.5f, false));
    addAndMakeVisible (notes);
    addAndMakeVisible (spectrum);
    addAndMakeVisible (meters);

    for (auto* c : { &eqCard, &dynCard, &satCard, &stCard, &limCard }) addAndMakeVisible (*c);
    struct S { cat::LineSlider* s; ModuleCard* c; const char* tip; };
    const S ss[] = {
        { &hp, &eqCard, "LOW CUT: removes rumble under the bass (you can't hear it, but it eats loudness)" },
        { &ls, &eqCard, "LOW: the bass and the kick (a shelf: everything below its frequency)" },
        { &b1, &eqCard, "LOW MID: the 'mud' and 'box' - often a little less is clearer" },
        { &b2, &eqCard, "MID: voices, snare, guitars" },
        { &b3, &eqCard, "HIGH MID: presence and bite (too much hurts the ears)" },
        { &hs, &eqCard, "HIGH: air and sparkle (a shelf: everything above)" },
        { &thL, &dynCard, "LOW THRESH: above this level the lows get squeezed" },
        { &thM, &dynCard, "MID THRESH: above this level the mids get squeezed" },
        { &thH, &dynCard, "HIGH THRESH: above this level the highs get squeezed" },
        { &ratio, &dynCard, "RATIO: how hard - 2:1 means 2 dB over the threshold comes out as 1 dB" },
        { &speed, &dynCard, "SPEED: how fast the compressors react (fast = more control, slow = more punch)" },
        { &sat, &satCard, "DRIVE: rounds the peaks like tape - thicker, warmer, a little louder" },
        { &width, &stCard, "WIDTH: 100 % = as it is, more = the sides louder (wider), less = narrower" },
        { &mono, &stCard, "MONO BASS: everything under this frequency goes to the middle (tight bass, safe in clubs)" },
        { &gain, &limCard, "GAIN: how much louder before the limiter - this is the loudness" },
        { &ceiling, &limCard, "CEILING: the highest the peaks may go (-1 dB is safe for streaming)" },
        { &release, &limCard, "RELEASE: how fast the limiter lets go (fast = louder, slow = cleaner)" },
    };
    for (auto& s : ss) { s.s->getSlider().setTooltip (s.tip); s.s->setColours (Colour (0xff2b3340), s.c == &eqCard ? amber : cyan); s.c->addAndMakeVisible (*s.s); }

    refreshNotes();
    setSize (designW, designH);
    startTimerHz (30);
}

MasterCatEditor::~MasterCatEditor() { stopTimer(); }

void MasterCatEditor::refreshNotes()
{
    String t;
    if (processor.notes.isEmpty())
        t = "How to master with me:\n\n1. Pick the STYLE and how loud (TARGET).\n2. Play the loudest part of your song (the drop / chorus).\n"
            "3. Press LISTEN. After 20 s (or click after 5 s) I set everything and write here what I did and why.\n"
            "4. AMOUNT: less if it is too much. COMPARE: hear your original at the same loudness.\n5. Everything can be changed by hand below.";
    else
        for (auto& n : processor.notes) t << "- " << n << "\n\n";
    notes.setText (t, false);
    lastNotesHash = processor.notes.joinIntoString ("|").hashCode();
}

void MasterCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (textC); g.setFont (cat::catFont (20.0f, true));
    g.drawText ("MASTER-CAT", 18, 12, 200, 28, Justification::centredLeft);
    g.setColour (dim); g.setFont (cat::catFont (12.0f, false));
    g.drawText ("mastering with an assistant", 160, 14, 220, 26, Justification::centredLeft);
    card (g, { 14, 60, 344, 432 }, "ASSISTANT");
}

void MasterCatEditor::resized()
{
    presetBar.setBounds (400, 12, 420, 32);
    compare.setBounds (980, 14, 204, 28);

    style.setBounds (28, 84, 316, 28);
    target.setBounds (28, 118, 316, 28);
    listen.setBounds (28, 154, 130, 130);
    amount.setBounds (170, 166, 174, 40);
    match.setBounds (170, 216, 174, 28);
    resetMeters.setBounds (170, 252, 174, 28);
    notes.setBounds (28, 296, 316, 184);

    spectrum.setBounds (370, 60, 576, 432);
    meters.setBounds (958, 60, 228, 432);

    // the five modules
    const int y = 506, h = 240, gap = 10;
    const int w = (designW - 28 - 4 * gap) / 5;
    ModuleCard* cards[] = { &eqCard, &dynCard, &satCard, &stCard, &limCard };
    for (int i = 0; i < 5; ++i) cards[i]->setBounds (14 + i * (w + gap), y, w, h);
    auto place = [] (ModuleCard& c, std::initializer_list<cat::LineSlider*> sliders)
    {
        auto r = c.content();
        const int rows = (int) sliders.size();
        const int rh = jmin (40, r.getHeight() / jmax (1, rows));
        int i = 0;
        for (auto* s : sliders) s->setBounds (r.getX(), r.getY() + i++ * rh, r.getWidth(), rh - 4);
    };
    for (auto* c : cards) c->resized();
    place (eqCard, { &hp, &ls, &b1, &b2, &b3, &hs });
    place (dynCard, { &thL, &thM, &thH, &ratio, &speed });
    place (satCard, { &sat });
    place (stCard, { &width, &mono });
    place (limCard, { &gain, &ceiling, &release });
}

void MasterCatEditor::timerCallback()
{
    processor.poll();
    const auto st = processor.listenState();
    if (processor.notes.joinIntoString ("|").hashCode() != lastNotesHash || (st != lastState && st == MasterCatProcessor::Listen::idle)) refreshNotes();
    if (st == MasterCatProcessor::Listen::listening && lastState != st) notes.setText ("Listening ... keep the song playing (the loudest part is best).", false);
    lastState = st;
    listen.repaint();
    spectrum.tick();
    meters.tick();
}
