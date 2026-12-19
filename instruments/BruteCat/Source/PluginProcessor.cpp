#include "ProEditor.h"
#include "PluginProcessor.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginEditor.h"
#include "ScaledEditor.h"

using namespace juce;
using namespace brute;

StringArray BruteCatProcessor::styleNames() { return { "Hardstyle", "Gabber", "Industrial", "Trap", "Phonk", "Breakcore", "Aphex", "Lo-fi", "Drill'n'Bass", "Clean IDM", "Hyper Drill", "Acid IDM", "Glitch Funk", "Industrial Breaks", "Ambient Analog", "Footwork", "Jungle / DnB", "UK Garage", "Techno", "Braindance", "Dub Techno", "Downtempo", "Glitch Ambient", "Ritual", "Generative" }; }
StringArray BruteCatProcessor::perfNames()  { return { "STUT 1/4", "STUT 1/8", "STUT 1/16", "STUT 1/32", "TAPESTOP", "SWEEP", "REVERSE", "BRUTALIZE", "NUKE" }; }

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout BruteCatProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = [] (float v, int) { return String (roundToInt (v * 100)) + " %"; };
    auto fl = [&layout] (const String& id, const String& name, float lo, float hi, float def, std::function<String (float, int)> txt)
    { layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi), def, AudioParameterFloatAttributes().withStringFromValueFunction (txt))); };
    auto ch = [&layout] (const String& id, const String& name, const StringArray& items, int def)
    { layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };

    for (int v = 0; v < numVoices; ++v)
    {
        const String n = "Voice " + String (v + 1) + " ";
        ch (vid (v, "engine"), n + "Engine", engineNames(), v % numEngines);
        fl (vid (v, "pitch"), n + "Pitch", -24, 24, 0, [] (float x, int) { return (x > 0 ? "+" : "") + String (x, 1) + " st"; });
        fl (vid (v, "decay"), n + "Decay", 0, 1, 0.5f, [] (float x, int) { const float s = 0.025f * std::pow (240.0f, x); return s < 1 ? String (roundToInt (s * 1000)) + " ms" : String (s, 2) + " s"; });
        fl (vid (v, "tone"), n + "Tone", 0, 1, 0.5f, pct);
        fl (vid (v, "char"), n + "Character", 0, 1, 0.5f, pct);
        fl (vid (v, "blend"), n + "Synth/Sample", 0, 1, 0, [] (float x, int) { return String (roundToInt ((1 - x) * 100)) + " / " + String (roundToInt (x * 100)); });
        ch (vid (v, "smp"), n + "Sample", sampleNames(), v % numBuiltIn);
        ch (vid (v, "smode"), n + "Sample Mode", sampleModeNames(), 0);
        fl (vid (v, "start"), n + "Sample Start", 0, 1, 0, pct);
        ch (vid (v, "filter"), n + "Filter", filterNames(), 0);
        fl (vid (v, "cut"), n + "Cutoff", 0, 1, 1, [] (float x, int) { const float hz = 20.0f * std::pow (1000.0f, x); return hz >= 1000 ? String (hz / 1000, 1) + " kHz" : String (roundToInt (hz)) + " Hz"; });
        fl (vid (v, "reso"), n + "Resonance", 0, 0.95f, 0.1f, pct);
        ch (vid (v, "drv"), n + "Drive Type", driveNames(), 0);
        fl (vid (v, "drvamt"), n + "Drive", 0, 1, 0, pct);
        fl (vid (v, "pan"), n + "Pan", -1, 1, 0, [] (float x, int) { return std::abs (x) < 0.01f ? String ("C") : (x < 0 ? "L" : "R") + String (roundToInt (std::abs (x) * 100)); });
        fl (vid (v, "level"), n + "Level", 0, 1, 0.8f, pct);
        fl (vid (v, "dly"), n + "Delay Send", 0, 1, 0, pct);
        fl (vid (v, "rev"), n + "Reverb Send", 0, 1, 0, pct);
        ch (vid (v, "choke"), n + "Choke Group", StringArray { "none", "1", "2", "3", "4" }, 0);
        { StringArray ln { "No layer" }; for (auto& e : engineNames()) ln.add ("+ " + e); ch (vid (v, "layer"), n + "Layer", ln, 0); }
        fl (vid (v, "laymix"), n + "Layer Mix", 0, 1, 0.5f, pct);
        fl (vid (v, "laypitch"), n + "Layer Pitch", -24, 24, 0, [] (float x, int) { return (x > 0 ? "+" : "") + String (x, 1) + " st"; });
        ch (vid (v, "lfodest"), n + "LFO To", StringArray { "LFO off", "LFO > Cutoff", "LFO > Pitch", "LFO > Pan", "LFO > Level", "LFO > Decay" }, 0);
        fl (vid (v, "lfoamt"), n + "LFO Amount", 0, 1, 0.5f, pct);
        ch (vid (v, "fx"), n + "FX", StringArray { "FX off", "Bitcrush", "Chorus", "Flanger", "Gate", "Ring" }, 0);
        fl (vid (v, "fxamt"), n + "FX Amount", 0, 1, 0.5f, pct);
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { vid (v, "mute"), 1 }, n + "Mute", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { vid (v, "solo"), 1 }, n + "Solo", false));
    }
    ch ("style", "Style", styleNames(), 0);
    ch ("lforate", "LFO Rate", StringArray { "LFO 4 bars", "LFO 2 bars", "LFO 1 bar", "LFO 1/2", "LFO 1/4", "LFO 1/8", "LFO 1/16" }, 2);
    ch ("lfoshape", "LFO Shape", StringArray { "Sine", "Triangle", "Saw", "Square", "Random" }, 0);
    fl ("swing", "Swing", 0, 0.75f, 0, pct);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "play", 1 }, "Play (own clock)", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "drumsonly", 1 }, "Drums Only", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "buzz", 1 }, "Buzz Rolls", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "buzzamt", 1 }, "Buzz Amount", NormalisableRange<float> (0.0f, 1.0f), 0.6f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "song", 1 }, "Song Mode", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "midiout", 1 }, "MIDI Out", false));
    fl ("xyx", "XY Filter", 0, 1, 0.5f, [] (float x, int) { return x < 0.47f ? "LP " + String (roundToInt ((0.47f - x) / 0.47f * 100)) + "%" : x > 0.53f ? "HP " + String (roundToInt ((x - 0.53f) / 0.47f * 100)) + "%" : String ("open"); });
    fl ("xyy", "XY Heat", 0, 1, 0, pct);
    fl ("mspace", "Macro Space", 0, 1, 0, pct);
    fl ("mlength", "Macro Length", 0, 1, 0.5f, [] (float x, int) { return x < 0.49f ? "short " + String (roundToInt ((0.5f - x) * 200)) + "%" : x > 0.51f ? "long " + String (roundToInt ((x - 0.5f) * 200)) + "%" : String ("as set"); });
    fl ("morph", "Scene Morph", 0, 1, 0, pct);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "songbars", 1 }, "Song Bars", StringArray { "2 bars", "4 bars", "8 bars", "16 bars" }, 2));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "buzzhz", 1 }, "Buzz Speed", NormalisableRange<float> (12.0f, 80.0f, 0.0f, 0.6f), 38.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " Hz"; })));
    fl ("tempo", "Tempo (own clock)", 60, 240, 150, [] (float x, int) { return String (roundToInt (x)) + " BPM"; });
    fl ("brutal", "Brutal", 0, 1, 0.35f, pct);
    fl ("human", "Human", 0, 1, 0.45f, pct);
    ch ("clip", "Clip Mode", StringArray { "Soft", "Hard", "Fold", "DESTROY" }, 0);
    fl ("pump", "Pump", 0, 1, 0, pct);
    ch ("dlytime", "Delay Time", StringArray { "1/16", "1/8", "1/8 dotted", "1/4", "1/8 triplet" }, 1);
    fl ("dlyfb", "Delay Feedback", 0, 0.95f, 0.45f, pct);
    fl ("revsize", "Reverb Size", 0, 1, 0.5f, pct);
    fl ("pad", "Pad", 0, 1, 0.0f, pct);
    fl ("evolve", "Evolve", 0, 1, 0.0f, pct);
    ch ("padkey", "Pad Key", StringArray { "Key C", "Key C#", "Key D", "Key D#", "Key E", "Key F", "Key F#", "Key G", "Key G#", "Key A", "Key A#", "Key B" }, 9);
    ch ("padchords", "Pad Chords", StringArray { "Dark (i VI III VII)", "Dream (I V vi IV)", "Float (i iv)", "Drone (one chord)" }, 0);
    ch ("autofill", "Auto Fill", StringArray { "Fill off", "Fill every 4", "Fill every 8" }, 0);
    fl ("volume", "Volume", -30, 6, -3, [] (float x, int) { return String (x, 1) + " dB"; });
    return layout;
}

//==============================================================================
const std::vector<BruteCatProcessor::Preset>& BruteCatProcessor::presets()
{
    static const std::vector<Preset> list {
        { "Raw Anthem",          "HARDSTYLE",  Hardstyle,  11, 150 },
        { "Reverse Bass Rave",   "HARDSTYLE",  Hardstyle,  23, 155 },
        { "Rotterdam Terror",    "GABBER",     Gabber,     31, 190 },
        { "Thunderdome",         "GABBER",     Gabber,     47, 175 },
        { "Warehouse 4AM",       "INDUSTRIAL", Industrial, 53, 132 },
        { "Rust and Rumble",     "INDUSTRIAL", Industrial, 61, 138 },
        { "Atlanta Night",       "TRAP",       Trap,       71, 140 },
        { "Drill Bounce",        "TRAP",       Trap,       79, 144 },
        { "Drift Phonk",         "PHONK",      Phonk,      83, 135 },
        { "Cowbell Cult",        "PHONK",      Phonk,      97, 128 },
        { "Amen Shredder",       "BREAKCORE",  Breakcore, 101, 180 },
        { "Pills and Breaks",    "BREAKCORE",  Breakcore, 113, 172 },
        { "Drukqs Machine",      "APHEX",      Aphex,     127, 160 },
        { "Ventolin Hands",      "APHEX",      Aphex,     131, 128 },
        { "Polymeter Garden",    "APHEX",      Aphex,     149, 110 },
        { "Rainy Window",        "LO-FI",      LoFi,      151,  82 },
        { "Dusty Sunday",        "LO-FI",      LoFi,      163,  88 },
        { "Drill Bells",         "DRILL'N'BASS", DrillBass, 173, 176 },
        { "Snare Avalanche",     "DRILL'N'BASS", DrillBass, 181, 168 },
        { "Cornish Acid Rain",   "DRILL'N'BASS", DrillBass, 191, 182 },
        { "Glass Clockwork",     "CLEAN IDM",  CleanIDM,  201, 128 },
        { "Ghost Layers",        "CLEAN IDM",  CleanIDM,  211, 142 },
        { "Seven Against Four",  "CLEAN IDM",  CleanIDM,  223, 118 },
        { "Ver11",               "HYPER DRILL", HyperDrill, 233, 184 },
        { "Snare Furnace",       "HYPER DRILL", HyperDrill, 241, 188 },
        { "Meltdown Breaks",     "HYPER DRILL", HyperDrill, 257, 190 },
        { "Minipop Machine",     "ACID IDM",   AcidIDM,   263, 122 },
        { "Cirklon Funk",        "ACID IDM",   AcidIDM,   271, 112 },
        { "Fax Garden",          "ACID IDM",   AcidIDM,   283, 128 },
        { "Window Seat",         "GLITCH FUNK", GlitchFunk, 293, 106 },
        { "Licking Breaks",      "GLITCH FUNK", GlitchFunk, 307, 112 },
        { "Chopped Velvet",      "GLITCH FUNK", GlitchFunk, 311, 104 },
        { "Daddy Machine",       "INDUSTRIAL BREAKS", IndustrialBreaks, 317, 142 },
        { "Scream Factory",      "INDUSTRIAL BREAKS", IndustrialBreaks, 331, 136 },
        { "Teeth and Wires",     "INDUSTRIAL BREAKS", IndustrialBreaks, 337, 148 },
        { "Tape Sunrise",        "AMBIENT ANALOG", AmbientAnalog, 347, 98 },
        { "Heliosphere",         "AMBIENT ANALOG", AmbientAnalog, 353, 104 },
        { "Warm Static",         "AMBIENT ANALOG", AmbientAnalog, 359, 90 },
        { "Chicago Juke",        "FOOTWORK",   Footwork,  367, 160 },
        { "Teklife Hands",       "FOOTWORK",   Footwork,  373, 158 },
        { "Battle Circle",       "FOOTWORK",   Footwork,  379, 162 },
        { "Amen Rinse",          "JUNGLE / DNB", Jungle,  383, 172 },
        { "Rollers Only",        "JUNGLE / DNB", Jungle,  389, 174 },
        { "Dread Bass Pressure", "JUNGLE / DNB", Jungle,  397, 168 },
        { "Sunday Two Step",     "UK GARAGE",  UKGarage,  401, 132 },
        { "Pirate Radio",        "UK GARAGE",  UKGarage,  409, 134 },
        { "Shuffle Club",        "UK GARAGE",  UKGarage,  419, 130 },
        { "Berlin Basement",     "TECHNO",     Techno,    421, 130 },
        { "Minimal Clicks",      "TECHNO",     Techno,    431, 126 },
        { "Hypnotic Loop",       "TECHNO",     Techno,    433, 134 },
        { "Cat Brain Dance",     "BRAINDANCE", Braindance, 439, 128 },
        { "Rephlex Garden",      "BRAINDANCE", Braindance, 443, 136 },
        { "Toy Box Rave",        "BRAINDANCE", Braindance, 449, 142 },
        { "Fog Over Berlin",     "DUB TECHNO", DubTechno, 457, 120 },
        { "Chord Echo Chamber",  "DUB TECHNO", DubTechno, 461, 124 },
        { "Deep Space Basement", "DUB TECHNO", DubTechno, 463, 118 },
        { "Roygbiv Afternoon",   "DOWNTEMPO",  Downtempo, 467,  88 },
        { "Hexagon Sun",         "DOWNTEMPO",  Downtempo, 479,  84 },
        { "Old Film Reel",       "DOWNTEMPO",  Downtempo, 487,  92 },
        { "Frozen Clicks",       "GLITCH AMBIENT", GlitchAmbient, 491, 90 },
        { "Snow on the Modem",   "GLITCH AMBIENT", GlitchAmbient, 499, 76 },
        { "Crystal Dust",        "GLITCH AMBIENT", GlitchAmbient, 503, 96 },
        { "Fire Circle",         "RITUAL",     Ritual,    509, 84 },
        { "Temple of Cats",      "RITUAL",     Ritual,    521, 76 },
        { "Moon Drums",          "RITUAL",     Ritual,    523, 90 },
        { "Never Twice",         "GENERATIVE", Generative, 541, 124 },
        { "Living Machine",      "GENERATIVE", Generative, 547, 132 },
        { "Cellular Groove",     "GENERATIVE", Generative, 557, 116 },
    };
    return list;
}
int BruteCatProcessor::getNumPrograms() { return (int) presets().size(); }
const String BruteCatProcessor::getProgramName (int i) { return isPositiveAndBelow (i, getNumPrograms()) ? String (presets()[(size_t) i].name) : String(); }

void BruteCatProcessor::setParam (const String& id, float value)
{
    if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (value));
}

void BruteCatProcessor::applyPreset (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    const auto& pr = presets()[(size_t) index];
    Random r (pr.seed);
    setParam ("style", (float) pr.style);
    setParam ("tempo", pr.tempo);
    makeKit (pr.style, r);
    for (int pat = 0; pat < numPatterns; ++pat)
        for (int v = 0; v < numVoices; ++v)
        {
            Random lr (pr.seed * 1000 + pat * 17 + v);
            makeLane (patterns[(size_t) pat].tracks[(size_t) v], v, pr.style, lr);
        }
    currentPreset = index;
}

//==============================================================================
// ---- the styles: which engine plays which role, and how ----
namespace
{
    struct Role { int engine; float pitch, decay, tone, ch, blend; int smp, smode; int drv; float drvamt, cut; int filter; float pan, level, dly, rev; int choke; };
    // a kit is 8 roles; values are a starting point, the random generator varies them
    Role roleFor (int style, int v)
    {
        switch (style)
        {
            case BruteCatProcessor::Hardstyle: { static const Role k[8] {
                { HardKick,  -2, 0.55f, 0.55f, 0.55f, 0.25f, 0, 0, Tube, 0.5f, 1, 0, 0, 1.0f, 0, 0.05f, 0 },
                { Clap,       0, 0.45f, 0.5f,  0.5f,  0,    3, 0, Tape, 0.3f, 1, 0, 0, 0.75f, 0, 0.35f, 0 },
                { HatClosed,  0, 0.15f, 0.6f,  0.4f,  0,    0, 0, Tube, 0.1f, 1, 0, -0.25f, 0.45f, 0, 0.1f, 1 },
                { HatOpen,    0, 0.4f,  0.6f,  0.4f,  0,    0, 0, Tube, 0.1f, 1, 0, 0.25f, 0.45f, 0, 0.15f, 1 },
                { Snare,      0, 0.35f, 0.6f,  0.6f,  0,    3, 0, Tape, 0.3f, 1, 0, 0, 0.6f, 0.1f, 0.3f, 0 },
                { Screech,    0, 0.6f,  0.6f,  0.6f,  0,    0, 0, Fold, 0.4f, 0.75f, 1, 0, 0.5f, 0.3f, 0.3f, 0 },
                { NoiseHit,  12, 0.7f,  0.5f,  0.7f,  0,    0, 0, Tube, 0.2f, 1, 0, 0, 0.35f, 0.2f, 0.5f, 0 },
                { Zap,        0, 0.3f,  0.6f,  0.5f,  0,    0, 0, Tube, 0.2f, 1, 0, 0.4f, 0.4f, 0.4f, 0.2f, 0 } }; return k[v]; }
            case BruteCatProcessor::Gabber: { static const Role k[8] {
                { HardKick,  -1, 0.45f, 0.7f,  0.9f,  0.2f, 1, 0, Fold, 0.6f, 1, 0, 0, 1.0f, 0, 0.0f, 0 },
                { HatClosed,  0, 0.12f, 0.7f,  0.6f,  0,    0, 0, Crush, 0.3f, 1, 0, -0.3f, 0.4f, 0, 0.1f, 1 },
                { Clap,       0, 0.4f,  0.6f,  0.7f,  0,    3, 0, HardClip, 0.5f, 1, 0, 0, 0.7f, 0, 0.3f, 0 },
                { HatOpen,    0, 0.35f, 0.7f,  0.5f,  0,    0, 0, Crush, 0.3f, 1, 0, 0.3f, 0.4f, 0, 0.1f, 1 },
                { Snare,      0, 0.3f,  0.7f,  0.7f,  0,    3, 0, HardClip, 0.5f, 1, 0, 0, 0.6f, 0, 0.2f, 0 },
                { Metal,      0, 0.4f,  0.5f,  0.8f,  0,    0, 0, Fold, 0.5f, 1, 0, 0.2f, 0.45f, 0.3f, 0.2f, 0 },
                { Glitch,    12, 0.25f, 0.4f,  0.7f,  0.3f, 3, 2, RateCrush, 0.5f, 1, 0, -0.2f, 0.4f, 0.2f, 0, 0 },
                { NoiseHit,   0, 0.6f,  0.6f,  0.8f,  0,    0, 0, Tube, 0.4f, 1, 0, 0, 0.35f, 0.2f, 0.4f, 0 } }; return k[v]; }
            case BruteCatProcessor::Industrial: { static const Role k[8] {
                { RumbleKick, -3, 0.6f, 0.45f, 0.6f,  0,    2, 0, Tape, 0.5f, 1, 0, 0, 1.0f, 0, 0.15f, 0 },
                { Metal,      -5, 0.35f, 0.4f, 0.7f,  0.3f, 2, 2, Tube, 0.4f, 0.8f, 3, -0.3f, 0.55f, 0.35f, 0.4f, 0 },
                { HatClosed,  0, 0.15f, 0.4f,  0.7f,  0,    0, 0, Tape, 0.3f, 1, 0, 0.3f, 0.4f, 0, 0.2f, 1 },
                { Clap,       -3, 0.5f, 0.35f, 0.5f,  0,    3, 0, Tape, 0.4f, 1, 0, 0, 0.6f, 0.2f, 0.6f, 0 },
                { NoiseHit,   -5, 0.4f, 0.3f,  0.6f,  0.4f, 8, 3, Crush, 0.3f, 1, 0, 0.2f, 0.45f, 0.3f, 0.3f, 0 },
                { FmPerc,     0, 0.3f,  0.3f,  0.6f,  0,    0, 0, Tube, 0.3f, 1, 0, -0.4f, 0.45f, 0.4f, 0.3f, 0 },
                { Tom,        -7, 0.5f, 0.3f,  0.5f,  0,    0, 0, Tape, 0.5f, 1, 0, 0.3f, 0.5f, 0.2f, 0.4f, 0 },
                { HatOpen,    -2, 0.5f, 0.35f, 0.7f,  0,    0, 0, Tape, 0.3f, 1, 0, -0.2f, 0.35f, 0, 0.3f, 1 } }; return k[v]; }
            case BruteCatProcessor::Trap: { static const Role k[8] {
                { Bass808,    -7, 0.75f, 0.4f, 0.5f,  0,    0, 0, Tube, 0.35f, 1, 0, 0, 1.0f, 0, 0, 0 },
                { Snare,      2, 0.35f, 0.7f,  0.6f,  0,    3, 0, Tape, 0.25f, 1, 0, 0, 0.75f, 0, 0.25f, 0 },
                { Clap,       0, 0.4f,  0.6f,  0.4f,  0,    3, 0, Tape, 0.2f, 1, 0, 0, 0.6f, 0, 0.3f, 0 },
                { HatClosed,  3, 0.1f,  0.8f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.15f, 0.4f, 0, 0.05f, 1 },
                { HatOpen,    3, 0.35f, 0.8f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, -0.2f, 0.35f, 0, 0.1f, 1 },
                { Rim,        0, 0.2f,  0.5f,  0.5f,  0,    0, 0, Tube, 0.1f, 1, 0, 0.3f, 0.4f, 0.3f, 0.2f, 0 },
                { Kick808,    0, 0.3f,  0.6f,  0.5f,  0,    0, 0, Tube, 0.3f, 1, 0, 0, 0.8f, 0, 0, 0 },
                { FmPerc,     12, 0.25f, 0.5f, 0.4f,  0,    0, 0, Tube, 0.1f, 1, 0, -0.4f, 0.35f, 0.5f, 0.3f, 0 } }; return k[v]; }
            case BruteCatProcessor::Phonk: { static const Role k[8] {
                { Kick808,    -2, 0.45f, 0.6f, 0.6f,  0,    0, 0, Tube, 0.4f, 1, 0, 0, 1.0f, 0, 0, 0 },
                { Bass808,    -5, 0.65f, 0.6f, 0.6f,  0,    0, 0, Tube, 0.5f, 1, 0, 0, 0.85f, 0, 0, 0 },
                { Cowbell,    0, 0.45f, 0.5f,  0.4f,  0,    0, 0, Tape, 0.4f, 0.75f, 1, 0.2f, 0.6f, 0.3f, 0.25f, 0 },
                { Snare,      0, 0.35f, 0.6f,  0.7f,  0,    3, 0, Tape, 0.35f, 1, 0, 0, 0.7f, 0, 0.3f, 0 },
                { HatClosed,  0, 0.12f, 0.6f,  0.4f,  0,    0, 0, Crush, 0.2f, 1, 0, 0.2f, 0.4f, 0, 0.1f, 1 },
                { Clap,       0, 0.4f,  0.5f,  0.5f,  0,    3, 0, Tape, 0.3f, 1, 0, 0, 0.55f, 0, 0.3f, 0 },
                { Stab,       0, 0.4f,  0.5f,  0.3f,  0.3f, 3, 3, Tape, 0.4f, 0.7f, 1, -0.2f, 0.4f, 0.3f, 0.35f, 0 },
                { HatOpen,    0, 0.35f, 0.6f,  0.4f,  0,    0, 0, Crush, 0.2f, 1, 0, -0.2f, 0.35f, 0, 0.1f, 1 } }; return k[v]; }
            case BruteCatProcessor::Breakcore: { static const Role k[8] {
                { Kick808,    0, 0.3f,  0.6f,  0.4f,  0,    0, 0, Tube, 0.4f, 1, 0, 0, 0.95f, 0, 0.05f, 0 },
                { Snare,      2, 0.3f,  0.7f,  0.5f,  0,    3, 0, HardClip, 0.4f, 1, 0, 0, 0.8f, 0, 0.2f, 0 },
                { HatClosed,  0, 0.1f,  0.7f,  0.5f,  0,    0, 0, Crush, 0.2f, 1, 0, 0.3f, 0.4f, 0, 0.05f, 1 },
                { Glitch,     0, 0.25f, 0.4f,  0.8f,  0.4f, 3, 2, RateCrush, 0.4f, 1, 0, -0.3f, 0.45f, 0.2f, 0.1f, 0 },
                { HardKick,   0, 0.35f, 0.6f,  0.7f,  0,    0, 0, Fold, 0.5f, 1, 0, 0, 0.7f, 0, 0, 0 },
                { Clap,       0, 0.35f, 0.6f,  0.6f,  0,    3, 0, Tape, 0.3f, 1, 0, 0, 0.55f, 0.2f, 0.4f, 0 },
                { Zap,        0, 0.2f,  0.7f,  0.4f,  0,    0, 0, Tube, 0.3f, 1, 0, 0.4f, 0.4f, 0.4f, 0.2f, 0 },
                { NoiseHit,   0, 0.3f,  0.6f,  0.6f,  0.5f, 1, 1, Crush, 0.5f, 1, 0, -0.2f, 0.4f, 0, 0.3f, 0 } }; return k[v]; }
            case BruteCatProcessor::AcidIDM: { static const Role k[8] {   // fat analogue drums, swing, a funky bassline
                { Kick909,    -3, 0.4f, 0.4f,  0.5f,  0,    0, 0, Tape, 0.3f, 1, 0, 0, 0.95f, 0, 0.05f, 0 },
                { Snare,      0, 0.3f,  0.6f,  0.5f,  0,    0, 0, Tape, 0.2f, 1, 0, 0.05f, 0.75f, 0, 0.15f, 0 },
                { HatClosed,  0, 0.08f, 0.6f,  0.3f,  0,    0, 0, Tape, 0.1f, 1, 0, 0.25f, 0.4f, 0, 0.05f, 1 },
                { HatOpen,    0, 0.35f, 0.6f,  0.3f,  0,    0, 0, Tape, 0.1f, 1, 0, -0.25f, 0.35f, 0, 0.1f, 1 },
                { Bass808,    -2, 0.35f, 0.7f, 0.4f,  0,    0, 0, Tube, 0.4f, 0.55f, 1, 0, 0.7f, 0, 0, 0 },
                { Conga,      0, 0.3f,  0.5f,  0.4f,  0,    0, 0, Tape, 0.0f, 1, 0, 0.4f, 0.45f, 0.15f, 0.15f, 0 },
                { Rim,        0, 0.15f, 0.5f,  0.5f,  0,    0, 0, Tape, 0.0f, 1, 0, -0.35f, 0.4f, 0.2f, 0.15f, 0 },
                { Clap,       0, 0.35f, 0.5f,  0.5f,  0,    0, 0, Tape, 0.1f, 1, 0, 0, 0.5f, 0, 0.3f, 0 } }; return k[v]; }
            case BruteCatProcessor::GlitchFunk: { static const Role k[8] {   // a groovy, sexy break, chopped up every two bars
                { Kick909,    -2, 0.35f, 0.45f, 0.45f, 0,   0, 0, Tube, 0.2f, 1, 0, 0, 0.95f, 0, 0.05f, 0 },
                { Snare,      2, 0.3f,  0.7f,  0.5f,  0,    0, 0, Tape, 0.15f, 1, 0, 0, 0.8f, 0.05f, 0.2f, 0 },
                { HatClosed,  2, 0.07f, 0.7f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.3f, 0.38f, 0, 0.05f, 1 },
                { VoxChop,    0, 0.25f, 0.4f,  0.6f,  0,    0, 0, Tape, 0.2f, 1, 0, -0.3f, 0.4f, 0.25f, 0.3f, 0 },
                { Glitch,     0, 0.1f,  0.5f,  0.4f,  0,    0, 0, Crush, 0.2f, 1, 0, 0.4f, 0.3f, 0.2f, 0.1f, 0 },
                { Clap,       0, 0.35f, 0.5f,  0.5f,  0,    0, 0, Tape, 0.1f, 1, 0, 0, 0.5f, 0, 0.35f, 0 },
                { Shaker,     0, 0.15f, 0.5f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, -0.4f, 0.3f, 0, 0.05f, 0 },
                { Rim,        0, 0.15f, 0.5f,  0.5f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.35f, 0.38f, 0.2f, 0.1f, 0 } }; return k[v]; }
            case BruteCatProcessor::IndustrialBreaks: { static const Role k[8] {   // an angry breakbeat: distorted, metal, screaming
                { HardKick,   -3, 0.35f, 0.5f, 0.6f,  0,    0, 0, Tube, 0.5f, 1, 0, 0, 1.0f, 0, 0.1f, 0 },
                { Snare,      0, 0.3f,  0.7f,  0.6f,  0,    0, 0, HardClip, 0.5f, 1, 0, 0, 0.85f, 0, 0.25f, 0 },
                { HatClosed,  0, 0.08f, 0.6f,  0.5f,  0,    0, 0, Crush, 0.4f, 1, 0, 0.3f, 0.4f, 0, 0.1f, 1 },
                { Metal,      -5, 0.3f, 0.4f,  0.7f,  0,    0, 0, Fold, 0.4f, 1, 0, -0.3f, 0.5f, 0.2f, 0.35f, 0 },
                { VoxChop,    5, 0.25f, 0.3f,  0.9f,  0,    0, 0, Fold, 0.7f, 1, 0, 0.3f, 0.45f, 0.3f, 0.3f, 0 },
                { NoiseHit,   0, 0.3f,  0.6f,  0.8f,  0,    0, 0, HardClip, 0.5f, 1, 0, 0, 0.45f, 0, 0.3f, 0 },
                { Pipe,       -3, 0.4f, 0.4f,  0.6f,  0,    0, 0, Tape, 0.4f, 1, 0, 0.4f, 0.4f, 0.2f, 0.4f, 0 },
                { Crash,      0, 0.6f,  0.5f,  0.5f,  0,    0, 0, Crush, 0.3f, 1, 0, -0.2f, 0.4f, 0, 0.2f, 0 } }; return k[v]; }
            case BruteCatProcessor::AmbientAnalog: { static const Role k[8] {   // soft analogue drums on tape, slow and warm
                { Kick808,    0, 0.45f, 0.35f, 0.35f, 0,    0, 0, Tape, 0.25f, 0.6f, 1, 0, 0.85f, 0, 0.15f, 0 },
                { Snare,      0, 0.35f, 0.4f,  0.35f, 0,    0, 0, Tape, 0.2f, 0.6f, 1, 0, 0.55f, 0.1f, 0.35f, 0 },
                { HatClosed,  -3, 0.1f, 0.35f, 0.25f, 0,    0, 0, Tape, 0.2f, 0.55f, 1, 0.2f, 0.32f, 0, 0.2f, 1 },
                { HatOpen,    -3, 0.4f, 0.35f, 0.25f, 0,    0, 0, Tape, 0.2f, 0.55f, 1, -0.2f, 0.28f, 0, 0.25f, 1 },
                { Clap,       0, 0.4f,  0.35f, 0.4f,  0,    0, 0, Tape, 0.15f, 0.55f, 1, 0, 0.4f, 0.1f, 0.45f, 0 },
                { Shaker,     0, 0.2f,  0.4f,  0.3f,  0,    0, 0, Tape, 0.0f, 0.65f, 1, -0.3f, 0.28f, 0, 0.3f, 0 },
                { Bell,       0, 0.6f,  0.4f,  0.3f,  0,    0, 0, Tape, 0.1f, 0.6f, 1, 0.3f, 0.3f, 0.4f, 0.55f, 0 },
                { Tom,        -5, 0.45f, 0.35f, 0.4f, 0,    0, 0, Tape, 0.15f, 0.6f, 1, 0.3f, 0.45f, 0.1f, 0.3f, 0 } }; return k[v]; }
            case BruteCatProcessor::Footwork: { static const Role k[8] {   // 808 kicks and toms in triplet-ish stabs, fast hats, a vocal chop
                { Kick808,    0, 0.45f, 0.5f,  0.5f,  0,    0, 0, Tube, 0.3f, 1, 0, 0, 0.95f, 0, 0.0f, 0 },
                { Clap,       0, 0.3f,  0.6f,  0.5f,  0,    0, 0, Tape, 0.2f, 1, 0, 0, 0.75f, 0, 0.15f, 0 },
                { HatClosed,  0, 0.06f, 0.7f,  0.3f,  0,    0, 0, Tube, 0.1f, 1, 0, 0.25f, 0.4f, 0, 0.0f, 1 },
                { Tom,        -3, 0.35f, 0.5f, 0.5f,  0,    0, 0, Tube, 0.2f, 1, 0, -0.3f, 0.6f, 0, 0.05f, 0 },
                { VoxChop,    0, 0.2f,  0.5f,  0.5f,  0,    0, 0, Tape, 0.2f, 1, 0, 0.3f, 0.5f, 0.1f, 0.1f, 0 },
                { Rim,        0, 0.12f, 0.6f,  0.5f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.4f, 0.4f, 0, 0.05f, 0 },
                { Snare,      0, 0.25f, 0.6f,  0.5f,  0,    0, 0, Tape, 0.2f, 1, 0, -0.2f, 0.6f, 0, 0.1f, 0 },
                { Bass808,    -2, 0.5f, 0.6f,  0.4f,  0,    0, 0, Tube, 0.4f, 0.6f, 1, 0, 0.7f, 0, 0, 0 } }; return k[v]; }
            case BruteCatProcessor::Jungle: { static const Role k[8] {   // breakbeat drums with a real snare, and a deep sub
                { Kick909,    -2, 0.35f, 0.5f, 0.5f,  0,    0, 0, Tape, 0.3f, 1, 0, 0, 0.9f, 0, 0.05f, 0 },
                { Snare,      2, 0.3f,  0.7f,  0.6f,  0,    0, 0, Tape, 0.25f, 1, 0, 0, 0.85f, 0, 0.2f, 0 },
                { HatClosed,  0, 0.08f, 0.6f,  0.3f,  0,    0, 0, Tape, 0.1f, 1, 0, 0.3f, 0.38f, 0, 0.05f, 1 },
                { Ride,       0, 0.6f,  0.6f,  0.3f,  0,    0, 0, Tape, 0.1f, 1, 0, -0.35f, 0.3f, 0, 0.1f, 0 },
                { Bass808,    -5, 0.7f, 0.4f,  0.3f,  0,    0, 0, Tape, 0.2f, 0.5f, 1, 0, 0.75f, 0, 0, 0 },
                { Snare,      5, 0.15f, 0.7f,  0.4f,  0,    0, 0, Tape, 0.1f, 1, 0, 0.2f, 0.4f, 0, 0.15f, 0 },
                { Shaker,     0, 0.15f, 0.5f,  0.3f,  0,    0, 0, Tape, 0.0f, 1, 0, -0.3f, 0.3f, 0, 0.05f, 0 },
                { Crash,      0, 0.6f,  0.5f,  0.4f,  0,    0, 0, Tape, 0.2f, 1, 0, 0.2f, 0.35f, 0, 0.2f, 0 } }; return k[v]; }
            case BruteCatProcessor::UKGarage: { static const Role k[8] {   // skippy two-step: shuffled kicks, crisp snare, open hats
                { Kick909,    -1, 0.3f, 0.5f,  0.4f,  0,    0, 0, Tube, 0.2f, 1, 0, 0, 0.9f, 0, 0.05f, 0 },
                { Snare,      2, 0.25f, 0.7f,  0.5f,  0,    0, 0, Tape, 0.15f, 1, 0, 0, 0.75f, 0, 0.2f, 0 },
                { HatClosed,  2, 0.07f, 0.7f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.3f, 0.38f, 0, 0.05f, 1 },
                { HatOpen,    0, 0.3f,  0.7f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, -0.3f, 0.35f, 0, 0.1f, 1 },
                { Bass808,    -2, 0.3f, 0.6f,  0.5f,  0,    0, 0, Tube, 0.3f, 0.6f, 1, 0, 0.7f, 0, 0, 0 },
                { Rim,        0, 0.12f, 0.6f,  0.5f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.35f, 0.4f, 0.15f, 0.1f, 0 },
                { Shaker,     0, 0.12f, 0.5f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, -0.4f, 0.3f, 0, 0.05f, 0 },
                { Stab,       0, 0.25f, 0.5f,  0.4f,  0,    0, 0, Tape, 0.1f, 1, 0, 0.2f, 0.4f, 0.25f, 0.3f, 0 } }; return k[v]; }
            case BruteCatProcessor::Techno: { static const Role k[8] {   // a heavy four-on-the-floor, rumble, rides and a hypnotic perc
                { Kick909,    -2, 0.4f, 0.4f,  0.5f,  0,    0, 0, Tube, 0.4f, 1, 0, 0, 1.0f, 0, 0.05f, 0 },
                { RumbleKick, -5, 0.6f, 0.3f,  0.5f,  0,    0, 0, Tape, 0.3f, 0.35f, 1, 0, 0.6f, 0, 0.35f, 0 },
                { HatClosed,  0, 0.07f, 0.6f,  0.3f,  0,    0, 0, Tube, 0.1f, 1, 0, 0.3f, 0.4f, 0, 0.05f, 1 },
                { HatOpen,    0, 0.25f, 0.6f,  0.3f,  0,    0, 0, Tube, 0.1f, 1, 0, -0.2f, 0.42f, 0, 0.1f, 1 },
                { Clap,       0, 0.35f, 0.5f,  0.5f,  0,    0, 0, Tape, 0.1f, 1, 0, 0, 0.6f, 0.1f, 0.35f, 0 },
                { Ride,       0, 0.5f,  0.6f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.35f, 0.3f, 0, 0.1f, 0 },
                { FmPerc,     0, 0.15f, 0.5f,  0.5f,  0,    0, 0, Tube, 0.1f, 1, 0, -0.35f, 0.4f, 0.3f, 0.2f, 0 },
                { Metal,      -5, 0.2f, 0.4f,  0.4f,  0,    0, 0, Tape, 0.2f, 1, 0, 0.3f, 0.3f, 0.3f, 0.3f, 0 } }; return k[v]; }
            case BruteCatProcessor::Braindance: { static const Role k[8] {   // Rephlex-style: a crisp 909, snappy snare with rolls, melodic toms, a squelchy bass
                { Kick909,    -1, 0.32f, 0.5f, 0.45f, 0,    0, 0, Tube, 0.25f, 1, 0, 0, 0.95f, 0, 0.05f, 0 },
                { Snare,      3, 0.22f, 0.75f, 0.55f, 0,    0, 0, Tape, 0.2f, 1, 0, 0, 0.8f, 0.05f, 0.15f, 0 },
                { HatClosed,  3, 0.06f, 0.7f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.3f, 0.36f, 0, 0.05f, 1 },
                { Tom,        0, 0.3f,  0.6f,  0.45f, 0,    0, 0, Tape, 0.15f, 1, 0, -0.25f, 0.55f, 0.2f, 0.15f, 0 },
                { Bass808,    0, 0.22f, 0.8f,  0.7f,  0,    0, 0, Tube, 0.45f, 0.45f, 1, 0, 0.62f, 0.1f, 0.0f, 0 },
                { Glitch,     0, 0.1f,  0.6f,  0.4f,  0,    0, 0, Crush, 0.2f, 1, 0, 0.45f, 0.3f, 0.25f, 0.1f, 0 },
                { Rim,        5, 0.12f, 0.6f,  0.5f,  0,    0, 0, Tube, 0.0f, 1, 0, -0.4f, 0.38f, 0.3f, 0.15f, 0 },
                { Kalimba,    0, 0.35f, 0.6f,  0.4f,  0,    0, 0, Tape, 0.05f, 1, 0, 0.35f, 0.35f, 0.35f, 0.3f, 0 } }; return k[v]; }
            case BruteCatProcessor::DubTechno: { static const Role k[8] {   // Basic Channel: a soft deep kick, a chord drowning in echo, hiss
                { Kick909,    -3, 0.4f, 0.3f,  0.3f,  0,    0, 0, Tape, 0.2f, 0.7f, 1, 0, 0.9f, 0, 0.05f, 0 },
                { RumbleKick, -5, 0.5f, 0.25f, 0.3f,  0,    0, 0, Tape, 0.3f, 0.35f, 1, 0, 0.45f, 0, 0.3f, 0 },
                { HatClosed,  -2, 0.1f, 0.4f,  0.25f, 0,    0, 0, Tape, 0.1f, 0.7f, 1, 0.25f, 0.32f, 0.2f, 0.2f, 1 },
                { Rim,        0, 0.12f, 0.4f,  0.3f,  0,    0, 0, Tape, 0.0f, 0.65f, 1, -0.35f, 0.3f, 0.55f, 0.35f, 0 },
                { Stab,       -12, 0.35f, 0.35f, 0.3f, 0,   0, 0, Tape, 0.15f, 0.4f, 1, 0, 0.42f, 0.75f, 0.55f, 0 },
                { Shaker,     0, 0.15f, 0.35f, 0.2f,  0,    0, 0, Tape, 0.0f, 0.6f, 1, -0.25f, 0.2f, 0.1f, 0.3f, 0 },
                { HatOpen,    -2, 0.35f, 0.4f, 0.25f, 0,    0, 0, Tape, 0.1f, 0.65f, 1, 0.2f, 0.24f, 0.3f, 0.3f, 1 },
                { Bass808,    -12, 0.4f, 0.3f, 0.2f,  0,    0, 0, Tube, 0.1f, 0.35f, 1, 0, 0.55f, 0, 0.0f, 0 } }; return k[v]; }
            case BruteCatProcessor::Downtempo: { static const Role k[8] {   // a slow dusty hip hop beat under a wobbly, nostalgic tune
                { SoftKick,   0, 0.45f, 0.4f,  0.4f,  0,    0, 0, Tape, 0.3f, 0.6f, 1, 0, 0.9f, 0, 0.1f, 0 },
                { Snare,      -2, 0.3f, 0.45f, 0.4f,  0,    3, 0, Tape, 0.3f, 0.6f, 1, 0, 0.62f, 0.05f, 0.3f, 0 },
                { HatClosed,  -4, 0.1f, 0.35f, 0.2f,  0,    0, 0, Tape, 0.2f, 0.5f, 1, 0.2f, 0.3f, 0, 0.15f, 1 },
                { Shaker,     0, 0.2f,  0.35f, 0.3f,  0,    0, 0, Tape, 0.0f, 0.55f, 1, -0.3f, 0.25f, 0, 0.25f, 0 },
                { Bell,       -12, 0.7f, 0.35f, 0.3f, 0,    0, 0, Tape, 0.2f, 0.5f, 1, -0.2f, 0.32f, 0.3f, 0.5f, 0 },
                { Kalimba,    0, 0.5f,  0.4f,  0.4f,  0,    0, 0, Tape, 0.15f, 0.55f, 1, 0.3f, 0.3f, 0.35f, 0.45f, 0 },
                { Rim,        0, 0.12f, 0.4f,  0.4f,  0,    0, 0, Tape, 0.1f, 0.6f, 1, 0.35f, 0.3f, 0.2f, 0.3f, 0 },
                { Bass808,    -12, 0.5f, 0.35f, 0.3f, 0,    0, 0, Tape, 0.25f, 0.4f, 1, 0, 0.6f, 0, 0.0f, 0 } }; return k[v]; }
            case BruteCatProcessor::GlitchAmbient: { static const Role k[8] {   // tiny clicks and crystals floating in a huge space
                { Tick,       0, 0.05f, 0.6f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.4f, 0.32f, 0.3f, 0.45f, 0 },
                { Glitch,     0, 0.08f, 0.5f,  0.3f,  0,    0, 0, RateCrush, 0.15f, 0.7f, 1, -0.45f, 0.26f, 0.5f, 0.5f, 0 },
                { Kalimba,    12, 0.6f, 0.5f,  0.3f,  0,    0, 0, Tape, 0.0f, 0.8f, 1, -0.3f, 0.3f, 0.5f, 0.65f, 0 },
                { Bell,       12, 0.8f, 0.45f, 0.2f,  0,    0, 0, Tape, 0.0f, 0.7f, 1, 0.35f, 0.24f, 0.55f, 0.75f, 0 },
                { SoftKick,   -2, 0.5f, 0.3f,  0.3f,  0,    0, 0, Tape, 0.1f, 0.5f, 1, 0, 0.7f, 0, 0.25f, 0 },
                { Snap,       0, 0.1f,  0.5f,  0.3f,  0,    0, 0, Tube, 0.0f, 0.8f, 1, 0.2f, 0.28f, 0.45f, 0.55f, 0 },
                { HatClosed,  5, 0.04f, 0.6f,  0.2f,  0,    0, 0, Tube, 0.0f, 0.9f, 1, -0.2f, 0.2f, 0.2f, 0.3f, 1 },
                { Woodblock,  7, 0.12f, 0.5f,  0.3f,  0,    0, 0, Tube, 0.0f, 0.8f, 1, 0.5f, 0.24f, 0.5f, 0.5f, 0 } }; return k[v]; }
            case BruteCatProcessor::Ritual: { static const Role k[8] {   // big low toms and hand drums around a fire, a gong in the distance
                { Tom,        -12, 0.6f, 0.35f, 0.4f, 0,    0, 0, Tape, 0.2f, 0.6f, 1, -0.15f, 0.85f, 0, 0.35f, 0 },
                { Boom,       -5, 0.6f, 0.3f,  0.4f,  0,    0, 0, Tape, 0.2f, 0.5f, 1, 0, 0.8f, 0, 0.3f, 0 },
                { Bongo,      0, 0.2f,  0.5f,  0.4f,  0,    0, 0, Tape, 0.0f, 0.8f, 1, 0.35f, 0.45f, 0, 0.3f, 0 },
                { Conga,      -3, 0.3f, 0.45f, 0.4f,  0,    0, 0, Tape, 0.0f, 0.8f, 1, -0.35f, 0.5f, 0, 0.3f, 0 },
                { Shaker,     0, 0.25f, 0.4f,  0.3f,  0,    0, 0, Tape, 0.0f, 0.7f, 1, 0.45f, 0.26f, 0, 0.35f, 0 },
                { Metal,      -12, 0.9f, 0.3f, 0.3f,  0,    0, 0, Tape, 0.1f, 0.45f, 1, 0, 0.3f, 0.2f, 0.8f, 0 },
                { Woodblock,  -5, 0.15f, 0.4f, 0.4f,  0,    0, 0, Tape, 0.0f, 0.8f, 1, -0.45f, 0.32f, 0.2f, 0.4f, 0 },
                { Bell,       -12, 0.8f, 0.35f, 0.3f, 0,    0, 0, Tape, 0.0f, 0.6f, 1, 0.25f, 0.26f, 0.3f, 0.7f, 0 } }; return k[v]; }
            case BruteCatProcessor::Generative: { static const Role k[8] {   // a clean, punchy kit that keeps rewriting itself
                { Kick909,    -2, 0.32f, 0.45f, 0.4f, 0,    0, 0, Tube, 0.2f, 1, 0, 0, 0.95f, 0, 0.05f, 0 },
                { Snare,      2, 0.24f, 0.7f,  0.5f,  0,    3, 0, Tape, 0.15f, 1, 0, 0, 0.78f, 0.05f, 0.15f, 0 },
                { HatClosed,  3, 0.06f, 0.7f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.3f, 0.34f, 0, 0.05f, 1 },
                { Tom,        0, 0.3f,  0.55f, 0.45f, 0,    0, 0, Tape, 0.1f, 1, 0, -0.3f, 0.5f, 0.2f, 0.2f, 0 },
                { Bass808,    0, 0.24f, 0.7f,  0.6f,  0,    0, 0, Tube, 0.3f, 0.5f, 1, 0, 0.6f, 0.1f, 0.0f, 0 },
                { Glitch,     0, 0.1f,  0.6f,  0.4f,  0,    0, 0, Crush, 0.2f, 1, 0, 0.45f, 0.3f, 0.3f, 0.15f, 0 },
                { Rim,        5, 0.12f, 0.6f,  0.5f,  0,    0, 0, Tube, 0.0f, 1, 0, -0.45f, 0.36f, 0.3f, 0.15f, 0 },
                { Bell,       12, 0.45f, 0.5f, 0.3f,  0,    0, 0, Tape, 0.0f, 0.8f, 1, 0.35f, 0.28f, 0.45f, 0.45f, 0 } }; return k[v]; }
            case BruteCatProcessor::HyperDrill: { static const Role k[8] {   // drill'n'bass pushed into the red
                { Kick909,    -2, 0.3f, 0.5f,  0.6f,  0,    0, 0, HardClip, 0.6f, 1, 0, 0, 1.0f, 0, 0.0f, 0 },
                { Snare,      4, 0.25f, 0.8f,  0.6f,  0,    3, 0, HardClip, 0.7f, 1, 0, 0, 0.9f, 0, 0.1f, 0 },
                { HatClosed,  5, 0.07f, 0.8f,  0.5f,  0,    0, 0, Crush, 0.5f, 1, 0, 0.3f, 0.4f, 0, 0.0f, 1 },
                { Snap,       2, 0.15f, 0.7f,  0.6f,  0,    0, 0, Fold, 0.6f, 1, 0, -0.3f, 0.55f, 0, 0.05f, 0 },
                { Crusher,    0, 0.15f, 0.5f,  0.7f,  0,    0, 0, RateCrush, 0.6f, 1, 0, -0.4f, 0.45f, 0, 0.0f, 0 },
                { Glitch,     0, 0.12f, 0.5f,  0.8f,  0.4f, 1, 2, RateCrush, 0.5f, 1, 0, 0.4f, 0.45f, 0.1f, 0.0f, 0 },
                { HardKick,   0, 0.25f, 0.6f,  0.8f,  0,    0, 0, Fold, 0.7f, 1, 0, 0, 0.75f, 0, 0.0f, 0 },
                { NoiseHit,   0, 0.2f,  0.7f,  0.8f,  0.3f, 1, 1, Crush, 0.7f, 1, 0, 0.2f, 0.45f, 0, 0.1f, 0 } }; return k[v]; }
            case BruteCatProcessor::CleanIDM: { static const Role k[8] {   // dry, clean, precise: the magic is in the layers
                { Kick909,    -2, 0.3f, 0.4f,  0.35f, 0,    0, 0, Tube, 0.0f, 1, 0, 0, 0.9f, 0, 0.0f, 0 },
                { Snare,      3, 0.22f, 0.7f,  0.4f,  0,    3, 0, Tube, 0.0f, 1, 0, 0.05f, 0.75f, 0, 0.06f, 0 },
                { HatClosed,  3, 0.06f, 0.7f,  0.2f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.3f, 0.32f, 0, 0.0f, 1 },
                { Rim,        0, 0.12f, 0.6f,  0.4f,  0,    0, 0, Tube, 0.0f, 1, 0, -0.35f, 0.4f, 0, 0.05f, 0 },
                { Tick,       0, 0.08f, 0.6f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.5f, 0.3f, 0, 0.0f, 0 },
                { Snap,       0, 0.12f, 0.55f, 0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, -0.5f, 0.35f, 0, 0.05f, 0 },
                { Conga,      0, 0.2f,  0.45f, 0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.4f, 0.4f, 0, 0.0f, 0 },
                { Shaker,     0, 0.14f, 0.55f, 0.2f,  0,    0, 0, Tube, 0.0f, 1, 0, -0.2f, 0.28f, 0, 0.0f, 0 } }; return k[v]; }
            case BruteCatProcessor::LoFi: { static const Role k[8] {   // soft: lo-fi hip hop, felt and wood
                { SoftKick,   0, 0.4f,  0.4f,  0.4f,  0,    0, 0, Tape, 0.2f, 0.55f, 1, 0, 0.9f, 0, 0.1f, 0 },
                { Brush,      0, 0.4f,  0.4f,  0.5f,  0,    3, 0, Tape, 0.1f, 0.6f, 1, 0, 0.6f, 0, 0.3f, 0 },
                { HatClosed,  -5, 0.1f, 0.3f,  0.2f,  0,    0, 0, Tape, 0.1f, 0.55f, 1, 0.2f, 0.3f, 0, 0.15f, 1 },
                { Shaker,     0, 0.25f, 0.4f,  0.3f,  0,    0, 0, Tape, 0.0f, 0.6f, 1, -0.3f, 0.3f, 0, 0.2f, 0 },
                { Kalimba,    0, 0.5f,  0.5f,  0.5f,  0,    0, 0, Tape, 0.1f, 0.65f, 1, -0.2f, 0.4f, 0.3f, 0.4f, 0 },
                { Woodblock,  0, 0.2f,  0.4f,  0.4f,  0,    0, 0, Tape, 0.0f, 0.7f, 1, 0.3f, 0.35f, 0.2f, 0.3f, 0 },
                { Bell,       0, 0.6f,  0.5f,  0.3f,  0,    0, 0, Tape, 0.0f, 0.65f, 1, 0.2f, 0.3f, 0.4f, 0.5f, 0 },
                { Marimba,    -12, 0.5f, 0.4f, 0.4f,  0,    0, 0, Tape, 0.15f, 0.6f, 1, 0, 0.55f, 0.1f, 0.2f, 0 } }; return k[v]; }
            case BruteCatProcessor::DrillBass: { static const Role k[8] {   // drill'n'bass: tight acoustic-ish kit, a fragile melody on top
                { Kick909,    -3, 0.3f, 0.45f, 0.4f,  0,    0, 0, Tape, 0.25f, 1, 0, 0, 0.9f, 0, 0.05f, 0 },
                { Snare,      3, 0.22f, 0.75f, 0.45f, 0,    3, 0, Tape, 0.2f, 1, 0, 0.05f, 0.8f, 0.05f, 0.2f, 0 },
                { HatClosed,  4, 0.07f, 0.75f, 0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.25f, 0.35f, 0, 0.1f, 1 },
                { Snap,       0, 0.15f, 0.6f,  0.4f,  0,    0, 0, Tube, 0.1f, 1, 0, -0.3f, 0.45f, 0.15f, 0.2f, 0 },
                { Bell,       0, 0.55f, 0.55f, 0.35f, 0,    0, 0, Tape, 0.05f, 0.8f, 1, -0.25f, 0.35f, 0.35f, 0.45f, 0 },
                { Pluck,      12, 0.35f, 0.5f, 0.45f, 0,    0, 0, Tape, 0.1f, 1, 0, 0.3f, 0.35f, 0.4f, 0.35f, 0 },
                { Reese,      -12, 0.55f, 0.35f, 0.4f, 0,   0, 0, Tube, 0.3f, 0.6f, 1, 0, 0.6f, 0, 0.05f, 0 },
                { Glitch,     0, 0.12f, 0.6f,  0.5f,  0,    0, 0, Crush, 0.2f, 1, 0, 0.4f, 0.3f, 0.3f, 0.2f, 0 } }; return k[v]; }
            default: { static const Role k[8] {   // Aphex: clean little machines going wrong in beautiful ways
                { Kick808,    0, 0.35f, 0.4f,  0.4f,  0,    0, 0, Tape, 0.2f, 1, 0, 0, 0.9f, 0, 0.1f, 0 },
                { Snare,      4, 0.25f, 0.8f,  0.4f,  0,    3, 0, Tape, 0.2f, 1, 0, 0.1f, 0.7f, 0.1f, 0.25f, 0 },
                { Glitch,     0, 0.2f,  0.5f,  0.6f,  0,    0, 0, Crush, 0.2f, 1, 0, -0.4f, 0.45f, 0.3f, 0.2f, 0 },
                { FmPerc,     7, 0.2f,  0.6f,  0.5f,  0,    0, 0, Tube, 0.1f, 1, 0, 0.4f, 0.45f, 0.35f, 0.3f, 0 },
                { HatClosed,  5, 0.08f, 0.8f,  0.3f,  0,    0, 0, Tube, 0.0f, 1, 0, 0.2f, 0.35f, 0, 0.15f, 1 },
                { Rim,        0, 0.15f, 0.6f,  0.5f,  0,    0, 0, Tube, 0.1f, 1, 0, -0.3f, 0.4f, 0.4f, 0.3f, 0 },
                { Stab,       0, 0.3f,  0.5f,  0.6f,  0,    0, 0, Tape, 0.2f, 0.8f, 1, 0, 0.35f, 0.4f, 0.45f, 0 },
                { Zap,        12, 0.15f, 0.5f, 0.6f,  0,    0, 0, Tube, 0.1f, 1, 0, 0.3f, 0.3f, 0.5f, 0.3f, 0 } }; return k[v]; }
        }
    }
}

namespace
{
    bool isMelodic (int e) { return e == Bass808 || e == Stab || e == Screech || e == Hoover || e == Reese || e == Siren || e == Pluck
                                   || e == VoxChop || e == Kalimba || e == Marimba || e == Bell; }
    /** DRUMS ONLY: a melodic role becomes a drum that fits the style. */
    Role drumOnly (Role k, int style, int v)
    {
        if (! isMelodic (k.engine)) return k;
        static const int sub[BruteCatProcessor::numStyles][2] {
            { Crash, Tom }, { Metal, NoiseHit }, { Pipe, Shaker }, { Kick808, Snap }, { Kick808, Shaker }, { Ride, Snap }, { Clave, Tick }, { Shaker, Bongo }, { Ride, Shaker }, { Tick, Rim }, { Crusher, Snap }, { Conga, Rim }, { Shaker, Rim }, { Metal, NoiseHit }, { Shaker, Tom }, { Rim, Tom }, { Shaker, Crash }, { Shaker, Rim }, { FmPerc, Metal }, { Tom, Rim }, { Rim, Shaker }, { Shaker, Rim }, { Tick, Woodblock }, { Tom, Bongo }, { Rim, Tom } };
        k.engine = sub[juce::jlimit (0, BruteCatProcessor::numStyles - 1, style)][v & 1];
        k.pitch = 0; k.blend = 0; k.filter = 0; k.cut = 1;
        if (k.engine == Kick808) { k.decay = 0.35f; k.level = 0.85f; }
        return k;
    }
}

void BruteCatProcessor::makeSound (int v, int style, Random& r)
{
    auto k = roleFor (style, v);
    if (p ("drumsonly") > 0.5f) k = drumOnly (k, style, v);
    auto vary = [&r] (float x, float amt) { return jlimit (0.0f, 1.0f, x + (r.nextFloat() * 2 - 1) * amt); };
    setParam (vid (v, "engine"), (float) k.engine);
    setParam (vid (v, "pitch"), k.pitch + (float) (r.nextInt (5) - 2));
    setParam (vid (v, "decay"), vary (k.decay, 0.08f));
    setParam (vid (v, "tone"), vary (k.tone, 0.2f));
    setParam (vid (v, "char"), vary (k.ch, 0.2f));
    setParam (vid (v, "blend"), k.blend > 0 ? vary (k.blend, 0.15f) : 0.0f);
    setParam (vid (v, "smp"), (float) (numKit + k.smp));   // the roles name the odd samples (after the kit)
    setParam (vid (v, "smode"), (float) k.smode);
    setParam (vid (v, "start"), 0);
    setParam (vid (v, "filter"), (float) k.filter);
    setParam (vid (v, "cut"), k.filter ? vary (k.cut, 0.1f) : 1.0f);
    setParam (vid (v, "reso"), k.filter ? vary (0.3f, 0.2f) : 0.1f);
    setParam (vid (v, "drv"), (float) k.drv);
    setParam (vid (v, "drvamt"), vary (k.drvamt, 0.12f));
    setParam (vid (v, "pan"), k.pan);
    setParam (vid (v, "level"), k.level);
    setParam (vid (v, "dly"), k.dly);
    setParam (vid (v, "rev"), k.rev);
    setParam (vid (v, "layer"), 0); setParam (vid (v, "lfodest"), 0); setParam (vid (v, "fx"), 0);
    setParam (vid (v, "choke"), (float) k.choke);

    // REAL KIT: where a real recorded drum suits the voice, it plays it (the synth stays underneath for punch)
    const bool electronicKick = style == Hardstyle || style == Gabber || style == Industrial || style == HyperDrill || style == Trap || style == Phonk;
    if (const int kit = kitFor (k.engine, r.nextInt (6)); kit >= 0)
    {
        float blend = 0.85f;
        if (kit == 0) blend = electronicKick ? 0.0f : 0.35f;                      // acoustic kick: a layer under clean/lo-fi/drill kicks
        else if (k.engine == Clap || k.engine == Snap) blend = 0.75f;
        else if (k.engine == Snare) blend = electronicKick ? 0.65f : 0.9f;
        else if (k.engine == Cowbell && style == Phonk) blend = 0.0f;           // phonk wants the 808 cowbell
        else if (k.engine == Pipe) blend = 0.6f;
        if (blend > 0.0f)
        {
            setParam (vid (v, "smp"), (float) kit);
            setParam (vid (v, "smode"), 0);
            setParam (vid (v, "blend"), blend);
            if (blend >= 0.6f) setParam (vid (v, "pitch"), jlimit (-3.0f, 3.0f, k.pitch * 0.25f + (float) (r.nextInt (3) - 1) * 0.5f));   // real drums barely retuned
            if (k.engine == HatOpen || k.engine == Crash || k.engine == Ride) setParam (vid (v, "decay"), jmax (0.6f, k.decay + 0.25f));
            else setParam (vid (v, "decay"), jmax (0.45f, k.decay + 0.12f));     // let the recording ring out
        }
    }
}

void BruteCatProcessor::makeKit (int style, Random& r)
{
    for (int v = 0; v < numVoices; ++v) makeSound (v, style, r);
    setParam ("revsize", 0.5f); setParam ("dlyfb", 0.45f); setParam ("dlytime", 1);   // start clean: no echo or room left over from the last style
    const float brutal[numStyles] { 0.55f, 0.8f, 0.5f, 0.3f, 0.45f, 0.6f, 0.25f, 0.1f, 0.2f, 0.0f, 0.7f, 0.25f, 0.15f, 0.65f, 0.0f, 0.3f, 0.2f, 0.15f, 0.35f, 0.2f, 0.0f, 0.05f, 0.0f, 0.1f, 0.15f };
    const float pump[numStyles]   { 0.35f, 0.2f, 0.4f, 0.0f, 0.15f, 0.0f, 0.0f, 0.1f, 0.0f, 0.0f, 0.0f, 0.1f, 0.0f, 0.15f, 0.0f, 0.0f, 0.0f, 0.1f, 0.25f, 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f };
    const int clip[numStyles]     { 1, 2, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    setParam ("brutal", brutal[style]); setParam ("pump", pump[style]); setParam ("clip", (float) clip[style]);
    setParam ("swing", style == Trap || style == Phonk ? 0.15f : style == LoFi ? 0.3f + r.nextFloat() * 0.15f : style == Aphex ? r.nextFloat() * 0.3f : 0.0f);
    setParam ("human", style == LoFi ? 0.75f : style == Aphex || style == DrillBass ? 0.25f : style == CleanIDM ? 0.18f : 0.45f);
    if (style == CleanIDM) { setParam ("revsize", 0.25f); setParam ("dlyfb", 0.3f); }
    if (style == HyperDrill) setParam ("human", 0.06f);
    if (style == AcidIDM) { setParam ("swing", 0.22f + r.nextFloat() * 0.12f); setParam ("human", 0.3f); }
    if (style == GlitchFunk) { setParam ("swing", 0.12f + r.nextFloat() * 0.1f); setParam ("human", 0.2f); }
    if (style == IndustrialBreaks) setParam ("human", 0.15f);
    if (style == Braindance) { setParam ("swing", 0.1f + r.nextFloat() * 0.1f); setParam ("human", 0.12f); }
    if (style == UKGarage) { setParam ("swing", 0.45f + r.nextFloat() * 0.1f); setParam ("human", 0.2f); }
    if (style == Footwork || style == Jungle) setParam ("human", 0.15f);
    if (style == Techno) { setParam ("human", 0.08f); setParam ("swing", 0.0f); }
    if (style == AmbientAnalog) { setParam ("swing", 0.08f); setParam ("human", 0.45f); setParam ("revsize", 0.75f); }
    setParam ("pad", style == DubTechno || style == GlitchAmbient || style == AmbientAnalog ? 0.3f : style == Downtempo || style == Ritual ? 0.22f : 0.0f);
    setParam ("padchords", style == Downtempo ? 1.0f : style == GlitchAmbient ? 2.0f : style == Ritual ? 3.0f : 0.0f);
    {
        float ev = 0.0f;
        switch (style)
        {
            case Generative: ev = 0.7f; break;
            case Breakcore: ev = 0.45f; break;
            case GlitchAmbient: ev = 0.4f; break;
            case Aphex: case Braindance: case CleanIDM: case Jungle: case DrillBass: ev = 0.3f; break;
            case Footwork: case GlitchFunk: case AcidIDM: case Downtempo: ev = 0.2f; break;
            default: break;
        }
        setParam ("evolve", ev);
    }
    if (style == Generative) { setParam ("swing", r.nextFloat() * 0.12f); setParam ("human", 0.12f); setParam ("revsize", 0.45f); setParam ("dlytime", 2); setParam ("dlyfb", 0.4f); }
    if (style == DubTechno)     { setParam ("swing", 0.05f); setParam ("human", 0.1f); setParam ("revsize", 0.85f); setParam ("dlytime", 2); setParam ("dlyfb", 0.68f); }
    if (style == Downtempo)     { setParam ("swing", 0.22f + r.nextFloat() * 0.1f); setParam ("human", 0.5f); setParam ("revsize", 0.6f); setParam ("dlytime", 3); setParam ("dlyfb", 0.35f); }
    if (style == GlitchAmbient) { setParam ("swing", 0.0f); setParam ("human", 0.05f); setParam ("revsize", 0.95f); setParam ("dlytime", 4); setParam ("dlyfb", 0.6f); }
    if (style == Ritual)        { setParam ("swing", 0.1f); setParam ("human", 0.35f); setParam ("revsize", 0.8f); setParam ("dlytime", 3); setParam ("dlyfb", 0.3f); }
    for (int v = 0; v < numVoices; ++v) { setParam (vid (v, "mute"), 0); setParam (vid (v, "solo"), 0); }
}

void BruteCatProcessor::makeLane (Track& t, int v, int style, Random& r)
{
    for (auto& s : t.steps) s = Step();
    t.length = 16; t.rate = 1;
    auto k = roleFor (style, v);
    const bool drumsOnly = p ("drumsonly") > 0.5f;
    if (drumsOnly) k = drumOnly (k, style, v);
    auto on = [&t] (int i, float vel = 0.85f, float prob = 1.0f, int rat = 1, float pitch = 0) { auto& s = t.steps[(size_t) (i % maxSteps)]; s.on = true; s.vel = vel; s.prob = prob; s.ratchet = rat; s.pitch = pitch; };
    if (style == Generative) style = Braindance;   // its seed groove; EVOLVE does the rest
    if (style == Braindance)
    {
        // Rephlex braindance: a busy but rock-steady break, snare rolls that speed up into the next bar,
        // toms that play a little tune, a squelchy acid bass, and a rim on its own odd cycle
        t.rate = 1; t.length = 32;
        auto both = [&on] (std::initializer_list<int> steps, float vel, float prob = 1.0f, int rat = 1, float pitch = 0)
        { for (int bar = 0; bar < 2; ++bar) for (int i : steps) on (bar * 16 + i, vel, prob, rat, pitch); };
        static const float pent[] { 0, 3, 5, 7, 10, 12, 15 };
        switch (v)
        {
            case 0: both ({ 0, 6, 10 }, 1.0f); on (r.nextBool() ? 3 : 13, 0.75f); on (r.nextBool() ? 19 : 27, 0.8f); break;
            case 1: both ({ 4, 12 }, 1.0f); on (r.nextBool() ? 7 : 9, 0.35f);
                    for (int i = 28; i < 32; ++i) on (i, 0.45f + 0.12f * (float) (i - 28), 1, i < 30 ? 2 : 4);   // the roll into the next bar
                    break;
            case 2: for (int i = 0; i < 32; ++i) on (i, i % 4 == 2 ? 0.6f : i % 2 ? 0.28f : 0.45f, 1, (i % 16 == 11 && r.nextBool()) ? 3 : 1); break;
            case 3: { int deg = r.nextInt (3);
                      for (int i : { 2, 5, 8, 11, 14, 18, 21, 24 }) { deg = jlimit (0, 6, deg + (r.nextBool() ? 1 : -1)); if (r.nextFloat() < 0.8f) on (i, 0.55f + r.nextFloat() * 0.25f, 1, 1, pent[deg]); }
                      break; }
            case 4: { static const float acid[] { 0, 0, 12, 0, 3, 0, 15, 10, 0, 7, 0, 12, 5, 0, 3, 10 };
                      const int shift = r.nextInt (4) * 2;
                      for (int i = 0; i < 32; ++i) if (r.nextFloat() < (i % 2 ? 0.55f : 0.85f)) on (i, i % 4 == 0 ? 0.9f : 0.6f, 1, 1, acid[(i + shift) % 16]);
                      break; }
            case 5: for (int i = 0; i < 4; ++i) on (r.nextInt (32), 0.45f, 0.85f, 2 + r.nextInt (3)); break;
            case 6: t.length = 7 + 2 * r.nextInt (3); on (0, 0.55f); on (3, 0.4f); if (t.length > 7) on (6, 0.45f); break;
            default: { t.length = 24; int deg = 2 + r.nextInt (3);
                       for (int i = 0; i < 24; i += 3) { deg = jlimit (0, 6, deg + r.nextInt (3) - 1); if (r.nextFloat() < 0.7f) on (i, 0.5f, 1, 1, 12 + pent[deg]); }
                       break; }
        }
        return;
    }
    if (style == DubTechno || style == Downtempo || style == GlitchAmbient || style == Ritual)
    {
        t.rate = 1; t.length = 32;
        auto both = [&on] (std::initializer_list<int> steps, float vel, float prob = 1.0f, int rat = 1, float pitch = 0)
        { for (int bar = 0; bar < 2; ++bar) for (int i : steps) on (bar * 16 + i, vel, prob, rat, pitch); };
        auto soft = [&r] (float v) { return jlimit (0.1f, 1.0f, v + (r.nextFloat() - 0.5f) * 0.15f); };   // no two hits quite alike
        if (style == DubTechno)          // four on the floor, offbeat hats, one minor chord echoing into the fog
            switch (v)
            {
                case 0: for (int i = 0; i < 32; i += 4) on (i, soft (0.9f)); break;
                case 1: for (int i = 2; i < 32; i += 4) on (i, soft (0.4f), 0.8f); break;
                case 2: for (int i = 2; i < 32; i += 4) on (i, soft (0.5f)); break;
                case 3: on (r.nextBool() ? 7 : 11, 0.45f); on (r.nextBool() ? 23 : 29, 0.4f, 0.7f); break;
                case 4: { static const float ch[] { 0, 0, -2, 3, -4 };   // the chord: mostly the same, sometimes it moves
                          const float root = ch[r.nextInt (5)];
                          for (int i : { 3, 10, 19, 26 }) if (r.nextFloat() < 0.75f) on (i, soft (0.6f), 1, 1, i >= 16 && r.nextFloat() < 0.3f ? root + 5 : root);
                          break; }
                case 5: for (int i = 0; i < 32; ++i) on (i, soft (i % 2 ? 0.25f : 0.35f), 0.7f); break;
                case 6: on (r.nextBool() ? 14 : 30, 0.4f); break;
                default: { const float n = r.nextBool() ? 0.0f : -2.0f; for (int i : { 0, 6, 16, 22 }) on (i, soft (0.65f), 0.85f, 1, n); break; }
            }
        else if (style == Downtempo)     // a lazy boom bap, a detuned tune that never quite resolves
            switch (v)
            {
                case 0: both ({ 0 }, soft (0.95f)); on (7, 0.6f); on (10, 0.8f); on (r.nextBool() ? 23 : 26, 0.75f); break;
                case 1: both ({ 4, 12 }, soft (0.8f)); on (r.nextBool() ? 15 : 31, 0.3f, 0.7f); break;
                case 2: for (int i = 0; i < 32; i += 2) on (i, soft (i % 4 ? 0.4f : 0.55f), 0.9f); break;
                case 3: for (int i = 1; i < 32; i += 2) on (i, soft (0.3f), 0.6f); break;
                case 4: { static const float n[] { 0, 2, 4, 7, 9 };   // a slow line on the bell, 1/8 steps
                          t.rate = 2; t.length = 16 + 2 * r.nextInt (3);
                          for (int i = 0; i < t.length; i += 2) if (r.nextFloat() < 0.6f) on (i, soft (0.55f), 1, 1, n[r.nextInt (5)]);
                          break; }
                case 5: { static const float n[] { 12, 14, 16, 19, 21 }; t.length = 28 + r.nextInt (5);
                          for (int k2 = 0; k2 < 3; ++k2) on (r.nextInt (t.length), soft (0.45f), 0.8f, 1, n[r.nextInt (5)]); break; }
                case 6: on (r.nextBool() ? 6 : 14, 0.45f); on (r.nextBool() ? 22 : 28, 0.4f); break;
                default: for (int i : { 0, 10, 16, 26 }) if (r.nextFloat() < 0.8f) on (i, soft (0.6f), 1, 1, i >= 16 ? -5.0f : 0.0f); break;
            }
        else if (style == GlitchAmbient) // every lane its own odd length, so the pattern drifts and never repeats the same way
            switch (v)
            {
                case 0: t.rate = 0; t.length = 23 + r.nextInt (6); for (int k2 = 0; k2 < 5; ++k2) on (r.nextInt (t.length), soft (0.45f), 0.6f, r.nextFloat() < 0.25f ? 3 : 1); break;
                case 1: t.length = 13 + r.nextInt (4); on (r.nextInt (t.length), soft (0.4f), 0.5f, 2 + r.nextInt (3)); break;
                case 2: { static const float n[] { 0, 3, 7, 10, 14 }; t.rate = 2; t.length = 11 + r.nextInt (4);
                          for (int k2 = 0; k2 < 3; ++k2) on (r.nextInt (t.length), soft (0.5f), 0.8f, 1, n[r.nextInt (5)]); break; }
                case 3: { static const float n[] { 0, 5, 7, 12 }; t.rate = 2; t.length = 17 + r.nextInt (4); on (0, 0.45f, 1, 1, n[r.nextInt (4)]); on (r.nextInt (t.length), 0.35f, 0.7f, 1, n[r.nextInt (4)]); break; }
                case 4: on (0, 0.75f); if (r.nextBool()) on (19, 0.5f); break;
                case 5: t.length = 19 + r.nextInt (4); on (r.nextInt (t.length), soft (0.4f), 0.7f); on (r.nextInt (t.length), soft (0.35f), 0.6f); break;
                case 6: t.rate = 0; t.length = 29 + r.nextInt (5); for (int i = 0; i < t.length; i += 3) on (i, soft (0.25f), 0.45f); break;
                default: t.length = 21 + r.nextInt (6); on (r.nextInt (t.length), soft (0.4f), 0.75f, 1, (float) (r.nextInt (3) * 5)); break;
            }
        else                             // Ritual: in 6/8 - triplet eighths, 12 per bar, toms call and the hand drums answer
        {
            t.rate = 4; t.length = 24;
            auto tri = [&on] (std::initializer_list<int> steps, float vel, float prob = 1.0f, float pitch = 0)
            { for (int bar = 0; bar < 2; ++bar) for (int i : steps) on (bar * 12 + i, vel, prob, 1, pitch); };
            switch (v)
            {
                case 0: tri ({ 0, 7 }, soft (0.95f)); on (r.nextBool() ? 21 : 22, 0.8f, 1, 1, -3); break;
                case 1: tri ({ 0 }, soft (0.85f)); if (r.nextBool()) on (18, 0.6f); break;
                case 2: for (int i = 0; i < 24; ++i) if (i % 3 != 0) on (i, soft (i % 3 == 1 ? 0.5f : 0.35f), 0.85f, 1, (float) (r.nextInt (2) * 5)); break;
                case 3: tri ({ 3, 6, 9 }, soft (0.6f), 0.9f); on (23, 0.5f, 1, 2); break;
                case 4: for (int i = 0; i < 24; ++i) on (i, soft (i % 3 == 0 ? 0.4f : 0.25f)); break;
                case 5: on (0, 0.6f); break;                                        // the gong, once every two bars
                case 6: t.length = 10 + r.nextInt (5); on (0, 0.45f); on (r.nextInt (t.length), 0.35f); break;
                default: { static const float n[] { 0, 3, 5, 7, 10 }; on (r.nextBool() ? 6 : 12, 0.4f, 0.8f, 1, n[r.nextInt (5)]); on (18, 0.35f, 0.6f, 1, n[r.nextInt (5)]); break; }
            }
        }
        return;
    }
    if (style == Footwork || style == Jungle || style == UKGarage || style == Techno)
    {
        t.rate = 1; t.length = 32;
        auto both = [&on] (std::initializer_list<int> steps, float vel, float prob = 1.0f, int rat = 1, float pitch = 0)
        { for (int bar = 0; bar < 2; ++bar) for (int i : steps) on (bar * 16 + i, vel, prob, rat, pitch); };
        if (style == Footwork)          // 160: kicks on a 3-3-2-ish grid, hats in 16ths with rolls
            switch (v)
            {
                case 0: both ({ 0, 3, 6, 10, 12 }, 1.0f); if (r.nextBool()) on (29, 0.9f); break;
                case 1: both ({ 8 }, 0.9f); break;                                         // the clap on 3 (half time feel)
                case 2: for (int i = 0; i < 32; ++i) on (i, i % 2 ? 0.35f : 0.55f, 1, (i % 8 == 7 && r.nextBool()) ? 3 : 1); break;
                case 3: both ({ 2, 5, 14 }, 0.75f, 1, 1, 0); on (r.nextBool() ? 23 : 27, 0.7f, 1, 1, 5); break;   // tom stabs
                case 4: { for (int i : { 0, 3, 6, 16, 19, 22 }) on (i, 0.7f, 1, 1, (float) (r.nextInt (3) * 2)); on (30, 0.6f, 1, 3); break; }   // the chopped vocal, repeated
                case 5: both ({ 11 }, 0.5f); break;
                case 6: on (31, 0.5f, 1, 2); break;
                default: both ({ 0, 6 }, 0.8f, 1, 1, 0); on (12, 0.75f, 1, 1, -2); break;
            }
        else if (style == Jungle)       // an amen-style break, ghost snares, a rolling sub
            switch (v)
            {
                case 0: both ({ 0, 10 }, 1.0f); on (r.nextBool() ? 26 : 27, 0.85f); break;
                case 1: both ({ 4, 12 }, 1.0f); break;
                case 2: for (int i = 0; i < 32; i += 2) on (i, i % 4 ? 0.35f : 0.55f); break;
                case 3: for (int i = 0; i < 32; i += 4) on (i, 0.4f); break;
                case 4: { static const float n[] { 0, 0, -2, 3, 5 }; for (int i : { 0, 6, 10, 16, 22, 26 }) on (i, 0.8f, 1, 1, n[r.nextInt (5)]); break; }
                case 5: { for (int i : { 7, 9, 15, 23, 25, 29, 30 }) if (r.nextFloat() < 0.75f) on (i, 0.3f + r.nextFloat() * 0.2f, 1, i == 30 ? 2 : 1); break; }   // ghost notes
                case 6: for (int i = 1; i < 32; i += 2) on (i, 0.3f, 0.8f); break;
                default: on (0, 0.7f); break;
            }
        else if (style == UKGarage)     // 2-step: kick on 1 and the "and" of 3, snare on 2 and 4, heavy swing
            switch (v)
            {
                case 0: both ({ 0, 10 }, 1.0f); if (r.nextBool()) on (r.nextBool() ? 7 : 23, 0.7f); break;
                case 1: both ({ 4, 12 }, 0.95f); break;
                case 2: for (int i = 0; i < 32; ++i) if (i % 4 != 2) on (i, i % 2 ? 0.3f : 0.5f); break;
                case 3: for (int i = 2; i < 32; i += 4) on (i, 0.55f); break;
                case 4: { static const float n[] { 0, 3, 5, 7, 10 }; for (int i : { 0, 3, 10, 14, 16, 19, 26 }) if (r.nextFloat() < 0.8f) on (i, 0.75f, 1, 1, n[r.nextInt (5)]); break; }
                case 5: both ({ 7, 15 }, 0.45f, 0.8f); break;
                case 6: for (int i = 1; i < 32; i += 2) on (i, 0.3f); break;
                default: { static const float n[] { 0, 3, 7 }; on (r.nextBool() ? 6 : 14, 0.55f, 1, 1, n[r.nextInt (3)]); on (r.nextBool() ? 22 : 30, 0.5f, 1, 1, n[r.nextInt (3)]); break; }
            }
        else                            // Techno: a steady four on the floor, the rest slowly turning
            switch (v)
            {
                case 0: for (int i = 0; i < 32; i += 4) on (i, 1.0f); break;
                case 1: for (int i = 2; i < 32; i += 4) on (i, 0.6f); break;                        // the rumble after each kick
                case 2: for (int i = 0; i < 32; ++i) on (i, i % 4 == 2 ? 0.55f : 0.3f); break;
                case 3: for (int i = 2; i < 32; i += 4) on (i, 0.6f); break;
                case 4: both ({ 4, 12 }, 0.8f); break;
                case 5: for (int i = 0; i < 32; i += 2) on (i, 0.35f); break;
                case 6: { t.length = 5 + r.nextInt (3) * 2; on (0, 0.6f, 1, 1, 0); on (3, 0.45f, 1, 1, 7); break; }   // a polymetric perc loop
                default: { t.length = 12; on (r.nextInt (12), 0.4f); break; }
            }
        return;
    }
    if (style == AcidIDM || style == GlitchFunk || style == IndustrialBreaks || style == AmbientAnalog)
    {
        t.rate = 1; t.length = 32;   // two bars of 1/16
        auto both = [&on] (std::initializer_list<int> steps, float vel, float prob = 1.0f, int rat = 1, float pitch = 0)
        { for (int bar = 0; bar < 2; ++bar) for (int i : steps) on (bar * 16 + i, vel, prob, rat, pitch); };
        if (style == AcidIDM)
            switch (v)
            {
                case 0: both ({ 0, 6, 10 }, 1.0f); if (r.nextBool()) on (r.nextBool() ? 13 : 29, 0.8f); if (r.nextBool()) on (19, 0.7f); break;          // funky kick
                case 1: both ({ 4, 12 }, 0.95f); both ({ r.nextBool() ? 7 : 9 }, 0.25f); if (r.nextBool()) on (31, 0.4f); break;                       // snare + ghosts
                case 2: for (int i = 0; i < 32; ++i) on (i, i % 4 == 2 ? 0.7f : i % 2 ? 0.35f : 0.5f); break;                                          // hats, accented off-beats
                case 3: both ({ r.nextBool() ? 14 : 10 }, 0.6f); break;
                case 4:   // the bassline: octaves and fifths, syncopated
                {
                    static const float n[] { 0, 0, 12, 7, -5, 3, 10, 0 };
                    for (int i : { 0, 3, 6, 8, 11, 14, 16, 19, 22, 24, 27, 30 }) if (r.nextFloat() < 0.8f) on (i, 0.75f + r.nextFloat() * 0.2f, 1, 1, n[r.nextInt (8)]);
                    break;
                }
                case 5: for (int i = 0; i < 5; ++i) on (r.nextInt (32), 0.5f + r.nextFloat() * 0.3f, 0.9f, 1, (float) (r.nextInt (3) * 3)); break;   // congas
                case 6: t.length = 12 + r.nextInt (6); for (int i = 0; i < 3; ++i) on (r.nextInt (t.length), 0.5f); break;                               // rim on its own cycle
                default: both ({ 12 }, 0.5f, 0.7f); break;
            }
        else if (style == GlitchFunk)
            switch (v)
            {
                case 0: both ({ 0, 7, 10 }, 1.0f); on (24, 0.85f); break;
                case 1:   // backbeats, then a chopped edit at the end of bar 2
                {
                    both ({ 4, 12 }, 0.95f);
                    on (r.nextBool() ? 9 : 15, 0.3f);
                    const int start = 26 + r.nextInt (2);
                    for (int i = start; i < 32; ++i) on (i, 0.5f + 0.08f * (float) (i - start), 1, i >= 30 ? 3 : 2, r.nextBool() ? 0.0f : 2.0f);
                    break;
                }
                case 2: for (int i = 0; i < 32; ++i) if (i % 8 != 4) on (i, i % 2 ? 0.3f : 0.55f, 1, i % 16 == 15 ? 2 : 1); break;
                case 3: { static const float n[] { 0, 3, 7, 10, 12 }; for (int i : { 2, 11, 18, 27 }) if (r.nextFloat() < 0.8f) on (i, 0.65f, 1, r.nextFloat() < 0.3f ? 2 : 1, n[r.nextInt (5)]); break; }   // vocal chops
                case 4: for (int i = 0; i < 3; ++i) on (r.nextInt (32), 0.45f, 0.8f, 2 + r.nextInt (2)); break;
                case 5: both ({ 12 }, 0.45f, 0.8f); break;
                case 6: for (int i = 1; i < 32; i += 2) on (i, 0.3f); break;
                default: t.length = 10 + r.nextInt (5); on (r.nextInt (t.length), 0.5f); on (r.nextInt (t.length), 0.4f); break;
            }
        else if (style == IndustrialBreaks)
            switch (v)
            {
                case 0: both ({ 0, 2, 10 }, 1.0f); if (r.nextBool()) on (27, 0.9f, 1, 2); break;            // a break kick
                case 1: both ({ 4, 12 }, 1.0f); on (r.nextBool() ? 7 : 15, 0.7f); on (r.nextBool() ? 23 : 31, 0.7f, 1, 2); break;
                case 2: for (int i = 0; i < 32; ++i) on (i, i % 2 ? 0.35f : 0.6f, 0.95f); break;
                case 3: both ({ r.nextBool() ? 6 : 14 }, 0.7f); break;                                      // metal clangs
                case 4: on (r.nextBool() ? 15 : 31, 0.8f, 1, 1, (float) (r.nextInt (7) - 3)); break;      // a scream, now and then
                case 5: on (0, 0.6f); break;
                case 6: both ({ 11 }, 0.5f, 0.8f); break;
                default: on (0, 0.7f); break;                                                             // a crash every two bars
            }
        else   // Ambient Analog: simple, soft, breathing
            switch (v)
            {
                case 0: both ({ 0, 8 }, 0.9f); if (r.nextBool()) on (r.nextBool() ? 27 : 11, 0.55f); break;
                case 1: both ({ 4, 12 }, 0.75f); break;
                case 2: for (int i = 0; i < 32; i += 2) on (i, i % 4 == 2 ? 0.55f : 0.35f); break;
                case 3: on (r.nextBool() ? 14 : 30, 0.5f); break;
                case 4: if (r.nextBool()) both ({ 12 }, 0.35f); break;
                case 5: for (int i = 1; i < 32; i += 2) on (i, 0.25f, 0.85f); break;
                case 6: { static const float n[] { 0, 2, 4, 7, 9, 12 }; t.length = 13 + r.nextInt (6); for (int i = 0; i < 3; ++i) on (r.nextInt (t.length), 0.4f, 0.9f, 1, n[r.nextInt (6)]); break; }
                default: if (r.nextBool()) on (r.nextBool() ? 28 : 30, 0.5f); break;
            }
        return;
    }
    if (style == HyperDrill)
    {
        // two bars that repeat exactly: a solid break, every hit always plays (no dice per step), one fill at the very end
        t.rate = 0; t.length = 64;
        static const int kicks[3][5] { { 0, 10, 20, 22, -1 }, { 0, 6, 18, 20, -1 }, { 0, 10, 14, 20, 28 } };
        const int b = r.nextInt (3);
        switch (v)
        {
            case 0: for (int bar = 0; bar < 2; ++bar) for (int i : kicks[b]) if (i >= 0) on (bar * 32 + i, 1.0f); break;
            case 1:
            {
                const int ghost = r.nextBool() ? 14 : 18;
                for (int bar = 0; bar < 2; ++bar) { on (bar * 32 + 8, 1.0f); on (bar * 32 + 24, 1.0f); on (bar * 32 + ghost, 0.3f); }
                const int len = 4 + r.nextInt (3);                      // the fill, only at the end of bar 2
                for (int k = 0; k < len; ++k) on (63 - len + 1 + k, 0.55f + 0.45f * (float) k / (float) len, 1.0f, k >= len - 2 ? 3 : 2, (float) k * 0.5f);
                break;
            }
            case 2: t.rate = 1; t.length = 16; for (int i = 0; i < 16; ++i) on (i, i % 2 ? 0.4f : 0.65f); break;   // even hats
            case 3: for (int bar = 0; bar < 2; ++bar) { on (bar * 32 + 8, 0.6f); on (bar * 32 + 24, 0.6f); } break;   // the snap doubles the snare: a fatter backbeat
            case 6: on (0, 0.75f); on (32, 0.75f); break;                                                         // the hard kick on the one
            case 7: on (0, 0.6f); break;                                                                          // a crash of noise every two bars
            default: t.rate = 1; t.length = 32; for (int i = 2; i < 32; i += 4) on (i, 0.35f); break;             // dirt on the off-beats, quiet and even
        }
        return;
    }
    if (style == CleanIDM)
    {
        // layers: every lane its own length and speed, so they drift against each other and the pattern almost never repeats
        static const int lens[8] { 16, 16, 12, 10, 7, 9, 11, 6 };
        static const int rates[8] { 1, 1, 1, 1, 0, 1, 0, 1 };
        t.length = lens[v] + (v >= 2 && r.nextBool() ? r.nextInt (3) - 1 : 0); t.rate = rates[v];
        switch (v)
        {
            case 0:   // kick: on the one, then syncopated, sometimes a soft double
                on (0, 1.0f); on (r.nextBool() ? 7 : 6, 0.85f); on (r.nextBool() ? 10 : 11, 0.8f, 0.85f);
                if (r.nextBool()) on (r.nextBool() ? 3 : 14, 0.55f, 0.6f);
                break;
            case 1:   // snare: 2 and 4, with quiet ghost notes and the odd tiny roll
                on (4, 0.95f); on (12, 0.95f);
                for (int i = 0; i < 4; ++i) on (r.nextInt (16), 0.22f + r.nextFloat() * 0.15f, 0.7f);
                if (r.nextBool()) on (r.nextBool() ? 15 : 11, 0.4f, 0.8f, 3);
                break;
            case 2:   // hats: an even grid with accents and gaps
                for (int i = 0; i < t.length; ++i) if (r.nextFloat() < 0.75f) on (i, i % 3 == 0 ? 0.7f : 0.35f + r.nextFloat() * 0.15f, 0.92f, r.nextFloat() < 0.08f ? 2 : 1);
                break;
            default:  // the little layers: rim, tick, snap, conga, shaker - sparse, each in its own cycle
            {
                const int hits = 2 + r.nextInt (3);
                for (int i = 0; i < hits; ++i) on (r.nextInt (t.length), 0.35f + r.nextFloat() * 0.45f, 0.85f, r.nextFloat() < 0.1f ? 2 : 1);
                break;
            }
        }
        return;
    }
    if (style == DrillBass && ! (drumsOnly && (v == 4 || v == 5 || v == 6)))
    {
        t.rate = 0; t.length = 32;    // 1/32 steps: room for the fast edits
        static const float pent[] { 0, 3, 5, 7, 10, 12, 15, 17 };
        switch (v)
        {
            case 0:   // kick: syncopated, sometimes doubled
                for (int i : { 0, 6, 10, 19, 22 }) if (i == 0 || r.nextFloat() < 0.75f) on (i, 1.0f);
                for (int i = 0; i < 3; ++i) on (r.nextInt (32), 0.7f, 0.5f, r.nextBool() ? 2 : 1);
                break;
            case 1:   // snare: backbeats, then rolls that climb or fall in pitch
            {
                on (8, 1.0f); on (24, 1.0f);
                const int rolls = 1 + r.nextInt (3);
                for (int k = 0; k < rolls; ++k)
                {
                    const int start = r.nextInt (26), len = 3 + r.nextInt (6);
                    const float dir = r.nextBool() ? 1.0f : -1.0f;
                    for (int j = 0; j < len; ++j) on (start + j, 0.45f + 0.5f * (float) j / (float) len, 0.95f, 1 + r.nextInt (4), dir * (float) j * (1.0f + (float) r.nextInt (3)));
                }
                break;
            }
            case 2: for (int i = 0; i < 32; ++i) if (r.nextFloat() < 0.7f) on (i, 0.3f + r.nextFloat() * 0.45f, 0.85f, r.nextFloat() < 0.12f ? 3 : 1); break;   // hats: busy, uneven
            case 3: for (int i = 0; i < 5; ++i) on (r.nextInt (32), 0.6f, 0.7f, 1 + r.nextInt (4), (float) (r.nextInt (13) - 6)); break;                         // snaps and ghosts
            case 4: case 5:   // the fragile melody: pentatonic notes on an odd lane length (it drifts against the beat)
                t.rate = v == 4 ? 1 : 0; t.length = v == 4 ? 13 + r.nextInt (4) : 22 + r.nextInt (7);
                for (int i = 0; i < t.length; ++i) if (r.nextFloat() < 0.4f) on (i, 0.5f + r.nextFloat() * 0.3f, 0.9f, 1, pent[r.nextInt (8)]);
                break;
            case 6: t.rate = 2; t.length = 8; on (0, 0.9f, 1, 1, 0); on (3, 0.8f, 1, 1, r.nextBool() ? 3 : -2); on (6, 0.8f, 0.8f, 1, 5); break;              // a slow reese underneath
            default: t.length = 7 + r.nextInt (9); for (int i = 0; i < 4; ++i) on (r.nextInt (t.length), 0.5f, 0.6f, 2 + r.nextInt (3), (float) (r.nextInt (25) - 12)); break;
        }
        return;
    }
    const bool fourFloor = style == Hardstyle || style == Gabber || style == Industrial;
    if (drumsOnly && ! isMelodic (roleFor (style, v).engine)) {}   // a drum role: as usual below
    else if (drumsOnly)   // the role was melodic: a percussion lane, no pitch
    {
        t.length = 16; t.rate = style == DrillBass || style == Breakcore ? 0 : 1;
        if (k.engine == Crash || k.engine == Ride) { on (0, 0.8f); if (k.engine == Ride) for (int i = 2; i < 16; i += 4) on (i, 0.55f, 0.9f); }
        else if (k.engine == Shaker) for (int i = 1; i < 16; i += 2) on (i, 0.4f, 0.85f);
        else for (int i = 0; i < 3 + r.nextInt (4); ++i) on (r.nextInt (16), 0.5f + r.nextFloat() * 0.35f, 0.8f, r.nextFloat() < 0.2f ? 2 : 1);
        return;
    }
    const int e = k.engine;
    if (e == HardKick || e == RumbleKick || (e == Kick808 && fourFloor))
    {
        if (fourFloor) { for (int i = 0; i < 16; i += 4) on (i, 1.0f); if (style == Gabber && r.nextBool()) on (14, 0.8f); if (style == Industrial && r.nextBool()) on (r.nextBool() ? 7 : 11, 0.6f, 0.7f); }
        else if (style == Breakcore) { t.length = 32; t.rate = 0; static const int amen[] { 0, 4, 10, 18, 20, 26 }; for (int i : amen) on (i, 1.0f); for (int i = 0; i < 4; ++i) on (r.nextInt (32), 0.8f, 0.5f, 1 + r.nextInt (3)); }
        else { on (0, 1.0f); on (r.nextBool() ? 10 : 7, 0.85f); if (r.nextBool()) on (13, 0.7f, 0.6f); }
    }
    else if (e == Kick808)   // trap/phonk/aphex kick
    {
        on (0, 1.0f); on (r.nextBool() ? 6 : 7, 0.8f); if (r.nextBool()) on (10, 0.9f);
        if (style == Aphex) { t.rate = 1; t.length = r.nextBool() ? 16 : 15; if (r.nextBool()) on (r.nextBool() ? 3 : 13, 0.65f, 0.6f); }   // steady, with one odd kick (and maybe a 15-step drift)
    }
    else if (e == Bass808)
    {
        static const float notes[] { 0, 0, 3, 5, 7, -2, 0, 10 };
        on (0, 1.0f, 1, 1, 0); on (r.nextBool() ? 6 : 7, 0.9f, 1, 1, notes[r.nextInt (8)]); on (10, 0.9f, 1, 1, notes[r.nextInt (8)]);
        if (r.nextBool()) on (14, 0.7f, 0.7f, 1, notes[r.nextInt (8)]);
    }
    else if (e == SoftKick) { on (0, 0.95f); on (r.nextBool() ? 7 : 10, 0.8f); if (r.nextBool()) on (r.nextBool() ? 9 : 13, 0.6f, 0.6f); }
    else if (e == Brush) { on (4, 0.85f); on (12, 0.9f); if (r.nextBool()) on (15, 0.4f, 0.5f); }
    else if (e == Shaker) { for (int i = 0; i < 16; i += 2) on (i, 0.35f + (i % 4 == 2 ? 0.2f : 0.0f), 0.85f); }
    else if (e == Kalimba || e == Marimba || e == Bell)
    {
        static const float pent[] { 0, 3, 5, 7, 10, 12, 15 };
        for (int i = 0; i < 2 + r.nextInt (4); ++i) on (r.nextInt (16), 0.5f + r.nextFloat() * 0.3f, 0.8f, 1, pent[r.nextInt (7)]);
    }
    else if (e == Snare || e == Clap)
    {
        if (style == Trap || style == Phonk) { t.length = 16; on (8, 1.0f); if (e == Clap && r.nextBool()) on (8, 0.8f); if (r.nextBool()) on (15, 0.5f, 0.5f); }
        else if (style == Breakcore) { t.length = 32; t.rate = 0; static const int amen[] { 8, 14, 24, 30 }; for (int i : amen) on (i, 1.0f); for (int i = 0; i < 6; ++i) on (r.nextInt (32), 0.6f + r.nextFloat() * 0.3f, 0.6f, 1 + r.nextInt (4)); }
        else if (style == Aphex) { t.rate = 1; t.length = 32; for (int i : { 4, 12, 20, 28 }) on (i, 0.9f);   // a solid backbeat; the edits only at the end of the 2nd bar
            on (r.nextBool() ? 7 : 9, 0.3f, 0.6f); on (r.nextBool() ? 23 : 25, 0.3f, 0.6f);
            for (int i = 29; i < 32; ++i) if (r.nextFloat() < 0.6f) on (i, 0.45f + 0.1f * (float) (i - 29), 1, 2 + (i == 31 ? 1 : 0), (float) (r.nextInt (5) - 2)); }
        else { on (4, 1.0f); on (12, 1.0f); if (style == Gabber || r.nextBool()) on (r.nextBool() ? 15 : 7, 0.6f, 0.6f, r.nextBool() ? 2 : 1); }
    }
    else if (e == HatClosed)
    {
        if (style == Trap || style == Phonk)
        {
            for (int i = 0; i < 16; i += 2) on (i, 0.6f + (i % 4 == 0 ? 0.2f : 0.0f));
            for (int i = 0; i < 3; ++i) on (r.nextInt (16), 0.55f, 1, 2 + r.nextInt (3));   // the rolls
        }
        else if (style == Aphex) { t.rate = 1; t.length = 16; for (int i = 0; i < 16; ++i) on (i, i % 4 == 2 ? 0.6f : i % 2 ? 0.3f : 0.45f, i % 2 ? 0.85f : 1.0f, (i == 15 && r.nextBool()) ? 2 : 1); }   // calm 16ths, a little roll at the end
        else if (style == Breakcore) { t.rate = 0; t.length = 32; for (int i = 0; i < 32; ++i) if (r.nextFloat() < 0.55f) on (i, 0.4f + r.nextFloat() * 0.4f, 0.8f, r.nextFloat() < 0.15f ? 2 : 1); }
        else { for (int i = 2; i < 16; i += 4) on (i, 0.85f); if (style == Industrial) for (int i = 0; i < 16; ++i) if (! t.steps[(size_t) i].on && r.nextFloat() < 0.4f) on (i, 0.4f, 0.8f); }
    }
    else if (e == HatOpen)
    {
        if (fourFloor) { for (int i = 2; i < 16; i += 4) if (r.nextFloat() < 0.5f) on (i, 0.7f); }
        else { on (r.nextBool() ? 6 : 14, 0.7f); }
    }
    else if (e == Cowbell)
    {
        static const float mel[] { 0, 0, 3, 7, 5, 10, 12, -2 };
        for (int i = 0; i < 16; ++i) if (r.nextFloat() < 0.45f) on (i, 0.8f, 1, 1, mel[r.nextInt (8)]);
    }
    else if (e == Screech || e == Stab)
    {
        static const float riff[] { 0, 0, 3, 5, 7, -2, 12 };
        if (style == Hardstyle) { for (int i : { 2, 6, 10, 14 }) on (i, 0.9f, 1, 1, riff[r.nextInt (7)]); }   // the off-beat screech
        else { t.length = r.nextBool() ? 12 : 16; for (int i = 0; i < 3 + r.nextInt (3); ++i) on (r.nextInt (t.length), 0.7f, 0.8f, 1, riff[r.nextInt (7)]); }
    }
    else   // perc, metal, glitch, zap, rim, noise, tom: sparse, odd and alive
    {
        const bool chaos = style == Breakcore;
        if (style == Aphex)   // odd but musical: its own loop length, few hits, notes from one scale, rarely a ratchet
        {
            static const float sc[] { 0, 3, 5, 7, 10, 12 };
            t.rate = 1; t.length = 7 + r.nextInt (6) * 2 - (r.nextBool() ? 1 : 0);
            for (int i = 0; i < 2 + r.nextInt (2); ++i) on (r.nextInt (t.length), 0.5f + r.nextFloat() * 0.3f, 0.85f, r.nextFloat() < 0.15f ? 2 : 1, sc[r.nextInt (6)]);
            return;
        }
        if (chaos) { t.length = 5 + r.nextInt (12); t.rate = r.nextInt (3) == 0 ? 0 : 1; }
        else t.length = r.nextBool() ? 16 : 32;
        const int hits = 1 + r.nextInt (chaos ? 6 : 4);
        for (int i = 0; i < hits; ++i) on (r.nextInt (t.length), 0.5f + r.nextFloat() * 0.4f, chaos ? 0.7f : 0.85f, chaos && r.nextBool() ? 2 + r.nextInt (3) : 1,
                                           chaos ? (float) (r.nextInt (25) - 12) : 0.0f);
    }
}

void BruteCatProcessor::diceSound (int v)  { Random r; makeSound (v, roundToInt (p ("style")), r); currentPreset = -1; }
void BruteCatProcessor::diceRhythm (int v) { Random r; makeLane (track (v), v, roundToInt (p ("style")), r); currentPreset = -1; }
void BruteCatProcessor::diceBeat()
{
    Random r;
    const int style = roundToInt (p ("style"));
    makeKit (style, r);
    for (int v = 0; v < numVoices; ++v) makeLane (track (v), v, style, r);
    static const float lo[numStyles] { 145, 170, 126, 130, 125, 165, 95, 72, 165, 105, 185, 108, 100, 130, 84, 156, 168, 128, 124, 118, 116, 80, 72, 72, 112 }, hi[numStyles] { 158, 200, 142, 150, 145, 190, 175, 92, 185, 150, 192, 130, 116, 152, 108, 162, 176, 136, 136, 150, 126, 95, 100, 92, 138 };
    setParam ("tempo", lo[style] + r.nextFloat() * (hi[style] - lo[style]));
    currentPreset = -1;
}

void BruteCatProcessor::applyFlavour (int v, int engine, int fl)
{
    const auto f = flavour (engine, fl);
    setParam (vid (v, "engine"), (float) engine);
    setParam (vid (v, "tone"), f.tone); setParam (vid (v, "char"), f.character); setParam (vid (v, "decay"), f.decay);
    setParam (vid (v, "drv"), (float) f.drive); setParam (vid (v, "drvamt"), f.driveAmt);
    setParam (vid (v, "filter"), (float) f.filter); setParam (vid (v, "cut"), f.cutoff); setParam (vid (v, "reso"), f.reso);
    setParam (vid (v, "pitch"), f.pitch); setParam (vid (v, "blend"), 0.0f);
    currentPreset = -1;
}

void BruteCatProcessor::euclid (int v, int hits, int rotate)
{
    auto& t = track (v);
    const int n = t.length;
    hits = jlimit (0, n, hits);
    for (int i = 0; i < n; ++i)
    {
        const bool on = hits > 0 && ((i * hits) % n) < hits;    // Bresenham: hits spread as evenly as possible
        auto& s = t.steps[(size_t) ((i + rotate) % n)];
        s.on = on; if (on && s.vel <= 0.01f) s.vel = 0.8f;
    }
    currentPreset = -1;
}

void BruteCatProcessor::clearLane (int v) { for (auto& s : track (v).steps) s = Step(); }

File BruteCatProcessor::exportMidi (int pi)
{
    // the General MIDI drum notes, by what each voice is (so any drum plug-in plays it right)
    auto gmNote = [this] (int v)
    {
        using namespace brute;
        switch (roundToInt (p (vid (v, "engine"))))
        {
            case Kick808: case HardKick: case RumbleKick: case Kick909: case Uptempo: case Zaag: case Boom: case SoftKick: return 36;
            case Snare: case Brush: return 38;
            case Clap: case Snap: return 39;
            case HatClosed: case Shaker: case Tick: return 42;
            case HatOpen: return 46;
            case Tom: case Conga: case Bongo: return 45;
            case Cowbell: return 56;
            case Rim: case Clave: case Woodblock: return 37;
            case Crash: return 49;
            case Ride: case Bell: return 51;
            default: return 60 + v;          // the odd ones above the drums
        }
    };
    const auto& pat = patterns[(size_t) jlimit (0, numPatterns - 1, pi)];
    static const double rates[5] { 0.125, 0.25, 0.5, 1.0 / 6.0, 1.0 / 3.0 };
    const int tpq = 960;
    double total = 4.0;
    for (auto& t : pat.tracks) total = jmax (total, rates[jlimit (0, 4, t.rate)] * jlimit (1, maxSteps, t.length));
    total = std::ceil (total / 4.0) * 4.0;
    MidiMessageSequence seq;
    for (int v = 0; v < numVoices; ++v)
    {
        const auto& t = pat.tracks[(size_t) v];
        const double len = rates[jlimit (0, 4, t.rate)];
        const int L = jlimit (1, maxSteps, t.length);
        for (int64 k = 0; (double) k * len < total - 1e-9; ++k)
        {
            const auto& s = t.steps[(size_t) (k % L)];
            if (! s.on) continue;
            const int rat = jlimit (1, 4, s.ratchet);
            for (int j = 0; j < rat; ++j)
            {
                const double at = ((double) k + (double) j / rat) * len + ((k & 1) ? p ("swing") * len * 0.5 : 0.0) + s.nudge * len * 0.5;
                const int note = jlimit (0, 127, gmNote (v) + (gmNote (v) >= 60 ? roundToInt (s.pitch) : 0));
                const auto vel = (uint8) jlimit (1, 127, roundToInt (s.vel * (j == 0 ? 127.0f : 90.0f)));
                seq.addEvent (MidiMessage::noteOn (10, note, vel), jmax (0.0, at) * tpq);
                seq.addEvent (MidiMessage::noteOff (10, note), (jmax (0.0, at) + len / rat * 0.5) * tpq);
            }
        }
    }
    seq.updateMatchedPairs(); seq.sort();
    MidiFile mf; mf.setTicksPerQuarterNote (tpq); mf.addTrack (seq);
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("Brute-Cat " + String::charToString ((juce_wchar) ('A' + pi)) + " " + String (roundToInt (p ("tempo"))) + "bpm.mid");
    f.deleteFile();
    if (FileOutputStream os (f); os.openedOk()) mf.writeTo (os);
    return f;
}

// what a scene holds: every sound and mix knob - not the transport, the style, the song switches or the scene knobs themselves
static bool sceneParam (const String& id)
{
    static const StringArray skip { "play", "style", "song", "songbars", "morph", "drumsonly", "tempo", "autofill", "padkey", "padchords" };
    for (auto& s : skip) if (id == s || id.endsWith ("_" + s)) return false;
    return true;
}

void BruteCatProcessor::storeScene (int i)
{
    auto& s = scenes[(size_t) jlimit (0, 3, i)]; s.clear();
    for (auto* q : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (q); rp != nullptr && sceneParam (rp->paramID)) s[rp->paramID] = rp->getValue();
}

void BruteCatProcessor::recallScene (int i)
{
    for (auto& [id, val] : scenes[(size_t) jlimit (0, 3, i)])
        if (auto* rp = apvts.getParameter (id)) rp->setValueNotifyingHost (val);
}

void BruteCatProcessor::morphScenes (float t)
{
    if (! hasScene (0) || ! hasScene (1)) return;
    for (auto& [id, a] : scenes[0])
    {
        auto it = scenes[1].find (id);
        if (it == scenes[1].end()) continue;
        auto* rp = apvts.getParameter (id);
        if (rp == nullptr) continue;
        const bool stepped = dynamic_cast<AudioParameterChoice*> (rp) != nullptr || dynamic_cast<AudioParameterBool*> (rp) != nullptr;
        const float v = stepped ? (t < 0.5f ? a : it->second) : a + (it->second - a) * t;     // switches flip halfway
        if (std::abs (rp->getValue() - v) > 1e-4f) rp->setValueNotifyingHost (v);
    }
}

void BruteCatProcessor::mutate()
{
    Random r;
    for (int v = 0; v < numVoices; ++v)
    {
        auto& t = track (v);
        const int L = jlimit (1, maxSteps, t.length);
        std::vector<int> hits; for (int i = 0; i < L; ++i) if (t.steps[(size_t) i].on) hits.push_back (i);
        if (hits.empty()) continue;
        for (int i : hits) t.steps[(size_t) i].vel = jlimit (0.15f, 1.0f, t.steps[(size_t) i].vel + (r.nextFloat() - 0.5f) * 0.15f);   // a touch of dynamics
        if (v == 0 && r.nextFloat() < 0.6f) continue;      // the kick (the anchor) changes less often
        const int moves = 1 + (r.nextFloat() < 0.3f ? 1 : 0);
        for (int m = 0; m < moves; ++m)
        {
            const int from = hits[(size_t) r.nextInt ((int) hits.size())];
            if (v != 0 && from % 4 == 0 && r.nextBool()) continue;          // keep the downbeats steady
            const int to = (from + (r.nextBool() ? 1 : -1) + L) % L;
            if (t.steps[(size_t) to].on) continue;
            if (r.nextFloat() < 0.5f) std::swap (t.steps[(size_t) from], t.steps[(size_t) to]);      // shift a hit by one step
            else { t.steps[(size_t) to] = t.steps[(size_t) from]; t.steps[(size_t) to].vel *= 0.55f; t.steps[(size_t) to].ratchet = 1; }   // or add a ghost next to it
        }
    }
}

bool BruteCatProcessor::loadUserSample (int v, const File& f)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples < 64) return false;
    const int len = (int) jmin<int64> (reader->lengthInSamples, (int64) (reader->sampleRate * 20.0));
    AudioBuffer<float> buf ((int) jmin (2u, reader->numChannels), len);
    reader->read (&buf, 0, len, 0, true, buf.getNumChannels() > 1);
    auto smp = std::make_shared<Sample>();
    smp->rate = reader->sampleRate;
    smp->data.assign ((size_t) len, 0.0f);
    for (int ch = 0; ch < buf.getNumChannels(); ++ch) for (int i = 0; i < len; ++i) smp->data[(size_t) i] += buf.getSample (ch, i) / (float) buf.getNumChannels();
    { const SpinLock::ScopedLockType sl (sampleLock); userSamples[(size_t) v] = smp; }
    userSamplePath[(size_t) v] = f.getFullPathName();
    setParam (vid (v, "smp"), (float) numBuiltIn);
    if (p (vid (v, "blend")) < 0.5f) setParam (vid (v, "blend"), 1.0f);
    return true;
}

//==============================================================================
BruteCatProcessor::BruteCatProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (auto& s : playStep) s = -1;
    for (auto& m : voiceMeter) m = 0.0f;
    for (auto& h : perfHeld) h = false;
    applyPreset (0);
}

bool BruteCatProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (! layouts.getMainInputChannelSet().isDisabled()) return false;
    return layouts.getMainOutputChannelSet() == AudioChannelSet::stereo();
}

void BruteCatProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    for (auto& v : voices) v.prepare (sampleRate);
    for (auto& v : layers) v.prepare (sampleRate);
    recBuf.setSize (2, (int) (sampleRate * 20.0)); recBuf.clear(); resampleState = 0; pendingOffs.clear(); pendingOffs.reserve (512);
    delayBus.setSize (2, samplesPerBlock, false, true, true);
    reverbBus.setSize (2, samplesPerBlock, false, true, true);
    dlyL.assign ((size_t) (sr * 2.5), 0.0f); dlyR.assign (dlyL.size(), 0.0f); dlyPos = 0;
    static const float ms[fdnLines] { 31.3f, 37.1f, 41.9f, 47.3f, 53.9f, 59.1f, 67.3f, 73.7f };
    for (int i = 0; i < fdnLines; ++i) { fdn[i].assign ((size_t) (ms[i] * 0.001f * 2.4f * sr) + 4, 0.0f); fdnPos[i] = 0; fdnLP[i] = 0; }
    ringL.assign ((size_t) (sr * 4.0), 0.0f); ringR.assign (ringL.size(), 0.0f); ringPos = 0;
    limiter.prepare (sampleRate);
    lastPpq = -1; internalPpq = 0;
}

VoiceSettings BruteCatProcessor::settingsFor (int v) const
{
    VoiceSettings s;
    s.engine = roundToInt (p (vid (v, "engine"))); s.pitch = p (vid (v, "pitch")); s.decay = p (vid (v, "decay"));
    s.tone = p (vid (v, "tone")); s.character = p (vid (v, "char")); s.blend = p (vid (v, "blend"));
    s.sampleMode = roundToInt (p (vid (v, "smode"))); s.sampleStart = p (vid (v, "start"));
    s.filter = roundToInt (p (vid (v, "filter"))); s.cutoff = p (vid (v, "cut")); s.reso = p (vid (v, "reso"));
    s.drive = roundToInt (p (vid (v, "drv"))); s.driveAmt = p (vid (v, "drvamt"));
    s.pan = p (vid (v, "pan")); s.level = p (vid (v, "level")); s.delaySend = p (vid (v, "dly")); s.reverbSend = p (vid (v, "rev"));
    s.choke = roundToInt (p (vid (v, "choke")));
    s.fx = roundToInt (p (vid (v, "fx"))); s.fxAmt = p (vid (v, "fxamt"));
    // the macros: LENGTH makes every sound shorter or longer, SPACE sends everything into the delay and reverb
    s.decay = jlimit (0.0f, 1.0f, s.decay + (p ("mlength") - 0.5f) * 0.8f);
    const float space = p ("mspace");
    s.delaySend = jmin (1.0f, s.delaySend + space * 0.35f); s.reverbSend = jmin (1.0f, s.reverbSend + space * 0.6f);
    return s;
}

void BruteCatProcessor::triggerVoice (int v, float vel, float pitch, float lockDecay, float lockTone, int fx)
{
    auto s = settingsFor (v);
    // STEP FX: this one hit gets thrown into the echo or the room, jumps an octave, gets crushed, rung or played backwards
    switch (fx)
    {
        case FxEcho:    s.delaySend = 1.0f; break;
        case FxSpace:   s.reverbSend = 1.0f; break;
        case FxOctUp:   pitch += 12.0f; break;
        case FxOctDown: pitch -= 12.0f; break;
        case FxCrush:   s.fx = 1; s.fxAmt = 0.85f; break;
        case FxRing:    s.fx = 5; s.fxAmt = 0.7f; break;
        case FxReverse: s.reverse = true; break;
        default: break;
    }
    // STEP LOCKS: this one step has its own decay or tone (like the parameter locks on an Elektron)
    if (lockDecay >= 0.0f) s.decay = lockDecay;
    if (lockTone >= 0.0f) s.tone = lockTone;
    // HUMAN: no two hits are the same - like a drummer, or an old machine with warm, drifting parts
    const float hu = p ("human");
    if (hu > 0.001f)
    {
        auto wob = [this] { float x = 0; for (int i = 0; i < 3; ++i) x += rng.nextFloat(); return (x - 1.5f) / 1.5f; };   // soft, mostly small
        pitch   += wob() * hu * 0.25f;                        // up to a quarter semitone
        s.decay  = jlimit (0.0f, 1.0f, s.decay + wob() * hu * 0.04f);
        s.tone   = jlimit (0.0f, 1.0f, s.tone + wob() * hu * 0.06f);
        s.character = jlimit (0.0f, 1.0f, s.character + wob() * hu * 0.05f);
        s.cutoff = jlimit (0.0f, 1.0f, s.cutoff + wob() * hu * 0.03f);
        s.pan    = jlimit (-1.0f, 1.0f, s.pan + wob() * hu * 0.06f);
        s.sampleStart = jlimit (0.0f, 1.0f, s.sampleStart + std::abs (wob()) * hu * 0.004f);
        vel      = jlimit (0.05f, 1.0f, vel * (1.0f + wob() * hu * 0.12f));
    }
    if (s.choke > 0)
        for (int o = 0; o < numVoices; ++o)
            if (o != v && roundToInt (p (vid (o, "choke"))) == s.choke) { voices[(size_t) o].choke(); layers[(size_t) o].choke(); }
    const Sample* smp = nullptr;
    const int si = roundToInt (p (vid (v, "smp")));
    if (si < numBuiltIn)
    {
        // a real kit: pick the take by how hard it's hit, then alternate between neighbours (round robin)
        const int n = numTakes (si);
        const int t = jlimit (0, n - 1, roundToInt (vel * (float) (n - 1)) - (rng.nextBool() ? 1 : 0));
        smp = &builtInSample (si, t);
    }
    else { const SpinLock::ScopedTryLockType sl (sampleLock); if (sl.isLocked()) smp = userSamples[(size_t) v].get(); }
    // the LFO, read at the moment of the hit, locked to the song position: every hit lands on a different part of the wave
    float lfoPitch = 0;
    if (const int dest = roundToInt (p (vid (v, "lfodest"))); dest > 0)
    {
        static const double beats[7] { 16, 8, 4, 2, 1, 0.5, 0.25 };
        const double ph = eventPpq / beats[jlimit (0, 6, roundToInt (p ("lforate")))];
        const float fr = (float) (ph - std::floor (ph));
        float w = 0;
        switch (roundToInt (p ("lfoshape")))
        {
            case 1: w = fr < 0.5f ? fr * 4 - 1 : 3 - fr * 4; break;
            case 2: w = fr * 2 - 1; break;
            case 3: w = fr < 0.5f ? 1.0f : -1.0f; break;
            case 4: { Random rr ((int64) std::floor (ph) * 7919 + v); w = rr.nextFloat() * 2 - 1; break; }
            default: w = std::sin (fr * MathConstants<float>::twoPi); break;
        }
        const float a = p (vid (v, "lfoamt")) * w;
        switch (dest)
        {
            case 1: s.cutoff = jlimit (0.0f, 1.0f, s.cutoff + a * 0.45f); if (s.filter == 0) s.filter = 1; break;
            case 2: lfoPitch = a * 12.0f; break;
            case 3: s.pan = jlimit (-1.0f, 1.0f, s.pan + a); break;
            case 4: s.level = jlimit (0.0f, 1.0f, s.level * (1.0f + 0.6f * a)); break;
            case 5: s.decay = jlimit (0.0f, 1.0f, s.decay + a * 0.35f); break;
            default: break;
        }
    }
    voices[(size_t) v].trigger (s, vel, pitch + lfoPitch, smp, ++hitSeed * 2654435761u);
    // LAYER: a second synth sound under the same hit (e.g. a 909 kick under a real kick)
    if (const int lay = roundToInt (p (vid (v, "layer"))); lay > 0)
    {
        auto ls = s; ls.engine = lay - 1; ls.blend = 0; ls.level = s.level * p (vid (v, "laymix")) * 1.2f; ls.fx = 0;
        layers[(size_t) v].trigger (ls, vel, pitch + lfoPitch + p (vid (v, "laypitch")), nullptr, hitSeed * 2246822519u + 1);
    }
    if (v == 0) pumpEnv = 1.0f;   // the sidechain follows voice 1 (the kick)
}

//==============================================================================
void BruteCatProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    modWheel.process (midi);
    mergeComputerKeyboard (midi, buffer.getNumSamples());
    midiLearn.processMidi (midi);
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (delayBus.getNumSamples() < n) { delayBus.setSize (2, n, false, false, true); reverbBus.setSize (2, n, false, false, true); }
    delayBus.clear(); reverbBus.clear();

    // ---- the clock: the host's when it plays, else our own PLAY button ----
    double bpm = p ("tempo"), ppqStart = 0; bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (pos->getIsPlaying()) { playing = true; ppqStart = pos->getPpqPosition().orFallback (0.0); if (auto b = pos->getBpm()) bpm = *b; }
        }
    hostPlaying.store (playing);
    if (! playing && p ("play") > 0.5f) { playing = true; ppqStart = internalPpq; }
    const double ppqPerSample = bpm / 60.0 / sr;
    const double ppqEnd = ppqStart + ppqPerSample * n;
    if (playing) internalPpq = ppqEnd; else internalPpq = 0;
    if (playing && (! wasPlaying || std::abs (ppqStart - lastPpq) > 0.01)) { /* jumped: nothing special, the grid is absolute */ }
    wasPlaying = playing; lastPpq = ppqEnd;

    // pattern switches happen on the bar
    if (const int q = queuedPattern.load(); q >= 0 && playing)
        if (std::floor (ppqStart / 4.0) != std::floor (ppqEnd / 4.0) || ! wasPlaying) { playPattern = q; queuedPattern = -1; }
    if (! playing && queuedPattern.load() >= 0) { playPattern = queuedPattern.load(); queuedPattern = -1; }
    // SONG: every N bars the next pattern that has something in it (A, B, C ... and round again)
    if (playing && p ("song") > 0.5f && queuedPattern.load() < 0)
    {
        static const double barsFor[4] { 2, 4, 8, 16 };
        const double span = 4.0 * barsFor[jlimit (0, 3, (int) p ("songbars"))];
        if (std::floor (ppqStart / span) != std::floor (ppqEnd / span))
        {
            auto used = [this] (int i) { for (auto& t : patterns[(size_t) i].tracks) for (auto& s : t.steps) if (s.on) return true; return false; };
            for (int j = 1; j <= numPatterns; ++j)
                if (const int c = (playPattern.load() + j) % numPatterns; used (c)) { playPattern = c; editPattern = c; break; }
        }
    }

    // ---- what happens in this block, sample-accurately ----
    struct Ev { int at; int voice; float vel, pitch; float lockDecay = -1.0f, lockTone = -1.0f; int fx = 0; };
    std::vector<Ev> events; events.reserve (64);
    bool anySolo = false;
    for (int v = 0; v < numVoices; ++v) anySolo |= p (vid (v, "solo")) > 0.5f;
    if (playing)
    {
        const auto& pat = patterns[(size_t) playPattern.load()];
        const float swing = p ("swing");
        const bool buzzOn = p ("buzz") > 0.5f;
        const float buzzAmt = p ("buzzamt");
        const double buzzHz = (double) apvts.getRawParameterValue ("buzzhz")->load();
        static const double rates[5] { 0.125, 0.25, 0.5, 1.0 / 6.0, 1.0 / 3.0 };
        // AUTO FILL: the second half of every 4th (or 8th) bar is a fill, by itself
        const float evolve = p ("evolve");
        const int fillEvery = roundToInt (p ("autofill")) == 1 ? 4 : roundToInt (p ("autofill")) == 2 ? 8 : 0;
        auto fillAt = [this, fillEvery] (double pos)
        {
            if (fillHeld.load()) return true;
            if (fillEvery == 0) return false;
            const auto bar = (int64) std::floor (pos / 4.0 + 1e-9);
            return bar % fillEvery == fillEvery - 1 && pos - (double) bar * 4.0 >= 2.0 - 1e-9;
        };
        for (int v = 0; v < numVoices; ++v)
        {
            const auto& tr = pat.tracks[(size_t) v];
            const double len = rates[jlimit (0, 4, tr.rate)];
            const int L = jlimit (1, maxSteps, tr.length);
            const bool audible = ! (p (vid (v, "mute")) > 0.5f) && (! anySolo || p (vid (v, "solo")) > 0.5f);
            const int64 k0 = (int64) std::floor (ppqStart / len) - 1, k1 = (int64) std::floor (ppqEnd / len) + 1;
            for (int64 k = k0; k <= k1; ++k)
            {
                if (k < 0) continue;
                Step fillStep;
                const Step* stp = &tr.steps[(size_t) (k % L)];
                // FILL (held): the snare (voice 2) rolls in 16ths, getting louder and faster each beat; the hats go quiet
                if (tr.rate <= 2 && fillAt ((double) k * len))
                {
                    const double pos = (double) k * len;
                    const int sixteenth = (int) std::floor (pos * 4.0 + 1e-6);
                    if (v == 1 && std::abs (pos * 4.0 - sixteenth) < 1e-6)
                    {
                        const int inBar = sixteenth % 16;
                        fillStep.on = true; fillStep.vel = 0.45f + 0.55f * (float) inBar / 15.0f;
                        fillStep.ratchet = inBar >= 12 ? 3 : inBar >= 8 ? 2 : 1;
                        stp = &fillStep;
                    }
                    else if (v == 2 || v == 3) continue;
                }
                // EVOLVE: every 2 bars the lane is played a little differently - ghost notes appear, hits drop out or roll,
                // the tune moves - but always the same way within those 2 bars, so it still grooves (and the pattern itself never changes)
                Step evolved;
                if (evolve > 0.001f && stp != &fillStep)
                {
                    const auto phrase = (uint32) ((int64) std::floor ((double) k * len / 8.0));
                    const int idx = (int) (k % L);
                    uint32 hsh = (uint32) (phrase * 2654435761u) ^ (uint32) (v * 40503u + 1) ^ (uint32) (idx * 97u + evolveSeed);
                    auto rnd = [&hsh] { hsh ^= hsh << 13; hsh ^= hsh >> 17; hsh ^= hsh << 5; return (float) (hsh & 0xffffff) / (float) 0x1000000; };
                    rnd(); rnd();
                    evolved = *stp;
                    const bool anchor = idx % 4 == 0 && (v == 0 || v == 1);   // the kick and snare on the beat hold the groove
                    if (! evolved.on)
                    {
                        if (rnd() < evolve * (v == 0 ? 0.06f : 0.14f)) { evolved.on = true; evolved.vel = 0.28f + 0.25f * rnd(); evolved.prob = 1.0f; evolved.ratchet = 1; }
                    }
                    else
                    {
                        if (! anchor && rnd() < evolve * 0.12f) evolved.on = false;
                        else
                        {
                            if (rnd() < evolve * 0.12f) evolved.ratchet = 2 + (int) (rnd() * 2.0f);
                            if (rnd() < evolve * 0.15f) evolved.vel = jlimit (0.15f, 1.0f, evolved.vel * (0.6f + 0.7f * rnd()));
                            if (isPitched (v) && rnd() < evolve * 0.25f) { static const float iv[] { -5, -2, 2, 3, 5, 7, 12 }; evolved.pitch += iv[(int) (rnd() * 6.99f)]; }
                            if (evolved.fx == 0 && rnd() < evolve * 0.05f) evolved.fx = rnd() < 0.5f ? FxEcho : FxReverse;
                        }
                    }
                    stp = &evolved;
                }
                const auto& st = *stp;
                if (! st.on) continue;
                const double base = (double) k * len + ((k & 1) ? swing * len * 0.5 : 0.0) + st.nudge * len * 0.5;
                int rat = jlimit (1, 4, st.ratchet);
                // BUZZ: a step with a ratchet becomes a roll so fast it turns into a tone (only while BUZZ is on)
                // BUZZ AMOUNT: how many of the ratchet steps buzz (the same ones every time round) and how loud the buzz is
                const float buzzPick = (float) ((((uint32) (k % L) * 2654435761u) ^ (uint32) (v * 977 + 13)) >> 8 & 0xffff) / 65535.0f;
                const bool buzzing = buzzOn && rat > 1 && buzzPick < buzzAmt * 1.02f;
                if (buzzing) rat = jlimit (2, 96, (int) std::round (buzzHz * len / (ppqPerSample * sr)));
                for (int j = 0; j < rat; ++j)
                {
                    const double at = base + len * j / rat;
                    if (at < ppqStart || at >= ppqEnd) continue;
                    if (j == 0 && rng.nextFloat() > st.prob) break;     // the dice decide this step (all its ratchets)
                    // HUMAN timing: a few milliseconds early or late (never before the block starts)
                    const int jitter = (int) ((rng.nextFloat() * 2.0f - 1.0f) * p ("human") * 0.006 * sr);
                    if (audible) events.push_back ({ jlimit (0, n - 1, (int) ((at - ppqStart) / ppqPerSample) + jmax (0, jitter)), v, st.vel * (buzzing ? (0.25f + 0.75f * buzzAmt) * (0.45f + 0.55f * (float) j / (float) rat)   // the roll swells up into the next hit
                                                                                                                                   : (j == 0 ? 1.0f : 0.62f + rng.nextFloat() * 0.2f)), st.pitch, st.lockDecay, st.lockTone, st.fx });
                }
            }
            playStep[(size_t) v] = (int) ((int64) std::floor (ppqStart / len) % L);
        }
    }
    else for (auto& s : playStep) s = -1;

    // live: MIDI and the pads
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int note = m.getNoteNumber();
        if (m.isNoteOn() && note >= 36 && note < 36 + numVoices) events.push_back ({ meta.samplePosition, note - 36, m.getFloatVelocity(), 0.0f });
        else if (note == 48 + numPerf) { if (m.isNoteOn()) fillHeld = true; else if (m.isNoteOff()) fillHeld = false; }
        else if (note >= 48 && note < 48 + numPerf)
        {
            if (m.isNoteOn()) perfHeld[(size_t) (note - 48)] = true;
            else if (m.isNoteOff()) perfHeld[(size_t) (note - 48)] = false;
        }
    }
    {
        const SpinLock::ScopedTryLockType sl (padLock);
        if (sl.isLocked()) { for (auto& h : padHits) events.push_back ({ 0, h.first, h.second, 0.0f }); padHits.clear(); }
    }
    std::sort (events.begin(), events.end(), [] (const Ev& a, const Ev& b) { return a.at < b.at; });

    // ---- render the voices between the events ----
    float* L = buffer.getWritePointer (0); float* R = buffer.getWritePointer (1);
    float* dL = delayBus.getWritePointer (0); float* dR = delayBus.getWritePointer (1);
    float* rL = reverbBus.getWritePointer (0); float* rR = reverbBus.getWritePointer (1);
    // MIDI OUT: every hit also goes out as a note - drums on channel 10 (GM), anything with a pitch on channel 1 (for a hardware synth like a Poly-D)
    midi.clear();
    if (p ("midiout") > 0.5f)
    {
        for (auto& e : events)
        {
            const int note = midiNoteFor (e.voice, e.pitch);
            const int chn = note >= 0 ? (isPitched (e.voice) ? 1 : 10) : 0;
            if (chn == 0) continue;
            const auto vel = (uint8) jlimit (1, 127, roundToInt (e.vel * 127.0f));
            midi.addEvent (MidiMessage::noteOn (chn, note, vel), e.at);
            pendingOffs.push_back ({ chn, note, (int64) e.at + (int64) (isPitched (e.voice) ? sr * 0.18 : sr * 0.05) });
        }
    }
    for (auto it = pendingOffs.begin(); it != pendingOffs.end();)
    {
        if (it->due < n) { midi.addEvent (MidiMessage::noteOff (it->chn, it->note), (int) jmax ((int64) 0, it->due)); it = pendingOffs.erase (it); }
        else { it->due -= n; ++it; }
    }
    int pos = 0; size_t ei = 0;
    const double evPpq0 = ppqStart, evPpqPerSample = ppqPerSample;
    while (pos < n)
    {
        const int next = ei < events.size() ? jmax (pos, events[ei].at) : n;
        if (next > pos) { for (auto& v : voices) v.render (L + pos, R + pos, dL + pos, dR + pos, rL + pos, rR + pos, next - pos);
                          for (auto& v : layers) v.render (L + pos, R + pos, dL + pos, dR + pos, rL + pos, rR + pos, next - pos); }
        pos = next;
        while (ei < events.size() && events[ei].at <= pos) { eventPpq = evPpq0 + events[ei].at * evPpqPerSample; triggerVoice (events[ei].voice, events[ei].vel, events[ei].pitch, events[ei].lockDecay, events[ei].lockTone, events[ei].fx); ++ei; }
        if (ei >= events.size() && pos < n) { for (auto& v : voices) v.render (L + pos, R + pos, dL + pos, dR + pos, rL + pos, rR + pos, n - pos);
                                              for (auto& v : layers) v.render (L + pos, R + pos, dL + pos, dR + pos, rL + pos, rR + pos, n - pos); pos = n; }
    }
    for (int v = 0; v < numVoices; ++v) voiceMeter[(size_t) v] = jmax (voices[(size_t) v].meter, layers[(size_t) v].meter);
    renderPad (L, R, rL, rR, n, ppqStart, ppqPerSample, playing);

    master (buffer, n, bpm);

    // RESAMPLE: wait for the next bar, then record two bars of what you hear
    if (const int rs = resampleState.load(); rs == 1 || rs == 2)
    {
        int from = 0;
        if (rs == 1)
        {
            if (! playing) return;
            const double nextBar = std::ceil (ppqStart / 4.0) * 4.0;
            if (nextBar >= ppqEnd) return;
            from = jlimit (0, n - 1, (int) ((nextBar - ppqStart) / ppqPerSample));
            recLen = jmin (recBuf.getNumSamples(), (int) (8.0 / ppqPerSample)); recPos = 0;
            resampleState = 2;
        }
        const int take = jmin (n - from, recLen - recPos);
        for (int c = 0; c < 2; ++c) recBuf.copyFrom (c, recPos, buffer, jmin (c, buffer.getNumChannels() - 1), from, take);
        recPos += take;
        if (recPos >= recLen) resampleState = 3;
    }
}


//==============================================================================
// PAD: four notes of a chord in the chosen key, each two slightly detuned saws through a soft, slowly breathing
// low-pass. The chord changes every 2 bars and the notes glide there, so it never clicks. Half of it goes to the reverb.
void BruteCatProcessor::renderPad (float* L, float* R, float* rL, float* rR, int n, double ppqStart, double ppqPerSample, bool playing)
{
    const float level = p ("pad");
    const float targetLevel = playing ? level : 0.0f;
    if (padLevel < 1e-5f && targetLevel < 1e-5f) { padLevel = 0; return; }
    static const int prog[4][4][4] {
        { { 0, 3, 7, 12 }, { -4, 0, 3, 8 }, { 3, 7, 10, 15 }, { -2, 2, 5, 10 } },      // i VI III VII
        { { 0, 4, 7, 11 }, { 7, 11, 14, 19 }, { 9, 12, 16, 21 }, { 5, 9, 12, 16 } },    // I V vi IV (with 7ths)
        { { 0, 3, 7, 10 }, { 5, 8, 12, 15 }, { 0, 3, 7, 14 }, { 5, 8, 12, 17 } },       // i iv, floating
        { { 0, 7, 12, 15 }, { 0, 7, 12, 14 }, { 0, 7, 12, 15 }, { 0, 7, 12, 17 } } };   // one drone, the top note moves
    const int kind = jlimit (0, 3, roundToInt (p ("padchords")));
    const int chord = (int) ((int64) std::floor (ppqStart / 8.0) % 4);
    const float root = 45.0f + (float) roundToInt (p ("padkey")) - 9.0f;   // A2 for key A
    for (int i = 0; i < 4; ++i)
    {
        auto& pn = padNotes[(size_t) i];
        pn.target = 440.0f * std::pow (2.0f, (root + 12.0f + (float) prog[kind][chord][i] - 69.0f) / 12.0f);
        if (pn.freq <= 0) pn.freq = pn.target;
    }
    const float glide = 1.0f - std::exp (-1.0f / (0.25f * (float) sr));
    const float lvlStep = 1.0f - std::exp (-1.0f / (0.8f * (float) sr));   // slow swell in and out
    // the filter breathes once every 4 bars
    const double ph = ppqStart / 16.0;
    const float cut = 500.0f + 900.0f * (0.5f + 0.5f * (float) std::sin ((ph - std::floor (ph)) * MathConstants<double>::twoPi));
    const float a = 1.0f - std::exp (-MathConstants<float>::twoPi * cut / (float) sr);
    const float dt = 1.0f / (float) sr;
    for (int j = 0; j < n; ++j)
    {
        padLevel += lvlStep * (targetLevel - padLevel);
        float l = 0, r = 0;
        for (int i = 0; i < 4; ++i)
        {
            auto& pn = padNotes[(size_t) i];
            pn.freq += glide * (pn.target - pn.freq);
            for (int k = 0; k < 2; ++k)
            {
                const double f = pn.freq * (k ? 1.004 : 0.996);
                pn.phase[k] += f * dt; if (pn.phase[k] >= 1.0) pn.phase[k] -= 1.0;
                const float saw = (float) (pn.phase[k] * 2.0 - 1.0);
                (k ? r : l) += saw;
            }
        }
        for (int c = 0; c < 2; ++c)
        {
            float& x = c ? r : l;
            padLp[c] += a * (x - padLp[c]); padLp2[c] += a * (padLp[c] - padLp2[c]);
            x = padLp2[c] * 0.09f * padLevel;
        }
        L[j] += l * 0.6f; R[j] += r * 0.6f;
        rL[j] += l * 0.5f; rR[j] += r * 0.5f;
    }
    (void) ppqPerSample;
}

File BruteCatProcessor::renderWav()
{
    // a second Brute-Cat with the same state, on its own clock, rendered faster than real time
    BruteCatProcessor twin;
    MemoryBlock state; getStateInformation (state);
    twin.setStateInformation (state.getData(), (int) state.getSize());
    twin.playPattern = twin.editPattern = editPattern.load();
    twin.setParam ("play", 1.0f);
    const double rate = sr > 0 ? sr : 44100.0;
    const int block = 512;
    twin.setRateAndBufferSizeDetails (rate, block);
    twin.prepareToPlay (rate, block);
    static const int barsFor[4] { 2, 4, 8, 16 };
    const int bars = barsFor[jlimit (0, 3, roundToInt (p ("songbars")))];
    const bool song = p ("song") > 0.5f;
    int usedPatterns = 1;
    if (song) { usedPatterns = 0; for (auto& pt : patterns) { bool u = false; for (auto& t : pt.tracks) for (auto& st : t.steps) u |= st.on; usedPatterns += u ? 1 : 0; } usedPatterns = jmax (1, usedPatterns); }
    const double bpm = jlimit (40.0, 300.0, (double) p ("tempo"));
    const int totalBars = jmin (32, bars * (song ? usedPatterns : 1));   // at most 32 bars, so a drag never hangs
    const int loopLen = (int) std::round ((double) totalBars * 4.0 * 60.0 / bpm * rate);
    // play it twice, keep the second time round: the echoes and the room of the end are already ringing at the start
    AudioBuffer<float> buf (2, block), out (2, loopLen);
    MidiBuffer none;
    for (int pass = 0, pos = 0; pass < 2; ++pass, pos = 0)
        while (pos < loopLen)
        {
            const int n = jmin (block, loopLen - pos);
            buf.setSize (2, n, false, false, true);
            twin.processBlock (buf, none);
            if (pass == 1) for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, buf, c, 0, n);
            pos += n;
        }
    auto dir = File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Brute-Cat Loops");
    dir.createDirectory();
    const auto name = String (getProgramName (jmax (0, currentPreset.load()))).replaceCharacters ("/\\:", "---");
    auto f = dir.getNonexistentChildFile ((currentPreset.load() >= 0 ? name : String ("Brute-Cat")) + " " + String (roundToInt (bpm)) + "bpm "
                                          + String (totalBars) + " bars", ".wav");
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> os (f.createOutputStream());
    if (os != nullptr)
        if (auto w = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (os.get(), rate, 2, 24, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (out, 0, loopLen); }
    return f;
}

File BruteCatProcessor::finishResample()
{
    if (resampleState.load() != 3) return {};
    auto dir = File::getSpecialLocation (File::userMusicDirectory).getChildFile ("Brute-Cat Resamples");
    dir.createDirectory();
    auto f = dir.getNonexistentChildFile ("Resample " + Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"), ".wav");
    {
        WavAudioFormat wav;
        std::unique_ptr<OutputStream> os (f.createOutputStream());
        if (os != nullptr)
            if (auto w = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0))) { os.release(); w->writeFromAudioSampleBuffer (recBuf, 0, recLen); }
    }
    resampleState = 0;
    loadUserSample (resampleVoice, f);
    setParam (vid (resampleVoice, "blend"), 1.0f);
    return f;
}

bool BruteCatProcessor::isPitched (int v) const
{
    using namespace brute;
    switch (roundToInt (p (vid (v, "engine"))))
    {
        case Bass808: case Stab: case Screech: case Hoover: case Reese: case Siren: case Pluck: case Kalimba: case Marimba: case Bell: case Pipe: return true;
        default: return false;
    }
}

int BruteCatProcessor::midiNoteFor (int v, float stepPitch) const
{
    if (isPitched (v)) return jlimit (0, 127, 36 + roundToInt (p (vid (v, "pitch")) + stepPitch) + 12);   // C2-ish base, the knob and the step move it
    using namespace brute;
    switch (roundToInt (p (vid (v, "engine"))))
    {
        case Kick808: case HardKick: case RumbleKick: case Kick909: case Uptempo: case Zaag: case Boom: case SoftKick: return 36;
        case Snare: case Brush: return 38;
        case Clap: case Snap: return 39;
        case HatClosed: case Shaker: case Tick: return 42;
        case HatOpen: return 46;
        case Tom: case Conga: case Bongo: return 45;
        case Cowbell: return 56;
        case Rim: case Clave: case Woodblock: return 37;
        case Crash: return 49;
        case Ride: return 51;
        default: return 60 + v;
    }
}

//==============================================================================
void BruteCatProcessor::master (AudioBuffer<float>& buffer, int n, double bpm)
{
    float* L = buffer.getWritePointer (0); float* R = buffer.getWritePointer (1);
    const double beat = 60.0 / bpm * sr;

    // ---- delay bus: tempo-synced ping-pong ----
    {
        static const double mult[5] { 0.25, 0.5, 0.75, 1.0, 1.0 / 3.0 };
        const int d = jlimit (1, (int) dlyL.size() - 1, (int) (beat * mult[jlimit (0, 4, roundToInt (p ("dlytime")))]));
        const float fb = p ("dlyfb");
        const int len = (int) dlyL.size();
        const float* iL = delayBus.getReadPointer (0); const float* iR = delayBus.getReadPointer (1);
        for (int i = 0; i < n; ++i)
        {
            const int rp = (dlyPos - d + len) % len;
            const float oL = dlyL[(size_t) rp], oR = dlyR[(size_t) rp];
            dlyL[(size_t) dlyPos] = std::tanh (iL[i] + oR * fb);   // cross-feedback: ping-pong, a little warm
            dlyR[(size_t) dlyPos] = std::tanh (iR[i] + oL * fb);
            if (++dlyPos >= len) dlyPos = 0;
            L[i] += oL; R[i] += oR;
        }
    }
    // ---- reverb bus: an 8-line FDN ----
    {
        const float size = p ("revsize");
        const float rt = 0.6f + size * 5.0f;
        const float* iL = reverbBus.getReadPointer (0); const float* iR = reverbBus.getReadPointer (1);
        int lenN[fdnLines]; float gn[fdnLines];
        for (int k = 0; k < fdnLines; ++k)
        {
            lenN[k] = jlimit (8, (int) fdn[k].size() - 1, (int) ((float) (fdn[k].size() - 4) * (0.45f + 0.55f * size)));
            gn[k] = std::pow (10.0f, -3.0f * (float) lenN[k] / (rt * (float) sr));
        }
        for (int i = 0; i < n; ++i)
        {
            float o[fdnLines];
            for (int k = 0; k < fdnLines; ++k)
            {
                const int len = (int) fdn[k].size();
                o[k] = fdn[k][(size_t) ((fdnPos[k] - lenN[k] + len) % len)];
                fdnLP[k] += (o[k] - fdnLP[k]) * 0.6f;
                o[k] = fdnLP[k] * gn[k];
            }
            for (int h = 1; h < fdnLines; h <<= 1)
                for (int a = 0; a < fdnLines; a += h << 1)
                    for (int b = a; b < a + h; ++b) { const float x = o[b], y = o[b + h]; o[b] = x + y; o[b + h] = x - y; }
            float wl = 0, wr = 0;
            for (int k = 0; k < fdnLines; ++k)
            {
                const float y = o[k] * 0.35355f;
                const int len = (int) fdn[k].size();
                fdn[k][(size_t) fdnPos[k]] = y + ((k & 1) ? iR[i] : iL[i]) * 0.4f;
                if (++fdnPos[k] >= len) fdnPos[k] = 0;
                if (k & 1) wr += y; else wl += y;
            }
            L[i] += wl * 0.5f; R[i] += wr * 0.5f;
        }
    }

    // ---- performance effects: they play with the last 4 seconds ----
    {
        int want = -1;
        for (int k = 0; k < numPerf; ++k) if (perfHeld[(size_t) k].load()) { want = k; break; }
        const int rlen = (int) ringL.size();
        for (int i = 0; i < n; ++i) { ringL[(size_t) ringPos] = L[i]; ringR[(size_t) ringPos] = R[i]; if (++ringPos >= rlen) ringPos = 0; }
        if (want != perfActive)
        {
            perfActive = want;
            perfStart = (ringPos - n + rlen) % rlen;     // where this block began
            perfRead = 0; perfRate = 1; perfCount = 0;
            if (want < 0) sweepCut = 1.0f;
        }
        if (perfActive >= 0 && perfActive <= 3)          // stutter: loop a slice of what just played
        {
            const int sliceLen = jmax (64, (int) (beat * (1.0 / (1 << perfActive))));
            const int origin = (perfStart - sliceLen + rlen) % rlen;
            for (int i = 0; i < n; ++i)
            {
                const int k = perfCount % sliceLen;
                const float fade = jmin (1.0f, (float) jmin (k, sliceLen - k) / 64.0f);
                L[i] = ringL[(size_t) ((origin + k) % rlen)] * fade; R[i] = ringR[(size_t) ((origin + k) % rlen)] * fade;
                ++perfCount;
            }
        }
        else if (perfActive == 4)                         // tape stop: everything slows down to nothing over a beat
        {
            for (int i = 0; i < n; ++i)
            {
                perfRate = jmax (0.0, perfRate - 1.0 / beat);
                const double rp = (double) perfStart + perfRead;
                const int i0 = (int) std::floor (rp); const float f = (float) (rp - i0);
                const int a = ((i0 % rlen) + rlen) % rlen, b = (a + 1) % rlen;
                L[i] = (ringL[(size_t) a] + (ringL[(size_t) b] - ringL[(size_t) a]) * f) * (float) jmin (1.0, perfRate * 4.0);
                R[i] = (ringR[(size_t) a] + (ringR[(size_t) b] - ringR[(size_t) a]) * f) * (float) jmin (1.0, perfRate * 4.0);
                perfRead += perfRate;
            }
        }
        else if (perfActive == 6)                         // reverse: play the last beat backwards
        {
            const int sliceLen = (int) beat;
            for (int i = 0; i < n; ++i)
            {
                const int k = perfCount % sliceLen;
                const int idx = ((perfStart - k) % rlen + rlen) % rlen;
                const float fade = jmin (1.0f, (float) jmin (k, sliceLen - k) / 64.0f);
                L[i] = ringL[(size_t) idx] * fade; R[i] = ringR[(size_t) idx] * fade;
                ++perfCount;
            }
        }
        if (perfActive == 5) sweepCut = jmax (0.0f, sweepCut - (float) n / (float) (beat * 2.0));
        if (sweepCut < 0.999f)                           // sweep: a low-pass closing over two beats
        {
            const float hz = 120.0f * std::pow (160.0f, sweepCut);
            const float g = std::tan (MathConstants<float>::pi * jmin (hz, (float) sr * 0.45f) / (float) sr), k = 0.6f;
            for (int c = 0; c < 2; ++c)
            {
                float* x = c ? R : L; float& s1 = sweepState[c][0]; float& s2 = sweepState[c][1];
                for (int i = 0; i < n; ++i)
                {
                    const float a1 = 1.0f / (1.0f + g * (g + k)), v3 = x[i] - s2, v1 = a1 * s1 + g * a1 * v3, v2 = s2 + g * v1;
                    s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; x[i] = v2;
                }
            }
        }
    }

    // ---- pump: duck everything with voice 1 (the kick) ----
    const float pump = p ("pump");
    const float pumpRel = (float) (1.0 / (beat * 0.45));
    // ---- BRUTAL: 3 bands squashed up and down (like OTT), saturated, then clipped ----
    const float brutal = jmin (1.0f, p ("brutal") + p ("xyy") * 0.7f + (perfActive == 7 || perfActive == 8 ? 0.6f : 0.0f));
    // XY pad X: left closes a low-pass (down to 150 Hz), right opens a high-pass (up to 3 kHz), the middle is open
    const float xyx = p ("xyx");
    const float lpAmt = jlimit (0.0f, 1.0f, (0.47f - xyx) / 0.47f), hpAmt = jlimit (0.0f, 1.0f, (xyx - 0.53f) / 0.47f);
    const float lpHz = 20000.0f * std::pow (150.0f / 20000.0f, lpAmt), hpHz = 20.0f * std::pow (3000.0f / 20.0f, hpAmt);
    const float aLp = 1.0f - std::exp (-MathConstants<float>::twoPi * jmin (lpHz, (float) sr * 0.45f) / (float) sr);
    const float aHp = 1.0f - std::exp (-MathConstants<float>::twoPi * hpHz / (float) sr);
    const int clipMode = perfActive == 8 ? 3 : roundToInt (p ("clip"));
    const float nuke = perfActive == 8 ? 1.0f : 0.0f;
    const float gLo = std::tan (MathConstants<float>::pi * 150.0f / (float) sr), gHi = std::tan (MathConstants<float>::pi * 2500.0f / (float) sr);
    const float att = std::exp (-1.0f / (0.003f * (float) sr)), rel = std::exp (-1.0f / (0.08f * (float) sr));
    const float vol = Decibels::decibelsToGain (p ("volume"));
    const float humanNoise = p ("human") * 0.0004f;
    for (int i = 0; i < n; ++i)
    {
        const float duck = 1.0f - pump * 0.85f * pumpEnv * pumpEnv;
        pumpEnv = jmax (0.0f, pumpEnv - pumpRel);
        float x[2] { L[i] * duck, R[i] * duck };
        if (brutal > 0.001f)
        {
            // split into low / mid / high with two one-pole pairs (simple and phase-friendly enough for a crusher)
            float lo[2], mid[2], hi[2];
            for (int c = 0; c < 2; ++c)
            {
                xo[c][0] += gLo / (1 + gLo) * 2.0f * (x[c] - xo[c][0]); lo[c] = xo[c][0];
                xo[c][1] += gHi / (1 + gHi) * 2.0f * (x[c] - xo[c][1]); hi[c] = x[c] - xo[c][1];
                mid[c] = x[c] - lo[c] - hi[c];
            }
            float* bands[3] { lo, mid, hi };
            float out[2] { 0, 0 };
            const float target[3] { 0.35f, 0.22f, 0.14f };
            for (int b = 0; b < 3; ++b)
            {
                const float level = jmax (std::abs (bands[b][0]), std::abs (bands[b][1]));
                bandEnv[b] = level > bandEnv[b] ? att * bandEnv[b] + (1 - att) * level : rel * bandEnv[b] + (1 - rel) * level;
                // up AND down towards the target: quiet tails come up, peaks come down
                const float gain = std::pow (target[b] / jmax (0.002f, bandEnv[b]), brutal * 0.7f);
                for (int c = 0; c < 2; ++c) out[c] += bands[b][c] * jmin (gain, 1.0f + brutal * 15.0f);
            }
            const float drive = 1.0f + brutal * 3.0f;
            for (int c = 0; c < 2; ++c) x[c] = x[c] * (1.0f - brutal) + std::tanh (out[c] * drive) * brutal * 1.1f;
        }
        if (humanNoise > 0) for (int c = 0; c < 2; ++c) x[c] += (rng.nextFloat() * 2 - 1) * humanNoise;   // the hiss of a real machine
        if (lpAmt > 0.0f || hpAmt > 0.0f)
            for (int c = 0; c < 2; ++c)
            {
                if (lpAmt > 0.0f) { xyLp[c][0] += aLp * (x[c] - xyLp[c][0]); xyLp[c][1] += aLp * (xyLp[c][0] - xyLp[c][1]); x[c] = xyLp[c][1]; }
                else { xyLp[c][0] = xyLp[c][1] = x[c]; }
                if (hpAmt > 0.0f) { xyHp[c][0] += aHp * (x[c] - xyHp[c][0]); const float h1 = x[c] - xyHp[c][0]; xyHp[c][1] += aHp * (h1 - xyHp[c][1]); x[c] = h1 - xyHp[c][1]; }
                else xyHp[c][0] = xyHp[c][1] = 0.0f;
            }
        else for (int c = 0; c < 2; ++c) { xyLp[c][0] = xyLp[c][1] = x[c]; xyHp[c][0] = xyHp[c][1] = 0.0f; }
        for (int c = 0; c < 2; ++c)
        {
            float v = x[c] * vol;
            if (clipMode == 0)      v = std::tanh (v * 1.2f) / std::tanh (1.2f);
            else if (clipMode == 1) v = jlimit (-0.95f, 0.95f, v * 1.1f);
            else if (clipMode == 2) v = std::sin (jlimit (-3.0f, 3.0f, v * 1.3f) * MathConstants<float>::halfPi) * 0.95f;   // fold: past the top it comes back down
            else
            {
                // DESTROY: fold, a sub an octave below (from the sign flips), crushed to a few bits
                v = std::sin (jlimit (-4.0f, 4.0f, v * (2.0f + nuke * 3.0f)) * MathConstants<float>::halfPi);
                if ((v > 0) != (destroyLast[c] > 0)) destroyFlip[c] = -destroyFlip[c];
                destroyLast[c] = v;
                v = v * 0.7f + destroyFlip[c] * std::abs (v) * 0.5f;
                const float q = 8.0f - nuke * 4.0f;
                v = std::round (v * q) / q * 0.9f;
            }
            x[c] = v;
        }
        L[i] = x[0]; R[i] = x[1];
    }
    limiter.process (L, R, n);
}

//==============================================================================
void BruteCatProcessor::getStateInformation (MemoryBlock& destData)
{
    ValueTree root ("BRUTECAT");
    root.setProperty ("preset", currentPreset.load(), nullptr);
    root.setProperty ("pattern", playPattern.load(), nullptr);
    root.appendChild (apvts.copyState(), nullptr);
    root.appendChild (midiLearn.toValueTree(), nullptr);
    ValueTree pats ("PATTERNS");
    for (auto& pat : patterns)
    {
        ValueTree pt ("P");
        for (auto& tr : pat.tracks)
        {
            ValueTree tt ("T");
            tt.setProperty ("len", tr.length, nullptr); tt.setProperty ("rate", tr.rate, nullptr);
            String steps;
            for (int i = 0; i < maxSteps; ++i)
            {
                const auto& s = tr.steps[(size_t) i];
                if (! s.on) continue;
                steps << i << ":" << String (s.vel, 2) << ":" << String (s.prob, 2) << ":" << s.ratchet << ":" << String (s.pitch, 1) << ":" << String (s.nudge, 2) << ":" << String (s.lockDecay, 3) << ":" << String (s.lockTone, 3) << ":" << s.fx << ";";
            }
            tt.setProperty ("steps", steps, nullptr);
            pt.appendChild (tt, nullptr);
        }
        pats.appendChild (pt, nullptr);
    }
    root.appendChild (pats, nullptr);
    ValueTree us ("SAMPLES");
    for (int v = 0; v < numVoices; ++v) us.setProperty ("v" + String (v), userSamplePath[(size_t) v], nullptr);
    root.appendChild (us, nullptr);
    ValueTree sc ("SCENES");
    for (int i = 0; i < 4; ++i)
    {
        ValueTree one ("S"); one.setProperty ("i", i, nullptr);
        for (auto& [id, val] : scenes[(size_t) i]) one.setProperty (Identifier ("p_" + id), val, nullptr);
        if (! scenes[(size_t) i].empty()) sc.appendChild (one, nullptr);
    }
    root.appendChild (sc, nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, destData);
}

void BruteCatProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr) return;
    const auto root = ValueTree::fromXml (*xml);
    if (! root.hasType ("BRUTECAT")) return;
    currentPreset = (int) root.getProperty ("preset", -1);
    playPattern = editPattern = jlimit (0, numPatterns - 1, (int) root.getProperty ("pattern", 0));
    const auto params = root.getChildWithName (apvts.state.getType());
    if (params.isValid()) apvts.replaceState (params);
    const auto learn = root.getChildWithName (cat::MidiLearnManager::treeId);
    if (learn.isValid()) midiLearn.fromValueTree (learn);
    const auto pats = root.getChildWithName ("PATTERNS");
    for (int pi = 0; pi < jmin (numPatterns, pats.getNumChildren()); ++pi)
        for (int v = 0; v < jmin (numVoices, pats.getChild (pi).getNumChildren()); ++v)
        {
            const auto tt = pats.getChild (pi).getChild (v);
            auto& tr = patterns[(size_t) pi].tracks[(size_t) v];
            for (auto& s : tr.steps) s = Step();
            tr.length = jlimit (1, maxSteps, (int) tt.getProperty ("len", 16)); tr.rate = jlimit (0, 4, (int) tt.getProperty ("rate", 1));
            for (auto& tok : StringArray::fromTokens (tt.getProperty ("steps").toString(), ";", ""))
            {
                auto f = StringArray::fromTokens (tok, ":", "");
                if (f.size() < 6) continue;
                const int i = f[0].getIntValue();
                if (! isPositiveAndBelow (i, maxSteps)) continue;
                auto& s = tr.steps[(size_t) i];
                s.on = true; s.vel = f[1].getFloatValue(); s.prob = f[2].getFloatValue(); s.ratchet = jlimit (1, 4, f[3].getIntValue());
                s.pitch = f[4].getFloatValue(); s.nudge = f[5].getFloatValue();
                if (f.size() >= 8) { s.lockDecay = f[6].getFloatValue(); s.lockTone = f[7].getFloatValue(); }
                if (f.size() >= 9) s.fx = jlimit (0, (int) numStepFx - 1, f[8].getIntValue());
            }
        }
    for (auto& s : scenes) s.clear();
    for (const auto one : root.getChildWithName ("SCENES"))
    {
        const int i = jlimit (0, 3, (int) one.getProperty ("i", 0));
        for (int k = 0; k < one.getNumProperties(); ++k)
            if (const auto nm = one.getPropertyName (k).toString(); nm.startsWith ("p_")) scenes[(size_t) i][nm.substring (2)] = (float) one.getProperty (one.getPropertyName (k));
    }
    const auto us = root.getChildWithName ("SAMPLES");
    for (int v = 0; v < numVoices; ++v)
    {
        userSamplePath[(size_t) v] = us.getProperty ("v" + String (v), "").toString();
        if (userSamplePath[(size_t) v].isNotEmpty())
        {
            const float keepBlend = p (vid (v, "blend")); const float keepSmp = p (vid (v, "smp"));
            if (! loadUserSample (v, File (userSamplePath[(size_t) v]))) userSamplePath[(size_t) v] = {};
            setParam (vid (v, "blend"), keepBlend); setParam (vid (v, "smp"), keepSmp);
        }
    }
}

AudioProcessorEditor* BruteCatProcessor::createEditor()
{
    return new cat::ScaledEditor (*this, std::make_unique<BruteCatEditor> (*this), "Brute-Cat");
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return cat::makePlugin<BruteCatProcessor>();
}
