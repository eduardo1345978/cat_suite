#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int W = 1280, H = 800;
    const Colour bg      (0xff0e0f12);
    const Colour surface (0xff15161a);
    const Colour line    (0xff26282e);
    const Colour text    (0xffd9dbe0);
    const Colour dim     (0xff6c707a);
    const Colour accent  (0xffc9a7ff);
    const char* noteName (int n) { static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return names[((n % 12) + 12) % 12]; }
}

//==============================================================================
OrbitView::OrbitView (DriftCatProcessor& p) : processor (p)
{
    setTooltip ("THE GENERATOR: one ring per loop. A dot goes round; at the top the loop plays a note. The rings have different lengths, so the notes keep meeting in new ways.");
    startTimerHz (30);
}

void OrbitView::paint (Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const float maxR = jmin (getWidth(), getHeight()) * 0.46f;
    const int loops = roundToInt (processor.p ("loops"));
    const bool on = processor.p ("gen") > 0.5f;
    // the drone: a soft circle in the middle, as loud as the output
    const float level = jlimit (0.0f, 1.0f, processor.engine.outLevel.load() * 1.6f);
    g.setGradientFill (ColourGradient (accent.withAlpha (0.10f + 0.25f * level), c, accent.withAlpha (0.0f), c.translated (maxR * 0.3f, 0), true));
    g.fillEllipse (Rectangle<float> (maxR * 0.6f, maxR * 0.6f).withCentre (c));
    for (int k = 0; k < drift::maxLoops; ++k)
    {
        const float r = maxR * (0.32f + 0.13f * (float) k);
        const bool active = on && k < loops;
        g.setColour (active ? text.withAlpha (0.35f) : line);
        g.drawEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c), 1.0f);
        if (! active) continue;
        // the top = where a note is played
        g.setColour (dim);
        g.drawLine (c.x, c.y - r - 4, c.x, c.y - r + 4, 1.0f);
        const float pos = processor.engine.loopPos[(size_t) k].load();
        const float a = pos * MathConstants<float>::twoPi;
        const Point<float> p (c.x + std::sin (a) * r, c.y - std::cos (a) * r);
        const float flash = processor.engine.loopFlash[(size_t) k].load();
        // a short tail behind the dot
        Path tail; tail.addCentredArc (c.x, c.y, r, r, 0, a - 0.5f, a, true);
        g.setColour (accent.withAlpha (0.35f));
        g.strokePath (tail, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        const float dot = 4.0f + 8.0f * flash;
        g.setColour (accent.withAlpha (0.2f + 0.5f * flash));
        g.fillEllipse (Rectangle<float> (dot * 2.5f, dot * 2.5f).withCentre (p));
        g.setColour (Colours::white.withAlpha (0.6f + 0.4f * flash));
        g.fillEllipse (Rectangle<float> (dot, dot).withCentre (p));
        const int note = processor.engine.loopNote[(size_t) k].load();
        if (flash > 0.05f && note > 0)
        {
            g.setColour (text.withAlpha (flash));
            g.setFont (FontOptions (12.0f, Font::bold));
            g.drawText (String (noteName (note)) + String (note / 12 - 1), Rectangle<float> (60, 16).withCentre (p.translated (0, -16)).toNearestInt(), Justification::centred);
        }
    }
    g.setColour (dim);
    g.setFont (FontOptions (11.0f));
    g.drawText (on ? "GENERATOR ON" : "GENERATOR OFF - play your keys", getLocalBounds().removeFromBottom (18), Justification::centred);
}

//==============================================================================
void DriftLaf::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider&)
{
    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float ang = start + pos * (end - start);
    auto at = [c] (float a, float d) { return Point<float> (c.x + std::sin (a) * d, c.y - std::cos (a) * d); };
    const float inner = jmax (4.0f, r - 10.0f);
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (end - start) * (float) i / 10.0f;
        g.setColour ((float) i / 10.0f <= pos + 0.001f ? text.withAlpha (0.55f) : line.brighter (0.2f));
        g.drawLine (Line<float> (at (a, r - 1.0f), at (a, r - (i % 5 == 0 ? 5.0f : 3.0f))), 1.0f);
    }
    Path arc; arc.addCentredArc (c.x, c.y, inner + 3.0f, inner + 3.0f, 0, start, ang, true);
    g.setColour (accent);
    g.strokePath (arc, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::butt));
    g.setColour (line.brighter (0.35f));
    g.drawEllipse (Rectangle<float> (inner * 2, inner * 2).withCentre (c), 1.0f);
    g.setColour (text);
    g.drawLine (Line<float> (at (ang, inner * 0.25f), at (ang, inner)), 1.5f);
}

//==============================================================================
cat::Knob* DriftCatEditor::knob (const char* id, const char* caption)
{
    auto* k = knobs.add (new cat::Knob (processor.apvts, id, caption, &processor.midiLearn, accent));
    k->setTextColour (dim.brighter (0.5f));
    addAndMakeVisible (k);
    byId[id] = k;
    return k;
}

cat::ParamCombo* DriftCatEditor::combo (const char* id, const char* caption)
{
    auto* c = combos.add (new cat::ParamCombo (processor.apvts, id, caption, &processor.midiLearn, 0));
    addAndMakeVisible (c);
    byId[id] = c;
    return c;
}

DriftCatEditor::DriftCatEditor (DriftCatProcessor& p) : processor (p)
{
    setLookAndFeel (&laf);
    addAndMakeVisible (orbits);
    addAndMakeVisible (presetBar);
    addAndMakeVisible (diceButton);
    diceButton.setTooltip ("DICE: a new ambient machine (scale, key, oscillators, effects). Undo brings the old one back.");
    diceButton.onClick = [this] { processor.randomise(); };
    genToggle = std::make_unique<cat::ParamToggle> (processor.apvts, "gen", "GENERATOR", &processor.midiLearn);
    addAndMakeVisible (*genToggle);

    combo ("scale", ""); combo ("key", "");
    knob ("octave", "OCTAVE"); knob ("loops", "LOOPS"); knob ("length", "LENGTH"); knob ("density", "DENSITY"); knob ("octjump", "OCT JUMP");
    for (int i = 1; i <= drift::numDrones; ++i)
    {
        const String n (i);
        combo (("d" + n + "type").toRawUTF8(), "");
        knob (("d" + n + "int").toRawUTF8(), "PITCH");
        knob (("d" + n + "lvl").toRawUTF8(), "LEVEL");
    }
    for (int i = 1; i <= drift::numVoiceTypes; ++i)
    {
        const String n (i);
        combo (("v" + n + "type").toRawUTF8(), "");
        knob (("v" + n + "lvl").toRawUTF8(), "LEVEL");
    }
    knob ("vgain", "VOICES"); knob ("attack", "ATTACK"); knob ("hold", "HOLD"); knob ("release", "RELEASE"); knob ("drift", "DRIFT");
    knob ("cutoff", "CUTOFF"); knob ("breath", "BREATH"); knob ("smear", "SMEAR"); knob ("shimmer", "SHIMMER");
    knob ("warp", "TAPE"); knob ("lofi", "LO-FI"); knob ("size", "SIZE"); knob ("mix", "ROOM"); knob ("level", "VOLUME");

    keys.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xffd4d6dc));
    keys.setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff1a1b20));
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, accent.withAlpha (0.8f));
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, accent.withAlpha (0.25f));
    keys.setOctaveForMiddleC (4);
    keys.setKeyWidth (22.0f);
    keys.setLowestVisibleKey (36);
    // dark keys, like the rest of the screen (a white keyboard glares under a dark panel)
    keys.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, juce::Colour (0xff1a1a20));
    keys.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, juce::Colour (0xff8a8a94));
    keys.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xff202026));
    keys.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff3c3c44));
    keys.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff111114));
    keys.setColour (juce::MidiKeyboardComponent::textLabelColourId, juce::Colour (0xff8a8a94));
    addAndMakeVisible (keys);
    setSize (W, H);
}

DriftCatEditor::~DriftCatEditor() { setLookAndFeel (nullptr); }

void DriftCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (FontOptions (13.0f, Font::bold).withKerningFactor (0.25f));
    g.drawText ("DRIFT-CAT", 28, 20, 200, 22, Justification::left);
    for (auto& s : sections)
    {
        g.setColour (surface);
        g.fillRoundedRectangle (s.r.toFloat(), 8.0f);
        g.setColour (line);
        g.drawRoundedRectangle (s.r.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setColour (dim);
        g.setFont (FontOptions (10.5f, Font::bold).withKerningFactor (0.15f));
        g.drawText (s.title, s.r.reduced (12, 6).withHeight (14), Justification::left);
    }
}

void DriftCatEditor::resized()
{
    presetBar.setBounds (W - 28 - 90 - 420, 16, 420, 30);
    diceButton.setBounds (W - 28 - 80, 16, 80, 30);
    sections.clear();

    // left column: the orbits; right: the generator and the drone
    orbits.setBounds (16, 56, 424, 452);
    auto gen = Rectangle<int> (452, 60, W - 468, 128);
    sections.push_back ({ "GENERATOR", gen });
    {
        auto r = gen.reduced (12).withTrimmedTop (16);
        genToggle->setBounds (r.removeFromLeft (110).withSizeKeepingCentre (110, 30));
        r.removeFromLeft (10);
        auto col = r.removeFromLeft (170);
        place ("scale", col.removeFromTop (col.getHeight() / 2).reduced (0, 6));
        place ("key", col.reduced (0, 6));
        r.removeFromLeft (10);
        const int kw = r.getWidth() / 5;
        for (auto* id : { "octave", "loops", "length", "density", "octjump" }) place (id, r.removeFromLeft (kw));
    }
    auto dr = Rectangle<int> (452, 198, W - 468, 150);
    sections.push_back ({ "DRONE", dr });
    {
        auto r = dr.reduced (12).withTrimmedTop (16);
        const int sw = r.getWidth() / drift::numDrones;
        for (int i = 1; i <= drift::numDrones; ++i)
        {
            auto s = r.removeFromLeft (sw).reduced (6, 0);
            const String n (i);
            place ("d" + n + "type", s.removeFromTop (28));
            place ("d" + n + "int", s.removeFromLeft (s.getWidth() / 2));
            place ("d" + n + "lvl", s);
        }
    }
    auto vo = Rectangle<int> (452, 358, W - 468, 150);
    sections.push_back ({ "VOICES", vo });
    {
        auto r = vo.reduced (12).withTrimmedTop (16);
        auto types = r.removeFromLeft (r.getWidth() * 55 / 100);
        const int sw = types.getWidth() / drift::numVoiceTypes;
        for (int i = 1; i <= drift::numVoiceTypes; ++i)
        {
            auto s = types.removeFromLeft (sw).reduced (4, 0);
            const String n (i);
            place ("v" + n + "type", s.removeFromTop (28));
            place ("v" + n + "lvl", s);
        }
        const int kw = r.getWidth() / 5;
        for (auto* id : { "vgain", "attack", "hold", "release", "drift" }) place (id, r.removeFromLeft (kw));
    }
    auto fx = Rectangle<int> (16, 520, W - 32, 136);
    sections.push_back ({ "SPACE", fx });
    {
        auto r = fx.reduced (12).withTrimmedTop (16);
        const int kw = r.getWidth() / 9;
        for (auto* id : { "cutoff", "breath", "smear", "shimmer", "warp", "lofi", "size", "mix", "level" }) place (id, r.removeFromLeft (kw));
    }
    keys.setBounds (16, 668, W - 32, 116);
}
