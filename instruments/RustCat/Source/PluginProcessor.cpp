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

AudioProcessorValueTreeState::ParameterLayout RustCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "sound", 1 }, "Sound", rust::soundNames(), 0));
    for (auto [id, name, def] : { std::tuple { "tone", "Tone", 0.5f }, { "rust", "Rust", 0.35f }, { "creak", "Creak", 0.3f },
                                  { "lofi", "Lo-fi", 0.25f }, { "air", "Air", 0.25f }, { "room", "Room", 0.35f } })
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 6.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    return l;
}

const std::vector<RustCatProcessor::Preset>& RustCatProcessor::presets()
{
    // sound: 0 Clarinet 1 Music Box 2 Pump Organ 3 Tin Bells 4 Toy Piano
    static const std::vector<Preset> list {
        { "Rusty Clarinet",     {} },
        { "Tiny Music Box",     { { "sound", 1 }, { "rust", 0.3f }, { "creak", 0.4f }, { "room", 0.4f } } },
        { "Attic Pump Organ",   { { "sound", 2 }, { "rust", 0.25f }, { "air", 0.4f }, { "room", 0.45f } } },
        { "Tin Bells",          { { "sound", 3 }, { "rust", 0.2f }, { "creak", 0.2f }, { "room", 0.5f } } },
        { "Toy Piano Factory",  { { "sound", 4 }, { "creak", 0.55f }, { "lofi", 0.35f }, { "room", 0.3f } } },
        { "Robot Lullaby",      { { "sound", 1 }, { "rust", 0.55f }, { "lofi", 0.45f }, { "air", 0.45f }, { "room", 0.6f }, { "tone", 0.35f } } },
        { "Broken Machine",     { { "sound", 4 }, { "rust", 0.9f }, { "creak", 0.9f }, { "lofi", 0.7f }, { "air", 0.5f } } },
        { "Night Shift",        { { "sound", 0 }, { "rust", 0.45f }, { "tone", 0.3f }, { "lofi", 0.35f }, { "air", 0.45f }, { "room", 0.55f } } },
        { "Clean Clarinet",     { { "sound", 0 }, { "rust", 0.08f }, { "creak", 0.0f }, { "lofi", 0.0f }, { "air", 0.0f }, { "room", 0.3f } } },
        { "Old Gramophone",     { { "sound", 2 }, { "rust", 0.6f }, { "lofi", 0.75f }, { "air", 0.7f }, { "room", 0.2f }, { "tone", 0.4f } } },
    };
    return list;
}

void RustCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

const String RustCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

RustCatProcessor::RustCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RustCat", createLayout())
{
    applyPreset (0);
}

bool RustCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void RustCatProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    limiter.prepare (sampleRate);
}

rust::Settings RustCatProcessor::settings() const
{
    rust::Settings s;
    s.sound = roundToInt (p ("sound")); s.tone = p ("tone"); s.rust = p ("rust"); s.creak = p ("creak");
    s.lofi = p ("lofi"); s.air = p ("air"); s.room = p ("room"); s.outDb = p ("output");
    return s;
}

void RustCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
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

void RustCatProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void RustCatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto state = ValueTree::fromXml (*xml);
        currentPreset = (int) state.getProperty ("preset", -1);
        state.removeProperty ("preset", nullptr);
        apvts.replaceState (state);
    }
}

AudioProcessorEditor* RustCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<RustCatEditor> (*this), "Rust-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<RustCatProcessor>();
}
