#include "ProEditor.h"
#include "PluginProcessor.h"
#include "BendRange.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

using namespace juce;

namespace
{
    struct F { const char* id; const char* name; float lo, hi, def, skew; const char* unit; };
    const std::vector<F>& floats()
    {
        static const std::vector<F> list {
            { "shape",    "Shape",        0.0f, 1.0f,  0.62f, 1.0f, "shape" },
            { "detune",   "Detune",       0.0f, 1.0f,  0.22f, 1.0f, "%" },
            { "spread",   "Width",        0.0f, 1.0f,  0.7f,  1.0f, "%" },
            { "sub",      "Sub",          0.0f, 0.6f,  0.2f,  1.0f, "lvl" },
            { "air",      "Air",          0.0f, 1.0f,  0.1f,  1.0f, "%" },
            { "cutoff",   "Cutoff",       60.0f, 16000.0f, 1500.0f, 0.3f, "Hz" },
            { "reso",     "Resonance",    0.0f, 0.9f,  0.1f,  1.0f, "%" },
            { "bloom",    "Bloom",        0.0f, 1.0f,  0.5f,  1.0f, "%" },
            { "bloomt",   "Bloom Time",   0.1f, 10.0f, 2.5f,  0.5f, "s" },
            { "attack",   "Attack",       0.005f, 8.0f, 1.2f, 0.4f, "s" },
            { "decay",    "Decay",        0.05f, 8.0f, 2.0f,  0.5f, "s" },
            { "sustain",  "Sustain",      0.0f, 1.0f,  0.85f, 1.0f, "%" },
            { "release",  "Release",      0.05f, 12.0f, 3.0f, 0.5f, "s" },
            { "motion",   "Motion",       0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "drift",    "Drift",        0.0f, 1.0f,  0.4f,  1.0f, "%" },
            { "warmth",   "Warmth",       0.0f, 1.0f,  0.45f, 1.0f, "%" },
            { "chorus",   "Chorus",       0.0f, 1.0f,  0.45f, 1.0f, "%" },
            { "size",     "Room Size",    0.0f, 1.0f,  0.55f, 1.0f, "%" },
            { "damp",     "Darkness",     0.0f, 1.0f,  0.6f,  1.0f, "%" },
            { "mix",      "Room",         0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "level",    "Volume",       -30.0f, 6.0f, -6.0f, 1.0f, "dB" },
        };
        return list;
    }
    String text (float v, const String& unit)
    {
        if (unit == "%")   return String (roundToInt (v * 100.0f)) + " %";
        if (unit == "s")   return v < 1.0f ? String (roundToInt (v * 1000.0f)) + " ms" : String (v, 1) + " s";
        if (unit == "Hz")  return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz";
        if (unit == "dB")  return String (v, 1) + " dB";
        if (unit == "lvl") return String (roundToInt (v * 100.0f / 0.6f)) + " %";
        if (unit == "shape")
        {
            static const char* names[] { "sine", "triangle", "saw", "square" };
            const float s = v * 3.0f; const int i = jlimit (0, 3, roundToInt (s));
            return std::abs (s - (float) i) < 0.12f ? String (names[i]) : String (names[(int) s]) + " > " + names[jmin (3, (int) s + 1)];
        }
        return String (v, 2);
    }
}

StringArray padAirNames() { return { "Glass", "Choir", "Breath" }; }

AudioProcessorValueTreeState::ParameterLayout PadCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    cat::addBendRange (layout);
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "unison", 1 }, "Unison", 1, 7, 5));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "airtype", 1 }, "Air Type", padAirNames(), 0));
    for (auto& f : floats())
    {
        const String unit (f.unit);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { f.id, 1 }, f.name, NormalisableRange<float> (f.lo, f.hi, 0.0f, f.skew), f.def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([unit] (float v, int) { return text (v, unit); })));
    }
    return layout;
}

//==============================================================================
// air types: 0 glass, 1 choir, 2 breath.  shape: 0 sine, .33 triangle, .66 saw, 1 square
const std::vector<PadCatProcessor::Preset>& PadCatProcessor::presets()
{
    static const std::vector<Preset> list {
        // ---- WARM: analogue, round, a little worn ----
        { "Velvet Hours",   "WARM",   { {"shape",.62f},{"unison",5},{"detune",.22f},{"sub",.2f},{"air",.1f},{"airtype",0},{"cutoff",1500},{"reso",.1f},{"bloom",.5f},{"bloomt",2.5f},
                                        {"attack",1.2f},{"release",3},{"motion",.3f},{"drift",.4f},{"warmth",.45f},{"chorus",.45f},{"size",.55f},{"damp",.6f},{"mix",.3f},{"level",-6.2f} } },
        { "Analog Sunday",  "WARM",   { {"shape",.66f},{"unison",7},{"detune",.3f},{"sub",.1f},{"air",.15f},{"airtype",1},{"cutoff",2200},{"bloom",.4f},{"attack",.9f},{"release",2.5f},
                                        {"motion",.3f},{"drift",.45f},{"warmth",.3f},{"chorus",.65f},{"size",.5f},{"mix",.28f},{"level",-6.2f} } },
        { "Honey Strings",  "WARM",   { {"shape",.66f},{"unison",6},{"detune",.18f},{"sub",.05f},{"air",.05f},{"cutoff",3000},{"bloom",.35f},{"bloomt",1.5f},{"attack",.8f},{"release",2.5f},
                                        {"motion",.35f},{"warmth",.35f},{"chorus",.75f},{"size",.55f},{"mix",.3f},{"level",-6.2f} } },
        { "Old Friend",     "WARM",   { {"shape",.4f},{"unison",3},{"detune",.12f},{"sub",.3f},{"air",0},{"cutoff",1200},{"bloom",.45f},{"attack",.6f},{"release",2.2f},
                                        {"motion",.25f},{"drift",.5f},{"warmth",.6f},{"chorus",.35f},{"size",.4f},{"damp",.7f},{"mix",.25f},{"level",-8.2f} } },
        { "Fireplace",      "WARM",   { {"shape",.58f},{"unison",5},{"detune",.2f},{"sub",.2f},{"air",.2f},{"airtype",2},{"cutoff",1000},{"bloom",.7f},{"bloomt",4},{"attack",1.6f},{"release",3.5f},
                                        {"motion",.3f},{"warmth",.5f},{"chorus",.4f},{"size",.7f},{"damp",.7f},{"mix",.4f},{"level",-5.5f} } },
        { "Slow Bloom",     "WARM",   { {"shape",.7f},{"unison",7},{"detune",.25f},{"sub",.15f},{"air",.08f},{"cutoff",700},{"reso",.2f},{"bloom",1},{"bloomt",6},{"attack",2.5f},{"release",5},
                                        {"motion",.3f},{"warmth",.4f},{"chorus",.5f},{"size",.65f},{"mix",.38f},{"level",-4.5f} } },
        // ---- GLASS: clear, bright, ringing ----
        { "Crystal Morning","GLASS",  { {"shape",.2f},{"unison",3},{"detune",.1f},{"sub",0},{"air",.6f},{"airtype",0},{"cutoff",6000},{"bloom",.3f},{"attack",.6f},{"release",4},
                                        {"motion",.2f},{"drift",.25f},{"warmth",.1f},{"chorus",.3f},{"size",.8f},{"damp",.25f},{"mix",.5f},{"level",-6.0f} } },
        { "Frozen Lake",    "GLASS",  { {"shape",.1f},{"unison",5},{"detune",.15f},{"sub",.05f},{"air",.5f},{"cutoff",4000},{"bloom",.3f},{"attack",1.5f},{"release",5},
                                        {"motion",.2f},{"drift",.3f},{"warmth",0},{"chorus",.4f},{"size",.95f},{"damp",.2f},{"mix",.6f},{"level",-6.3f} } },
        { "Prism Air",      "GLASS",  { {"shape",.35f},{"unison",5},{"detune",.2f},{"sub",0},{"air",.45f},{"cutoff",8000},{"reso",.2f},{"bloom",.4f},{"attack",.8f},{"release",3.5f},
                                        {"motion",.3f},{"warmth",.1f},{"chorus",.5f},{"size",.75f},{"damp",.3f},{"mix",.45f},{"level",-4.9f} } },
        { "Ice Choir",      "GLASS",  { {"shape",.3f},{"unison",4},{"detune",.18f},{"sub",0},{"air",.55f},{"airtype",1},{"cutoff",5000},{"bloom",.35f},{"attack",1.8f},{"release",5},
                                        {"motion",.35f},{"warmth",.05f},{"chorus",.5f},{"size",.85f},{"damp",.3f},{"mix",.55f},{"level",-3.2f} } },
        { "Thin Ice",       "GLASS",  { {"shape",.9f},{"unison",3},{"detune",.08f},{"sub",0},{"air",.3f},{"cutoff",3500},{"reso",.35f},{"bloom",.5f},{"bloomt",1.5f},{"attack",.4f},{"release",3},
                                        {"motion",.2f},{"warmth",.1f},{"chorus",.3f},{"size",.7f},{"damp",.3f},{"mix",.45f},{"level",-4.1f} } },
        { "Starlight",      "GLASS",  { {"shape",.15f},{"unison",6},{"detune",.3f},{"spread",1},{"sub",0},{"air",.7f},{"cutoff",7000},{"bloom",.3f},{"attack",2},{"release",6},
                                        {"motion",.3f},{"drift",.3f},{"warmth",0},{"chorus",.45f},{"size",1},{"damp",.2f},{"mix",.65f},{"level",-4.4f} } },
        // ---- DARK: deep, slow, heavy ----
        { "Underworld",     "DARK",   { {"shape",.7f},{"unison",7},{"detune",.35f},{"sub",.45f},{"air",.05f},{"cutoff",500},{"reso",.25f},{"bloom",.6f},{"bloomt",5},{"attack",2},{"release",5},
                                        {"motion",.4f},{"drift",.5f},{"warmth",.5f},{"chorus",.4f},{"size",.8f},{"damp",.8f},{"mix",.45f},{"level",-6.3f} } },
        { "Black Velvet",   "DARK",   { {"shape",.55f},{"unison",5},{"detune",.2f},{"sub",.35f},{"air",0},{"cutoff",700},{"bloom",.5f},{"attack",1.2f},{"release",3.5f},
                                        {"motion",.3f},{"warmth",.6f},{"chorus",.4f},{"size",.6f},{"damp",.85f},{"mix",.35f},{"level",-6.4f} } },
        { "Deep Sea",       "DARK",   { {"shape",.3f},{"unison",4},{"detune",.2f},{"sub",.5f},{"air",.3f},{"airtype",2},{"cutoff",400},{"bloom",.6f},{"bloomt",4},{"attack",2.5f},{"release",6},
                                        {"motion",.6f},{"drift",.5f},{"warmth",.3f},{"chorus",.5f},{"size",.9f},{"damp",.9f},{"mix",.5f},{"level",-3.3f} } },
        { "Cathedral Dark", "DARK",   { {"shape",.66f},{"unison",5},{"detune",.2f},{"sub",.25f},{"air",.35f},{"airtype",1},{"cutoff",900},{"bloom",.5f},{"attack",2.5f},{"release",6},
                                        {"motion",.35f},{"warmth",.3f},{"chorus",.35f},{"size",1},{"damp",.7f},{"mix",.6f},{"level",-5.0f} } },
        { "Heavy Rain",     "DARK",   { {"shape",1},{"unison",6},{"detune",.3f},{"sub",.3f},{"air",.15f},{"airtype",2},{"cutoff",600},{"reso",.4f},{"bloom",.8f},{"bloomt",3},{"attack",1.5f},{"release",4},
                                        {"motion",.3f},{"drift",.7f},{"warmth",.7f},{"chorus",.3f},{"size",.7f},{"damp",.8f},{"mix",.4f},{"level",-9.3f} } },
        { "Midnight Drone", "DARK",   { {"shape",.62f},{"unison",7},{"detune",.45f},{"sub",.3f},{"air",.1f},{"cutoff",800},{"bloom",.5f},{"bloomt",5},{"attack",3},{"release",7},
                                        {"motion",.7f},{"drift",.8f},{"warmth",.45f},{"chorus",.5f},{"size",.85f},{"damp",.75f},{"mix",.5f},{"level",-1.7f} } },
        // ---- DREAMY: soft focus, floating, tape memories ----
        { "Cloud Nine",     "DREAMY", { {"shape",.5f},{"unison",6},{"detune",.3f},{"sub",.1f},{"air",.3f},{"airtype",1},{"cutoff",2600},{"bloom",.5f},{"attack",1.5f},{"release",4.5f},
                                        {"motion",.45f},{"drift",.45f},{"warmth",.25f},{"chorus",.7f},{"size",.9f},{"damp",.45f},{"mix",.55f},{"level",-4.4f} } },
        { "Lucid",          "DREAMY", { {"shape",.25f},{"unison",5},{"detune",.25f},{"sub",.05f},{"air",.4f},{"airtype",0},{"cutoff",3500},{"bloom",.6f},{"bloomt",3},{"attack",2},{"release",5},
                                        {"motion",.4f},{"warmth",.15f},{"chorus",.55f},{"size",.85f},{"damp",.35f},{"mix",.6f},{"level",-4.0f} } },
        { "Daydream Tape",  "DREAMY", { {"shape",.62f},{"unison",5},{"detune",.2f},{"sub",.15f},{"air",.1f},{"cutoff",1800},{"bloom",.45f},{"attack",1},{"release",3.5f},
                                        {"motion",.5f},{"drift",.9f},{"warmth",.4f},{"chorus",.5f},{"size",.6f},{"damp",.6f},{"mix",.4f},{"level",-5.8f} } },
        { "Soft Focus",     "DREAMY", { {"shape",.45f},{"unison",7},{"detune",.35f},{"spread",1},{"sub",.1f},{"air",.2f},{"airtype",2},{"cutoff",2000},{"bloom",.5f},{"attack",1.5f},{"release",4},
                                        {"motion",.4f},{"warmth",.25f},{"chorus",.8f},{"size",.75f},{"damp",.5f},{"mix",.5f},{"level",-3.9f} } },
        { "Floating",       "DREAMY", { {"shape",.2f},{"unison",3},{"detune",.15f},{"sub",.05f},{"air",.5f},{"airtype",1},{"cutoff",3000},{"bloom",.4f},{"attack",3},{"release",7},
                                        {"motion",.4f},{"drift",.4f},{"warmth",.1f},{"chorus",.5f},{"size",1},{"damp",.4f},{"mix",.7f},{"level",-1.3f} } },
        { "Memory",         "DREAMY", { {"shape",.58f},{"unison",5},{"detune",.22f},{"sub",.15f},{"air",.25f},{"airtype",0},{"cutoff",1600},{"bloom",.5f},{"attack",1.4f},{"release",4},
                                        {"motion",.4f},{"drift",.6f},{"warmth",.35f},{"chorus",.5f},{"size",.75f},{"damp",.55f},{"mix",.5f},{"level",-4.6f} } },
    };
    return list;
}

int PadCatProcessor::getNumPrograms() { return (int) presets().size(); }
const String PadCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, getNumPrograms()) ? String (presets()[(size_t) i].name) : String();
}

void PadCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            if (r->getParameterID() != "bendRange")
                r->setValueNotifyingHost (r->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* r = apvts.getParameter (id))
            r->setValueNotifyingHost (r->convertTo0to1 (v));
    currentPreset.store (index);
}

void PadCatProcessor::randomise()
{
    Random rnd;
    auto set = [this] (const char* id, float v) { if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v)); };
    set ("shape", rnd.nextFloat() * 0.8f + 0.1f);
    set ("unison", (float) (2 + rnd.nextInt (6)));
    set ("detune", 0.08f + rnd.nextFloat() * 0.35f);
    set ("sub", rnd.nextFloat() * 0.4f);
    set ("air", rnd.nextFloat() * 0.6f);
    set ("airtype", (float) rnd.nextInt (3));
    set ("cutoff", 500.0f * std::pow (2.0f, rnd.nextFloat() * 4.0f));
    set ("reso", rnd.nextFloat() * 0.35f);
    set ("bloom", rnd.nextFloat());
    set ("bloomt", 0.8f + rnd.nextFloat() * 5.0f);
    set ("attack", 0.3f + rnd.nextFloat() * 2.5f);
    set ("release", 2.0f + rnd.nextFloat() * 4.0f);
    set ("motion", rnd.nextFloat() * 0.6f);
    set ("drift", rnd.nextFloat() * 0.8f);
    set ("warmth", rnd.nextFloat() * 0.6f);
    set ("chorus", rnd.nextFloat() * 0.8f);
    set ("size", 0.3f + rnd.nextFloat() * 0.7f);
    set ("damp", rnd.nextFloat());
    set ("mix", 0.2f + rnd.nextFloat() * 0.45f);
    currentPreset.store (-1);
}

//==============================================================================
PadCatProcessor::PadCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            refs[r->getParameterID().toStdString()] = apvts.getRawParameterValue (r->getParameterID());
    applyPreset (0);
}

bool PadCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.getMainInputChannelSet().isDisabled()) return false;
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::stereo() || out == AudioChannelSet::mono();
}

float PadCatProcessor::p (const char* id) const
{
    const auto it = refs.find (id);
    return it != refs.end() ? it->second->load() : 0.0f;
}

void PadCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    limiter.prepare (sampleRate);
    engine.prepare (sampleRate, samplesPerBlock);
}

void PadCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    sustainPedal.process (midi);
    modWheel.process (midi);
    mergeComputerKeyboard (midi, buffer.getNumSamples());
    midiLearn.processMidi (midi);

    pad::Settings s;
    s.shape = p ("shape"); s.unison = roundToInt (p ("unison")); s.detune = p ("detune"); s.spread = p ("spread");
    s.sub = p ("sub"); s.air = p ("air"); s.airType = roundToInt (p ("airtype"));
    s.cutoff = p ("cutoff"); s.reso = p ("reso"); s.bloom = p ("bloom"); s.bloomTime = p ("bloomt");
    s.attack = p ("attack"); s.decay = p ("decay"); s.sustain = p ("sustain"); s.release = p ("release");
    s.motion = p ("motion"); s.drift = p ("drift"); s.warmth = p ("warmth");
    s.chorus = p ("chorus"); s.size = p ("size"); s.damp = p ("damp"); s.mix = p ("mix"); s.level = p ("level");
    s.bendRange = cat::bendRangeSemis (apvts);
    engine.setSettings (s);

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());
    engine.process (buffer, midi);
    if (buffer.getNumChannels() >= 2)
        limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
}

//==============================================================================
void PadCatProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root ("PADCAT");
    root.setProperty ("preset", currentPreset.load(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (midiLearn.toValueTree(), nullptr);
    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, destData);
}

void PadCatProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        const auto root = ValueTree::fromXml (*xml);
        if (! root.hasType ("PADCAT")) return;
        currentPreset.store ((int) root.getProperty ("preset", -1));
        const auto params = root.getChildWithName (apvts.state.getType());
        if (params.isValid()) apvts.replaceState (params);
        if (root.getNumChildren() > 1) midiLearn.fromValueTree (root.getChild (1));
    }
}

AudioProcessorEditor* PadCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<PadCatEditor> (*this), "Pad-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<PadCatProcessor>();
}
