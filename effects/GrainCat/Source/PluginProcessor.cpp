#include "ProEditor.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout GrainCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto f = [&layout] (const char* id, const char* name, float lo, float hi, float def, float skew, std::function<String (float)> txt)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, 0.0f, skew), def,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([txt] (float v, int) { return txt (v); })));
    };
    auto pct = [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto sec = [] (float v) { return v < 1.0f ? String (roundToInt (v * 1000.0f)) + " ms" : String (v, 2) + " s"; };
    f ("density",  "Density",      0.5f, 100.0f, 20.0f, 0.4f, [] (float v) { return String (v, v < 10 ? 1 : 0) + " /s"; });
    f ("size",     "Size",         0.01f, 1.0f,  0.12f, 0.4f, sec);
    f ("position", "Position",     0.0f, 7.0f,   0.3f,  0.5f, sec);
    f ("spray",    "Spray",        0.0f, 2.0f,   0.2f,  0.5f, sec);
    f ("pitch",    "Pitch",        -24.0f, 24.0f, 0.0f, 1.0f, [] (float v) { return (v > 0 ? "+" : "") + String (v, 1) + " st"; });
    f ("pspread",  "Pitch Spread", 0.0f, 24.0f,  0.0f,  0.6f, [] (float v) { return String (v, 1) + " st"; });
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "pmode", 1 }, "Pitch Mode", StringArray { "Free", "Octaves", "Octaves + Fifths" }, 0));
    f ("reverse",  "Reverse",      0.0f, 1.0f,   0.0f,  1.0f, pct);
    f ("width",    "Width",        0.0f, 1.0f,   0.7f,  1.0f, pct);
    f ("window",   "Shape",        0.0f, 1.0f,   0.3f,  1.0f, [] (float v) { return v < 0.33f ? String ("Soft") : v < 0.66f ? String ("Medium") : String ("Punchy"); });
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "freeze", 1 }, "Freeze", false));
    f ("feedback", "Feedback",     0.0f, 1.0f,   0.0f,  1.0f, pct);
    f ("tone",     "Tone",         0.0f, 1.0f,   1.0f,  1.0f, [] (float v) { const float hz = 200.0f * std::pow (90.0f, v); return hz >= 1000 ? String (hz / 1000.0f, 1) + " kHz" : String (roundToInt (hz)) + " Hz"; });
    f ("mix",      "Dry / Wet",    0.0f, 1.0f,   0.6f,  1.0f, pct);
    f ("level",    "Volume",       -24.0f, 12.0f, 0.0f, 1.0f, [] (float v) { return String (v, 1) + " dB"; });
    return layout;
}

const std::vector<GrainCatProcessor::Preset>& GrainCatProcessor::presets()
{
    static const std::vector<Preset> list {
        { "Cloud",              "CLOUD",   { } },
        { "Soft Fog",           "CLOUD",   { {"density",35},{"size",0.35f},{"position",0.8f},{"spray",0.8f},{"width",1.0f},{"window",0.0f},{"tone",0.65f},{"mix",0.8f} } },
        { "Octave Shimmer",     "PITCH",   { {"density",30},{"size",0.2f},{"position",0.4f},{"spray",0.4f},{"pspread",12},{"pmode",1},{"width",1.0f},{"feedback",0.35f},{"tone",0.85f},{"mix",0.6f} } },
        { "Fifths Choir",       "PITCH",   { {"density",40},{"size",0.25f},{"position",0.5f},{"spray",0.5f},{"pspread",12},{"pmode",2},{"width",1.0f},{"window",0.1f},{"mix",0.7f} } },
        { "Octave Down Fog",    "PITCH",   { {"density",25},{"size",0.4f},{"position",1.0f},{"spray",0.6f},{"pitch",-12},{"width",0.9f},{"window",0.0f},{"tone",0.5f},{"mix",0.7f} } },
        { "Reverse Rain",       "REVERSE", { {"density",18},{"size",0.15f},{"position",1.5f},{"spray",1.2f},{"reverse",1.0f},{"width",1.0f},{"mix",0.65f} } },
        { "Half Backwards",     "REVERSE", { {"density",22},{"size",0.3f},{"position",0.8f},{"spray",0.6f},{"reverse",0.5f},{"pspread",12},{"pmode",1},{"width",1.0f},{"mix",0.6f} } },
        { "Stutter",            "GLITCH",  { {"density",8},{"size",0.08f},{"position",0.1f},{"spray",0.0f},{"window",1.0f},{"width",0.3f},{"mix",0.8f} } },
        { "Glitch Spray",       "GLITCH",  { {"density",60},{"size",0.03f},{"position",1.0f},{"spray",2.0f},{"pspread",24},{"pmode",0},{"reverse",0.3f},{"window",0.8f},{"width",1.0f},{"mix",0.7f} } },
        { "Frozen Moment",      "FREEZE",  { {"density",30},{"size",0.4f},{"position",0.5f},{"spray",0.4f},{"window",0.0f},{"width",1.0f},{"freeze",1},{"mix",1.0f} } },
        { "Infinite Bloom",     "FREEZE",  { {"density",35},{"size",0.5f},{"position",1.0f},{"spray",0.9f},{"pspread",12},{"pmode",1},{"feedback",0.6f},{"window",0.0f},{"width",1.0f},{"tone",0.7f},{"mix",0.85f} } },
        { "Tape Smear",         "CLOUD",   { {"density",14},{"size",0.6f},{"position",0.3f},{"spray",0.2f},{"pspread",0.3f},{"width",0.5f},{"window",0.2f},{"tone",0.55f},{"mix",0.5f} } },
    };
    return list;
}

int GrainCatProcessor::getNumPrograms() { return (int) presets().size(); }
const String GrainCatProcessor::getProgramName (int i) { return isPositiveAndBelow (i, getNumPrograms()) ? String (presets()[(size_t) i].name) : String(); }

void GrainCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm)) r->setValueNotifyingHost (r->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v));
    currentPreset.store (index);
}

void GrainCatProcessor::randomise()
{
    Random rnd;
    auto set = [this] (const char* id, float v) { if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v)); };
    set ("density", 5.0f + rnd.nextFloat() * 50.0f);
    set ("size", 0.03f + rnd.nextFloat() * rnd.nextFloat() * 0.6f);
    set ("position", rnd.nextFloat() * 2.0f);
    set ("spray", rnd.nextFloat() * 1.2f);
    set ("pspread", rnd.nextFloat() < 0.5f ? 12.0f : rnd.nextFloat() * 3.0f);
    set ("pmode", (float) rnd.nextInt (3));
    set ("reverse", rnd.nextFloat() < 0.4f ? rnd.nextFloat() : 0.0f);
    set ("window", rnd.nextFloat());
    set ("feedback", rnd.nextFloat() * 0.5f);
    set ("tone", 0.5f + rnd.nextFloat() * 0.5f);
    currentPreset.store (-1);
}

GrainCatProcessor::GrainCatProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            refs[r->getParameterID().toStdString()] = apvts.getRawParameterValue (r->getParameterID());
}

bool GrainCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return (out == AudioChannelSet::stereo() || out == AudioChannelSet::mono()) && (in == out || in == AudioChannelSet::mono());
}

float GrainCatProcessor::p (const char* id) const { const auto it = refs.find (id); return it != refs.end() ? it->second->load() : 0.0f; }

void GrainCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock) { engine.prepare (sampleRate, samplesPerBlock); }

void GrainCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
    grain::Settings s;
    s.density = p ("density"); s.size = p ("size"); s.position = p ("position"); s.spray = p ("spray");
    s.pitch = p ("pitch"); s.pitchSpread = p ("pspread"); s.pitchMode = roundToInt (p ("pmode"));
    s.reverse = p ("reverse"); s.width = p ("width"); s.window = p ("window"); s.freeze = p ("freeze") > 0.5f;
    s.feedback = p ("feedback"); s.tone = p ("tone"); s.mix = p ("mix"); s.level = p ("level");
    engine.setSettings (s);
    engine.process (buffer);
}

void GrainCatProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root ("GRAINCAT");
    root.setProperty ("preset", currentPreset.load(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (midiLearn.toValueTree(), nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void GrainCatProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        const auto root = ValueTree::fromXml (*xml);
        if (! root.hasType ("GRAINCAT")) return;
        currentPreset.store ((int) root.getProperty ("preset", -1));
        const auto params = root.getChildWithName (apvts.state.getType());
        if (params.isValid()) apvts.replaceState (params);
        if (root.getNumChildren() > 1) midiLearn.fromValueTree (root.getChild (1));
    }
}

AudioProcessorEditor* GrainCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<GrainCatEditor> (*this), "Grain-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<GrainCatProcessor>();
}
