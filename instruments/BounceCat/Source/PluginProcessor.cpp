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

AudioProcessorValueTreeState::ParameterLayout BounceCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "material", 1 }, "Material", bounce::materialNames(), 1));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", bounce::scaleNames(), 2));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "climb", 1 }, "Climb", -4, 4, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "fall", 1 }, "Fall", NormalisableRange<float> (0.08f, 1.5f, 0.0f, 0.5f), 0.45f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 1000.0f)) + " ms"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "bounce", 1 }, "Bounce", NormalisableRange<float> (0.3f, 0.95f), 0.78f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tone", 1 }, "Tone", NormalisableRange<float> (0.0f, 1.0f), 0.6f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "decay", 1 }, "Ring", NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent()));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "repeat", 1 }, "Repeat", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "room", 1 }, "Room", NormalisableRange<float> (0.0f, 1.0f), 0.35f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 6.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    return l;
}

const std::vector<BounceCatProcessor::Preset>& BounceCatProcessor::presets()
{
    // material: 0 Wood 1 Glass 2 Bell 3 Pluck 4 Kalimba 5 Metal; scale: 0 Major 1 Minor 2 Pentatonic 3 Chromatic
    static const std::vector<Preset> list {
        { "Glass Marbles",     {} },
        { "Ping Pong",         { { "material", 0 }, { "climb", 0 }, { "fall", 0.3f }, { "bounce", 0.85f }, { "room", 0.15f } } },
        { "Kalimba Stairs",    { { "material", 4 }, { "climb", 1 }, { "scale", 2 }, { "fall", 0.5f }, { "room", 0.4f } } },
        { "Falling Bells",     { { "material", 2 }, { "climb", -1 }, { "scale", 1 }, { "fall", 0.8f }, { "bounce", 0.7f }, { "decay", 0.8f }, { "room", 0.6f } } },
        { "Trrrrrr",           { { "material", 5 }, { "climb", 0 }, { "fall", 0.12f }, { "bounce", 0.9f }, { "tone", 0.8f } } },
        { "Harp Rain",         { { "material", 3 }, { "climb", 2 }, { "scale", 0 }, { "fall", 0.35f }, { "bounce", 0.75f }, { "room", 0.5f } } },
        { "Marimba Roll",      { { "material", 0 }, { "climb", 1 }, { "scale", 1 }, { "fall", 0.25f }, { "bounce", 0.88f }, { "room", 0.3f } } },
        { "Space Ball",        { { "material", 1 }, { "climb", 3 }, { "fall", 1.3f }, { "bounce", 0.8f }, { "decay", 0.9f }, { "room", 0.85f } } },
        { "Chromatic Chaos",   { { "material", 5 }, { "climb", -2 }, { "scale", 3 }, { "fall", 0.2f }, { "bounce", 0.82f } } },
        { "Music Box Drop",    { { "material", 4 }, { "climb", 2 }, { "scale", 0 }, { "fall", 0.6f }, { "bounce", 0.65f }, { "tone", 0.8f }, { "room", 0.45f } } },
    };
    return list;
}

void BounceCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

const String BounceCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

BounceCatProcessor::BounceCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BounceCat", createLayout())
{
    applyPreset (0);
}

bool BounceCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void BounceCatProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    limiter.prepare (sampleRate);
}

bounce::Settings BounceCatProcessor::settings() const
{
    bounce::Settings s;
    s.material = roundToInt (p ("material")); s.scale = roundToInt (p ("scale")); s.climb = roundToInt (p ("climb"));
    s.fall = p ("fall"); s.bounce = p ("bounce"); s.tone = p ("tone"); s.decay = p ("decay");
    s.repeat = p ("repeat") > 0.5f; s.room = p ("room"); s.outDb = p ("output");
    return s;
}

void BounceCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    keyboard.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    buffer.clear();
    const auto s = settings();
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = jlimit (0, buffer.getNumSamples(), meta.samplePosition);
        if (at > pos) { engine.process (buffer, pos, at - pos, s); pos = at; }
        const auto m = meta.getMessage();
        if (m.isNoteOn()) engine.noteOn (m.getNoteNumber(), m.getFloatVelocity(), s);
        else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allOff();
    }
    if (pos < buffer.getNumSamples()) engine.process (buffer, pos, buffer.getNumSamples() - pos, s);
    if (buffer.getNumChannels() > 1) limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
    else limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (0), buffer.getNumSamples());
}

void BounceCatProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void BounceCatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto state = ValueTree::fromXml (*xml);
        currentPreset = (int) state.getProperty ("preset", -1);
        state.removeProperty ("preset", nullptr);
        apvts.replaceState (state);
    }
}

AudioProcessorEditor* BounceCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<BounceCatEditor> (*this), "Bounce-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<BounceCatProcessor>();
}
