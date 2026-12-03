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
            { "solid",     "Shape",         0.0f, 6.0f,  4.0f,  1.0f, "solid" },
            { "width",     "Width",         0.4f, 2.0f,  1.0f,  1.0f, "x" },
            { "height",    "Height",        0.4f, 2.0f,  1.0f,  1.0f, "x" },
            { "twist",     "Twist",         -1.0f, 1.0f, 0.0f,  1.0f, "%" },
            { "dents",     "Dents",         0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "material",  "Material",      0.0f, 9.0f,  0.0f,  1.0f, "mat" },
            { "decay",     "Decay",         0.0f, 1.0f,  0.5f,  1.0f, "%" },
            { "damping",   "Damping",       0.0f, 1.0f,  0.5f,  1.0f, "%" },
            { "stiffness", "Stiffness",     0.0f, 1.0f,  0.5f,  1.0f, "%" },
            { "imperfect", "Imperfection",  0.0f, 1.0f,  0.5f,  1.0f, "%" },
            { "tune",      "Tune",          0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "hardness",  "Hardness",      0.0f, 1.0f,  0.55f, 1.0f, "%" },
            { "velhard",   "Vel > Hard",    0.0f, 1.0f,  0.5f,  1.0f, "%" },
            { "position",  "Position",      0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "spread",    "Spread",        0.0f, 1.0f,  0.25f, 1.0f, "%" },
            { "bow",       "Bow",           0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "pressure",  "Bow Pressure",  0.0f, 1.0f,  0.5f,  1.0f, "%" },
            { "damper",    "Damper",        0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "stereo",    "Stereo",        0.0f, 1.0f,  0.6f,  1.0f, "%" },
            { "tail",      "Tail",          0.0f, 1.0f,  0.35f, 1.0f, "tail" },
            { "chime",     "Chime",         0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "strum",     "Strum",         0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "move",      "Move",          0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "warp",      "Warp",          0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "lofi",      "Lo-Fi",         0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "space",     "Space",         0.0f, 1.0f,  0.3f,  1.0f, "%" },
            { "echo",      "Echo",          0.0f, 1.0f,  0.0f,  1.0f, "%" },
            { "echotime",  "Echo Time",     0.05f, 1.5f, 0.375f, 0.6f, "s" },
            { "bend",      "Bend Range",    0.0f, 24.0f, 2.0f,  1.0f, "st" },
            { "level",     "Volume",        -30.0f, 6.0f, 0.0f, 1.0f, "dB" },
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
            if (unit == "x")  return String (v, 2) + " x";
            if (unit == "tail") return String (1.0f + v * v * 14.0f, 1) + " s";
            if (unit == "solid") { static const char* n[] { "Tetrahedron", "Cube", "Octahedron", "Dodecahedron", "Icosahedron", "Sphere", "Ring" }; return String (n[jlimit (0, 6, roundToInt (v))]); }
            if (unit == "mat")
            {
                const auto names = modal::materialNames();
                const int a = jlimit (0, 9, (int) std::floor (v)), b = jmin (9, a + 1);
                const float t = v - (float) a;
                if (t < 0.05f) return names[a];
                if (t > 0.95f) return names[b];
                return names[a] + " / " + names[b];
            }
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
    // material: 0 Glass, 1 Crystal, 2 Steel, 3 Bronze, 4 Aluminium, 5 Ice, 6 Ceramic, 7 Wood, 8 Bamboo, 9 Stone
    static const std::vector<Preset> list {
        { "Glass Icosahedron",  "STRIKE", {{"level",-1.8f} } },
        { "Crystal Bells",      "STRIKE", { {"material",1},{"hardness",0.7f},{"decay",0.6f},{"space",0.4f},{"position",0.15f},{"level",-3.5f} } },
        { "Singing Bowl",       "BOW",    { {"material",3},{"solid",3},{"height",0.55f},{"width",1.3f},{"bow",0.7f},{"pressure",0.6f},{"hardness",0.35f},{"decay",0.75f},{"damper",0.0f},{"space",0.45f},{"level",-10.0f} } },
        { "Glass Harmonica",    "BOW",    { {"material",0},{"solid",4},{"height",0.7f},{"bow",1.0f},{"pressure",1.0f},{"decay",0.6f},{"damper",0.4f},{"space",0.5f},{"imperfect",0.3f},{"level",-1.1f} } },
        { "Gamelan",            "STRIKE", { {"material",3},{"solid",1},{"width",1.6f},{"height",0.5f},{"imperfect",0.85f},{"hardness",0.6f},{"decay",0.55f},{"space",0.35f},{"level",-0.1f} } },
        { "Steel Tongue",       "STRIKE", { {"material",2},{"solid",2},{"width",1.4f},{"height",0.6f},{"hardness",0.35f},{"decay",0.65f},{"damping",0.6f},{"space",0.4f},{"level",-9.1f} } },
        { "Marimba Cube",       "STRIKE", { {"material",7},{"solid",1},{"width",1.8f},{"height",0.45f},{"hardness",0.45f},{"damper",0.1f},{"space",0.25f},{"position",0.5f},{"level",1.5f} } },
        { "Bamboo Rain",        "STRIKE", { {"material",8},{"solid",0},{"height",1.6f},{"hardness",0.6f},{"spread",0.8f},{"space",0.35f},{"echo",0.25f},{"echotime",0.25f},{"level",-4.0f} } },
        { "Ice Cave",           "STRIKE", { {"material",5},{"solid",2},{"dents",0.4f},{"hardness",0.75f},{"space",0.75f},{"echo",0.2f},{"decay",0.6f},{"level",3.0f} } },
        { "Temple Bell",        "STRIKE", { {"material",3},{"solid",3},{"height",1.4f},{"hardness",0.3f},{"decay",0.85f},{"imperfect",0.7f},{"damper",0.0f},{"space",0.55f},{"position",0.05f},{"level",-10.5f} } },
        { "Tubular Steel",      "STRIKE", { {"material",2},{"solid",1},{"width",0.45f},{"height",2.0f},{"hardness",0.75f},{"decay",0.7f},{"space",0.4f},{"level",0.1f} } },
        { "Ceramic Pots",       "STRIKE", { {"material",6},{"solid",3},{"dents",0.6f},{"hardness",0.55f},{"space",0.3f},{"spread",0.5f},{"level",-2.0f} } },
        { "Stone Age",          "STRIKE", { {"material",9},{"solid",0},{"dents",0.8f},{"hardness",0.8f},{"space",0.4f},{"level",-10.2f} } },
        { "Aluminium Kalimba",  "STRIKE", { {"material",4},{"solid",1},{"width",0.5f},{"height",1.8f},{"hardness",0.4f},{"decay",0.45f},{"damper",0.5f},{"space",0.3f},{"echo",0.2f},{"level",0.2f} } },
        { "Twisted Crystal",    "STRIKE", { {"material",1},{"solid",4},{"twist",0.8f},{"hardness",0.65f},{"space",0.45f},{"echo",0.2f},{"echotime",0.5f},{"level",-10.2f} } },
        { "Broken Glass",       "STRIKE", { {"material",0},{"dents",1.0f},{"imperfect",1.0f},{"hardness",0.9f},{"decay",0.35f},{"space",0.3f},{"level",1.9f} } },
        { "Soft Mallet Pad",    "BOW",    { {"material",1},{"bow",0.5f},{"pressure",0.4f},{"hardness",0.1f},{"decay",0.8f},{"damper",0.2f},{"space",0.7f},{"echo",0.15f},{"level",-4.5f} } },
        { "Bowed Steel",        "BOW",    { {"material",2},{"solid",1},{"width",1.5f},{"bow",1.0f},{"pressure",0.7f},{"decay",0.7f},{"damper",0.3f},{"space",0.6f},{"imperfect",0.7f},{"level",-4.3f} } },
        { "Frozen Choir",       "BOW",    { {"material",5},{"solid",3},{"bow",0.9f},{"pressure",0.5f},{"decay",0.75f},{"damper",0.3f},{"stereo",1.0f},{"space",0.8f},{"level",-9.7f} } },
        { "Deep Bronze",        "STRIKE", { {"material",3},{"solid",4},{"width",1.5f},{"height",1.5f},{"hardness",0.25f},{"decay",0.9f},{"damper",0.0f},{"space",0.5f},{"level",-7.1f} } },
        { "Music Box",          "STRIKE", { {"material",2},{"solid",1},{"width",0.4f},{"height",0.6f},{"hardness",0.85f},{"decay",0.35f},{"damper",0.0f},{"space",0.35f},{"position",0.9f},{"level",-0.5f} } },
        { "Water Glass",        "STRIKE", { {"material",0},{"solid",3},{"height",1.3f},{"width",0.8f},{"hardness",0.6f},{"damping",0.7f},{"decay",0.45f},{"space",0.3f},{"level",-5.3f} } },
        { "Alien Object",       "STRIKE", { {"material",4},{"solid",4},{"twist",-1.0f},{"dents",0.7f},{"width",1.7f},{"height",0.5f},{"imperfect",0.9f},{"space",0.6f},{"echo",0.3f},{"level",3.2f} } },
        { "Rubbed Stone",       "BOW",    { {"material",9},{"solid",0},{"bow",0.8f},{"pressure",0.9f},{"dents",0.6f},{"decay",0.9f},{"space",0.5f},{"level",-7.9f} } },
        { "Wind Chimes",        "AMBIENT", { {"material",4},{"solid",1},{"width",0.45f},{"height",2.0f},{"chime",0.55f},{"hardness",0.6f},{"spread",1.0f},{"decay",0.7f},{"damper",0.0f},{"space",0.5f},{"tail",0.5f},{"level",-3.9f} } },
        { "Rain on Glass",      "AMBIENT", { {"material",0},{"solid",4},{"chime",0.8f},{"hardness",0.75f},{"decay",0.35f},{"spread",1.0f},{"space",0.55f},{"tail",0.55f},{"stereo",1.0f},{"level",-4.6f} } },
        { "Cathedral Bowl",     "AMBIENT", { {"material",3},{"solid",3},{"height",0.55f},{"width",1.3f},{"bow",0.6f},{"pressure",0.5f},{"hardness",0.3f},{"decay",0.85f},{"damper",0.0f},{"space",0.75f},{"tail",0.85f},{"level",-13.4f} } },
        { "Deep Space Bell",    "AMBIENT", { {"material",2},{"solid",4},{"width",1.4f},{"height",1.4f},{"hardness",0.2f},{"decay",0.95f},{"damper",0.0f},{"space",0.8f},{"tail",1.0f},{"echo",0.25f},{"echotime",0.9f},{"level",-11.0f} } },
        { "Frozen Lake",        "AMBIENT", { {"material",5},{"solid",1},{"width",2.0f},{"height",0.4f},{"chime",0.3f},{"hardness",0.5f},{"decay",0.7f},{"space",0.7f},{"tail",0.8f},{"stereo",1.0f},{"level",0.1f} } },
        { "Glass Cloud",        "AMBIENT", { {"material",1},{"solid",4},{"bow",0.8f},{"pressure",0.45f},{"chime",0.25f},{"decay",0.8f},{"damper",0.2f},{"space",0.85f},{"tail",0.9f},{"stereo",1.0f},{"level",-11.6f} } },
        { "Underwater Bronze",  "AMBIENT", { {"material",3},{"solid",3},{"hardness",0.15f},{"damping",0.8f},{"decay",0.8f},{"damper",0.0f},{"space",0.7f},{"tail",0.75f},{"echo",0.3f},{"echotime",0.7f},{"level",-11.6f} } },
        { "Monastery",          "AMBIENT", { {"material",3},{"solid",3},{"height",1.5f},{"hardness",0.35f},{"decay",0.9f},{"imperfect",0.8f},{"damper",0.0f},{"chime",0.15f},{"space",0.8f},{"tail",0.95f},{"position",0.05f},{"level",-11.9f} } },
        { "Night Garden",       "AMBIENT", { {"material",8},{"solid",0},{"height",1.8f},{"chime",0.45f},{"hardness",0.45f},{"spread",1.0f},{"space",0.6f},{"tail",0.6f},{"echo",0.3f},{"echotime",0.45f},{"level",-13.3f} } },
        { "Aurora Bowl",        "AMBIENT", { {"material",1},{"solid",3},{"height",0.6f},{"twist",0.4f},{"bow",0.9f},{"pressure",0.6f},{"decay",0.8f},{"damper",0.1f},{"space",0.8f},{"tail",0.9f},{"stereo",1.0f},{"level",-15.5f} } },
        { "Slow Gong",          "AMBIENT", { {"material",3},{"solid",1},{"width",1.8f},{"height",0.35f},{"dents",0.3f},{"bow",0.5f},{"pressure",0.7f},{"hardness",0.2f},{"decay",0.95f},{"damper",0.0f},{"space",0.7f},{"tail",0.85f},{"level",-4.2f} } },
        { "Crystal Cave Drip",  "AMBIENT", { {"material",1},{"solid",2},{"dents",0.5f},{"chime",0.35f},{"hardness",0.85f},{"decay",0.45f},{"spread",1.0f},{"space",0.75f},{"tail",0.9f},{"echo",0.35f},{"echotime",0.6f},{"level",3.1f} } },
        { "Ocean Floor",        "AMBIENT", { {"material",9},{"solid",4},{"dents",0.6f},{"bow",0.7f},{"pressure",0.8f},{"damping",0.75f},{"decay",0.9f},{"space",0.8f},{"tail",0.9f},{"level",3.5f} } },
        { "Distant Temple",     "AMBIENT", { {"material",3},{"solid",4},{"hardness",0.3f},{"decay",0.8f},{"damper",0.0f},{"chime",0.2f},{"stereo",0.3f},{"space",0.95f},{"tail",1.0f},{"echo",0.2f},{"echotime",1.2f},{"level",-14.2f} } },
        { "Breathing Steel",    "AMBIENT", { {"material",2},{"solid",1},{"width",1.5f},{"bow",1.0f},{"pressure",0.4f},{"imperfect",0.9f},{"decay",0.85f},{"damper",0.3f},{"space",0.75f},{"tail",0.85f},{"level",-1.3f} } },
        { "Halo",               "AMBIENT", { {"material",0},{"solid",4},{"height",0.8f},{"bow",0.7f},{"pressure",0.5f},{"chime",0.2f},{"tune",0.5f},{"decay",0.8f},{"damper",0.1f},{"space",0.9f},{"tail",0.95f},{"stereo",1.0f},{"level",-9.5f} } },
        { "Selected Ambience",  "TAPE",    { {"material",0},{"solid",4},{"bow",0.5f},{"pressure",0.45f},{"warp",0.6f},{"lofi",0.5f},{"decay",0.8f},{"damper",0.1f},{"space",0.7f},{"tail",0.8f},{"level",-7.4f} } },
        { "Warped Music Box",   "TAPE",    { {"material",2},{"solid",1},{"width",0.4f},{"height",0.6f},{"hardness",0.85f},{"decay",0.4f},{"damper",0.0f},{"position",0.9f},{"warp",0.45f},{"lofi",0.45f},{"space",0.45f},{"echo",0.25f},{"echotime",0.4f},{"level",-3.5f} } },
        { "Tape Bells",         "TAPE",    { {"material",1},{"solid",4},{"hardness",0.6f},{"chime",0.2f},{"warp",0.5f},{"lofi",0.6f},{"decay",0.65f},{"space",0.6f},{"tail",0.7f},{"level",-5.5f} } },
        { "Prepared Box",       "TAPE",    { {"material",7},{"solid",1},{"width",1.6f},{"height",0.5f},{"dents",0.8f},{"twist",0.6f},{"imperfect",1.0f},{"hardness",0.8f},{"damper",0.2f},{"lofi",0.3f},{"warp",0.15f},{"space",0.3f},{"level",1.2f} } },
        { "Melting Glass",      "TAPE",    { {"material",0},{"solid",3},{"bow",1.0f},{"pressure",0.5f},{"warp",0.9f},{"lofi",0.35f},{"decay",0.85f},{"damper",0.2f},{"space",0.8f},{"tail",1.0f},{"level",-6.1f} } },
        { "Detuned Childhood",  "TAPE",    { {"material",4},{"solid",1},{"width",0.5f},{"height",1.8f},{"hardness",0.45f},{"decay",0.5f},{"damper",0.3f},{"warp",0.7f},{"lofi",0.7f},{"space",0.5f},{"echo",0.2f},{"level",-3.5f} } },
        { "Cassette Gong",      "TAPE",    { {"material",3},{"solid",1},{"width",1.8f},{"height",0.35f},{"hardness",0.25f},{"decay",0.9f},{"damper",0.0f},{"warp",0.4f},{"lofi",0.8f},{"space",0.6f},{"tail",0.75f},{"level",-7.6f} } },
        { "Rusty Tines",        "TAPE",    { {"material",2},{"solid",2},{"width",1.4f},{"height",0.6f},{"dents",0.4f},{"hardness",0.35f},{"decay",0.6f},{"warp",0.35f},{"lofi",0.5f},{"space",0.45f},{"level",-7.4f} } },
        { "Hum Chamber",        "TAPE",    { {"material",9},{"solid",4},{"bow",0.8f},{"pressure",0.7f},{"dents",0.5f},{"warp",0.5f},{"lofi",0.6f},{"decay",0.9f},{"space",0.7f},{"tail",0.9f},{"level",-1.8f} } },
        { "Broken Lullaby",     "TAPE",    { {"material",0},{"solid",1},{"width",0.45f},{"height",0.65f},{"hardness",0.8f},{"decay",0.45f},{"damper",0.0f},{"warp",1.0f},{"lofi",0.4f},{"space",0.55f},{"echo",0.3f},{"echotime",0.55f},{"level",-0.1f} } },
        { "Dusty Xylophone",    "TAPE",    { {"material",7},{"solid",1},{"width",1.8f},{"height",0.45f},{"hardness",0.6f},{"damper",0.1f},{"warp",0.3f},{"lofi",0.7f},{"space",0.35f},{"level",3.3f} } },
        { "Fog Choir",          "TAPE",    { {"material",5},{"solid",3},{"bow",0.9f},{"pressure",0.5f},{"warp",0.6f},{"lofi",0.5f},{"decay",0.8f},{"damper",0.3f},{"stereo",1.0f},{"space",0.85f},{"tail",1.0f},{"level",-12.0f} } },
        { "Glacier",            "AMBIENT", { {"material",5},{"solid",1},{"width",2.0f},{"height",0.6f},{"bow",0.6f},{"pressure",0.4f},{"chime",0.25f},{"decay",0.8f},{"damper",0.1f},{"space",0.85f},{"tail",1.0f},{"stereo",1.0f},{"level",-5.2f} } },
        { "Moonlight Bowl",     "AMBIENT", { {"material",1},{"solid",3},{"height",0.5f},{"width",1.4f},{"bow",0.75f},{"pressure",0.45f},{"hardness",0.25f},{"decay",0.85f},{"damper",0.0f},{"space",0.8f},{"tail",0.9f},{"echo",0.2f},{"echotime",0.8f},{"level",-12.3f} } },
        { "Sleeping Machines",  "AMBIENT", { {"material",2},{"solid",1},{"twist",0.7f},{"bow",0.8f},{"pressure",0.55f},{"imperfect",0.9f},{"lofi",0.3f},{"warp",0.25f},{"decay",0.9f},{"space",0.75f},{"tail",0.9f},{"level",-10.0f} } },
        { "Slow Light",         "AMBIENT", { {"material",1},{"solid",4},{"bow",0.85f},{"pressure",0.5f},{"tune",0.3f},{"decay",0.85f},{"damper",0.15f},{"space",0.9f},{"tail",1.0f},{"stereo",1.0f},{"level",-12.7f} } },
        { "Crystal Sphere",     "STRIKE",  { {"material",1},{"solid",5},{"hardness",0.6f},{"move",0.4f},{"space",0.5f},{"tail",0.6f},{"level",-5.5f} } },
        { "Tibetan Bowl",       "BOW",     { {"material",3},{"solid",5},{"height",0.55f},{"bow",0.8f},{"pressure",0.6f},{"imperfect",0.7f},{"decay",0.85f},{"damper",0.0f},{"space",0.6f},{"tail",0.8f},{"level",-9.8f} } },
        { "Gong Ring",          "STRIKE",  { {"material",3},{"solid",6},{"hardness",0.3f},{"decay",0.85f},{"imperfect",0.8f},{"damper",0.0f},{"space",0.6f},{"tail",0.75f},{"level",-16.5f} } },
        { "Steel Hoop",         "STRIKE",  { {"material",2},{"solid",6},{"height",0.6f},{"hardness",0.7f},{"decay",0.7f},{"move",0.5f},{"space",0.45f},{"level",-12.4f} } },
        { "Glass Harp",         "STRUM",   { {"material",0},{"solid",5},{"strum",0.45f},{"hardness",0.55f},{"decay",0.6f},{"tune",0.4f},{"space",0.55f},{"tail",0.6f},{"stereo",1.0f},{"level",-11.5f} } },
        { "Bronze Harp",        "STRUM",   { {"material",3},{"solid",1},{"width",0.45f},{"height",1.9f},{"strum",0.6f},{"hardness",0.5f},{"tune",0.5f},{"decay",0.6f},{"space",0.5f},{"level",0.0f} } },
        { "Kalimba Strum",      "STRUM",   { {"material",4},{"solid",1},{"width",0.5f},{"height",1.8f},{"strum",0.35f},{"hardness",0.4f},{"decay",0.45f},{"damper",0.4f},{"tune",0.6f},{"space",0.35f},{"echo",0.2f},{"level",-0.4f} } },
        { "Ice Arpeggio",       "STRUM",   { {"material",5},{"solid",2},{"strum",0.8f},{"hardness",0.75f},{"tune",0.5f},{"space",0.6f},{"echo",0.3f},{"echotime",0.375f},{"level",-2.0f} } },
        { "Wooden Strum",       "STRUM",   { {"material",7},{"solid",1},{"width",1.7f},{"height",0.5f},{"strum",0.3f},{"hardness",0.5f},{"tune",0.7f},{"damper",0.2f},{"space",0.3f},{"level",0.1f} } },
        { "Wandering Glass",    "MOVE",    { {"material",0},{"solid",4},{"move",1.0f},{"spread",0.1f},{"hardness",0.6f},{"space",0.5f},{"tail",0.6f},{"level",-2.0f} } },
        { "Shifting Bronze",    "MOVE",    { {"material",3},{"solid",3},{"move",0.9f},{"hardness",0.45f},{"decay",0.75f},{"damper",0.1f},{"space",0.55f},{"level",-11.0f} } },
        { "Orbiting Bell",      "MOVE",    { {"material",2},{"solid",5},{"move",0.8f},{"chime",0.15f},{"hardness",0.5f},{"decay",0.8f},{"space",0.65f},{"tail",0.8f},{"echo",0.2f},{"level",-6.8f} } },
        { "Ring Drone",         "AMBIENT", { {"material",3},{"solid",6},{"bow",0.9f},{"pressure",0.6f},{"decay",0.9f},{"damper",0.1f},{"warp",0.2f},{"space",0.8f},{"tail",0.95f},{"level",-21.9f} } },
        { "Sphere of Rain",     "AMBIENT", { {"material",0},{"solid",5},{"chime",0.75f},{"hardness",0.7f},{"spread",1.0f},{"decay",0.4f},{"space",0.6f},{"tail",0.7f},{"stereo",1.0f},{"level",-11.1f} } },
        { "Whale Ring",         "AMBIENT", { {"material",2},{"solid",6},{"width",1.6f},{"bow",1.0f},{"pressure",0.4f},{"warp",0.45f},{"damping",0.75f},{"decay",0.95f},{"space",0.9f},{"tail",1.0f},{"echo",0.25f},{"echotime",1.1f},{"level",-2.8f} } },
        { "Lantern Garden",     "AMBIENT", { {"material",6},{"solid",5},{"dents",0.5f},{"chime",0.4f},{"move",0.6f},{"hardness",0.4f},{"space",0.65f},{"tail",0.7f},{"echo",0.25f},{"echotime",0.6f},{"level",0.0f} } },
        { "Cassette Sphere",    "TAPE",    { {"material",1},{"solid",5},{"hardness",0.55f},{"warp",0.55f},{"lofi",0.65f},{"move",0.5f},{"space",0.55f},{"tail",0.6f},{"level",-8.2f} } },
        { "VHS Gamelan",        "TAPE",    { {"material",3},{"solid",1},{"width",1.6f},{"height",0.5f},{"imperfect",0.85f},{"hardness",0.6f},{"warp",0.4f},{"lofi",0.75f},{"space",0.4f},{"level",-2.6f} } },
        { "Haunted Ring",       "TAPE",    { {"material",2},{"solid",6},{"bow",0.6f},{"pressure",0.5f},{"warp",0.8f},{"lofi",0.6f},{"decay",0.85f},{"space",0.75f},{"tail",0.9f},{"level",-12.1f} } },
        { "Toy Planet",         "TAPE",    { {"material",4},{"solid",5},{"width",0.7f},{"hardness",0.8f},{"decay",0.4f},{"damper",0.2f},{"warp",0.6f},{"lofi",0.5f},{"echo",0.3f},{"echotime",0.3f},{"space",0.45f},{"level",-6.4f} } },
        { "Bamboo Ring",        "STRIKE",  { {"material",8},{"solid",6},{"hardness",0.55f},{"move",0.4f},{"space",0.35f},{"level",-12.6f} } },
        { "Stone Sphere",       "STRIKE",  { {"material",9},{"solid",5},{"dents",0.7f},{"hardness",0.75f},{"space",0.45f},{"level",-12.0f} } },
        { "Ceramic Bowl",       "STRIKE",  { {"material",6},{"solid",5},{"height",0.55f},{"width",1.3f},{"hardness",0.5f},{"space",0.4f},{"position",0.1f},{"level",2.6f} } },
        { "Twisted Hoop",       "STRIKE",  { {"material",4},{"solid",6},{"twist",0.9f},{"dents",0.3f},{"hardness",0.65f},{"move",0.3f},{"space",0.5f},{"echo",0.2f},{"level",-4.2f} } },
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
    // work out the preset's shape right away, so its first notes already ring on it
    modal::Shape sh;
    sh.solid = jlimit (0, 6, roundToInt (p ("solid")));
    sh.width = p ("width"); sh.height = p ("height"); sh.twist = p ("twist"); sh.dents = p ("dents");
    engine.buildNow (sh);
}

void PrismCatProcessor::randomise()
{
    Random rnd;
    auto set = [this] (const char* id, float v) { if (auto* r = apvts.getParameter (id)) r->setValueNotifyingHost (r->convertTo0to1 (v)); };
    set ("solid",     (float) rnd.nextInt (7));
    set ("width",     0.5f + rnd.nextFloat() * 1.3f);
    set ("height",    0.5f + rnd.nextFloat() * 1.3f);
    set ("twist",     rnd.nextFloat() < 0.4f ? rnd.nextFloat() * 2.0f - 1.0f : 0.0f);
    set ("dents",     rnd.nextFloat() < 0.5f ? rnd.nextFloat() * 0.8f : 0.0f);
    set ("material",  (float) rnd.nextInt (10) + (rnd.nextFloat() < 0.3f ? rnd.nextFloat() : 0.0f));
    set ("decay",     0.3f + rnd.nextFloat() * 0.5f);
    set ("damping",   0.3f + rnd.nextFloat() * 0.4f);
    set ("imperfect", rnd.nextFloat());
    set ("hardness",  0.2f + rnd.nextFloat() * 0.7f);
    set ("position",  rnd.nextFloat());
    set ("bow",       rnd.nextFloat() < 0.25f ? 0.5f + rnd.nextFloat() * 0.5f : 0.0f);
    set ("space",     0.2f + rnd.nextFloat() * 0.5f);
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
    setLatencySamples (engine.latency());     // the DAW shifts the track back by the limiter's 2 ms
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

    modal::Settings s;
    s.shape.solid = jlimit (0, 6, roundToInt (p ("solid")));
    s.shape.width = p ("width"); s.shape.height = p ("height"); s.shape.twist = p ("twist"); s.shape.dents = p ("dents");
    s.material = p ("material"); s.decay = p ("decay"); s.damping = p ("damping"); s.stiffness = p ("stiffness"); s.imperfection = p ("imperfect");
    s.tune = p ("tune"); s.hardness = p ("hardness"); s.velHard = p ("velhard"); s.position = p ("position"); s.spread = p ("spread");
    s.bow = p ("bow"); s.bowPressure = p ("pressure"); s.damper = p ("damper"); s.stereo = p ("stereo");
    s.strum = p ("strum"); s.move = p ("move"); s.warp = p ("warp"); s.lofi = p ("lofi"); s.tail = p ("tail"); s.chime = p ("chime"); s.space = p ("space"); s.echo = p ("echo"); s.echoTime = p ("echotime"); s.level = p ("level"); s.bendRange = p ("bend");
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
