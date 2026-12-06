#include "ProEditor.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"

using namespace juce;
using namespace freak;

namespace
{
    StringArray modTargets()
    {
        StringArray t { "Off" };
        for (auto& c : controls()) if (String (c.id) != "type") t.add (c.name);
        return t;
    }
    // modulator target index (1..17) -> control index (skips the oscillator type)
    int targetToControl (int t) { return t <= 0 ? -1 : t; }
}

String FreakCatProcessor::modTargetName (int i) { return modTargets()[i]; }

AudioProcessorValueTreeState::ParameterLayout FreakCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (auto& c : controls())
    {
        if (String (c.id) == "type")
        {
            layout.add (std::make_unique<AudioParameterChoice> (ParameterID { c.id, 1 }, c.name, typeNames(), 0));
            continue;
        }
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { c.id, 1 }, c.name, NormalisableRange<float> (0.0f, 1.0f), c.def,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 127.0f)); })));
    }
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "channel", 1 }, "MIDI Channel", 1, 16, 1));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "thru", 1 }, "Notes Through", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "morphon", 1 }, "Morph On", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "morph", 1 }, "Morph", NormalisableRange<float> (0.0f, 1.0f), 0.0f,
                    AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 0.02f ? String ("A") : v > 0.98f ? String ("B") : String (roundToInt (v * 100.0f)) + " %"; })));
    for (int m = 1; m <= 3; ++m)
    {
        const String n (m);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "m" + n + "tgt", 1 }, "Mod " + n + " Target", modTargets(), m == 1 ? 2 : 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "m" + n + "shape", 1 }, "Mod " + n + " Shape", StringArray { "Sine", "Triangle", "Drift", "Steps" }, 2));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "m" + n + "rate", 1 }, "Mod " + n + " Rate", NormalisableRange<float> (0.01f, 8.0f, 0.0f, 0.3f), 0.15f,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 1.0f ? String (1.0f / v, 1) + " s" : String (v, 2) + " Hz"; })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "m" + n + "depth", 1 }, "Mod " + n + " Depth", NormalisableRange<float> (-1.0f, 1.0f), m == 1 ? 0.0f : 0.0f,
                        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })));
    }
    return layout;
}

//==============================================================================
// Starting points (what the MicroFreak itself sounds like depends on its own patch: these set its main controls)
const std::vector<FreakCatProcessor::Preset>& FreakCatProcessor::presets()
{
    static const std::vector<Preset> list {
        { "Init",            "INIT",    { } },
        { "Deep Bass",       "BASS",    { {"type",13},{"wave",0.3f},{"timbre",0.4f},{"shape",0.3f},{"cutoff",0.35f},{"reso",0.35f},{"fenv",0.6f},{"attack",0.0f},{"decay",0.35f},{"sustain",0.5f},{"glide",0.1f} } },
        { "Acid Line",       "BASS",    { {"type",0},{"wave",0.0f},{"cutoff",0.25f},{"reso",0.8f},{"fenv",0.8f},{"attack",0.0f},{"decay",0.25f},{"sustain",0.2f},{"glide",0.2f},{"spice",0.3f} } },
        { "Glass Pluck",     "PLUCK",   { {"type",11},{"wave",0.6f},{"timbre",0.7f},{"shape",0.4f},{"cutoff",0.8f},{"reso",0.1f},{"fenv",0.4f},{"attack",0.0f},{"decay",0.3f},{"sustain",0.0f} } },
        { "String Pluck",    "PLUCK",   { {"type",4},{"wave",0.5f},{"timbre",0.6f},{"shape",0.5f},{"cutoff",0.75f},{"fenv",0.3f},{"decay",0.45f},{"sustain",0.0f} } },
        { "Ambient Pad",     "PAD",     { {"type",1},{"wave",0.5f},{"timbre",0.6f},{"shape",0.7f},{"cutoff",0.55f},{"reso",0.15f},{"fenv",0.2f},{"attack",0.6f},{"decay",0.6f},{"sustain",0.85f},
                                          {"m1tgt",2},{"m1shape",2},{"m1rate",0.08f},{"m1depth",0.35f},{"m2tgt",4},{"m2shape",0},{"m2rate",0.05f},{"m2depth",0.2f} } },
        { "Grain Cloud",     "PAD",     { {"type",19},{"wave",0.5f},{"timbre",0.5f},{"shape",0.6f},{"cutoff",0.7f},{"attack",0.5f},{"sustain",0.9f},
                                          {"m1tgt",1},{"m1shape",2},{"m1rate",0.1f},{"m1depth",0.4f},{"m2tgt",3},{"m2shape",2},{"m2rate",0.07f},{"m2depth",0.3f} } },
        { "Talking Robot",   "LEAD",    { {"type",10},{"wave",0.4f},{"timbre",0.5f},{"shape",0.3f},{"cutoff",0.75f},{"decay",0.4f},{"sustain",0.6f},
                                          {"m1tgt",3},{"m1shape",3},{"m1rate",2.0f},{"m1depth",0.6f} } },
        { "Breathing Wavetable","PAD",  { {"type",2},{"wave",0.3f},{"timbre",0.5f},{"cutoff",0.5f},{"reso",0.25f},{"attack",0.4f},{"sustain",0.8f},
                                          {"m1tgt",1},{"m1shape",0},{"m1rate",0.12f},{"m1depth",0.5f},{"m2tgt",4},{"m2shape",1},{"m2rate",0.2f},{"m2depth",0.25f},{"m3tgt",17},{"m3shape",2},{"m3rate",0.05f},{"m3depth",0.3f} } },
        { "FM Bells",        "KEYS",    { {"type",7},{"wave",0.6f},{"timbre",0.35f},{"shape",0.5f},{"cutoff",0.85f},{"fenv",0.2f},{"decay",0.55f},{"sustain",0.1f} } },
    };
    return list;
}

int FreakCatProcessor::getNumPrograms() { return (int) presets().size(); }
const String FreakCatProcessor::getProgramName (int i) { return isPositiveAndBelow (i, getNumPrograms()) ? String (presets()[(size_t) i].name) : String(); }

void FreakCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            if (r->getParameterID() != "channel" && r->getParameterID() != "thru")
                r->setValueNotifyingHost (r->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values)
        if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v));
    currentPreset.store (index);
}

//==============================================================================
FreakCatProcessor::FreakCatProcessor()
    : AudioProcessor (BusesProperties()
#if CAT_INSTRUMENT_MODE && ! JucePlugin_IsMidiEffect
                          .withOutput ("Output", AudioChannelSet::stereo(), true)   // silent: Cubase loads MIDI Cats as instruments
#endif
                      ),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*> (prm))
            refs[r->getParameterID().toStdString()] = apvts.getRawParameterValue (r->getParameterID());
    for (int i = 0; i < numControls; ++i)
    {
        lastSent[(size_t) i].store (-1);
        incoming[(size_t) i].store (-1);
        snapA[(size_t) i].store (controlValue (i));
        snapB[(size_t) i].store (controlValue (i));
    }
    startTimerHz (30);
}

bool FreakCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
#if JucePlugin_IsMidiEffect
    ignoreUnused (layouts);
    return true;
#else
    if (! layouts.getMainInputChannelSet().isDisabled()) return false;
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::stereo() || out == AudioChannelSet::mono() || out.isDisabled();
#endif
}

float FreakCatProcessor::p (const char* id) const
{
    const auto it = refs.find (id);
    return it != refs.end() ? it->second->load() : 0.0f;
}

/** 0..1 value of control i (the oscillator type as its CC value / 127). */
float FreakCatProcessor::controlValue (int i) const
{
    const auto& c = controls()[(size_t) i];
    if (String (c.id) == "type") return (float) typeToCc (roundToInt (p ("type"))) / 127.0f;
    return p (c.id);
}

void FreakCatProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate > 0 ? sampleRate : 48000.0;
    sinceSent.fill (1 << 20);
    handHold.fill (0);
    sendAllRequest.store (true);
}

void FreakCatProcessor::setMorph (bool b)
{
    for (int i = 0; i < numControls; ++i) (b ? snapB : snapA)[(size_t) i].store (controlValue (i));
}

void FreakCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    buffer.clear();
    const int n = buffer.getNumSamples();
    const int channel = jlimit (1, 16, roundToInt (p ("channel")));
    const bool thru = p ("thru") > 0.5f;

    // 1) what comes in: the MicroFreak's own knobs (its CCs) go to the screen; notes go through (or not)
    MidiBuffer out;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isController() && m.getChannel() == channel)
        {
            const int i = indexOfCc (m.getControllerNumber());
            if (i >= 0)
            {
                incoming[(size_t) i].store (m.getControllerValue());
                // remember it as sent, so we do not send it straight back
                lastSent[(size_t) i].store (String (controls()[(size_t) i].id) == "type" ? typeToCc (ccToType (m.getControllerValue())) : m.getControllerValue());
                handHold[(size_t) i] = (int) (sr * 0.3);       // your hand on the MicroFreak wins until the screen has caught up
                received.fetch_add (1);
                continue;
            }
        }
        if (thru || ! (m.isNoteOnOrOff() || m.isPitchWheel() || m.isAftertouch() || m.isChannelPressure()))
            out.addEvent (m.getChannel() == channel || ! m.isNoteOnOrOff() ? m : MidiMessage::noteOn (channel, m.getNoteNumber(), m.getVelocity()), meta.samplePosition);
    }

    // 2) the modulators (a value -0.5 .. 0.5 per control)
    std::array<float, numControls> mod {};
    const double dt = (double) n / sr;
    for (int k = 0; k < 3; ++k)
    {
        const String id ("m" + String (k + 1));
        const int target = targetToControl (roundToInt (p ((id + "tgt").toRawUTF8())));
        const float rate = p ((id + "rate").toRawUTF8()), depth = p ((id + "depth").toRawUTF8());
        const int shape = roundToInt (p ((id + "shape").toRawUTF8()));
        const double before = modPhase[(size_t) k];
        modPhase[(size_t) k] = std::fmod (modPhase[(size_t) k] + dt * rate, 1.0);
        const bool wrapped = modPhase[(size_t) k] < before;
        float v = 0.0f;
        const double ph = modPhase[(size_t) k];
        switch (shape)
        {
            case 0: v = (float) std::sin (ph * MathConstants<double>::twoPi); break;
            case 1: v = (float) (ph < 0.5 ? ph * 4.0 - 1.0 : 3.0 - ph * 4.0); break;
            case 2:     // drift: glide slowly towards a new random point every cycle
                if (wrapped) driftTo[(size_t) k] = rnd.nextFloat() * 2.0f - 1.0f;
                driftNow[(size_t) k] += (driftTo[(size_t) k] - driftNow[(size_t) k]) * (float) jmin (1.0, dt * rate * 3.0);
                v = driftNow[(size_t) k];
                break;
            default:    // steps: a new random value every cycle
                if (wrapped) driftNow[(size_t) k] = rnd.nextFloat() * 2.0f - 1.0f;
                v = driftNow[(size_t) k];
                break;
        }
        if (target >= 0 && target < numControls) mod[(size_t) target] += v * depth * 0.5f;
    }

    // 3) what to send: the parameter (or the morph between A and B) plus the modulation
    const bool morphOn = p ("morphon") > 0.5f;
    const float morph = p ("morph");
    const bool all = sendAllRequest.exchange (false);
    const int minGap = (int) (sr * 0.008);
    for (int i = 0; i < numControls; ++i)
    {
        const auto& c = controls()[(size_t) i];
        const bool isType = String (c.id) == "type";
        float v = controlValue (i);
        if (morphOn)
        {
            const float a = snapA[(size_t) i].load(), b = snapB[(size_t) i].load();
            v = isType ? (morph < 0.5f ? a : b) : a + (b - a) * morph;        // the oscillator type flips in the middle
        }
        v = jlimit (0.0f, 1.0f, v + mod[(size_t) i]);
        const int value = isType ? typeToCc (typeFromSendCc (roundToInt (v * 127.0f))) : jlimit (0, 127, roundToInt (v * 127.0f));
        sinceSent[(size_t) i] += n;
        if (handHold[(size_t) i] > 0)
        {
            handHold[(size_t) i] -= n;
            if (value != lastSent[(size_t) i].load() && ! all) continue;     // the parameter has not caught up with the hand yet
            handHold[(size_t) i] = 0;
        }
        const bool changed = value != lastSent[(size_t) i].load();
        const bool modulated = std::abs (mod[(size_t) i]) > 0.0f;
        if (all || (changed && (! modulated || sinceSent[(size_t) i] >= minGap)))
        {
            out.addEvent (MidiMessage::controllerEvent (channel, c.cc, value), 0);
            lastSent[(size_t) i].store (value);
            sinceSent[(size_t) i] = 0;
            lastCc.store (c.cc); lastValue.store (value); sentCount.fetch_add (1);
        }
    }
    midi.swapWith (out);
}

//==============================================================================
void FreakCatProcessor::timerCallback()
{
    // what the MicroFreak sent (its own knobs turned): into the parameters, so the screen and Cubase follow
    for (int i = 0; i < numControls; ++i)
    {
        const int v = incoming[(size_t) i].exchange (-1);
        if (v < 0) continue;
        const auto& c = controls()[(size_t) i];
        if (auto* r = apvts.getParameter (c.id))
        {
            if (String (c.id) == "type") r->setValueNotifyingHost (r->convertTo0to1 ((float) ccToType (v)));
            else r->setValueNotifyingHost ((float) v / 127.0f);
        }
    }
}

void FreakCatProcessor::randomise()
{
    auto set = [this] (const char* id, float v) { if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v)); };
    static const int goodTypes[] { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 13, 14, 15, 18, 19 };
    set ("type", (float) goodTypes[rnd.nextInt ((int) std::size (goodTypes))]);
    set ("wave", rnd.nextFloat()); set ("timbre", rnd.nextFloat()); set ("shape", rnd.nextFloat());
    const bool pad = rnd.nextFloat() < 0.4f;
    set ("cutoff", 0.3f + rnd.nextFloat() * 0.55f);
    set ("reso", rnd.nextFloat() * 0.6f);
    set ("fenv", 0.2f + rnd.nextFloat() * 0.6f);
    set ("attack", pad ? 0.3f + rnd.nextFloat() * 0.4f : rnd.nextFloat() * 0.1f);
    set ("decay", 0.2f + rnd.nextFloat() * 0.5f);
    set ("sustain", pad ? 0.6f + rnd.nextFloat() * 0.35f : rnd.nextFloat() * 0.7f);
    set ("cycamt", rnd.nextFloat() < 0.4f ? rnd.nextFloat() * 0.6f : 0.0f);
    set ("cycrise", rnd.nextFloat()); set ("cycfall", rnd.nextFloat());
    set ("glide", rnd.nextFloat() < 0.25f ? rnd.nextFloat() * 0.4f : 0.0f);
    set ("spice", rnd.nextFloat() * 0.4f);
    currentPreset.store (-1);
}

void FreakCatProcessor::spicy()
{
    auto nudge = [this] (const char* id, float amount)
    {
        if (auto* r = apvts.getParameter (id))
            r->setValueNotifyingHost (jlimit (0.0f, 1.0f, r->getValue() + (rnd.nextFloat() * 2.0f - 1.0f) * amount));
    };
    auto push = [this] (const char* id, float amount)
    {
        if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (jlimit (0.0f, 1.0f, r->getValue() + amount * (0.5f + rnd.nextFloat())));
    };
    nudge ("wave", 0.15f); nudge ("timbre", 0.2f); nudge ("shape", 0.2f); nudge ("cutoff", 0.1f);
    push ("reso", 0.08f); push ("fenv", 0.08f); push ("spice", 0.12f);
    currentPreset.store (-1);
}

//==============================================================================
void FreakCatProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root ("FREAKCAT");
    root.setProperty ("preset", currentPreset.load(), nullptr);
    StringArray a, b;
    for (int i = 0; i < numControls; ++i) { a.add (String (snapA[(size_t) i].load(), 4)); b.add (String (snapB[(size_t) i].load(), 4)); }
    root.setProperty ("morphA", a.joinIntoString (" "), nullptr);
    root.setProperty ("morphB", b.joinIntoString (" "), nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (midiLearn.toValueTree(), nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void FreakCatProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        const auto root = ValueTree::fromXml (*xml);
        if (! root.hasType ("FREAKCAT")) return;
        currentPreset.store ((int) root.getProperty ("preset", -1));
        const auto a = StringArray::fromTokens (root.getProperty ("morphA").toString(), " ", "");
        const auto b = StringArray::fromTokens (root.getProperty ("morphB").toString(), " ", "");
        for (int i = 0; i < numControls; ++i)
        {
            if (i < a.size()) snapA[(size_t) i].store (a[i].getFloatValue());
            if (i < b.size()) snapB[(size_t) i].store (b[i].getFloatValue());
        }
        const auto params = root.getChildWithName (apvts.state.getType());
        if (params.isValid()) apvts.replaceState (params);
        if (root.getNumChildren() > 1) midiLearn.fromValueTree (root.getChild (1));
        sendAllRequest.store (true);         // a loaded project: send the whole sound to the MicroFreak
    }
}

AudioProcessorEditor* FreakCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<FreakCatEditor> (*this), "Freak-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<FreakCatProcessor>();
}
