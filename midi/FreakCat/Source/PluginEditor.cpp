#include "PluginEditor.h"

using namespace juce;

namespace
{
    constexpr int W = 1180, H = 730;
    const Colour bg      (0xff0e0f12);
    const Colour surface (0xff15161a);
    const Colour line    (0xff26282e);
    const Colour text    (0xffd9dbe0);
    const Colour dim     (0xff6c707a);
    const Colour accent  (0xffff8a3d);
}

void FreakLaf::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& slider)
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
    // each section has its own colour, so the eye finds OSC / FILTER / MOTION at once
    const Colour col = slider.isColourSpecified (Slider::rotarySliderFillColourId) ? slider.findColour (Slider::rotarySliderFillColourId) : accent;
    g.setColour (col);
    g.strokePath (arc, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::butt));
    g.setColour (line.brighter (0.35f));
    g.drawEllipse (Rectangle<float> (inner * 2, inner * 2).withCentre (c), 1.0f);
    g.setColour (text);
    g.drawLine (Line<float> (at (ang, inner * 0.25f), at (ang, inner)), 1.5f);
}

cat::Knob* FreakCatEditor::knob (const char* id, const char* caption)
{
    auto* k = knobs.add (new cat::Knob (processor.apvts, id, caption, &processor.midiLearn, accent));
    k->setTextColour (dim.brighter (0.5f));
    addAndMakeVisible (k);
    byId[id] = k;
    return k;
}

cat::ParamCombo* FreakCatEditor::combo (const char* id)
{
    auto* c = combos.add (new cat::ParamCombo (processor.apvts, id, "", &processor.midiLearn, 0));
    addAndMakeVisible (c);
    byId[id] = c;
    return c;
}

FreakCatEditor::FreakCatEditor (FreakCatProcessor& p) : processor (p)
{
    setLookAndFeel (&laf);
    addAndMakeVisible (presetBar);
    for (auto* b : { &randomButton, &spicyButton, &setA, &setB, &sendButton }) addAndMakeVisible (b);
    randomButton.setTooltip ("RANDOM: a new, playable sound on the MicroFreak. Undo (top right) brings the old one back.");
    spicyButton.setTooltip ("SPICY: the current sound a step hotter (more resonance, envelope, spice, a nudge to wave / timbre / shape).");
    setA.setTooltip ("SET A: remember the current sound as A (then make another one and SET B, and slide with MORPH).");
    setB.setTooltip ("SET B: remember the current sound as B.");
    sendButton.setTooltip ("SEND ALL: send every control to the MicroFreak now (after switching it on, or changing its patch).");
    randomButton.onClick = [this] { processor.randomise(); };
    spicyButton.onClick = [this] { processor.spicy(); };
    setA.onClick = [this] { processor.setMorph (false); };
    setB.onClick = [this] { processor.setMorph (true); };
    sendButton.onClick = [this] { processor.sendAll(); };
    morphToggle = std::make_unique<cat::ParamToggle> (processor.apvts, "morphon", "MORPH ON", &processor.midiLearn);
    thruToggle = std::make_unique<cat::ParamToggle> (processor.apvts, "thru", "NOTES THRU", &processor.midiLearn);
    addAndMakeVisible (*morphToggle);
    addAndMakeVisible (*thruToggle);

    combo ("type");
    knob ("wave", "WAVE"); knob ("timbre", "TIMBRE"); knob ("shape", "SHAPE");
    knob ("cutoff", "CUTOFF"); knob ("reso", "RESONANCE"); knob ("fenv", "ENV AMT");
    knob ("attack", "ATTACK"); knob ("decay", "DECAY"); knob ("sustain", "SUSTAIN");
    knob ("cycrise", "RISE"); knob ("cycfall", "FALL"); knob ("cychold", "HOLD"); knob ("cycamt", "AMOUNT");
    knob ("lfo", "LFO RATE"); knob ("arp", "ARP RATE"); knob ("glide", "GLIDE"); knob ("spice", "SPICE");
    knob ("morph", "MORPH");
    for (int m = 1; m <= 3; ++m)
    {
        const String n (m);
        combo (("m" + n + "tgt").toRawUTF8());
        combo (("m" + n + "shape").toRawUTF8());
        knob (("m" + n + "rate").toRawUTF8(), "RATE");
        knob (("m" + n + "depth").toRawUTF8(), "DEPTH");
    }
    knob ("channel", "CHANNEL");
    setSize (W, H);
    startTimerHz (10);
}

FreakCatEditor::~FreakCatEditor() { setLookAndFeel (nullptr); }

void FreakCatEditor::timerCallback()
{
    // the live line: what goes to the MicroFreak, what comes from it
    const int sent = processor.sentCount.load(), rec = processor.received.load();
    if (rec != lastReceived) { lastReceived = rec; lastInAt = Time::getMillisecondCounter(); }
    const bool hearing = rec > 0 && Time::getMillisecondCounter() - lastInAt < 3000;
    String s;
    if (processor.lastCc.load() >= 0) s << "to MicroFreak: CC " << processor.lastCc.load() << " = " << processor.lastValue.load() << "   (" << sent << " sent)";
    else s << "nothing sent yet";
    s << "      from MicroFreak: " << (rec > 0 ? String (rec) + " knob moves" + (hearing ? "  (live)" : "") : String ("nothing yet - set this track's MIDI input to the MicroFreak to see its knobs here"));
    float offs = 0.0f;
    for (int m = 1; m <= 3; ++m) offs += processor.apvts.getRawParameterValue ("m" + String (m) + "tgt")->load() * (float) (m * 37)
                                     + (std::abs (processor.apvts.getRawParameterValue ("m" + String (m) + "depth")->load()) < 0.01f ? 0.5f * (float) m : 0.0f);
    if (offs != lastModTargets) { lastModTargets = offs; repaint(); }
    if (s != status || sent != lastSentCount) { status = s; lastSentCount = sent; repaint (0, 50, W, 22); }
}

void FreakCatEditor::tintKnobs()
{
    for (auto* k : knobs)
        for (auto& sec : sections)
            if (sec.r.contains (k->getBounds().getCentre()))
                k->getSlider().setColour (Slider::rotarySliderFillColourId, sec.colour);
}

void FreakCatEditor::paint (Graphics& g)
{
    g.fillAll (bg);
    g.setColour (text);
    g.setFont (FontOptions (13.0f, Font::bold).withKerningFactor (0.25f));
    g.drawText ("FREAK-CAT", 28, 20, 200, 22, Justification::left);
    g.setColour (dim);
    g.setFont (FontOptions (11.0f));
    // (subtitle removed)
    g.setColour (dim.brighter (0.3f));
    g.drawText (status, 28, 52, W - 56, 18, Justification::left);
    for (auto& s : sections)
    {
        g.setColour (surface);
        g.fillRoundedRectangle (s.r.toFloat(), 8.0f);
        g.setColour (line);
        g.drawRoundedRectangle (s.r.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setColour (s.colour.withAlpha (0.8f));
        g.fillRect ((float) s.r.getX() + 10.0f, (float) s.r.getY(), (float) s.r.getWidth() - 20.0f, 2.0f);
        g.setColour (s.colour);
        g.setFont (FontOptions (10.5f, Font::bold).withKerningFactor (0.15f));
        g.drawText (s.title, s.r.reduced (12, 6).withHeight (14), Justification::left);
    }
    // a modulator set to Off says what it would do, instead of sitting there dead
    g.setFont (FontOptions (11.0f));
    for (int m = 1; m <= 3; ++m)
    {
        auto* tgt = byId["m" + String (m) + "tgt"];
        if (tgt == nullptr) continue;
        const bool off = processor.apvts.getRawParameterValue ("m" + String (m) + "tgt")->load() < 0.5f;
        const bool still = std::abs (processor.apvts.getRawParameterValue ("m" + String (m) + "depth")->load()) < 0.01f;
        const auto name = FreakCatProcessor::modTargetName (roundToInt (processor.apvts.getRawParameterValue ("m" + String (m) + "tgt")->load()));
        g.setColour (off || still ? dim : Colour (0xff4fd8ff));
        g.drawText (off ? "off - pick a knob here and it starts to move by itself"
                        : still ? name + " - turn DEPTH up to make it move" : "moving " + name,
                    tgt->getBounds().translated (0, 30).withHeight (14).withWidth (460), Justification::left);
    }
}

void FreakCatEditor::resized()
{
    presetBar.setBounds (W - 28 - 200 - 380, 16, 380, 30);
    randomButton.setBounds (W - 28 - 190, 16, 92, 30);
    spicyButton.setBounds (W - 28 - 92, 16, 92, 30);
    sections.clear();
    auto row = [] (Rectangle<int> r, int n) { return r.getWidth() / n; };

    auto osc = Rectangle<int> (16, 80, 560, 160);
    sections.push_back ({ "OSCILLATOR", osc, Colour (0xffff8a3d) });
    {
        auto r = osc.reduced (12).withTrimmedTop (18);
        place ("type", r.removeFromLeft (190).withSizeKeepingCentre (190, 32));
        r.removeFromLeft (10);
        const int kw = row (r, 3);
        for (auto* id : { "wave", "timbre", "shape" }) place (id, r.removeFromLeft (kw));
    }
    auto fil = Rectangle<int> (588, 80, W - 604, 160);
    sections.push_back ({ "FILTER", fil, Colour (0xffffc23d) });
    {
        auto r = fil.reduced (12).withTrimmedTop (18);
        const int kw = row (r, 3);
        for (auto* id : { "cutoff", "reso", "fenv" }) place (id, r.removeFromLeft (kw));
    }
    auto env = Rectangle<int> (16, 252, 330, 150);
    sections.push_back ({ "ENVELOPE", env, Colour (0xff9be15d) });
    {
        auto r = env.reduced (12).withTrimmedTop (18);
        const int kw = row (r, 3);
        for (auto* id : { "attack", "decay", "sustain" }) place (id, r.removeFromLeft (kw));
    }
    auto cyc = Rectangle<int> (358, 252, 420, 150);
    sections.push_back ({ "CYCLING ENVELOPE", cyc, Colour (0xffff5fa2) });
    {
        auto r = cyc.reduced (12).withTrimmedTop (18);
        const int kw = row (r, 4);
        for (auto* id : { "cycrise", "cycfall", "cychold", "cycamt" }) place (id, r.removeFromLeft (kw));
    }
    auto mot = Rectangle<int> (790, 252, W - 806, 150);
    sections.push_back ({ "MOTION", mot, Colour (0xff4fd8ff) });
    {
        auto r = mot.reduced (12).withTrimmedTop (18);
        const int kw = row (r, 4);
        for (auto* id : { "lfo", "arp", "glide", "spice" }) place (id, r.removeFromLeft (kw));
    }
    auto mor = Rectangle<int> (16, 414, 300, 300);
    sections.push_back ({ "MORPH", mor, Colour (0xffc792ff) });
    {
        auto r = mor.reduced (12).withTrimmedTop (18);
        auto left = r.removeFromLeft (130);
        setA.setBounds (left.removeFromTop (40).reduced (0, 4));
        setB.setBounds (left.removeFromTop (40).reduced (0, 4));
        morphToggle->setBounds (left.removeFromTop (40).reduced (0, 4));
        place ("morph", r.reduced (6));
    }
    auto mods = Rectangle<int> (328, 414, 640, 300);
    sections.push_back ({ "MODULATORS", mods, Colour (0xff4fd8ff) });
    {
        auto r = mods.reduced (12).withTrimmedTop (18);
        const int rh = r.getHeight() / 3;
        for (int m = 1; m <= 3; ++m)
        {
            auto rr = r.removeFromTop (rh);
            const String n (m);
            place ("m" + n + "tgt", rr.removeFromLeft (200).withSizeKeepingCentre (200, 28));
            rr.removeFromLeft (8);
            place ("m" + n + "shape", rr.removeFromLeft (120).withSizeKeepingCentre (120, 28));
            rr.removeFromLeft (8);
            place ("m" + n + "rate", rr.removeFromLeft (rr.getWidth() / 2));
            place ("m" + n + "depth", rr);
        }
    }
    auto mid = Rectangle<int> (980, 414, W - 996, 300);
    sections.push_back ({ "MIDI", mid, Colour (0xff8a8f9a) });
    {
        auto r = mid.reduced (12).withTrimmedTop (18);
        place ("channel", r.removeFromTop (90));
        thruToggle->setBounds (r.removeFromTop (40).reduced (0, 4));
        sendButton.setBounds (r.removeFromTop (40).reduced (0, 4));
    }
    tintKnobs();
}
