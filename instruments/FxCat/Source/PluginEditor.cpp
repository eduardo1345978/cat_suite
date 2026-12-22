#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int W = 1180, H = 790;
    const Colour bg      (0xff0e0f12);
    const Colour surface (0xff16171c);
    const Colour line    (0xff2a2c33);
    const Colour text    (0xffe4e6ea);
    const Colour dim     (0xff7a7e88);
    const Colour accent  (0xffff6b5e);
    const Colour realCol (0xffffc26b);
    const Colour finCol  (0xff8fd3ff);

    Colour kindColour (int kind)
    {
        if (kind <= fx::Sweep)      return Colour (0xff7fd1ff);
        if (kind <= fx::Glitch)     return Colour (0xffffd166);
        if (kind <= fx::Space)      return Colour (0xff9be38a);
        if (kind <= fx::Hiss)       return Colour (0xffff9ecf);
        return Colour (0xffc39bff);
    }
    const char* keyName (int i) { static const char* n[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return n[i % 12]; }
    String pct (double v) { return v < 0 ? String ("auto") : String (roundToInt (v * 100)) + " %"; }
    bool isAudioFile (const String& f) { return File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"); }

    // the three groups of the selected sound
    const Rectangle<int> synthArea  (326, 58, 470, 130), finishArea (806, 58, 358, 130), realArea (326, 198, 838, 130);
}

//==============================================================================
SlotPad::SlotPad (FxCatProcessor& p, int i, std::function<void (int)> sel) : processor (p), index (i), onSelect (std::move (sel))
{
    setTooltip ("Click: listen and pick this sound. Drag it out: drop it as a WAV into your DAW. Drop a sample here: it becomes the REAL part. Key "
                + String (keyName (i)) + " plays it (every octave).");
    lock.setButtonText ("lock");
    lock.setTooltip ("LOCK: GENERATE leaves this sound alone.");
    lock.setToggleState (processor.slot (i).locked, dontSendNotification);
    lock.onClick = [this] { processor.slot (index).locked = lock.getToggleState(); repaint(); };
    addAndMakeVisible (lock);
}

void SlotPad::resized() { lock.setBounds (getWidth() - 58, getHeight() - 26, 54, 22); }

bool SlotPad::isInterestedInFileDrag (const StringArray& files) { return files.size() > 0 && isAudioFile (files[0]); }

void SlotPad::filesDropped (const StringArray& files, int, int)
{
    dropHover = false;
    if (files.size() > 0 && processor.loadUserSample (index, File (files[0]))) { onSelect (index); processor.audition (index); }
    repaint();
}

void SlotPad::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    const auto& s = processor.slot (index);
    const bool sel = processor.selected.load() == index;
    const Colour c = kindColour (s.recipe.kind);
    const float on = processor.playing[(size_t) index].load();
    g.setColour (surface.interpolatedWith (c, 0.06f + 0.10f * on + (dropHover ? 0.25f : 0.0f)));
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (sel || dropHover ? c : line);
    g.drawRoundedRectangle (b, 10.0f, sel ? 2.0f : 1.0f);

    g.setColour (c);
    g.setFont (FontOptions (19.0f, Font::bold));
    g.drawText (keyName (index), b.reduced (12, 7).removeFromTop (22), Justification::topLeft);
    g.setColour (text);
    g.setFont (FontOptions (13.0f, Font::bold));
    g.drawText (s.recipe.name(), b.reduced (12, 7).withTrimmedLeft (34).removeFromTop (22), Justification::centredLeft);
    if (s.recipe.realSource == fx::numReal && s.user != nullptr)
    {
        g.setColour (realCol);
        g.setFont (FontOptions (10.0f, Font::bold));
        g.drawText ("YOUR SAMPLE", b.reduced (12, 9).removeFromTop (18), Justification::topRight);
    }
    else if (s.locked)
    {
        g.setColour (c.withAlpha (0.9f));
        g.setFont (FontOptions (10.0f, Font::bold));
        g.drawText ("LOCKED", b.reduced (12, 9).removeFromTop (18), Justification::topRight);
    }
    auto wave = b.reduced (12, 0).withTrimmedTop (34).withTrimmedBottom (30);
    if (! s.peaks.empty())
    {
        Path p;
        const float mid = wave.getCentreY(), h = wave.getHeight() * 0.5f;
        const int np = (int) s.peaks.size();
        for (int i = 0; i < np; ++i)
        {
            const float x = wave.getX() + wave.getWidth() * (float) i / (float) (np - 1);
            const float y = h * jmin (1.0f, s.peaks[(size_t) i]);
            p.addRectangle (x, mid - y, jmax (1.0f, wave.getWidth() / (float) np - 0.5f), jmax (1.0f, 2 * y));
        }
        g.setColour (c.withAlpha (0.75f));
        g.fillPath (p);
    }
    g.setColour (dim);
    g.setFont (FontOptions (10.5f));
    g.drawText (dropHover ? "drop to use as REAL" : "drag me out", b.reduced (12, 7).removeFromBottom (18), Justification::bottomLeft);
}

void SlotPad::mouseDown (const MouseEvent&)
{
    dragging = false;
    onSelect (index);
    processor.audition (index);
}

void SlotPad::mouseDrag (const MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 10) return;
    dragging = true;
    const auto f = processor.writeWav (index);
    if (f.existsAsFile())
        DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

//==============================================================================
FxCatEditor::Tweak& FxCatEditor::tweak (const String& id, const String& caption, double lo, double hi, double def, const String& tip,
                                       std::function<void (fx::Recipe&, double)> set, std::function<double (const fx::Recipe&)> get,
                                       std::function<String (double)> textFn)
{
    auto* t = tweaks.add (new Tweak());
    auto& s = t->slider;
    s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 16);
    s.setRange (lo, hi, 0.0);
    s.setDoubleClickReturnValue (true, def);
    s.setTooltip (tip);
    s.textFromValueFunction = textFn;
    s.onValueChange = [this, &s, set]
    {
        if (updating) return;
        set (processor.slot (processor.selected.load()).recipe, s.getValue());
        processor.changed (processor.selected.load());
    };
    s.onDragEnd = [this] { processor.audition (processor.selected.load()); };
    refreshers.push_back ([this, &s, get] { s.setValue (get (processor.slot (processor.selected.load()).recipe), dontSendNotification); s.updateText(); });
    t->label.setText (caption, dontSendNotification);
    t->label.setJustificationType (Justification::centred);
    t->label.setColour (Label::textColourId, dim.brighter (0.4f));
    t->label.setFont (FontOptions (11.0f, Font::bold));
    addAndMakeVisible (s); addAndMakeVisible (t->label);
    tweakById[id] = t;
    return *t;
}

FxCatEditor::FxCatEditor (FxCatProcessor& p) : processor (p)
{
    setLookAndFeel (&laf);
    addAndMakeVisible (presetBar);

    genCombo = std::make_unique<cat::ParamCombo> (processor.apvts, "gen", "", &processor.midiLearn, 0);
    barsCombo = std::make_unique<cat::ParamCombo> (processor.apvts, "bars", "", &processor.midiLearn, 0);
    syncToggle = std::make_unique<cat::ParamToggle> (processor.apvts, "sync", "TEMPO SYNC", &processor.midiLearn);
    syncToggle->setTooltip ("TEMPO SYNC: risers, downlifters, sweeps and whooshes last exactly 1, 2, 4 or 8 bars at your song's tempo.");
    toneKnob = std::make_unique<cat::Knob> (processor.apvts, "tone", "TONE", &processor.midiLearn, accent);
    volumeKnob = std::make_unique<cat::Knob> (processor.apvts, "volume", "VOLUME", &processor.midiLearn, accent);
    toneKnob->getSlider().setTooltip ("TONE: a filter on everything. The mod wheel closes it, as if the sound moved far away.");
    for (auto* c : std::initializer_list<Component*> { genCombo.get(), barsCombo.get(), syncToggle.get(), toneKnob.get(), volumeKnob.get() }) addAndMakeVisible (c);

    generateButton.setColour (TextButton::buttonColourId, accent);
    generateButton.setColour (TextButton::textColourOffId, Colour (0xff160807));
    generateButton.setTooltip ("GENERATE: a brand new random sound in the selected slot, from the kind chosen above. Locked slots stay.");
    generateButton.onClick = [this] { processor.generate (processor.selected.load()); processor.audition (processor.selected.load()); showSlot(); };
    allButton.setTooltip ("ALL 12: new sounds in every slot that isn't locked.");
    allButton.onClick = [this] { processor.generateAll(); showSlot(); };
    saveButton.setTooltip ("SAVE WAV: save the selected sound as a file (or just drag the pad into your DAW).");
    saveButton.onClick = [this]
    {
        const auto& s = processor.slot (processor.selected.load());
        chooser = std::make_unique<FileChooser> ("Save the sound", File::getSpecialLocation (File::userMusicDirectory).getChildFile ("FX-Cat " + s.recipe.name() + ".wav"), "*.wav");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f != File()) processor.writeWav (processor.selected.load(), f.withFileExtension ("wav"));
        });
    };
    loadButton.setTooltip ("LOAD SAMPLE: your own recording becomes the REAL part of this sound (or drop a file on a pad).");
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Your sample for the REAL part", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            if (fc.getResult().existsAsFile() && processor.loadUserSample (processor.selected.load(), fc.getResult())) { processor.audition (processor.selected.load()); showSlot(); }
        });
    };
    for (auto* b : { &generateButton, &allButton, &saveButton, &loadButton }) addAndMakeVisible (b);

    for (int i = 0; i < FxCatProcessor::numSlots; ++i)
        addAndMakeVisible (pads.add (new SlotPad (processor, i, [this] (int s) { select (s); })));

    // ---- SYNTH ----
    tweak ("length", "LENGTH", 0.25, 4.0, 1.0, "LENGTH: shorter or longer (tempo-synced transitions follow the bars instead).",
           [] (fx::Recipe& r, double v) { r.length = (float) v; }, [] (const fx::Recipe& r) { return (double) r.length; }, [] (double v) { return "x" + String (v, 2); })
        .slider.setSkewFactorFromMidPoint (1.0);
    tweak ("pitch", "PITCH", -24.0, 24.0, 0.0, "PITCH: the whole sound up or down in semitones.",
           [] (fx::Recipe& r, double v) { r.pitch = (float) v; }, [] (const fx::Recipe& r) { return (double) r.pitch; }, [] (double v) { return (v > 0 ? "+" : "") + String (roundToInt (v)) + " st"; });
    tweak ("tone", "BRIGHT", -1.0, 1.0, 0.0, "BRIGHT: the synth part darker or brighter.",
           [] (fx::Recipe& r, double v) { r.tone = (float) v; }, [] (const fx::Recipe& r) { return (double) r.tone; }, [] (double v) { return (v > 0 ? "+" : "") + String (roundToInt (v * 100)) + " %"; });
    tweak ("grit", "GRIT", 0.0, 1.0, 0.0, "GRIT: bit crush on the synth part, from warm to wrecked.",
           [] (fx::Recipe& r, double v) { r.grit = (float) v; }, [] (const fx::Recipe& r) { return (double) r.grit; }, pct);
    tweak ("space", "SPACE", -0.01, 1.0, -0.01, "SPACE: the room around the sound (all the way left = auto).",
           [] (fx::Recipe& r, double v) { r.space = v < 0 ? -1.0f : (float) v; }, [] (const fx::Recipe& r) { return r.space < 0 ? -0.01 : (double) r.space; }, pct);
    // ---- FINISH ----
    tweak ("punch", "PUNCH", -0.01, 1.0, -0.01, "PUNCH: parallel compression - a squashed copy mixed in, so the sound gets dense and hits harder (left = auto).",
           [] (fx::Recipe& r, double v) { r.punch = v < 0 ? -1.0f : (float) v; }, [] (const fx::Recipe& r) { return r.punch < 0 ? -0.01 : (double) r.punch; }, pct);
    tweak ("dirt", "DIRT", -0.01, 1.0, -0.01, "DIRT: saturation like a tape pushed too hard (left = auto).",
           [] (fx::Recipe& r, double v) { r.dirt = v < 0 ? -1.0f : (float) v; }, [] (const fx::Recipe& r) { return r.dirt < 0 ? -0.01 : (double) r.dirt; }, pct);
    tweak ("weight", "WEIGHT", -0.01, 1.0, -0.01, "WEIGHT: more low end (left = auto).",
           [] (fx::Recipe& r, double v) { r.weight = v < 0 ? -1.0f : (float) v; }, [] (const fx::Recipe& r) { return r.weight < 0 ? -0.01 : (double) r.weight; }, pct);
    tweak ("air", "AIR", -0.01, 1.0, -0.01, "AIR: more sparkle on top (left = auto).",
           [] (fx::Recipe& r, double v) { r.air = v < 0 ? -1.0f : (float) v; }, [] (const fx::Recipe& r) { return r.air < 0 ? -0.01 : (double) r.air; }, pct);
    // ---- REAL ----
    tweak ("mix", "SYNTH / REAL", -0.01, 1.0, -0.01, "SYNTH / REAL: 0 = only the synth, 100 % = only the recording (left = auto, as the kind suggests).",
           [] (fx::Recipe& r, double v) { r.realMix = v < 0 ? -1.0f : (float) v; }, [] (const fx::Recipe& r) { return r.realMix < 0 ? -0.01 : (double) r.realMix; },
           [] (double v) { return v < 0 ? String ("auto") : String (roundToInt ((1 - v) * 100)) + " / " + String (roundToInt (v * 100)); });
    tweak ("rpitch", "REAL PITCH", -24.0, 24.0, 0.0, "REAL PITCH: the recording up or down (on top of PITCH).",
           [] (fx::Recipe& r, double v) { r.realPitch = (float) v; }, [] (const fx::Recipe& r) { return (double) r.realPitch; }, [] (double v) { return (v > 0 ? "+" : "") + String (roundToInt (v)) + " st"; });
    tweak ("stretch", "STRETCH", 0.25, 4.0, 1.0, "STRETCH: the recording slower or faster in time, the pitch stays.",
           [] (fx::Recipe& r, double v) { r.stretch = (float) v; }, [] (const fx::Recipe& r) { return (double) r.stretch; }, [] (double v) { return "x" + String (v, 2); })
        .slider.setSkewFactorFromMidPoint (1.0);
    tweak ("chop", "CHOP", -0.01, 1.0, -0.01, "CHOP: 0 = the recording as it is, 100 % = chopped into grains, scattered, flipped and detuned (left = auto).",
           [] (fx::Recipe& r, double v) { r.chop = v < 0 ? -1.0f : (float) v; }, [] (const fx::Recipe& r) { return r.chop < 0 ? -0.01 : (double) r.chop; }, pct);

    for (auto* t : tweaks) t->slider.setColour (Slider::rotarySliderFillColourId, accent);
    for (auto id : { "punch", "dirt", "weight", "air" }) tweakById[id]->slider.setColour (Slider::rotarySliderFillColourId, finCol);
    for (auto id : { "mix", "rpitch", "stretch", "chop" }) tweakById[id]->slider.setColour (Slider::rotarySliderFillColourId, realCol);

    source.addItem ("Auto (as the kind suggests)", 1);
    auto names = fx::realNames();
    for (int i = 0; i < names.size(); ++i) source.addItem (names[i], i + 2);
    source.addItem ("Your sample", fx::numReal + 2);
    source.setTooltip ("SOURCE: which recording goes into the REAL part. Pick Your sample after LOAD SAMPLE (or drop a file on a pad).");
    source.onChange = [this]
    {
        if (updating) return;
        auto& s = processor.slot (processor.selected.load());
        s.recipe.realSource = source.getSelectedId() - 2;
        if (s.recipe.realSource >= 0 && s.recipe.realMix < 0.0f) s.recipe.realMix = 0.5f;   // picking a source means you want to hear it
        processor.changed (processor.selected.load());
        processor.audition (processor.selected.load());
        showSlot();
    };
    addAndMakeVisible (source);

    reverse.setTooltip ("REVERSE: play it backwards.");
    reverse.onClick = [this]
    {
        if (updating) return;
        processor.slot (processor.selected.load()).recipe.reverse = reverse.getToggleState();
        processor.changed (processor.selected.load());
    };
    addAndMakeVisible (reverse);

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
    showSlot();
    startTimerHz (20);
}

FxCatEditor::~FxCatEditor() { setLookAndFeel (nullptr); }

void FxCatEditor::select (int i)
{
    processor.selected = i;
    showSlot();
    for (auto* p : pads) p->repaint();
}

void FxCatEditor::showSlot()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const auto& s = processor.slot (processor.selected.load());
    for (auto& f : refreshers) f();
    reverse.setToggleState (s.recipe.reverse, dontSendNotification);
    source.setSelectedId (jlimit (-1, fx::numReal, s.recipe.realSource) + 2, dontSendNotification);
    for (int i = 0; i < pads.size(); ++i) pads[i]->lock.setToggleState (processor.slot (i).locked, dontSendNotification);
    repaint();
}

void FxCatEditor::timerCallback()
{
    if (const auto v = processor.version.load(); v != seenVersion) { seenVersion = v; showSlot(); }
    for (auto* p : pads) p->repaint();
}

void FxCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (FontOptions (13.0f, Font::bold).withKerningFactor (0.25f));
    g.drawText ("FX-CAT", 28, 20, 120, 22, Justification::left);
    g.setColour (dim);
    g.setFont (FontOptions (11.5f));
    g.drawText (processor.slot (processor.selected.load()).recipe.name() + " on key " + keyName (processor.selected.load()), 120, 20, 300, 22, Justification::left);
    auto panel = [&g] (Rectangle<int> r, const String& title, Colour c)
    {
        g.setColour (surface); g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (line); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        g.setColour (c); g.setFont (FontOptions (10.5f, Font::bold).withKerningFactor (0.15f));
        g.drawText (title, r.reduced (14, 7).withHeight (14), Justification::left);
    };
    panel ({ 16, 58, 300, 270 }, "GENERATOR", dim);
    panel (synthArea, "SYNTH", accent);
    panel (finishArea, "FINISH", finCol);
    panel (realArea, "REAL", realCol);
}

void FxCatEditor::resized()
{
    presetBar.setBounds (W - 28 - 420, 16, 420, 30);
    // generator
    genCombo->setBounds (30, 82, 272, 30);
    generateButton.setBounds (30, 122, 180, 48);
    allButton.setBounds (218, 122, 84, 48);
    syncToggle->setBounds (30, 180, 130, 30);
    barsCombo->setBounds (168, 180, 134, 30);
    toneKnob->setBounds (30, 220, 90, 100);
    volumeKnob->setBounds (124, 220, 90, 100);
    saveButton.setBounds (218, 226, 84, 40);
    reverse.setBounds (218, 274, 90, 30);

    auto inner = [] (Rectangle<int> area) { return area.reduced (8).withTrimmedTop (16); };
    auto lay = [this] (Rectangle<int> r, std::initializer_list<const char*> ids)
    {
        const int kw = r.getWidth() / (int) ids.size();
        for (auto* id : ids)
        {
            auto c = r.removeFromLeft (kw);
            auto* t = tweakById[id];
            t->label.setBounds (c.removeFromTop (14));
            t->slider.setBounds (c.reduced (4, 0));
        }
    };
    lay (inner (synthArea), { "length", "pitch", "tone", "grit", "space" });
    lay (inner (finishArea), { "punch", "dirt", "weight", "air" });
    {
        auto r = inner (realArea);
        auto left = r.removeFromLeft (220).reduced (6, 4);
        source.setBounds (left.removeFromTop (30));
        left.removeFromTop (10);
        loadButton.setBounds (left.removeFromTop (34));
        lay (r, { "mix", "rpitch", "stretch", "chop" });
    }

    const int top = 340, ph = 120, gap = 10;
    const int pw = (W - 32 - 5 * gap) / 6;
    for (int i = 0; i < pads.size(); ++i)
        pads[i]->setBounds (16 + (i % 6) * (pw + gap), top + (i / 6) * (ph + gap), pw, ph);
    keys.setBounds (16, top + 2 * (ph + gap) + 4, W - 32, H - (top + 2 * (ph + gap) + 4) - 16);
}
