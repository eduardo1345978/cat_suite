#include "ProEditor.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ScaledEditor.h"
#include <map>

using namespace juce;

namespace
{
AudioParameterFloatAttributes percent()
{
    return AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; });
}
AudioParameterFloatAttributes timeAttr (float mx)
{
    return AudioParameterFloatAttributes().withStringFromValueFunction ([mx] (float v, int)
    {
        const float s = 0.001f + v * v * mx;
        return s < 1.0f ? String (roundToInt (s * 1000.0f)) + " ms" : String (s, 2) + " s";
    });
}

/** a preset written short: "aType=1 aTimbre=.6 m2src=1 ..." */
std::vector<std::pair<String, float>> kv (const char* text)
{
    std::vector<std::pair<String, float>> out;
    for (auto& t : StringArray::fromTokens (text, " ", ""))
        if (t.contains ("=")) out.push_back ({ t.upToFirstOccurrenceOf ("=", false, false), t.fromFirstOccurrenceOf ("=", false, false).getFloatValue() });
    return out;
}
}

AudioProcessorValueTreeState::ParameterLayout FatCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto choice = [&l] (const String& id, const String& name, StringArray items, int def) { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto amount = [&l] (const String& id, const String& name, float def) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, percent())); };
    auto bipolar = [&l] (const String& id, const String& name, float def) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (-1.0f, 1.0f), def, percent())); };
    auto timeP = [&l] (const String& id, const String& name, float def, float mx) { l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def, timeAttr (mx))); };
    auto intP = [&l] (const String& id, const String& name, int lo, int hi, int def) { l.add (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def)); };

    for (auto w : { String ("a"), String ("b") })
    {
        const String N = w == "a" ? "Osc A " : "Osc B ";
        choice (w + "Type", N + "Type", fat::oscTypeNames(), 0);
        amount (w + "Wave", N + "Wave", w == "a" ? 0.0f : 0.33f);
        amount (w + "Timbre", N + "Timbre", 0.5f);
        amount (w + "Shape", N + "Shape", 0.0f);
        amount (w + "Level", N + "Level", w == "a" ? 0.8f : 0.0f);
        intP (w + "Oct", N + "Octave", -2, 2, 0);
        intP (w + "Semi", N + "Semitone", -12, 12, 0);
        bipolar (w + "Fine", N + "Fine", 0.0f);
    }
    intP ("unison", "Unison", 1, fat::maxUnison, 1);
    amount ("detune", "Detune", 0.3f);
    amount ("spread", "Stereo Spread", 0.6f);
    amount ("sub", "Sub", 0.0f);
    amount ("noise", "Noise", 0.0f);
    choice ("fType", "Filter", fat::filterNames(), 0);
    amount ("cutoff", "Cutoff", 0.7f);
    amount ("reso", "Resonance", 0.2f);
    amount ("fDrive", "Filter Drive", 0.2f);
    bipolar ("envAmt", "Filter Env", 0.3f);
    amount ("keyTrack", "Key Track", 0.5f);
    choice ("f2Type", "Filter 2", fat::filter2Names(), 0);
    choice ("f2Route", "Filter Routing", fat::filterRouteNames(), 0);
    amount ("f2Cutoff", "Filter 2 Cutoff", 0.6f);
    amount ("f2Reso", "Filter 2 Resonance", 0.3f);
    timeP ("aA", "Amp Attack", 0.03f, 8.0f); timeP ("aD", "Amp Decay", 0.35f, 8.0f); amount ("aS", "Amp Sustain", 0.8f); timeP ("aR", "Amp Release", 0.3f, 10.0f);
    timeP ("eA", "Env2 Attack", 0.05f, 8.0f); timeP ("eD", "Env2 Decay", 0.4f, 8.0f); amount ("eS", "Env2 Sustain", 0.3f); timeP ("eR", "Env2 Release", 0.4f, 10.0f);
    timeP ("cycRise", "Cycle Rise", 0.3f, 4.0f); timeP ("cycFall", "Cycle Fall", 0.3f, 4.0f); amount ("cycShape", "Cycle Curve", 0.5f);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "cycLoop", 1 }, "Cycle Loop", true));
    for (int k = 1; k <= 2; ++k)
    {
        choice ("lfo" + String (k) + "Shape", "LFO " + String (k) + " Shape", fat::lfoShapeNames(), k == 1 ? 0 : 1);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "lfo" + String (k) + "Rate", 1 }, "LFO " + String (k) + " Rate", NormalisableRange<float> (0.05f, 20.0f, 0.0f, 0.35f),
            k == 1 ? 5.0f : 0.4f, AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, v < 1.0f ? 2 : 1) + " Hz"; })));
    }
    for (int k = 0; k < fat::numSlots; ++k)
    {
        choice (slotId (k, "src"), "Mod " + String (k + 1) + " Source", fat::sourceNames(), k == 0 ? fat::SrcWheel : 0);
        choice (slotId (k, "dst"), "Mod " + String (k + 1) + " Target", fat::destNames(), k == 0 ? fat::DstCutoff : 0);
        bipolar (slotId (k, "amt"), "Mod " + String (k + 1) + " Amount", k == 0 ? 0.4f : 0.0f);
    }
    choice ("voiceMode", "Voice Mode", fat::voiceModeNames(), 0);
    intP ("voices", "Voices", 1, fat::maxVoices, 8);
    timeP ("glide", "Glide", 0.0f, 0.8f);
    amount ("velAmt", "Velocity", 0.6f);
    intP ("bendRange", "Bend Range", 1, 12, 2);
    choice ("arpMode", "Arp / Seq", fat::arpModeNames(), 0);
    choice ("arpRate", "Arp Rate", fat::rateNames(), 2);
    intP ("arpOct", "Arp Octaves", 1, 4, 1);
    amount ("arpGate", "Arp Gate", 0.6f);
    amount ("swing", "Swing", 0.0f);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "latch", 1 }, "Latch", false));
    intP ("seqLength", "Seq Length", 1, fat::numSteps, 16);
    choice ("lane1Dst", "Seq Lane 1 Target", fat::destNames(), 0);
    bipolar ("lane1Amt", "Seq Lane 1 Amount", 0.5f);
    choice ("lane2Dst", "Seq Lane 2 Target", fat::destNames(), 0);
    bipolar ("lane2Amt", "Seq Lane 2 Amount", 0.5f);
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "mpe", 1 }, "MPE", false));
    choice ("chord", "Chord", fat::chordNames(), 0);
    amount ("spice", "Spice", 0.0f);
    choice ("scale", "Scale Lock", fat::scaleNames(), 0);
    choice ("scaleRoot", "Scale Root", StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0);
    amount ("xyX", "XY Pad X", 0.0f);
    amount ("xyY", "XY Pad Y", 0.0f);
    choice ("xyXDest", "XY X Target", StringArray { "Bright", "Fat", "Motion", "Space" }, 0);
    choice ("xyYDest", "XY Y Target", StringArray { "Bright", "Fat", "Motion", "Space" }, 2);
    amount ("phaser", "Phaser", 0.0f);
    amount ("crush", "Crush", 0.0f);
    amount ("tape", "Tape", 0.0f);
    amount ("shimmer", "Shimmer", 0.0f);
    amount ("comp", "Compressor", 0.0f);
    for (auto [id, nm] : { std::pair<const char*, const char*> { "eqLow", "EQ Low" }, { "eqHigh", "EQ High" } })
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, nm, NormalisableRange<float> (-12.0f, 12.0f), 0.0f,
            AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    amount ("macroBright", "Macro Bright", 0.0f);
    amount ("macroFat", "Macro Fat", 0.0f);
    amount ("macroMotion", "Macro Motion", 0.0f);
    amount ("macroSpace", "Macro Space", 0.0f);
    amount ("fxDrive", "Drive", 0.0f);
    amount ("chorus", "Chorus", 0.2f);
    amount ("delay", "Delay", 0.15f);
    choice ("delayTime", "Delay Time", fat::delayTimeNames(), 2);
    amount ("reverb", "Reverb", 0.25f);
    amount ("width", "Width", 0.3f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "patchLevel", 1 }, "Patch Level", NormalisableRange<float> (-12.0f, 18.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    amount ("morph", "Morph A-B", 0.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24.0f, 6.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; })));
    return l;
}

const std::vector<FatCatProcessor::Preset>& FatCatProcessor::presets()
{
    // types: 0 Basic 1 SuperSaw 2 Wavetable 3 FM 4 Harmonic 5 String 6 Vocal 7 Chip 8 Fold 9 Sync 10 Noise
    // filter: 0 Ladder 1 LP12 2 BP 3 HP 4 Notch; sources: 1 LFO1 2 LFO2 3 ENV2 4 CYC 5 VEL 6 KEY 7 WHEEL 8 PRESS 9 RAND 10 SEQ
    // targets: 1 PITCH 2 AWAVE 3 ATIM 4 ASHAPE 5 BTIM 6 BSHAPE 7 CUT 8 RESO 9 AMP 10 PAN 11 LFORATE 12 DETUNE 13 NOISE
    // categories: 0 Bass 1 Lead 2 Pad 3 Keys 4 Pluck 5 Seq 6 FX 7 Weird; voiceMode 0 poly 1 mono 2 legato; arpMode 1-5 arp, 6 seq
    static const std::vector<Preset> list {
        { "Fat Saw Bass", 0, kv ("bType=0 bWave=.33 bLevel=.6 bOct=-1 unison=3 detune=.2 sub=.5 cutoff=.35 reso=.25 envAmt=.45 eD=.25 eS=0 aD=.4 aS=.9 voiceMode=1 glide=.1 chorus=0 reverb=0 delay=0 unison=4 detune=.3 fDrive=.45 sub=.6 chorus=.15 patchLevel=9.2") },
        { "Sub Wobble", 0, kv ("aType=8 aTimbre=.3 sub=.8 cutoff=.4 m2src=1 m2dst=7 m2amt=.5 lfo1Rate=2 voiceMode=1 fDrive=.4 chorus=0 reverb=0 delay=0 fxDrive=.25 patchLevel=5.2") },
        { "Reese", 0, kv ("aType=1 aTimbre=.5 unison=3 detune=.6 cutoff=.4 reso=.2 fDrive=.5 m2src=2 m2dst=12 m2amt=.3 lfo2Rate=.3 voiceMode=1 reverb=0 delay=0 unison=4 fDrive=.6 fxDrive=.2 spread=.9 sub=.4 patchLevel=6.0") },
        { "Acid Line", 0, kv ("cutoff=.25 reso=.8 envAmt=.7 eD=.2 eS=0 fDrive=.6 voiceMode=2 glide=.15 arpMode=6 arpRate=2 chorus=0 reverb=.1 delay=.2 fDrive=.8 reso=.85 patchLevel=1.2") },
        { "FM Punch Bass", 0, kv ("aType=3 aWave=.12 aTimbre=.5 m2src=3 m2dst=3 m2amt=.5 eD=.2 eS=0 cutoff=.6 sub=.4 voiceMode=1 chorus=0 reverb=0 delay=0 patchLevel=7.0") },
        { "Chip Bass", 0, kv ("aType=7 aWave=.9 aTimbre=.7 cutoff=.9 voiceMode=1 chorus=0 reverb=0 delay=0 sub=.4 patchLevel=3.7") },
        { "Growl", 0, kv ("aType=9 aTimbre=.4 m2src=1 m2dst=3 m2amt=.4 lfo1Rate=4 fType=2 cutoff=.5 reso=.5 fDrive=.5 voiceMode=1 chorus=0 reverb=0 delay=0 fxDrive=.35 unison=2 detune=.25 spread=.8 patchLevel=4.0") },
        { "Pluck Bass", 0, kv ("aType=5 aTimbre=.3 sub=.5 voiceMode=1 cutoff=.7 chorus=0 reverb=0 delay=0 unison=2 detune=.2 sub=.6 patchLevel=8.0") },
        { "House Organ Bass", 0, kv ("aType=2 aWave=.2 aTimbre=.4 cutoff=.45 envAmt=.3 eD=.3 eS=.1 sub=.3 voiceMode=1 chorus=0 reverb=0 delay=0 unison=2 detune=.15 patchLevel=10.6") },
        { "Moog Thump", 0, kv ("bType=0 bWave=.33 bOct=-1 bLevel=.7 cutoff=.3 reso=.35 envAmt=.5 eD=.3 eS=.05 aD=.5 aS=.6 fDrive=.5 voiceMode=1 glide=.05 chorus=0 reverb=0 delay=0 fDrive=.65 sub=.5 unison=2 detune=.15 patchLevel=11.6") },
        { "Crushed Sub", 0, kv ("aWave=.33 sub=.7 crush=.45 cutoff=.4 voiceMode=1 reverb=0 delay=0 chorus=0 patchLevel=6.9") },
        { "Phat Unison Bass", 0, kv ("aType=1 aTimbre=.5 unison=5 detune=.35 sub=.6 cutoff=.35 envAmt=.5 eD=.25 eS=0 fDrive=.5 voiceMode=1 reverb=0 delay=0 patchLevel=7.6") },
        { "Octave Bass", 0, kv ("chord=1 aWave=.33 cutoff=.35 envAmt=.45 eD=.2 eS=.1 voiceMode=0 fDrive=.4 reverb=0 delay=0 chorus=0 patchLevel=0.3") },
        { "Talking Bass", 0, kv ("aType=6 aWave=.3 m2src=3 m2dst=2 m2amt=.6 eD=.3 eS=0 sub=.5 voiceMode=1 fDrive=.4 reverb=0 delay=0 patchLevel=7.3") },
        { "Phaser Bass", 0, kv ("aWave=.33 unison=2 detune=.2 phaser=.7 cutoff=.45 envAmt=.3 sub=.5 voiceMode=1 reverb=0 delay=0 patchLevel=8.1") },
        { "Comped Bass", 0, kv ("aWave=.33 unison=2 sub=.6 cutoff=.35 envAmt=.5 eD=.25 eS=0 comp=.7 fDrive=.4 voiceMode=1 reverb=0 delay=0 patchLevel=7.3") },
        { "Band Bass", 0, kv ("aType=1 f2Type=2 f2Route=0 f2Cutoff=.4 f2Reso=.5 sub=.5 voiceMode=1 reverb=0 delay=0 patchLevel=12.0") },
        { "Hot Reese", 0, kv ("aType=1 unison=5 detune=.45 fDrive=.7 fxDrive=.3 cutoff=.4 m2src=2 m2dst=7 m2amt=.2 voiceMode=1 sub=.4 reverb=0 delay=0 patchLevel=5.0") },
        { "Neuro Bass", 0, kv ("aType=8 aTimbre=.6 m2src=1 m2dst=3 m2amt=.5 lfo1Rate=3 f2Type=2 f2Route=1 f2Cutoff=.55 f2Reso=.6 fDrive=.6 voiceMode=1 sub=.5 reverb=0 delay=0 patchLevel=5.8") },
        { "Juno Bass", 0, kv ("aWave=.33 unison=2 detune=.15 sub=.6 cutoff=.4 envAmt=.45 eD=.2 eS=0 chorus=.5 voiceMode=1 reverb=0 delay=0 patchLevel=9.7") },
        { "808 Glide", 0, kv ("aType=4 aTimbre=.1 sub=.8 voiceMode=2 glide=.25 aD=.7 aS=.2 fxDrive=.3 cutoff=.5 reverb=0 delay=0 patchLevel=4.5") },

        { "Fat Supersaw Lead", 1, kv ("aType=1 aTimbre=.6 aShape=.8 unison=3 detune=.4 spread=.8 cutoff=.8 voiceMode=2 glide=.12 m2src=1 m2dst=1 m2amt=.015 lfo1Rate=5.5 delay=.3 reverb=.3 chorus=.3 unison=4 fxDrive=.15 unison=5 detune=.45 spread=.9 chorus=.35 patchLevel=1.4") },
        { "Sync Screamer", 1, kv ("aType=9 aTimbre=.5 m2src=3 m2dst=3 m2amt=.4 eD=.5 eS=.2 cutoff=.8 reso=.2 voiceMode=2 glide=.1 fxDrive=.3 delay=.25 fxDrive=.45 unison=2 detune=.25 patchLevel=-3.8") },
        { "Vocal Lead", 1, kv ("aType=6 aWave=.4 aTimbre=.5 aShape=.2 m2src=1 m2dst=2 m2amt=.2 lfo1Rate=.7 voiceMode=2 glide=.15 reverb=.4 unison=2 detune=.2 chorus=.35 patchLevel=4.2") },
        { "Chip Hero", 1, kv ("aType=7 aWave=.3 aShape=.4 voiceMode=1 glide=.05 delay=.3 chorus=0 patchLevel=2.7") },
        { "Wavetable Lead", 1, kv ("aType=2 aWave=.5 aTimbre=.3 m2src=3 m2dst=3 m2amt=.5 eA=.3 eD=.8 eS=.5 unison=2 detune=.2 voiceMode=2 delay=.25 unison=3 spread=.8 chorus=.3 patchLevel=5.2") },
        { "FM Bell Lead", 1, kv ("aType=3 aWave=.45 aTimbre=.4 m2src=5 m2dst=3 m2amt=.3 aD=.6 aS=.5 voiceMode=1 reverb=.35 patchLevel=1.9") },
        { "Fold Lead", 1, kv ("aType=8 aTimbre=.5 aShape=.4 m2src=8 m2dst=3 m2amt=.5 m3src=1 m3dst=1 m3amt=.01 voiceMode=2 glide=.1 unison=2 detune=.25 patchLevel=1.0") },
        { "Mono Saw Classic", 1, kv ("bType=0 bSemi=7 bLevel=.5 bFine=.1 cutoff=.65 reso=.3 envAmt=.3 voiceMode=2 glide=.1 fDrive=.5 unison=2 detune=.15 sub=.35 chorus=.25 patchLevel=3.0") },
        { "Whistle", 1, kv ("aType=10 aTimbre=.9 aWave=.5 voiceMode=2 glide=.15 m2src=1 m2dst=1 m2amt=.01 reverb=.5 patchLevel=2.8") },
        { "Square Lead", 1, kv ("aWave=.33 aTimbre=.3 m2src=1 m2dst=3 m2amt=.3 lfo1Rate=.4 voiceMode=2 glide=.08 delay=.3 unison=2 detune=.2 fDrive=.4 sub=.3 chorus=.3 patchLevel=1.9") },
        { "Spicy Lead", 1, kv ("aType=9 aTimbre=.55 unison=3 detune=.3 fxDrive=.45 m2src=1 m2dst=1 m2amt=.012 macroBright=.3 voiceMode=2 glide=.1 delay=.3 chorus=.3 patchLevel=-3.2") },
        { "Power Lead", 1, kv ("chord=9 aType=1 unison=3 detune=.3 fDrive=.5 fxDrive=.3 voiceMode=0 delay=.25 patchLevel=0.8") },
        { "Lo-Fi Lead", 1, kv ("aType=7 aWave=.6 crush=.35 chorus=.4 voiceMode=2 glide=.1 delay=.35 patchLevel=0.2") },
        { "Phase Lead", 1, kv ("aWave=.33 aTimbre=.4 phaser=.8 unison=2 detune=.25 voiceMode=2 glide=.12 delay=.3 patchLevel=1.9") },
        { "Hyper Saw", 1, kv ("aType=1 aTimbre=.8 aShape=.9 unison=7 detune=.55 spread=1 macroFat=.4 chorus=.4 voiceMode=2 delay=.3 reverb=.3 patchLevel=5.6") },
        { "Meow Lead", 1, kv ("aType=11 aTimbre=.6 voiceMode=2 glide=.12 delay=.3 reverb=.3 patchLevel=3.0") },
        { "Comb Lead", 1, kv ("aWave=.33 f2Type=5 f2Cutoff=.55 f2Reso=.7 voiceMode=2 glide=.1 delay=.3 patchLevel=5.1") },
        { "Screaming Saw", 1, kv ("aType=1 unison=5 detune=.4 fDrive=.6 fxDrive=.35 reso=.4 cutoff=.65 voiceMode=2 glide=.1 delay=.3 patchLevel=4.9") },
        { "Juno Lead", 1, kv ("aWave=.66 aShape=.5 m2src=1 m2dst=4 m2amt=.3 lfo1Rate=.6 chorus=.5 voiceMode=2 delay=.3 patchLevel=-0.6") },
        { "Talkbox", 1, kv ("aType=6 aWave=.2 m2src=8 m2dst=2 m2amt=.6 m3src=3 m3dst=2 m3amt=.4 eD=.4 eS=.3 voiceMode=2 glide=.08 fDrive=.4 patchLevel=2.4") },
        { "Retro Sync", 1, kv ("aType=9 aTimbre=.6 m2src=3 m2dst=3 m2amt=.5 eD=.6 eS=.2 voiceMode=2 tape=.4 delay=.35 patchLevel=1.7") },

        { "Fat Saw Pad", 2, kv ("aType=1 aTimbre=.5 bType=0 bOct=1 bLevel=.3 unison=4 detune=.5 spread=.9 aA=0.33 aR=.6 cutoff=.55 m2src=2 m2dst=7 m2amt=.2 lfo2Rate=.2 chorus=.4 reverb=.6 unison=5 unison=6 detune=.5 spread=1 chorus=.6 patchLevel=3.3") },
        { "Glass Wavetable", 2, kv ("aType=2 aWave=.7 aTimbre=.2 m2src=4 m2dst=3 m2amt=.6 cycRise=.7 cycFall=.7 aA=0.39 aR=.7 reverb=.6 chorus=.3 unison=3 detune=.25 spread=1 chorus=.5 patchLevel=2.7") },
        { "Choir Pad", 2, kv ("aType=6 aWave=.5 aShape=.3 unison=3 detune=.3 aA=0.39 aR=.6 reverb=.7 unison=4 spread=1 chorus=.5 patchLevel=6.1") },
        { "Warm Strings", 2, kv ("bType=0 bFine=.15 bLevel=.7 unison=3 detune=.4 cutoff=.5 aA=0.33 aR=.5 chorus=.5 reverb=.5 fType=1 unison=5 detune=.45 spread=1 chorus=.7 patchLevel=-4.0") },
        { "Dream Pad", 2, kv ("aType=4 aTimbre=.4 aShape=.5 unison=3 aA=0.45 aR=.8 m2src=2 m2dst=3 m2amt=.3 lfo2Rate=.1 delay=.3 reverb=.7 unison=4 spread=1 chorus=.5 patchLevel=0.8") },
        { "Dark Drone", 2, kv ("aType=8 aTimbre=.3 bType=10 bLevel=.3 aA=0.52 aR=.9 cutoff=.35 m2src=2 m2dst=7 m2amt=.3 reverb=.8 patchLevel=7.0") },
        { "Organ Pad", 2, kv ("aType=2 aWave=.2 aTimbre=.9 aA=0.13 aR=.4 chorus=.6 reverb=.4 patchLevel=0.4") },
        { "Shimmer", 2, kv ("aType=3 aWave=.9 aTimbre=.2 unison=3 detune=.2 aA=0.33 aR=.7 m2src=4 m2dst=3 m2amt=.3 reverb=.9 delay=.4 patchLevel=-1.3") },
        { "Breath Pad", 2, kv ("aType=10 aWave=.6 aTimbre=.6 bType=0 bWave=1 bLevel=.4 aA=0.45 aR=.8 reverb=.7 patchLevel=1.6") },
        { "Sweep Pad", 2, kv ("aType=1 aTimbre=.4 unison=2 cutoff=.25 reso=.4 m2src=4 m2dst=7 m2amt=.6 cycRise=.8 cycFall=.8 aA=0.26 aR=.6 reverb=.6 unison=4 spread=1 chorus=.5 patchLevel=9.5") },
        { "Phaser Strings", 2, kv ("bType=0 bFine=.15 bLevel=.7 unison=5 detune=.4 spread=1 phaser=.7 chorus=.6 aA=.3 aR=.5 cutoff=.5 reverb=.5 patchLevel=-0.9") },
        { "Moving Clouds", 2, kv ("aType=2 aWave=.4 unison=4 macroMotion=.7 macroSpace=.6 aA=.4 aR=.7 cutoff=.55 patchLevel=1.1") },
        { "Lo-Fi Choir", 2, kv ("aType=6 aWave=.5 unison=3 crush=.3 chorus=.6 aA=.35 aR=.6 reverb=.6 patchLevel=2.2") },
        { "Minor 7 Pad", 2, kv ("chord=7 aType=1 aTimbre=.4 unison=3 detune=.35 spread=1 aA=.3 aR=.6 cutoff=.45 chorus=.5 reverb=.6 patchLevel=8.0") },
        { "Wide Space Pad", 2, kv ("aType=4 aTimbre=.5 unison=4 macroSpace=.9 macroFat=.5 aA=.4 aR=.8 patchLevel=2.1") },
        { "Shimmer Heaven", 2, kv ("aType=1 unison=4 detune=.35 spread=1 shimmer=.8 reverb=.5 aA=.25 aR=.8 cutoff=.5 chorus=.4 patchLevel=8.7") },
        { "Granular Meow Cloud", 2, kv ("aType=12 aWave=.4 aTimbre=.6 aShape=.3 unison=2 aA=.3 aR=.8 reverb=.5 chorus=.4 patchLevel=1.3") },
        { "Dual Filter Pad", 2, kv ("aType=1 unison=4 f2Type=2 f2Route=1 f2Cutoff=.6 f2Reso=.6 cutoff=.4 m2src=2 m2dst=7 m2amt=.3 aA=.3 aR=.6 reverb=.5 chorus=.5 patchLevel=11.8") },
        { "Juno Strings", 2, kv ("bType=0 bFine=.12 bLevel=.7 unison=3 chorus=.8 aA=.25 aR=.5 cutoff=.55 reverb=.4 patchLevel=-1.8") },
        { "Hot Pad", 2, kv ("aType=1 unison=6 detune=.45 fDrive=.5 phaser=.4 aA=.3 aR=.6 cutoff=.55 reverb=.5 patchLevel=5.4") },
        { "Tape Memories", 2, kv ("aType=2 aWave=.6 unison=3 tape=.8 delay=.4 chorus=.5 aA=.4 aR=.7 cutoff=.5 reverb=.6 patchLevel=7.7") },
        { "Frozen Lake", 2, kv ("aType=12 aWave=.2 aTimbre=.9 aShape=.1 shimmer=.6 aA=.5 aR=.8 reverb=.6 patchLevel=2.2") },

        { "EP Tines", 3, kv ("aType=3 aWave=.12 aTimbre=.3 m2src=3 m2dst=3 m2amt=.4 eD=.4 eS=0 aD=.7 aS=.3 aR=.4 chorus=.4 reverb=.3 chorus=.55 patchLevel=-0.8") },
        { "Organ", 3, kv ("aType=2 aWave=.2 aTimbre=.8 aA=0 aR=.1 chorus=.5 chorus=.6 patchLevel=-2.2") },
        { "Clav", 3, kv ("aWave=.33 aTimbre=.7 fType=2 cutoff=.6 reso=.3 aD=.3 aS=.2 envAmt=.3 patchLevel=-1.3") },
        { "Bell Keys", 3, kv ("aType=3 aWave=.6 aTimbre=.5 aD=.6 aS=.1 aR=.5 reverb=.4 patchLevel=-0.5") },
        { "Harmonic Piano", 3, kv ("aType=4 aWave=.3 aTimbre=.6 aD=.7 aS=.2 aR=.4 envAmt=.3 cutoff=.6 reso=.1 patchLevel=-1.1") },
        { "Mallets", 3, kv ("aType=5 aTimbre=.6 aShape=.5 aR=.3 reverb=.3 patchLevel=5.5") },
        { "Toy Piano", 3, kv ("aType=3 aWave=.7 aTimbre=.3 aD=.4 aS=0 delay=.2 patchLevel=-0.4") },
        { "Wurly Drive", 3, kv ("aType=3 aWave=.12 aTimbre=.5 fxDrive=.4 chorus=.3 aD=.5 aS=.4 chorus=.45 patchLevel=-7.0") },
        { "Lo-Fi Keys", 3, kv ("aType=3 aWave=.12 aTimbre=.3 m2src=3 m2dst=3 m2amt=.3 eD=.4 eS=0 aD=.6 aS=.3 crush=.25 chorus=.5 reverb=.3 patchLevel=0.1") },
        { "Chord Stab", 3, kv ("chord=7 aWave=.33 unison=2 detune=.2 cutoff=.35 envAmt=.6 eD=.25 eS=0 aD=.35 aS=0 delay=.3 reverb=.3 patchLevel=-0.8") },
        { "Phaser EP", 3, kv ("aType=3 aWave=.12 aTimbre=.35 m2src=3 m2dst=3 m2amt=.35 eD=.4 eS=0 aD=.7 aS=.3 phaser=.7 chorus=.3 patchLevel=0.9") },
        { "House Piano", 3, kv ("chord=4 aType=4 aWave=.3 aTimbre=.6 aD=.5 aS=.1 cutoff=.6 reverb=.3 patchLevel=-1.2") },
        { "Tape Keys", 3, kv ("aType=3 aWave=.12 aTimbre=.3 m2src=3 m2dst=3 m2amt=.3 eD=.4 eS=0 aD=.6 aS=.3 tape=.7 delay=.35 chorus=.4 patchLevel=-0.0") },
        { "Glued Organ", 3, kv ("aType=2 aWave=.2 aTimbre=.8 comp=.6 chorus=.6 patchLevel=-3.5") },
        { "Juno Piano", 3, kv ("aType=4 aWave=.3 aTimbre=.5 aD=.55 aS=.15 chorus=.6 cutoff=.6 reverb=.3 patchLevel=1.9") },
        { "Dirty Rhodes", 3, kv ("aType=3 aWave=.12 aTimbre=.4 m2src=3 m2dst=3 m2amt=.35 eD=.4 eS=0 aD=.7 aS=.3 fxDrive=.35 tape=.4 chorus=.4 patchLevel=-6.6") },
        { "Vibes", 3, kv ("aType=3 aWave=.45 aTimbre=.2 aD=.6 aS=.1 m2src=1 m2dst=9 m2amt=.25 lfo1Rate=5 reverb=.4 patchLevel=-1.9") },

        { "Harp", 4, kv ("aType=5 aTimbre=.2 aWave=.3 reverb=.5 patchLevel=2.1") },
        { "Koto", 4, kv ("aType=5 aTimbre=.4 aShape=.6 aWave=.1 delay=.2 reverb=.3 patchLevel=6.0") },
        { "Pluck Saw", 4, kv ("cutoff=.25 envAmt=.7 eD=.25 eS=0 aD=.35 aS=0 unison=2 delay=.3 unison=3 detune=.3 spread=.9 chorus=.3 patchLevel=3.3") },
        { "Bubble Pluck", 4, kv ("aType=4 aTimbre=.6 fType=2 cutoff=.4 reso=.6 envAmt=.6 eD=.15 eS=0 aD=.3 aS=0 delay=.35 patchLevel=3.2") },
        { "Chip Pluck", 4, kv ("aType=7 aWave=.5 aD=.2 aS=0 delay=.3 chorus=0 patchLevel=-1.4") },
        { "Glass Pluck", 4, kv ("aType=2 aWave=.7 aTimbre=.6 aD=.4 aS=0 reverb=.5 patchLevel=1.8") },
        { "Steel Drum", 4, kv ("aType=3 aWave=.56 aTimbre=.3 aD=.5 aS=0 reverb=.3 patchLevel=-0.2") },
        { "Kalimba", 4, kv ("aType=3 aWave=.45 aTimbre=.25 aD=.4 aS=0 reverb=.3 patchLevel=1.2") },
        { "Chord Pluck", 4, kv ("chord=3 aType=5 aTimbre=.3 delay=.35 reverb=.4 patchLevel=-1.1") },
        { "Spicy Pluck", 4, kv ("aType=2 aWave=.6 aD=.3 aS=0 spice=.5 arpMode=1 arpRate=2 arpOct=2 delay=.35 patchLevel=6.4") },
        { "Crystal Drops", 4, kv ("aType=3 aWave=.8 aTimbre=.2 aD=.35 aS=0 phaser=.4 delay=.45 reverb=.5 patchLevel=2.4") },
        { "Lo-Fi Harp", 4, kv ("aType=5 aTimbre=.25 crush=.35 delay=.3 reverb=.4 patchLevel=2.1") },
        { "Shimmer Pluck", 4, kv ("aType=5 aTimbre=.3 shimmer=.6 delay=.3 reverb=.3 patchLevel=2.2") },
        { "Hot Pluck", 4, kv ("aType=1 unison=4 detune=.35 cutoff=.3 envAmt=.7 eD=.2 eS=0 aD=.35 aS=0 fDrive=.5 delay=.35 patchLevel=9.0") },
        { "Marimba Bounce", 4, kv ("aType=3 aWave=.3 aTimbre=.15 aD=.3 aS=0 arpMode=3 arpRate=3 arpOct=2 delay=.3 patchLevel=-3.3") },
        { "Lo-Fi Guitar", 4, kv ("aType=5 aTimbre=.5 aShape=.3 crush=.25 tape=.5 delay=.3 chorus=.3 patchLevel=4.2") },

        { "Acid Seq", 5, kv ("cutoff=.25 reso=.8 envAmt=.7 eD=.2 eS=0 fDrive=.5 voiceMode=1 arpMode=6 arpRate=2 delay=.25 chorus=0 fDrive=.7 reso=.85 patchLevel=0.4") },
        { "Trance Gate Arp", 5, kv ("aType=1 unison=3 arpMode=1 arpRate=2 arpOct=2 arpGate=.4 delay=.3 reverb=.3 unison=5 detune=.4 spread=1 chorus=.3 patchLevel=12.0") },
        { "Berlin School", 5, kv ("aWave=.33 cutoff=.35 reso=.5 envAmt=.4 eD=.25 eS=0 m2src=10 m2dst=7 m2amt=.4 arpMode=6 arpRate=2 delay=.4 patchLevel=2.3") },
        { "Chip Arp", 5, kv ("aType=7 arpMode=3 arpRate=3 arpOct=2 chorus=0 patchLevel=-0.8") },
        { "Pluck Arp", 5, kv ("aType=5 arpMode=4 arpRate=2 arpOct=2 delay=.35 reverb=.4 chorus=.35 patchLevel=3.3") },
        { "FM Seq", 5, kv ("aType=3 aWave=.3 m2src=10 m2dst=3 m2amt=.6 arpMode=6 arpRate=2 aD=.3 aS=.1 patchLevel=2.0") },
        { "Wobble Seq", 5, kv ("aType=8 m2src=10 m2dst=3 m2amt=.7 arpMode=6 arpRate=1 cutoff=.5 voiceMode=1 fxDrive=.3 patchLevel=-2.2") },
        { "Bouncy Arp", 5, kv ("aType=2 aWave=.5 arpMode=1 arpRate=4 arpOct=3 swing=.4 delay=.3 unison=2 chorus=.35 patchLevel=2.5") },
        { "Spice Machine", 5, kv ("aWave=.33 cutoff=.3 reso=.6 envAmt=.6 eD=.2 eS=0 fDrive=.5 voiceMode=1 arpMode=6 arpRate=2 spice=.7 delay=.3 patchLevel=1.1") },
        { "Chord Arp", 5, kv ("chord=8 aType=2 aWave=.5 arpMode=1 arpRate=2 arpOct=2 arpGate=.4 delay=.3 reverb=.3 patchLevel=2.5") },
        { "Crushed Seq", 5, kv ("aType=7 arpMode=6 arpRate=2 crush=.5 voiceMode=1 patchLevel=2.1") },
        { "Phaser Arp", 5, kv ("aType=1 unison=3 arpMode=3 arpRate=2 arpOct=2 phaser=.7 delay=.3 patchLevel=11.6") },
        { "Random Walk", 5, kv ("aType=4 arpMode=4 arpRate=3 arpOct=3 spice=.6 macroMotion=.5 delay=.4 reverb=.4 patchLevel=1.8") },
        { "Scale Arp", 5, kv ("aType=2 aWave=.5 arpMode=4 arpRate=2 arpOct=2 scale=8 spice=.4 delay=.35 reverb=.3 patchLevel=2.0") },
        { "Lane Seq", 5, kv ("aWave=.33 arpMode=6 arpRate=2 lane1Dst=7 lane1Amt=.7 lane2Dst=3 lane2Amt=.6 cutoff=.35 reso=.6 voiceMode=1 delay=.3 patchLevel=1.7") },
        { "Hot Acid", 5, kv ("cutoff=.25 reso=.85 envAmt=.75 eD=.18 eS=0 fDrive=.8 fxDrive=.3 voiceMode=1 arpMode=6 arpRate=2 spice=.5 delay=.25 patchLevel=-2.6") },
        { "Chord Machine", 5, kv ("chord=7 aType=1 unison=3 arpMode=6 arpRate=1 cutoff=.35 envAmt=.6 eD=.25 eS=0 aD=.35 aS=0 delay=.3 patchLevel=12.0") },
        { "Rubber Seq", 5, kv ("aType=8 aTimbre=.4 lane1Dst=3 lane1Amt=.8 arpMode=6 arpRate=2 voiceMode=1 sub=.4 patchLevel=0.0") },

        { "Laser", 6, kv ("aWave=.33 m2src=3 m2dst=1 m2amt=1 eA=0 eD=.3 eS=0 aD=.3 aS=0 delay=.4 patchLevel=-1.4") },
        { "Riser", 6, kv ("aType=10 aWave=.5 aTimbre=.5 m2src=4 m2dst=7 m2amt=.8 cycLoop=0 cycRise=1 cycFall=1 m3src=4 m3dst=1 m3amt=.5 aA=.9 reverb=.6 patchLevel=12.0") },
        { "Sci-Fi Drop", 6, kv ("aType=3 aWave=.9 aTimbre=.9 m2src=3 m2dst=1 m2amt=-1 eD=.6 eS=0 reverb=.5 patchLevel=-1.2") },
        { "Radio Noise", 6, kv ("aType=10 aWave=.8 aTimbre=.3 aShape=.8 fType=2 cutoff=.6 reso=.5 m2src=9 m2dst=7 m2amt=.5 patchLevel=7.9") },
        { "Alien Talk", 6, kv ("aType=6 m2src=2 m2dst=2 m2amt=.8 lfo2Shape=4 lfo2Rate=6 m3src=2 m3dst=1 m3amt=.2 voiceMode=1 patchLevel=-1.0") },
        { "Wind", 6, kv ("aType=10 aWave=.4 aTimbre=.2 aLevel=1 cutoff=.6 reso=.5 m2src=2 m2dst=7 m2amt=.4 lfo2Shape=5 lfo2Rate=.3 aA=.7 aR=.8 reverb=.6 patchLevel=12.0") },
        { "Bit Laser", 6, kv ("crush=.6 aWave=.33 m2src=3 m2dst=1 m2amt=1 eD=.3 eS=0 aD=.3 aS=0 delay=.4 patchLevel=-1.4") },
        { "Jet Plane", 6, kv ("aType=10 aWave=.4 aTimbre=.5 phaser=1 aA=.5 aR=.8 cutoff=.7 reverb=.5 patchLevel=7.0") },
        { "Alarm", 6, kv ("aType=7 aWave=.5 m2src=1 m2dst=1 m2amt=.3 lfo1Shape=3 lfo1Rate=4 voiceMode=1 patchLevel=-2.5") },
        { "Angel Riser", 6, kv ("aType=10 aWave=.5 shimmer=1 m2src=4 m2dst=7 m2amt=.7 cycLoop=0 cycRise=1 aA=.6 reverb=.5 patchLevel=9.6") },
        { "Granular Storm", 6, kv ("aType=12 aWave=.5 aTimbre=.2 aShape=1 m2src=9 m2dst=2 m2amt=.6 reverb=.5 patchLevel=2.8") },
        { "Siren", 6, kv ("aWave=.33 m2src=1 m2dst=1 m2amt=.5 lfo1Rate=.5 voiceMode=1 phaser=.5 patchLevel=-2.6") },
        { "Tape Stop Drop", 6, kv ("aType=1 m2src=3 m2dst=1 m2amt=-1 eA=0 eD=.7 eS=0 tape=1 delay=.5 patchLevel=2.4") },

        { "Broken Robot", 7, kv ("aType=9 aTimbre=.7 m2src=2 m2dst=3 m2amt=.6 lfo2Shape=4 lfo2Rate=8 m3src=9 m3dst=1 m3amt=.3 voiceMode=1 patchLevel=-1.2") },
        { "Granite", 7, kv ("aType=8 aTimbre=.9 aShape=.8 bType=10 bLevel=.4 fxDrive=.5 cutoff=.5 reso=.5 patchLevel=-6.0") },
        { "Bit Choir", 7, kv ("aType=6 aWave=.6 bType=7 bLevel=.4 bTimbre=.9 reverb=.5 patchLevel=-3.0") },
        { "Rubber Band", 7, kv ("aType=5 aTimbre=.1 m2src=3 m2dst=1 m2amt=.3 eD=.2 eS=0 voiceMode=1 patchLevel=7.0") },
        { "Haunted Box", 7, kv ("aType=2 aWave=.5 aTimbre=.5 m2src=2 m2dst=3 m2amt=.5 lfo2Shape=5 m3src=1 m3dst=1 m3amt=.05 lfo1Rate=6 reverb=.7 delay=.4 patchLevel=-4.7") },
        { "Insect Swarm", 7, kv ("aType=3 aWave=.8 aTimbre=.6 unison=7 detune=.9 spread=1 m2src=9 m2dst=12 m2amt=.3 cutoff=.6 patchLevel=1.1") },
        { "Broken Toy", 7, kv ("aType=3 aWave=.7 crush=.6 spice=.8 arpMode=4 arpRate=3 arpOct=2 delay=.3 patchLevel=-2.9") },
        { "Glitch Choir", 7, kv ("chord=6 aType=6 crush=.4 phaser=.5 m2src=9 m2dst=2 m2amt=.6 reverb=.6 patchLevel=-4.2") },
        { "Space Cat", 7, kv ("aType=2 aWave=.8 macroMotion=1 macroSpace=1 m3src=2 m3dst=1 m3amt=.08 aA=.5 aR=.8 patchLevel=-0.2") },
        { "Cat Choir", 7, kv ("aType=11 aTimbre=.5 chord=4 unison=3 detune=.3 chorus=.5 reverb=.6 patchLevel=-1.3") },
        { "Tape Ghost", 7, kv ("aType=12 aWave=.3 aTimbre=.8 aShape=.2 tape=1 delay=.6 reverb=.6 patchLevel=-1.6") },
        { "Meow Arp", 7, kv ("aType=11 aTimbre=.5 arpMode=4 arpRate=2 arpOct=2 spice=.5 delay=.35 patchLevel=3.7") },
        { "Possessed Cat", 7, kv ("aType=12 aWave=.5 aTimbre=.3 aShape=.6 chord=4 m2src=9 m2dst=1 m2amt=.1 reverb=.7 shimmer=.4 patchLevel=-1.1") },
    };
    return list;
}

void FatCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, (int) presets().size())) return;
    morphOn = false;
    spiceLevel = 0;
    currentPreset = index;
    patchName = {};
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output") rp->setValueNotifyingHost (rp->getDefaultValue());
    for (auto& [id, v] : presets()[(size_t) index].values) setP (id, v);
}

const String FatCatProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, (int) presets().size()) ? fat::categoryNames()[presets()[(size_t) i].category] + ": " + presets()[(size_t) i].name : String();
}

String FatCatProcessor::randomPatch (Random& r)
{
    undoState = apvts.copyState();
    undoName = patchName;
    undoPreset = currentPreset.load();
    auto between = [&r] (float a, float b) { return a + (b - a) * r.nextFloat(); };
    auto chance = [&r] (float x) { return r.nextFloat() < x; };
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output") rp->setValueNotifyingHost (rp->getDefaultValue());
    // what kind of instrument: it decides the envelopes (so the random patch is still playable)
    const int kind = r.nextInt (5);           // 0 bass, 1 lead, 2 pad, 3 pluck, 4 keys
    setP ("aType", (float) r.nextInt (fat::numOscTypes));
    setP ("aWave", between (0, 1)); setP ("aTimbre", between (0.1f, 0.9f)); setP ("aShape", between (0, 0.7f));
    if (chance (0.6f)) { setP ("bType", (float) r.nextInt (fat::numOscTypes)); setP ("bLevel", between (0.3f, 0.7f)); setP ("bWave", between (0, 1));
                         setP ("bTimbre", between (0.1f, 0.9f)); setP ("bOct", (float) (r.nextInt (3) - 1)); setP ("bFine", between (-0.2f, 0.2f)); }
    setP ("unison", (float) (chance (0.5f) ? 1 : 2 + r.nextInt (4))); setP ("detune", between (0.1f, 0.6f));
    setP ("fType", chance (0.6f) ? 0.0f : (float) r.nextInt (5));
    setP ("cutoff", kind == 0 ? between (0.25f, 0.5f) : between (0.4f, 0.85f)); setP ("reso", between (0, 0.6f));
    setP ("envAmt", between (0.0f, 0.6f)); setP ("fDrive", between (0, 0.5f));
    if (kind == 0) { setP ("voiceMode", 1); setP ("sub", between (0.2f, 0.7f)); setP ("eD", between (0.15f, 0.4f)); setP ("eS", 0); setP ("reverb", 0); }
    if (kind == 1) { setP ("voiceMode", 2); setP ("glide", between (0.05f, 0.2f)); setP ("m2src", 1); setP ("m2dst", 1); setP ("m2amt", 0.012f); setP ("delay", between (0.15f, 0.4f)); }
    if (kind == 2) { setP ("aA", between (0.4f, 0.8f)); setP ("aR", between (0.5f, 0.8f)); setP ("reverb", between (0.4f, 0.8f)); setP ("chorus", between (0.2f, 0.6f)); setP ("unison", (float) (3 + r.nextInt (3))); }
    if (kind == 3) { setP ("aD", between (0.2f, 0.45f)); setP ("aS", 0); setP ("eD", between (0.1f, 0.3f)); setP ("eS", 0); setP ("delay", between (0.2f, 0.4f)); }
    if (kind == 4) { setP ("aD", between (0.4f, 0.7f)); setP ("aS", between (0.1f, 0.4f)); setP ("chorus", between (0.2f, 0.5f)); }
    // one or two movements in the matrix
    const int moves = 1 + r.nextInt (2);
    for (int k = 2; k < 2 + moves; ++k)
    {
        const int dsts[] = { fat::DstATimbre, fat::DstCutoff, fat::DstAShape, fat::DstAWave, fat::DstPan, fat::DstBTimbre };
        setP (slotId (k, "src"), (float) (1 + r.nextInt (4)));
        setP (slotId (k, "dst"), (float) dsts[r.nextInt (6)]);
        setP (slotId (k, "amt"), between (-0.5f, 0.6f));
    }
    setP ("lfo1Rate", between (0.2f, 6.0f)); setP ("lfo2Rate", between (0.05f, 1.0f));
    if (chance (0.25f)) { setP ("arpMode", (float) (1 + r.nextInt (6))); setP ("arpRate", (float) (1 + r.nextInt (2))); }
    currentPreset = -1;
    static const char* a[] = { "Fat", "Neon", "Wobbly", "Crystal", "Dusty", "Rubber", "Cosmic", "Velvet", "Angry", "Sleepy", "Shiny", "Wonky" };
    static const char* b[] = { "Bass", "Lead", "Pad", "Pluck", "Keys" };
    static const char* c2[] = { "Cat", "Machine", "Cloud", "Monster", "Garden", "Engine", "Ghost", "Rocket", "Kitten", "Planet" };
    patchName = String (a[r.nextInt (12)]) + " " + c2[r.nextInt (10)] + " " + b[kind];
    return patchName;
}

float FatCatProcessor::p (const String& id) const
{
    if (morphActive())
        if (auto it = morphIndex.find (id); it != morphIndex.end())
        {
            const float m = raw ("morph");
            const float a = snapA[(size_t) it->second].load(), b = snapB[(size_t) it->second].load();
            return morphDiscrete[(size_t) it->second] ? (m < 0.5f ? a : b) : a + (b - a) * m;
        }
    return raw (id);
}

void FatCatProcessor::captureMorph (bool intoB)
{
    auto& dst = intoB ? snapB : snapA;
    for (size_t i = 0; i < morphIds.size(); ++i) dst[i] = raw (morphIds[i]);
    (intoB ? hasB : hasA) = true;
    if (hasA && hasB) morphOn = true;
}

int FatCatProcessor::makeSpicy (Random& r)
{
    undoState = apvts.copyState();
    undoName = patchName;
    undoPreset = currentPreset.load();
    const int lvl = ++spiceLevel;
    auto add = [this] (const char* id, float by, float lo, float hi) { setP (id, jlimit (lo, hi, raw (id) + by)); };
    auto jitter = [&r] (float x) { return x * (0.7f + 0.6f * r.nextFloat()); };
    // heat: drive in the filter and after it
    add ("fDrive", jitter (0.15f), 0.0f, 1.0f);
    add ("fxDrive", jitter (0.08f), 0.0f, 0.6f);
    // width and weight: one more unison copy, a touch more detune, more sub
    if (raw ("unison") < 5.0f) add ("unison", 1.0f, 1.0f, 7.0f);
    add ("detune", jitter (0.06f), 0.0f, 0.7f);
    add ("spread", 0.1f, 0.0f, 1.0f);
    add ("sub", jitter (0.05f), 0.0f, 0.7f);
    // bite: the filter a little brighter and more resonant, the envelope snappier
    add ("cutoff", jitter (0.04f), 0.0f, 0.95f);
    add ("reso", jitter (0.07f), 0.0f, 0.8f);
    add ("envAmt", jitter (0.06f), -1.0f, 1.0f);
    // movement: the first press brings an LFO onto the timbre (in a free matrix slot), later presses deepen it
    {
        int slot = -1;
        for (int k = 1; k < fat::numSlots && slot < 0; ++k)
            if (roundToInt (raw (slotId (k, "src"))) == fat::SrcLfo2 && roundToInt (raw (slotId (k, "dst"))) == fat::DstATimbre) slot = k;
        if (slot < 0) for (int k = 1; k < fat::numSlots && slot < 0; ++k) if (roundToInt (raw (slotId (k, "src"))) == 0) slot = k;
        if (slot >= 0)
        {
            setP (slotId (slot, "src"), (float) fat::SrcLfo2); setP (slotId (slot, "dst"), (float) fat::DstATimbre);
            add (slotId (slot, "amt").toRawUTF8(), jitter (0.12f), -1.0f, 0.6f);
            if (raw ("lfo2Rate") < 0.3f) setP ("lfo2Rate", 0.3f + r.nextFloat() * 0.5f);
        }
    }
    // a pinch of space, and every other press: a little phaser or tape
    add ("chorus", 0.05f, 0.0f, 0.7f);
    if (lvl % 2 == 0) add (r.nextBool() ? "phaser" : "tape", jitter (0.15f), 0.0f, 0.7f);
    // hotter is louder: give a little level back, so SPICY is about character, not volume
    add ("patchLevel", -0.8f, -12.0f, 12.0f);
    const auto base = patchName.isNotEmpty() ? patchName.upToFirstOccurrenceOf (" +", false, false)
                    : (currentPreset.load() >= 0 ? String (presets()[(size_t) currentPreset.load()].name) : String ("Init"));
    patchName = base + " +" + String::repeatedString ("*", jmin (lvl, 5));
    currentPreset = -1;
    return lvl;
}

bool FatCatProcessor::undo()
{
    if (! undoState.isValid()) return false;
    apvts.replaceState (undoState);
    patchName = undoName;
    currentPreset = undoPreset;
    spiceLevel = jmax (0, spiceLevel - 1);
    undoState = {};
    return true;
}

FatCatProcessor::FatCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "FatCat", createLayout())
{
    // every sound parameter can be morphed (not the output level, not the morph knob itself)
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            if (rp->getParameterID() != "output" && rp->getParameterID() != "morph")
            {
                morphIndex[rp->getParameterID()] = (int) morphIds.size();
                morphIds.push_back (rp->getParameterID());
                morphDiscrete.push_back (dynamic_cast<AudioParameterFloat*> (rp) == nullptr);   // choices, ints, switches: they flip, they do not blend
            }
    snapA.reset (new std::atomic<float>[morphIds.size()]);
    snapB.reset (new std::atomic<float>[morphIds.size()]);
    for (size_t i = 0; i < morphIds.size(); ++i) { snapA[i] = 0.0f; snapB[i] = 0.0f; }
    applyPreset (0);
}

bool FatCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::mono() || out == AudioChannelSet::stereo();
}

void FatCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    limiter.prepare (sampleRate);
}

fat::Settings FatCatProcessor::settings() const
{
    fat::Settings s;
    auto osc = [this] (const String& w, fat::OscSettings& o)
    {
        o.type = c (w + "Type"); o.wave = p (w + "Wave"); o.timbre = p (w + "Timbre"); o.shape = p (w + "Shape"); o.level = p (w + "Level");
        o.oct = c (w + "Oct"); o.semi = c (w + "Semi"); o.fine = p (w + "Fine") * 0.5f;
    };
    osc ("a", s.a); osc ("b", s.b);
    s.unison = c ("unison"); s.detune = p ("detune"); s.spread = p ("spread"); s.sub = p ("sub"); s.noise = p ("noise");
    s.filterType = c ("fType"); s.cutoff = p ("cutoff"); s.reso = p ("reso"); s.drive = p ("fDrive"); s.envAmt = p ("envAmt"); s.keyTrack = p ("keyTrack");
    s.f2Type = c ("f2Type"); s.f2Route = c ("f2Route"); s.f2Cutoff = p ("f2Cutoff"); s.f2Reso = p ("f2Reso");
    s.aA = p ("aA"); s.aD = p ("aD"); s.aS = p ("aS"); s.aR = p ("aR");
    s.eA = p ("eA"); s.eD = p ("eD"); s.eS = p ("eS"); s.eR = p ("eR");
    s.cycRise = p ("cycRise"); s.cycFall = p ("cycFall"); s.cycShape = p ("cycShape"); s.cycLoop = p ("cycLoop") > 0.5f;
    s.lfo1Shape = c ("lfo1Shape"); s.lfo1Rate = p ("lfo1Rate"); s.lfo2Shape = c ("lfo2Shape"); s.lfo2Rate = p ("lfo2Rate");
    for (int k = 0; k < fat::numSlots; ++k) s.slots[(size_t) k] = { c (slotId (k, "src")), c (slotId (k, "dst")), p (slotId (k, "amt")) };
    s.voiceMode = c ("voiceMode"); s.voices = c ("voices"); s.glide = p ("glide"); s.velAmt = p ("velAmt"); s.bendRange = c ("bendRange");
    s.arpMode = c ("arpMode"); s.arpRate = c ("arpRate"); s.arpOct = c ("arpOct"); s.arpGate = p ("arpGate"); s.swing = p ("swing"); s.latch = p ("latch") > 0.5f;
    s.fxDrive = p ("fxDrive"); s.chorus = p ("chorus"); s.delay = p ("delay"); s.delayTime = c ("delayTime"); s.reverb = p ("reverb"); s.width = p ("width"); s.outDb = p ("output") + p ("patchLevel");
    s.chord = c ("chord"); s.spice = p ("spice"); s.phaser = p ("phaser"); s.crush = p ("crush");
    s.tape = p ("tape"); s.shimmer = p ("shimmer"); s.comp = p ("comp"); s.eqLow = p ("eqLow"); s.eqHigh = p ("eqHigh");
    // THE 4 MACROS: one knob moves many things at once, so a performance move is one hand, not ten
    float mac[4] = { p ("macroBright"), p ("macroFat"), p ("macroMotion"), p ("macroSpace") };
    // the XY PAD drives two of the macros (whichever is higher wins: the knob or your finger)
    mac[jlimit (0, 3, c ("xyXDest"))] = jmax (mac[jlimit (0, 3, c ("xyXDest"))], p ("xyX"));
    mac[jlimit (0, 3, c ("xyYDest"))] = jmax (mac[jlimit (0, 3, c ("xyYDest"))], p ("xyY"));
    const float bright = mac[0], fat = mac[1], motion = mac[2], space = mac[3];
    s.scale = c ("scale"); s.scaleRoot = c ("scaleRoot");
    s.lane1Dst = c ("lane1Dst"); s.lane1Amt = p ("lane1Amt"); s.lane2Dst = c ("lane2Dst"); s.lane2Amt = p ("lane2Amt"); s.mpe = p ("mpe") > 0.5f;
    s.cutoff = jmin (1.0f, s.cutoff + bright * 0.35f); s.envAmt = jlimit (-1.0f, 1.0f, s.envAmt + bright * 0.15f); s.reso = jmin (0.95f, s.reso + bright * 0.08f);
    s.unison = jmax (s.unison, 1 + roundToInt (fat * 4.0f)); s.detune = jmin (1.0f, s.detune + fat * 0.3f); s.spread = jmin (1.0f, s.spread + fat * 0.7f);
    s.sub = jmin (1.0f, s.sub + fat * 0.35f); s.chorus = jmin (1.0f, s.chorus + fat * 0.4f);
    s.outDb -= fat * 2.0f;   // FAT = fuller, not louder: more copies and sub, a little less level
    s.motion = motion;
    s.reverb = jmin (1.0f, s.reverb + space * 0.55f); s.delay = jmin (1.0f, s.delay + space * 0.35f); s.width = jmin (1.0f, s.width + space * 0.5f);
    s.bpm = lastBpm;
    return s;
}

void FatCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    sustainPedal.process (midi);
    ScopedNoDenormals noDenormals;
    keyboard.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    auto s = settings();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm(); b.hasValue() && *b > 20.0) lastBpm = *b;
            if (auto q = pos->getPpqPosition(); q.hasValue()) s.ppq = *q;
            s.playing = pos->getIsPlaying() && pos->getPpqPosition().hasValue();
        }
    s.bpm = lastBpm;
    engine.seqLength = c ("seqLength");
    engine.process (buffer, midi, s);
    midi.clear();
    if (buffer.getNumChannels() > 1) limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
    else limiter.process (buffer.getWritePointer (0), buffer.getWritePointer (0), buffer.getNumSamples());
}

void FatCatProcessor::getStateInformation (MemoryBlock& dest)
{
    auto st = apvts.copyState();
    st.setProperty ("preset", currentPreset.load(), nullptr);
    st.setProperty ("patchName", patchName, nullptr);
    String seq;
    for (auto& x : engine.steps) seq << (x.on.load() ? 1 : 0) << "," << x.note.load() << "," << (x.accent.load() ? 1 : 0) << "," << String (x.mod.load(), 3) << "," << String (x.mod2.load(), 3) << ";";
    st.setProperty ("seq", seq, nullptr);
    for (int w = 0; w < 2; ++w)
        if (morphHas (w == 1))
        {
            String v; for (size_t i = 0; i < morphIds.size(); ++i) v << morphIds[i] << "=" << String ((w ? snapB : snapA)[i].load(), 5) << ";";
            st.setProperty (w ? "morphB" : "morphA", v, nullptr);
        }
    st.setProperty ("morphOn", morphOn.load(), nullptr);
    st.setProperty ("sample", engine.samplePath.getFullPathName(), nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void FatCatProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto st = ValueTree::fromXml (*xml);
        currentPreset = (int) st.getProperty ("preset", -1);
        patchName = st.getProperty ("patchName", "").toString();
        const auto seq = StringArray::fromTokens (st.getProperty ("seq", "").toString(), ";", "");
        for (int i = 0; i < fat::numSteps && i < seq.size(); ++i)
        {
            const auto v = StringArray::fromTokens (seq[i], ",", "");
            if (v.size() < 4) continue;
            auto& x = engine.steps[(size_t) i];
            x.on = v[0].getIntValue() != 0; x.note = jlimit (-24, 24, v[1].getIntValue()); x.accent = v[2].getIntValue() != 0; x.mod = jlimit (-1.0f, 1.0f, v[3].getFloatValue());
            x.mod2 = v.size() > 4 ? jlimit (-1.0f, 1.0f, v[4].getFloatValue()) : 0.0f;
        }
        hasA = false; hasB = false;
        for (int w = 0; w < 2; ++w)
        {
            const auto v = st.getProperty (w ? "morphB" : "morphA", "").toString();
            if (v.isEmpty()) continue;
            for (size_t i = 0; i < morphIds.size(); ++i) (w ? snapB : snapA)[i] = raw (morphIds[i]);   // anything missing: the current value
            for (auto& t : StringArray::fromTokens (v, ";", ""))
                if (auto it = morphIndex.find (t.upToFirstOccurrenceOf ("=", false, false)); it != morphIndex.end())
                    (w ? snapB : snapA)[(size_t) it->second] = t.fromFirstOccurrenceOf ("=", false, false).getFloatValue();
            (w ? hasB : hasA) = true;
        }
        morphOn = (bool) st.getProperty ("morphOn", false);
        // the sample: loaded again from where it was (if the file moved: the built-in meow)
        if (const File f (st.getProperty ("sample", "").toString()); f.existsAsFile()) { if (f != engine.samplePath) engine.loadSample (f); }
        else if (engine.samplePath != File()) engine.useBuiltInSample();
        for (auto id : { "preset", "patchName", "seq", "morphA", "morphB", "morphOn", "sample" }) st.removeProperty (id, nullptr);
        apvts.replaceState (st);
    }
}

AudioProcessorEditor* FatCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<FatCatEditor> (*this), "Fat-Cat");
}

#ifndef FAT_CHECK
AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<FatCatProcessor>();
}
#endif
