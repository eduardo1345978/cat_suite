#include "ProEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include "BendRange.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

using namespace juce;

#ifndef GRAINCAT_INSTRUMENT
 #define GRAINCAT_INSTRUMENT 0
#endif

AudioProcessorValueTreeState::ParameterLayout GrainCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    cat::addBendRange (layout);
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
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "pmode", 1 }, "Pitch Mode", StringArray { "Free", "Octaves", "Octaves + Fifths", "Scale" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", StringArray { "Major", "Minor", "Pentatonic", "Dorian", "Japanese", "Whole Tone" }, 1));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "sync", 1 }, "Sync", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "division", 1 }, "Grid", StringArray { "1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32" }, 3));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "keys", 1 }, "Keys", GRAINCAT_INSTRUMENT != 0));
    f ("release",  "Release",      0.02f, 6.0f,  0.8f,  0.4f, sec);
    f ("space",    "Space",        0.0f, 1.0f,   0.0f,  1.0f, pct);
    f ("spacesize","Space Size",   0.0f, 1.0f,   0.75f, 1.0f, pct);
    for (int k = 1; k <= 2; ++k)
    {
        const String n (k);
        f (("lfo" + n + "rate").toRawUTF8(), ("Move " + n + " Rate").toRawUTF8(), 0.01f, 12.0f, k == 1 ? 0.07f : 0.5f, 0.3f, [] (float v) { return v < 1.0f ? String (v, 2) + " Hz" : String (v, 1) + " Hz"; });
        f (("lfo" + n + "depth").toRawUTF8(), ("Move " + n + " Depth").toRawUTF8(), 0.0f, 1.0f, 0.0f, 1.0f, [] (float v) { return String (roundToInt (v * 100.0f)) + " %"; });
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfo" + n + "target", 1 }, "Move " + n + " Target", lfoTargets(), k == 1 ? 1 : 2));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "lfo" + n + "shape", 1 }, "Move " + n + " Shape", StringArray { "Sine", "Triangle", "Drift", "Steps" }, k == 1 ? 2 : 0));
    }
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

const StringArray& GrainCatProcessor::lfoTargets()
{
    static const StringArray t { "Position", "Size", "Density", "Spray", "Pitch", "Spread", "Reverse", "Width", "Tone", "Feedback", "Dry / Wet", "Space" };
    return t;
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
        { "Wandering Cloud",    "MOVE",    { {"density",28},{"size",0.3f},{"position",1.5f},{"spray",0.5f},{"width",1.0f},{"window",0.1f},{"space",0.4f},{"mix",0.75f},{"lfo1depth",0.7f},{"lfo1target",0},{"lfo1rate",0.05f},{"lfo1shape",2},{"lfo2depth",0.4f},{"lfo2target",1},{"lfo2rate",0.13f} } },
        { "Breathing Pad",      "MOVE",    { {"density",40},{"size",0.45f},{"position",0.6f},{"spray",0.6f},{"pspread",12},{"pmode",1},{"width",1.0f},{"window",0.0f},{"space",0.6f},{"mix",0.85f},{"lfo1depth",0.5f},{"lfo1target",2},{"lfo1rate",0.1f},{"lfo1shape",0},{"lfo2depth",0.35f},{"lfo2target",8},{"lfo2rate",0.06f},{"lfo2shape",2} } },
        { "Scale Sparkles",     "PITCH",   { {"density",24},{"size",0.09f},{"position",0.7f},{"spray",1.0f},{"pspread",19},{"pmode",3},{"scale",2},{"width",1.0f},{"window",0.5f},{"space",0.55f},{"mix",0.7f},{"lfo1depth",0.4f},{"lfo1target",3},{"lfo1rate",0.2f},{"lfo1shape",3} } },
        { "Dorian Mist",        "PITCH",   { {"density",32},{"size",0.35f},{"position",1.2f},{"spray",0.9f},{"pspread",14},{"pmode",3},{"scale",3},{"width",1.0f},{"window",0.05f},{"tone",0.7f},{"space",0.7f},{"spacesize",0.95f},{"mix",0.85f} } },
        { "16th Chop",          "RHYTHM",  { {"density",16},{"size",0.09f},{"position",0.5f},{"spray",0.0f},{"sync",1},{"division",3},{"window",0.9f},{"width",0.6f},{"mix",0.8f},{"lfo1depth",0.6f},{"lfo1target",0},{"lfo1rate",0.5f},{"lfo1shape",3} } },
        { "Triplet Stars",      "RHYTHM",  { {"density",24},{"size",0.12f},{"position",1.0f},{"spray",0.8f},{"pspread",12},{"pmode",1},{"sync",1},{"division",2},{"reverse",0.3f},{"window",0.6f},{"width",1.0f},{"space",0.5f},{"mix",0.7f} } },
        { "Granular Keys",      "KEYS",    { {"density",45},{"size",0.25f},{"position",0.8f},{"spray",0.7f},{"keys",1},{"release",1.5f},{"width",1.0f},{"window",0.1f},{"space",0.5f},{"mix",1.0f},{"lfo1depth",0.3f},{"lfo1target",0},{"lfo1rate",0.08f},{"lfo1shape",2} } },
        { "Frozen Keys",        "KEYS",    { {"density",50},{"size",0.4f},{"position",0.6f},{"spray",0.5f},{"keys",1},{"freeze",1},{"release",3.0f},{"pspread",12},{"pmode",1},{"width",1.0f},{"window",0.0f},{"space",0.7f},{"spacesize",0.9f},{"mix",1.0f} } },
        { "Cathedral",          "SPACE",   { {"density",30},{"size",0.5f},{"position",1.0f},{"spray",1.0f},{"pspread",12},{"pmode",2},{"width",1.0f},{"window",0.0f},{"feedback",0.3f},{"tone",0.6f},{"space",0.9f},{"spacesize",1.0f},{"mix",0.8f},{"lfo1depth",0.5f},{"lfo1target",0},{"lfo1rate",0.03f},{"lfo1shape",2} } },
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
    set ("space", rnd.nextFloat() < 0.6f ? rnd.nextFloat() * 0.8f : 0.0f);
    set ("lfo1depth", rnd.nextFloat() * 0.7f); set ("lfo1target", (float) rnd.nextInt (12)); set ("lfo1rate", 0.02f + rnd.nextFloat() * rnd.nextFloat() * 2.0f); set ("lfo1shape", (float) rnd.nextInt (4));
    set ("lfo2depth", rnd.nextFloat() < 0.5f ? rnd.nextFloat() * 0.5f : 0.0f); set ("lfo2target", (float) rnd.nextInt (12)); set ("lfo2rate", 0.02f + rnd.nextFloat() * 3.0f); set ("lfo2shape", (float) rnd.nextInt (4));
    currentPreset.store (-1);
}

GrainCatProcessor::GrainCatProcessor()
   #if GRAINCAT_INSTRUMENT
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
   #else
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true).withOutput ("Output", AudioChannelSet::stereo(), true)),
   #endif
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            refs[r->getParameterID().toStdString()] = apvts.getRawParameterValue (r->getParameterID());
}

bool GrainCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
   #if GRAINCAT_INSTRUMENT
    return out == AudioChannelSet::stereo() || out == AudioChannelSet::mono();
   #endif
    return (out == AudioChannelSet::stereo() || out == AudioChannelSet::mono()) && (in == out || in == AudioChannelSet::mono());
}

float GrainCatProcessor::p (const char* id) const { const auto it = refs.find (id); return it != refs.end() ? it->second->load() : 0.0f; }

void GrainCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    String path; { const ScopedLock sl (sampleLock); path = samplePath; }
    if (path.isNotEmpty() && loadSampleFile (File (path))) return;   // the memory is new: put the sample back in
    if (isInstrument()) loadBuiltIn();
}

bool GrainCatProcessor::loadSampleFile (const File& f)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (f));
    if (rd == nullptr || rd->sampleRate <= 0) return false;
    const int len = (int) jmin ((int64) (rd->sampleRate * grain::memorySeconds), rd->lengthInSamples);
    AudioBuffer<float> buf (2, jmax (1, len));
    rd->read (&buf, 0, len, 0, true, true);
    engine.loadSample (buf, rd->sampleRate);
    { const ScopedLock sl (sampleLock); samplePath = f.getFullPathName(); }
    return true;
}

void GrainCatProcessor::clearSampleFile()
{
    { const ScopedLock sl (sampleLock); samplePath.clear(); }
    if (isInstrument()) loadBuiltIn(); else engine.clearSample();
}

bool GrainCatProcessor::isInstrument() { return GRAINCAT_INSTRUMENT != 0; }

/** The instrument's own sound when no sample is loaded: 8 s of a soft, slowly moving tone at C4 (so C4 = its own pitch):
    a few detuned saw-like voices through a gentle filter, with a fifth and an octave fading in and out. */
void GrainCatProcessor::loadBuiltIn()
{
    const double rate = 48000.0;
    const int n = (int) (rate * grain::memorySeconds);
    AudioBuffer<float> buf (2, n);
    const double f0 = 261.6256;
    const double ratios[] { 1.0, 1.0037, 0.9968, 2.0, 1.4983, 0.5 };
    double ph[2][6] {};
    float lp[2] {};
    Random rnd (11);
    for (int c = 0; c < 2; ++c) for (auto& p : ph[c]) p = rnd.nextDouble();
    for (int i = 0; i < n; ++i)
    {
        const double t = i / rate;
        const float fifth = (float) (0.5 - 0.5 * std::cos (t * 0.9)), oct = (float) (0.5 - 0.5 * std::cos (t * 0.55 + 1.0));
        const float gains[] { 0.5f, 0.4f, 0.4f, 0.22f * oct, 0.25f * fifth, 0.3f };
        const float cut = 0.04f + 0.05f * (float) (0.5 + 0.5 * std::sin (t * 0.7));
        for (int c = 0; c < 2; ++c)
        {
            float s = 0.0f;
            for (int k = 0; k < 6; ++k)
            {
                ph[c][k] += f0 * ratios[k] * (1.0 + (c == 0 ? -0.0015 : 0.0015) * (k % 3)) / rate;
                ph[c][k] -= std::floor (ph[c][k]);
                // a softened saw: the first 6 harmonics only, so it stays warm
                float saw = 0.0f;
                for (int h = 1; h <= 6; ++h) saw += std::sin ((float) (ph[c][k] * h) * MathConstants<float>::twoPi) / (float) h;
                s += saw * gains[k];
            }
            lp[c] += (s - lp[c]) * cut * 4.0f;
            buf.setSample (c, i, 0.25f * (lp[c] * 0.7f + s * 0.3f));
        }
    }
    // fade the loop's seam so the grains never hit a click
    const int fade = (int) (0.05 * rate);
    for (int c = 0; c < 2; ++c) { buf.applyGainRamp (c, 0, fade, 0.0f, 1.0f); buf.applyGainRamp (c, n - fade, fade, 1.0f, 0.0f); }
    engine.loadSample (buf, rate);
}

/** The LFO's value now (-1..1). Drift glides between random points, Steps jumps between them. */
float GrainCatProcessor::lfoShape (int k, int shape, bool wrapped)
{
    if (wrapped) { lfoFrom[k] = lfoTo[k]; lfoTo[k] = lfoRnd.nextFloat() * 2.0f - 1.0f; lfoHeld[k] = lfoTo[k]; }
    const float ph = (float) lfoPhase[k];
    switch (shape)
    {
        case 0:  return std::sin (ph * MathConstants<float>::twoPi);
        case 1:  return 1.0f - 4.0f * std::abs (ph - 0.5f);
        case 2:  { const float t = ph * ph * (3.0f - 2.0f * ph); return lfoFrom[k] + (lfoTo[k] - lfoFrom[k]) * t; }
        default: return lfoHeld[k];
    }
}

/** A parameter's value with the LFOs added on its 0..1 scale (so "50 %" moves the same amount on any knob). */
float GrainCatProcessor::modulated (const char* id, float moveNorm)
{
    auto* r = apvts.getParameter (id);
    if (r == nullptr || moveNorm == 0.0f) return p (id);
    const auto& range = r->getNormalisableRange();
    const float n = jlimit (0.0f, 1.0f, range.convertTo0to1 (p (id)) + moveNorm);
    return range.convertFrom0to1 (n);
}

void GrainCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    sustainPedal.process (midi);
    modWheel.process (midi);
    ScopedNoDenormals noDenormals;
    if (isInstrument()) buffer.clear();   // nothing comes in: the grains are the whole sound
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOn()) engine.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff()) engine.noteOff (msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) engine.allNotesOff();
        else if (msg.isPitchWheel()) engine.pitchBend (cat::bendRangeSemis (apvts) * (float) (msg.getPitchWheelValue() - 8192) / 8192.0f);
    }
    midi.clear();
    // MOVE: advance both LFOs by one block and collect how far each target is pushed
    static const char* ids[] { "position", "size", "density", "spray", "pitch", "pspread", "reverse", "width", "tone", "feedback", "mix", "space" };
    float push[12] {};
    const double blockSecs = buffer.getNumSamples() / jmax (1.0, getSampleRate());
    for (int k = 0; k < 2; ++k)
    {
        const String n (k + 1);
        lfoPhase[k] += p (("lfo" + n + "rate").toRawUTF8()) * blockSecs;
        const bool wrapped = lfoPhase[k] >= 1.0;
        lfoPhase[k] -= std::floor (lfoPhase[k]);
        const float v = lfoShape (k, roundToInt (p (("lfo" + n + "shape").toRawUTF8())), wrapped);
        lfoValue[(size_t) k].store (v);
        const float depth = p (("lfo" + n + "depth").toRawUTF8());
        push[jlimit (0, 11, roundToInt (p (("lfo" + n + "target").toRawUTF8())))] += 0.5f * depth * v;
    }
    for (int t = 0; t < 12; ++t)
    {
        float shown = -1.0f;
        if (push[t] != 0.0f)
            if (auto* r = apvts.getParameter (ids[t])) shown = r->getNormalisableRange().convertTo0to1 (modulated (ids[t], push[t]));
        movedTo[(size_t) t].store (shown);
    }
    auto m = [&] (int t) { return modulated (ids[t], push[t]); };
    if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() > 1) buffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
    grain::Settings s;
    s.position = m (0); s.size = m (1); s.density = m (2); s.spray = m (3);
    s.pitch = m (4); s.pitchSpread = m (5); s.pitchMode = roundToInt (p ("pmode")); s.scale = roundToInt (p ("scale"));
    s.reverse = m (6); s.width = m (7); s.window = p ("window"); s.freeze = p ("freeze") > 0.5f;
    s.tone = m (8); s.feedback = m (9); s.mix = m (10); s.level = p ("level");
    s.space = m (11); s.spaceSize = p ("spacesize");
    s.keys = isInstrument() || p ("keys") > 0.5f; s.release = p ("release");
    if (isInstrument()) s.mix = 1.0f;
    static const float divs[] { 1.0f, 0.5f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f, 0.125f };
    s.sync = p ("sync") > 0.5f; s.division = divs[jlimit (0, 5, roundToInt (p ("division")))];
    s.bpm = 120.0; s.ppq = -1.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) s.bpm = *b;
            if (pos->getIsPlaying()) if (auto q = pos->getPpqPosition()) s.ppq = *q;
        }
    engine.setSettings (s);
    engine.process (buffer);
}

void GrainCatProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root ("GRAINCAT");
    root.setProperty ("preset", currentPreset.load(), nullptr);
    { const ScopedLock sl (sampleLock); if (samplePath.isNotEmpty()) root.setProperty ("sample", samplePath, nullptr); }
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
        if (const String path = root.getProperty ("sample", String()); path.isNotEmpty() && File (path).existsAsFile()) loadSampleFile (File (path));
        else clearSampleFile();
        const auto params = root.getChildWithName (apvts.state.getType());
        if (params.isValid()) apvts.replaceState (params);
        if (root.getNumChildren() > 1) midiLearn.fromValueTree (root.getChild (1));
    }
}

AudioProcessorEditor* GrainCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<GrainCatEditor> (*this), isInstrument() ? "Grain-Cat Keys" : "Grain-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<GrainCatProcessor>();
}
