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
AudioParameterFloatAttributes hz()
{
    return AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; });
}
AudioParameterFloatAttributes db (int decimals = 1)
{
    return AudioParameterFloatAttributes().withStringFromValueFunction ([decimals] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, decimals) + " dB"; });
}
NormalisableRange<float> freqRange (float lo, float hi) { NormalisableRange<float> r (lo, hi); r.setSkewForCentre (std::sqrt (lo * hi)); return r; }
const char* const onIds[master::numModules] = { "onEq", "onDyn", "onTr", "onSat", "onEx", "onImg", "onClip" };
String bid (int k, const char* what) { return "b" + String (k + 1) + what; }
}

AudioProcessorValueTreeState::ParameterLayout MasterCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto toggle = [&l] (const String& id, const String& name, bool def) { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto freq = [&l] (const String& id, const String& name, float lo, float hi, float def) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, freqRange (lo, hi), def, hz())); };
    auto gain = [&l] (const String& id, const String& name, float lo, float hi, float def) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, 0.01f), def, db())); };
    auto amount = [&l] (const String& id, const String& name, float def, float hi = 1.0f) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, hi), def, percent())); };

    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "role", 1 }, "Role", StringArray { "Master", "Track" }, 0));
    // the assistant
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "style", 1 }, "Style", master::styleNames(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "target", 1 }, "Target", master::targetNames(), 0));
    amount ("amount", "Amount", 1.0f);
    toggle ("compare", "Compare (original, same loudness)", false);
    // modules on / off
    const master::ChainSettings def;
    for (int m = 0; m < master::numModules; ++m) toggle (onIds[m], master::moduleNames()[m].toLowerCase().replace ("eq", "EQ") + " on", def.on[(size_t) m]);
    toggle ("limOn", "Limiter on", true);
    // the 8 EQ bands
    for (int k = 0; k < master::numBands; ++k)
    {
        const auto& b = def.bands[(size_t) k];
        const String n = "Band " + String (k + 1) + " ";
        toggle (bid (k, "On"), n + "On", b.on);
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { bid (k, "Type"), 1 }, n + "Type", master::bandTypeNames(), b.type));
        freq (bid (k, "Freq"), n + "Freq", 20.0f, 20000.0f, b.freq);
        gain (bid (k, "Gain"), n + "Gain", -12.0f, 12.0f, 0.0f);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { bid (k, "Q"), 1 }, n + "Q", NormalisableRange<float> (0.2f, 12.0f, 0.0f, 0.4f), b.q,
            AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return "Q " + String (v, 2); })));
        l.add (std::make_unique<AudioParameterChoice> (ParameterID { bid (k, "Mode"), 1 }, n + "Mid / Side", master::bandModeNames(), 0));
    }
    // dynamics
    freq ("xLow", "Low / Mid Split", 60.0f, 400.0f, 150.0f);
    freq ("xHigh", "Mid / High Split", 1000.0f, 8000.0f, 3000.0f);
    gain ("thLow", "Low Threshold", -50.0f, 0.0f, -18.0f);
    gain ("thMid", "Mid Threshold", -50.0f, 0.0f, -20.0f);
    gain ("thHigh", "High Threshold", -50.0f, 0.0f, -22.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "ratio", 1 }, "Ratio", NormalisableRange<float> (1.0f, 6.0f, 0.01f, 0.6f), 2.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + ":1"; })));
    amount ("speed", "Speed", 0.5f);
    // transient, saturation, exciter
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tAttack", 1 }, "Attack", NormalisableRange<float> (-1.0f, 1.0f), 0.0f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tSustain", 1 }, "Sustain", NormalisableRange<float> (-1.0f, 1.0f), 0.0f, percent()));
    amount ("sat", "Saturation", 0.1f);
    amount ("excite", "Exciter", 0.2f);
    freq ("exciteFreq", "Exciter Freq", 2000.0f, 12000.0f, 6000.0f);
    // imager
    amount ("wLow", "Width Lows", 0.0f, 2.0f);
    amount ("wMid", "Width Mids", 1.0f, 2.0f);
    amount ("wHigh", "Width Highs", 1.1f, 2.0f);
    freq ("ixLow", "Imager Low Split", 60.0f, 400.0f, 140.0f);
    freq ("ixHigh", "Imager High Split", 1500.0f, 10000.0f, 4000.0f);
    // clipper, limiter
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "clipDb", 1 }, "Clip Headroom", NormalisableRange<float> (0.0f, 6.0f), 1.5f, db()));
    amount ("clipSoft", "Clip Softness", 0.5f);
    gain ("gain", "Gain (loudness)", 0.0f, 24.0f, 4.0f);
    gain ("ceiling", "Ceiling", -3.0f, 0.0f, -1.0f);
    amount ("release", "Release", 0.4f);
    // TRACK role
    gain ("tGain", "Track Gain", -30.0f, 6.0f, 0.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tPan", 1 }, "Track Pan", NormalisableRange<float> (-1.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return std::abs (v) < 0.01f ? String ("C") : (v < 0 ? "L" : "R") + String (roundToInt (std::abs (v) * 100.0f)); })));
    amount ("tWidth", "Track Width", 1.0f, 2.0f);
    toggle ("tMute", "Track Mute", false);
    toggle ("tSolo", "Track Solo", false);
    return l;
}

const std::vector<MasterCatProcessor::Preset>& MasterCatProcessor::presets()
{
    static const std::vector<Preset> list {
        { "Start Here (gentle)",   {} },
        { "Balanced Polish",       { { "b2Gain", 1.0f }, { "b3Gain", -0.8f }, { "b5Gain", 0.6f }, { "b6Gain", 1.2f }, { "wMid", 1.05f } } },
        { "EDM / Club Punch",      { { "style", 1 }, { "target", 1 }, { "b2Gain", 1.5f }, { "b3Gain", -1.5f }, { "b6Gain", 1.5f }, { "ratio", 3.0f }, { "speed", 0.6f }, { "sat", 0.15f },
                                     { "onEx", 1 }, { "excite", 0.25f }, { "wMid", 1.12f }, { "wHigh", 1.2f }, { "ixLow", 140.0f }, { "onClip", 1 }, { "gain", 8.0f } } },
        { "Hip-hop Weight",        { { "style", 2 }, { "b2Freq", 70.0f }, { "b2Gain", 2.0f }, { "b3Gain", -1.0f }, { "b5Gain", 0.5f }, { "ratio", 2.5f }, { "sat", 0.2f },
                                     { "onTr", 1 }, { "tAttack", 0.25f }, { "ixLow", 150.0f }, { "gain", 6.0f } } },
        { "Rock Glue",             { { "style", 3 }, { "b3Gain", -0.6f }, { "b4Gain", 0.8f }, { "b5Gain", 0.8f }, { "ratio", 2.5f }, { "speed", 0.55f }, { "sat", 0.25f }, { "gain", 6.0f } } },
        { "Lo-fi Warmth",          { { "style", 4 }, { "b2Gain", 1.0f }, { "b6Gain", -2.5f }, { "b6Freq", 9000.0f }, { "sat", 0.4f }, { "speed", 0.3f }, { "wMid", 0.95f }, { "wHigh", 0.95f } } },
        { "Acoustic Clarity",      { { "style", 5 }, { "target", 2 }, { "b1Freq", 40.0f }, { "b3Gain", -1.0f }, { "b5Gain", 0.8f }, { "b6Gain", 1.5f }, { "ratio", 1.8f }, { "sat", 0.05f },
                                     { "onEx", 1 }, { "excite", 0.15f }, { "gain", 3.0f } } },
        { "Ambient Space",         { { "style", 6 }, { "target", 2 }, { "b6Gain", 1.5f }, { "ratio", 1.5f }, { "speed", 0.3f }, { "sat", 0.05f }, { "wMid", 1.25f }, { "wHigh", 1.35f },
                                     { "ixLow", 90.0f }, { "gain", 3.0f } } },
        { "Loud & Proud",          { { "target", 1 }, { "ratio", 3.5f }, { "thLow", -22.0f }, { "thMid", -24.0f }, { "thHigh", -26.0f }, { "sat", 0.2f }, { "onClip", 1 }, { "clipDb", 1.0f },
                                     { "gain", 10.0f }, { "release", 0.25f } } },
        { "Warm Tape",             { { "b2Gain", 0.8f }, { "b6Gain", -1.0f }, { "sat", 0.5f }, { "ratio", 1.8f } } },
        { "Wide & Airy",           { { "b6Gain", 2.0f }, { "b5Gain", 0.8f }, { "onEx", 1 }, { "excite", 0.3f }, { "wMid", 1.25f }, { "wHigh", 1.4f } } },
        { "Punchy Drums",          { { "onTr", 1 }, { "tAttack", 0.5f }, { "tSustain", -0.2f }, { "ratio", 2.0f }, { "speed", 0.3f }, { "gain", 5.0f } } },
        { "Just Limit",            { { "onEq", 0.0f }, { "onDyn", 0.0f }, { "onSat", 0.0f }, { "onImg", 0.0f } } },
    };
    return list;
}

void MasterCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
        {
            const auto id = rp->getParameterID();
            // (the role and the TRACK knobs belong to the track, not to the sound)
            static const StringArray keep { "compare", "role", "tGain", "tPan", "tWidth", "tMute", "tSolo" };
            if (! keep.contains (id)) rp->setValueNotifyingHost (rp->getDefaultValue());
        }
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    const int def[6] = { 0, 1, 2, 3, 4, 5 };
    for (int i = 0; i < 6; ++i) order[(size_t) i] = def[i];
}

const String MasterCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

MasterCatProcessor::MasterCatProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MasterCat", createLayout())
{
    for (int i = 0; i < 6; ++i) order[(size_t) i] = i;
    node.gain = apvts.getParameter ("tGain"); node.pan = apvts.getParameter ("tPan"); node.width = apvts.getParameter ("tWidth");
    node.mute = apvts.getParameter ("tMute"); node.solo = apvts.getParameter ("tSolo"); node.role = apvts.getParameter ("role");
    TrackRegistry::get().add (&node);
    applyPreset (0);
}

MasterCatProcessor::~MasterCatProcessor()
{
    TrackRegistry::get().remove (&node);
    if (worker != nullptr && worker->joinable()) worker->join();
}

void MasterCatProcessor::updateTrackProperties (const TrackProperties& props)
{
    // the DAW tells us the track's name and colour: the bubble gets them
    if (props.name.has_value() && props.name->isNotEmpty()) node.setName (*props.name);
    if (props.colourARGB.has_value() && *props.colourARGB != 0) node.colour = Colour (*props.colourARGB);
}

bool MasterCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == AudioChannelSet::stereo() && layouts.getMainInputChannelSet() == AudioChannelSet::stereo();
}

void MasterCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    chain.prepare (sr, samplesPerBlock);
    lastRole = isTrack() ? 1 : 0;
    setLatencySamples (isTrack() ? 0 : chain.latency());
    inMeter.prepare (sr); outMeter.prepare (sr);
    if (state.load() != Listen::thinking)
    {
        capL.assign ((size_t) (sr * 20.0), 0.0f); capR.assign ((size_t) (sr * 20.0), 0.0f);
        capCount = 0;
        if (state.load() == Listen::listening) state = Listen::idle;
    }
    dryL.assign ((size_t) chain.latency(), 0.0f); dryR.assign ((size_t) chain.latency(), 0.0f); dryPos = 0;
    matchGain.reset (sr, 0.3); matchGain.setCurrentAndTargetValue (1.0f);
    for (auto* s : { &tGainS, &tPanS, &tWidthS }) s->reset (sr, 0.03);
    tGainS.setCurrentAndTargetValue (Decibels::decibelsToGain (p ("tGain"))); tPanS.setCurrentAndTargetValue (p ("tPan")); tWidthS.setCurrentAndTargetValue (p ("tWidth"));
}

master::ChainSettings MasterCatProcessor::settings() const
{
    master::ChainSettings s;
    for (int i = 0; i < 6; ++i) s.order[(size_t) i] = order[(size_t) i].load();
    for (int m = 0; m < master::numModules; ++m) s.on[(size_t) m] = p (onIds[m]) > 0.5f;
    s.limOn = p ("limOn") > 0.5f;
    for (int k = 0; k < master::numBands; ++k)
    {
        auto& b = s.bands[(size_t) k];
        b.on = p (bid (k, "On")) > 0.5f; b.type = roundToInt (p (bid (k, "Type"))); b.freq = p (bid (k, "Freq"));
        b.gain = p (bid (k, "Gain")); b.q = p (bid (k, "Q")); b.mode = roundToInt (p (bid (k, "Mode")));
    }
    s.xLow = p ("xLow"); s.xHigh = p ("xHigh"); s.thLow = p ("thLow"); s.thMid = p ("thMid"); s.thHigh = p ("thHigh");
    s.ratio = p ("ratio"); s.speed = p ("speed");
    s.tAttack = p ("tAttack"); s.tSustain = p ("tSustain");
    s.sat = p ("sat"); s.excite = p ("excite"); s.exciteFreq = p ("exciteFreq");
    s.wLow = p ("wLow"); s.wMid = p ("wMid"); s.wHigh = p ("wHigh"); s.ixLow = p ("ixLow"); s.ixHigh = p ("ixHigh");
    s.clipDb = p ("clipDb"); s.clipSoft = p ("clipSoft");
    s.gainDb = p ("gain"); s.ceilingDb = p ("ceiling"); s.release = p ("release"); s.amount = p ("amount");
    return s;
}

void MasterCatProcessor::applySettings (const master::ChainSettings& s)
{
    auto set = [this] (const String& id, float v) { if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
    for (int m = 0; m < master::numModules; ++m) set (onIds[m], s.on[(size_t) m] ? 1.0f : 0.0f);
    set ("limOn", s.limOn ? 1.0f : 0.0f);
    for (int k = 0; k < master::numBands; ++k)
    {
        const auto& b = s.bands[(size_t) k];
        set (bid (k, "On"), b.on ? 1.0f : 0.0f); set (bid (k, "Type"), (float) b.type); set (bid (k, "Freq"), b.freq);
        set (bid (k, "Gain"), b.gain); set (bid (k, "Q"), b.q); set (bid (k, "Mode"), (float) b.mode);
    }
    set ("xLow", s.xLow); set ("xHigh", s.xHigh); set ("thLow", s.thLow); set ("thMid", s.thMid); set ("thHigh", s.thHigh);
    set ("ratio", s.ratio); set ("speed", s.speed); set ("tAttack", s.tAttack); set ("tSustain", s.tSustain);
    set ("sat", s.sat); set ("excite", s.excite); set ("exciteFreq", s.exciteFreq);
    set ("wLow", s.wLow); set ("wMid", s.wMid); set ("wHigh", s.wHigh); set ("ixLow", s.ixLow); set ("ixHigh", s.ixHigh);
    set ("clipDb", s.clipDb); set ("clipSoft", s.clipSoft);
    set ("gain", s.gainDb); set ("ceiling", s.ceilingDb); set ("release", s.release); set ("amount", s.amount);
    for (int i = 0; i < 6; ++i) order[(size_t) i] = s.order[(size_t) i];
    currentPreset = -1;
}

void MasterCatProcessor::moveModule (int from, int to)
{
    if (from == to || ! isPositiveAndBelow (from, 6) || ! isPositiveAndBelow (to, 6)) return;
    std::array<int, 6> o;
    for (int i = 0; i < 6; ++i) o[(size_t) i] = order[(size_t) i];
    const int m = o[(size_t) from];
    if (from < to) for (int i = from; i < to; ++i) o[(size_t) i] = o[(size_t) (i + 1)];
    else for (int i = from; i > to; --i) o[(size_t) i] = o[(size_t) (i - 1)];
    o[(size_t) to] = m;
    for (int i = 0; i < 6; ++i) order[(size_t) i] = o[(size_t) i];
}

float MasterCatProcessor::target() const { return master::targetLufs (roundToInt (p ("target"))); }

bool MasterCatProcessor::matchLoudness()
{
    const float now = outMeter.integrated();
    if (now < -60.0f) return false;
    auto* prm = apvts.getParameter ("gain");
    prm->setValueNotifyingHost (prm->convertTo0to1 (jlimit (0.0f, 24.0f, p ("gain") + (target() - now))));
    resetMeters();
    return true;
}

//==============================================================================
void MasterCatProcessor::storeSnap (int i)
{
    if (! isPositiveAndBelow (i, 4)) return;
    auto st = apvts.copyState();
    String o; for (auto& x : order) o << x.load() << " ";
    st.setProperty ("order", o.trim(), nullptr);
    snaps[(size_t) i] = st;
    currentSnap = i;
}

void MasterCatProcessor::recallSnap (int i)
{
    if (! isPositiveAndBelow (i, 4) || ! snaps[(size_t) i].isValid()) return;
    auto st = snaps[(size_t) i].createCopy();
    const auto o = StringArray::fromTokens (st.getProperty ("order").toString(), " ", "");
    for (int k = 0; k < 6 && k < o.size(); ++k) order[(size_t) k] = o[k].getIntValue();
    st.removeProperty ("order", nullptr);
    const float role = p ("role");
    apvts.replaceState (st);
    if (auto* r = apvts.getParameter ("role")) r->setValueNotifyingHost (role > 0.5f ? 1.0f : 0.0f);
    currentSnap = i;
    currentPreset = -1;
}

String MasterCatProcessor::exportState()
{
    MemoryBlock mb;
    getStateInformation (mb);
    if (auto xml = getXmlFromBinary (mb.getData(), (int) mb.getSize())) return xml->toString();
    return {};
}

bool MasterCatProcessor::importState (const String& text)
{
    auto xml = parseXML (text);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;
    MemoryBlock mb;
    copyXmlToBinary (*xml, mb);
    setStateInformation (mb.getData(), (int) mb.getSize());
    return true;
}

//==============================================================================
void MasterCatProcessor::listenButton()
{
    if (state.load() == Listen::idle) { capCount = 0; notes.clear(); problems.clear(); state = Listen::listening; return; }
    if (state.load() == Listen::listening && capCount.load() > (int) (sr * 5.0)) startThinking();
}

float MasterCatProcessor::listenProgress() const
{
    return capL.empty() ? 0.0f : (float) capCount.load() / (float) capL.size();
}

void MasterCatProcessor::startThinking()
{
    state = Listen::thinking;
    if (worker != nullptr && worker->joinable()) worker->join();
    workerDone = false;
    const int n = capCount.load();
    const int style = roundToInt (p ("style"));
    const float t = target();
    worker = std::make_unique<std::thread> ([this, style, t, l = std::vector<float> (capL.begin(), capL.begin() + n),
                                             r = std::vector<float> (capR.begin(), capR.begin() + n), rate = sr]
    {
        for (int v = 0; v < 3; ++v) pending[(size_t) v] = master::analyse (l, r, rate, style, t, v);
        workerDone = true;
    });
}

void MasterCatProcessor::poll()
{
    if (state.load() == Listen::listening && capCount.load() >= (int) capL.size()) startThinking();
    if (state.load() == Listen::thinking && workerDone.load())
    {
        worker->join();
        worker.reset();
        lastSuggestion = pending[1];
        hasSuggestion = true;
        notes = pending[1].notes;
        problems = pending[1].problems;
        if (pending[1].outLufs > -60.0f)
        {
            // three versions: A gentle, B as asked, C loud - B is on
            for (int v = 0; v < 3; ++v) { applySettings (pending[(size_t) v].s); storeSnap (v); }
            recallSnap (1);
            notes.add ("Snapshots: A = gentle (" + String (pending[0].outLufs, 1) + " LUFS), B = this one, C = loud (" + String (pending[2].outLufs, 1)
                       + " LUFS). Click them to compare; right-click a letter to store your own version.");
        }
        resetMeters();
        state = Listen::idle;
    }
}

//==============================================================================
void MasterCatProcessor::processTrack (AudioBuffer<float>& buffer)
{
    // TRACK: gain, pan, width, mute / solo - and how loud / how bright it is, for its bubble
    const int n = buffer.getNumSamples();
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    const bool muted = p ("tMute") > 0.5f || (TrackRegistry::get().anySolo() && p ("tSolo") < 0.5f);
    tGainS.setTargetValue (muted ? 0.0f : Decibels::decibelsToGain (p ("tGain"), -30.0f));
    tPanS.setTargetValue (p ("tPan"));
    tWidthS.setTargetValue (p ("tWidth"));
    double all = 0.0, hi = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const float g = tGainS.getNextValue(), pan = tPanS.getNextValue(), w = tWidthS.getNextValue();
        const float mid = 0.5f * (L[i] + R[i]), side = 0.5f * (L[i] - R[i]) * w;
        float l = mid + side, r = mid - side;
        // balance: turning right turns the left down, and the other way
        l *= g * jmin (1.0f, 1.0f - pan); r *= g * jmin (1.0f, 1.0f + pan);
        L[i] = l; R[i] = r;
        const float m = 0.5f * (l + r);
        trackLp += 0.08f * (m - trackLp);
        all += (double) m * m; hi += (double) (m - trackLp) * (m - trackLp);
    }
    trackLevelAll = 0.9f * trackLevelAll + 0.1f * (float) (all / jmax (1, n));
    trackLevelHi = 0.9f * trackLevelHi + 0.1f * (float) (hi / jmax (1, n));
    node.level = jlimit (0.0f, 1.0f, std::sqrt (trackLevelAll) * 3.0f);
    if (trackLevelAll > 1e-9f) node.bright = jlimit (0.0f, 1.0f, std::sqrt (trackLevelHi / trackLevelAll) * 1.6f);
}

void MasterCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    modWheel.process (midi);
    ScopedNoDenormals noDenormals;
    midi.clear();
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2) return;
    const int role = isTrack() ? 1 : 0;
    if (role != lastRole) { lastRole = role; setLatencySamples (role == 1 ? 0 : chain.latency()); }
    if (role == 1) { processTrack (buffer); return; }

    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    if (resetRequested.exchange (false)) { inMeter.reset(); outMeter.reset(); }

    if (state.load() == Listen::listening)
    {
        const int c = capCount.load();
        const int k = jmin (n, (int) capL.size() - c);
        for (int i = 0; i < k; ++i) { capL[(size_t) (c + i)] = L[i]; capR[(size_t) (c + i)] = R[i]; }
        capCount = c + jmax (0, k);
    }
    inMeter.process (L, R, n);
    const int rp = ringPos.load();
    for (int i = 0; i < n; ++i) ringIn[(size_t) ((rp + i) % ringSize)] = 0.5f * (L[i] + R[i]);

    const bool compare = p ("compare") > 0.5f;
    float dryOut[2][4096];
    const int lat = jmax (1, (int) dryL.size());
    const bool keepDry = n <= 4096 && ! dryL.empty();
    if (keepDry)
        for (int i = 0; i < n; ++i)
        {
            const int w = (dryPos + i) % lat;
            dryOut[0][i] = dryL[(size_t) w]; dryOut[1][i] = dryR[(size_t) w];
            dryL[(size_t) w] = L[i]; dryR[(size_t) w] = R[i];
        }
    dryPos = (dryPos + n) % lat;

    chain.process (L, R, n, settings());
    outMeter.process (L, R, n);

    float tp = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        tpL = { tpL[1], tpL[2], tpL[3], L[i] }; tpR = { tpR[1], tpR[2], tpR[3], R[i] };
        tp = jmax (tp, master::interPeak (tpL[0], tpL[1], tpL[2], tpL[3]), master::interPeak (tpR[0], tpR[1], tpR[2], tpR[3]));
        corrLR = corrLR * 0.9999 + (double) L[i] * R[i]; corrLL = corrLL * 0.9999 + (double) L[i] * L[i]; corrRR = corrRR * 0.9999 + (double) R[i] * R[i];
        const int w = (rp + i) % ringSize;
        ringOut[(size_t) w] = 0.5f * (L[i] + R[i]); ringL[(size_t) w] = L[i]; ringR[(size_t) w] = R[i];
    }
    outMeter.notePeak (tp);
    correlation = corrLL * corrRR > 1e-12 ? (float) (corrLR / std::sqrt (corrLL * corrRR)) : 1.0f;
    ringPos = (rp + n) % ringSize;

    const float inST = inMeter.shortTerm(), outST = outMeter.shortTerm();
    if (inST > -70.0f && outST > -70.0f) matchGain.setTargetValue (Decibels::decibelsToGain (jlimit (-24.0f, 24.0f, outST - inST)));
    if (compare && keepDry)
        for (int i = 0; i < n; ++i)
        {
            const float g = matchGain.getNextValue();
            L[i] = jlimit (-1.0f, 1.0f, dryOut[0][i] * g); R[i] = jlimit (-1.0f, 1.0f, dryOut[1][i] * g);
        }
    else matchGain.skip (n);
}

void MasterCatProcessor::getStateInformation (MemoryBlock& dest)
{
    auto st = apvts.copyState();
    st.setProperty ("preset", currentPreset.load(), nullptr);
    st.setProperty ("notes", notes.joinIntoString ("\n"), nullptr);
    String o; for (auto& x : order) o << x.load() << " ";
    st.setProperty ("order", o.trim(), nullptr);
    st.setProperty ("snap", currentSnap.load(), nullptr);
    for (int i = 0; i < 4; ++i)
        if (snaps[(size_t) i].isValid())
        {
            ValueTree s ("SNAP"); s.setProperty ("index", i, nullptr);
            s.addChild (snaps[(size_t) i].createCopy(), -1, nullptr);
            st.addChild (s, -1, nullptr);
        }
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void MasterCatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto st = ValueTree::fromXml (*xml);
        currentPreset = (int) st.getProperty ("preset", -1);
        notes = StringArray::fromLines (st.getProperty ("notes", "").toString());
        notes.removeEmptyStrings();
        const auto o = StringArray::fromTokens (st.getProperty ("order", "0 1 2 3 4 5").toString(), " ", "");
        for (int k = 0; k < 6 && k < o.size(); ++k) order[(size_t) k] = jlimit (0, 5, o[k].getIntValue());
        currentSnap = (int) st.getProperty ("snap", -1);
        for (auto& s : snaps) s = {};
        for (int c = st.getNumChildren(); --c >= 0;)
            if (st.getChild (c).hasType ("SNAP"))
            {
                const int i = st.getChild (c).getProperty ("index");
                if (isPositiveAndBelow (i, 4) && st.getChild (c).getNumChildren() > 0) snaps[(size_t) i] = st.getChild (c).getChild (0).createCopy();
                st.removeChild (c, nullptr);
            }
        for (auto id : { "preset", "notes", "order", "snap" }) st.removeProperty (id, nullptr);
        apvts.replaceState (st);
    }
}

AudioProcessorEditor* MasterCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<MasterCatEditor> (*this), "Master-Cat");
}

#ifndef MASTER_CHECK
AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<MasterCatProcessor>();
}
#endif
