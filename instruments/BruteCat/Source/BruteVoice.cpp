#include "BruteVoice.h"
#include "BruteBank.h"
#include "KitData.h"
#include <cmath>

namespace brute
{
namespace
{
    constexpr float twoPi = 6.283185307f, pi = 3.14159265f;

    inline float svf (float x, float g, float k, float& s1, float& s2, int mode)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float v3 = x - s2;
        const float v1 = a1 * s1 + g * a1 * v3;
        const float v2 = s2 + g * v1;
        s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
        if (mode == 1) return v2;            // low-pass
        if (mode == 2) return x - k * v1 - v2;   // high-pass
        return v1 * k;                       // band-pass
    }
    inline float gOf (float hz, double sr) { return std::tan (pi * juce::jlimit (15.0f, (float) sr * 0.45f, hz) / (float) sr); }
    inline float sq (double p) { return p - std::floor (p) < 0.5 ? 1.0f : -1.0f; }
}

juce::StringArray engineNames()
{
    return { "808 Kick", "Hard Kick", "Rumble Kick", "Snare", "Clap", "Closed Hat", "Open Hat", "Tom", "Cowbell", "Rim",
             "FM Perc", "Metal", "Zap", "Noise Hit", "Glitch", "808 Bass", "Stab", "Screech",
             "909 Kick", "Uptempo Kick", "Zaag Kick", "Snap", "Crash", "Ride", "Shaker", "Conga", "Clave", "Metal Pipe",
             "Vox Chop", "Hoover", "Reese", "Siren", "Laser", "Pluck", "Crusher", "Boom",
             "Soft Kick", "Brush", "Kalimba", "Marimba", "Bongo", "Tick", "Woodblock", "Bell" };
}

juce::StringArray flavourNames() { return { "Clean", "Dirty", "Fat", "Thin", "Rusty", "Nuclear", "Deep", "Bright", "Broken", "Monster", "Soft", "Warm", "Lo-fi", "Airy", "Dusty" }; }

Flavour flavour (int engine, int i)
{
    //                       tone   char   decay  drive  type       filter cut    reso   pitch
    static const Flavour f[flavours] {
        { 0.50f, 0.40f, 0.45f, 0.00f, Tube,      0, 1.00f, 0.10f,  0 },   // Clean
        { 0.55f, 0.55f, 0.45f, 0.55f, Tape,      0, 1.00f, 0.10f,  0 },   // Dirty
        { 0.40f, 0.65f, 0.60f, 0.35f, Tube,      1, 0.80f, 0.20f, -3 },   // Fat
        { 0.75f, 0.30f, 0.25f, 0.10f, Tube,      2, 0.35f, 0.15f,  3 },   // Thin
        { 0.50f, 0.60f, 0.45f, 0.50f, Crush,     1, 0.75f, 0.30f,  0 },   // Rusty
        { 0.65f, 0.90f, 0.55f, 0.85f, Fold,      0, 1.00f, 0.10f,  0 },   // Nuclear
        { 0.25f, 0.50f, 0.70f, 0.25f, Tape,      1, 0.60f, 0.25f, -7 },   // Deep
        { 0.85f, 0.45f, 0.35f, 0.20f, Tube,      2, 0.25f, 0.25f,  5 },   // Bright
        { 0.50f, 0.75f, 0.40f, 0.65f, RateCrush, 3, 0.65f, 0.50f,  0 },   // Broken
        { 0.45f, 1.00f, 0.80f, 1.00f, HardClip,  1, 0.70f, 0.45f, -5 },   // Monster
        { 0.30f, 0.20f, 0.40f, 0.00f, Tube,      1, 0.55f, 0.05f,  0 },   // Soft: rounded, no edge
        { 0.35f, 0.35f, 0.50f, 0.15f, Tape,      1, 0.62f, 0.10f, -2 },   // Warm: a little tape
        { 0.40f, 0.40f, 0.40f, 0.25f, Crush,     1, 0.50f, 0.15f, -1 },   // Lo-fi: dull and slightly crushed
        { 0.70f, 0.20f, 0.55f, 0.00f, Tube,      2, 0.20f, 0.05f,  2 },   // Airy: thin and open
        { 0.45f, 0.30f, 0.35f, 0.20f, Tape,      3, 0.55f, 0.20f,  0 } }; // Dusty: band-limited, like an old record
    auto x = f[juce::jlimit (0, flavours - 1, i)];
    // each engine leans its own way, so the same flavour isn't the same knob positions everywhere
    juce::Random r ((juce::int64) (engine * 131 + i * 7 + 1));
    x.tone = juce::jlimit (0.0f, 1.0f, x.tone + (r.nextFloat() - 0.5f) * 0.15f);
    x.character = juce::jlimit (0.0f, 1.0f, x.character + (r.nextFloat() - 0.5f) * 0.15f);
    return x;
}
juce::StringArray sampleModeNames() { return { "Classic", "Phase Warp", "Granular", "Cloner" }; }
juce::StringArray driveNames()      { return { "Tube", "Tape", "Fold", "Bit Crush", "Rate Crush", "Hard Clip", "Phase" }; }
juce::StringArray filterNames()     { return { "Off", "Low-pass", "High-pass", "Band-pass" }; }
juce::StringArray sampleNames()
{
    auto n = kitdata::groupNames();
    n.addArray (juce::StringArray { "Hardstyle Kick", "Gabber Loop", "Hooves", "Voice", "Cat", "Pig", "Elephant", "Dog", "Grunt", "Purr", "Your Sample" });
    return n;
}

int numTakes (int i) { return i < numKit ? (int) kitdata::groups()[(size_t) juce::jlimit (0, numKit - 1, i)].size() : 1; }

const Sample& builtInSample (int i, int take)
{
    static std::vector<std::vector<Sample>> kit;
    static Sample odd[numOdd];
    static bool loaded = false;
    if (! loaded)
    {
        for (auto& g : kitdata::groups())
        {
            kit.emplace_back();
            for (auto& t : g)
            {
                Sample smp; smp.rate = 32000.0;
                const auto* d = reinterpret_cast<const int16_t*> (t.data);
                smp.data.resize ((size_t) t.bytes / 2);
                for (size_t k = 0; k < smp.data.size(); ++k) smp.data[k] = (float) d[k] / 32768.0f;
                kit.back().push_back (std::move (smp));
            }
        }
        struct C { const char* d; int n; };
        const C clips[numOdd] {
            { BruteBank::real_kick_raw, BruteBank::real_kick_rawSize }, { BruteBank::real_gabber_raw, BruteBank::real_gabber_rawSize },
            { BruteBank::real_hooves_raw, BruteBank::real_hooves_rawSize }, { BruteBank::real_voice_raw, BruteBank::real_voice_rawSize },
            { BruteBank::real_cat_raw, BruteBank::real_cat_rawSize }, { BruteBank::real_pig_raw, BruteBank::real_pig_rawSize },
            { BruteBank::real_elephant_raw, BruteBank::real_elephant_rawSize }, { BruteBank::real_dog_raw, BruteBank::real_dog_rawSize },
            { BruteBank::real_grunt_raw, BruteBank::real_grunt_rawSize }, { BruteBank::real_purr_raw, BruteBank::real_purr_rawSize } };
        for (int k = 0; k < numOdd; ++k)
        {
            const auto* d = reinterpret_cast<const int16_t*> (clips[k].d);
            odd[k].data.resize ((size_t) clips[k].n / 2);
            for (size_t j = 0; j < odd[k].data.size(); ++j) odd[k].data[j] = (float) d[j] / 32768.0f;
            odd[k].rate = 22050.0;
        }
        loaded = true;
    }
    if (i < numKit)
    {
        const auto& g = kit[(size_t) juce::jlimit (0, (int) kit.size() - 1, i)];
        return g[(size_t) juce::jlimit (0, (int) g.size() - 1, take)];
    }
    return odd[juce::jlimit (0, numOdd - 1, i - numKit)];
}

int kitFor (int e, int variant)
{
    switch (e)
    {
        case Kick808: case Kick909: case SoftKick: return 0;                 // Acoustic Kick (as a layer)
        case Snare: return 1 + (variant % 3);                                // Snare Bright / Fat / Tight
        case Rim: return variant & 1 ? 6 : 5;                                // Cross Stick / Rimshot
        case Brush: return 7;                                                // Snare Ghost
        case HatClosed: return 8;
        case HatOpen: return 9;
        case Clap: case Snap: return 11;
        case Crash: return 12;
        case Ride: return 13;
        case Tom: return variant & 1 ? 16 : 15;
        case Conga: return 17;
        case Bongo: return 19;
        case Cowbell: return 22;
        case Clave: return 23;
        case Woodblock: return 24;
        case Shaker: return 26;
        case Pipe: return 30;                                                // Brake Drum
        default: return -1;
    }
}

//==============================================================================
void Voice::prepare (double sampleRate) { sr = sampleRate; dt = (float) (1.0 / sr); active = false; }

void Voice::trigger (const VoiceSettings& settings, float velocity, float pitchOffset, const Sample* sample, uint32_t seed)
{
    s = settings;
    smp = sample;
    vel = velocity;
    t = 0;
    rng.setSeed ((juce::int64) seed);
    const float pm = std::pow (2.0f, (s.pitch + pitchOffset) / 12.0f);
    static const float base[numEngines] { 48, 55, 50, 185, 1100, 330, 330, 110, 540, 1700, 160, 220, 2600, 2000, 300, 55, 220, 110,
                                          52, 58, 55, 2400, 330, 330, 6000, 220, 2500, 210, 160, 110, 55, 600, 3000, 220, 200, 38,
                                          50, 3000, 520, 440, 330, 4000, 900, 880 };
    baseHz = base[juce::jlimit (0, numEngines - 1, s.engine)] * pm;
    decaySec = 0.025f * std::pow (240.0f, s.decay);     // 25 ms .. 6 s
    revLen = s.reverse ? juce::jlimit (0.08f, 1.5f, decaySec * 0.6f) : 0.0f;
    for (auto& p : ph) p = 0;
    if (s.engine != Kick808 && s.engine != HardKick && s.engine != RumbleKick && s.engine != Bass808)
        for (auto& p : ph) p = rng.nextDouble() * 0.25;      // a real oscillator is never exactly at zero
    fmPh = rng.nextDouble();
    formS[0][0] = formS[0][1] = formS[1][0] = formS[1][1] = 0;
    if (s.engine == HatClosed || s.engine == HatOpen || s.engine == Metal || s.engine == Stab || s.engine == Screech || s.engine == Crash || s.engine == Ride || s.engine == Hoover || s.engine == Reese)
        for (auto& p : ph) p = rng.nextDouble();
    noiseLP = nState1 = nState2 = 0;
    for (int c = 0; c < 2; ++c) { bp1[c] = bp2[c] = hp1[c] = 0; }
    // the sampler
    if (smp != nullptr && ! smp->data.empty())
    {
        sStep = smp->rate / sr * std::pow (2.0, (double) (s.pitch + pitchOffset) / 12.0);
        sPos = juce::jlimit (0.0, (double) smp->data.size() - 2, (double) s.sampleStart * (double) smp->data.size());
        for (auto& g : grains) g.left = 0;
        if (s.reverse)   // start where the reversed hit ends, and read backwards
        {
            sPos = juce::jlimit (0.0, (double) smp->data.size() - 2, sPos + sStep * (double) (decaySec * 0.6f) * sr);
            sStep = -sStep;
        }
        grainTimer = 0;
    }
    glitchLeft = 0;
    fxLfo = rng.nextFloat(); fxRing = 0; fxCount = 0;
    fadeOut = 1; fadeStep = 0;
    crushCount = 0;
    active = true;
}

void Voice::choke() { if (active) fadeStep = (float) (1.0 / (0.004 * sr)); }

float Voice::synth()
{
    const float tn = s.tone, ch = s.character;
    float x = 0;
    auto noise = [this] { return rng.nextFloat() * 2.0f - 1.0f; };
    auto step = [this] (int i, float hz) { ph[i] += hz * dt; if (ph[i] >= 1.0) ph[i] -= std::floor (ph[i]); return (float) ph[i]; };
    switch (s.engine)
    {
        case Kick808:
        {
            const float f = baseHz * (1.0f + (2.0f + ch * 6.0f) * std::exp (-t * (30.0f + tn * 40.0f)));
            x = std::sin (twoPi * step (0, f));
            if (t < 0.004f) x += noise() * (1.0f - t / 0.004f) * 0.4f * tn;
            break;
        }
        case HardKick:   // gabber / hardstyle: a pitch drop driven into the wall
        {
            const float f = baseHz * (1.0f + (5.0f + tn * 8.0f) * std::exp (-t * (18.0f + tn * 30.0f)));
            const float body = std::sin (twoPi * step (0, f));
            const float drive = 4.0f + ch * 26.0f;
            x = std::tanh (body * drive) * 0.9f;
            if (ch > 0.6f) x = std::sin (x * pi * (1.0f + (ch - 0.6f) * 4.0f));         // the screaming fold of a gabber kick
            if (t < 0.006f) x += noise() * (1.0f - t / 0.006f) * 0.6f;                   // the click
            break;
        }
        case RumbleKick:  // techno: a kick and a dark, distorted rumble behind it
        {
            const float f = baseHz * (1.0f + 4.0f * std::exp (-t * 35.0f));
            const float kick = std::sin (twoPi * step (0, f)) * std::exp (-t * 9.0f);
            noiseLP += (noise() - noiseLP) * 0.02f;
            const float sub = std::sin (twoPi * step (1, baseHz * 0.98f));
            const float rumbleEnv = juce::jlimit (0.0f, 1.0f, (t - 0.03f) * 20.0f) * (0.5f + 0.5f * std::sin (twoPi * (4.0f + tn * 6.0f) * t));
            const float rumble = std::tanh ((sub + noiseLP * 8.0f) * (2.0f + ch * 8.0f)) * rumbleEnv * 0.6f;
            x = std::tanh ((kick + rumble) * 1.5f);
            break;
        }
        case Snare:
        {
            const float f = baseHz * (1.0f + std::exp (-t * 50.0f));
            const float body = (std::sin (twoPi * step (0, f)) + 0.5f * std::sin (twoPi * step (1, f * 1.48f))) * std::exp (-t * (25.0f - tn * 12.0f));
            const float n = svf (noise(), gOf (1800.0f + tn * 5000.0f, sr), 1.0f, nState1, nState2, 2);
            x = body * (1.0f - ch * 0.6f) + n * (0.5f + ch);
            break;
        }
        case Clap:
        {
            const float n = svf (noise(), gOf (900.0f + tn * 1600.0f, sr), 0.5f, nState1, nState2, 3) * 3.0f;
            float burst = 0;
            const int bursts = 3 + (int) (ch * 3.0f);
            for (int b = 0; b < bursts; ++b) { const float tb = t - (float) b * 0.009f; if (tb >= 0) burst = std::max (burst, std::exp (-tb * 180.0f)); }
            x = n * (burst + 0.6f * std::exp (-t * 14.0f) * (t > 0.02f ? 1.0f : 0.0f));
            break;
        }
        case HatClosed: case HatOpen:   // six detuned squares, like the 808's metal
        {
            static const float r[6] { 2.0f, 3.0f, 4.16f, 5.43f, 6.79f, 8.21f };
            const float f0 = 40.0f * (1.0f + tn) * baseHz / 330.0f;
            for (int i = 0; i < 6; ++i) x += sq (step (i, f0 * r[i]));
            x = svf (x / 6.0f, gOf (6000.0f + ch * 6000.0f, sr), 1.2f, nState1, nState2, 2) * 2.0f + noise() * 0.15f * ch;
            break;
        }
        case Tom:
        {
            const float f = baseHz * (1.0f + (0.6f + ch) * std::exp (-t * 18.0f)) * (0.6f + tn * 1.2f);
            x = std::sin (twoPi * step (0, f)) + noise() * 0.1f * std::exp (-t * 60.0f);
            break;
        }
        case Cowbell:   // the trap / phonk bell
        {
            const float f = baseHz * (0.7f + tn * 0.6f);
            x = svf ((sq (step (0, f)) + sq (step (1, f * 1.48f))) * 0.5f, gOf (f * 1.6f, sr), 0.6f, nState1, nState2, 3) * 2.5f;
            x *= 0.4f + 0.6f * std::exp (-t * (40.0f - ch * 30.0f));
            break;
        }
        case Rim:
            x = std::sin (twoPi * step (0, baseHz * (0.6f + tn * 0.8f))) * std::exp (-t * 120.0f) + noise() * std::exp (-t * 300.0f) * 0.6f;
            break;
        case FmPerc:
        {
            const float idx = (1.0f + ch * 12.0f) * std::exp (-t * 20.0f);
            const float f = baseHz * (0.5f + tn * 3.0f);
            fmPh += f * (1.0f + ch * 2.5f) * dt; fmPh -= std::floor (fmPh);
            x = std::sin (twoPi * step (0, f) + idx * std::sin (twoPi * (float) fmPh));
            break;
        }
        case Metal:     // industrial clang: inharmonic FM, ring-modulated
        {
            const float f = baseHz * (0.5f + tn * 2.0f);
            fmPh += f * 1.414f * dt; fmPh -= std::floor (fmPh);
            const float a = std::sin (twoPi * step (0, f) + (3.0f + ch * 8.0f) * std::sin (twoPi * (float) fmPh));
            const float b = std::sin (twoPi * step (1, f * 2.76f));
            x = a * (1.0f - ch * 0.5f) + a * b * ch;
            break;
        }
        case Zap:
            x = std::sin (twoPi * step (0, 50.0f + baseHz * (0.3f + tn) * std::exp (-t * (20.0f + ch * 80.0f))));
            break;
        case NoiseHit:
        {
            const float cut = baseHz * (0.2f + tn * 2.0f) * (1.0f + ch * 3.0f * std::exp (-t * 15.0f));
            x = svf (noise(), gOf (cut, sr), 0.4f + ch, nState1, nState2, 3) * 2.0f;
            break;
        }
        case Glitch:    // Aphex-style: tiny fragments, each a random pitch and shape
        {
            if (--glitchLeft <= 0)
            {
                glitchLeft = (int) (sr * (0.004 + (1.0f - tn) * 0.05 * rng.nextFloat()));
                glitchHz = baseHz * std::pow (2.0f, (rng.nextFloat() * 2.0f - 1.0f) * (1.0f + ch * 3.0f));
                glitchWave = rng.nextFloat();
            }
            const float p = step (0, glitchHz);
            x = glitchWave < 0.3f ? std::sin (twoPi * p) : glitchWave < 0.6f ? sq (p) : glitchWave < 0.8f ? 2.0f * p - 1.0f : noise();
            break;
        }
        case Bass808:   // a long 808 with a little slide and growl
        {
            const float f = baseHz * (1.0f + ch * 0.12f * std::exp (-t * 6.0f)) * (1.0f + 1.0f * std::exp (-t * 60.0f));
            x = std::tanh (std::sin (twoPi * step (0, f)) * (1.0f + tn * 5.0f));
            break;
        }
        case Stab:      // a chord: minor, minor 7 or sus, through a closing filter
        {
            static const float iv[3][4] { { 1, 1.189f, 1.498f, 1.782f }, { 1, 1.189f, 1.498f, 2.0f }, { 1, 1.335f, 1.498f, 2.0f } };
            const int c = juce::jlimit (0, 2, (int) (ch * 3.0f));
            for (int i = 0; i < 4; ++i) x += 2.0f * step (i, baseHz * iv[c][i]) - 1.0f;
            x = svf (x * 0.3f, gOf (300.0f + tn * 8000.0f * std::exp (-t * 8.0f), sr), 0.6f, nState1, nState2, 1);
            break;
        }
        case Screech:   // the hardstyle screech: detuned saws bent around, a filter that won't sit still
        {
            const float bendF = baseHz * std::pow (2.0f, (std::sin (twoPi * (2.0f + ch * 6.0f) * t) * (0.3f + ch)) / 12.0f * 12.0f * tn);
            for (int i = 0; i < 3; ++i) x += 2.0f * step (i, bendF * (1.0f + 0.01f * (float) (i - 1))) - 1.0f;
            x = svf (x * 0.4f, gOf (800.0f + 3000.0f * (0.5f + 0.5f * std::sin (twoPi * 5.0f * t)), sr), 0.25f, nState1, nState2, 1);
            x = std::tanh (x * 3.0f);
            break;
        }
        case Kick909:
        {
            const float f = baseHz * (1.0f + (3.0f + ch * 4.0f) * std::exp (-t * (45.0f + tn * 30.0f)));
            x = std::tanh (std::sin (twoPi * step (0, f)) * 1.6f);
            x += svf (noise(), gOf (5000.0f, sr), 1.0f, nState1, nState2, 2) * std::exp (-t * 250.0f) * (0.3f + tn * 0.5f);
            break;
        }
        case Uptempo:    // the long distorted uptempo kick: drop, then a tonal tail that slides down
        {
            const float f = baseHz * ((1.0f + 7.0f * std::exp (-t * 30.0f)) * (1.0f - tn * 0.35f * juce::jmin (1.0f, t * 3.0f)));
            const float b = std::sin (twoPi * step (0, f)) + 0.4f * std::sin (twoPi * step (1, f * 2.0f));
            x = std::tanh (b * (6.0f + ch * 30.0f));
            x = std::sin (x * pi * (0.7f + ch * 0.8f));
            if (t < 0.005f) x += noise() * 0.7f;
            break;
        }
        case Zaag:       // a gabber kick that turns into a saw
        {
            const float f = baseHz * (1.0f + 6.0f * std::exp (-t * 25.0f));
            const float kick = std::sin (twoPi * step (0, f));
            const float saw = 2.0f * step (1, f) - 1.0f;
            const float mix = juce::jlimit (0.0f, 1.0f, (t - 0.03f) * (6.0f + tn * 20.0f));
            x = std::tanh ((kick * (1 - mix) + saw * mix * (0.5f + ch)) * (5.0f + ch * 15.0f));
            break;
        }
        case Snap:
            x = svf (noise(), gOf (baseHz * (0.8f + tn * 0.6f), sr), 0.4f, nState1, nState2, 3) * 3.0f * (std::exp (-t * 90.0f) + 0.4f * std::exp (-std::abs (t - 0.012f) * 300.0f))
              + std::sin (twoPi * step (0, 1800.0f)) * std::exp (-t * 200.0f) * ch;
            break;
        case Crash: case Ride:
        {
            static const float r[6] { 1.0f, 1.47f, 1.98f, 2.76f, 3.56f, 4.21f };
            const float f0 = baseHz * (0.8f + tn);
            for (int i = 0; i < 6; ++i) x += sq (step (i, f0 * r[i]));
            x = x / 6.0f * (s.engine == Ride ? 0.6f : 0.4f) + noise() * (s.engine == Crash ? 0.6f + ch * 0.3f : 0.15f);
            x = svf (x, gOf (s.engine == Crash ? 3500.0f : 5000.0f, sr), 0.9f, nState1, nState2, 2);
            if (s.engine == Ride) x += std::sin (twoPi * step (5, 3100.0f * (0.8f + tn * 0.4f))) * 0.25f * std::exp (-t * 6.0f);   // the bell
            break;
        }
        case Shaker:
        {
            const float env = juce::jmin (1.0f, t * (60.0f + tn * 200.0f));
            x = svf (noise(), gOf (baseHz * (0.8f + tn * 0.5f), sr), 0.8f, nState1, nState2, 2) * env * 1.5f;
            if (ch > 0.5f) x *= 0.6f + 0.4f * std::sin (twoPi * 30.0f * t);   // a double shake
            break;
        }
        case Conga:
        {
            const float f = baseHz * (0.7f + tn * 0.8f) * (1.0f + 0.15f * std::exp (-t * 30.0f));
            x = std::sin (twoPi * step (0, f)) + noise() * std::exp (-t * 400.0f) * (0.3f + ch);
            break;
        }
        case Clave:
            x = std::sin (twoPi * step (0, baseHz * (0.7f + tn * 0.6f))) * std::exp (-t * (60.0f - ch * 30.0f));
            break;
        case Pipe:       // a metal pipe: inharmonic partials, the classic clang
        {
            static const float r[4] { 1.0f, 2.756f, 5.404f, 8.933f }, a[4] { 1.0f, 0.6f, 0.4f, 0.25f };
            for (int i = 0; i < 4; ++i) x += std::sin (twoPi * step (i, baseHz * (0.6f + tn * 1.2f) * r[i])) * a[i] * std::exp (-t * (2.0f + (float) i * (1.0f + ch * 4.0f)));
            x += noise() * std::exp (-t * 300.0f) * 0.5f;
            break;
        }
        case VoxChop:    // a sung syllable: a buzz through two vowel formants (tone picks the vowel)
        {
            static const float f1[5] { 800, 400, 300, 500, 350 }, f2[5] { 1200, 2000, 2300, 900, 700 };
            const float v = tn * 4.0f; const int i0 = juce::jmin (3, (int) v); const float fr = v - (float) i0;
            const float F1 = f1[i0] + (f1[i0 + 1] - f1[i0]) * fr, F2 = f2[i0] + (f2[i0 + 1] - f2[i0]) * fr;
            const float buzz = 2.0f * step (0, baseHz * (1.0f + 0.02f * std::sin (twoPi * 5.5f * t))) - 1.0f + noise() * 0.1f;
            x = svf (buzz, gOf (F1, sr), 0.15f, formS[0][0], formS[0][1], 3) * 1.2f + svf (buzz, gOf (F2, sr), 0.12f, formS[1][0], formS[1][1], 3) * (0.6f + ch * 0.4f);
            break;
        }
        case Hoover:     // the rave hoover: detuned pulses that swoop down into place
        {
            const float f = baseHz * std::pow (2.0f, (1.0f - juce::jmin (1.0f, t * (4.0f + tn * 10.0f))) * (0.5f + ch));
            for (int i = 0; i < 4; ++i) { const float p = step (i, f * (1.0f + 0.012f * (float) (i - 1.5f))); x += (p < 0.3f + 0.2f * std::sin (twoPi * 2.0f * t) ? 1.0f : -1.0f); }
            x = svf (x * 0.25f, gOf (1500.0f + tn * 3000.0f, sr), 0.6f, nState1, nState2, 1) * 1.2f;
            break;
        }
        case Reese:      // the drum and bass reese: two saws beating against each other
        {
            const float a = 2.0f * step (0, baseHz) - 1.0f, b = 2.0f * step (1, baseHz * (1.006f + ch * 0.02f)) - 1.0f;
            x = svf ((a + b) * 0.5f, gOf (200.0f + tn * 2500.0f, sr), 0.5f, nState1, nState2, 1) * 1.5f;
            x = std::tanh (x * 2.0f);
            break;
        }
        case Siren:
            x = std::sin (twoPi * step (0, baseHz * std::pow (2.0f, std::sin (twoPi * (0.5f + tn * 6.0f) * t) * (0.5f + ch))));
            x = std::tanh (x * 2.0f);
            break;
        case Laser:
            x = sq (step (0, 80.0f + baseHz * std::exp (-t * (10.0f + tn * 60.0f)))) * 0.7f;
            if (ch > 0.5f) x *= std::sin (twoPi * 40.0f * t) > 0 ? 1.0f : 0.3f;
            break;
        case Pluck:      // a short pluck: a bright saw whose filter closes fast
        {
            x = 2.0f * step (0, baseHz * (0.5f + tn)) - 1.0f + (2.0f * step (1, baseHz * (0.5f + tn) * 1.005f) - 1.0f);
            x = svf (x * 0.5f, gOf (300.0f + 8000.0f * std::exp (-t * (15.0f + (1.0f - ch) * 40.0f)), sr), 0.7f, nState1, nState2, 1);
            break;
        }
        case Crusher:    // noise and square, crushed to 3 bits inside the engine
        {
            const float v = sq (step (0, baseHz * (0.5f + tn * 2.0f))) * 0.6f + noise() * ch;
            x = std::round (v * 4.0f) / 4.0f;
            break;
        }
        case Boom:       // a sub explosion: a long falling sine with a noisy hit
        {
            const float f = baseHz * (1.0f + 2.5f * std::exp (-t * (6.0f + tn * 10.0f)));
            x = std::tanh (std::sin (twoPi * step (0, f)) * (1.5f + ch * 4.0f));
            noiseLP += (noise() - noiseLP) * 0.05f;
            x += noiseLP * 3.0f * std::exp (-t * 8.0f) * (0.5f + ch);
            break;
        }
        case SoftKick:   // a lo-fi kick: round, short pitch drop, no click
        {
            const float f = baseHz * (1.0f + (0.8f + ch) * std::exp (-t * (25.0f + tn * 20.0f)));
            x = std::sin (twoPi * step (0, f));
            noiseLP += (x - noiseLP) * 0.2f; x = noiseLP * 1.3f;
            break;
        }
        case Brush:      // a brush on a snare: soft noise with a swish
        {
            const float env = juce::jmin (1.0f, t * (40.0f + tn * 120.0f));
            x = svf (noise(), gOf (2500.0f + tn * 4000.0f, sr), 0.9f, nState1, nState2, 3) * env * (0.8f + 0.2f * std::sin (twoPi * 9.0f * t)) * 1.4f
              + std::sin (twoPi * step (0, 190.0f)) * std::exp (-t * 30.0f) * 0.25f * ch;
            break;
        }
        case Kalimba:    // a thumb piano: a sine and a quiet, quickly fading overtone
            x = std::sin (twoPi * step (0, baseHz * (0.5f + tn))) + std::sin (twoPi * step (1, baseHz * (0.5f + tn) * 5.95f)) * 0.3f * std::exp (-t * 30.0f)
              + noise() * std::exp (-t * 600.0f) * 0.2f * ch;
            break;
        case Marimba:    // wooden bar: the fundamental and a 4x partial
            x = std::sin (twoPi * step (0, baseHz * (0.5f + tn))) + std::sin (twoPi * step (1, baseHz * (0.5f + tn) * 3.93f)) * 0.35f * std::exp (-t * (12.0f + ch * 20.0f));
            break;
        case Bongo:
            x = std::sin (twoPi * step (0, baseHz * (0.7f + tn * 0.8f) * (1.0f + 0.2f * std::exp (-t * 40.0f)))) + noise() * std::exp (-t * 500.0f) * (0.2f + ch * 0.5f);
            break;
        case Tick:       // a clock tick / tiny click
            x = svf (noise(), gOf (baseHz * (0.5f + tn), sr), 0.3f, nState1, nState2, 3) * 2.0f * std::exp (-t * (300.0f - ch * 200.0f));
            break;
        case Woodblock:
            x = svf (std::sin (twoPi * step (0, baseHz * (0.6f + tn * 0.8f))) + noise() * 0.3f, gOf (baseHz * (0.6f + tn * 0.8f), sr), 0.25f, nState1, nState2, 3) * 1.5f;
            break;
        case Bell:       // a small bell: inharmonic partials ringing
        {
            static const float r[4] { 1.0f, 2.0f, 2.76f, 5.4f }, a[4] { 1.0f, 0.5f, 0.35f, 0.2f };
            for (int i = 0; i < 4; ++i) x += std::sin (twoPi * step (i, baseHz * (0.5f + tn) * r[i])) * a[i] * std::exp (-t * (1.5f + (float) i * (0.5f + ch * 2.0f)));
            break;
        }
        default: break;
    }
    return x;
}

float Voice::sampler()
{
    if (smp == nullptr || smp->data.size() < 8) return 0.0f;
    const auto& d = smp->data;
    const double len = (double) d.size() - 2;
    auto read = [&d, len] (double p) { if (p < 0 || p >= len) return 0.0f; const int i = (int) p; const float f = (float) (p - i); return d[(size_t) i] + (d[(size_t) i + 1] - d[(size_t) i]) * f; };
    switch (s.sampleMode)
    {
        case PhaseWarp:   // the read head speeds up and slows down inside every cycle
        {
            const double warp = std::sin (twoPi * (float) std::fmod (sPos / (200.0 + (1.0 - s.tone) * 4000.0), 1.0)) * s.character * 600.0;
            const float v = read (sPos + warp);
            sPos += sStep;
            return v;
        }
        case Granular:
        {
            if (--grainTimer <= 0)
            {
                grainTimer = (int) (sr * (0.01 + (1.0 - s.tone) * 0.05));
                for (auto& g : grains)
                    if (g.left <= 0)
                    {
                        g.len = (int) (sr * (0.02 + s.tone * 0.1));
                        g.left = g.len;
                        g.pos = sPos + (rng.nextFloat() * 2 - 1) * s.character * 0.3 * smp->rate;
                        g.step = sStep * std::pow (2.0, (rng.nextFloat() * 2 - 1) * s.character * 0.5);
                        break;
                    }
            }
            float v = 0;
            for (auto& g : grains)
                if (g.left > 0)
                {
                    const float u = 1.0f - (float) g.left / (float) g.len;
                    v += read (g.pos) * (0.5f - 0.5f * std::cos (twoPi * u));
                    g.pos += g.step; --g.left;
                }
            sPos += sStep * (0.25 + s.tone * 0.75);   // the cloud moves slower than the sample
            return v * 0.7f;
        }
        case Cloner:      // copies of the sample, slightly late and detuned: a thick, flamming smear
        {
            float v = 0;
            for (int c = 0; c < 4; ++c)
            {
                const double off = (double) c * s.character * 0.03 * smp->rate;
                const double det = 1.0 + (double) (c - 1.5f) * s.tone * 0.02;
                v += read ((sPos - off) * det);
            }
            sPos += sStep;
            return v * 0.4f;
        }
        default:
        {
            const float v = read (sPos);
            sPos += sStep;
            return v;
        }
    }
}

void Voice::render (float* L, float* R, float* dL, float* dR, float* rL, float* rR, int n)
{
    if (! active) return;
    const float cutHz = 20.0f * std::pow (1000.0f, s.cutoff);
    const float g = gOf (cutHz, sr), k = 2.0f - 1.9f * s.reso;
    const float a = s.driveAmt;
    const float pL = std::cos ((s.pan + 1) * 0.25f * pi), pR = std::sin ((s.pan + 1) * 0.25f * pi);
    const bool holdEnv = s.engine == HardKick || s.engine == Bass808 || s.engine == Screech || s.engine == Stab || s.engine == Uptempo || s.engine == Zaag
                         || s.engine == Hoover || s.engine == Reese || s.engine == Siren || s.engine == Boom;
    float peak = 0;
    for (int i = 0; i < n; ++i)
    {
        float x = 0;
        if (s.blend < 0.999f) x += synth() * (1.0f - s.blend);
        if (s.blend > 0.001f) x += sampler() * s.blend * 1.4f;

        // the amp envelope: 1 ms attack, then the decay (hard kicks and basses hold first)
        // REVERSE: the envelope runs backwards - it swells over revLen and stops with a tiny fade
        if (revLen > 0 && t > revLen) { active = false; break; }
        const float te = revLen > 0 ? revLen - t : t;
        float e = revLen > 0 ? juce::jmin (1.0f, te / 0.003f) : (t < 0.001f ? t / 0.001f : 1.0f);
        if (holdEnv) e *= te < decaySec * 0.5f ? 1.0f : std::exp (-(te - decaySec * 0.5f) / (decaySec * 0.25f));
        else e *= std::exp (-te / (decaySec * 0.35f));
        x *= e * vel;

        // drive
        if (a > 0.001f)
        {
            switch (s.drive)
            {
                case Tube:      x = std::tanh (x * (1.0f + a * 10.0f) + 0.15f * a) - std::tanh (0.15f * a); break;
                case Tape:      x = x * (1.0f + a * 4.0f) / (1.0f + std::abs (x * (1.0f + a * 4.0f))); break;
                case Fold:      x = std::sin (x * pi * 0.5f * (1.0f + a * 7.0f)); break;
                case Crush:     { const float q = std::pow (2.0f, 15.0f - a * 13.0f); x = std::round (x * q) / q; break; }
                case RateCrush: if (crushCount-- <= 0) { crushHold = x; crushCount = (int) (a * a * 40.0f); } x = crushHold; break;
                case HardClip:  x = juce::jlimit (-0.8f, 0.8f, x * (1.0f + a * 12.0f)); break;
                case PhaseDist: x = std::sin (x * pi * (1.0f + a * 5.0f)) * 0.8f; break;
                default: break;
            }
        }
        float l = x * pL, r = x * pR;
        if (s.filter > 0)
        {
            l = svf (l, g, k, f1[0], f2[0], s.filter);
            r = svf (r, g, k, f1[1], f2[1], s.filter);
        }
        if (s.fx > 0)
        {
            const float fa = s.fxAmt;
            switch (s.fx)
            {
                case 1:   // BITCRUSH: fewer samples and fewer bits
                {
                    if (fxCount-- <= 0) { fxHold[0] = l; fxHold[1] = r; fxCount = (int) (fa * fa * 24.0f); }
                    const float q = std::pow (2.0f, 14.0f - fa * 11.0f);
                    l = std::round (fxHold[0] * q) / q; r = std::round (fxHold[1] * q) / q; break;
                }
                case 2: case 3:   // CHORUS (slow, wide, no feedback) / FLANGER (short, sweeping, with feedback)
                {
                    const bool fl = s.fx == 3;
                    fxLfo += (float) ((fl ? 0.3 : 0.9) / sr); if (fxLfo >= 1) fxLfo -= 1;
                    const float ms[2] { fl ? 1.0f + 4.0f * (0.5f + 0.5f * std::sin (fxLfo * 2 * pi)) : 9.0f + 4.0f * std::sin (fxLfo * 2 * pi),
                                        fl ? 1.0f + 4.0f * (0.5f + 0.5f * std::cos (fxLfo * 2 * pi)) : 9.0f + 4.0f * std::cos (fxLfo * 2 * pi) };
                    float in[2] { l, r }, out[2];
                    for (int c = 0; c < 2; ++c)
                    {
                        const float d = juce::jlimit (1.0f, 2000.0f, ms[c] * 0.001f * (float) sr);
                        const float rp = (float) fxPos - d + 2048.0f; const int i0 = (int) rp; const float fr = rp - (float) i0;
                        const float dly = fxBuf[c][(size_t) (i0 & 2047)] * (1 - fr) + fxBuf[c][(size_t) ((i0 + 1) & 2047)] * fr;
                        fxBuf[c][(size_t) fxPos] = in[c] + (fl ? dly * 0.7f * fa : 0.0f);
                        out[c] = in[c] + dly * (fl ? 0.8f : 0.9f) * fa;
                    }
                    fxPos = (fxPos + 1) & 2047;
                    l = out[0]; r = out[1]; break;
                }
                case 4:   // GATE: cut it short (more = shorter), a 3 ms fade so it doesn't click
                {
                    const float len = 0.01f + decaySec * 0.4f * (1.0f - fa * 0.92f);
                    const float gG = t < len ? 1.0f : std::max (0.0f, 1.0f - (t - len) / 0.003f);
                    l *= gG; r *= gG; break;
                }
                case 5:   // RING: multiplied by a sine - metallic, bell-ish, robotic
                {
                    fxRing += (float) ((80.0 + 1800.0 * fa * fa) / sr); if (fxRing >= 1) fxRing -= 1;
                    const float m = std::sin (fxRing * 2 * pi);
                    l = l * (1 - fa) + l * m * fa; r = r * (1 - fa) + r * m * fa; break;
                }
                default: break;
            }
        }
        l *= s.level * fadeOut; r *= s.level * fadeOut;
        L[i] += l; R[i] += r;
        dL[i] += l * s.delaySend; dR[i] += r * s.delaySend;
        rL[i] += l * s.reverbSend; rR[i] += r * s.reverbSend;
        peak = std::max (peak, std::abs (l) + std::abs (r));

        t += dt;
        if (fadeStep > 0) { fadeOut -= fadeStep; if (fadeOut <= 0) { active = false; break; } }
        if (revLen <= 0 && e < 0.0002f && t > 0.01f) { active = false; break; }
    }
    meter = std::max (peak, meter * 0.85f);
}
}
