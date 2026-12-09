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
            { "length",   "Loop Length",   2.0f, 40.0f, 8.0f,  0.5f, "s" },
            { "density",  "Density",       0.0f, 1.0f,  0.85f, 1.0f, "%" },
            { "octjump",  "Octave Jump",   0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "vgain",    "Voices",        0.0f, 0.5f,  0.22f, 1.0f, "lvl" },
            { "attack",   "Attack",        0.05f, 10.0f, 2.5f, 0.5f, "s" },
            { "hold",     "Hold",          0.0f, 10.0f, 2.0f,  0.5f, "s" },
            { "release",  "Release",       0.1f, 12.0f, 3.0f,  0.5f, "s" },
            { "drift",    "Drift",         0.0f, 2.0f,  1.0f,  1.0f, "%" },
            { "cutoff",   "Cutoff",        100.0f, 18000.0f, 1300.0f, 0.3f, "Hz" },
            { "breath",   "Breath",        0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "smear",    "Smear",         0.0f, 1.0f,  0.5f,  1.0f, "%" },
            { "shimmer",  "Shimmer",       0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "warp",     "Tape",          0.0f, 1.0f,  1.0f,  1.0f, "%" },
            { "lofi",     "Lo-Fi",         0.0f, 1.0f,  0.65f, 1.0f, "%" },
            { "size",     "Room Size",     1.0f, 15.0f, 6.0f,  0.6f, "s" },
            { "mix",      "Room",          0.0f, 1.0f,  0.45f, 1.0f, "%" },
            { "level",    "Volume",        -30.0f, 6.0f, 0.0f, 1.0f, "dB" },
        };
        return list;
    }
    String text (float v, const String& unit)
    {
        if (unit == "%")   return String (roundToInt (v * 100.0f)) + " %";
        if (unit == "s")   return v < 1.0f ? String (roundToInt (v * 1000.0f)) + " ms" : String (v, 1) + " s";
        if (unit == "Hz")  return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz";
        if (unit == "dB")  return String (v, 1) + " dB";
        if (unit == "st")  return (v > 0 ? "+" : "") + String (roundToInt (v)) + " st";
        if (unit == "lvl") return String (roundToInt (v * 200.0f)) + " %";
        return String (v, 2);
    }
}

AudioProcessorValueTreeState::ParameterLayout DriftCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    cat::addBendRange (layout);
    auto addF = [&layout] (const char* id, const char* name, float lo, float hi, float def, float skew, String unit)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, 0.0f, skew), def,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([unit] (float v, int) { return text (v, unit); })));
    };
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "gen", 1 }, "Generator", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", drift::scaleNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key", StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 9));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "octave", 1 }, "Octave", 1, 5, 2));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "loops", 1 }, "Loops", 1, drift::maxLoops, 5));
    for (auto& f : floats()) addF (f.id, f.name, f.lo, f.hi, f.def, f.skew, f.unit);
    const int dType[] { 3, 2, 5, 0 };
    const float dInt[] { -12, -5, 0, 7 }, dLvl[] { 0.18f, 0.15f, 0.12f, 0.0f };
    for (int i = 0; i < drift::numDrones; ++i)
    {
        const String n (i + 1);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "d" + n + "type", 1 }, "Drone " + n + " Type", drift::typeNames(), dType[i]));
        addF (("d" + n + "int").toRawUTF8(), ("Drone " + n + " Interval").toRawUTF8(), -24.0f, 24.0f, dInt[i], 1.0f, "st");
        addF (("d" + n + "lvl").toRawUTF8(), ("Drone " + n + " Level").toRawUTF8(), 0.0f, 0.4f, dLvl[i], 1.0f, "lvl");
    }
    const int vType[] { 3, 5, 6, 2 };
    for (int i = 0; i < drift::numVoiceTypes; ++i)
    {
        const String n (i + 1);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "v" + n + "type", 1 }, "Voice " + n + " Type", drift::typeNames(), vType[i]));
        addF (("v" + n + "lvl").toRawUTF8(), ("Voice " + n + " Level").toRawUTF8(), 0.0f, 1.0f, 1.0f, 1.0f, "%");
    }
    return layout;
}

//==============================================================================
// types: 0 off, 1 sine, 2 triangle, 3 saw, 4 square, 5 PWM, 6 supersaw, 7 FM, 8 fold, 9 formant, 10 glass, 11 organ, 12 noise
// scales: 0 minor pent, 1 aeolian, 2 dorian, 3 lydian, 4 major pent, 5 dark, 6 whole tone, 7 hirajoshi, 8 mixolydian
// keys: 0 C ... 9 A ... 11 B
const std::vector<DriftCatProcessor::Preset>& DriftCatProcessor::presets()
{
    static const std::vector<Preset> list {
        { "Dark Tape",        "DARK TAPE", { {"scale",0},{"key",9},{"octave",2},{"length",5.3f},
            {"d1type",3},{"d1int",-12},{"d1lvl",0.18f},{"d2type",2},{"d2int",-5},{"d2lvl",0.15f},{"d3type",5},{"d3int",0},{"d3lvl",0.12f},{"d4type",0},
            {"v1type",3},{"v2type",5},{"v3type",6},{"v4type",2},{"vgain",0.22f},{"attack",2.5f},{"hold",2.0f},{"release",3.0f},
            {"cutoff",1300},{"smear",0.5f},{"shimmer",0.0f},{"warp",1.0f},{"lofi",0.65f},{"size",6},{"mix",0.45f},{"level",-11} } },
        { "Glacial",          "GLACIAL",   { {"scale",3},{"key",2},{"octave",3},{"length",5.3f},
            {"d1type",1},{"d1int",-12},{"d1lvl",0.18f},{"d2type",10},{"d2int",0},{"d2lvl",0.1f},{"d3type",9},{"d3int",7},{"d3lvl",0.12f},{"d4type",0},
            {"v1type",10},{"v2type",9},{"v3type",1},{"v4type",11},{"vgain",0.2f},{"attack",3.5f},{"hold",2.5f},{"release",4.0f},
            {"cutoff",5500},{"smear",0.6f},{"shimmer",0.9f},{"warp",0.2f},{"lofi",0.0f},{"size",10},{"mix",0.6f},{"level",-11} } },
        { "Horror",           "HORROR",    { {"scale",5},{"key",4},{"octave",2},{"length",5.3f},
            {"d1type",8},{"d1int",-12},{"d1lvl",0.15f},{"d2type",12},{"d2int",0},{"d2lvl",0.12f},{"d3type",7},{"d3int",1},{"d3lvl",0.08f},{"d4type",0},
            {"v1type",7},{"v2type",8},{"v3type",12},{"v4type",10},{"vgain",0.2f},{"attack",4.0f},{"hold",1.5f},{"release",4.0f},
            {"cutoff",1800},{"smear",0.8f},{"shimmer",0.25f},{"warp",0.6f},{"lofi",0.4f},{"size",9},{"mix",0.55f},{"level",-11} } },
        { "Eno Light",        "ENO",       { {"scale",4},{"key",0},{"octave",3},{"length",5.3f},
            {"d1type",1},{"d1int",-12},{"d1lvl",0.15f},{"d2type",11},{"d2int",0},{"d2lvl",0.08f},{"d3type",0},{"d4type",0},
            {"v1type",1},{"v2type",2},{"v3type",11},{"v4type",1},{"vgain",0.22f},{"attack",1.8f},{"hold",2.0f},{"release",3.5f},
            {"cutoff",6000},{"smear",0.25f},{"shimmer",0.15f},{"warp",0.0f},{"lofi",0.0f},{"size",6},{"mix",0.4f},{"level",-7} } },
        // ---- variations ----
        { "Slow Tape Memory",  "DARK TAPE", { {"scale",1},{"key",7},{"octave",2},{"length",14},{"density",0.9f},
            {"d1type",3},{"d1int",-12},{"d1lvl",0.16f},{"d2type",4},{"d2int",-5},{"d2lvl",0.1f},{"d3type",6},{"d3int",0},{"d3lvl",0.1f},{"d4type",0},
            {"v1type",3},{"v2type",6},{"v3type",5},{"v4type",2},{"attack",4},{"hold",3},{"release",5},
            {"cutoff",1100},{"breath",0.5f},{"smear",0.6f},{"warp",1.0f},{"lofi",0.8f},{"size",8},{"mix",0.5f},{"level",-11} } },
        { "Broken VHS",        "DARK TAPE", { {"scale",2},{"key",5},{"octave",2},{"length",4.5f},{"octjump",0.5f},
            {"d1type",5},{"d1int",-12},{"d1lvl",0.15f},{"d2type",8},{"d2int",7},{"d2lvl",0.08f},{"d3type",12},{"d3int",12},{"d3lvl",0.1f},{"d4type",0},
            {"v1type",5},{"v2type",3},{"v3type",7},{"v4type",4},{"attack",1.5f},{"hold",1},{"release",2.5f},
            {"cutoff",1600},{"smear",0.4f},{"warp",1.0f},{"lofi",1.0f},{"size",5},{"mix",0.4f},{"level",-11} } },
        { "Frozen Cathedral",  "GLACIAL",   { {"scale",3},{"key",7},{"octave",3},{"length",11},
            {"d1type",11},{"d1int",-12},{"d1lvl",0.14f},{"d2type",9},{"d2int",0},{"d2lvl",0.12f},{"d3type",10},{"d3int",7},{"d3lvl",0.08f},{"d4type",1},{"d4int",19},{"d4lvl",0.05f},
            {"v1type",9},{"v2type",10},{"v3type",11},{"v4type",1},{"attack",5},{"hold",3},{"release",6},
            {"cutoff",6500},{"smear",0.7f},{"shimmer",1.0f},{"warp",0.1f},{"size",14},{"mix",0.7f},{"level",-16.0f} } },
        { "Ice Field",         "GLACIAL",   { {"scale",6},{"key",11},{"octave",3},{"length",6.5f},{"octjump",0.5f},
            {"d1type",1},{"d1int",-12},{"d1lvl",0.15f},{"d2type",10},{"d2int",12},{"d2lvl",0.08f},{"d3type",0},{"d4type",0},
            {"v1type",10},{"v2type",1},{"v3type",10},{"v4type",2},{"attack",2.5f},{"hold",2},{"release",5},
            {"cutoff",8000},{"smear",0.5f},{"shimmer",0.7f},{"warp",0.15f},{"size",12},{"mix",0.65f},{"level",-15.0f} } },
        { "Northern Lights",   "GLACIAL",   { {"scale",8},{"key",2},{"octave",3},{"length",8},
            {"d1type",6},{"d1int",-12},{"d1lvl",0.1f},{"d2type",9},{"d2int",7},{"d2lvl",0.12f},{"d3type",1},{"d3int",-24},{"d3lvl",0.08f},{"d4type",0},
            {"v1type",9},{"v2type",6},{"v3type",10},{"v4type",11},{"attack",4},{"hold",2.5f},{"release",5},
            {"cutoff",4500},{"breath",0.6f},{"smear",0.6f},{"shimmer",0.6f},{"warp",0.3f},{"size",11},{"mix",0.6f},{"level",-11} } },
        { "Abandoned House",   "HORROR",    { {"scale",5},{"key",1},{"octave",2},{"length",9},{"density",0.7f},
            {"d1type",12},{"d1int",-12},{"d1lvl",0.14f},{"d2type",8},{"d2int",6},{"d2lvl",0.08f},{"d3type",7},{"d3int",1},{"d3lvl",0.06f},{"d4type",0},
            {"v1type",8},{"v2type",12},{"v3type",7},{"v4type",9},{"attack",5},{"hold",1},{"release",5},
            {"cutoff",1400},{"breath",0.7f},{"smear",0.9f},{"shimmer",0.15f},{"warp",0.7f},{"lofi",0.5f},{"size",12},{"mix",0.6f},{"level",-12.5f} } },
        { "Deep Below",        "HORROR",    { {"scale",5},{"key",4},{"octave",1},{"length",12},
            {"d1type",1},{"d1int",0},{"d1lvl",0.2f},{"d2type",8},{"d2int",1},{"d2lvl",0.1f},{"d3type",12},{"d3int",12},{"d3lvl",0.1f},{"d4type",0},
            {"v1type",7},{"v2type",10},{"v3type",8},{"v4type",12},{"attack",6},{"hold",2},{"release",6},
            {"cutoff",900},{"breath",0.8f},{"smear",0.8f},{"warp",0.5f},{"lofi",0.3f},{"size",15},{"mix",0.65f},{"level",-11} } },
        { "Haunted Choir",     "HORROR",    { {"scale",5},{"key",9},{"octave",2},{"length",7},
            {"d1type",9},{"d1int",0},{"d1lvl",0.12f},{"d2type",9},{"d2int",1},{"d2lvl",0.08f},{"d3type",1},{"d3int",-12},{"d3lvl",0.12f},{"d4type",0},
            {"v1type",9},{"v2type",9},{"v3type",10},{"v4type",8},{"attack",4},{"hold",2},{"release",4},
            {"cutoff",2500},{"smear",0.8f},{"shimmer",0.3f},{"warp",0.6f},{"lofi",0.3f},{"size",10},{"mix",0.6f},{"level",-11} } },
        { "Airport Morning",   "ENO",       { {"scale",4},{"key",5},{"octave",3},{"length",17},{"loops",6},
            {"d1type",1},{"d1int",-12},{"d1lvl",0.12f},{"d2type",0},{"d3type",0},{"d4type",0},
            {"v1type",1},{"v2type",11},{"v3type",2},{"v4type",1},{"attack",2},{"hold",3},{"release",6},
            {"cutoff",5000},{"smear",0.2f},{"shimmer",0.1f},{"size",8},{"mix",0.45f},{"level",-12.0f} } },
        { "Sunday Light",      "ENO",       { {"scale",4},{"key",7},{"octave",3},{"length",9},
            {"d1type",11},{"d1int",-12},{"d1lvl",0.1f},{"d2type",1},{"d2int",7},{"d2lvl",0.06f},{"d3type",0},{"d4type",0},
            {"v1type",2},{"v2type",1},{"v3type",9},{"v4type",11},{"attack",1.5f},{"hold",2},{"release",4},
            {"cutoff",7000},{"smear",0.3f},{"shimmer",0.25f},{"size",7},{"mix",0.45f},{"level",-12.0f} } },
        { "Paper Garden",      "ENO",       { {"scale",7},{"key",2},{"octave",3},{"length",6},{"octjump",0.4f},
            {"d1type",1},{"d1int",-12},{"d1lvl",0.1f},{"d2type",0},{"d3type",0},{"d4type",0},
            {"v1type",10},{"v2type",1},{"v3type",2},{"v4type",10},{"attack",0.3f},{"hold",1},{"release",4},
            {"cutoff",7500},{"smear",0.35f},{"shimmer",0.2f},{"size",7},{"mix",0.5f},{"level",-12.0f} } },
    };
    return list;
}

int DriftCatProcessor::getNumPrograms() { return (int) presets().size(); }
const String DriftCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, getNumPrograms()) ? String (presets()[(size_t) i].name) : String();
}

void DriftCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            r->setValueNotifyingHost (r->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* r = apvts.getParameter (id))
            r->setValueNotifyingHost (r->convertTo0to1 (v));
    currentPreset.store (index);
    engine.updateRoom (p ("size"));      // the preset's room right away
}

void DriftCatProcessor::randomise()
{
    Random rnd;
    auto set = [this] (const char* id, float v) { if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v)); };
    set ("scale", (float) rnd.nextInt (9));
    set ("key", (float) rnd.nextInt (12));
    set ("length", 4.0f + rnd.nextFloat() * 14.0f);
    for (int i = 1; i <= 3; ++i)
    {
        set (("d" + String (i) + "type").toRawUTF8(), (float) (1 + rnd.nextInt (12)));
        set (("d" + String (i) + "lvl").toRawUTF8(), 0.06f + rnd.nextFloat() * 0.12f);
    }
    for (int i = 1; i <= 4; ++i) set (("v" + String (i) + "type").toRawUTF8(), (float) (1 + rnd.nextInt (12)));
    set ("cutoff", 900.0f + rnd.nextFloat() * 5000.0f);
    set ("smear", rnd.nextFloat() * 0.8f);
    set ("shimmer", rnd.nextFloat() < 0.4f ? rnd.nextFloat() : 0.0f);
    set ("warp", rnd.nextFloat());
    set ("lofi", rnd.nextFloat() * 0.7f);
    set ("size", 4.0f + rnd.nextFloat() * 8.0f);
    currentPreset.store (-1);
}

//==============================================================================
DriftCatProcessor::DriftCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            refs[r->getParameterID().toStdString()] = apvts.getRawParameterValue (r->getParameterID());
    startTimerHz (4);
}

bool DriftCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.getMainInputChannelSet().isDisabled()) return false;
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::stereo() || out == AudioChannelSet::mono();
}

float DriftCatProcessor::p (const char* id) const
{
    const auto it = refs.find (id);
    return it != refs.end() ? it->second->load() : 0.0f;
}

drift::Settings DriftCatProcessor::settingsNow() const
{
    drift::Settings s;
    s.generator = p ("gen") > 0.5f;
    s.scale = roundToInt (p ("scale"));
    s.root = 12 * (roundToInt (p ("octave")) + 1) + roundToInt (p ("key"));
    s.loops = roundToInt (p ("loops"));
    s.length = p ("length"); s.density = p ("density"); s.octJump = p ("octjump");
    for (int i = 0; i < drift::numDrones; ++i)
    {
        const String n (i + 1);
        s.droneType[(size_t) i] = roundToInt (p (("d" + n + "type").toRawUTF8()));
        s.droneInterval[(size_t) i] = p (("d" + n + "int").toRawUTF8());
        s.droneLevel[(size_t) i] = p (("d" + n + "lvl").toRawUTF8());
    }
    for (int i = 0; i < drift::numVoiceTypes; ++i)
    {
        const String n (i + 1);
        s.voiceType[(size_t) i] = roundToInt (p (("v" + n + "type").toRawUTF8()));
        s.voiceLevel[(size_t) i] = p (("v" + n + "lvl").toRawUTF8());
    }
    s.voiceGain = p ("vgain"); s.attack = p ("attack"); s.hold = p ("hold"); s.release = p ("release"); s.drift = p ("drift");
    s.cutoff = p ("cutoff"); s.breath = p ("breath"); s.smear = p ("smear"); s.shimmer = p ("shimmer");
    s.warp = p ("warp"); s.lofi = p ("lofi"); s.size = p ("size"); s.mix = p ("mix"); s.level = p ("level");
    return s;
}

void DriftCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    limiter.prepare (sampleRate);
    engine.setSettings (settingsNow());
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.latency());
}

void DriftCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    sustainPedal.process (midi);
    modWheel.process (midi);
    ScopedNoDenormals noDenormals;
    mergeComputerKeyboard (midi, buffer.getNumSamples());
    midiLearn.processMidi (midi);
    engine.setSettings (settingsNow());
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());
    engine.bendRange = cat::bendRangeSemis (apvts);
    engine.process (buffer, midi);
    if (buffer.getNumChannels() >= 2)
        limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
}

//==============================================================================
void DriftCatProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root ("DRIFTCAT");
    root.setProperty ("preset", currentPreset.load(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (midiLearn.toValueTree(), nullptr);
    if (auto xml = root.createXml())
        copyXmlToBinary (*xml, destData);
}

void DriftCatProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        const auto root = ValueTree::fromXml (*xml);
        if (! root.hasType ("DRIFTCAT")) return;
        currentPreset.store ((int) root.getProperty ("preset", -1));
        const auto params = root.getChildWithName (apvts.state.getType());
        if (params.isValid()) apvts.replaceState (params);
        if (root.getNumChildren() > 1) midiLearn.fromValueTree (root.getChild (1));
    }
}

AudioProcessorEditor* DriftCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<DriftCatEditor> (*this), "Drift-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<DriftCatProcessor>();
}
