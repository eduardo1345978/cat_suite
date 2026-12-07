#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int W = 1100, H = 600;
    const Colour bg      (0xff0e0f12);
    const Colour surface (0xff15161a);
    const Colour line    (0xff26282e);
    const Colour text    (0xffd9dbe0);
    const Colour dim     (0xff6c707a);
    const Colour accent  (0xff6fe3c1);
}

void MemoryView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (surface);
    g.fillRoundedRectangle (b, 8.0f);
    const auto area = b.reduced (12.0f, 22.0f);
    const int N = grain::Engine::overviewSize;
    const int newest = processor.engine.overviewNewest.load();
    const bool frozen = processor.p ("freeze") > 0.5f;
    // the waveform of the memory, oldest on the left
    const float w = area.getWidth() / (float) N;
    for (int i = 0; i < N; ++i)
    {
        const float v = jlimit (0.0f, 1.0f, std::sqrt (processor.engine.overview[(size_t) ((newest + i) % N)].load()));
        const float h = jmax (1.0f, v * area.getHeight());
        g.setColour ((frozen ? Colour (0xff8fd3ff) : text).withAlpha (0.18f + 0.3f * v));
        g.fillRect (area.getX() + (float) i * w, area.getCentreY() - h * 0.5f, jmax (1.0f, w - 0.5f), h);
    }
    // the reading range: POSITION back from now, +- SPRAY
    const float pos = processor.p ("position") / 8.0f, spray = processor.p ("spray") / 8.0f;
    const float cx = area.getRight() - pos * area.getWidth();
    g.setColour (accent.withAlpha (0.07f));
    g.fillRect (Rectangle<float> (cx - spray * 0.5f * area.getWidth(), area.getY(), jmax (2.0f, spray * area.getWidth()), area.getHeight()));
    g.setColour (accent.withAlpha (0.5f));
    g.drawVerticalLine ((int) cx, area.getY(), area.getBottom());
    // the grains
    Random r (7);
    for (int k = 0; k < (int) processor.engine.grainPos.size(); ++k)
    {
        const float gp = processor.engine.grainPos[(size_t) k].load();
        if (gp < 0.0f) continue;
        const float a = processor.engine.grainAmp[(size_t) k].load();
        const Point<float> p (area.getX() + gp * area.getWidth(), area.getY() + (0.15f + 0.7f * r.nextFloat()) * area.getHeight());
        g.setColour (accent.withAlpha (0.15f * a));
        g.fillEllipse (Rectangle<float> (16, 16).withCentre (p));
        g.setColour (accent.withAlpha (0.4f + 0.6f * a));
        g.fillEllipse (Rectangle<float> (5, 5).withCentre (p));
    }
    g.setColour (dim);
    g.setFont (FontOptions (11.0f));
    g.drawText ("8 s ago", b.reduced (12, 4).removeFromBottom (14), Justification::left);
    g.drawText (frozen ? "FROZEN" : "now", b.reduced (12, 4).removeFromBottom (14), Justification::right);
    g.drawText (String (processor.engine.activeGrains.load()) + " grains", b.reduced (12, 4).removeFromTop (14), Justification::right);
    g.drawText ("MEMORY", b.reduced (12, 4).removeFromTop (14), Justification::left);
}

void GrainLaf::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider&)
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

GrainCatEditor::GrainCatEditor (GrainCatProcessor& p) : processor (p)
{
    setLookAndFeel (&laf);
    addAndMakeVisible (memory);
    addAndMakeVisible (presetBar);
    addAndMakeVisible (diceButton);
    diceButton.setTooltip ("DICE: a new grain cloud. Undo brings the old one back.");
    diceButton.onClick = [this] { processor.randomise(); };
    freezeToggle = std::make_unique<cat::ParamToggle> (processor.apvts, "freeze", "FREEZE", &processor.midiLearn);
    addAndMakeVisible (*freezeToggle);
    modeCombo = std::make_unique<cat::ParamCombo> (processor.apvts, "pmode", "", &processor.midiLearn, 0);
    addAndMakeVisible (*modeCombo);
    for (auto [id, cap] : std::initializer_list<std::pair<const char*, const char*>> {
            { "density", "DENSITY" }, { "size", "SIZE" }, { "position", "POSITION" }, { "spray", "SPRAY" },
            { "pitch", "PITCH" }, { "pspread", "SPREAD" }, { "reverse", "REVERSE" }, { "width", "WIDTH" },
            { "window", "SHAPE" }, { "feedback", "FEEDBACK" }, { "tone", "TONE" }, { "mix", "DRY/WET" }, { "level", "VOLUME" } })
    {
        auto* k = knobs.add (new cat::Knob (processor.apvts, id, cap, &processor.midiLearn, accent));
        k->setTextColour (dim.brighter (0.5f));
        addAndMakeVisible (k);
        byId[id] = k;
    }
    setSize (W, H);
}

GrainCatEditor::~GrainCatEditor() { setLookAndFeel (nullptr); }

void GrainCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (FontOptions (13.0f, Font::bold).withKerningFactor (0.25f));
    g.drawText ("GRAIN-CAT", 28, 20, 200, 22, Justification::left);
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

void GrainCatEditor::resized()
{
    presetBar.setBounds (W - 28 - 90 - 420, 16, 420, 30);
    diceButton.setBounds (W - 28 - 80, 16, 80, 30);
    memory.setBounds (16, 60, W - 32, 170);
    sections.clear();
    auto grains = Rectangle<int> (16, 242, 520, 160);
    sections.push_back ({ "GRAINS", grains });
    {
        auto r = grains.reduced (12).withTrimmedTop (18);
        const int kw = r.getWidth() / 4;
        for (auto* id : { "density", "size", "position", "spray" }) place (id, r.removeFromLeft (kw));
    }
    auto pitch = Rectangle<int> (548, 242, W - 564, 160);
    sections.push_back ({ "PITCH & DIRECTION", pitch });
    {
        auto r = pitch.reduced (12).withTrimmedTop (18);
        modeCombo->setBounds (r.removeFromLeft (150).withSizeKeepingCentre (150, 28));
        r.removeFromLeft (8);
        const int kw = r.getWidth() / 4;
        for (auto* id : { "pitch", "pspread", "reverse", "width" }) place (id, r.removeFromLeft (kw));
    }
    auto out = Rectangle<int> (16, 414, W - 32, 170);
    sections.push_back ({ "SHAPE, FREEZE, OUTPUT", out });
    {
        auto r = out.reduced (12).withTrimmedTop (18);
        freezeToggle->setBounds (r.removeFromLeft (150).withSizeKeepingCentre (140, 44));
        r.removeFromLeft (8);
        const int kw = r.getWidth() / 5;
        for (auto* id : { "window", "feedback", "tone", "mix", "level" }) place (id, r.removeFromLeft (kw));
    }
}
