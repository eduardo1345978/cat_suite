#include "ProEditor.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

using namespace juce;

namespace
{
const char* vid[pulse::numVoices] { "kick", "bass", "snare", "metal" };
AudioParameterFloatAttributes percent()
{
    return AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; });
}
String id2 (const char* a, int i, int j) { return String (a) + String (i) + String (j); }   // trig01 = kick fires bass
}

AudioProcessorValueTreeState::ParameterLayout PulseCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    for (int v = 0; v < pulse::numVoices; ++v)
    {
        const String n = pulse::voiceNames()[v], p = vid[v];
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "_pitch", 1 }, n + " Pitch", NormalisableRange<float> (0, 1), 0.4f, percent()));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "_decay", 1 }, n + " Decay", NormalisableRange<float> (0, 1), 0.45f, percent()));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "_tone", 1 }, n + " Tone", NormalisableRange<float> (0, 1), 0.4f, percent()));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "_level", 1 }, n + " Level", NormalisableRange<float> (0, 1), 0.8f, percent()));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "_chance", 1 }, n + " Chance", NormalisableRange<float> (0, 1), 0.8f, percent()));
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { p + "_rate", 1 }, n + " Clock", pulse::rateNames(), 0));
    }
    for (int i = 0; i < pulse::numVoices; ++i)
        for (int j = 0; j < pulse::numVoices; ++j)
        {
            const String a = pulse::voiceNames()[i], b = pulse::voiceNames()[j];
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { id2 ("trig", i, j), 1 }, a + " fires " + b, NormalisableRange<float> (0, 1), 0.0f, percent()));
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { id2 ("mod", i, j), 1 }, a + " bends " + b, NormalisableRange<float> (-1, 1), 0.0f,
                AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.005f ? "+" : "") + String (roundToInt (v * 100.0f)) + "%"; })));
        }
    for (auto [id, name, def] : { std::tuple { "life", "Life", 0.3f }, { "drive", "Drive", 0.25f }, { "space", "Space", 0.25f }, { "feedback", "Feedback", 0.45f } })
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0, 1), def, percent()));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "run", 1 }, "Run", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tempo", 1 }, "Tempo (own clock)", NormalisableRange<float> (50, 200), 110.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " BPM"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 6.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    return l;
}

const std::vector<PulseCatProcessor::Preset>& PulseCatProcessor::presets()
{
    // rates: 0 off 1 1/4 2 1/8 3 1/16 4 1/8T 5 3/16 6 5/16;  trigIJ = voice I fires voice J (0 kick 1 bass 2 snare 3 metal)
    static const std::vector<Preset> list {
        { "First Breath", { { "kick_rate", 1 }, { "kick_chance", 1.0f }, { "bass_rate", 6 }, { "bass_chance", 0.7f }, { "snare_rate", 2 }, { "snare_chance", 0.25f },
                            { "metal_rate", 3 }, { "metal_chance", 0.6f }, { "trig03", 0.3f }, { "trig22", 0.2f }, { "trig10", 0.15f }, { "trig32", 0.08f },
                            { "mod01", -0.3f }, { "mod23", 0.4f }, { "metal_level", 0.55f } } },
        { "Heartbeat",    { { "kick_rate", 1 }, { "kick_chance", 1.0f }, { "trig00", 0.85f }, { "kick_decay", 0.6f }, { "kick_pitch", 0.25f },
                            { "metal_rate", 2 }, { "metal_chance", 0.3f }, { "metal_level", 0.35f }, { "life", 0.5f }, { "space", 0.15f } } },
        { "Ant Colony",   { { "metal_rate", 3 }, { "metal_chance", 0.75f }, { "metal_decay", 0.15f }, { "snare_rate", 5 }, { "snare_chance", 0.5f }, { "snare_decay", 0.2f },
                            { "trig33", 0.35f }, { "trig32", 0.2f }, { "trig23", 0.3f }, { "kick_rate", 6 }, { "kick_chance", 0.6f }, { "kick_decay", 0.25f }, { "life", 0.55f } } },
        { "Machine Fever",{ { "kick_rate", 2 }, { "kick_chance", 0.7f }, { "bass_rate", 3 }, { "bass_chance", 0.45f }, { "bass_tone", 0.8f }, { "snare_rate", 4 }, { "snare_chance", 0.35f },
                            { "metal_rate", 3 }, { "metal_chance", 0.85f }, { "drive", 0.75f }, { "mod10", 0.6f }, { "mod30", -0.5f }, { "trig12", 0.4f }, { "feedback", 0.7f } } },
        { "Rain on Tin",  { { "metal_rate", 3 }, { "metal_chance", 0.4f }, { "metal_pitch", 0.7f }, { "metal_decay", 0.3f }, { "snare_rate", 3 }, { "snare_chance", 0.2f },
                            { "snare_decay", 0.1f }, { "snare_tone", 0.9f }, { "trig33", 0.5f }, { "life", 0.8f }, { "space", 0.5f } } },
        { "Chain Reaction",{ { "kick_rate", 1 }, { "kick_chance", 0.9f }, { "trig01", 0.7f }, { "trig12", 0.6f }, { "trig23", 0.6f }, { "trig30", 0.3f },
                             { "mod01", 0.4f }, { "mod12", 0.4f }, { "mod23", 0.4f }, { "space", 0.3f } } },
        { "Slow Lungs",   { { "kick_rate", 1 }, { "kick_chance", 0.6f }, { "kick_decay", 0.85f }, { "bass_rate", 6 }, { "bass_chance", 0.8f }, { "bass_decay", 0.9f },
                            { "bass_tone", 0.3f }, { "mod01", -0.6f }, { "mod10", 0.3f }, { "space", 0.55f }, { "feedback", 0.65f }, { "life", 0.6f } } },
        { "Insect Choir", { { "metal_rate", 4 }, { "metal_chance", 0.7f }, { "metal_pitch", 0.9f }, { "snare_rate", 6 }, { "snare_chance", 0.6f }, { "snare_pitch", 0.85f },
                            { "snare_tone", 1.0f }, { "mod32", 0.8f }, { "mod23", -0.7f }, { "trig33", 0.3f }, { "life", 0.7f }, { "space", 0.45f } } },
    };
    return list;
}

void PulseCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output" && rp->getParameterID() != "run" && rp->getParameterID() != "tempo") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

const String PulseCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

PulseCatProcessor::PulseCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PulseCat", createLayout())
{
    applyPreset (0);
}

bool PulseCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void PulseCatProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    limiter.prepare (sampleRate);
}

pulse::Settings PulseCatProcessor::settings() const
{
    pulse::Settings s;
    for (int v = 0; v < pulse::numVoices; ++v)
    {
        const String pre = vid[v];
        auto& vs = s.v[(size_t) v];
        vs.pitch = p ((pre + "_pitch").toRawUTF8()); vs.decay = p ((pre + "_decay").toRawUTF8()); vs.tone = p ((pre + "_tone").toRawUTF8());
        vs.level = p ((pre + "_level").toRawUTF8()); vs.chance = p ((pre + "_chance").toRawUTF8()); vs.rate = roundToInt (p ((pre + "_rate").toRawUTF8()));
    }
    for (int i = 0; i < pulse::numVoices; ++i)
        for (int j = 0; j < pulse::numVoices; ++j)
        {
            s.trig[i][j] = p (id2 ("trig", i, j).toRawUTF8());
            s.mod[i][j] = p (id2 ("mod", i, j).toRawUTF8());
        }
    s.life = p ("life"); s.drive = p ("drive"); s.space = p ("space"); s.feedback = p ("feedback");
    s.run = p ("run") > 0.5f; s.outDb = p ("output"); s.bpm = p ("tempo");
    return s;
}

void PulseCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    keyboard.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    buffer.clear();
    auto s = settings();
    // the clock: the song's when the DAW plays, otherwise our own when RUN is on
    double ppq = freePpq;
    bool hostPlaying = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (pos->getIsPlaying()) { hostPlaying = true; if (auto q = pos->getPpqPosition()) ppq = *q; if (auto b = pos->getBpm()) s.bpm = *b; }
        }
    const bool clocked = hostPlaying || s.run;
    const double ppqPerSample = s.bpm / 60.0 / getSampleRate();
    if (! hostPlaying) { if (s.run) ppq = freePpq; freePpq += ppqPerSample * buffer.getNumSamples(); }
    if (! clocked) freePpq = 0.0;
    // hand-played notes: C1 kick, D1 bass, E1 snare, F#1 metal (and the octave around them)
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = jlimit (0, buffer.getNumSamples(), meta.samplePosition);
        if (at > pos) { engine.process (buffer, pos, at - pos, s, ppq + ppqPerSample * pos, ppqPerSample, clocked); pos = at; }
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            const int k = ((m.getNoteNumber() % 12) + 12) % 12;
            const int v = k <= 1 ? 0 : k <= 3 ? 1 : k <= 5 ? 2 : 3;
            engine.hit (v, m.getFloatVelocity());
        }
    }
    if (pos < buffer.getNumSamples()) engine.process (buffer, pos, buffer.getNumSamples() - pos, s, ppq + ppqPerSample * pos, ppqPerSample, clocked);
    if (buffer.getNumChannels() > 1) limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
    else limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (0), buffer.getNumSamples());
}

void PulseCatProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void PulseCatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto state = ValueTree::fromXml (*xml);
        currentPreset = (int) state.getProperty ("preset", -1);
        state.removeProperty ("preset", nullptr);
        apvts.replaceState (state);
    }
}

AudioProcessorEditor* PulseCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<PulseCatEditor> (*this), "Pulse-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<PulseCatProcessor>();
}
