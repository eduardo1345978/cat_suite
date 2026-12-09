#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int W = 1180, H = 790;
    const Colour bg      (0xff0e0f12);
    const Colour surface (0xff15161a);
    const Colour line    (0xff26282e);
    const Colour text    (0xffd9dbe0);
    const Colour dim     (0xff6c707a);
    const Colour accent  (0xff6fe3c1);   // forwards grains, knobs
    const Colour pink    (0xffff7eb6);   // backwards grains, movement
    const char* moveIds[] { "position", "size", "density", "spray", "pitch", "pspread", "reverse", "width", "tone", "feedback", "mix", "space" };
}

//==============================================================================
void MemoryView::timerCallback()
{
    // every visible grain leaves a short-lived spark, so the cloud draws trails
    const auto area = getLocalBounds().toFloat().reduced (14.0f, 24.0f);
    for (auto& s : sparks) s.life -= 0.09f;
    sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (const Spark& s) { return s.life <= 0.0f; }), sparks.end());
    for (size_t k = 0; k < processor.engine.grainPos.size(); ++k)
    {
        const float gp = processor.engine.grainPos[k].load();
        if (gp < 0.0f || sparks.size() > 400) continue;
        const float a = processor.engine.grainAmp[k].load();
        const float semis = jlimit (-30.0f, 30.0f, processor.engine.grainPitch[k].load());
        const Point<float> p (area.getX() + gp * area.getWidth(), area.getCentreY() - semis / 30.0f * area.getHeight() * 0.5f);
        sparks.push_back ({ p, 0.35f + 0.65f * a, 2.0f + 4.0f * a, processor.engine.grainRate[k].load() < 0.0f });
    }
    // the reading point glides (it shows the LFO moving POSITION)
    const float moved = processor.movedTo[0].load();
    auto* posParam = processor.apvts.getParameter ("position");
    const float target = (moved >= 0.0f ? posParam->getNormalisableRange().convertFrom0to1 (moved) : processor.p ("position")) / 8.0f;
    shownPos = shownPos < 0.0f ? target : shownPos + (target - shownPos) * 0.3f;
    repaint();
}

void MemoryView::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (surface);
    g.fillRoundedRectangle (b, 10.0f);
    const auto area = b.reduced (14.0f, 24.0f);
    const int N = grain::Engine::overviewSize;
    const int newest = processor.engine.overviewNewest.load();
    const bool frozen = processor.p ("freeze") > 0.5f;
    const Colour wave = frozen ? Colour (0xff8fd3ff) : text;

    // pitch guide lines: 0, +-12, +-24 semitones
    for (int st : { -24, -12, 0, 12, 24 })
    {
        const float y = area.getCentreY() - (float) st / 30.0f * area.getHeight() * 0.5f;
        g.setColour (line.withAlpha (st == 0 ? 0.9f : 0.45f));
        g.drawHorizontalLine ((int) y, area.getX(), area.getRight());
        if (st != 0) { g.setColour (dim.withAlpha (0.6f)); g.setFont (FontOptions (9.5f)); g.drawText ((st > 0 ? "+" : "") + String (st), Rectangle<float> (area.getX() - 12, y - 6, 24, 12), Justification::centred); }
    }
    // the waveform of the memory as a soft filled shape, oldest on the left
    Path shape;
    const float w = area.getWidth() / (float) (N - 1);
    shape.startNewSubPath (area.getX(), area.getCentreY());
    for (int i = 0; i < N; ++i)
    {
        const float v = jlimit (0.0f, 1.0f, std::sqrt (processor.engine.overview[(size_t) ((newest + i) % N)].load()));
        shape.lineTo (area.getX() + (float) i * w, area.getCentreY() - v * area.getHeight() * 0.42f);
    }
    for (int i = N - 1; i >= 0; --i)
    {
        const float v = jlimit (0.0f, 1.0f, std::sqrt (processor.engine.overview[(size_t) ((newest + i) % N)].load()));
        shape.lineTo (area.getX() + (float) i * w, area.getCentreY() + v * area.getHeight() * 0.42f);
    }
    shape.closeSubPath();
    g.setGradientFill (ColourGradient (wave.withAlpha (0.05f), area.getX(), 0, wave.withAlpha (0.28f), area.getRight(), 0, false));
    g.fillPath (shape);

    // the reading range: POSITION back from now, +- SPRAY
    const float spray = processor.p ("spray") / 8.0f;
    const float cx = area.getRight() - shownPos * area.getWidth();
    const auto zone = Rectangle<float> (cx - spray * 0.5f * area.getWidth(), area.getY(), jmax (2.0f, spray * area.getWidth()), area.getHeight());
    g.setGradientFill (ColourGradient (accent.withAlpha (0.0f), zone.getX(), 0, accent.withAlpha (0.0f), zone.getRight(), 0, false));
    { ColourGradient cg (accent.withAlpha (0.0f), zone.getX(), 0, accent.withAlpha (0.0f), zone.getRight(), 0, false); cg.addColour (0.5, accent.withAlpha (0.12f)); g.setGradientFill (cg); }
    g.fillRect (zone);
    g.setColour (accent.withAlpha (0.6f));
    g.drawVerticalLine ((int) cx, area.getY(), area.getBottom());

    // the grains: a glow and a core, older sparks fade
    for (auto& s : sparks)
    {
        const Colour c = s.rev ? pink : accent;
        g.setColour (c.withAlpha (0.10f * s.life));
        g.fillEllipse (Rectangle<float> (s.size * 4.0f, s.size * 4.0f).withCentre (s.p));
        g.setColour (c.withAlpha (0.85f * s.life));
        g.fillEllipse (Rectangle<float> (s.size, s.size).withCentre (s.p));
    }

    g.setColour (dim);
    g.setFont (FontOptions (11.0f));
    auto top = b.reduced (14, 5).removeFromTop (15), bottom = b.reduced (14, 5).removeFromBottom (15);
    const auto sample = processor.sampleName();
    g.setColour (sample.isNotEmpty() ? Colour (0xffffd27a) : dim);
    g.drawText (sample.isNotEmpty() ? "SAMPLE: " + sample
                : processor.isInstrument() ? String ("BUILT-IN SOUND  -  drop a sound file here, play it from the keys")
                                           : String ("MEMORY  -  drop a sound file here"), top, Justification::left);
    g.setColour (dim);
    if (dragging)
    {
        g.setColour (accent.withAlpha (0.15f)); g.fillRoundedRectangle (b, 10.0f);
        g.setColour (accent); g.drawRoundedRectangle (b.reduced (1.0f), 10.0f, 2.0f);
        g.setFont (FontOptions (20.0f, Font::bold)); g.drawText ("drop to load the sample", b, Justification::centred);
        g.setFont (FontOptions (11.0f)); g.setColour (dim);
    }
    String status = String (processor.engine.activeGrains.load()) + " grains";
    if (processor.p ("keys") > 0.5f) status = (processor.engine.gateLevel.load() > 0.02f ? "KEYS ON  -  " : "KEYS: play a note  -  ") + status;
    if (processor.p ("sync") > 0.5f) status = "SYNC  -  " + status;
    g.drawText (status, top, Justification::right);
    g.drawText ("8 s ago", bottom, Justification::left);
    g.setColour (frozen ? Colour (0xff8fd3ff) : dim);
    g.drawText (sample.isNotEmpty() ? "SAMPLE (held)" : frozen ? "FROZEN" : "now", bottom, Justification::right);
    g.setColour (dim.withAlpha (0.7f));
    g.drawText ("up = higher pitch    pink = backwards", bottom, Justification::centred);
}

bool MemoryView::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files) if (f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".aif") || f.endsWithIgnoreCase (".aiff")
                              || f.endsWithIgnoreCase (".flac") || f.endsWithIgnoreCase (".mp3") || f.endsWithIgnoreCase (".ogg")) return true;
    return false;
}

void MemoryView::filesDropped (const StringArray& files, int, int)
{
    dragging = false;
    for (auto& f : files) if (processor.loadSampleFile (File (f))) break;
    repaint();
}

//==============================================================================
void LfoScope::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (bg);
    g.fillRoundedRectangle (b, 6.0f);
    const float depth = processor.p (k == 0 ? "lfo1depth" : "lfo2depth");
    Path p;
    const int n = (int) history.size();
    for (int i = 0; i < n; ++i)
    {
        const float v = history[(size_t) ((head + i) % n)];
        const Point<float> pt (b.getX() + 4 + (b.getWidth() - 8) * (float) i / (float) (n - 1), b.getCentreY() - v * (b.getHeight() * 0.5f - 6));
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }
    g.setColour (pink.withAlpha (0.25f + 0.75f * depth));
    g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved));
    const float v = history[(size_t) ((head + n - 1) % n)];
    g.fillEllipse (Rectangle<float> (6, 6).withCentre ({ b.getRight() - 4, b.getCentreY() - v * (b.getHeight() * 0.5f - 6) }));
}

//==============================================================================
void GrainLaf::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s)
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
    // MOVE: where the LFO has pushed this knob right now (a pink dot and a thin pink arc)
    const float moved = (float) s.getProperties().getWithDefault ("moved", -1.0f);
    if (moved >= 0.0f)
    {
        const float ma = start + moved * (end - start);
        Path m; m.addCentredArc (c.x, c.y, inner + 3.0f, inner + 3.0f, 0, jmin (ang, ma), jmax (ang, ma), true);
        g.setColour (pink.withAlpha (0.7f));
        g.strokePath (m, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (pink);
        g.fillEllipse (Rectangle<float> (6, 6).withCentre (at (ma, inner + 3.0f)));
    }
    g.setColour (line.brighter (0.35f));
    g.drawEllipse (Rectangle<float> (inner * 2, inner * 2).withCentre (c), 1.0f);
    g.setColour (text);
    g.drawLine (Line<float> (at (ang, inner * 0.25f), at (ang, inner)), 1.5f);
}

//==============================================================================
GrainCatEditor::GrainCatEditor (GrainCatProcessor& p) : processor (p)
{
    setLookAndFeel (&laf);
    addAndMakeVisible (memory);
    addAndMakeVisible (presetBar);
    addAndMakeVisible (diceButton);
    addAndMakeVisible (scope1);
    addAndMakeVisible (scope2);
    diceButton.setTooltip ("DICE: a new grain cloud (with movement). Undo brings the old one back.");
    diceButton.onClick = [this] { processor.randomise(); };
    addAndMakeVisible (sampleButton);
    addAndMakeVisible (clearButton);
    sampleButton.setTooltip ("LOAD SAMPLE: put a sound file (wav, aiff, flac, mp3) into the memory. You can also drag it onto the memory.");
    clearButton.setTooltip ("LIVE INPUT: forget the sample, grain the track's sound again.");
    sampleButton.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Load a sample into Grain-Cat", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            if (fc.getResult().existsAsFile()) processor.loadSampleFile (fc.getResult());
        });
    };
    clearButton.onClick = [this] { processor.clearSampleFile(); };
    for (auto [id, cap] : std::initializer_list<std::pair<const char*, const char*>> { { "freeze", "FREEZE" }, { "sync", "SYNC" }, { "keys", "KEYS" } })
    {
        auto* t = toggles.add (new cat::ParamToggle (processor.apvts, id, cap, &processor.midiLearn));
        addAndMakeVisible (t);
        byId[id] = t;
    }
    for (auto* id : { "pmode", "scale", "division", "lfo1target", "lfo1shape", "lfo2target", "lfo2shape" })
    {
        auto* c = combos.add (new cat::ParamCombo (processor.apvts, id, "", &processor.midiLearn, 0));
        addAndMakeVisible (c);
        byId[id] = c;
    }
    for (auto [id, cap] : std::initializer_list<std::pair<const char*, const char*>> {
            { "density", "DENSITY" }, { "size", "SIZE" }, { "position", "POSITION" }, { "spray", "SPRAY" },
            { "pitch", "PITCH" }, { "pspread", "SPREAD" }, { "reverse", "REVERSE" }, { "width", "WIDTH" },
            { "window", "SHAPE" }, { "feedback", "FEEDBACK" }, { "tone", "TONE" }, { "space", "SPACE" }, { "spacesize", "ROOM" },
            { "mix", "DRY/WET" }, { "level", "VOLUME" }, { "release", "RELEASE" },
            { "lfo1rate", "RATE" }, { "lfo1depth", "DEPTH" }, { "lfo2rate", "RATE" }, { "lfo2depth", "DEPTH" } })
    {
        auto* k = knobs.add (new cat::Knob (processor.apvts, id, cap, &processor.midiLearn, accent));
        k->setTextColour (dim.brighter (0.5f));
        addAndMakeVisible (k);
        byId[id] = k;
    }
    if (processor.isInstrument())
    {
        clearButton.setButtonText ("BUILT-IN");
        clearButton.setTooltip ("BUILT-IN: forget the sample, go back to Grain-Cat Keys' own sound.");
        if (auto* k = byId["keys"]) k->setVisible (false);    // the instrument always plays from the keys
        if (auto* m = byId["mix"]) m->setVisible (false);     // and has no dry sound to mix
    }
    setSize (W, H);
    startTimerHz (30);
}

GrainCatEditor::~GrainCatEditor() { setLookAndFeel (nullptr); }

void GrainCatEditor::timerCallback()
{
    // show the LFOs on the knobs they move
    for (int t = 0; t < 12; ++t)
        if (auto* k = dynamic_cast<cat::Knob*> (byId[moveIds[t]]))
        {
            const float v = processor.movedTo[(size_t) t].load();
            auto& s = k->getSlider();
            const float old = (float) s.getProperties().getWithDefault ("moved", -1.0f);
            if (std::abs (old - v) > 0.002f) { s.getProperties().set ("moved", v); s.repaint(); }
        }
    // the scale only matters in Scale mode, the grid only with SYNC, RELEASE only with KEYS
    if (auto* c = byId["scale"]) c->setAlpha (processor.p ("pmode") > 2.5f ? 1.0f : 0.35f);
    if (auto* c = byId["division"]) c->setAlpha (processor.p ("sync") > 0.5f ? 1.0f : 0.35f);
    if (auto* c = byId["release"]) c->setAlpha (processor.p ("keys") > 0.5f ? 1.0f : 0.35f);
    clearButton.setEnabled (processor.sampleName().isNotEmpty());
    if (auto* c = byId["density"]) c->setAlpha (processor.p ("sync") > 0.5f ? 0.6f : 1.0f);
}

void GrainCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (FontOptions (13.0f, Font::bold).withKerningFactor (0.25f));
    g.drawText (processor.isInstrument() ? "GRAIN-CAT KEYS" : "GRAIN-CAT", 28, 20, 150, 22, Justification::left);
    for (auto& s : sections)
    {
        g.setColour (surface);
        g.fillRoundedRectangle (s.r.toFloat(), 8.0f);
        g.setColour (line);
        g.drawRoundedRectangle (s.r.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setColour (s.title.startsWith ("MOVE") ? pink.withAlpha (0.8f) : dim);
        g.setFont (FontOptions (10.5f, Font::bold).withKerningFactor (0.15f));
        g.drawText (s.title, s.r.reduced (12, 6).withHeight (14), Justification::left);
    }
}

void GrainCatEditor::resized()
{
    presetBar.setBounds (W - 28 - 90 - 440, 16, 440, 30);
    sampleButton.setBounds (180, 16, 120, 30);
    clearButton.setBounds (306, 16, 100, 30);
    diceButton.setBounds (W - 28 - 80, 16, 80, 30);
    memory.setBounds (16, 60, W - 32, 200);
    sections.clear();
    auto knobRow = [this] (Rectangle<int> r, std::initializer_list<const char*> ids)
    {
        const int kw = r.getWidth() / (int) ids.size();
        for (auto* id : ids) place (id, r.removeFromLeft (kw));
    };
    const int y1 = 272, h1 = 150;
    auto grains = Rectangle<int> (16, y1, 500, h1);
    sections.push_back ({ "GRAINS", grains });
    knobRow (grains.reduced (12).withTrimmedTop (16), { "density", "size", "position", "spray" });

    auto pitch = Rectangle<int> (528, y1, W - 544, h1);
    sections.push_back ({ "PITCH & DIRECTION", pitch });
    {
        auto r = pitch.reduced (12).withTrimmedTop (16);
        auto col = r.removeFromLeft (140);
        place ("pmode", col.removeFromTop (col.getHeight() / 2).withSizeKeepingCentre (136, 28));
        place ("scale", col.withSizeKeepingCentre (136, 28));
        r.removeFromLeft (6);
        knobRow (r, { "pitch", "pspread", "reverse", "width" });
    }

    const int y2 = y1 + h1 + 12, h2 = 150;
    auto moveBox = [&] (int x, int w, int n)
    {
        auto box = Rectangle<int> (x, y2, w, h2);
        sections.push_back ({ "MOVE " + String (n), box });
        auto r = box.reduced (12).withTrimmedTop (16);
        auto col = r.removeFromLeft (122);
        const String pre = "lfo" + String (n);
        place (pre + "target", col.removeFromTop (34).withSizeKeepingCentre (120, 28));
        place (pre + "shape", col.removeFromTop (34).withSizeKeepingCentre (120, 28));
        (n == 1 ? scope1 : scope2).setBounds (col.reduced (0, 4));
        r.removeFromLeft (4);
        knobRow (r, { (pre + "rate").toRawUTF8(), (pre + "depth").toRawUTF8() });
    };
    const int mw = 372;
    moveBox (16, mw, 1);
    moveBox (16 + mw + 12, mw, 2);
    auto rk = Rectangle<int> (16 + 2 * (mw + 12), y2, W - 32 - 2 * (mw + 12), h2);
    sections.push_back ({ "RHYTHM & KEYS", rk });
    {
        auto r = rk.reduced (12).withTrimmedTop (16);
        auto col = r.removeFromLeft (150);
        auto row1 = col.removeFromTop (col.getHeight() / 2);
        place ("sync", row1.removeFromLeft (70).withSizeKeepingCentre (66, 34));
        place ("division", row1.withSizeKeepingCentre (76, 28));
        place ("keys", col.removeFromLeft (70).withSizeKeepingCentre (66, 34));
        place ("release", r);
    }

    const int y3 = y2 + h2 + 12;
    auto out = Rectangle<int> (16, y3, W - 32, H - y3 - 16);
    sections.push_back ({ "SHAPE, SPACE, OUTPUT", out });
    {
        auto r = out.reduced (12).withTrimmedTop (16);
        place ("freeze", r.removeFromLeft (140).withSizeKeepingCentre (130, 44));
        r.removeFromLeft (8);
        knobRow (r, { "window", "feedback", "tone", "space", "spacesize", "mix", "level" });
    }
}
