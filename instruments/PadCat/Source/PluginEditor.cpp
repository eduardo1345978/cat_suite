#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int W = 1180, H = 760;
    const Colour bg      (0xff0f0e12);
    const Colour surface (0xff17151b);
    const Colour line    (0xff2a2730);
    const Colour text    (0xffe4dfe6);
    const Colour dim     (0xff7a7482);

    /** The mood's colours: two hues the ribbons drift between. */
    std::pair<Colour, Colour> moodColours (const String& mood)
    {
        if (mood == "GLASS")  return { Colour (0xff9ee7ff), Colour (0xffd9c7ff) };
        if (mood == "DARK")   return { Colour (0xff7b5cff), Colour (0xff2f6f8f) };
        if (mood == "DREAMY") return { Colour (0xffffa6d8), Colour (0xffa8b8ff) };
        return { Colour (0xffffb38a), Colour (0xffffd98a) };   // WARM
    }

    String moodOf (const PadCatProcessor& p)
    {
        const int i = p.currentPreset.load();
        return isPositiveAndBelow (i, (int) PadCatProcessor::presets().size()) ? String (PadCatProcessor::presets()[(size_t) i].category) : String ("WARM");
    }
}

//==============================================================================
AuroraView::AuroraView (PadCatProcessor& p) : processor (p)
{
    setTooltip ("Every note you hold is a ribbon of light. It swells with the attack, breathes with MOTION and fades with the release.");
    startTimerHz (30);
}

void AuroraView::timerCallback()
{
    t += 1.0f / 30.0f;
    for (size_t i = 0; i < shown.size(); ++i)
        shown[i] += (processor.engine.uiLevel[i].load() - shown[i]) * 0.12f;
    repaint();
}

void AuroraView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (Colour (0xff0b0a0e));
    g.fillRoundedRectangle (b, 10.0f);
    const auto [c1, c2] = moodColours (moodOf (processor));
    const float motion = processor.p ("motion"), bright = jlimit (0.0f, 1.0f, std::log2 (processor.p ("cutoff") / 60.0f) / 8.0f);

    // a faint horizon glow so it is never black
    g.setGradientFill (ColourGradient (c1.withAlpha (0.10f), b.getCentreX(), b.getBottom(), Colours::transparentBlack, b.getCentreX(), b.getY(), false));
    g.fillRoundedRectangle (b, 10.0f);

    bool any = false;
    for (size_t i = 0; i < shown.size(); ++i)
    {
        const float lv = shown[i];
        if (lv < 0.01f) continue;
        any = true;
        const int note = processor.engine.uiNote[i].load();
        const float pitch = note >= 0 ? jlimit (0.0f, 1.0f, ((float) note - 30.0f) / 60.0f) : 0.5f;
        const float yBase = b.getBottom() - 30.0f - pitch * (b.getHeight() - 70.0f);
        const Colour col = c1.interpolatedWith (c2, pitch).withMultipliedBrightness (0.7f + 0.3f * bright);
        for (int layer = 0; layer < 3; ++layer)
        {
            Path p;
            const float phase = (float) i * 1.7f + (float) layer * 0.9f;
            const float amp = (8.0f + 22.0f * lv) * (1.0f + motion * 0.8f);
            for (float x = 0.0f; x <= b.getWidth(); x += 6.0f)
            {
                const float u = x / b.getWidth();
                const float y = yBase + std::sin (u * 6.0f + t * (0.35f + 0.25f * motion) + phase) * amp
                                      + std::sin (u * 13.0f - t * 0.6f + phase * 2.0f) * amp * 0.3f;
                if (x == 0.0f) p.startNewSubPath (b.getX() + x, y); else p.lineTo (b.getX() + x, y);
            }
            g.setColour (col.withAlpha (jmin (1.0f, lv * 1.6f) * (layer == 0 ? 0.75f : 0.22f)));
            g.strokePath (p, PathStrokeType (layer == 0 ? 2.0f : 10.0f + 8.0f * (float) layer, PathStrokeType::curved));
        }
    }
    if (! any)
    {
        g.setColour (dim);
        g.setFont (FontOptions (13.0f));
        g.drawText ("hold a chord", b, Justification::centred);
    }
}

//==============================================================================
void PadLaf::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider&)
{
    const auto b = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float ang = start + pos * (end - start);
    const float inner = jmax (4.0f, r - 8.0f);
    Path track; track.addCentredArc (c.x, c.y, inner + 3.0f, inner + 3.0f, 0, start, end, true);
    g.setColour (line.brighter (0.25f));
    g.strokePath (track, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
    Path arc; arc.addCentredArc (c.x, c.y, inner + 3.0f, inner + 3.0f, 0, start, ang, true);
    g.setColour (accent);
    g.strokePath (arc, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (surface.brighter (0.12f));
    g.fillEllipse (Rectangle<float> (inner * 1.6f, inner * 1.6f).withCentre (c));
    g.setColour (text);
    const Point<float> tip (c.x + std::sin (ang) * inner * 0.7f, c.y - std::cos (ang) * inner * 0.7f);
    g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre (tip));
}

//==============================================================================
cat::Knob* PadCatEditor::knob (const char* id, const char* caption)
{
    auto* k = knobs.add (new cat::Knob (processor.apvts, id, caption, &processor.midiLearn, laf.accent));
    k->setTextColour (dim.brighter (0.5f));
    addAndMakeVisible (k);
    byId[id] = k;
    return k;
}

cat::ParamCombo* PadCatEditor::combo (const char* id, const char* caption)
{
    auto* c = combos.add (new cat::ParamCombo (processor.apvts, id, caption, &processor.midiLearn, 0));
    addAndMakeVisible (c);
    byId[id] = c;
    return c;
}

PadCatEditor::PadCatEditor (PadCatProcessor& p) : processor (p)
{
    setLookAndFeel (&laf);
    addAndMakeVisible (aurora);
    addAndMakeVisible (presetBar);
    addAndMakeVisible (diceButton);
    diceButton.setTooltip ("DICE: a new pad. Undo brings the old one back.");
    diceButton.onClick = [this] { processor.randomise(); };

    knob ("shape", "SHAPE"); knob ("unison", "VOICES"); knob ("detune", "DETUNE"); knob ("spread", "WIDTH"); knob ("sub", "SUB");
    combo ("airtype", ""); knob ("air", "AIR");
    knob ("cutoff", "CUTOFF"); knob ("reso", "RESONANCE"); knob ("bloom", "BLOOM"); knob ("bloomt", "BLOOM TIME");
    knob ("attack", "ATTACK"); knob ("decay", "DECAY"); knob ("sustain", "SUSTAIN"); knob ("release", "RELEASE");
    knob ("motion", "MOTION"); knob ("drift", "DRIFT"); knob ("warmth", "WARMTH");
    knob ("chorus", "CHORUS"); knob ("size", "SIZE"); knob ("damp", "DARKNESS"); knob ("mix", "ROOM"); knob ("level", "VOLUME");

    auto tip = [this] (const char* id, const char* t) { if (auto* k = dynamic_cast<cat::Knob*> (byId[id])) k->getSlider().setTooltip (t); };
    tip ("shape", "SHAPE: the oscillators morph from a soft sine, through triangle and saw, to a hollow square.");
    tip ("bloom", "BLOOM: how far the filter opens by itself on every note. BLOOM TIME: how slowly.");
    tip ("motion", "MOTION: the filter breathes and a gentle vibrato arrives once a note has settled. The mod wheel moves it.");
    tip ("drift", "DRIFT: every voice wanders slightly in pitch on its own, like an old analogue synth.");
    tip ("warmth", "WARMTH: a soft tube that rounds the sound and adds body.");
    tip ("air", "AIR: a layer on top - glass partials, a breathy choir or soft breath.");

    keys.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xffdcd8de));
    keys.setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff1c1a20));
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
    startTimerHz (4);
    timerCallback();
}

PadCatEditor::~PadCatEditor() { setLookAndFeel (nullptr); }

void PadCatEditor::timerCallback()
{
    const auto m = moodOf (processor);
    if (m == mood) return;
    mood = m;
    laf.accent = moodColours (mood).first;
    for (auto* k : knobs) k->repaint();
    keys.setColour (MidiKeyboardComponent::keyDownOverlayColourId, laf.accent.withAlpha (0.8f));
    keys.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, laf.accent.withAlpha (0.25f));
    repaint();
}

void PadCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (FontOptions (13.0f, Font::bold).withKerningFactor (0.25f));
    g.drawText ("PAD-CAT", 28, 20, 120, 22, Justification::left);
    g.setColour (laf.accent);
    g.setFont (FontOptions (11.0f, Font::bold).withKerningFactor (0.2f));
    g.drawText (mood, 120, 20, 120, 22, Justification::left);
    for (auto& s : sections)
    {
        g.setColour (surface);
        g.fillRoundedRectangle (s.r.toFloat(), 10.0f);
        g.setColour (line);
        g.drawRoundedRectangle (s.r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        g.setColour (dim);
        g.setFont (FontOptions (10.5f, Font::bold).withKerningFactor (0.15f));
        g.drawText (s.title, s.r.reduced (14, 7).withHeight (14), Justification::left);
    }
}

void PadCatEditor::resized()
{
    presetBar.setBounds (W - 28 - 90 - 420, 16, 420, 30);
    diceButton.setBounds (W - 28 - 80, 16, 80, 30);
    sections.clear();

    aurora.setBounds (16, 58, W - 32, 210);

    auto row = [this] (Rectangle<int> area, const char* title, std::initializer_list<const char*> ids)
    {
        sections.push_back ({ title, area });
        auto r = area.reduced (10).withTrimmedTop (16);
        const int kw = r.getWidth() / (int) ids.size();
        for (auto* id : ids) place (id, r.removeFromLeft (kw));
    };
    const int top = 280, h = 150, gap = 10;
    // row 1: BODY | AIR | FILTER
    row ({ 16, top, 470, h }, "BODY", { "shape", "unison", "detune", "spread", "sub" });
    {
        Rectangle<int> a (16 + 470 + gap, top, 180, h);
        sections.push_back ({ "AIR", a });
        auto r = a.reduced (10).withTrimmedTop (16);
        place ("airtype", r.removeFromTop (28).reduced (4, 0));
        place ("air", r);
    }
    row ({ 16 + 470 + gap + 180 + gap, top, W - 32 - 470 - 180 - 2 * gap, h }, "FILTER", { "cutoff", "reso", "bloom", "bloomt" });
    // row 2: ENVELOPE | SOUL | SPACE
    const int top2 = top + h + gap;
    row ({ 16, top2, 380, h }, "ENVELOPE", { "attack", "decay", "sustain", "release" });
    row ({ 16 + 380 + gap, top2, 290, h }, "SOUL", { "motion", "drift", "warmth" });
    row ({ 16 + 380 + gap + 290 + gap, top2, W - 32 - 380 - 290 - 2 * gap, h }, "SPACE", { "chorus", "size", "damp", "mix", "level" });

    keys.setBounds (16, top2 + h + gap, W - 32, H - (top2 + h + gap) - 16);
}
