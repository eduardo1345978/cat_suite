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

AudioProcessorValueTreeState::ParameterLayout MeowCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "call", 1 }, "Call", meow::callNames(), 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "size", 1 }, "Size", NormalisableRange<float> (0.0f, 1.0f), 0.45f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
        { return v < 0.2f ? String ("kitten") : v < 0.45f ? String ("small cat") : v < 0.62f ? String ("house cat") : v < 0.8f ? String ("big tom") : String ("lion"); })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "drama", 1 }, "Drama", NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "breath", 1 }, "Breath", NormalisableRange<float> (0.0f, 1.0f), 0.25f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "choir", 1 }, "Cats", NormalisableRange<float> (0.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { const int n = 1 + roundToInt (v * 3.0f); return String (n) + (n == 1 ? " cat" : " cats"); })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "length", 1 }, "Length", NormalisableRange<float> (0.4f, 2.5f, 0.0f, 0.6f), 1.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + "x"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "room", 1 }, "Room", NormalisableRange<float> (0.0f, 1.0f), 0.3f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 6.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    return l;
}

const std::vector<MeowCatProcessor::Preset>& MeowCatProcessor::presets()
{
    // call: 0 Meow, 1 Mew, 2 Mrrp, 3 Yowl, 4 Purr, 5 Hiss, 6 Chirp, 7 Chatter, 8 Random
    static const std::vector<Preset> list {
        { "Hungry Cat",        {} },
        { "Kitten Choir",      { { "call", 1 }, { "size", 0.1f }, { "choir", 1.0f }, { "room", 0.5f }, { "drama", 0.6f } } },
        { "Mrrp Hello",        { { "call", 2 }, { "size", 0.4f }, { "drama", 0.7f } } },
        { "Alley Yowl",        { { "call", 3 }, { "size", 0.62f }, { "drama", 0.8f }, { "breath", 0.35f }, { "room", 0.55f } } },
        { "Purr Machine",      { { "call", 4 }, { "size", 0.5f }, { "breath", 0.5f }, { "room", 0.15f } } },
        { "Angry Hiss",        { { "call", 5 }, { "size", 0.5f }, { "room", 0.2f } } },
        { "Lion Hour",         { { "call", 0 }, { "size", 0.95f }, { "drama", 0.4f }, { "breath", 0.35f }, { "room", 0.45f }, { "length", 1.4f } } },
        { "Cat Orchestra",     { { "call", 0 }, { "size", 0.45f }, { "choir", 1.0f }, { "room", 0.7f }, { "length", 1.3f } } },
        { "Random Cats",       { { "call", 8 }, { "choir", 0.35f }, { "room", 0.4f } } },
        { "Tiny Staccato",     { { "call", 1 }, { "size", 0.05f }, { "length", 0.5f }, { "drama", 0.3f }, { "room", 0.25f } } },
        { "Opera Tom",         { { "call", 3 }, { "size", 0.72f }, { "drama", 1.0f }, { "length", 1.8f }, { "room", 0.8f } } },
        { "Bird Watcher",      { { "call", 7 }, { "size", 0.4f }, { "drama", 0.6f }, { "room", 0.2f } } },
        { "Happy Chirps",      { { "call", 6 }, { "size", 0.35f }, { "choir", 0.35f }, { "room", 0.35f } } },
        { "Robot Meow",        { { "call", 0 }, { "drama", 0.0f }, { "breath", 0.0f }, { "size", 0.5f }, { "room", 0.2f } } },
    };
    return list;
}

void MeowCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

const String MeowCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

MeowCatProcessor::MeowCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MeowCat", createLayout())
{
    applyPreset (0);
}

bool MeowCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void MeowCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    limiter.prepare (sampleRate);
}

meow::Settings MeowCatProcessor::settings() const
{
    meow::Settings s;
    s.call = roundToInt (p ("call")); s.size = p ("size"); s.drama = p ("drama"); s.breath = p ("breath");
    s.choir = p ("choir"); s.length = p ("length"); s.room = p ("room"); s.outDb = p ("output");
    return s;
}

void MeowCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    keyboard.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    buffer.clear();
    auto s = settings();
    s.bend = bendSemis; s.mod = modWheel;
    // sample-accurate: render up to each note, then start it
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = jlimit (0, buffer.getNumSamples(), meta.samplePosition);
        if (at > pos) { engine.process (buffer, pos, at - pos, s); pos = at; }
        const auto m = meta.getMessage();
        if (m.isNoteOn()) engine.noteOn (m.getNoteNumber(), m.getFloatVelocity(), s);
        else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber());
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allOff();
        else if (m.isPitchWheel()) bendSemis = ((float) m.getPitchWheelValue() - 8192.0f) / 8192.0f * 2.0f;
        else if (m.isControllerOfType (1)) modWheel = (float) m.getControllerValue() / 127.0f;
        s.bend = bendSemis; s.mod = modWheel;
    }
    if (pos < buffer.getNumSamples()) engine.process (buffer, pos, buffer.getNumSamples() - pos, s);
    if (buffer.getNumChannels() > 1) limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
    else limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (0), buffer.getNumSamples());
}

void MeowCatProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void MeowCatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto state = ValueTree::fromXml (*xml);
        currentPreset = (int) state.getProperty ("preset", -1);
        state.removeProperty ("preset", nullptr);
        apvts.replaceState (state);
    }
}

AudioProcessorEditor* MeowCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<MeowCatEditor> (*this), "Meow-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<MeowCatProcessor>();
}
