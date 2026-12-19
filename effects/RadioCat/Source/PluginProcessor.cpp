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

AudioProcessorValueTreeState::ParameterLayout RadioCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tune", 1 }, "Tune", NormalisableRange<float> (0.0f, 1.0f), 0.31f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v * 100.0f, 1); })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "band", 1 }, "Band", radio::bandNames(), 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "static", 1 }, "Static", NormalisableRange<float> (0.0f, 1.0f), 0.4f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "fading", 1 }, "Fading", NormalisableRange<float> (0.0f, 1.0f), 0.3f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "speaker", 1 }, "Speaker", NormalisableRange<float> (0.0f, 1.0f), 0.4f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 0.25f ? String ("pocket") : v < 0.55f ? String ("kitchen") : v < 0.8f ? String ("table") : String ("wooden cabinet"); })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "scan", 1 }, "Scan", radio::scanNames(), 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    return l;
}

const std::vector<RadioCatProcessor::Preset>& RadioCatProcessor::presets()
{
    // band: 0 AM, 1 FM, 2 Shortwave, 3 Police, 4 Walkie; scan: 0 off, 1..4 = 1, 2, 4, 8 bars
    static const std::vector<Preset> list {
        { "Grandma's Kitchen",  {} },
        { "Clean FM",           { { "band", 1 }, { "static", 0.15f }, { "fading", 0.0f }, { "speaker", 0.75f } } },
        { "Night Shortwave",    { { "band", 2 }, { "static", 0.6f }, { "fading", 0.7f }, { "speaker", 0.35f } } },
        { "Almost Tuned",       { { "tune", 0.335f }, { "static", 0.7f } } },
        { "Lost Between",       { { "tune", 0.43f }, { "band", 2 }, { "static", 0.8f }, { "fading", 0.5f } } },
        { "Police Scanner",     { { "band", 3 }, { "static", 0.5f }, { "speaker", 0.2f } } },
        { "Walkie Talkie",      { { "band", 4 }, { "static", 0.35f }, { "speaker", 0.1f } } },
        { "Station Surfing",    { { "scan", 3 }, { "static", 0.55f } } },
        { "Shortwave Drift",    { { "band", 2 }, { "scan", 4 }, { "static", 0.5f }, { "fading", 0.6f } } },
        { "Old Wooden Radio",   { { "speaker", 0.95f }, { "static", 0.25f }, { "fading", 0.15f } } },
        { "Half Radio",         { { "mix", 0.45f }, { "static", 0.3f } } },
    };
    return list;
}

void RadioCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

const String RadioCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

RadioCatProcessor::RadioCatProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "RadioCat", createLayout())
{
}

bool RadioCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void RadioCatProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    limiter.prepare (sampleRate);
}

void RadioCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    modWheel.process (midi);
    ScopedNoDenormals noDenormals;
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());
    radio::Settings s;
    s.tune = p ("tune"); s.band = roundToInt (p ("band")); s.staticAmt = p ("static"); s.fading = p ("fading");
    s.speaker = p ("speaker"); s.scan = roundToInt (p ("scan")); s.mix = p ("mix"); s.outDb = p ("output");
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) s.bpm = *b;
            if (auto q = pos->getPpqPosition()) s.ppq = *q;
            s.playing = pos->getIsPlaying();
        }
    engine.process (buffer, s);
    if (buffer.getNumChannels() > 1) limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
    else limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (0), buffer.getNumSamples());
}

void RadioCatProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void RadioCatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto state = ValueTree::fromXml (*xml);
        currentPreset = (int) state.getProperty ("preset", -1);
        state.removeProperty ("preset", nullptr);
        apvts.replaceState (state);
    }
}

AudioProcessorEditor* RadioCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<RadioCatEditor> (*this), "Radio-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<RadioCatProcessor>();
}
