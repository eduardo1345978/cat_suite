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

AudioProcessorValueTreeState::ParameterLayout SauceCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "sauce", 1 }, "Sauce", NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent()));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "recipe", 1 }, "Recipe", sauce::recipeNames(), 0));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent()));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "autogain", 1 }, "Auto Gain", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f), 0.0f, decibels()));
    return l;
}

const std::vector<SauceCatProcessor::Preset>& SauceCatProcessor::presets()
{
    using namespace sauce;
    static const std::vector<Preset> list {
        { "Just a Pinch",        { { "sauce", 0.25f }, { "recipe", Secret } } },
        { "House Special",       { { "sauce", 0.55f }, { "recipe", Secret } } },
        { "Double Sauce",        { { "sauce", 0.9f },  { "recipe", Secret } } },
        { "Buttery Vocal",       { { "sauce", 0.55f }, { "recipe", Butter } } },
        { "Warm Mix Bus",        { { "sauce", 0.35f }, { "recipe", Butter } } },
        { "Honey Air",           { { "sauce", 0.6f },  { "recipe", Honey } } },
        { "Wide Pad Glaze",      { { "sauce", 0.8f },  { "recipe", Honey } } },
        { "Chili Drums",         { { "sauce", 0.65f }, { "recipe", Chili } } },
        { "Lead That Cuts",      { { "sauce", 0.5f },  { "recipe", Chili } } },
        { "Umami 808",           { { "sauce", 0.7f },  { "recipe", Umami } } },
        { "Thick Synth",         { { "sauce", 0.5f },  { "recipe", Umami } } },
        { "Truffle Tape",        { { "sauce", 0.6f },  { "recipe", Truffle } } },
        { "Lo-Fi Beat Bus",      { { "sauce", 0.9f },  { "recipe", Truffle }, { "mix", 0.8f } } },
        { "Parallel Chili",      { { "sauce", 1.0f },  { "recipe", Chili }, { "mix", 0.4f } } },
    };
    return list;
}

void SauceCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

const String SauceCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

SauceCatProcessor::SauceCatProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SauceCat", createLayout())
{
}

bool SauceCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void SauceCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.latencySamples());
    limiter.prepare (sampleRate);
}

void SauceCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    modWheel.process (midi);
    ScopedNoDenormals noDenormals;
    for (int ch = getTotalNumInputChannels(); ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());

    sauce::Settings s;
    s.sauce = p ("sauce");
    s.recipe = roundToInt (p ("recipe"));
    s.mix = p ("mix");
    s.autoGain = p ("autogain") > 0.5f;
    s.outDb = p ("output");
    engine.process (buffer, s);
    if (buffer.getNumChannels() > 1) limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
    else limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (0), buffer.getNumSamples());
}

void SauceCatProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void SauceCatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto state = ValueTree::fromXml (*xml);
        currentPreset = (int) state.getProperty ("preset", -1);
        state.removeProperty ("preset", nullptr);
        apvts.replaceState (state);
    }
}

AudioProcessorEditor* SauceCatProcessor::createEditor()
{
    auto* e = new cat::ScaledEditor (*this, std::make_unique<SauceCatEditor> (*this), "Sauce-Cat");
    e->setMinimal();   // nothing but the knob
    return e;
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<SauceCatProcessor>();
}
