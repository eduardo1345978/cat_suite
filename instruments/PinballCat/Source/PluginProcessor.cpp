#include "ProEditor.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

using namespace juce;

namespace
{
AudioParameterFloatAttributes percent()
{
    return AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; });
}
}

AudioProcessorValueTreeState::ParameterLayout PinballCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto choice = [&l] (const char* id, const char* name, StringArray items, int def) { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto amount = [&l] (const char* id, const char* name, float def) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, percent())); };
    choice ("layout", "Table", pinball::Engine::layoutNames(), 0);
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "balls", 1 }, "Balls", 1, pinball::maxBalls, 2));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gravity", 1 }, "Gravity", NormalisableRange<float> (0.3f, 3.0f), 1.2f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " g"; })));
    amount ("bounce", "Bounce", 0.85f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "speed", 1 }, "Speed", NormalisableRange<float> (0.3f, 2.0f), 1.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + "x"; })));
    choice ("flip", "Flippers", pinball::flipNames(), 0);
    amount ("thump", "Thump", 0.0f);
    choice ("key", "Key", pinball::keyNames(), 0);
    choice ("scale", "Scale", pinball::scaleNames(), 2);
    choice ("octave", "Octave", StringArray { "-1", "0", "+1" }, 1);
    choice ("quantize", "Quantize", pinball::quantizeNames(), 1);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "chordFollow", 1 }, "Chord Follow", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "midiOut", 1 }, "MIDI Out", true));
    choice ("sound", "Sound", pinball::soundNames(), 0);
    amount ("decay", "Decay", 0.5f);
    amount ("reverb", "Reverb", 0.35f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 6.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    return l;
}

const std::vector<PinballCatProcessor::Preset>& PinballCatProcessor::presets()
{
    // layout: 0 Classic, 1 Spiral, 2 Garden, 3 Ladder, 4 Diamond, 5 Rain; sound: 0 Mallet, 1 Bell, 2 Pluck, 3 Glass, 4 Chip
    // scale: 0 Major, 1 Minor, 2 Pentatonic, 3 Minor Pent, 4 Dorian, 5 Japanese, 6 Whole Tone; quantize: 0 off, 1 1/16, 2 1/8; flip: 0 beat, 1 2 beats, 2 bar
    static const std::vector<Preset> list {
        { "Arcade Night",       { { "layout", 0 }, { "sound", 0 }, { "scale", 2 }, { "balls", 2 } } },
        { "Music Box Spiral",   { { "layout", 1 }, { "sound", 3 }, { "scale", 0 }, { "balls", 1 }, { "reverb", 0.5f }, { "decay", 0.6f } } },
        { "Zen Garden",         { { "layout", 2 }, { "sound", 1 }, { "scale", 5 }, { "gravity", 0.6f }, { "balls", 2 }, { "quantize", 2 }, { "reverb", 0.6f }, { "flip", 1 } } },
        { "Ladder Up",          { { "layout", 3 }, { "sound", 2 }, { "scale", 4 }, { "balls", 2 }, { "key", 2 } } },
        { "Chip Tilt",          { { "layout", 0 }, { "sound", 4 }, { "scale", 3 }, { "balls", 3 }, { "speed", 1.3f }, { "thump", 0.6f }, { "reverb", 0.15f } } },
        { "Diamond Rain",       { { "layout", 4 }, { "sound", 3 }, { "scale", 0 }, { "balls", 3 }, { "reverb", 0.5f } } },
        { "Rainstorm",          { { "layout", 5 }, { "sound", 0 }, { "scale", 1 }, { "balls", 6 }, { "quantize", 1 }, { "decay", 0.3f }, { "key", 9 } } },
        { "Lullaby",            { { "layout", 2 }, { "sound", 1 }, { "scale", 0 }, { "gravity", 0.5f }, { "speed", 0.7f }, { "reverb", 0.7f }, { "balls", 1 }, { "flip", 2 } } },
        { "Multiball Madness",  { { "layout", 0 }, { "sound", 2 }, { "scale", 2 }, { "balls", 8 }, { "speed", 1.4f }, { "thump", 0.5f }, { "quantize", 1 } } },
        { "Free Physics",       { { "layout", 1 }, { "sound", 0 }, { "scale", 2 }, { "quantize", 0 }, { "balls", 3 } } },
        { "Kick & Ping",        { { "layout", 3 }, { "sound", 4 }, { "scale", 3 }, { "thump", 1.0f }, { "balls", 2 }, { "flip", 0 } } },
        { "Your Chords",        { { "layout", 0 }, { "sound", 1 }, { "chordFollow", 1 }, { "balls", 3 }, { "reverb", 0.45f } } },
    };
    return list;
}

void PinballCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output" && rp->getParameterID() != "midiOut") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    engine.setLayout (c ("layout"));
}

const String PinballCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

PinballCatProcessor::PinballCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PinballCat", createLayout())
{
    apvts.addParameterListener ("layout", this);
    applyPreset (0);
}

PinballCatProcessor::~PinballCatProcessor() { apvts.removeParameterListener ("layout", this); }

void PinballCatProcessor::parameterChanged (const String&, float v)
{
    // a new table: the bumpers move to it (they are atomics - the audio just plays what is there)
    engine.setLayout (roundToInt (v));
}

bool PinballCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void PinballCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    limiter.prepare (sampleRate);
}

pinball::Settings PinballCatProcessor::settings() const
{
    pinball::Settings s;
    s.balls = c ("balls"); s.gravity = p ("gravity"); s.bounce = p ("bounce"); s.speed = p ("speed");
    s.flip = c ("flip"); s.thump = p ("thump");
    s.key = c ("key"); s.scale = c ("scale"); s.octave = c ("octave") - 1; s.quantize = c ("quantize"); s.chordFollow = p ("chordFollow") > 0.5f;
    s.sound = c ("sound"); s.decay = p ("decay"); s.reverb = p ("reverb"); s.outDb = p ("output");
    s.bpm = lastBpm;
    return s;
}

void PinballCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    keyboard.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    auto s = settings();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm(); b.hasValue() && *b > 20.0) lastBpm = *b;
            if (auto q = pos->getPpqPosition(); q.hasValue()) s.ppq = *q;
            s.playing = pos->getIsPlaying() && pos->getPpqPosition().hasValue();
        }
    s.bpm = lastBpm;
    MidiBuffer out;
    engine.process (buffer, midi, p ("midiOut") > 0.5f ? &out : nullptr, s);
    midi.swapWith (out);
    if (buffer.getNumChannels() > 1) limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
    else limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (0), buffer.getNumSamples());
}

void PinballCatProcessor::getStateInformation (MemoryBlock& dest)
{
    auto st = apvts.copyState();
    st.setProperty ("preset", currentPreset.load(), nullptr);
    // the table as you left it (you can move the bumpers)
    String b;
    for (auto& bp : engine.bumpers) if (bp.on.load()) b << String (bp.x.load(), 4) << "," << String (bp.y.load(), 4) << "," << String (bp.r.load(), 4) << ";";
    st.setProperty ("bumpers", b, nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void PinballCatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto st = ValueTree::fromXml (*xml);
        currentPreset = (int) st.getProperty ("preset", -1);
        const auto b = StringArray::fromTokens (st.getProperty ("bumpers", "").toString(), ";", "");
        st.removeProperty ("preset", nullptr);
        st.removeProperty ("bumpers", nullptr);
        apvts.replaceState (st);
        int i = 0;
        for (auto& t : b)
        {
            const auto v = StringArray::fromTokens (t, ",", "");
            if (v.size() != 3 || i >= pinball::maxBumpers) continue;
            auto& bp = engine.bumpers[(size_t) i++];
            bp.x = v[0].getFloatValue(); bp.y = v[1].getFloatValue(); bp.r = v[2].getFloatValue(); bp.on = true;
        }
        if (i > 0) for (; i < pinball::maxBumpers; ++i) engine.bumpers[(size_t) i].on = false;
    }
}

AudioProcessorEditor* PinballCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<PinballCatEditor> (*this), "Pinball-Cat");
}

#ifndef PINBALL_CHECK
AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<PinballCatProcessor>();
}
#endif
