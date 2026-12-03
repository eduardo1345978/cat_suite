#include "ProEditor.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

using namespace juce;

namespace
{
    struct P { const char* id; const char* name; float lo, hi, def, skew; const char* unit; };
    const std::vector<P>& paramList()
    {
        static const std::vector<P> list {
            { "shape",    "Crystal",       0.0f, 4.0f,  2.0f,  1.0f, "" },
            { "facets",   "Facets",        4.0f, 48.0f, 32.0f, 1.0f, "" },
            { "refract",  "Refract",       0.0f, 1.0f,  0.1f,  1.0f, "%" },
            { "clarity",  "Clarity",       0.0f, 1.0f,  0.55f, 1.0f, "%" },
            { "spin",     "Spin",          0.0f, 4.0f,  0.25f, 0.4f, "Hz" },
            { "depth",    "Light",         0.0f, 1.0f,  0.4f,  1.0f, "%" },
            { "angle",    "Angle",         0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "sparkle",  "Sparkle",       0.0f, 1.0f,  0.2f,  1.0f, "%" },
            { "glow",     "Glow",          0.0f, 1.0f,  0.4f,  1.0f, "%" },
            { "bloom",    "Bloom",         0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "damp",     "Damp",          0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "attack",   "Attack",        0.001f, 6.0f, 0.02f, 0.3f, "s" },
            { "decay",    "Decay",         0.01f, 8.0f, 1.2f,  0.3f, "s" },
            { "sustain",  "Sustain",       0.0f, 1.0f,  0.7f,  1.0f, "%" },
            { "release",  "Release",       0.01f, 10.0f, 1.2f, 0.3f, "s" },
            { "body",     "Body",          0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "air",      "Air",           0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "cutoff",   "Cutoff",        40.0f, 18000.0f, 18000.0f, 0.25f, "Hzf" },
            { "reso",     "Resonance",     0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "fenv",     "Filter Env",    0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "fdecay",   "Filter Decay",  0.01f, 4.0f, 0.6f,  0.4f, "s" },
            { "unison",   "Unison",        0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "drive",    "Drive",         0.0f, 1.0f,  0.15f, 1.0f, "%" },
            { "velbright","Vel > Bright",  0.0f, 1.0f,  0.5f,  1.0f, "%" },
            { "space",    "Space",         0.0f, 1.0f,  0.35f, 1.0f, "%" },
            { "echo",     "Echo",          0.0f, 1.0f,  0.15f, 1.0f, "%" },
            { "echotime", "Echo Time",     0.05f, 1.5f, 0.375f, 0.6f, "s" },
            { "bend",     "Bend Range",    0.0f, 24.0f, 2.0f,  1.0f, "st" },
            { "level",    "Volume",        -30.0f, 6.0f, 0.0f, 1.0f, "dB" },
        };
        return list;
    }
}

AudioProcessorValueTreeState::ParameterLayout PrismCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (auto& p : paramList())
    {
        const String unit (p.unit);
        auto toText = [unit] (float v, int)
        {
            if (unit == "%")  return String (roundToInt (v * 100.0f)) + " %";
            if (unit == "s")  return v < 1.0f ? String (roundToInt (v * 1000.0f)) + " ms" : String (v, 2) + " s";
            if (unit == "Hz") return String (v, 2) + " Hz";
            if (unit == "Hzf") return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz";
            if (unit == "dB") return String (v, 1) + " dB";
            if (unit == "st") return String (roundToInt (v)) + " st";
            return String (v, 2);
        };
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p.id, 1 }, p.name,
                                                           NormalisableRange<float> (p.lo, p.hi, 0.0f, p.skew), p.def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (toText)));
    }
    return layout;
}

//==============================================================================
// Factory presets: { id, value } on top of the defaults.
const std::vector<PrismCatProcessor::Preset>& PrismCatProcessor::presets()
{
    static const std::vector<Preset> list {
        { "First Light",      "PAD",   {{"unison",0.4f},{"cutoff",6000},{"fenv",0.3f} } },
        { "Glass Cathedral",  "PAD",   { {"shape",3.2f},{"facets",40},{"refract",0.25f},{"spin",0.12f},{"depth",0.55f},{"glow",0.7f},{"bloom",0.6f},{"attack",1.2f},{"release",4.0f},{"space",0.75f},{"echo",0.2f},{"unison",0.6f},{"cutoff",7000} } },
        { "Frozen Choir",     "PAD",   { {"shape",3.0f},{"facets",28},{"clarity",0.45f},{"spin",0.08f},{"depth",0.35f},{"sparkle",0.35f},{"glow",0.8f},{"bloom",0.5f},{"attack",0.9f},{"sustain",0.85f},{"release",3.0f},{"space",0.6f},{"unison",0.7f},{"cutoff",4500},{"reso",0.2f} } },
        { "Aurora",           "PAD",   { {"shape",2.4f},{"facets",48},{"refract",0.12f},{"clarity",0.6f},{"spin",0.35f},{"depth",0.75f},{"sparkle",0.3f},{"glow",0.9f},{"bloom",0.8f},{"attack",1.6f},{"release",5.0f},{"space",0.7f},{"echo",0.25f},{"unison",0.8f},{"cutoff",5000},{"fenv",0.4f},{"fdecay",2.5f} } },
        { "Deep Quartz",      "PAD",   { {"shape",0.6f},{"facets",24},{"clarity",0.35f},{"spin",0.06f},{"depth",0.5f},{"glow",0.6f},{"attack",1.0f},{"release",3.5f},{"space",0.55f},{"level",1.5f},{"unison",0.5f},{"cutoff",1800},{"reso",0.3f},{"drive",0.3f} } },
        { "Nebula Glass",     "PAD",   { {"shape",3.6f},{"facets",44},{"refract",0.45f},{"spin",0.2f},{"depth",0.6f},{"sparkle",0.55f},{"glow",1.0f},{"bloom",0.7f},{"attack",2.0f},{"release",6.0f},{"space",0.85f},{"echo",0.3f},{"echotime",0.6f},{"unison",0.9f} } },
        { "Diamond Bell",     "BELL",  { {"shape",4.0f},{"facets",32},{"refract",0.55f},{"clarity",0.7f},{"spin",0.0f},{"depth",0.0f},{"glow",0.4f},{"damp",0.7f},{"attack",0.001f},{"decay",2.5f},{"sustain",0.0f},{"release",2.5f},{"space",0.45f},{"echo",0.2f},{"unison",0.15f},{"drive",0.1f} } },
        { "Crystal Mallet",   "BELL",  { {"shape",1.2f},{"facets",20},{"refract",0.35f},{"clarity",0.6f},{"depth",0.1f},{"damp",0.85f},{"attack",0.001f},{"decay",0.9f},{"sustain",0.0f},{"release",0.9f},{"space",0.3f},{"cutoff",2500},{"fenv",0.7f},{"fdecay",0.3f} } },
        { "Ice Kalimba",      "BELL",  { {"shape",0.3f},{"facets",14},{"refract",0.7f},{"clarity",0.65f},{"depth",0.0f},{"damp",0.9f},{"attack",0.001f},{"decay",0.6f},{"sustain",0.0f},{"release",0.6f},{"space",0.35f},{"echo",0.3f},{"echotime",0.25f},{"cutoff",3000},{"fenv",0.6f},{"fdecay",0.2f} } },
        { "Temple Gong",      "BELL",  { {"shape",4.0f},{"facets",48},{"refract",0.9f},{"clarity",0.45f},{"spin",0.05f},{"depth",0.3f},{"glow",0.6f},{"damp",0.4f},{"attack",0.001f},{"decay",6.0f},{"sustain",0.0f},{"release",6.0f},{"space",0.6f},{"level",-1.0f},{"unison",0.3f},{"drive",0.25f} } },
        { "Music Box",        "BELL",  { {"shape",1.0f},{"facets",10},{"refract",0.6f},{"clarity",0.8f},{"depth",0.0f},{"damp",0.8f},{"attack",0.001f},{"decay",1.4f},{"sustain",0.0f},{"release",1.4f},{"space",0.4f},{"echo",0.2f},{"unison",0.1f} } },
        { "Prism Keys",       "KEYS",  { {"shape",1.6f},{"facets",24},{"refract",0.08f},{"clarity",0.5f},{"spin",0.3f},{"depth",0.2f},{"damp",0.6f},{"attack",0.003f},{"decay",1.8f},{"sustain",0.35f},{"release",0.6f},{"space",0.3f},{"cutoff",1500},{"fenv",0.6f},{"fdecay",0.8f},{"unison",0.3f},{"drive",0.25f} } },
        { "Glass Organ",      "KEYS",  { {"shape",1.0f},{"facets",16},{"clarity",0.55f},{"spin",0.9f},{"depth",0.35f},{"glow",0.5f},{"attack",0.01f},{"sustain",1.0f},{"release",0.25f},{"space",0.35f},{"unison",0.4f},{"drive",0.2f} } },
        { "Sun Piano",        "KEYS",  { {"shape",2.0f},{"facets",36},{"refract",0.15f},{"clarity",0.6f},{"depth",0.1f},{"damp",0.75f},{"attack",0.002f},{"decay",3.0f},{"sustain",0.0f},{"release",1.0f},{"velbright",0.9f},{"space",0.3f},{"cutoff",2200},{"fenv",0.55f},{"fdecay",1.2f},{"unison",0.2f},{"drive",0.2f} } },
        { "Sapphire Lead",    "LEAD",  { {"shape",2.2f},{"facets",40},{"clarity",0.7f},{"spin",1.5f},{"depth",0.3f},{"glow",0.3f},{"attack",0.01f},{"sustain",0.9f},{"release",0.3f},{"space",0.25f},{"echo",0.3f},{"echotime",0.33f},{"cutoff",2500},{"reso",0.45f},{"fenv",0.5f},{"fdecay",0.5f},{"unison",0.5f},{"drive",0.5f} } },
        { "Laser Flute",      "LEAD",  { {"shape",0.2f},{"facets",8},{"clarity",0.55f},{"spin",4.0f},{"depth",0.15f},{"sparkle",0.2f},{"attack",0.06f},{"sustain",0.9f},{"release",0.4f},{"space",0.4f},{"echo",0.25f},{"unison",0.2f} } },
        { "Hollow Gem",       "LEAD",  { {"shape",1.0f},{"facets",30},{"clarity",0.6f},{"spin",2.2f},{"depth",0.5f},{"attack",0.005f},{"sustain",0.8f},{"release",0.3f},{"space",0.2f},{"echo",0.2f},{"cutoff",1800},{"reso",0.5f},{"fenv",0.6f},{"fdecay",0.4f},{"drive",0.4f},{"unison",0.4f} } },
        { "Starlight Arp",    "PLUCK", { {"shape",2.6f},{"facets",28},{"refract",0.2f},{"clarity",0.7f},{"spin",0.5f},{"depth",0.3f},{"damp",0.8f},{"attack",0.001f},{"decay",0.45f},{"sustain",0.0f},{"release",0.45f},{"space",0.45f},{"echo",0.35f},{"echotime",0.375f},{"cutoff",1200},{"reso",0.5f},{"fenv",0.8f},{"fdecay",0.25f},{"unison",0.5f},{"drive",0.3f} } },
        { "Shard Pluck",      "PLUCK", { {"shape",4.0f},{"facets",24},{"refract",0.4f},{"clarity",0.75f},{"depth",0.0f},{"damp",0.95f},{"attack",0.001f},{"decay",0.25f},{"sustain",0.0f},{"release",0.3f},{"space",0.3f},{"echo",0.25f},{"echotime",0.25f},{"cutoff",2000},{"reso",0.35f},{"fenv",0.8f},{"fdecay",0.15f},{"drive",0.3f} } },
        { "Crystal Bass",     "BASS",  { {"shape",1.8f},{"facets",24},{"clarity",0.35f},{"spin",0.2f},{"depth",0.2f},{"glow",0.1f},{"damp",0.5f},{"attack",0.002f},{"decay",0.8f},{"sustain",0.6f},{"release",0.2f},{"space",0.05f},{"echo",0.0f},{"level",5.0f},{"cutoff",400},{"reso",0.55f},{"fenv",0.7f},{"fdecay",0.3f},{"unison",0.3f},{"drive",0.6f},{"body",0.7f} } },
        { "Obsidian Sub",     "BASS",  { {"shape",0.0f},{"facets",8},{"clarity",0.3f},{"depth",0.0f},{"glow",0.0f},{"attack",0.004f},{"sustain",0.9f},{"release",0.15f},{"space",0.0f},{"echo",0.0f},{"level",6.0f},{"cutoff",300},{"drive",0.45f},{"body",0.9f},{"unison",0.0f} } },
        { "Spinning Light",   "FX",    { {"shape",3.0f},{"facets",48},{"refract",0.3f},{"spin",3.0f},{"depth",1.0f},{"sparkle",0.6f},{"glow",0.9f},{"attack",0.3f},{"release",3.0f},{"space",0.7f},{"echo",0.4f},{"unison",0.8f} } },
        { "Shattered",        "FX",    { {"shape",4.0f},{"facets",48},{"refract",1.0f},{"clarity",0.8f},{"spin",0.0f},{"sparkle",1.0f},{"glow",1.0f},{"damp",0.6f},{"attack",0.001f},{"decay",4.0f},{"sustain",0.0f},{"release",4.0f},{"space",0.8f},{"echo",0.35f},{"echotime",0.18f},{"drive",0.3f} } },
        { "Galaxy Drone",     "FX",    { {"shape",3.4f},{"facets",48},{"refract",0.6f},{"clarity",0.4f},{"spin",0.03f},{"depth",0.9f},{"sparkle",0.5f},{"glow",1.0f},{"bloom",1.0f},{"attack",2.0f},{"sustain",1.0f},{"release",8.0f},{"space",0.95f},{"echo",0.3f},{"echotime",1.2f},{"unison",1.0f},{"cutoff",3000},{"reso",0.3f},{"fenv",0.3f},{"fdecay",4.0f} } },
        { "Supercrystal",     "LEAD",  { {"shape",2.0f},{"facets",48},{"clarity",0.65f},{"unison",1.0f},{"drive",0.5f},{"cutoff",6000},{"fenv",0.3f},{"fdecay",0.4f},{"glow",0.6f},{"attack",0.005f},{"sustain",0.85f},{"release",0.35f},{"space",0.3f},{"echo",0.25f} } },
        { "Acid Prism",       "BASS",  { {"shape",1.8f},{"facets",40},{"cutoff",300},{"reso",0.85f},{"fenv",0.9f},{"fdecay",0.2f},{"drive",0.75f},{"unison",0.15f},{"body",0.5f},{"attack",0.002f},{"decay",0.4f},{"sustain",0.5f},{"release",0.15f},{"space",0.05f},{"echo",0.1f},{"level",2.0f} } },
        { "Hyper Pad",        "PAD",   { {"shape",2.3f},{"facets",48},{"unison",1.0f},{"glow",1.0f},{"cutoff",3500},{"fenv",0.3f},{"fdecay",3.0f},{"drive",0.25f},{"spin",0.2f},{"depth",0.4f},{"attack",0.8f},{"sustain",0.9f},{"release",3.0f},{"space",0.7f},{"echo",0.2f} } },
    };
    return list;
}

int PrismCatProcessor::getNumPrograms() { return (int) presets().size(); }
const String PrismCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, getNumPrograms()) ? String (presets()[(size_t) i].name) : String();
}

void PrismCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            r->setValueNotifyingHost (r->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* r = apvts.getParameter (id))
            r->setValueNotifyingHost (r->convertTo0to1 (v));
    currentPreset.store (index);
}

void PrismCatProcessor::randomise()
{
    Random rnd;
    auto set = [this] (const char* id, float v) { if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v)); };
    const int kind = rnd.nextInt (3);        // 0 pad, 1 bell, 2 keys
    set ("shape",   rnd.nextFloat() * 4.0f);
    set ("facets",  (float) (12 + rnd.nextInt (37)));
    set ("refract", kind == 1 ? 0.2f + rnd.nextFloat() * 0.7f : rnd.nextFloat() * 0.35f);
    set ("clarity", 0.35f + rnd.nextFloat() * 0.4f);
    set ("spin",    rnd.nextFloat() * rnd.nextFloat() * 2.0f);
    set ("depth",   rnd.nextFloat() * 0.8f);
    set ("sparkle", rnd.nextFloat() * 0.6f);
    set ("glow",    0.2f + rnd.nextFloat() * 0.8f);
    set ("bloom",   rnd.nextFloat() * (kind == 0 ? 1.0f : 0.3f));
    set ("damp",    kind == 0 ? rnd.nextFloat() * 0.4f : 0.5f + rnd.nextFloat() * 0.45f);
    set ("attack",  kind == 0 ? 0.3f + rnd.nextFloat() * 2.0f : 0.001f + rnd.nextFloat() * 0.01f);
    set ("decay",   kind == 0 ? 1.5f : 0.4f + rnd.nextFloat() * 3.0f);
    set ("sustain", kind == 0 ? 0.8f : kind == 1 ? 0.0f : 0.3f);
    set ("release", kind == 0 ? 2.0f + rnd.nextFloat() * 4.0f : 0.4f + rnd.nextFloat() * 2.0f);
    set ("space",   0.2f + rnd.nextFloat() * 0.6f);
    set ("echo",    rnd.nextFloat() * 0.4f);
    currentPreset.store (-1);
}

//==============================================================================
PrismCatProcessor::PrismCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            refs[r->getParameterID().toStdString()] = apvts.getRawParameterValue (r->getParameterID());
}

bool PrismCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.getMainInputChannelSet().isDisabled()) return false;
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::stereo() || out == AudioChannelSet::mono();
}

void PrismCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    limiter.prepare (sampleRate);
    engine.prepare (sampleRate, samplesPerBlock);
}

float PrismCatProcessor::p (const char* id) const
{
    const auto it = refs.find (id);
    return it != refs.end() ? it->second->load() : 0.0f;
}

void PrismCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    mergeComputerKeyboard (midi, buffer.getNumSamples());
    midiLearn.processMidi (midi);

    prism::Settings s;
    s.shape = p ("shape");   s.facets = p ("facets");   s.refract = p ("refract");  s.clarity = p ("clarity");
    s.spin = p ("spin");     s.depth = p ("depth");     s.angle = p ("angle");      s.sparkle = p ("sparkle");
    s.glow = p ("glow");     s.bloom = p ("bloom");     s.damp = p ("damp");
    s.attack = p ("attack"); s.decay = p ("decay");     s.sustain = p ("sustain");  s.release = p ("release");
    s.velBright = p ("velbright"); s.bendRange = p ("bend"); s.level = p ("level");
    s.space = p ("space");   s.echo = p ("echo");       s.echoTime = p ("echotime");
    s.body = p ("body");     s.air = p ("air");
    s.cutoff = p ("cutoff"); s.reso = p ("reso");   s.fenv = p ("fenv");  s.fdecay = p ("fdecay");
    s.unison = p ("unison"); s.drive = p ("drive");
    engine.setSettings (s);

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());
    engine.process (buffer, midi);
    if (buffer.getNumChannels() >= 2)
        limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
}

//==============================================================================
void PrismCatProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root ("PRISMCAT");
    root.setProperty ("preset", currentPreset.load(), nullptr);
    root.setProperty ("look", look.load(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (midiLearn.toValueTree(), nullptr);
    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, destData);
}

void PrismCatProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        const auto root = ValueTree::fromXml (*xml);
        if (! root.hasType ("PRISMCAT")) return;
        currentPreset.store ((int) root.getProperty ("preset", -1));
        look.store ((int) root.getProperty ("look", 0));
        const auto params = root.getChildWithName (apvts.state.getType());
        if (params.isValid()) apvts.replaceState (params);
        if (root.getNumChildren() > 1) midiLearn.fromValueTree (root.getChild (1));
    }
}

AudioProcessorEditor* PrismCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<PrismCatEditor> (*this), "Prism-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<PrismCatProcessor>();
}
