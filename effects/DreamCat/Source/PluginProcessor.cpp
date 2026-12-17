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
AudioParameterFloatAttributes decibels()
{
    return AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; });
}
}

juce::StringArray grainNames() { return { "40 ms", "80 ms", "120 ms", "180 ms", "250 ms", "400 ms", "700 ms" }; }
float grainMs (int i) { static const float g[] { 40, 80, 120, 180, 250, 400, 700 }; return g[jlimit (0, 6, i)]; }
juce::StringArray memoryNames() { return { "2 s", "4 s", "8 s", "16 s", "30 s" }; }
float memorySec (int i) { static const float m[] { 2, 4, 8, 16, 30 }; return m[jlimit (0, 4, i)]; }

AudioProcessorValueTreeState::ParameterLayout DreamCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [&l] (const char* id, const char* name, float def)
    { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, percent())); };
    pct ("dream", "Dream", 0.5f);
    pct ("weird", "Weird", 0.3f);
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "grain", 1 }, "Grain", grainNames(), 3));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "memory", 1 }, "Memory", memoryNames(), 2));
    pct ("drift", "Drift", 0.2f);
    pct ("haze", "Haze", 0.35f);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "freeze", 1 }, "Freeze", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "sleep", 1 }, "Sleep", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f), 0.0f, decibels()));
    return l;
}

const std::vector<DreamCatProcessor::Preset>& DreamCatProcessor::presets()
{
    static const std::vector<Preset> list {
        { "Light Sleep",        { { "dream", 0.35f }, { "weird", 0.2f } } },
        { "Deep Dream",         { { "dream", 0.8f },  { "weird", 0.35f }, { "haze", 0.6f }, { "memory", 3 } } },
        { "Remix Myself",       { { "dream", 0.6f },  { "weird", 0.25f }, { "grain", 2 }, { "haze", 0.1f }, { "drift", 0.0f } } },
        { "Fever Dream",        { { "dream", 0.7f },  { "weird", 0.9f },  { "grain", 1 }, { "haze", 0.3f } } },
        { "Stutter Memory",     { { "dream", 0.5f },  { "weird", 0.6f },  { "grain", 0 }, { "haze", 0.0f }, { "drift", 0.0f } } },
        { "Slow Clouds",        { { "dream", 0.7f },  { "weird", 0.3f },  { "grain", 6 }, { "haze", 0.85f }, { "drift", 0.5f }, { "memory", 4 } } },
        { "Nap Between Notes",  { { "dream", 0.0f },  { "weird", 0.3f },  { "haze", 0.5f } } },
        { "Tape Memory",        { { "dream", 0.55f }, { "weird", 0.15f }, { "grain", 4 }, { "drift", 0.8f }, { "haze", 0.25f } } },
        { "Frozen Moment",      { { "dream", 1.0f },  { "weird", 0.4f },  { "freeze", 1 }, { "memory", 1 }, { "haze", 0.5f } } },
        { "Nightmare",          { { "dream", 0.75f }, { "weird", 1.0f },  { "grain", 0 }, { "drift", 1.0f }, { "haze", 0.4f } } },
    };
    return list;
}

void DreamCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

const String DreamCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

DreamCatProcessor::DreamCatProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "DreamCat", createLayout())
{
}

bool DreamCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void DreamCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    limiter.prepare (sampleRate);
}

void DreamCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    modWheel.process (midi);
    ScopedNoDenormals noDenormals;
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());

    dream::Settings s;
    s.dream = p ("dream");
    s.weird = p ("weird");
    s.grainMs = grainMs (roundToInt (p ("grain")));
    s.memorySec = memorySec (roundToInt (p ("memory")));
    s.drift = p ("drift");
    s.haze = p ("haze");
    s.freeze = p ("freeze") > 0.5f;
    s.sleep = p ("sleep") > 0.5f;
    engine.process (buffer, s);
    buffer.applyGain (Decibels::decibelsToGain (p ("output")));
    if (buffer.getNumChannels() > 1) limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
    else limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (0), buffer.getNumSamples());
}

void DreamCatProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void DreamCatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto state = ValueTree::fromXml (*xml);
        currentPreset = (int) state.getProperty ("preset", -1);
        state.removeProperty ("preset", nullptr);
        apvts.replaceState (state);
    }
}

AudioProcessorEditor* DreamCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<DreamCatEditor> (*this), "Dream-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<DreamCatProcessor>();
}
