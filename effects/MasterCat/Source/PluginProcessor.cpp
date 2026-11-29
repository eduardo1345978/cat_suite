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
}

AudioProcessorValueTreeState::ParameterLayout MasterCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto toggle = [&l] (const char* id, const char* name, bool def) { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto freq = [&l] (const char* id, const char* name, float lo, float hi, float def) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, freqRange (lo, hi), def, hz())); };
    auto gain = [&l] (const char* id, const char* name, float lo, float hi, float def) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, 0.01f), def, db())); };
    auto amount = [&l] (const char* id, const char* name, float def) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, percent())); };

    // the assistant
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "style", 1 }, "Style", master::styleNames(), 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "target", 1 }, "Target", master::targetNames(), 0));
    amount ("amount", "Amount", 1.0f);
    toggle ("compare", "Compare (original, same loudness)", false);
    // EQ
    toggle ("eqOn", "EQ On", true);
    freq ("hpFreq", "Low Cut", 15.0f, 120.0f, 22.0f);
    freq ("lsFreq", "Low Shelf Freq", 40.0f, 250.0f, 90.0f);     gain ("lsGain", "Low Shelf", -6.0f, 6.0f, 0.0f);
    freq ("b1Freq", "Low Mid Freq", 150.0f, 900.0f, 400.0f);     gain ("b1Gain", "Low Mid", -6.0f, 6.0f, 0.0f);
    freq ("b2Freq", "Mid Freq", 700.0f, 4000.0f, 1800.0f);       gain ("b2Gain", "Mid", -6.0f, 6.0f, 0.0f);
    freq ("b3Freq", "High Mid Freq", 2000.0f, 9000.0f, 5000.0f); gain ("b3Gain", "High Mid", -6.0f, 6.0f, 0.0f);
    freq ("hsFreq", "High Shelf Freq", 5000.0f, 18000.0f, 12000.0f); gain ("hsGain", "High Shelf", -6.0f, 6.0f, 0.0f);
    // dynamics
    toggle ("dynOn", "Dynamics On", true);
    freq ("xLow", "Low / Mid Split", 60.0f, 400.0f, 150.0f);
    freq ("xHigh", "Mid / High Split", 1000.0f, 8000.0f, 3000.0f);
    gain ("thLow", "Low Threshold", -50.0f, 0.0f, -18.0f);
    gain ("thMid", "Mid Threshold", -50.0f, 0.0f, -20.0f);
    gain ("thHigh", "High Threshold", -50.0f, 0.0f, -22.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "ratio", 1 }, "Ratio", NormalisableRange<float> (1.0f, 6.0f, 0.01f, 0.6f), 2.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + ":1"; })));
    amount ("speed", "Speed", 0.5f);
    // saturation, stereo
    toggle ("satOn", "Saturation On", true);
    amount ("sat", "Saturation", 0.1f);
    toggle ("stereoOn", "Stereo On", true);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 }, "Width", NormalisableRange<float> (0.0f, 2.0f), 1.0f, percent()));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "monoBass", 1 }, "Mono Bass", NormalisableRange<float> (0.0f, 300.0f), 120.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 20.0f ? String ("off") : "< " + String (roundToInt (v)) + " Hz"; })));
    // limiter
    toggle ("limOn", "Limiter On", true);
    gain ("gain", "Gain (loudness)", 0.0f, 24.0f, 4.0f);
    gain ("ceiling", "Ceiling", -3.0f, 0.0f, -1.0f);
    amount ("release", "Release", 0.4f);
    return l;
}

const std::vector<MasterCatProcessor::Preset>& MasterCatProcessor::presets()
{
    static const std::vector<Preset> list {
        { "Start Here (gentle)",   {} },
        { "Balanced Polish",       { { "lsGain", 1.0f }, { "b1Gain", -0.8f }, { "b3Gain", 0.6f }, { "hsGain", 1.2f }, { "width", 1.05f } } },
        { "EDM / Club Punch",      { { "style", 1 }, { "target", 1 }, { "lsGain", 1.5f }, { "b1Gain", -1.5f }, { "hsGain", 1.5f }, { "ratio", 3.0f }, { "speed", 0.6f }, { "sat", 0.15f }, { "width", 1.12f }, { "monoBass", 140.0f }, { "gain", 8.0f } } },
        { "Hip-hop Weight",        { { "style", 2 }, { "lsFreq", 70.0f }, { "lsGain", 2.0f }, { "b1Gain", -1.0f }, { "b3Gain", 0.5f }, { "ratio", 2.5f }, { "sat", 0.2f }, { "monoBass", 150.0f }, { "gain", 6.0f } } },
        { "Rock Glue",             { { "style", 3 }, { "b1Gain", -0.6f }, { "b2Gain", 0.8f }, { "b3Gain", 0.8f }, { "ratio", 2.5f }, { "speed", 0.55f }, { "sat", 0.25f }, { "gain", 6.0f } } },
        { "Lo-fi Warmth",          { { "style", 4 }, { "lsGain", 1.0f }, { "hsGain", -2.5f }, { "hsFreq", 9000.0f }, { "sat", 0.4f }, { "speed", 0.3f }, { "width", 0.95f } } },
        { "Acoustic Clarity",      { { "style", 5 }, { "target", 2 }, { "hpFreq", 40.0f }, { "b1Gain", -1.0f }, { "b3Gain", 0.8f }, { "hsGain", 1.5f }, { "ratio", 1.8f }, { "sat", 0.05f }, { "gain", 3.0f } } },
        { "Ambient Space",         { { "style", 6 }, { "target", 2 }, { "hsGain", 1.5f }, { "ratio", 1.5f }, { "speed", 0.3f }, { "sat", 0.05f }, { "width", 1.25f }, { "monoBass", 90.0f }, { "gain", 3.0f } } },
        { "Loud & Proud",          { { "target", 1 }, { "ratio", 3.5f }, { "thLow", -22.0f }, { "thMid", -24.0f }, { "thHigh", -26.0f }, { "sat", 0.2f }, { "gain", 10.0f }, { "release", 0.25f } } },
        { "Warm Tape",             { { "lsGain", 0.8f }, { "hsGain", -1.0f }, { "sat", 0.5f }, { "ratio", 1.8f } } },
        { "Wide & Airy",           { { "hsGain", 2.0f }, { "b3Gain", 0.8f }, { "width", 1.3f } } },
        { "Just Limit",            { { "eqOn", 0.0f }, { "dynOn", 0.0f }, { "satOn", 0.0f }, { "stereoOn", 0.0f } } },
    };
    return list;
}

void MasterCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    currentPreset = index;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "compare") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

const String MasterCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? String (presets()[(size_t) i].name) : String();
}

MasterCatProcessor::MasterCatProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MasterCat", createLayout())
{
    applyPreset (0);
}

MasterCatProcessor::~MasterCatProcessor()
{
    if (worker != nullptr && worker->joinable()) worker->join();
}

bool MasterCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == AudioChannelSet::stereo() && layouts.getMainInputChannelSet() == AudioChannelSet::stereo();
}

void MasterCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    chain.prepare (sr, samplesPerBlock);
    setLatencySamples (chain.latency());
    inMeter.prepare (sr); outMeter.prepare (sr);
    if (state.load() != Listen::thinking)
    {
        capL.assign ((size_t) (sr * 20.0), 0.0f); capR.assign ((size_t) (sr * 20.0), 0.0f);
        capCount = 0;
        if (state.load() == Listen::listening) state = Listen::idle;
    }
    dryL.assign ((size_t) chain.latency(), 0.0f); dryR.assign ((size_t) chain.latency(), 0.0f); dryPos = 0;
    matchGain.reset (sr, 0.3); matchGain.setCurrentAndTargetValue (1.0f);
}

master::ChainSettings MasterCatProcessor::settings() const
{
    master::ChainSettings s;
    s.eqOn = p ("eqOn") > 0.5f; s.dynOn = p ("dynOn") > 0.5f; s.satOn = p ("satOn") > 0.5f; s.stereoOn = p ("stereoOn") > 0.5f; s.limOn = p ("limOn") > 0.5f;
    s.hpFreq = p ("hpFreq");
    s.lsFreq = p ("lsFreq"); s.lsGain = p ("lsGain"); s.b1Freq = p ("b1Freq"); s.b1Gain = p ("b1Gain");
    s.b2Freq = p ("b2Freq"); s.b2Gain = p ("b2Gain"); s.b3Freq = p ("b3Freq"); s.b3Gain = p ("b3Gain");
    s.hsFreq = p ("hsFreq"); s.hsGain = p ("hsGain");
    s.xLow = p ("xLow"); s.xHigh = p ("xHigh"); s.thLow = p ("thLow"); s.thMid = p ("thMid"); s.thHigh = p ("thHigh");
    s.ratio = p ("ratio"); s.speed = p ("speed"); s.sat = p ("sat"); s.width = p ("width"); s.monoBass = p ("monoBass");
    s.gainDb = p ("gain"); s.ceilingDb = p ("ceiling"); s.release = p ("release"); s.amount = p ("amount");
    return s;
}

void MasterCatProcessor::applySettings (const master::ChainSettings& s)
{
    auto set = [this] (const char* id, float v) { if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
    set ("eqOn", 1); set ("dynOn", 1); set ("satOn", 1); set ("stereoOn", 1); set ("limOn", 1);
    set ("hpFreq", s.hpFreq); set ("lsFreq", s.lsFreq); set ("lsGain", s.lsGain); set ("b1Freq", s.b1Freq); set ("b1Gain", s.b1Gain);
    set ("b2Freq", s.b2Freq); set ("b2Gain", s.b2Gain); set ("b3Freq", s.b3Freq); set ("b3Gain", s.b3Gain); set ("hsFreq", s.hsFreq); set ("hsGain", s.hsGain);
    set ("xLow", s.xLow); set ("xHigh", s.xHigh); set ("thLow", s.thLow); set ("thMid", s.thMid); set ("thHigh", s.thHigh);
    set ("ratio", s.ratio); set ("speed", s.speed); set ("sat", s.sat); set ("width", s.width); set ("monoBass", s.monoBass);
    set ("gain", s.gainDb); set ("ceiling", s.ceilingDb); set ("release", s.release); set ("amount", 1.0f);
    currentPreset = -1;
}

float MasterCatProcessor::target() const { return master::targetLufs (roundToInt (p ("target")), 0.0f); }

bool MasterCatProcessor::matchLoudness()
{
    const float now = outMeter.integrated();
    if (now < -60.0f) return false;
    auto* prm = apvts.getParameter ("gain");
    const float g = jlimit (0.0f, 24.0f, p ("gain") + (target() - now));
    prm->setValueNotifyingHost (prm->convertTo0to1 (g));
    resetMeters();
    return true;
}

//==============================================================================
void MasterCatProcessor::listenButton()
{
    if (state.load() == Listen::idle) { capCount = 0; notes.clear(); state = Listen::listening; return; }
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
    // (the worker gets its own copy of what was heard; the audio thread no longer writes there)
    worker = std::make_unique<std::thread> ([this, n, style, t,
                                             l = std::vector<float> (capL.begin(), capL.begin() + n),
                                             r = std::vector<float> (capR.begin(), capR.begin() + n), rate = sr]
    {
        pending = master::analyse (l, r, rate, style, t);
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
        lastSuggestion = pending;
        hasSuggestion = true;
        notes = pending.notes;
        if (pending.outLufs > -60.0f) applySettings (pending.s);
        resetMeters();
        state = Listen::idle;
    }
}

//==============================================================================
void MasterCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    midi.clear();
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2) return;
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    if (resetRequested.exchange (false)) { inMeter.reset(); outMeter.reset(); }

    // the assistant listens to the mix as it comes in
    if (state.load() == Listen::listening)
    {
        int c = capCount.load();
        const int k = jmin (n, (int) capL.size() - c);
        for (int i = 0; i < k; ++i) { capL[(size_t) (c + i)] = L[i]; capR[(size_t) (c + i)] = R[i]; }
        capCount = c + jmax (0, k);
    }
    inMeter.process (L, R, n);
    int rp = ringPos.load();
    for (int i = 0; i < n; ++i) ringIn[(size_t) ((rp + i) % ringSize)] = 0.5f * (L[i] + R[i]);

    // keep the original (as late as the chain) for COMPARE
    const bool compare = p ("compare") > 0.5f;
    std::vector<float>* dry[2] = { &dryL, &dryR };
    float dryOut[2][4096];
    const int lat = (int) dryL.size();
    const bool keepDry = n <= 4096;
    if (keepDry)
        for (int i = 0; i < n; ++i)
        {
            const int w = (dryPos + i) % lat;
            dryOut[0][i] = (*dry[0])[(size_t) w]; dryOut[1][i] = (*dry[1])[(size_t) w];
            (*dry[0])[(size_t) w] = L[i]; (*dry[1])[(size_t) w] = R[i];
        }
    dryPos = (dryPos + n) % lat;

    chain.process (L, R, n, settings());
    outMeter.process (L, R, n);

    // true peak, correlation, the analyser
    float tp = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        tpL = { tpL[1], tpL[2], tpL[3], L[i] }; tpR = { tpR[1], tpR[2], tpR[3], R[i] };
        tp = jmax (tp, master::interPeak (tpL[0], tpL[1], tpL[2], tpL[3]), master::interPeak (tpR[0], tpR[1], tpR[2], tpR[3]));
        corrLR = corrLR * 0.9999 + (double) L[i] * R[i]; corrLL = corrLL * 0.9999 + (double) L[i] * L[i]; corrRR = corrRR * 0.9999 + (double) R[i] * R[i];
        ringOut[(size_t) ((rp + i) % ringSize)] = 0.5f * (L[i] + R[i]);
    }
    outMeter.notePeak (tp);
    correlation = corrLL * corrRR > 1e-12 ? (float) (corrLR / std::sqrt (corrLL * corrRR)) : 1.0f;
    ringPos = (rp + n) % ringSize;

    // COMPARE: the original, turned up to the same loudness as the master (so the ears judge the sound, not the volume)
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
        st.removeProperty ("preset", nullptr);
        st.removeProperty ("notes", nullptr);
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
