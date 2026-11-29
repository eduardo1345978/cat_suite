#include "PluginEditor.h"

using namespace juce;

namespace
{
constexpr int designW = 1080, designH = 780;
const Colour night (0xff0b0820), night2 (0xff160f3a), pink (0xffff3d9a), cyan (0xff3de8ff), yellow (0xffffd23d), purple (0xff8a5cff),
             ink (0xfff2eeff), dimC (0xff8f86b8), panelC (0xff130d2e), edgeC (0xff2c2160);
const Colour bumperCols[] = { Colour (0xffff3d9a), Colour (0xff3de8ff), Colour (0xffffd23d), Colour (0xff8a5cff), Colour (0xff5dff9a), Colour (0xffff8a3d) };

String noteName (int n)
{
    static const char* names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    return String (names[n % 12]) + String (n / 12 - 1);
}

void glow (Graphics& g, Point<float> c, float r, Colour col, float strength)
{
    for (int i = 3; i >= 1; --i)
    {
        const float rr = r * (1.0f + 0.5f * (float) i);
        g.setColour (col.withAlpha (strength * 0.08f * (float) (4 - i)));
        g.fillEllipse (c.x - rr, c.y - rr, rr * 2, rr * 2);
    }
}
}

//==============================================================================
TableView::TableView (PinballCatProcessor& p) : processor (p)
{
    setTooltip ("Drag a bumper: move it (higher = higher note). Mouse wheel on it: bigger / smaller. Double-click empty space: a new bumper. "
                "Right-click a bumper: remove it. Click empty space: drop a ball.");
}

float TableView::scale() const { return jmin ((float) getWidth() / pinball::tableW, (float) getHeight() / pinball::tableH); }
Point<float> TableView::toScreen (float x, float y) const
{
    const float s = scale();
    const float ox = ((float) getWidth() - pinball::tableW * s) * 0.5f, oy = ((float) getHeight() - pinball::tableH * s) * 0.5f;
    return { ox + x * s, oy + y * s };
}
Point<float> TableView::toTable (Point<float> p) const
{
    const float s = scale();
    const float ox = ((float) getWidth() - pinball::tableW * s) * 0.5f, oy = ((float) getHeight() - pinball::tableH * s) * 0.5f;
    return { (p.x - ox) / s, (p.y - oy) / s };
}

int TableView::bumperAt (Point<float> sp) const
{
    const auto t = toTable (sp);
    for (int k = 0; k < pinball::maxBumpers; ++k)
    {
        auto& b = processor.engine.bumpers[(size_t) k];
        if (b.on.load() && t.getDistanceFrom ({ b.x.load(), b.y.load() }) < b.r.load() + 0.015f) return k;
    }
    return -1;
}

void TableView::tick()
{
    ++frame;
    auto& e = processor.engine;
    for (int i = 0; i < pinball::maxBalls; ++i)
    {
        auto& tr = trails[(size_t) i];
        for (int k = (int) tr.size() - 1; k > 0; --k) tr[(size_t) k] = tr[(size_t) (k - 1)];
        tr[0] = e.ballView[(size_t) i].alive.load() ? Point<float> (e.ballView[(size_t) i].x.load(), e.ballView[(size_t) i].y.load()) : Point<float> (-1.0f, -1.0f);
    }
    if (e.flipFlash.load() != lastFlip) { lastFlip = e.flipFlash.load(); flipFrames = 6; }
    else if (flipFrames > 0) --flipFrames;
    shownScore += ((float) e.score.load() - shownScore) * 0.25f;
    repaint();
}

void TableView::paint (Graphics& g)
{
    auto& e = processor.engine;
    const float s = scale();
    const auto tl = toScreen (0, 0), br = toScreen (pinball::tableW, pinball::tableH);
    const auto table = Rectangle<float> (tl, br);

    // the table: deep blue, a faint grid, and lights running round the edge
    g.setGradientFill (ColourGradient (night2, table.getCentreX(), table.getY(), night, table.getCentreX(), table.getBottom(), false));
    g.fillRoundedRectangle (table, 18.0f);
    g.setColour (purple.withAlpha (0.08f));
    for (float y = 0.1f; y < pinball::tableH; y += 0.1f) g.drawHorizontalLine ((int) toScreen (0, y).y, table.getX(), table.getRight());
    for (float x = 0.1f; x < pinball::tableW; x += 0.1f) g.drawVerticalLine ((int) toScreen (x, 0).x, table.getY(), table.getBottom());
    const int lights = 40;
    for (int i = 0; i < lights; ++i)
    {
        const float t = (float) i / lights;
        Point<float> p = t < 0.5f ? toScreen (0.01f, pinball::tableH * (1.0f - t * 2.0f)) : toScreen (0.99f, pinball::tableH * ((t - 0.5f) * 2.0f));
        const bool on = ((i + frame / 3) % 8) < 2;
        g.setColour ((i % 2 ? pink : cyan).withAlpha (on ? 0.9f : 0.2f));
        g.fillEllipse (p.x - 3.0f, p.y - 3.0f, 6.0f, 6.0f);
    }
    g.setColour (purple.withAlpha (0.6f)); g.drawRoundedRectangle (table, 18.0f, 2.0f);

    // the bottom: the slopes, the flippers (they flash on the beat) and the gap
    const float fy = pinball::tableH - 0.07f;
    for (int side = 0; side < 2; ++side)
    {
        const float x0 = side == 0 ? 0.0f : 1.0f, x1 = side == 0 ? 0.5f - pinball::gapHalf : 0.5f + pinball::gapHalf;
        Path slope;
        slope.startNewSubPath (toScreen (x0, pinball::tableH - 0.18f));
        slope.lineTo (toScreen (x1, pinball::tableH));
        slope.lineTo (toScreen (x0, pinball::tableH));
        slope.closeSubPath();
        g.setColour (edgeC.withAlpha (0.8f)); g.fillPath (slope);
        // a flipper: a thick rounded bar, raised when it kicks
        const float up = flipFrames > 0 ? -0.06f : 0.0f;
        const auto a = toScreen (side == 0 ? 0.5f - pinball::gapHalf - 0.16f : 0.5f + pinball::gapHalf + 0.16f, fy - 0.03f);
        const auto b = toScreen (side == 0 ? 0.5f - pinball::gapHalf : 0.5f + pinball::gapHalf, fy + 0.02f + up);
        if (flipFrames > 0) { g.setColour (yellow.withAlpha (0.3f)); g.drawLine (Line<float> (a, b), 22.0f); }
        g.setColour (flipFrames > 0 ? yellow : Colour (0xffd8d0ff)); g.drawLine (Line<float> (a, b), 12.0f);
    }
    g.setColour (pink.withAlpha (0.5f));
    g.fillRect (Rectangle<float> (toScreen (0.5f - pinball::gapHalf, pinball::tableH - 0.01f), toScreen (0.5f + pinball::gapHalf, pinball::tableH)));
    // the plunger lane
    g.setColour (edgeC); g.drawLine (Line<float> (toScreen (0.88f, pinball::tableH), toScreen (0.88f, pinball::tableH - 0.35f)), 2.0f);

    // the bumpers, with their notes
    for (int k = 0; k < pinball::maxBumpers; ++k)
    {
        auto& b = e.bumpers[(size_t) k];
        if (! b.on.load()) continue;
        const auto c = toScreen (b.x.load(), b.y.load());
        const float r = b.r.load() * s, f = b.flash.load();
        const Colour col = bumperCols[k % 6];
        glow (g, c, r, col, 0.4f + f * 1.6f);
        g.setGradientFill (ColourGradient (col.brighter (0.6f + f), c.x - r * 0.3f, c.y - r * 0.4f, col.darker (0.6f - f * 0.5f), c.x + r, c.y + r, true));
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
        g.setColour (Colours::white.withAlpha (0.35f + f * 0.6f)); g.drawEllipse (c.x - r, c.y - r, r * 2, r * 2, 2.0f);
        if (k == dragging) { g.setColour (Colours::white); g.drawEllipse (c.x - r - 4, c.y - r - 4, r * 2 + 8, r * 2 + 8, 1.5f); }
        g.setColour (Colours::black.withAlpha (0.8f)); g.setFont (cat::catFont (jmax (9.0f, r * 0.55f), true));
        g.drawText (noteName (b.note.load()), Rectangle<float> (c.x - r, c.y - r, r * 2, r * 2).toNearestInt(), Justification::centred);
    }

    // the balls: chrome, with a trail
    for (int i = 0; i < pinball::maxBalls; ++i)
    {
        auto& tr = trails[(size_t) i];
        for (int k = (int) tr.size() - 1; k > 0; --k)
            if (tr[(size_t) k].x >= 0.0f && tr[(size_t) (k - 1)].x >= 0.0f && tr[(size_t) k].getDistanceFrom (tr[(size_t) (k - 1)]) < 0.15f)   // (not across a jump)
            {
                g.setColour (cyan.withAlpha (0.35f * (1.0f - (float) k / (float) tr.size())));
                g.drawLine (Line<float> (toScreen (tr[(size_t) k].x, tr[(size_t) k].y), toScreen (tr[(size_t) (k - 1)].x, tr[(size_t) (k - 1)].y)), 4.0f * (1.0f - (float) k / (float) tr.size()) + 1.0f);
            }
        if (tr[0].x < 0.0f) continue;
        const auto c = toScreen (tr[0].x, tr[0].y);
        const float r = pinball::ballR * s * 1.2f;
        g.setGradientFill (ColourGradient (Colours::white, c.x - r * 0.4f, c.y - r * 0.5f, Colour (0xff7a7f99), c.x + r, c.y + r, true));
        g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    }

    // the score, like on a real machine (a dot-matrix display)
    auto disp = Rectangle<float> (table.getX() + 20.0f, table.getY() + 12.0f, table.getWidth() - 40.0f, 34.0f);
    g.setColour (Colour (0xff1a0d05)); g.fillRoundedRectangle (disp, 4.0f);
    g.setColour (Colour (0xffff8a1a).withAlpha (0.08f));
    for (float x = disp.getX() + 2; x < disp.getRight(); x += 4) for (float y = disp.getY() + 2; y < disp.getBottom(); y += 4) g.fillRect (x, y, 2.0f, 2.0f);
    g.setColour (Colour (0xffff9a2a)); g.setFont (cat::lcdFont (30.0f));
    const int sc = roundToInt (shownScore);
    String scoreText = String (sc);
    for (int i = scoreText.length() - 3; i > 0; i -= 3) scoreText = scoreText.substring (0, i) + "," + scoreText.substring (i);
    g.drawText (scoreText, disp.reduced (10, 0).toNearestInt(), Justification::centredLeft);
    const int combo = e.combo.load();
    if (combo > 1) g.drawText ("COMBO x" + String (combo), disp.reduced (10, 0).toNearestInt(), Justification::centredRight);
}

void TableView::mouseDown (const MouseEvent& ev)
{
    dragging = bumperAt (ev.position);
    if (dragging >= 0 && ev.mods.isPopupMenu()) { processor.engine.bumpers[(size_t) dragging].on = false; dragging = -1; processor.currentPreset = -1; return; }
    if (dragging < 0 && ! ev.mods.isPopupMenu() && ev.getNumberOfClicks() == 1) processor.engine.dropBall();
}

void TableView::mouseDrag (const MouseEvent& ev)
{
    if (dragging < 0) return;
    auto& b = processor.engine.bumpers[(size_t) dragging];
    const auto t = toTable (ev.position);
    const float r = b.r.load();
    b.x = jlimit (r + 0.02f, pinball::tableW - r - 0.02f, t.x);
    b.y = jlimit (0.12f + r, pinball::tableH - 0.25f - r, t.y);    // not over the score, not in the flippers
    processor.currentPreset = -1;
}

void TableView::mouseUp (const MouseEvent&) { dragging = -1; }

void TableView::mouseDoubleClick (const MouseEvent& ev)
{
    if (bumperAt (ev.position) >= 0) return;
    const auto t = toTable (ev.position);
    for (auto& b : processor.engine.bumpers)
        if (! b.on.load())
        {
            b.x = jlimit (0.08f, 0.92f, t.x); b.y = jlimit (0.16f, pinball::tableH - 0.3f, t.y); b.r = 0.045f; b.on = true;
            processor.currentPreset = -1;
            return;
        }
}

void TableView::mouseWheelMove (const MouseEvent& ev, const MouseWheelDetails& w)
{
    const int k = bumperAt (ev.position);
    if (k < 0) return;
    auto& b = processor.engine.bumpers[(size_t) k];
    b.r = jlimit (0.018f, 0.11f, b.r.load() * (w.deltaY > 0 ? 1.1f : 1.0f / 1.1f));
}

//==============================================================================
PinballCatEditor::PinballCatEditor (PinballCatProcessor& p) : processor (p)
{
    addAndMakeVisible (presetBar);
    addAndMakeVisible (table);
    for (auto* b : { &multiball, &tilt })
    {
        b->setColour (TextButton::buttonColourId, Colour (0xff24194f));
        b->setColour (TextButton::textColourOffId, yellow);
        addAndMakeVisible (*b);
    }
    multiball.setTooltip ("+ BALL: drop one more ball onto the table now");
    tilt.setTooltip ("TILT: shake the table - every ball gets a random push");
    multiball.onClick = [this] { processor.engine.dropBall(); };
    tilt.onClick = [this] { processor.engine.tilt(); };

    struct C { cat::ParamCombo* c; const char* tip; };
    for (auto& c : { C { &layout, "The table: where the bumpers are (you can move them, add and remove them on the table)" },
                     C { &flip, "How often the flippers kick the balls back up (and the THUMP plays)" },
                     C { &key, "The key of the notes" }, C { &scale, "The scale: higher bumpers play higher notes of it" },
                     C { &octave, "All notes an octave lower / higher" },
                     C { &quantize, "QUANTIZE: the notes wait for the next 1/16 or 1/8 - tight with the beat. Off = the free timing of the balls" },
                     C { &sound, "The sound of the notes: mallet (marimba), bell, pluck, glass, chip" } })
    { c.c->getCombo().setTooltip (c.tip); addAndMakeVisible (*c.c); }
    struct S { cat::LineSlider* s; const char* tip; Colour a, b; };
    for (auto& s : { S { &balls, "How many balls are on the table (more balls = more notes)", purple, cyan },
                     S { &gravity, "GRAVITY: low = floaty and slow, high = fast and busy", purple, cyan },
                     S { &bounce, "BOUNCE: how much speed a ball keeps after a hit", purple, cyan },
                     S { &speed, "SPEED: the whole table faster or slower (slow motion!)", purple, cyan },
                     S { &thump, "THUMP: a soft kick drum every time the flippers kick", purple, pink },
                     S { &decay, "DECAY: how long each note rings", pink, yellow },
                     S { &reverb, "REVERB: the room", pink, yellow },
                     S { &output, "OUTPUT: the level", pink, yellow } })
    { s.s->setColours (s.a, s.b); s.s->getSlider().setTooltip (s.tip); addAndMakeVisible (*s.s); }
    chordFollow.setTooltip ("CHORD FOLLOW: hold a chord on the keys - the bumpers play its notes instead of the scale");
    midiOut.setTooltip ("MIDI OUT: the notes also go to the DAW - put another instrument on them, or record them");
    for (auto* t : { &chordFollow, &midiOut }) addAndMakeVisible (*t);
    keys.setLowestVisibleKey (48);
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, pink.withAlpha (0.7f));
    addAndMakeVisible (keys);
    setSize (designW, designH);
    startTimerHz (60);
}

PinballCatEditor::~PinballCatEditor() { stopTimer(); }

void PinballCatEditor::paint (Graphics& g)
{
    g.setGradientFill (ColourGradient (Colour (0xff120a2c), 0.0f, 0.0f, Colour (0xff06040f), 0.0f, (float) getHeight(), false));
    g.fillAll();
    // the title, in neon
    g.setFont (cat::lcdFont (48.0f));
    for (int i = 3; i >= 1; --i) { g.setColour (pink.withAlpha (0.12f)); g.drawText ("PINBALL-CAT", 540 - i, 10 - i, 480, 50, Justification::centredLeft); }
    g.setColour (pink); g.drawText ("PINBALL-CAT", 540, 10, 480, 50, Justification::centredLeft);
    g.setColour (dimC); g.setFont (cat::catFont (12.0f, false));
    g.drawText ("every bumper is a note - the flippers kick on the beat", 542, 54, 480, 16, Justification::centredLeft);
    auto section = [&] (int y, int h, const String& t)
    {
        auto r = Rectangle<float> (530.0f, (float) y, 530.0f, (float) h);
        g.setColour (panelC); g.fillRoundedRectangle (r, 10.0f);
        g.setColour (edgeC); g.drawRoundedRectangle (r, 10.0f, 1.0f);
        g.setColour (cyan); g.setFont (cat::catFont (11.0f, true));
        g.drawText (t, r.reduced (14, 8).withHeight (14).toNearestInt(), Justification::topLeft);
    };
    section (122, 182, "THE TABLE");
    section (314, 132, "THE MUSIC");
    section (456, 132, "THE SOUND");
}

void PinballCatEditor::resized()
{
    table.setBounds (16, 16, 500, 748);
    presetBar.setBounds (530, 78, 360, 32);
    multiball.setBounds (898, 78, 78, 32);
    tilt.setBounds (982, 78, 78, 32);

    const int x = 544, w = 240, x2 = 804;
    layout.setBounds (x, 146, w, 28);
    flip.setBounds (x2, 146, w, 28);
    balls.setBounds (x, 182, w, 38);
    gravity.setBounds (x2, 182, w, 38);
    bounce.setBounds (x, 222, w, 38);
    speed.setBounds (x2, 222, w, 38);
    thump.setBounds (x, 262, w, 38);

    key.setBounds (x, 338, 116, 28);
    octave.setBounds (x + 124, 338, 116, 28);
    scale.setBounds (x2, 338, w, 28);
    quantize.setBounds (x, 374, w, 28);
    chordFollow.setBounds (x2, 375, 118, 26);
    midiOut.setBounds (x2 + 124, 375, 116, 26);

    sound.setBounds (x, 480, w, 28);
    decay.setBounds (x2, 474, w, 38);
    reverb.setBounds (x, 514, w, 38);
    output.setBounds (x2, 514, w, 38);

    keys.setBounds (530, 604, 530, 160);
}

void PinballCatEditor::timerCallback() { table.tick(); }
