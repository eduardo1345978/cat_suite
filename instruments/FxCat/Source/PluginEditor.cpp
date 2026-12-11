#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int W = 1180, H = 760;
    const Colour bg      (0xff0e0f12);
    const Colour surface (0xff16171c);
    const Colour line    (0xff2a2c33);
    const Colour text    (0xffe4e6ea);
    const Colour dim     (0xff7a7e88);
    const Colour accent  (0xffff6b5e);

    /** Each family of sounds has its colour. */
    Colour kindColour (int kind)
    {
        if (kind <= fx::Sweep)      return Colour (0xff7fd1ff);   // transitions
        if (kind <= fx::Glitch)     return Colour (0xffffd166);   // game
        if (kind <= fx::Space)      return Colour (0xff9be38a);   // atmosphere
        if (kind <= fx::Hiss)       return Colour (0xffff9ecf);   // cat
        return Colour (0xffc39bff);                               // impossible
    }
    const char* keyName (int i) { static const char* n[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return n[i % 12]; }
}

//==============================================================================
SlotPad::SlotPad (FxCatProcessor& p, int i, std::function<void (int)> sel) : processor (p), index (i), onSelect (std::move (sel))
{
    setTooltip ("Click: listen and pick this sound. Drag it out: drop the sound as a WAV into your DAW. Key " + String (keyName (i)) + " plays it (every octave).");
    lock.setButtonText ("lock");
    lock.setTooltip ("LOCK: GENERATE leaves this sound alone.");
    lock.setToggleState (processor.slot (i).locked, dontSendNotification);
    lock.onClick = [this] { processor.slot (index).locked = lock.getToggleState(); repaint(); };
    addAndMakeVisible (lock);
}

void SlotPad::resized() { lock.setBounds (getWidth() - 58, getHeight() - 26, 54, 22); }

void SlotPad::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    const auto& s = processor.slot (index);
    const bool sel = processor.selected.load() == index;
    const Colour c = kindColour (s.recipe.kind);
    const float on = processor.playing[(size_t) index].load();
    g.setColour (surface.interpolatedWith (c, 0.06f + 0.10f * on));
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (sel ? c : line);
    g.drawRoundedRectangle (b, 10.0f, sel ? 2.0f : 1.0f);

    // the key and the name
    g.setColour (c);
    g.setFont (FontOptions (20.0f, Font::bold));
    g.drawText (keyName (index), b.reduced (12, 8).removeFromTop (24), Justification::topLeft);
    g.setColour (text);
    g.setFont (FontOptions (13.0f, Font::bold));
    g.drawText (s.recipe.name(), b.reduced (12, 8).withTrimmedLeft (34).removeFromTop (24), Justification::centredLeft);
    if (s.locked)
    {
        g.setColour (c.withAlpha (0.9f));
        g.setFont (FontOptions (10.0f, Font::bold));
        g.drawText ("LOCKED", b.reduced (12, 10).removeFromTop (20), Justification::topRight);
    }
    // the sound's picture
    auto wave = b.reduced (12, 0).withTrimmedTop (40).withTrimmedBottom (32);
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
    g.drawText ("drag me out", b.reduced (12, 8).removeFromBottom (18), Justification::bottomLeft);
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
    generateButton.setTooltip ("GENERATE: a brand new random sound in the selected slot, from the kind chosen on the left. Locked slots stay.");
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
    for (auto* b : { &generateButton, &allButton, &saveButton }) addAndMakeVisible (b);

    for (int i = 0; i < FxCatProcessor::numSlots; ++i)
        addAndMakeVisible (pads.add (new SlotPad (processor, i, [this] (int s) { select (s); })));

    auto setup = [this] (Slider& s, Label& l, const String& name, double lo, double hi, double def, const String& tip, std::function<void (fx::Recipe&, double)> apply)
    {
        s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 16);
        s.setRange (lo, hi, 0.0);
        s.setDoubleClickReturnValue (true, def);
        s.setColour (Slider::rotarySliderFillColourId, accent);
        s.setTooltip (tip);
        s.onValueChange = [this, &s, apply]
        {
            if (updating) return;
            apply (processor.slot (processor.selected.load()).recipe, s.getValue());
            processor.changed (processor.selected.load());
        };
        s.onDragEnd = [this] { processor.audition (processor.selected.load()); };
        l.setText (name, dontSendNotification);
        l.setJustificationType (Justification::centred);
        l.setColour (Label::textColourId, dim.brighter (0.4f));
        l.setFont (FontOptions (11.0f, Font::bold));
        addAndMakeVisible (s); addAndMakeVisible (l);
    };
    setup (length, lengthL, "LENGTH", 0.25, 4.0, 1.0, "LENGTH: shorter or longer (tempo-synced transitions follow the bars instead).", [] (fx::Recipe& r, double v) { r.length = (float) v; });
    length.setSkewFactorFromMidPoint (1.0);
    length.textFromValueFunction = [] (double v) { return "x" + String (v, 2); };
    setup (pitch, pitchL, "PITCH", -24.0, 24.0, 0.0, "PITCH: up or down in semitones.", [] (fx::Recipe& r, double v) { r.pitch = (float) v; });
    pitch.setNumDecimalPlacesToDisplay (0);
    pitch.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + String (roundToInt (v)) + " st"; };
    setup (tone, toneL, "BRIGHT", -1.0, 1.0, 0.0, "BRIGHT: darker or brighter.", [] (fx::Recipe& r, double v) { r.tone = (float) v; });
    tone.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + String (roundToInt (v * 100)) + " %"; };
    setup (grit, gritL, "GRIT", 0.0, 1.0, 0.0, "GRIT: drive and bit crush, from warm to wrecked.", [] (fx::Recipe& r, double v) { r.grit = (float) v; });
    grit.textFromValueFunction = [] (double v) { return String (roundToInt (v * 100)) + " %"; };
    setup (space, spaceL, "SPACE", -0.01, 1.0, -0.01, "SPACE: how much room around the sound (all the way left = as it was made).", [] (fx::Recipe& r, double v) { r.space = v < 0 ? -1.0f : (float) v; });
    space.textFromValueFunction = [] (double v) { return v < 0 ? String ("auto") : String (roundToInt (v * 100)) + " %"; };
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
    const auto& r = processor.slot (processor.selected.load()).recipe;
    length.setValue (r.length, dontSendNotification);
    pitch.setValue (r.pitch, dontSendNotification);
    tone.setValue (r.tone, dontSendNotification);
    grit.setValue (r.grit, dontSendNotification);
    space.setValue (r.space < 0 ? -0.01 : r.space, dontSendNotification);
    reverse.setToggleState (r.reverse, dontSendNotification);
    for (auto* sl : { &length, &pitch, &tone, &grit, &space }) sl->updateText();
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
    auto panel = [&g] (Rectangle<int> r, const String& title)
    {
        g.setColour (surface); g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (line); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        g.setColour (dim); g.setFont (FontOptions (10.5f, Font::bold).withKerningFactor (0.15f));
        g.drawText (title, r.reduced (14, 7).withHeight (14), Justification::left);
    };
    panel ({ 16, 58, 300, 160 }, "GENERATOR");
    panel ({ 326, 58, W - 342, 160 }, "SELECTED SOUND: " + processor.slot (processor.selected.load()).recipe.name().toUpperCase()
                                          + "   (KEY " + String (keyName (processor.selected.load())) + ")");
}

void FxCatEditor::resized()
{
    presetBar.setBounds (W - 28 - 420, 16, 420, 30);
    // generator panel
    genCombo->setBounds (30, 82, 272, 30);
    generateButton.setBounds (30, 120, 180, 44);
    allButton.setBounds (218, 120, 84, 44);
    syncToggle->setBounds (30, 174, 130, 30);
    barsCombo->setBounds (168, 174, 134, 30);
    // selected sound panel
    auto r = Rectangle<int> (340, 84, W - 370, 126);
    const int kw = 96;
    for (auto [s, l] : { std::pair<Slider*, Label*> { &length, &lengthL }, { &pitch, &pitchL }, { &tone, &toneL }, { &grit, &gritL }, { &space, &spaceL } })
    {
        auto c = r.removeFromLeft (kw);
        l->setBounds (c.removeFromTop (16));
        s->setBounds (c.reduced (4, 0));
    }
    r.removeFromLeft (12);
    auto col = r.removeFromLeft (110);
    reverse.setBounds (col.removeFromTop (40).reduced (0, 6));
    saveButton.setBounds (col.removeFromTop (40).reduced (0, 4));
    r.removeFromLeft (12);
    toneKnob->setBounds (r.removeFromLeft (90));
    volumeKnob->setBounds (r.removeFromLeft (90));

    // the 12 pads: two rows of six
    const int top = 230, ph = 150, gap = 10;
    const int pw = (W - 32 - 5 * gap) / 6;
    for (int i = 0; i < pads.size(); ++i)
        pads[i]->setBounds (16 + (i % 6) * (pw + gap), top + (i / 6) * (ph + gap), pw, ph);
    keys.setBounds (16, top + 2 * (ph + gap) + 4, W - 32, H - (top + 2 * (ph + gap) + 4) - 16);
}
