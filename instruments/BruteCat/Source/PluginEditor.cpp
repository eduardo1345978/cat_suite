#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int W = 1320, H = 860;
    const Colour bg      (0xff0c0c0e);
    const Colour surface (0xff151519);
    const Colour line    (0xff2a2a31);
    const Colour text    (0xffe8e6e3);
    const Colour dim     (0xff7d7b82);
    const Colour blood   (0xffff3b2f);
    const Colour steel   (0xff9aa6b2);
    const Colour laneCol[8] { Colour (0xffff3b2f), Colour (0xffff8a2f), Colour (0xffffd23f), Colour (0xff9be35a),
                              Colour (0xff3fd0c9), Colour (0xff5aa2ff), Colour (0xffb07bff), Colour (0xffff5fb0) };
    const char* rateNames[5] { "1/32", "1/16", "1/8", "1/16T", "1/8T" };
    const Rectangle<int> gridArea (16, 120, 900, 8 * 54), voiceArea (930, 120, 374, 432), masterArea (16, 566, 1288, 150), perfArea (16, 726, 1288, 118);
}

//==============================================================================
LaneGrid::LaneGrid (BruteCatProcessor& p, std::function<void (int)> sel) : processor (p), onSelect (std::move (sel))
{
    setTooltip ("Click a step to switch it on or off, drag to paint. In VEL / PROB / RATCHET / PITCH / NUDGE mode drag up and down to set the value. "
                "The left strip: play the voice, Mute, Solo, lane length, step rate and DICE for a new rhythm.");
}

Rectangle<int> LaneGrid::laneRect (int lane) const { return { 0, lane * 54, getWidth(), 50 }; }
Rectangle<int> LaneGrid::stepRect (int lane, int step) const
{
    const int x0 = labelW + 8, w = (getWidth() - x0) / 16;
    return { x0 + step * w + (step / 4) * 0, lane * 54 + 2, w - 3, 46 };
}
Rectangle<int> LaneGrid::button (int lane, int b) const
{
    const int y = lane * 54 + 26;
    switch (b)
    {
        case 0: return { 6, lane * 54 + 6, 38, 38 };
        case 1: return { 112, y, 22, 20 };
        case 2: return { 136, y, 22, 20 };
        case 3: return { 162, y, 16, 20 };
        case 4: return { 202, y, 16, 20 };
        case 5: return { 162, lane * 54 + 4, 56, 18 };
        default: return { 222, lane * 54 + 6, 24, 38 };
    }
}

LaneGrid::Hit LaneGrid::hitTest (Point<int> p) const
{
    Hit h;
    h.lane = jlimit (0, 7, p.y / 54);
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
        const float m = jmin (1.0f, processor.voiceMeter[(size_t) lane].load());
        g.setColour (c.withAlpha (0.25f + 0.75f * m)); g.fillRoundedRectangle (pb, 6.0f);
        // name
        g.setColour (text); g.setFont (FontOptions (13.0f, Font::bold));
        const int eng = roundToInt (processor.p (BruteCatProcessor::vid (lane, "engine")));
        g.drawText (brute::engineNames()[eng], 52, lane * 54 + 4, 108, 18, Justification::left);
        g.setColour (dim); g.setFont (FontOptions (10.5f));
        const float blend = processor.p (BruteCatProcessor::vid (lane, "blend"));
        g.drawText (blend > 0.02f ? brute::sampleNames()[roundToInt (processor.p (BruteCatProcessor::vid (lane, "smp")))] + " " + String (roundToInt (blend * 100)) + "%" : String ("synth"),
                    52, lane * 54 + 26, 60, 20, Justification::left);
        auto smallBtn = [&g] (Rectangle<int> r, const String& t, bool on, Colour oc)
        {
            g.setColour (on ? oc : line); g.fillRoundedRectangle (r.toFloat(), 4.0f);
            g.setColour (on ? Colours::black : text.withAlpha (0.8f)); g.setFont (FontOptions (10.5f, Font::bold)); g.drawText (t, r, Justification::centred);
        };
        smallBtn (button (lane, 1), "M", processor.p (BruteCatProcessor::vid (lane, "mute")) > 0.5f, Colour (0xffffb000));
        smallBtn (button (lane, 2), "S", processor.p (BruteCatProcessor::vid (lane, "solo")) > 0.5f, Colour (0xff4fd1ff));
        smallBtn (button (lane, 3), "-", false, c); smallBtn (button (lane, 4), "+", false, c);
        g.setColour (text); g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (String (tr.length), 178, lane * 54 + 26, 24, 20, Justification::centred);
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
            g.setColour (! inLane ? bg : beat ? line.brighter (0.15f) : line);
            g.fillRoundedRectangle (r, 4.0f);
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
                    default:          fill = 0.35f + 0.65f * st.vel; break;
                }
                const Colour sc = c.withAlpha (mode == Trig ? 0.35f + 0.65f * st.prob : 1.0f);
                if (mode == Trig) { g.setColour (sc); g.fillRoundedRectangle (r.reduced (2.0f), 3.0f); }
                else
                {
                    g.setColour (c.withAlpha (0.25f)); g.fillRoundedRectangle (r.reduced (2.0f), 3.0f);
                    g.setColour (c); g.fillRoundedRectangle (r.reduced (2.0f).withTrimmedTop (r.getHeight() * (1.0f - jlimit (0.0f, 1.0f, fill))), 3.0f);
                }
                g.setColour (Colours::black.withAlpha (0.75f)); g.setFont (FontOptions (10.0f, Font::bold));
                String tag;
                if (st.ratchet > 1) tag << "x" << st.ratchet;
                if (std::abs (st.pitch) > 0.01f) tag << (tag.isEmpty() ? "" : " ") << (st.pitch > 0 ? "+" : "") << roundToInt (st.pitch);
                if (st.prob < 0.99f && mode == Trig) tag << (tag.isEmpty() ? "" : " ") << roundToInt (st.prob * 100) << "%";
                if (tag.isNotEmpty()) g.drawText (tag, r.reduced (2.0f), Justification::centredBottom);
            }
            if (idx == cur) { g.setColour (Colours::white.withAlpha (0.9f)); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 2.0f); }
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
    const int x0 = labelW + 8, w = (getWidth() - x0) / 16;
    const int s = jlimit (0, 15, (e.x - x0) / jmax (1, w)) + page * 16;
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
    play->setTooltip ("PLAY: run Brute-Cat on its own clock (in a DAW it follows the song by itself).");
    addAndMakeVisible (*style); addAndMakeVisible (*play);
    diceBeat.setColour (TextButton::buttonColourId, blood);
    diceBeat.setColour (TextButton::textColourOffId, Colours::black);
    diceBeat.setTooltip ("DICE BEAT: a whole new kit, beat and tempo in the chosen style.");
    diceBeat.onClick = [this] { processor.diceBeat(); selectVoice (voice); grid.repaint(); };
    addAndMakeVisible (diceBeat);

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

    const char* modes[] { "TRIG", "VELOCITY", "PROBABILITY", "RATCHET", "PITCH", "NUDGE" };
    for (int i = 0; i < 6; ++i)
    {
        auto* b = modeButtons.add (new TextButton (modes[i]));
        b->onClick = [this, i] { grid.mode = i; grid.repaint(); };
        addAndMakeVisible (b);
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
        b->onStateChange = [this, i, b] { processor.setPerf (i, b->isDown()); };
        b->setColour (TextButton::buttonColourId, surface.brighter (0.1f));
        addAndMakeVisible (b);
    }

    // master
    auto mk = [this] (const char* id, const char* cap, const char* tip)
    {
        auto* k = masterKnobs.add (new cat::Knob (processor.apvts, id, cap, &processor.midiLearn, blood));
        k->getSlider().setTooltip (tip); addAndMakeVisible (k);
    };
    mk ("brutal", "BRUTAL", "BRUTAL: three bands squashed up and down (quiet tails come up, peaks come down), saturated and glued. The mod wheel rides it.");
    mk ("human", "HUMAN", "HUMAN: every hit a little different - timing, pitch, tone, level - like a real drummer or an old analogue machine. 0 = robot.");
    mk ("pump", "PUMP", "PUMP: everything ducks when voice 1 (the kick) hits - the sidechain pump.");
    mk ("swing", "SWING", "SWING: every second step a little late.");
    mk ("tempo", "TEMPO", "TEMPO for the own clock (in a DAW the song's tempo wins).");
    mk ("dlyfb", "DELAY FB", "DELAY FEEDBACK of the ping-pong delay (send it from each voice with DELAY).");
    mk ("revsize", "REVERB", "REVERB SIZE (send it from each voice with REVERB).");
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
    startTimerHz (24);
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
    resized();
    repaint();
}

void BruteCatEditor::timerCallback()
{
    for (int i = 0; i < patternButtons.size(); ++i)
    {
        const bool on = processor.playPattern.load() == i, ed = processor.editPattern.load() == i, q = processor.queuedPattern.load() == i;
        patternButtons[i]->setColour (TextButton::buttonColourId, on ? blood : q ? blood.withAlpha (0.4f) : ed ? line.brighter (0.3f) : surface.brighter (0.05f));
    }
    for (int i = 0; i < modeButtons.size(); ++i) modeButtons[i]->setColour (TextButton::buttonColourId, grid.mode == i ? steel.darker (0.3f) : surface.brighter (0.05f));
    for (int i = 0; i < pageButtons.size(); ++i) pageButtons[i]->setColour (TextButton::buttonColourId, grid.page == i ? steel.darker (0.3f) : surface.brighter (0.05f));
    grid.repaint();
}

void BruteCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (blood);
    g.setFont (FontOptions (15.0f, Font::bold).withKerningFactor (0.3f));
    g.drawText ("BRUTE-CAT", 24, 18, 160, 24, Justification::left);
    auto panel = [&g] (Rectangle<int> r, const String& t, Colour c)
    {
        g.setColour (surface); g.fillRoundedRectangle (r.toFloat(), 10.0f);
        g.setColour (line); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10.0f, 1.0f);
        g.setColour (c); g.setFont (FontOptions (10.5f, Font::bold).withKerningFactor (0.15f));
        g.drawText (t, r.reduced (14, 7).withHeight (14), Justification::left);
    };
    panel (voiceArea, "VOICE " + String (voice + 1) + "  " + brute::engineNames()[roundToInt (processor.p (BruteCatProcessor::vid (voice, "engine")))].toUpperCase(), laneCol[voice]);
    panel (masterArea, "MASTER", blood);
    panel (perfArea, "PERFORM  (hold)", steel);
}

void BruteCatEditor::resized()
{
    presetBar.setBounds (W - 24 - 400, 14, 400, 30);
    style->setBounds (200, 14, 150, 30);
    diceBeat.setBounds (358, 14, 120, 30);
    play->setBounds (486, 14, 90, 30);
    // patterns, modes, pages
    for (int i = 0; i < patternButtons.size(); ++i) patternButtons[i]->setBounds (16 + i * 40, 62, 36, 30);
    copyButton.setBounds (16 + 8 * 40, 62, 70, 30);
    for (int i = 0; i < modeButtons.size(); ++i) modeButtons[i]->setBounds (430 + i * 92, 62, 88, 30);
    for (int i = 0; i < pageButtons.size(); ++i) pageButtons[i]->setBounds (W - 16 - (4 - i) * 64, 62, 60, 30);
    grid.setBounds (gridArea);

    // the voice panel
    auto r = voiceArea.reduced (14).withTrimmedTop (18);
    auto comboRow = [&r] (Component* a, Component* b) { auto row = r.removeFromTop (30); a->setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2, 0)); b->setBounds (row.reduced (2, 0)); r.removeFromTop (6); };
    library.setBounds (r.removeFromTop (30).reduced (2, 0)); r.removeFromTop (6);
    if (voiceCombos.size() >= 6)
    {
        comboRow (voiceCombos[0], voiceCombos[1]);
        comboRow (voiceCombos[2], voiceCombos[3]);
        comboRow (voiceCombos[4], voiceCombos[5]);
    }
    const int kw = r.getWidth() / 5, kh = 62;
    for (int i = 0; i < voiceKnobs.size(); ++i)
        voiceKnobs[i]->setBounds (r.getX() + (i % 5) * kw, r.getY() + (i / 5) * kh, kw, kh);
    auto bottom = Rectangle<int> (voiceArea.getX() + 14, voiceArea.getBottom() - 70, voiceArea.getWidth() - 28, 60);
    auto b1 = bottom.removeFromTop (28);
    loadSample.setBounds (b1.removeFromLeft (b1.getWidth() / 2).reduced (2, 0)); diceSound.setBounds (b1.reduced (2, 0));
    bottom.removeFromTop (4);
    euclidHits.setBounds (bottom.removeFromLeft (90)); euclidRot.setBounds (bottom.removeFromLeft (90));
    euclidButton.setBounds (bottom.removeFromLeft (90).reduced (2, 0)); clearButton.setBounds (bottom.reduced (2, 0));

    // master
    auto m = masterArea.reduced (14).withTrimmedTop (16);
    for (auto* k : masterKnobs) k->setBounds (m.removeFromLeft (108));
    m.removeFromLeft (20);
    clipMode->setBounds (m.removeFromLeft (180).withSizeKeepingCentre (170, 30));
    delayTime->setBounds (m.removeFromLeft (180).withSizeKeepingCentre (170, 30));

    auto pr = perfArea.reduced (14).withTrimmedTop (18);
    const int pw = pr.getWidth() / BruteCatProcessor::numPerf;
    for (auto* b : perfButtons) b->setBounds (pr.removeFromLeft (pw).reduced (4, 2));
}
