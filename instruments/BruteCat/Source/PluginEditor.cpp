#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int W = 1400, H = 1000; constexpr int LH = 68;   // lane height
    // Teenage Engineering-ish, the black edition: a dark anodised body, grey keys, flat coloured knobs, one loud orange
    const Colour bg      (0xff1c1c1f);
    const Colour surface (0xff26262a);
    const Colour line    (0xff38383e);
    const Colour text    (0xffeceae4);
    const Colour dim     (0xff8a8984);
    const Colour blood   (0xffff4f1a);
    const Colour steel   (0xff4a4a52);
    const Colour screen  (0xff0b0b0c);
    const Colour laneCol[8] { Colour (0xffff4f1a), Colour (0xffffb000), Colour (0xffe8cf00), Colour (0xff27b36a),
                              Colour (0xff14a9b8), Colour (0xff2f6dff), Colour (0xff8a55f0), Colour (0xffff4f9a) };
    const Colour knobCol[6] { Colour (0xffff4f1a), Colour (0xff2f6dff), Colour (0xff27b36a), Colour (0xffe8e7e2), Colour (0xff5a5a62), Colour (0xffffb000) };
    const char* rateNames[5] { "1/32", "1/16", "1/8", "1/16T", "1/8T" };
    const Rectangle<int> gridArea (16, 108, 956, 8 * LH), voiceArea (984, 108, 400, 8 * LH - 4), masterArea (16, 664, 1368, 150), perfArea (16, 824, 1368, 160);
}

//==============================================================================
LaneGrid::LaneGrid (BruteCatProcessor& p, std::function<void (int)> sel) : processor (p), onSelect (std::move (sel))
{
    setTooltip ("Click a step to switch it on or off, drag to paint. In VEL / PROB / RATCHET / PITCH / NUDGE mode drag up and down to set the value. "
                "The left strip: play the voice, Mute, Solo, lane length, step rate and DICE for a new rhythm.");
}

Rectangle<int> LaneGrid::laneRect (int lane) const { return { 0, lane * LH, getWidth(), LH - 4 }; }
Rectangle<int> LaneGrid::stepRect (int lane, int step) const
{
    const int x0 = labelW + 10, gap = 8, w = (getWidth() - x0 - 3 * gap) / 16;   // a little gap after every beat
    return { x0 + step * w + (step / 4) * gap, lane * LH + 2, w - 3, LH - 8 };
}
Rectangle<int> LaneGrid::button (int lane, int b) const
{
    const int y = lane * LH + 26;
    switch (b)
    {
        case 0: return { 6, lane * LH + 6, 38, 38 };
        case 1: return { 112, y, 22, 20 };
        case 2: return { 136, y, 22, 20 };
        case 3: return { 162, y, 16, 20 };
        case 4: return { 202, y, 16, 20 };
        case 5: return { 162, lane * LH + 4, 56, 18 };
        default: return { 222, lane * LH + 6, 24, 38 };
    }
}

LaneGrid::Hit LaneGrid::hitTest (Point<int> p) const
{
    Hit h;
    h.lane = jlimit (0, 7, p.y / LH);
    if (p.x < labelW)
    {
        for (int b = 0; b < 7; ++b) if (button (h.lane, b).contains (p)) { h.button = b; return h; }
        return h;
    }
    for (int s = 0; s < 16; ++s) if (stepRect (h.lane, s).expanded (2, 4).contains (p)) { h.step = s + page * 16; return h; }
    return h;
}

void LaneGrid::paint (Graphics& g)
{
    for (int lane = 0; lane < 8; ++lane)
    {
        const auto& tr = processor.track (lane);
        const Colour c = laneCol[lane];
        auto lr = laneRect (lane).toFloat();
        g.setColour (lane == selected ? surface.brighter (0.08f) : surface);
        g.fillRoundedRectangle (lr.withWidth ((float) labelW), 8.0f);
        if (lane == selected) { g.setColour (c); g.drawRoundedRectangle (lr.withWidth ((float) labelW).reduced (0.5f), 8.0f, 1.5f); }
        // play pad with a meter
        auto pb = button (lane, 0).toFloat();
        const float m = meter[lane];
        g.setColour (c.withAlpha (0.18f)); g.fillRoundedRectangle (pb, 6.0f);
        g.setColour (c.withAlpha (0.6f + 0.4f * m)); g.fillRoundedRectangle (pb.withTrimmedTop (pb.getHeight() * (1.0f - jmax (0.12f, m))), 6.0f);
        g.setColour (Colours::black.withAlpha (0.6f)); g.setFont (FontOptions (16.0f, Font::bold)); g.drawText (String (lane + 1), pb, Justification::centred);
        // name
        g.setColour (text); g.setFont (FontOptions (13.0f, Font::bold));
        const int eng = roundToInt (processor.p (BruteCatProcessor::vid (lane, "engine")));
        g.drawText (brute::engineNames()[eng], 52, lane * LH + 4, 108, 18, Justification::left);
        g.setColour (dim); g.setFont (FontOptions (10.5f));
        const float blend = processor.p (BruteCatProcessor::vid (lane, "blend"));
        g.drawText (blend > 0.02f ? brute::sampleNames()[roundToInt (processor.p (BruteCatProcessor::vid (lane, "smp")))] + " " + String (roundToInt (blend * 100)) + "%" : String ("synth"),
                    52, lane * LH + 26, 60, 20, Justification::left);
        auto smallBtn = [&g] (Rectangle<int> r, const String& t, bool on, Colour oc)
        {
            g.setColour (on ? oc : line); g.fillRoundedRectangle (r.toFloat(), 4.0f);
            g.setColour (on ? Colours::black : text.withAlpha (0.8f)); g.setFont (FontOptions (10.5f, Font::bold)); g.drawText (t, r, Justification::centred);
        };
        smallBtn (button (lane, 1), "M", processor.p (BruteCatProcessor::vid (lane, "mute")) > 0.5f, Colour (0xffffb000));
        smallBtn (button (lane, 2), "S", processor.p (BruteCatProcessor::vid (lane, "solo")) > 0.5f, Colour (0xff4fd1ff));
        smallBtn (button (lane, 3), "-", false, c); smallBtn (button (lane, 4), "+", false, c);
        g.setColour (text); g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (String (tr.length), 178, lane * LH + 26, 24, 20, Justification::centred);
        smallBtn (button (lane, 5), rateNames[jlimit (0, 4, tr.rate)], false, c);
        smallBtn (button (lane, 6), "?", false, c);

        // steps
        const int cur = processor.playStep[(size_t) lane].load();
        for (int s = 0; s < 16; ++s)
        {
            const int idx = s + page * 16;
            auto r = stepRect (lane, s).toFloat();
            const bool inLane = idx < tr.length;
            const auto& st = tr.steps[(size_t) idx];
            const bool beat = (idx % 4) == 0;
            // the steps are little white keys with a lip; the first of every beat a shade warmer
            if (inLane) { g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r, 4.0f); }
            g.setColour (! inLane ? bg.darker (0.03f) : beat ? Colour (0xff3a3a40) : Colour (0xff313136));
            g.fillRoundedRectangle (inLane ? r.withTrimmedBottom (2.0f) : r, 4.0f);
            if (inLane && st.on)
            {
                float fill = 1.0f;
                switch (mode)
                {
                    case Velocity:    fill = st.vel; break;
                    case Probability: fill = st.prob; break;
                    case Ratchet:     fill = (float) st.ratchet / 4.0f; break;
                    case Pitch:       fill = 0.5f + st.pitch / 48.0f; break;
                    case Nudge:       fill = 0.5f + st.nudge * 0.5f; break;
                    case Decay:       fill = st.lockDecay < 0 ? 0.0f : st.lockDecay; break;
                    case Tone:        fill = st.lockTone < 0 ? 0.0f : st.lockTone; break;
                    case Fx:          fill = st.fx == 0 ? 0.0f : (float) st.fx / (float) (BruteCatProcessor::numStepFx - 1); break;
                    default:          fill = 0.35f + 0.65f * st.vel; break;
                }
                const Colour sc = c.withAlpha (mode == Trig ? 0.35f + 0.65f * st.prob : 1.0f);
                if (mode == Trig)
                {
                    g.setColour (c.withAlpha (0.18f)); g.fillRoundedRectangle (r.reduced (2.0f), 3.0f);
                    g.setColour (sc); g.fillRoundedRectangle (r.reduced (2.0f).withTrimmedTop ((r.getHeight() - 4.0f) * (1.0f - (0.35f + 0.65f * st.vel))), 3.0f);
                }
                else
                {
                    g.setColour (c.withAlpha (0.25f)); g.fillRoundedRectangle (r.reduced (2.0f), 3.0f);
                    g.setColour (c); g.fillRoundedRectangle (r.reduced (2.0f).withTrimmedTop (r.getHeight() * (1.0f - jlimit (0.0f, 1.0f, fill))), 3.0f);
                }
                g.setColour (Colours::black.withAlpha (0.75f)); g.setFont (FontOptions (10.0f, Font::bold));
                String tag;
                if (st.ratchet > 1) tag << "x" << st.ratchet;
                if (std::abs (st.pitch) > 0.01f) tag << (tag.isEmpty() ? "" : " ") << (st.pitch > 0 ? "+" : "") << roundToInt (st.pitch);
                if (st.fx > 0) tag << (tag.isEmpty() ? "" : " ") << BruteCatProcessor::stepFxNames()[st.fx];
                if (st.prob < 0.99f && mode == Trig) tag << (tag.isEmpty() ? "" : " ") << roundToInt (st.prob * 100) << "%";
                if (tag.isNotEmpty()) g.drawText (tag, r.reduced (2.0f), Justification::centredBottom);
            }
            // the playhead leaves a glow that fades away (a hit flashes in its lane's colour)
            if (const float gl = glow[lane][idx]; gl > 0.01f)
            {
                const Colour gc = (inLane && st.on) ? c.brighter (0.4f) : Colours::white;
                g.setColour (gc.withAlpha (0.22f * gl)); g.fillRoundedRectangle (r.expanded (2.0f * gl), 5.0f);
                g.setColour (gc.withAlpha (0.8f * gl)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f + 1.2f * gl);
            }
        }
    }
}

void LaneGrid::setFromY (int lane, int step, int y)
{
    auto& st = processor.track (lane).steps[(size_t) step];
    if (! st.on) return;
    const auto r = stepRect (lane, step % 16);
    const float v = jlimit (0.0f, 1.0f, 1.0f - (float) (y - r.getY()) / (float) r.getHeight());
    switch (mode)
    {
        case Velocity:    st.vel = jmax (0.05f, v); break;
        case Probability: st.prob = jmax (0.05f, v); break;
        case Ratchet:     st.ratchet = jlimit (1, 4, 1 + (int) (v * 4.0f)); break;
        case Pitch:       st.pitch = (float) roundToInt ((v - 0.5f) * 48.0f); break;
        case Nudge:       st.nudge = jlimit (-1.0f, 1.0f, (v - 0.5f) * 2.0f); break;
        case Decay:       st.lockDecay = v; break;
        case Tone:        st.lockTone = v; break;
        case Fx:          st.fx = jlimit (0, (int) BruteCatProcessor::numStepFx - 1, (int) (v * (float) BruteCatProcessor::numStepFx)); break;
        default: break;
    }
    processor.currentPreset = -1;
}

void LaneGrid::mouseDown (const MouseEvent& e)
{
    const auto h = hitTest (e.getPosition());
    dragLane = h.lane;
    if (h.step < 0)
    {
        selected = h.lane; onSelect (h.lane);
        auto& tr = processor.track (h.lane);
        auto toggle = [this, &h] (const char* n) { const auto id = BruteCatProcessor::vid (h.lane, n);
                                                   if (auto* prm = processor.apvts.getParameter (id)) prm->setValueNotifyingHost (processor.p (id) > 0.5f ? 0.0f : 1.0f); };
        switch (h.button)
        {
            case 0: processor.hit (h.lane); break;
            case 1: toggle ("mute"); break;
            case 2: toggle ("solo"); break;
            case 3: tr.length = jmax (1, tr.length - 1); break;
            case 4: tr.length = jmin (BruteCatProcessor::maxSteps, tr.length + 1); break;
            case 5: tr.rate = (tr.rate + 1) % 5; break;
            case 6: processor.diceRhythm (h.lane); break;
            default: break;
        }
        repaint();
        return;
    }
    if (h.step >= processor.track (h.lane).length) return;
    auto& st = processor.track (h.lane).steps[(size_t) h.step];
    if ((mode == Decay || mode == Tone) && e.mods.isAltDown())   // Alt-click: back to the knob's value
    { (mode == Decay ? st.lockDecay : st.lockTone) = -1.0f; repaint(); return; }
    if (mode == Trig || ! st.on || e.mods.isRightButtonDown())
    {
        st.on = ! st.on;
        if (st.on && st.vel < 0.05f) st.vel = 0.8f;
        dragPaint = st.on; dragValue = false;
    }
    else { dragValue = true; setFromY (h.lane, h.step, e.y); }
    processor.currentPreset = -1;
    repaint();
}

void LaneGrid::mouseDrag (const MouseEvent& e)
{
    if (dragLane < 0) return;
    int s = page * 16;
    for (int k = 0; k < 16; ++k) if (e.x >= stepRect (dragLane, k).getX() - 4) s = k + page * 16;
    if (s >= processor.track (dragLane).length) return;
    if (dragValue) setFromY (dragLane, s, e.y);
    else if (mode == Trig && e.x > labelW) { auto& st = processor.track (dragLane).steps[(size_t) s]; st.on = dragPaint; if (st.on && st.vel < 0.05f) st.vel = 0.8f; }
    repaint();
}

void LaneGrid::mouseUp (const MouseEvent&) { dragLane = -1; dragValue = false; }

//==============================================================================
BruteCatEditor::BruteCatEditor (BruteCatProcessor& p) : processor (p), grid (p, [this] (int v) { selectVoice (v); })
{
    setLookAndFeel (&laf);
    addAndMakeVisible (presetBar);
    addAndMakeVisible (grid);

    style = std::make_unique<cat::ParamCombo> (processor.apvts, "style", "", &processor.midiLearn, 0);
    play = std::make_unique<cat::ParamToggle> (processor.apvts, "play", "PLAY", &processor.midiLearn);
    play->setTooltip ("PLAY: let Brute-Cat play on its own clock, without the DAW. Leave it OFF in Cubase: then it starts and stops with Cubase's play button, in sync, so you can record it.");
    addAndMakeVisible (*style); addAndMakeVisible (*play);
    drumsOnly = std::make_unique<cat::ParamToggle> (processor.apvts, "drumsonly", "DRUMS ONLY", &processor.midiLearn);
    drumsOnly->setTooltip ("DRUMS ONLY: DICE and the presets leave out everything with notes (bass, bells, plucks, stabs...) - a beat that fits any song, in any key.");
    addAndMakeVisible (*drumsOnly);
    buzz = std::make_unique<cat::ParamToggle> (processor.apvts, "buzz", "BUZZ", &processor.midiLearn);
    buzz->setTooltip ("BUZZ: every step with a ratchet (x2-x4) becomes a roll so fast it buzzes like a tone, swelling into the next hit. Off = normal ratchets. Speed: 'Buzz Speed' in your DAW (12-80 Hz).");
    addAndMakeVisible (*buzz);
    buzzAmount.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    buzzAmount.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    buzzAmount.setColour (Slider::rotarySliderFillColourId, blood);
    buzzAmount.setTooltip ("BUZZ AMOUNT: less = only a few rolls buzz, and quieter; more = every roll buzzes, loud. Drag up/down.");
    buzzAmount.setPopupDisplayEnabled (true, true, this);
    buzzAmountAttach = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, "buzzamt", buzzAmount);
    addAndMakeVisible (buzzAmount);
    diceBeat.setColour (TextButton::buttonColourId, blood);
    diceBeat.setColour (TextButton::textColourOffId, Colours::black);
    diceBeat.setTooltip ("DICE BEAT: a whole new kit, beat and tempo in the chosen style.");
    diceBeat.onClick = [this] { processor.diceBeat(); selectVoice (voice); grid.repaint(); };
    addAndMakeVisible (diceBeat);
    mutateButton.setTooltip ("MUTATE: the same beat with a few hits moved or a ghost note added - a variation for the next 8 bars. Press again for more.");
    mutateButton.onClick = [this] { processor.mutate(); grid.repaint(); };
    addAndMakeVisible (mutateButton);
    songToggle = std::make_unique<cat::ParamToggle> (processor.apvts, "song", "SONG", &processor.midiLearn);
    songToggle->setTooltip ("SONG: plays your patterns one after another (A, B, C... only the ones with notes), every 'Song Bars'. Off = loop one pattern.");
    addAndMakeVisible (*songToggle);
    songBars = std::make_unique<cat::ParamCombo> (processor.apvts, "songbars", "", &processor.midiLearn, 0);
    addAndMakeVisible (*songBars);
    midiButton.setTooltip ("MIDI: click to save this pattern as a .mid file, or DRAG this button straight into Cubase - the beat as MIDI notes (GM drums: kick 36, snare 38, hats 42/46...).");
    midiButton.addMouseListener (this, false);
    midiButton.onClick = [this]
    {
        const auto f = processor.exportMidi (processor.editPattern.load());
        chooser = std::make_unique<FileChooser> ("Save the pattern as MIDI", File::getSpecialLocation (File::userDesktopDirectory).getChildFile (f.getFileName()), "*.mid");
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [f] (const FileChooser& fc)
        { if (fc.getResult() != File()) f.copyFileTo (fc.getResult().withFileExtension ("mid")); });
    };
    addAndMakeVisible (midiButton);
    wavButton.setTooltip ("WAV: DRAG this button straight into Cubase - the beat as audio, 'Song Bars' long (with SONG on: the whole song), a seamless loop. Click = save it (Music/Brute-Cat Loops).");
    wavButton.setColour (TextButton::buttonColourId, blood);
    wavButton.setColour (TextButton::textColourOffId, Colours::white);
    wavButton.addMouseListener (this, false);
    wavButton.onClick = [this]
    {
        if (wavDragging) return;
        wavButton.setButtonText ("..."); wavButton.repaint();
        const auto f = processor.renderWav();
        wavButton.setButtonText ("WAV");
        f.revealToUser();
    };
    addAndMakeVisible (wavButton);
    autoFill = std::make_unique<cat::ParamCombo> (processor.apvts, "autofill", "", &processor.midiLearn, 0);
    autoFill->getCombo().setTooltip ("AUTO FILL: the last half of every 4th or 8th bar becomes a fill (snare roll, hats out) - by itself, no need to hold FILL.");
    addAndMakeVisible (*autoFill);
    padKey = std::make_unique<cat::ParamCombo> (processor.apvts, "padkey", "", &processor.midiLearn, 0);
    padKey->getCombo().setTooltip ("PAD KEY: the key of the ambient pad (match it to your song).");
    addAndMakeVisible (*padKey);
    padChords = std::make_unique<cat::ParamCombo> (processor.apvts, "padchords", "", &processor.midiLearn, 0);
    padChords->getCombo().setTooltip ("PAD CHORDS: which chords the pad walks through (one every 2 bars).");
    addAndMakeVisible (*padChords);
    fillButton.setTooltip ("FILL: hold it for a snare build-up at the end of a phrase (MIDI key A2).");
    fillButton.onStateChange = [this] { processor.fillHeld = fillButton.isDown(); fillButton.setColour (TextButton::buttonColourId, fillButton.isDown() ? blood : surface.brighter (0.18f)); };
    fillButton.setColour (TextButton::buttonColourId, surface.brighter (0.18f));
    addAndMakeVisible (fillButton);
    xy.setTooltip ("XY PAD: drag. Left = low-pass (darker), right = high-pass (thinner), up = HEAT (more BRUTAL). Double-click = back to neutral.");
    addAndMakeVisible (xy);
    for (auto* t : { &mainTab, &extraTab })
    {
        t->setClickingTogglesState (false);
        t->onClick = [this, t] { voicePage = t == &extraTab ? 1 : 0; resized(); repaint(); };
        addAndMakeVisible (t);
    }
    extraTab.setTooltip ("EXTRA: a LAYER (stack a second sound on this voice), an LFO (move cutoff, pitch, pan, level or decay with the song) and the voice's own FX.");
    lfoRate = std::make_unique<cat::ParamCombo> (processor.apvts, "lforate", "", &processor.midiLearn, 0);
    lfoShape = std::make_unique<cat::ParamCombo> (processor.apvts, "lfoshape", "", &processor.midiLearn, 0);
    addChildComponent (*lfoRate); addChildComponent (*lfoShape);
    midiOut = std::make_unique<cat::ParamToggle> (processor.apvts, "midiout", "MIDI OUT", &processor.midiLearn);
    midiOut->setTooltip ("MIDI OUT: every hit also goes out as MIDI - drums on channel 10, bass/pluck/bell voices on channel 1. In Cubase, set a MIDI track's input to Brute-Cat and its output to your Poly-D.");
    addAndMakeVisible (*midiOut);
    resampleButton.setTooltip ("RESAMPLE: press, then PLAY - at the next bar it records 2 bars of everything you hear and loads it into this voice's sampler (saved in Music/Brute-Cat Resamples). Then chop it with START and the sample modes.");
    resampleButton.onClick = [this] { processor.armResample (voice); resampleButton.setButtonText ("WAITING FOR THE BAR..."); };
    addChildComponent (resampleButton);
    for (int i = 0; i < 4; ++i)
    {
        auto* b = sceneButtons.add (new TextButton ("SCENE " + String (i + 1)));
        b->setTooltip ("SCENE: click = recall these sounds (empty = store). Right-click or Shift-click = store the current sounds here. MORPH glides from scene 1 to scene 2.");
        b->onClick = [this, i, b]
        {
            const auto mods = ModifierKeys::getCurrentModifiers();
            if (mods.isShiftDown() || mods.isPopupMenu() || ! processor.hasScene (i)) processor.storeScene (i);
            else processor.recallScene (i);
            b->setColour (TextButton::buttonColourId, steel.darker (0.3f));
        };
        addAndMakeVisible (b);
    }
    auto pk = [this] (const char* id, const char* cap, const char* tip)
    { auto* k = playKnobs.add (new cat::Knob (processor.apvts, id, cap, &processor.midiLearn, steel)); k->setTextColour (text); k->getSlider().setTooltip (tip); addAndMakeVisible (k); };
    pk ("mspace", "SPACE", "MACRO SPACE: every voice into the delay and reverb at once.");
    pk ("mlength", "LENGTH", "MACRO LENGTH: every sound shorter (left) or longer (right) at once. Middle = as set.");
    pk ("morph", "MORPH", "MORPH: glides every sound from SCENE 1 to SCENE 2 (store both first).");

    for (int i = 0; i < BruteCatProcessor::numPatterns; ++i)
    {
        auto* b = patternButtons.add (new TextButton (String::charToString ((juce_wchar) ('A' + i))));
        b->setClickingTogglesState (false);
        b->setTooltip ("Pattern " + b->getButtonText() + ": click to play and edit it (it switches on the next bar).");
        b->onClick = [this, i] { processor.editPattern = i; processor.queuedPattern = i; grid.repaint(); };
        addAndMakeVisible (b);
    }
    copyButton.setTooltip ("COPY >: copy this pattern into the next one, so you can build a variation.");
    copyButton.onClick = [this] { const int f = processor.editPattern.load(); if (f < BruteCatProcessor::numPatterns - 1) processor.copyPattern (f, f + 1); };
    addAndMakeVisible (copyButton);

    const char* modes[] { "TRIG", "VEL", "PROB", "RATCHET", "PITCH", "NUDGE", "DECAY", "TONE", "FX" };
    for (int i = 0; i < 9; ++i)
    {
        auto* b = modeButtons.add (new TextButton (modes[i]));
        b->onClick = [this, i] { grid.mode = i; grid.repaint(); };
        addAndMakeVisible (b);
    }
    for (int i = 0; i < modeButtons.size(); ++i)
    {
        static const char* tips[] { "TRIG: click steps on/off, drag to paint.", "VELOCITY: drag up/down - how hard each step hits.", "PROBABILITY: the chance each step plays.",
                                    "RATCHET: 1-4 hits in one step (rolls). With BUZZ on they buzz.", "PITCH: tune each step.", "NUDGE: push a step early or late.",
                                    "DECAY LOCK: this step's own length. Alt-click = back to the knob.", "TONE LOCK: this step's own tone. Alt-click = back to the knob.",
                                    "STEP FX: drag a step up/down to give that one hit an effect - ECHO, SPACE (reverb), OCT+ / OCT-, CRUSH, RING or REV (backwards). Bottom = none." };
        modeButtons[i]->setTooltip (tips[i]);
    }
    for (int i = 0; i < 4; ++i)
    {
        auto* b = pageButtons.add (new TextButton (String (i * 16 + 1) + "-" + String (i * 16 + 16)));
        b->onClick = [this, i] { grid.page = i; grid.repaint(); };
        addAndMakeVisible (b);
    }
    for (int i = 0; i < BruteCatProcessor::numPerf; ++i)
    {
        auto* b = perfButtons.add (new TextButton (BruteCatProcessor::perfNames()[i]));
        b->setTooltip ("Hold it. (MIDI: keys C2 to G2 do the same.)");
        b->onStateChange = [this, i, b]
        {
            processor.setPerf (i, b->isDown());
            b->setColour (TextButton::buttonColourId, b->isDown() ? (i >= 7 ? blood : steel) : surface.brighter (i >= 7 ? 0.18f : 0.1f));
            b->setColour (TextButton::textColourOffId, b->isDown() ? Colours::black : (i >= 7 ? blood.brighter (0.3f) : text));
        };
        if (i >= 7) b->setColour (TextButton::textColourOffId, blood.brighter (0.3f));
        b->setColour (TextButton::buttonColourId, surface.brighter (0.1f));
        addAndMakeVisible (b);
    }

    // master
    auto mk = [this] (const char* id, const char* cap, const char* tip)
    {
        auto* k = masterKnobs.add (new cat::Knob (processor.apvts, id, cap, &processor.midiLearn, knobCol[masterKnobs.size() % 6]));
        k->setTextColour (text);
        k->getSlider().setTooltip (tip); addAndMakeVisible (k);
    };
    mk ("brutal", "BRUTAL", "BRUTAL: three bands squashed up and down (quiet tails come up, peaks come down), saturated and glued. The mod wheel rides it.");
    mk ("human", "HUMAN", "HUMAN: every hit a little different - timing, pitch, tone, level - like a real drummer or an old analogue machine. 0 = robot.");
    mk ("pump", "PUMP", "PUMP: everything ducks when voice 1 (the kick) hits - the sidechain pump.");
    mk ("swing", "SWING", "SWING: every second step a little late.");
    mk ("tempo", "TEMPO", "TEMPO for the own clock (in a DAW the song's tempo wins).");
    mk ("dlyfb", "DELAY FB", "DELAY FEEDBACK of the ping-pong delay (send it from each voice with DELAY).");
    mk ("revsize", "REVERB", "REVERB SIZE (send it from each voice with REVERB).");
    mk ("evolve", "EVOLVE", "EVOLVE: the drums keep changing by themselves - every 2 bars new ghost notes, rolls, dropped hits and moved notes. The groove stays, it just never plays twice the same. 0 = exactly as written.");
    mk ("pad", "PAD", "PAD: a soft ambient chord under the beat, in PAD KEY, changing every 2 bars. 0 = off.");
    mk ("buzzhz", "BUZZ SPEED", "BUZZ SPEED: how fast the BUZZ rolls go. Low = a roll you can still count, high = a buzzing tone.");
    mk ("volume", "VOLUME", "VOLUME after the clipper.");
    clipMode = std::make_unique<cat::ParamCombo> (processor.apvts, "clip", "CLIP", &processor.midiLearn, 0);
    delayTime = std::make_unique<cat::ParamCombo> (processor.apvts, "dlytime", "DELAY", &processor.midiLearn, 0);
    addAndMakeVisible (*clipMode); addAndMakeVisible (*delayTime);

    // the selected voice: buttons
    loadSample.setTooltip ("LOAD SAMPLE: your own sound into this voice's sampler (or drop a file onto the plug-in).");
    loadSample.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("A sample for this voice", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        { if (fc.getResult().existsAsFile() && processor.loadUserSample (voice, fc.getResult())) { processor.hit (voice); grid.repaint(); } });
    };
    diceSound.setTooltip ("DICE SOUND: a new sound for this voice in the style.");
    diceSound.onClick = [this] { processor.diceSound (voice); processor.hit (voice); grid.repaint(); };
    euclidButton.setTooltip ("EUCLID: spread HITS as evenly as possible over the lane, turned by ROTATE.");
    euclidButton.onClick = [this] { processor.euclid (voice, (int) euclidHits.getValue(), (int) euclidRot.getValue()); grid.repaint(); };
    clearButton.onClick = [this] { processor.clearLane (voice); grid.repaint(); };
    for (auto* s : { &euclidHits, &euclidRot })
    {
        s->setSliderStyle (Slider::IncDecButtons);
        s->setTextBoxStyle (Slider::TextBoxLeft, false, 36, 22);
        addAndMakeVisible (s);
    }
    euclidHits.setRange (0, 16, 1); euclidHits.setValue (5);
    euclidRot.setRange (0, 15, 1); euclidRot.setValue (0);
    for (auto* sl : { &euclidHits, &euclidRot }) { sl->setColour (Slider::textBoxTextColourId, text); sl->lookAndFeelChanged(); }
    for (auto* b : { &loadSample, &diceSound, &euclidButton, &clearButton }) addAndMakeVisible (b);

    // the sound library: every engine in 15 flavours, from Soft to Monster
    library.setTextWhenNothingSelected ("SOUND LIBRARY (" + String (brute::numEngines * brute::flavours) + " sounds)");
    library.setTooltip ("SOUND LIBRARY: every engine in 15 flavours - from Soft, Warm and Lo-fi to Rusty, Nuclear and Monster.");
    {
        auto engines = brute::engineNames(); auto fl = brute::flavourNames();
        for (int e = 0; e < brute::numEngines; ++e)
        {
            library.addSectionHeading (engines[e]);
            for (int f = 0; f < brute::flavours; ++f) library.addItem (engines[e] + " / " + fl[f], 1 + e * brute::flavours + f);
        }
    }
    library.onChange = [this]
    {
        const int id = library.getSelectedId() - 1;
        if (id < 0) return;
        processor.applyFlavour (voice, id / brute::flavours, id % brute::flavours);
        processor.hit (voice);
        library.setSelectedId (0, dontSendNotification);
        grid.repaint(); repaint();
    };
    addAndMakeVisible (library);

    setSize (W, H);
    selectVoice (0);
    startTimerHz (60);
}

BruteCatEditor::~BruteCatEditor() { setLookAndFeel (nullptr); }

void BruteCatEditor::selectVoice (int v)
{
    voice = v;
    grid.selected = v;
    voiceKnobs.clear(); voiceCombos.clear();
    const Colour c = laneCol[v];
    auto knob = [this, v, c] (const char* id, const char* cap, const char* tip)
    {
        auto* k = voiceKnobs.add (new cat::Knob (processor.apvts, BruteCatProcessor::vid (v, id), cap, &processor.midiLearn, c));
        k->setTextColour (text);
        k->getSlider().setTooltip (tip); addAndMakeVisible (k);
    };
    auto combo = [this, v] (const char* id)
    {
        auto* cb = voiceCombos.add (new cat::ParamCombo (processor.apvts, BruteCatProcessor::vid (v, id), "", &processor.midiLearn, 0));
        addAndMakeVisible (cb);
    };
    combo ("engine"); combo ("smp"); combo ("smode"); combo ("filter"); combo ("drv"); combo ("choke");
    knob ("pitch", "PITCH", "PITCH in semitones.");
    knob ("decay", "DECAY", "DECAY: how long it rings.");
    knob ("tone", "TONE", "TONE: the engine's colour (each engine uses it its own way).");
    knob ("char", "CHARACTER", "CHARACTER: the engine's second control - more drive in a hard kick, more FM in metal, more chaos in glitch...");
    knob ("blend", "SYNTH/SMPL", "SYNTH / SAMPLE: blend the synth engine with the sampler.");
    knob ("start", "START", "SAMPLE START: where in the sample it starts.");
    knob ("cut", "CUTOFF", "CUTOFF of this voice's filter (pick the filter type above).");
    knob ("reso", "RESO", "RESONANCE of the filter.");
    knob ("drvamt", "DRIVE", "DRIVE: how hard (pick the drive type above: tube, tape, fold, crush, rate crush, hard clip, phase).");
    knob ("pan", "PAN", "PAN.");
    knob ("level", "LEVEL", "LEVEL.");
    knob ("dly", "DELAY", "DELAY send.");
    knob ("rev", "REVERB", "REVERB send.");
    combo ("layer"); combo ("lfodest"); combo ("fx");
    knob ("laymix", "LAYER MIX", "LAYER MIX: how loud the stacked second sound is.");
    knob ("laypitch", "LAYER PITCH", "LAYER PITCH: tune the second sound (e.g. +12 = an octave up for a sharper attack, -12 for more weight).");
    knob ("lfoamt", "LFO AMOUNT", "LFO AMOUNT: how far the LFO moves its target. Each hit reads the LFO where the song is - so a hat line opens and closes, a perc pans around...");
    knob ("fxamt", "FX AMOUNT", "FX AMOUNT: how much of the voice's own effect.");
    resized();
    repaint();
}

void XYPad::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const float x = apvts.getRawParameterValue ("xyx")->load(), y = apvts.getRawParameterValue ("xyy")->load();
    ColourGradient grad (Colour (0xff141416), r.getX(), r.getBottom(), Colour (0xff2a1a14), r.getX(), r.getY(), false);
    g.setGradientFill (grad); g.fillRoundedRectangle (r, 8.0f);
    g.setColour (Colours::white.withAlpha (0.07f));
    for (int i = 1; i < 4; ++i) { g.drawVerticalLine ((int) (r.getX() + r.getWidth() * i / 4), r.getY(), r.getBottom()); g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * i / 4), r.getX(), r.getRight()); }
    g.setColour (Colours::white.withAlpha (0.45f)); g.setFont (FontOptions (9.5f, Font::bold));
    g.drawText ("LP", r.reduced (5).removeFromLeft (20), Justification::centredLeft);
    g.drawText ("HP", r.reduced (5).removeFromRight (20), Justification::centredRight);
    g.drawText ("HEAT", r.reduced (5).removeFromTop (12), Justification::centredTop);
    const Point<float> dot (r.getX() + x * r.getWidth(), r.getBottom() - y * r.getHeight());
    g.setColour (Colour (0xffff4f1a).withAlpha (0.25f)); g.fillEllipse (Rectangle<float> (26, 26).withCentre (dot));
    g.setColour (Colour (0xffff4f1a)); g.fillEllipse (Rectangle<float> (12, 12).withCentre (dot));
    g.setColour (Colours::white.withAlpha (0.2f)); g.drawRoundedRectangle (r, 8.0f, 1.0f);
}
void XYPad::set (Point<float> p)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    apvts.getParameter ("xyx")->setValueNotifyingHost (jlimit (0.0f, 1.0f, (p.x - r.getX()) / r.getWidth()));
    apvts.getParameter ("xyy")->setValueNotifyingHost (jlimit (0.0f, 1.0f, (r.getBottom() - p.y) / r.getHeight()));
    repaint();
}
void XYPad::mouseDown (const MouseEvent& e) { apvts.getParameter ("xyx")->beginChangeGesture(); apvts.getParameter ("xyy")->beginChangeGesture(); set (e.position); }
void XYPad::mouseDrag (const MouseEvent& e) { set (e.position); }
void XYPad::mouseUp (const MouseEvent&) { apvts.getParameter ("xyx")->endChangeGesture(); apvts.getParameter ("xyy")->endChangeGesture(); }
void XYPad::mouseDoubleClick (const MouseEvent&)   // back to neutral: filter open, no heat
{ apvts.getParameter ("xyx")->setValueNotifyingHost (0.5f); apvts.getParameter ("xyy")->setValueNotifyingHost (0.0f); repaint(); }

void LaneGrid::tick()
{
    bool dirty = false;
    for (int lane = 0; lane < 8; ++lane)
    {
        const int cur = processor.playStep[(size_t) lane].load();
        if (cur != lastStep[lane]) { lastStep[lane] = cur; if (cur >= 0 && cur < 64) glow[lane][cur] = 1.0f; dirty = true; }
        for (auto& gl : glow[lane]) if (gl > 0.0f) { gl = gl < 0.01f ? 0.0f : gl * 0.86f; dirty = true; }
        const float target = jmin (1.0f, processor.voiceMeter[(size_t) lane].load());
        const float nm = target > meter[lane] ? meter[lane] + (target - meter[lane]) * 0.6f : meter[lane] * 0.9f;   // fast up, slow fall
        if (std::abs (nm - meter[lane]) > 0.002f) dirty = true;
        meter[lane] = nm;
    }
    if (dirty) repaint();
}

void BruteCatEditor::mouseDrag (const MouseEvent& e)
{
    // drag the MIDI button out of the plug-in: the pattern lands in the DAW as a MIDI clip
    if (e.eventComponent == &wavButton && e.getDistanceFromDragStart() > 8 && ! wavDragging)
    {
        wavDragging = true;
        const auto f = processor.renderWav();
        DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [this] { wavDragging = false; });
        return;
    }
    if (e.eventComponent == &midiButton && e.getDistanceFromDragStart() > 8 && ! midiDragging)
    {
        midiDragging = true;
        const auto f = processor.exportMidi (processor.editPattern.load());
        DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this, [this] { midiDragging = false; });
    }
}

void BruteCatEditor::timerCallback()
{
    for (int i = 0; i < patternButtons.size(); ++i)
    {
        const bool on = processor.playPattern.load() == i, ed = processor.editPattern.load() == i, q = processor.queuedPattern.load() == i;
        patternButtons[i]->setColour (TextButton::buttonColourId, on ? blood : q ? blood.withAlpha (0.4f) : ed ? line.brighter (0.3f) : surface.brighter (0.05f));
    }
    for (int i = 0; i < modeButtons.size(); ++i) modeButtons[i]->setColour (TextButton::buttonColourId, grid.mode == i ? text : surface.brighter (0.05f));
    for (int i = 0; i < pageButtons.size(); ++i) pageButtons[i]->setColour (TextButton::buttonColourId, grid.page == i ? text : surface.brighter (0.05f));
    grid.tick();
    { const float k = processor.voiceMeter[0].load(); catBob = jmax (k, catBob * 0.82f); repaint (170, 4, 48, 56); }
    if (const int k = (processor.hostPlaying.load() ? 1 : 0) + (processor.p ("play") > 0.5f ? 2 : 0) + 4 * roundToInt (processor.p ("style")); k != lastHeader) { lastHeader = k; repaint (0, 0, W, 64); }
    xy.repaint();
    if (processor.resampleState.load() == 2) resampleButton.setButtonText ("RECORDING...");
    if (processor.resampleState.load() == 3) { processor.finishResample(); resampleButton.setButtonText ("RESAMPLE 2 BARS"); grid.repaint(); }
    for (int i = 0; i < sceneButtons.size(); ++i) sceneButtons[i]->setColour (TextButton::buttonColourId, processor.hasScene (i) ? steel.darker (0.45f) : surface.brighter (0.05f));
    if (const float m = processor.p ("morph"); std::abs (m - lastMorph) > 1e-4f) { if (lastMorph >= 0.0f) processor.morphScenes (m); lastMorph = m; }
}

void BruteCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    // the body: a faint machined line under the top row, like the edge of a metal plate
    g.setColour (Colours::white.withAlpha (0.05f)); g.drawHorizontalLine (101, 0.0f, (float) W);
    g.setColour (Colours::black.withAlpha (0.5f)); g.drawHorizontalLine (100, 0.0f, (float) W);
    g.setColour (text);
    g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 21.0f, Font::bold).withKerningFactor (0.06f));
    g.drawText ("brute-cat", 22, 12, 150, 30, Justification::left);
    g.setColour (blood); g.fillEllipse (22.0f, 46.0f, 7.0f, 7.0f);
    {
        static const char* about[] { "kicks with a screech on top", "fast and distorted", "metal and rumble", "808s and rolling hats", "cowbells and dark 808",
            "chopped breaks at full speed", "little machines going wrong", "dusty, soft and swung", "fragile tunes over drill", "clean, precise layers",
            "drill'n'bass in the red", "squelchy and funky", "chopped and funky", "breaks made of metal", "soft analogue drums on tape", "160 BPM stabs",
            "amen breaks and sub", "2-step shuffle", "four on the floor", "Rephlex breaks and toms", "chords drowning in echo", "slow, dusty and nostalgic",
            "tiny clicks in a huge space", "toms and hand drums in 6/8", "a beat that never plays twice the same" };
        const int st = jlimit (0, BruteCatProcessor::numStyles - 1, roundToInt (processor.p ("style")));
        g.setColour (dim); g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 10.0f, Font::plain));
        g.drawText (about[st], 34, 42, 180, 14, Justification::left);
    }
    // the dancing cat: bobs its head on every kick, ears twitch on the snare
    {
        const float bob = catBob * 5.0f, ear = processor.voiceMeter[1].load() * 4.0f;
        const float cx = 194.0f, cy = 30.0f + bob;
        Path cat;
        cat.addEllipse (cx - 13, cy - 9, 26, 20);
        cat.addTriangle (cx - 12, cy - 4, cx - 9, cy - 17 - ear, cx - 2, cy - 8);
        cat.addTriangle (cx + 12, cy - 4, cx + 9, cy - 17 - ear, cx + 2, cy - 8);
        g.setColour (text); g.fillPath (cat);
        g.setColour (blood); g.fillEllipse (cx - 7, cy - 2, 4.5f, 4.5f); g.fillEllipse (cx + 2.5f, cy - 2, 4.5f, 4.5f);
        g.setColour (text); g.fillRoundedRectangle (cx - 10, 47.0f, 20.0f, 6.0f, 3.0f);   // its little speaker of a body
    }
    // the screen: BPM and where the clock comes from, white on black like an OP-1
    {
        const Rectangle<float> scr (594.0f, 10.0f, 128.0f, 50.0f);
        g.setColour (screen); g.fillRoundedRectangle (scr, 6.0f);
        g.setColour (Colours::white);
        g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 24.0f, Font::bold));
        g.drawText (String (roundToInt (processor.p ("tempo"))), 600, 12, 70, 28, Justification::right);
        g.setColour (Colours::white.withAlpha (0.5f)); g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 10.0f, Font::bold));
        g.drawText ("bpm", 674, 22, 40, 16, Justification::left);
        const bool host = processor.hostPlaying.load(), own = ! host && processor.p ("play") > 0.5f;
        const auto c = host ? Colour (0xff36d07a) : own ? Colour (0xffffb000) : Colours::white.withAlpha (0.35f);
        g.setColour (c); g.fillEllipse (603.0f, 45.0f, 6.0f, 6.0f);
        g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 9.5f, Font::bold));
        g.drawText (host ? "synced to daw" : own ? "own clock" : "stopped", 613, 40, 106, 16, Justification::left);
    }
    auto panel = [&g] (Rectangle<int> r, const String& t, Colour c)
    {
        g.setColour (Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (r.toFloat().translated (0, 2), 10.0f);   // a soft shadow under the plate
        g.setColour (surface); g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (Colours::white.withAlpha (0.05f)); g.drawRoundedRectangle (r.toFloat().reduced (1.0f), 10.0f, 1.0f);
        g.setColour (c); g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), 10.5f, Font::bold).withKerningFactor (0.1f));
        g.drawText (t, r.reduced (14, 7).withHeight (14), Justification::left);
    };
    panel (voiceArea, "VOICE " + String (voice + 1) + "  " + brute::engineNames()[roundToInt (processor.p (BruteCatProcessor::vid (voice, "engine")))].toUpperCase(), laneCol[voice]);
    g.setFont (FontOptions (9.5f, Font::bold).withKerningFactor (0.15f));
    for (auto& [y, t] : sectionLabels) { g.setColour (line); g.drawHorizontalLine (y + 6, (float) voiceArea.getX() + 70, (float) voiceArea.getRight() - 14);
                                          g.setColour (dim); g.drawText (t, voiceArea.getX() + 14, y, 56, 12, Justification::left); }
    panel (masterArea, "MASTER", blood);
    panel (perfArea, "PERFORM  (hold)", dim);
}

void BruteCatEditor::resized()
{
    presetBar.setBounds (W - 24 - 420, 14, 420, 32);
    style->setBounds (220, 14, 160, 32);
    diceBeat.setBounds (388, 14, 120, 32);
    mutateButton.setBounds (910, 62, 72, 32);
    songToggle->setBounds (986, 62, 54, 32);
    midiButton.setBounds (1044, 62, 46, 32);
    wavButton.setBounds (1094, 62, 48, 32);

    play->setBounds (516, 14, 70, 32);
    drumsOnly->setBounds (730, 14, 120, 32);
    buzz->setBounds (858, 14, 54, 32);
    buzzAmount.setBounds (912, 10, 40, 40);
    // patterns, modes, pages
    for (int i = 0; i < patternButtons.size(); ++i) patternButtons[i]->setBounds (16 + i * 40, 62, 36, 32);
    copyButton.setBounds (16 + 8 * 40, 62, 70, 32);
    for (int i = 0; i < modeButtons.size(); ++i) modeButtons[i]->setBounds (420 + i * 54, 62, 51, 32);
    for (int i = 0; i < pageButtons.size(); ++i) pageButtons[i]->setBounds (W - 16 - (4 - i) * 59, 62, 55, 32);
    grid.setBounds (gridArea);

    // the voice panel: SOURCE / SHAPE / COLOUR / MIX
    sectionLabels.clear();
    auto r = voiceArea.reduced (14).withTrimmedTop (18);
    library.setBounds (r.removeFromTop (28)); r.removeFromTop (6);
    auto label = [this, &r] (const char* t) { sectionLabels.push_back ({ r.getY(), t }); r.removeFromTop (13); };
    auto knobRow = [this, &r] (std::initializer_list<int> idx, int h, Component* extra = nullptr)
    {
        auto row = r.removeFromTop (h);
        const int n = (int) idx.size() + (extra ? 1 : 0);
        const int kw = row.getWidth() / n;
        for (int k : idx) if (k < voiceKnobs.size()) voiceKnobs[k]->setBounds (row.removeFromLeft (kw));
        if (extra) extra->setBounds (row.withSizeKeepingCentre (kw - 4, 28));
        r.removeFromTop (2);
    };
    mainTab.setBounds (voiceArea.getRight() - 140, voiceArea.getY() + 6, 62, 20);
    extraTab.setBounds (voiceArea.getRight() - 74, voiceArea.getY() + 6, 62, 20);
    mainTab.setColour (TextButton::buttonColourId, voicePage == 0 ? steel.darker (0.3f) : surface.brighter (0.05f));
    extraTab.setColour (TextButton::buttonColourId, voicePage == 1 ? steel.darker (0.3f) : surface.brighter (0.05f));
    for (int i = 0; i < voiceKnobs.size(); ++i) voiceKnobs[i]->setVisible ((i < 13) == (voicePage == 0));
    for (int i = 0; i < voiceCombos.size(); ++i) voiceCombos[i]->setVisible ((i < 6) == (voicePage == 0));
    lfoRate->setVisible (voicePage == 1); lfoShape->setVisible (voicePage == 1); resampleButton.setVisible (voicePage == 1);
    if (voicePage == 1 && voiceCombos.size() >= 9 && voiceKnobs.size() >= 17)
    {
        label ("LAYER");
        voiceCombos[6]->setBounds (r.removeFromTop (28).reduced (2, 0)); r.removeFromTop (4);
        knobRow ({ 13, 14 }, 70);
        label ("LFO");
        { auto row = r.removeFromTop (28); const int w3 = row.getWidth() / 3;
          voiceCombos[7]->setBounds (row.removeFromLeft (w3).reduced (2, 0)); lfoRate->setBounds (row.removeFromLeft (w3).reduced (2, 0)); lfoShape->setBounds (row.reduced (2, 0)); r.removeFromTop (4); }
        knobRow ({ 15 }, 70);
        label ("FX");
        voiceCombos[8]->setBounds (r.removeFromTop (28).reduced (2, 0)); r.removeFromTop (4);
        knobRow ({ 16 }, 70);
        r.removeFromTop (6);
        resampleButton.setBounds (r.removeFromTop (30).reduced (2, 0));
        r.removeFromTop (r.getHeight() - 62);
    }
    else if (voiceCombos.size() >= 6 && voiceKnobs.size() >= 13)
    {
        label ("SOURCE");
        { auto row = r.removeFromTop (28); voiceCombos[0]->setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2, 0)); voiceCombos[1]->setBounds (row.reduced (2, 0)); r.removeFromTop (4); }
        knobRow ({ 4, 5 }, 70, voiceCombos[2]);                    // blend, start + sample mode
        label ("SHAPE");
        knobRow ({ 0, 1, 2, 3 }, 70);                             // pitch, decay, tone, character
        label ("COLOUR");
        { auto row = r.removeFromTop (28); voiceCombos[3]->setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2, 0)); voiceCombos[4]->setBounds (row.reduced (2, 0)); r.removeFromTop (2); }
        knobRow ({ 6, 7, 8 }, 70);                                // cutoff, reso, drive
        label ("MIX");
        knobRow ({ 9, 10, 11, 12 }, 70, voiceCombos[5]);
        r.removeFromTop (6);          // pan, level, delay, reverb + choke
    }
    auto bottom = r;
    auto b1 = bottom.removeFromTop (28);
    loadSample.setBounds (b1.removeFromLeft (b1.getWidth() / 2).reduced (2, 0)); diceSound.setBounds (b1.reduced (2, 0));
    bottom.removeFromTop (4);
    auto b2 = bottom.removeFromTop (30);
    euclidHits.setBounds (b2.removeFromLeft (84)); euclidRot.setBounds (b2.removeFromLeft (84));
    euclidButton.setBounds (b2.removeFromLeft (100).reduced (2, 0)); clearButton.setBounds (b2.reduced (2, 0));

    // master
    auto m = masterArea.reduced (14).withTrimmedTop (16);
    for (int i = 0; i < masterKnobs.size(); ++i) masterKnobs[i]->setBounds (m.removeFromLeft (i == 0 ? 100 : 90));
    m.removeFromLeft (12);
    {   // two columns of small boxes: clip / delay time / auto fill  and  pad key / pad chords
        auto c1 = m.removeFromLeft (m.getWidth() / 2).reduced (3, 4), c2 = m.reduced (3, 4);
        const int hh = (c1.getHeight() - 8) / 3;
        clipMode->setBounds (c1.removeFromTop (hh)); c1.removeFromTop (4); delayTime->setBounds (c1.removeFromTop (hh)); c1.removeFromTop (4); autoFill->setBounds (c1);
        padKey->setBounds (c2.removeFromTop (hh)); c2.removeFromTop (4); padChords->setBounds (c2.removeFromTop (hh));
    }

    auto pr = perfArea.reduced (14).withTrimmedTop (18);
    {
        auto side = pr.removeFromRight (556);
        xy.setBounds (side.removeFromLeft (128).withSizeKeepingCentre (128, 120));
        side.removeFromLeft (8);
        for (int i = 0; i < 2; ++i) playKnobs[i]->setBounds (side.removeFromLeft (80));
        auto sc = side.removeFromLeft (180).withSizeKeepingCentre (176, 116);
        for (int i = 0; i < 4; ++i) sceneButtons[i]->setBounds (sc.getX() + (i % 2) * 90, sc.getY() + (i / 2) * 60, 86, 54);
        playKnobs[2]->setBounds (side);
        pr.removeFromRight (8);
    }
    const int pw = pr.getWidth() / (BruteCatProcessor::numPerf + 1);
    for (auto* b : perfButtons) b->setBounds (pr.removeFromLeft (pw).reduced (4, 2));
    fillButton.setBounds (pr.reduced (4, 2));
    songBars->setBounds (perfArea.getRight() - 170, perfArea.getY() + 4, 156, 24);
    midiOut->setBounds (perfArea.getRight() - 284, perfArea.getY() + 4, 106, 24);
}

//==============================================================================
// TeLookAndFeel
TeLookAndFeel::TeLookAndFeel()
{
    setColour (PopupMenu::backgroundColourId, surface);
    setColour (PopupMenu::textColourId, text);
    setColour (PopupMenu::highlightedBackgroundColourId, blood);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (PopupMenu::headerTextColourId, dim);
    setColour (ComboBox::textColourId, text);
    setColour (ComboBox::arrowColourId, text);
    setColour (Label::textColourId, text);
    setColour (TextButton::textColourOffId, text);
    setColour (TextButton::textColourOnId, Colours::white);
    setColour (TextButton::buttonColourId, Colour (0xff323237));
    setColour (TextButton::buttonOnColourId, steel);
    setColour (TooltipWindow::backgroundColourId, screen);
    setColour (TooltipWindow::textColourId, Colours::white);
    setColour (Slider::textBoxTextColourId, text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
}

void TeLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto c = s.findColour (Slider::rotarySliderFillColourId);
    const float d = (float) jmin (w, h) - 6.0f;
    const auto centre = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).getCentre();
    const float rad = d * 0.5f;
    // the scale: little dots around the knob, the ones up to the value dark
    for (int i = 0; i <= 10; ++i)
    {
        const float a = a0 + (a1 - a0) * (float) i / 10.0f;
        const auto pt = centre.getPointOnCircumference (rad + 1.5f, a);
        g.setColour ((float) i / 10.0f <= pos + 0.001f ? text : line.brighter (0.15f));
        g.fillEllipse (Rectangle<float> (2.6f, 2.6f).withCentre (pt));
    }
    // the cap: a flat coloured disc with a lip and a shadow, like a real TE knob
    const float cr = rad - 5.0f;
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillEllipse (Rectangle<float> (cr * 2, cr * 2).withCentre (centre.translated (0, 2.0f)));
    g.setColour (c); g.fillEllipse (Rectangle<float> (cr * 2, cr * 2).withCentre (centre));
    g.setColour (Colours::white.withAlpha (0.25f)); g.drawEllipse (Rectangle<float> (cr * 2 - 2, cr * 2 - 2).withCentre (centre), 1.0f);
    // the tick: dark on light caps, white on dark ones
    const auto a = a0 + (a1 - a0) * pos;
    const bool darkCap = c.getPerceivedBrightness() < 0.55f;
    g.setColour (darkCap ? Colours::white : Colour (0xff17171a));
    Path tick; tick.addRoundedRectangle (-1.6f, -cr + 3.0f, 3.2f, cr * 0.55f, 1.6f);
    g.fillPath (tick, AffineTransform::rotation (a).translated (centre));
}

void TeLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour& col, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f, 0.5f);
    const bool on = b.getToggleState();
    Colour fill = on ? b.findColour (TextButton::buttonOnColourId) : col;
    if (over) fill = fill.brighter (0.06f);
    const float press = down ? 1.5f : 0.0f;
    // a key with a lip: a darker edge underneath, the cap on top (it sinks when pressed)
    g.setColour (fill.darker (0.28f)); g.fillRoundedRectangle (r.withTrimmedTop (2.0f), 5.0f);
    g.setColour (fill); g.fillRoundedRectangle (r.withTrimmedBottom (2.0f - press).translated (0, press), 5.0f);
    if (fill.getPerceivedBrightness() > 0.1f) { g.setColour (Colours::white.withAlpha (0.08f)); g.drawHorizontalLine ((int) (r.getY() + 1 + press), r.getX() + 4, r.getRight() - 4); }
}

void TeLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool down)
{
    const bool on = b.getToggleState();
    auto c = on ? b.findColour (TextButton::textColourOnId) : b.findColour (TextButton::textColourOffId);
    const auto fill = on ? b.findColour (TextButton::buttonOnColourId) : b.findColour (TextButton::buttonColourId);
    if (std::abs (c.getPerceivedBrightness() - fill.getPerceivedBrightness()) < 0.3f) c = fill.getPerceivedBrightness() > 0.5f ? Colour (0xff17171a) : Colours::white;
    g.setColour (c);
    g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), jmin (13.0f, (float) b.getHeight() * 0.42f), Font::bold));
    g.drawFittedText (b.getButtonText().toLowerCase(), b.getLocalBounds().reduced (3, 0).translated (0, down ? 0 : -1), Justification::centred, 2);
}

void TeLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& cb)
{
    auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (r.withTrimmedTop (1.5f), 5.0f);
    g.setColour (Colour (0xff323237)); g.fillRoundedRectangle (r.withTrimmedBottom (1.5f), 5.0f);
    Path arrow; const float ax = (float) w - 15.0f, ay = (float) h * 0.5f - 1.0f;
    arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (cb.isEnabled() ? blood : dim); g.fillPath (arrow);
}

void TeLookAndFeel::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (surface);
    g.setColour (line); g.drawRect (0, 0, w, h);
}

void TeLookAndFeel::drawLabel (Graphics& g, Label& l)
{
    if (l.isBeingEdited()) return;
    g.setColour (l.findColour (Label::textColourId));
    const float fh = jmin (12.0f, (float) l.getHeight() * 0.8f);
    g.setFont (FontOptions (Font::getDefaultMonospacedFontName(), fh, Font::bold));
    g.drawFittedText (l.getText().toLowerCase(), l.getLocalBounds().reduced (2, 0), l.getJustificationType(), 1);
}

Label* TeLookAndFeel::createSliderTextBox (Slider& s)
{
    auto* l = CatLookAndFeel::createSliderTextBox (s);
    l->setColour (Label::textColourId, s.findColour (Slider::textBoxTextColourId));
    l->setColour (Label::backgroundColourId, Colours::transparentBlack);
    l->setColour (Label::outlineColourId, Colours::transparentBlack);
    return l;
}
