#include <array>
#include "FatEngine.h"
#include <juce_audio_formats/juce_audio_formats.h>

using namespace juce;

namespace fat
{
StringArray oscTypeNames()   { return { "Basic", "SuperSaw", "Wavetable", "FM", "Harmonic", "String", "Vocal", "Chip", "Fold", "Sync", "Noise", "Sample", "Granular" }; }
StringArray oscKnobNames (int t)
{
    static const char* n[][3] = {
        { "SHAPE", "PULSE WIDTH", "WARMTH" }, { "SAW / SQUARE", "SPREAD", "SIDES" }, { "TABLE", "POSITION", "WARP" },
        { "RATIO", "INDEX", "FEEDBACK" }, { "STRETCH", "BRIGHTNESS", "ODD / EVEN" }, { "PLUCK", "DAMPING", "POSITION" },
        { "VOWEL", "FORMANT", "BREATH" }, { "DUTY", "BITS", "TRILL" }, { "SOURCE", "FOLD", "SYMMETRY" },
        { "SAW / SQUARE", "SYNC", "WINDOW" }, { "COLOUR", "PITCH", "CRACKLE" },
        { "START", "LOOP", "REVERSE" }, { "POSITION", "GRAIN SIZE", "SPRAY" } };
    const int i = jlimit (0, numOscTypes - 1, t);
    return { n[i][0], n[i][1], n[i][2] };
}
StringArray filterNames()    { return { "Ladder LP 24", "LP 12", "Band Pass", "High Pass", "Notch" }; }
StringArray voiceModeNames() { return { "Poly", "Mono", "Legato" }; }
StringArray lfoShapeNames()  { return { "Sine", "Triangle", "Saw", "Square", "Random", "Wander" }; }
StringArray sourceNames()    { return { "-", "LFO 1", "LFO 2", "ENV 2", "CYC ENV", "VELOCITY", "KEY", "WHEEL", "PRESSURE", "RANDOM", "SEQ LANE" }; }
StringArray destNames()      { return { "-", "PITCH", "A WAVE", "A TIMBRE", "A SHAPE", "B TIMBRE", "B SHAPE", "CUTOFF", "RESO", "AMP", "PAN", "LFO1 RATE", "DETUNE", "NOISE" }; }
StringArray arpModeNames()   { return { "Off", "Arp Up", "Arp Down", "Arp Up-Down", "Arp Random", "Arp As Played", "Sequencer" }; }
StringArray rateNames()      { return { "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T" }; }
StringArray delayTimeNames() { return { "1/16", "1/8", "1/8 dot", "1/4", "1/4 dot", "1/2" }; }
StringArray scaleNames() { return { "Off", "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Pentatonic", "Minor Pent.", "Blues", "Harmonic Min.", "Japanese" }; }

int snapToScale (int n, int scale, int root)
{
    // each scale as 12 yes / no flags, from the root up
    static const char* masks[] = { "111111111111", "101011010101", "101101011010", "101101010110", "110101011010", "101010110101", "101011010110",
                                   "101010010100", "100101010010", "100111010010", "101101011001", "110001010010" };
    if (scale <= 0 || scale > 11) return n;
    for (int down = 0; down < 12; ++down)
    {
        const int pc = (((n - down - root) % 12) + 12) % 12;
        if (masks[scale][pc] == '1') return n - down;
    }
    return n;
}

StringArray filter2Names() { return { "Off", "LP 12", "Band Pass", "High Pass", "Notch", "Comb" }; }
StringArray filterRouteNames() { return { "Serial", "Parallel" }; }

StringArray chordNames() { return { "Off", "Octave", "Fifth", "Major", "Minor", "Sus4", "Maj7", "Min7", "Add9", "Power+Oct" }; }

StringArray categoryNames()  { return { "Bass", "Lead", "Pad", "Keys", "Pluck", "Seq", "FX", "Weird" }; }

namespace
{
constexpr double twoPi = MathConstants<double>::twoPi;
constexpr int tableSize = 2048, numTables = 6, numFrames = 8, numMips = 4;

inline float blep (double t, double dt)
{
    if (t < dt) { t /= dt; return (float) (t + t - t * t - 1.0); }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
    return 0.0f;
}
inline float sawB (double t, double dt) { return (float) (2.0 * t - 1.0) - blep (t, dt); }
inline float sqrB (double t, double dt, double pw)
{
    double t2 = t + (1.0 - pw); if (t2 >= 1.0) t2 -= 1.0;
    return (t < pw ? 1.0f : -1.0f) + blep (t, dt) - blep (t2, dt);
}
inline void adv (double& ph, double inc) { ph += inc; while (ph >= 1.0) ph -= 1.0; }
inline float fastSin (double ph)   // ph 0..1 -> sin, a cheap parabola (good enough for many partials)
{
    float x = (float) (ph - std::floor (ph)) * 2.0f - 1.0f;          // -1..1
    const float y = 4.0f * x * (1.0f - std::abs (x));
    return -(0.225f * (y * std::abs (y) - y) + y);
}

/** the built-in wavetables: 6 tables x 8 frames, each with 4 versions for higher and higher notes (fewer harmonics: no aliasing) */
struct Tables
{
    std::vector<float> data;    // [table][frame][mip][sample]
    float at (int t, int f, int m, int i) const { return data[(size_t) (((t * numFrames + f) * numMips + m) * tableSize + i)]; }
    Tables() : data ((size_t) numTables * numFrames * numMips * tableSize, 0.0f)
    {
        std::vector<float> sine (tableSize);
        for (int i = 0; i < tableSize; ++i) sine[(size_t) i] = (float) std::sin (twoPi * i / tableSize);
        const int maxH[numMips] = { 256, 64, 16, 4 };
        Random r (5);
        std::array<std::array<float, 257>, numFrames * numTables> amps {};
        for (int t = 0; t < numTables; ++t)
            for (int f = 0; f < numFrames; ++f)
            {
                auto& a = amps[(size_t) (t * numFrames + f)];
                const float x = (float) f / (numFrames - 1);
                for (int h = 1; h <= 256; ++h)
                {
                    const float fh = (float) h;
                    float v = 0.0f;
                    switch (t)
                    {
                        case 0:   // classic: sine -> triangle -> saw -> square
                        {
                            const float sine1 = h == 1 ? 1.0f : 0.0f, tri = (h % 2) ? 1.0f / (fh * fh) : 0.0f, saw = 1.0f / fh, sq = (h % 2) ? 1.0f / fh : 0.0f;
                            const float s3 = x * 3.0f;
                            v = s3 < 1.0f ? sine1 + (tri - sine1) * s3 : s3 < 2.0f ? tri + (saw - tri) * (s3 - 1.0f) : saw + (sq - saw) * (s3 - 2.0f);
                            break;
                        }
                        case 1:   // organ: drawbars pulled out one by one
                        {
                            const int bars[] = { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
                            for (int k = 0; k < 9; ++k) if (bars[k] == h) v = jlimit (0.0f, 1.0f, x * 9.0f - (float) k + 1.0f) * (k == 0 ? 1.0f : 0.7f);
                            break;
                        }
                        case 2:   // digital: random spectra, brighter and brighter
                            v = (0.3f + 0.7f * r.nextFloat()) / std::pow (fh, 1.6f - x * 1.1f);
                            break;
                        case 3:   // vowels: two formant hills moving (u -> o -> a -> e -> i)
                        {
                            const float f1 = 2.0f + x * 3.0f, f2 = 5.0f + x * 12.0f;
                            v = (std::exp (-std::pow ((fh - f1) / 1.5f, 2.0f)) + 0.7f * std::exp (-std::pow ((fh - f2) / 2.5f, 2.0f))) + 0.05f / fh;
                            break;
                        }
                        case 4:   // bell: the energy climbs into the upper partials
                        {
                            const int bell[] = { 1, 2, 3, 5, 7, 9, 12, 15 };
                            for (int k = 0; k < 8; ++k) if (bell[k] == h) v = std::exp (-std::pow ((float) k - x * 7.0f, 2.0f) / 3.0f) + (k == 0 ? 0.4f : 0.0f);
                            break;
                        }
                        default:  // pulse: the width narrows
                        {
                            const float w = 0.5f - 0.45f * x;
                            v = 2.0f / MathConstants<float>::pi * std::sin (MathConstants<float>::pi * fh * w) / fh;
                            break;
                        }
                    }
                    a[(size_t) h] = v;
                }
            }
        for (int t = 0; t < numTables; ++t)
            for (int f = 0; f < numFrames; ++f)
                for (int m = 0; m < numMips; ++m)
                {
                    const auto& a = amps[(size_t) (t * numFrames + f)];
                    float* out = &data[(size_t) (((t * numFrames + f) * numMips + m) * tableSize)];
                    for (int h = 1; h <= maxH[m]; ++h)
                        if (std::abs (a[(size_t) h]) > 1e-5f)
                            for (int i = 0; i < tableSize; ++i) out[i] += a[(size_t) h] * sine[(size_t) ((h * i) % tableSize)];
                    float pk = 1e-6f; for (int i = 0; i < tableSize; ++i) pk = jmax (pk, std::abs (out[i]));
                    for (int i = 0; i < tableSize; ++i) out[i] /= pk;
                }
    }
};
const Tables& tables() { static const Tables t; return t; }

const float vowelF[5][2] = { { 300, 870 }, { 570, 840 }, { 730, 1090 }, { 530, 1840 }, { 270, 2290 } };   // u o a e i
}

//==============================================================================
void Engine::useBuiltInSample()
{
    // the built-in sound when you have not loaded one: a synthetic "MEOW" (harmonics shaped by moving vowel formants: i -> a -> u)
    auto sd = std::make_unique<SampleData>();
    const double rate = 48000.0; const int n = (int) (rate * 0.9);
    sd->d.assign ((size_t) n, 0.0f); sd->rate = rate; sd->rootNote = 72; sd->name = "Meow (built in)";
    double ph = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / rate, x = t / 0.9;
        const double f0 = 520.0 + 180.0 * std::sin (MathConstants<double>::pi * jmin (1.0, x * 1.3)) - 90.0 * x;   // the cat's pitch: up, then down
        ph += f0 / rate;
        const double f1 = x < 0.4 ? 300.0 + x / 0.4 * 450.0 : 750.0 - (x - 0.4) / 0.6 * 420.0;                       // vowel: "i" -> "a" -> "u"
        const double f2 = x < 0.4 ? 2300.0 - x / 0.4 * 1150.0 : 1150.0 - (x - 0.4) / 0.6 * 300.0;
        double v = 0.0;
        for (int k = 1; k <= 24; ++k)
        {
            const double hf = f0 * k;
            if (hf > 9000.0) break;
            const double a = std::exp (-std::pow (std::log (hf / f1) / 0.35, 2.0)) + 0.6 * std::exp (-std::pow (std::log (hf / f2) / 0.3, 2.0)) + 0.05;
            v += a / std::sqrt ((double) k) * std::sin (twoPi * ph * k);
        }
        const double env = jmin (1.0, t / 0.04) * std::pow (1.0 - x, 0.6);
        sd->d[(size_t) i] = (float) (v * env * 0.3);
    }
    float pk = 0.001f; for (auto v : sd->d) pk = jmax (pk, std::abs (v));
    for (auto& v : sd->d) v *= 0.9f / pk;
    sample = sd.get();
    samples.push_back (std::move (sd));
    samplePath = File();
}

bool Engine::loadSample (const File& f)
{
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples < 64) return false;
    const int n = (int) jmin<int64> (r->lengthInSamples, (int64) (r->sampleRate * 20.0));   // at most 20 seconds
    AudioBuffer<float> buf ((int) jmax (1u, r->numChannels), n);
    r->read (&buf, 0, n, 0, true, true);
    auto sd = std::make_unique<SampleData>();
    sd->d.assign ((size_t) n, 0.0f); sd->rate = r->sampleRate; sd->rootNote = 60; sd->name = f.getFileNameWithoutExtension();
    for (int c = 0; c < buf.getNumChannels(); ++c) for (int i = 0; i < n; ++i) sd->d[(size_t) i] += buf.getSample (c, i) / (float) buf.getNumChannels();
    float pk = 0.001f; for (auto v : sd->d) pk = jmax (pk, std::abs (v));
    for (auto& v : sd->d) v *= 0.9f / pk;   // every sample about as loud
    sample = sd.get();
    samples.push_back (std::move (sd));
    samplePath = f;
    return true;
}

Engine::Engine()
{
    useBuiltInSample();
    tables();
    for (auto& a : scope) a = 0.0f;
    for (auto& v : voices) { v.a.ks.assign (4096, 0.0f); v.b.ks.assign (4096, 0.0f); }
    held.reserve (128); stack.reserve (128);
    const int def[16] = { 0, 0, 12, 0, 7, 0, 10, 12, 0, 0, 12, 0, 7, 3, 5, 7 };
    for (int i = 0; i < numSteps; ++i) { steps[(size_t) i].note = def[i]; steps[(size_t) i].accent = i % 4 == 0; steps[(size_t) i].mod = (float) std::sin (i * 0.8); }
}

void Engine::prepare (double sampleRate, int blockSize)
{
    sr = sampleRate;
    chL.assign (4096, 0.0f); chR.assign (4096, 0.0f);
    dlL.assign ((size_t) (sr * 2.5) + 4, 0.0f); dlR.assign ((size_t) (sr * 2.5) + 4, 0.0f);
    tmpL.assign ((size_t) jmax (16, blockSize) * 2, 0.0f); tmpR.assign ((size_t) jmax (16, blockSize) * 2, 0.0f);
    verb.setSampleRate (sr);
    shL.assign (8192, 0.0f); shR.assign (8192, 0.0f);
    wetL.assign ((size_t) jmax (blockSize, 4096), 0.0f); wetR.assign ((size_t) jmax (blockSize, 4096), 0.0f);
    outS.reset (sr, 0.05); outS.setCurrentAndTargetValue (1.0f);
    reset();
}

void Engine::reset()
{
    for (auto& v : voices) v.active = false;
    held.clear(); stack.clear();
    std::fill (chL.begin(), chL.end(), 0.0f); std::fill (chR.begin(), chR.end(), 0.0f);
    std::fill (dlL.begin(), dlL.end(), 0.0f); std::fill (dlR.begin(), dlR.end(), 0.0f);
    verb.reset();
    std::fill (shL.begin(), shL.end(), 0.0f); std::fill (shR.begin(), shR.end(), 0.0f);
    compEnv = 0.0f; compGain = 1.0f; eqLoL = eqLoR = eqHiL = eqHiR = 0.0f;
    beats = 0.0; nextStep = 0.0; stepIdx = 0; arpNote = -1; latched = false;
}

int Engine::activeVoices() const { int n = 0; for (auto& v : voices) n += v.active ? 1 : 0; return n; }

//==============================================================================
void Engine::initOsc (Osc& o, const OscSettings& s, double hz, float vel)
{
    for (int u = 0; u < maxUnison; ++u) { o.ph[(size_t) u] = rng.nextDouble(); o.ph2[(size_t) u] = rng.nextDouble(); o.ph3[(size_t) u] = rng.nextDouble(); o.fb[(size_t) u] = 0.0f; }
    o.n1 = o.n2 = o.f1a = o.f1b = o.f2a = o.f2b = o.f3a = o.f3b = 0.0f; o.chipStep = 0;
    if (s.type == SampleOsc)
    {
        const auto& sd = *sample.load();
        const double len = (double) sd.d.size();
        for (int u = 0; u < maxUnison; ++u) o.ph[(size_t) u] = s.shape > 0.5f ? len - 2.0 - s.wave * (len - 64.0) : s.wave * (len - 64.0);
    }
    if (s.type == GranularOsc) { for (auto& g : o.grains) g.on = false; for (auto& ng : o.nextGrain) ng = 0; }
    if (s.type == String)
    {
        // the string: one period of noise (bright or dull), the pluck
        const int len = jlimit (4, (int) o.ks.size() - 1, (int) (sr / hz));
        float lp = 0.0f;
        const float bright = 0.2f + 0.8f * (1.0f - s.wave);
        for (int i = 0; i < len; ++i) { const float w = rng.nextFloat() * 2.0f - 1.0f; lp += bright * (w - lp); o.ks[(size_t) i] = lp * vel * 1.4f; }
        o.ksPos = 0; o.ksLast = 0.0f;
    }
}

float Engine::oscSample (Osc& o, const OscSettings& s, int u, double dt, float wave, float timbre, float shape, double hz)
{
    auto& ph = o.ph[(size_t) u];
    auto& ph2 = o.ph2[(size_t) u];
    float out = 0.0f;
    switch (s.type)
    {
        case Basic:
        {
            // saw -> square -> triangle -> sine
            const double pw = 0.5 - 0.45 * timbre;
            const float saw = sawB (ph, dt), sq = sqrB (ph, dt, pw);
            const float tri = (float) (ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph), sn = fastSin (ph);
            const float w3 = wave * 3.0f;
            out = w3 < 1.0f ? saw + (sq - saw) * w3 : w3 < 2.0f ? sq + (tri - sq) * (w3 - 1.0f) : tri + (sn - tri) * (w3 - 2.0f);
            if (shape > 0.01f) { const float k = 1.0f + shape * 4.0f; out = std::tanh (out * k) / std::tanh (k); }
            adv (ph, dt);
            break;
        }
        case SuperSaw:
        {
            static const double off[7] = { -1.0, -0.66, -0.33, 0.0, 0.33, 0.66, 1.0 };
            // 7 saws inside one: the phases live in ph (u = 0) and the 6 next unison slots' ph2
            double* phs[7] = { &ph, &o.ph2[0], &o.ph2[1], &o.ph2[2], &o.ph2[3], &o.ph2[4], &o.ph2[5] };
            if (u > 0) { phs[1] = &o.ph3[(size_t) u]; }   // (stacked unison copies: 2 saws each, each with its own phase)
            const int n = u == 0 ? 7 : 2;
            for (int k = 0; k < n; ++k)
            {
                const double inc = dt * (1.0 + off[k] * (0.002 + timbre * 0.025));
                const float sa = sawB (*phs[k], inc), sq = sqrB (*phs[k], inc, 0.5);
                out += (sa + (sq - sa) * wave) * (k == 3 ? 1.0f : 0.3f + 0.7f * shape);
                adv (*phs[k], inc);
            }
            out *= u == 0 ? 0.35f : 0.6f;
            break;
        }
        case Wavetable:
        {
            const auto& T = tables();
            const int t = jlimit (0, numTables - 1, (int) (wave * (numTables - 0.001f)));
            const float pos = jlimit (0.0f, 1.0f, timbre) * (numFrames - 1);
            const int f0 = (int) pos, f1 = jmin (numFrames - 1, f0 + 1);
            const float fr = pos - (float) f0;
            const double maxH = 0.45 / dt;
            int m = 0; while (m < numMips - 1 && (256 >> (2 * m)) > maxH) ++m;
            // WARP bends the phase: the wave squeezes to the start (brighter, like phase distortion)
            double p = ph;
            if (shape > 0.01f) { const double k = 1.0 + shape * 6.0; p = p < 1.0 / k ? p * k * 0.5 : 0.5 + (p - 1.0 / k) / (1.0 - 1.0 / k) * 0.5; }
            const double idx = p * tableSize;
            const int i0 = (int) idx % tableSize, i1 = (i0 + 1) % tableSize;
            const float ff = (float) (idx - std::floor (idx));
            const float a0 = T.at (t, f0, m, i0) + ff * (T.at (t, f0, m, i1) - T.at (t, f0, m, i0));
            const float a1 = T.at (t, f1, m, i0) + ff * (T.at (t, f1, m, i1) - T.at (t, f1, m, i0));
            out = a0 + (a1 - a0) * fr;
            adv (ph, dt);
            break;
        }
        case FM:
        {
            static const double ratios[] = { 0.5, 1.0, 1.5, 2.0, 3.0, 3.5, 4.0, 5.0, 7.0 };
            const double ratio = ratios[jlimit (0, 8, (int) (wave * 8.99f))];
            auto& fbk = o.fb[(size_t) u];
            const float mod = (float) std::sin (twoPi * ph2 + fbk * shape * 2.5f);
            fbk = mod;
            out = (float) std::sin (twoPi * ph + mod * timbre * 8.0f);
            adv (ph, dt); adv (ph2, dt * ratio);
            break;
        }
        case Harmonic:
        {
            // 12 partials: BRIGHTNESS = how slowly they fade, ODD / EVEN = which ones, STRETCH = out of tune (like a piano or a bell)
            const float roll = 0.4f + (1.0f - timbre) * 2.0f, stretch = wave * 0.03f;
            float sum = 0.0f, norm = 0.0f;
            // 1 / k^roll for the 12 partials: worked out only when BRIGHTNESS moves (it was 12 pow() per sample per copy)
            static thread_local float cachedRoll = -1.0f;
            static thread_local std::array<float, 13> fall {};
            if (std::abs (roll - cachedRoll) > 1.0e-4f)
            {
                cachedRoll = roll;
                for (int k = 1; k <= 12; ++k) fall[(size_t) k] = std::pow ((float) k, -roll);
            }
            for (int k = 1; k <= 12; ++k)
            {
                if (k * hz * (1.0 + stretch * k) > sr * 0.45) break;
                const float oe = (k % 2 == 0) ? (1.0f - shape) : (0.3f + 0.7f * shape);
                const float a = oe * fall[(size_t) k];
                sum += a * fastSin (ph * k * (1.0 + stretch * (k - 1)));
                norm += a;
            }
            out = sum / jmax (0.3f, norm) * 1.4f;
            adv (ph, dt);
            break;
        }
        case String:
        {
            // Karplus-Strong: the pluck goes round a delay one period long, dulled a little each time
            const int len = jlimit (4, (int) o.ks.size() - 1, (int) (sr / hz));
            const int nx = (o.ksPos + 1) % len;
            const float a = o.ks[(size_t) o.ksPos], b = o.ks[(size_t) nx];
            const float damp = 0.5f - 0.48f * timbre * 0.5f;
            const float y = (a * (1.0f - damp) + b * damp) * (0.9995f - timbre * 0.004f);
            out = (a - shape * o.ksLast) * 1.6f;    // POSITION: where the string is plucked (a comb)
            o.ksLast = a;
            o.ks[(size_t) o.ksPos] = y;
            o.ksPos = nx;
            break;
        }
        case Vocal:
        {
            // a saw through two mouth resonances; VOWEL moves them u-o-a-e-i, FORMANT shifts them, BREATH adds air
            const float sa = sawB (ph, dt);
            adv (ph, dt);
            const float v = wave * 3.999f; const int vi = (int) v; const float vf = v - (float) vi;
            const float shift = 0.7f + timbre * 0.7f;
            const float F1 = (vowelF[vi][0] + (vowelF[vi + 1][0] - vowelF[vi][0]) * vf) * shift;
            const float F2 = (vowelF[vi][1] + (vowelF[vi + 1][1] - vowelF[vi][1]) * vf) * shift;
            const float in = sa + (rng.nextFloat() * 2.0f - 1.0f) * shape * 0.6f;
            auto svf = [this] (float x, float fc, float& lo, float& bp) { const float f = 2.0f * std::sin (MathConstants<float>::pi * jmin (fc, (float) sr * 0.2f) / (float) sr); const float hi = x - lo - 0.12f * bp; bp += f * hi; lo += f * bp; return bp; };
            if (u == 0) out = svf (in, F1, o.f1a, o.f1b) * 0.5f + svf (in, F2, o.f2a, o.f2b) * 0.35f;
            else out = sa * 0.15f;
            break;
        }
        case Chip:
        {
            const double duty = wave < 0.33f ? 0.125 : wave < 0.66f ? 0.25 : 0.5;
            // TRILL: the classic game-console fast octave flip
            double d = dt;
            if (shape > 0.02f && u == 0) { ++o.chipStep; const int per = (int) (sr * (0.08 - shape * 0.07)); if ((o.chipStep / jmax (1, per)) % 2) d *= 2.0; }
            out = ph < duty ? 0.8f : -0.8f;
            const float levels = 2.0f + (1.0f - timbre) * 14.0f;
            out = std::round (out * levels) / levels;
            adv (ph, d);
            break;
        }
        case Fold:
        {
            const float src = wave < 0.5f ? fastSin (ph) : (float) (ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph);
            const float x = src * (1.0f + timbre * 7.0f) + (shape - 0.5f) * 1.5f;
            out = std::sin (x * MathConstants<float>::halfPi);
            adv (ph, dt);
            break;
        }
        case Sync:
        {
            // a "slave" wave restarted by the main one every cycle: SYNC = how fast the slave runs (the vowel-like rip)
            const double ratio = 1.0 + timbre * 7.0;
            const float sl = (float) (2.0 * ph2 - 1.0), sq = ph2 < 0.5 ? 1.0f : -1.0f;
            out = (sl + (sq - sl) * wave) * (float) std::pow (1.0 - ph, shape * 2.0);
            adv (ph2, dt * ratio);
            ph += dt; if (ph >= 1.0) { ph -= 1.0; ph2 = 0.0; }
            break;
        }
        case NoiseOsc:
        {
            // noise tuned to the note: a resonant band at the pitch (PITCH = how clearly), COLOUR = dark / bright, CRACKLE = dust
            const float w = rng.nextFloat() * 2.0f - 1.0f;
            o.n1 += (0.1f + wave * 0.9f) * (w - o.n1);
            const float f = 2.0f * std::sin (MathConstants<float>::pi * jmin ((float) hz, (float) sr * 0.2f) / (float) sr);
            const float q = 1.0f - timbre * 0.97f;
            const float hi = o.n1 - o.f3a - q * o.f3b; o.f3b += f * hi; o.f3a += f * o.f3b;
            out = o.f3b * (0.5f + timbre * 2.0f) + o.n1 * (1.0f - timbre) * 0.5f;
            if (shape > 0.01f && rng.nextFloat() < shape * 0.002f) out += (rng.nextFloat() - 0.5f) * 3.0f;
            adv (ph, dt);
            break;
        }
        case SampleOsc:
        {
            // SAMPLE: your sound, played at the key's pitch (root = C4 for a loaded file). START = where it begins,
            // LOOP = 0: once / more: loops that much of what follows, REVERSE = plays it backwards
            const auto& sd = *sample.load();
            const double len = (double) sd.d.size();
            const double ratio = hz / (440.0 * std::pow (2.0, (sd.rootNote - 69) / 12.0)) * sd.rate / sr;
            const bool rev = shape > 0.5f;
            const double start = wave * (len - 64.0);
            auto at = [&sd, len] (double p) { if (p < 0.0 || p >= len - 1.0) return 0.0f; const int i = (int) p; const float f = (float) (p - i); return sd.d[(size_t) i] + (sd.d[(size_t) i + 1] - sd.d[(size_t) i]) * f; };
            out = at (ph);
            if (timbre > 0.05f)
            {
                const double loopLen = jmax (64.0, (len - start - 2.0) * timbre);
                const double xf = jmin (256.0, loopLen * 0.25);
                if (! rev)
                {
                    const double end = start + loopLen;
                    if (ph > end - xf) { const float w = (float) ((ph - (end - xf)) / xf); out = out * (1.0f - w) + at (ph - loopLen) * w; }
                    if (ph >= end) ph -= loopLen;
                }
                else
                {
                    const double hiEnd = len - 2.0 - start, lo = hiEnd - loopLen;
                    if (ph < lo + xf) { const float w = (float) ((lo + xf - ph) / xf); out = out * (1.0f - w) + at (ph + loopLen) * w; }
                    if (ph <= lo) ph += loopLen;
                }
            }
            ph += rev ? -ratio : ratio;
            break;
        }
        case GranularOsc:
        {
            // GRANULAR: many tiny slices ("grains", 10-250 ms) from around POSITION, each faded in and out, overlapping -
            // the sound freezes into a cloud you can play. SPRAY scatters where the grains come from.
            const auto& sd = *sample.load();
            const int len = (int) sd.d.size();
            const double ratio = hz / (440.0 * std::pow (2.0, (sd.rootNote - 69) / 12.0)) * sd.rate / sr;
            const int gLen = (int) (sr * (0.01 + timbre * timbre * 0.24));
            const int every = jmax (16, gLen / 4);    // 4 grains at once
            auto& next = o.nextGrain[(size_t) u];
            if (--next <= 0)
            {
                next = every + rng.nextInt (jmax (1, every / 3));
                for (int k = 0; k < 4; ++k)
                {
                    auto& g = o.grains[(size_t) (u * 4 + k)];
                    if (g.on) continue;
                    const double centre = wave * (len - 1) + (rng.nextFloat() * 2.0f - 1.0f) * shape * (float) len * 0.5f;
                    g.pos = jlimit (0.0, (double) len - 2.0, centre); g.age = 0; g.len = gLen; g.on = true;
                    break;
                }
            }
            for (int k = 0; k < 4; ++k)
            {
                auto& g = o.grains[(size_t) (u * 4 + k)];
                if (! g.on) continue;
                const int i = (int) g.pos;
                if (i >= len - 1) { g.on = false; continue; }
                const float f = (float) (g.pos - i);
                const float x = sd.d[(size_t) i] + (sd.d[(size_t) i + 1] - sd.d[(size_t) i]) * f;
                const float w = std::sin (MathConstants<float>::pi * (float) g.age / (float) g.len);   // the fade: a smooth hump, no clicks
                out += x * w * w * 0.7f;
                g.pos += ratio;
                if (++g.age >= g.len) g.on = false;
            }
            break;
        }
        default: break;
    }
    return out;
}

void Engine::drawCycle (const OscSettings& s, std::array<float, 128>& out)
{
    if (s.type == SampleOsc || s.type == GranularOsc)
    {
        // the whole sample, squeezed into 128 points (the loudest point of each slice, alternating up / down)
        const auto& sd = *sample.load();
        const size_t len = sd.d.size();
        for (size_t i = 0; i < 128; ++i)
        {
            float pk = 0.0f; for (size_t k = i * len / 128; k < (i + 1) * len / 128; ++k) pk = jmax (pk, std::abs (sd.d[k]));
            out[i] = (i % 2 ? -pk : pk);
        }
        return;
    }
    Osc o; o.ks.assign (4096, 0.0f);
    const double hz = sr / 128.0;
    OscSettings s2 = s;
    initOsc (o, s2, hz, 1.0f);
    for (int u = 0; u < maxUnison; ++u) { o.ph[(size_t) u] = 0.0; o.ph2[(size_t) u] = 0.0; o.ph3[(size_t) u] = 0.0; }
    // run a few cycles (so strings and filters settle), keep the last
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < 128; ++i)
        {
            const float v = oscSample (o, s2, 0, 1.0 / 128.0, s.wave, s.timbre, s.shape, hz);
            if (c == 3) out[(size_t) i] = v;
        }
}

//==============================================================================
float Engine::modSource (int src, const Voice& v) const
{
    switch (src)
    {
        case SrcLfo1: return lfo1;
        case SrcLfo2: return lfo2;
        case SrcEnv2: return v.modEnv;
        case SrcCyc: return v.cyc;
        case SrcVel: return v.vel;
        case SrcKey: return (float) (v.note - 60) / 36.0f;
        case SrcWheel: return wheel;
        case SrcPressure: return jmax (pressure, touch.load(), chPress[(size_t) v.channel]);
        case SrcRandom: return v.rnd;
        case SrcSeq: return seqMod;
        default: return 0.0f;
    }
}

void Engine::startVoice (Voice& v, int note, float vel, const Settings& s, bool legato)
{
    const double hz = 440.0 * std::pow (2.0, (note - 69) / 12.0);
    v.note = note; v.targetHz = hz;
    v.channel = jlimit (1, 16, curChannel);
    if (legato && v.active && ! v.released) return;            // legato: only the pitch glides
    if (s.glide <= 0.001f || ! v.active) v.hz = hz;
    // a voice that still sounds is NOT reset to zero (that is a click): the envelopes start again from where they are,
    // the filter and the oscillators keep running - like a real analog synth retriggering
    const bool sounding = v.active && v.ampEnv > 0.0005f;
    v.active = true; v.released = false;
    v.vel = vel; v.rnd = rng.nextFloat() * 2.0f - 1.0f;
    // still sounding: a short dip first (stage 4), then the attack from (almost) zero - punchy like a fresh note, but no click
    v.ampStage = sounding ? 4 : 0; v.modStage = 0;
    v.cycStage = 0;
    v.age = ++voiceCounter;
    if (! sounding)
    {
        v.ampEnv = 0.0f; v.modEnv = 0.0f; v.cyc = 0.0f;
        for (auto& x : v.s) x = 0.0f;
        for (auto& x : v.sR) x = 0.0f;
        v.svf1 = v.svf2 = v.svfR1 = v.svfR2 = 0.0f;
        v.modsInit = false;
        v.gNow = -1.0f; v.g2Now = -1.0f; v.f2a = v.f2b = v.f2aR = v.f2bR = 0.0f;
        v.combL.fill (0.0f); v.combR.fill (0.0f);
        for (size_t k = 0; k < v.drift.size(); ++k) { v.drift[k] = rng.nextFloat() * 2.0f - 1.0f; v.driftTo[k] = rng.nextFloat() * 2.0f - 1.0f; }
        initOsc (v.a, s.a, hz, vel);
        initOsc (v.b, s.b, hz, vel);
        // the first copy of both oscillators and the sub start together (like "osc reset" on a hardware synth):
        // B and the sub often sit on the same pitch - with random phases they would cancel on one note and add up on the next
        v.a.ph[0] = v.b.ph[0] = 0.0; v.subPh = 0.0;
    }
    else
    {
        // only the string needs a new pluck, and a sample has to start from its beginning again
        if (s.a.type == String || s.a.type == SampleOsc) initOsc (v.a, s.a, hz, vel);
        if (s.b.type == String || s.b.type == SampleOsc) initOsc (v.b, s.b, hz, vel);
    }
}

void Engine::noteOn (int note, float vel, const Settings& s)
{
    if (s.voiceMode == 0)
    {
        Voice* pick = nullptr;
        const int limit = jlimit (1, maxVoices, s.voices);
        for (int i = 0; i < limit; ++i) if (voices[(size_t) i].active && voices[(size_t) i].note == note) { pick = &voices[(size_t) i]; break; }
        if (pick == nullptr) for (int i = 0; i < limit; ++i) if (! voices[(size_t) i].active) { pick = &voices[(size_t) i]; break; }
        if (pick == nullptr)
        {
            pick = &voices[0];
            for (int i = 0; i < limit; ++i)
            {
                auto& v = voices[(size_t) i];
                if ((v.released && ! pick->released) || (v.released == pick->released && v.age < pick->age)) pick = &v;
            }
        }
        startVoice (*pick, note, vel, s, false);
        return;
    }
    // mono / legato with the arp / sequencer: the arp is the player - one note at a time, no key stack
    // (the stack holds YOUR keys then; mixing the two made the arp notes never let go)
    if (s.arpMode != ArpOff) { startVoice (voices[0], note, vel, s, s.voiceMode == 2); return; }
    // mono / legato: one voice, a stack of held notes (the last one plays)
    stack.erase (std::remove (stack.begin(), stack.end(), note), stack.end());
    if (stack.size() < stack.capacity()) stack.push_back (note);
    startVoice (voices[0], note, vel, s, s.voiceMode == 2);
}

void Engine::noteOff (int note, const Settings& s)
{
    if (s.voiceMode == 0)
    {
        for (auto& v : voices) if (v.active && v.note == note && ! v.released) { v.released = true; v.ampStage = 3; v.modStage = 3; }
        return;
    }
    auto& v = voices[0];
    if (s.arpMode != ArpOff) { if (v.active && v.note == note) { v.released = true; v.ampStage = 3; v.modStage = 3; } return; }
    stack.erase (std::remove (stack.begin(), stack.end(), note), stack.end());
    if (! stack.empty()) { if (v.active && v.note == note) startVoice (v, stack.back(), v.vel, s, true); }
    else if (v.active && v.note == note) { v.released = true; v.ampStage = 3; v.modStage = 3; }
}

//==============================================================================
void Engine::renderVoice (Voice& v, float* L, float* R, int n, const Settings& s)
{
    // envelope times: knob 0..1 -> about 1 ms .. 8 s (a square curve: fine control at the short end)
    auto secs = [] (float x, float mx) { return 0.001f + x * x * mx; };
    const float aAtt = 1.0f / (secs (s.aA, 8.0f) * (float) sr), aDec = std::exp (-4.0f / (secs (s.aD, 8.0f) * (float) sr)), aRel = std::exp (-5.0f / (secs (s.aR, 10.0f) * (float) sr));
    const float eAtt = 1.0f / (secs (s.eA, 8.0f) * (float) sr), eDec = std::exp (-4.0f / (secs (s.eD, 8.0f) * (float) sr)), eRel = std::exp (-5.0f / (secs (s.eR, 10.0f) * (float) sr));
    const float cRise = 1.0f / (secs (s.cycRise, 4.0f) * (float) sr), cFall = 1.0f / (secs (s.cycFall, 4.0f) * (float) sr);
    const float glideC = s.glide > 0.001f && s.voiceMode != 0 ? std::exp (-1.0f / ((0.005f + s.glide * s.glide * 0.8f) * (float) sr)) : 0.0f;
    const int uni = jlimit (1, maxUnison, s.unison);
    const float dipC = std::exp (-1.0f / (0.0012f * (float) sr));   // ~4 ms down to near silence: smooth even for a loud stolen voice

    for (int start = 0; start < n; start += 16)
    {
        const int m = jmin (16, n - start);
        // the slow things, once every 16 samples: the mod envelope, the cycling envelope, the matrix
        for (int k = 0; k < m; ++k)
        {
            if (v.modStage == 0) { v.modEnv += eAtt; if (v.modEnv >= 1.0f) { v.modEnv = 1.0f; v.modStage = 1; } }
            else if (v.modStage == 1) v.modEnv = s.eS + (v.modEnv - s.eS) * eDec;
            else v.modEnv *= eRel;
            if (v.cycStage == 0) { v.cyc += cRise; if (v.cyc >= 1.0f) { v.cyc = 1.0f; v.cycStage = 1; } }
            else if (v.cycStage == 1) { v.cyc -= cFall; if (v.cyc <= 0.0f) { v.cyc = 0.0f; v.cycStage = s.cycLoop ? 0 : 2; } }
        }
        // ANALOG DRIFT: every unison copy wanders slowly around its tuning (a few cents), the cutoff breathes a little.
        // Perfectly still, perfectly in tune oscillators are what makes a synth sound "digital".
        if (--v.driftIn <= 0)
        {
            v.driftIn = 4500 + rng.nextInt (6000);   // a new goal every ~1.5-3.5 s (slow, like a warming-up circuit)
            for (auto& d : v.driftTo) d = rng.nextFloat() * 2.0f - 1.0f;
        }
        for (size_t k = 0; k < v.drift.size(); ++k) v.drift[k] += (v.driftTo[k] - v.drift[k]) * 0.0006f;
        v.cutDrift += ((v.driftTo[0] * 0.5f + v.rnd * 0.5f) - v.cutDrift) * 0.002f;
        const float cycShaped = s.cycShape < 0.5f ? std::pow (v.cyc, 1.0f + (0.5f - s.cycShape) * 6.0f) : 1.0f - std::pow (1.0f - v.cyc, 1.0f + (s.cycShape - 0.5f) * 6.0f);
        const float cycBackup = v.cyc; v.cyc = cycShaped;
        for (auto& d : v.mods) d = 0.0f;
        for (auto& sl : s.slots) if (sl.src > 0 && sl.dst > 0 && std::abs (sl.amt) > 0.001f) v.mods[sl.dst] += sl.amt * modSource (sl.src, v);
        // the sequencer's MOD LANES, straight to their targets (no matrix needed)
        if (s.arpMode == ArpSeq)
        {
            if (s.lane1Dst > 0 && s.lane1Dst < numDests) v.mods[s.lane1Dst] += seqMod * s.lane1Amt;
            if (s.lane2Dst > 0 && s.lane2Dst < numDests) v.mods[s.lane2Dst] += seqMod2 * s.lane2Amt;
        }
        // MPE SLIDE (CC 74, moving your finger up / down the key) opens the filter and turns the timbre
        if (s.mpe) { const float sl = chSlide[(size_t) v.channel]; v.mods[DstCutoff] += sl * 0.45f; v.mods[DstATimbre] += sl * 0.3f; }
        if (s.motion > 0.001f)
        {
            // the MOTION macro: LFO 1 breathes the filter, LFO 2 turns the timbre and sways the voice left / right
            v.mods[DstCutoff] += lfo1 * s.motion * 0.3f;
            v.mods[DstATimbre] += lfo2 * s.motion * 0.35f;
            v.mods[DstBTimbre] += lfo2 * s.motion * 0.25f;
            v.mods[DstPan] += lfo2 * s.motion * 0.35f * v.rnd;
        }
        v.cyc = cycBackup;

        const float* md = v.mods;
        if (! v.modsInit) { std::copy (std::begin (v.mods), std::end (v.mods), std::begin (v.modsPrev)); v.modsInit = true; }
        const float* m0 = v.modsPrev;
        // every modulated value at the START of this chunk (m0) and at its END (md): the samples in between glide from one to the other.
        // (Jumping once every 16 samples = 3000 small steps a second = a thin whistle you can hear, especially from a fast LFO.)
        struct Vals { float aWave, aTim, aSh, bTim, bSh, detune, noiseLv, pitchSemis, ampMod, panMod; };
        auto vals = [&] (const float* mm)
        {
            return Vals { jlimit (0.0f, 1.0f, s.a.wave + mm[DstAWave]), jlimit (0.0f, 1.0f, s.a.timbre + mm[DstATimbre]), jlimit (0.0f, 1.0f, s.a.shape + mm[DstAShape]),
                          jlimit (0.0f, 1.0f, s.b.timbre + mm[DstBTimbre]), jlimit (0.0f, 1.0f, s.b.shape + mm[DstBShape]),
                          jlimit (0.0f, 1.0f, s.detune + mm[DstDetune]), jlimit (0.0f, 1.0f, s.noise + mm[DstNoise]),
                          mm[DstPitch] * 12.0f + bend * (float) s.bendRange + (s.mpe ? chBend[(size_t) v.channel] * 48.0f : 0.0f),   // MPE bends +-48 semitones
                          jmax (0.0f, 1.0f + mm[DstAmp]), mm[DstPan] };
        };
        const Vals v0 = vals (m0), v1 = vals (md);
        const float keyOct = s.keyTrack * (float) (v.note - 60) / 12.0f;
        float fc = 20.0f * std::pow (2.0f, s.cutoff * 10.0f + s.envAmt * v.modEnv * 7.0f + md[DstCutoff] * 5.0f + keyOct);
        fc = jlimit (20.0f, (float) sr * 0.45f, fc);
        // at most 18 kHz: right up near the top a resonant ladder starts to sing at ~19 kHz by itself (you barely hear it,
        // but it eats headroom and makes the sound glassy) - so the top stays below that and the resonance fades out up there
        fc = jlimit (20.0f, jmin (18000.0f, (float) sr * 0.375f), fc * std::pow (2.0f, v.cutDrift * 0.06f));
        const float reso = jlimit (0.0f, 1.0f, s.reso + md[DstReso]) * (1.0f - 0.85f * jlimit (0.0f, 1.0f, (fc - 9000.0f) / 9000.0f));
        // FILTER 2 follows the same envelope, key tracking and modulation as filter 1, from its own cutoff
        const float fc2 = jlimit (20.0f, jmin (18000.0f, (float) sr * 0.375f), 20.0f * std::pow (2.0f, s.f2Cutoff * 10.0f + s.envAmt * v.modEnv * 7.0f + md[DstCutoff] * 5.0f + keyOct));
        const float g2Target = std::tan (MathConstants<float>::pi * fc2 / (float) sr);
        if (v.g2Now < 0.0f) v.g2Now = g2Target;
        const float g2Step = (g2Target - v.g2Now) / (float) m;
        const int combLen = jlimit (2, 2047, roundToInt ((float) sr / fc2));
        const float gTarget = std::tan (MathConstants<float>::pi * fc / (float) sr);
        if (v.gNow < 0.0f) v.gNow = gTarget;
        const float gStep = (gTarget - v.gNow) / (float) m;
        const float velGain = 1.0f - s.velAmt + s.velAmt * v.vel;
        const float drive = 1.0f + s.drive * 6.0f;

        for (int k = 0; k < m; ++k)
        {
            const int i = start + k;
            const float fr = (float) (k + 1) / (float) m;
            auto lerp = [fr] (float a, float b) { return a + (b - a) * fr; };
            const float aWave = lerp (v0.aWave, v1.aWave), aTim = lerp (v0.aTim, v1.aTim), aSh = lerp (v0.aSh, v1.aSh);
            const float bTim = lerp (v0.bTim, v1.bTim), bSh = lerp (v0.bSh, v1.bSh), detune = lerp (v0.detune, v1.detune), noiseLv = lerp (v0.noiseLv, v1.noiseLv);
            const double pitchMul = std::exp2 ((double) lerp (v0.pitchSemis, v1.pitchSemis) / 12.0);
            const float ampMod = lerp (v0.ampMod, v1.ampMod), panMod = lerp (v0.panMod, v1.panMod);
            // the amp envelope, every sample (fast attacks must be smooth)
            if (v.ampStage == 4) { v.ampEnv *= dipC; if (v.ampEnv < 0.02f) v.ampStage = 0; }
            else if (v.ampStage == 0) { v.ampEnv += aAtt; if (v.ampEnv >= 1.0f) { v.ampEnv = 1.0f; v.ampStage = 1; } }
            else if (v.ampStage == 1) v.ampEnv = s.aS + (v.ampEnv - s.aS) * aDec;
            else v.ampEnv *= aRel;
            if (v.ampStage == 3 && v.ampEnv < 0.0001f) { v.active = false; return; }
            if (glideC > 0.0f) v.hz = v.targetHz + (v.hz - v.targetHz) * glideC; else v.hz = v.targetHz;

            float l = 0.0f, r = 0.0f;
            for (int which = 0; which < 2; ++which)
            {
                const auto& os = which == 0 ? s.a : s.b;
                if (os.level < 0.001f) continue;
                auto& o = which == 0 ? v.a : v.b;
                const double base = v.hz * pitchMul * std::pow (2.0, os.oct + (os.semi + os.fine) / 12.0);
                const bool single = os.type == String || os.type == NoiseOsc;
                const int un = single ? 1 : (os.type == Harmonic ? jmin (uni, 3) : os.type == SuperSaw ? jmin (uni, 3) : uni);
                const float w = which == 0 ? aWave : os.wave, t = which == 0 ? aTim : bTim, sh = which == 0 ? aSh : bSh;
                for (int u = 0; u < un; ++u)
                {
                    // UNISON: each copy a little out of tune and somewhere else left / right
                    const float pos = un == 1 ? 0.0f : (float) u / (float) (un - 1) * 2.0f - 1.0f;
                    // the spread curve: the outer copies go further out (like the classic supersaw), up to +-0.8 semitone,
                    // plus each copy's own drift (about +-4 cents, more when DETUNE is up)
                    const float curve = pos * (0.35f + 0.65f * std::abs (pos));
                    const float cents = curve * detune * detune * 80.0f + (useAnalog ? 1.0f : 0.0f) * v.drift[(size_t) (which * maxUnison + u)] * (un > 1 ? 0.6f + detune * 1.2f : 0.35f);   // about 1 cent - you feel it, you don't hear it as out of tune
                    const double hz = base * std::pow (2.0, cents / 1200.0);
                    const float smp = oscSample (o, os, u, hz / sr, w, t, sh, hz) * os.level / std::sqrt ((float) un);
                    const float p = 0.5f + pos * s.spread * 0.5f;
                    l += smp * std::sqrt (1.0f - p); r += smp * std::sqrt (p);
                }
            }
            // the sub (an octave down) and noise
            if (s.sub > 0.001f)
            {
                const double sdt = v.hz * pitchMul * 0.5 / sr;
                const float sb = (sqrB (v.subPh, sdt, 0.5) * 0.45f + fastSin (v.subPh) * 0.55f) * s.sub * 0.8f;   // half square, half sine: round and big
                adv (v.subPh, sdt);
                l += sb * 0.707f; r += sb * 0.707f;
            }
            if (noiseLv > 0.001f) { const float nz = (rng.nextFloat() * 2.0f - 1.0f) * noiseLv * 0.5f; l += nz; r += nz; }

            // the filter (its coefficient slides to the new value over these 16 samples - no steps you could hear)
            v.gNow += gStep;
            const float g = v.gNow, G = g / (1.0f + g);
            auto filt = [&] (float x, float* st, float& s1, float& s2)
            {
                // a slightly lopsided saturation (like a transistor): it adds even harmonics = warmth
                x = useAnalog ? (std::tanh (x * drive + 0.15f) - 0.1489f) / std::sqrt (drive) : std::tanh (x * drive) / std::sqrt (drive);
                if (s.filterType == 0)
                {
                    // the ladder: 4 one-poles in a row, the output fed back for the resonance (the Moog sound)
                    const float u = x - reso * 3.9f * std::tanh (st[3]);
                    float y = u;
                    for (int st4 = 0; st4 < 4; ++st4)
                    {
                        // each stage saturates a little, like the transistors in a real ladder: loud notes get rounder, not harsher
                        const float in = st4 == 0 || ! useAnalog ? y : std::tanh (y * 0.8f) * 1.25f;
                        const float vv = (in - st[st4]) * G; y = vv + st[st4]; st[st4] = y + vv;
                    }
                    return y * (1.0f + reso * 0.8f);
                }
                const float kk = 2.0f - 1.95f * reso;
                const float a1 = 1.0f / (1.0f + g * (g + kk));
                const float v1 = a1 * (s1 + g * (x - s2));
                const float v2 = s2 + g * v1;
                s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
                switch (s.filterType)
                {
                    case 2: return v1 * kk;
                    case 3: return x - kk * v1 - v2;
                    case 4: return x - kk * v1;
                    default: return v2;
                }
            };
            if (s.f2Type == 0)
            {
                l = filt (l, v.s, v.svf1, v.svf2);
                r = filt (r, v.sR, v.svfR1, v.svfR2);
            }
            else
            {
                // FILTER 2: a state-variable filter (or a comb: a tiny delay tuned to the cutoff = metallic, flanged tones)
                v.g2Now += g2Step;
                const float g2 = v.g2Now, k2 = 2.0f - 1.95f * s.f2Reso, a2 = 1.0f / (1.0f + g2 * (g2 + k2));
                auto filt2 = [&] (float x, float& s1, float& s2, std::array<float, 2048>& cb)
                {
                    if (s.f2Type == 5)
                    {
                        const float y = x + cb[(size_t) ((v.combW - combLen + 2048) & 2047)] * (0.5f + 0.45f * s.f2Reso);
                        cb[(size_t) v.combW] = y;
                        return y * (0.6f - 0.25f * s.f2Reso);
                    }
                    const float v1 = a2 * (s1 + g2 * (x - s2)), v2 = s2 + g2 * v1;
                    s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
                    switch (s.f2Type) { case 2: return v1 * k2 * 1.4f; case 3: return x - k2 * v1 - v2; case 4: return x - k2 * v1; default: return v2; }
                };
                if (s.f2Route == 0)   // serial: filter 1, then filter 2
                {
                    l = filt2 (filt (l, v.s, v.svf1, v.svf2), v.f2a, v.f2b, v.combL);
                    r = filt2 (filt (r, v.sR, v.svfR1, v.svfR2), v.f2aR, v.f2bR, v.combR);
                }
                else                  // parallel: both hear the oscillators, their outputs mix (two characters at once)
                {
                    const float l1 = filt (l, v.s, v.svf1, v.svf2), r1 = filt (r, v.sR, v.svfR1, v.svfR2);
                    l = (l1 + filt2 (l, v.f2a, v.f2b, v.combL)) * 0.6f;
                    r = (r1 + filt2 (r, v.f2aR, v.f2bR, v.combR)) * 0.6f;
                }
                v.combW = (v.combW + 1) & 2047;
            }
            const float gain = v.ampEnv * velGain * ampMod * 0.3f * polyGain;
            const float p = jlimit (0.0f, 1.0f, 0.5f + panMod * 0.5f);
            L[i] += l * gain * std::sqrt (2.0f * (1.0f - p));
            R[i] += r * gain * std::sqrt (2.0f * p);
        }
        std::copy (std::begin (v.mods), std::end (v.mods), std::begin (v.modsPrev));
    }
}

//==============================================================================
namespace
{
const std::array<std::array<int, 4>, 10> chordIv { { { 0, -99, -99, -99 }, { 0, 12, -99, -99 }, { 0, 7, -99, -99 }, { 0, 4, 7, -99 }, { 0, 3, 7, -99 },
                                                      { 0, 5, 7, -99 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 }, { 0, 4, 7, 14 }, { 0, 7, 12, -99 } } };
}

void Engine::dice (Random& r)
{
    static const int scale[] = { -12, -9, -7, -5, -2, 0, 0, 0, 3, 5, 7, 10, 12 };
    for (auto& st : steps)
    {
        st.note = scale[r.nextInt (13)];
        st.on = r.nextFloat() < 0.78f;
        st.accent = r.nextFloat() < 0.25f;
        st.mod = r.nextFloat() * 2.0f - 1.0f;
        st.mod2 = r.nextFloat() * 2.0f - 1.0f;
    }
    steps[0].on = true; steps[0].note = 0;      // the first step: the root, always - so it still sounds like YOUR key
}

void Engine::key (int note, float vel, bool on, const Settings& s)
{
    // one key = a chord: every note of it is played (or released) as if you pressed them all
    const int c = on ? jlimit (0, 9, s.chord) : chordOf[(size_t) note];
    if (on) { chordOf[(size_t) note] = (int8_t) c; scaleOf[(size_t) note] = (int8_t) s.scale; rootOf[(size_t) note] = (int8_t) s.scaleRoot; }
    // SCALE LOCK: the key (and every chord note) snaps to the scale - remembered per key, so its note-off finds the same notes
    const int sc = scaleOf[(size_t) note], root = rootOf[(size_t) note];
    for (int iv : chordIv[(size_t) c])
    {
        if (iv == -99) continue;
        const int nn = snapToScale (note + iv, sc, root);
        if (nn < 0 || nn > 127) continue;
        if (s.arpMode != ArpOff)
        {
            if (on)
            {
                if (latched && held.size() > 0 && stack.empty()) held.clear();
                latched = false;
                if (held.size() < held.capacity() && std::find (held.begin(), held.end(), nn) == held.end()) held.push_back (nn);
                if (stack.size() < stack.capacity()) stack.push_back (nn);
                if (held.size() == 1 && ! s.playing) { beats = 0.0; stepIdx = 0; nextStep = 0.0; arpIndex = 0; }
            }
            else
            {
                stack.erase (std::remove (stack.begin(), stack.end(), nn), stack.end());
                if (s.latch && stack.empty()) latched = true;
                else held.erase (std::remove (held.begin(), held.end(), nn), held.end());
            }
        }
        else if (on) noteOn (nn, vel * (iv == 0 ? 1.0f : 0.85f), s);
        else noteOff (nn, s);
    }
}

void Engine::arpStep (const Settings& s, int, int stepSamples)
{
    const int gate = jmax (64, (int) (stepSamples * jlimit (0.05f, 1.0f, s.arpGate)));
    // SPICE (like the MicroFreak's): every note gets a slightly different length and loudness, sometimes it rests,
    // sometimes it jumps an octave - the pattern stays, but it plays like a person, not a machine
    const float sp = jlimit (0.0f, 1.0f, s.spice);
    auto spiceVel = [&] (float v) { return jlimit (0.15f, 1.0f, v * (1.0f - sp * 0.45f * rng.nextFloat())); };
    auto spiceGate = [&] (int g) { return jmax (64, (int) ((float) g * (1.0f + sp * (rng.nextFloat() * 1.4f - 0.6f)))); };
    if (sp > 0.0f && rng.nextFloat() < sp * 0.18f) { if (arpNote >= 0) { noteOff (arpNote, s); arpNote = -1; } return; }   // a rest
    const int jump = sp > 0.0f && rng.nextFloat() < sp * 0.15f ? 12 : 0;
    if (s.arpMode == ArpSeq)
    {
        const int len = jlimit (1, numSteps, seqLength.load());
        const int k = (int) (stepIdx % len);
        seqPos = k;
        auto& st = steps[(size_t) k];
        seqMod = st.mod.load(); seqMod2 = st.mod2.load();
        if (held.empty() || ! st.on.load()) return;
        const int base = held.back();
        if (arpNote >= 0) noteOff (arpNote, s);
        arpNote = jlimit (0, 127, snapToScale (base + st.note.load() + jump, s.scale, s.scaleRoot));
        noteOn (arpNote, spiceVel (st.accent.load() ? 1.0f : 0.65f), s);
        arpOffIn = spiceGate (gate);
        return;
    }
    if (held.empty()) return;
    std::array<int, 128> sorted {};       // (a fixed array: no memory is allocated while playing)
    const int n = jmin (128, (int) held.size());
    for (int i = 0; i < n; ++i) sorted[(size_t) i] = held[(size_t) i];
    if (s.arpMode != ArpPlayed) std::sort (sorted.begin(), sorted.begin() + n);
    const int total = n * jlimit (1, 4, s.arpOct);
    int idx = 0;
    switch (s.arpMode)
    {
        case ArpDown: idx = total - 1 - (arpIndex % total); break;
        case ArpUpDown: { const int per = jmax (1, 2 * total - 2); const int p = arpIndex % per; idx = p < total ? p : per - p; break; }
        case ArpRandom: idx = rng.nextInt (total); break;
        default: idx = arpIndex % total; break;
    }
    ++arpIndex;
    if (arpNote >= 0) noteOff (arpNote, s);
    arpNote = jlimit (0, 127, sorted[(size_t) (idx % n)] + 12 * (idx / n) + jump);
    noteOn (arpNote, spiceVel (0.85f), s);
    arpOffIn = spiceGate (gate);
}

void Engine::process (AudioBuffer<float>& buffer, const MidiBuffer& midi, const Settings& s)
{
    const int n = buffer.getNumSamples();
    buffer.clear();
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : buffer.getWritePointer (0);
    if ((int) tmpL.size() < n) return;
    const bool arp = s.arpMode != ArpOff;
    static const double rates[] = { 1.0, 0.5, 0.25, 0.125, 1.0 / 3.0, 1.0 / 6.0 };
    const double stepBeats = rates[jlimit (0, 5, s.arpRate)];
    const double inc = s.bpm / 60.0 / sr;
    const int stepSamples = jmax (1, (int) (stepBeats / inc));
    outS.setTargetValue (Decibels::decibelsToGain (s.outDb));
    if (! s.latch && latched) { latched = false; if (arpNote >= 0) { noteOff (arpNote, s); arpNote = -1; } held.clear(); }

    // the LFOs (once per block is plenty for the screen; per sample below for the sound)
    auto lfoVal = [this] (int shape, double ph, float& hold, float& wander)
    {
        switch (shape)
        {
            case 1: return 1.0f - 4.0f * std::abs ((float) ph - 0.5f);
            case 2: return 1.0f - 2.0f * (float) ph;
            case 3: return ph < 0.5 ? 1.0f : -1.0f;
            case 4: return hold;
            case 5: return wander;
            default: return (float) std::sin (twoPi * ph);
        }
    };

    auto it = midi.cbegin();
    int pos = 0;
    while (pos < n)
    {
        // events at this point
        for (; it != midi.cend() && (*it).samplePosition <= pos; ++it)
        {
            const auto m = (*it).getMessage();
            // MPE: channel 1 is the whole instrument, channels 2-16 each carry ONE note with its own bend / pressure / slide
            const int ch = jlimit (1, 16, m.getChannel());
            const bool perNote = s.mpe && ch > 1;
            curChannel = s.mpe ? ch : 1;
            if (m.isNoteOn()) { if (perNote) { chBend[(size_t) ch] = 0.0f; } key (m.getNoteNumber(), m.getFloatVelocity(), true, s); }
            else if (m.isNoteOff()) key (m.getNoteNumber(), 0.0f, false, s);
            else if (perNote && m.isPitchWheel()) chBend[(size_t) ch] = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
            else if (perNote && m.isChannelPressure()) chPress[(size_t) ch] = (float) m.getChannelPressureValue() / 127.0f;
            else if (perNote && m.isController() && m.getControllerNumber() == 74) chSlide[(size_t) ch] = (float) m.getControllerValue() / 127.0f;
            else if (m.isPitchWheel()) bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
            else if (m.isController() && m.getControllerNumber() == 1) wheel = (float) m.getControllerValue() / 127.0f;
            else if (m.isChannelPressure()) pressure = (float) m.getChannelPressureValue() / 127.0f;
            else if (m.isAftertouch()) pressure = (float) m.getAfterTouchValue() / 127.0f;
            else if (m.isAllNotesOff() || m.isAllSoundOff()) { for (auto& v : voices) { v.released = true; v.ampStage = 3; } held.clear(); stack.clear(); arpNote = -1; }
        }
        const int nextEvent = it != midi.cend() ? (*it).samplePosition : n;
        int chunk = jmin (16, n - pos, jmax (1, nextEvent - pos));

        // the arp / sequencer clock
        if (arp)
        {
            for (int k = 0; k < chunk; ++k)
            {
                if (s.playing) beats = s.ppq + (pos + k) * inc; else beats += inc;
                auto stepTime = [&] (long long q) { return (double) q * stepBeats + ((q & 1) ? s.swing * stepBeats * 0.5 : 0.0); };
                if (s.playing && std::abs (beats - nextStep) > stepBeats * 2.0) { stepIdx = (long long) std::ceil (beats / stepBeats - 1e-6); nextStep = stepTime (stepIdx); }
                if (beats + 1e-9 >= nextStep)
                {
                    arpStep (s, pos + k, stepSamples);
                    ++stepIdx; nextStep = stepTime (stepIdx);
                    if (nextStep < beats) { stepIdx = (long long) std::ceil (beats / stepBeats); nextStep = stepTime (stepIdx); }
                }
                if (arpNote >= 0 && arpOffIn > 0 && --arpOffIn == 0) { noteOff (arpNote, s); arpNote = -1; }
            }
            if (held.empty() && arpNote >= 0) { noteOff (arpNote, s); arpNote = -1; }
        }

        // the LFOs for this chunk (LFO1 RATE can be modulated by the global sources)
        float rateMod = 0.0f;
        for (auto& sl : s.slots) if (sl.dst == DstLfoRate && (sl.src == SrcLfo2 || sl.src == SrcWheel || sl.src == SrcPressure || sl.src == SrcSeq))
            rateMod += sl.amt * (sl.src == SrcLfo2 ? lfo2 : sl.src == SrcWheel ? wheel : sl.src == SrcSeq ? seqMod : jmax (pressure, touch.load()));
        auto step = [&] (double& ph, float rate, float& hold, float& wander)
        {
            ph += (double) rate * (double) chunk / sr;
            if (ph >= 1.0) { ph -= std::floor (ph); hold = rng.nextFloat() * 2.0f - 1.0f; }
            wander += (hold - wander) * jmin (1.0f, rate * (float) chunk / (float) sr * 4.0f);
        };
        step (lfo1Ph, s.lfo1Rate * std::pow (2.0f, rateMod * 3.0f), lfo1Hold, wander1);
        step (lfo2Ph, s.lfo2Rate, lfo2Hold, wander2);
        lfo1 = lfoVal (s.lfo1Shape, lfo1Ph, lfo1Hold, wander1);
        lfo2 = lfoVal (s.lfo2Shape, lfo2Ph, lfo2Hold, wander2);

        // POLY GAIN: every voice a little quieter when many sound together (1 note: 100 %, 3 notes: 74 %, 6 notes: 55 %),
        // glided over ~30 ms - a big chord stays full, but it does not pile up into the ceiling and crackle
        {
            int sounding = 0;   // a new note counts at once (before its attack), a released one while it is still loud
            for (auto& v : voices) sounding += v.active && (! v.released || v.ampEnv > 0.05f) ? 1 : 0;
            const float target = 1.0f / std::sqrt (1.0f + 0.4f * (float) jmax (0, sounding - 1));
            polyGain += (target - polyGain) * (target < polyGain ? 0.3f : 0.01f);
            if (! useAnalog) polyGain = 1.0f;   // down within ~1 ms (a new note), back up slowly
        }
        for (auto& v : voices) if (v.active) renderVoice (v, L + pos, R + pos, chunk, s);
        pos += chunk;
    }

    // FX: drive, chorus, delay, reverb, width
    const float dl = s.bpm > 0 ? (float) (60.0 / s.bpm) : 0.5f;
    static const float dmul[] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
    const int dSamp = jlimit (1, (int) dlL.size() - 2, (int) (dl * dmul[jlimit (0, 5, s.delayTime)] * (float) sr));
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float l = L[i], r = R[i];
        if (s.fxDrive > 0.001f) { const float k = 1.0f + s.fxDrive * 6.0f; l = std::tanh (l * k) / std::sqrt (k); r = std::tanh (r * k) / std::sqrt (k); }
        if (s.crush > 0.001f)
        {
            // CRUSH: fewer samples (a sample is held for a while) and fewer steps of loudness = the sound of old samplers and game consoles
            const float holdN = 1.0f + s.crush * s.crush * 24.0f, steps = std::pow (2.0f, 12.0f - s.crush * 9.0f);
            if ((crCount += 1.0f) >= holdN) { crCount -= holdN; crL = std::round (l * steps) / steps; crR = std::round (r * steps) / steps; }
            const float w = jmin (1.0f, s.crush * 1.6f);
            l = l * (1.0f - w) + crL * w; r = r * (1.0f - w) + crR * w;
        }
        if (s.phaser > 0.001f)
        {
            // PHASER: 4 all-pass filters that sweep up and down; where the shifted copy meets the dry one, notches move through the sound
            phPh += 0.25 / sr; if (phPh > 1.0) phPh -= 1.0;
            auto sweep = [] (double ph) { const float x = 0.5f + 0.5f * (float) std::sin (twoPi * ph); return 0.25f + 0.7f * x * x; };
            auto run = [] (std::array<float, 8>& st, float in, float a)
            {
                float x = in;
                for (int k = 0; k < 4; ++k) { const float y = -a * x + st[(size_t) k]; st[(size_t) k] = x + a * y; x = y; }
                return x;
            };
            const float aL = sweep (phPh), aR = sweep (phPh + 0.25);
            const float yl = run (apL, l + phFbL * 0.55f, aL), yr = run (apR, r + phFbR * 0.55f, aR);
            phFbL = yl; phFbR = yr;
            const float w = s.phaser * 0.5f;
            l = l * (1.0f - w) + yl * w; r = r * (1.0f - w) + yr * w;
        }
        if (s.chorus > 0.001f)
        {
            // ENSEMBLE (like the chorus in a Juno or a string machine): 3 delayed copies per side, each swaying
            // a third of a cycle apart, plus a fast shimmer - many slightly different copies = full, not louder
            chPh += 0.6 / sr; if (chPh > 1.0) chPh -= 1.0;
            chPh2 += 5.5 / sr; if (chPh2 > 1.0) chPh2 -= 1.0;
            chL[(size_t) chW] = l; chR[(size_t) chW] = r;
            auto rd = [&] (const std::vector<float>& b, double ms)
            {
                double rp = chW - ms * 0.001 * sr; while (rp < 0) rp += 4096;
                const int i0 = (int) rp; const float f = (float) (rp - i0);
                return b[(size_t) i0] + f * (b[(size_t) ((i0 + 1) % 4096)] - b[(size_t) i0]);
            };
            float wl = 0.0f, wr = 0.0f;
            for (int t = 0; t < 3; ++t)
            {
                const double off = t / 3.0;
                const double slow = std::sin (twoPi * (chPh + off)), fast = std::sin (twoPi * (chPh2 + off)) * 0.12;
                wl += rd (chL, 11.0 + 4.0 * (slow + fast));
                wr += rd (chL, 13.0 + 4.0 * (-slow + fast));   // the right side: the LEFT input, swaying the other way = wide even for a mono sound   // the right side sways the other way
            }
            chW = (chW + 1) % 4096;
            // equal power: as the wet copies come in, the dry goes down - the level stays, the sound gets wider
            const float wet = s.chorus * 0.7f, dry = std::sqrt (1.0f - wet * wet * 0.6f);
            l = l * dry + wl / 3.0f * wet * 1.25f;
            r = r * dry + wr / 3.0f * wet * 1.25f;
        }
        if (s.delay > 0.001f)
        {
            const int N = (int) dlL.size();
            // TAPE: the read head wobbles (slow WOW + fast FLUTTER, like a worn tape machine), every repeat gets darker and saturates
            wowPh += 0.7 / sr; if (wowPh > 1.0) wowPh -= 1.0;
            flutPh += 9.0 / sr; if (flutPh > 1.0) flutPh -= 1.0;
            const double wobble = s.tape * (sr * 0.0025 * std::sin (twoPi * wowPh) + sr * 0.0003 * std::sin (twoPi * flutPh));
            double rpos = (double) dlW - (double) dSamp - wobble; while (rpos < 0) rpos += N;
            const int i0 = (int) rpos; const float fr = (float) (rpos - i0); const int i1 = (i0 + 1) % N;
            const float a = dlL[(size_t) i0] + (dlL[(size_t) i1] - dlL[(size_t) i0]) * fr, b = dlR[(size_t) i0] + (dlR[(size_t) i1] - dlR[(size_t) i0]) * fr;
            const float tone = 0.4f - 0.28f * s.tape;
            dlLp += tone * (b - dlLp); dlLp2 += tone * (a - dlLp2);
            const float fb = 0.25f + 0.45f * s.delay + 0.1f * s.tape;
            auto sat = [&] (float x) { return s.tape > 0.001f ? std::tanh (x * (1.0f + 2.0f * s.tape)) / (1.0f + s.tape) : x; };
            dlL[(size_t) dlW] = (l + r) * 0.5f + sat (dlLp * fb);
            dlR[(size_t) dlW] = sat (dlLp2 * fb);
            dlW = (dlW + 1) % N;
            l += a * s.delay * 0.55f; r += b * s.delay * 0.55f;
        }
        L[i] = l; R[i] = r;
    }
    if ((s.reverb > 0.001f || s.shimmer > 0.001f) && buffer.getNumChannels() > 1 && n <= (int) wetL.size())
    {
        // SHIMMER: the reverb's own tail goes through an octave-up pitch shifter and back into the reverb -
        // every pass climbs an octave, so the tail rises like a choir of angels (Eno / Lanois)
        if (s.shimmer > 0.001f)
        {
            const int W = 4096, N = (int) shL.size();
            for (int i = 0; i < n; ++i)
            {
                shL[(size_t) shW] = wetL[(size_t) i]; shR[(size_t) shW] = wetR[(size_t) i];
                shPh += 1.0 / W; if (shPh >= 1.0) shPh -= 1.0;       // two read heads, each sweeping its delay from W to 0 = twice the speed = an octave up
                float ol = 0, orr = 0;
                for (int h = 0; h < 2; ++h)
                {
                    double ph = shPh + 0.5 * h; if (ph >= 1.0) ph -= 1.0;
                    const double d = (1.0 - ph) * W;
                    double rp = shW - d; while (rp < 0) rp += N;
                    const int i0 = (int) rp; const float fr = (float) (rp - i0); const int i1 = (i0 + 1) % N;
                    const float win = (float) std::sin (MathConstants<double>::pi * ph);   // fade each head in and out (no clicks when it jumps)
                    ol += (shL[(size_t) i0] + (shL[(size_t) i1] - shL[(size_t) i0]) * fr) * win;
                    orr += (shR[(size_t) i0] + (shR[(size_t) i1] - shR[(size_t) i0]) * fr) * win;
                }
                shW = (shW + 1) % N;
                // the loop must lose a little every pass, or it grows forever: a gentle gain and a soft ceiling
                const float g = s.shimmer * 0.16f;
                L[i] += std::tanh (ol * g * 2.0f) * 0.5f; R[i] += std::tanh (orr * g * 2.0f) * 0.5f;
            }
        }
        for (int i = 0; i < n; ++i) { wetL[(size_t) i] = L[i]; wetR[(size_t) i] = R[i]; }
        const float amount = jmax (s.reverb, s.shimmer * 0.8f);
        Reverb::Parameters rp; rp.roomSize = 0.6f + 0.38f * amount - 0.12f * s.shimmer; rp.damping = 0.7f - 0.3f * s.shimmer; rp.wetLevel = amount * 0.4f; rp.dryLevel = 1.0f; rp.width = 1.0f;
        verb.setParameters (rp);
        verb.processStereo (L, R, n);
        for (int i = 0; i < n; ++i) { wetL[(size_t) i] = L[i] - wetL[(size_t) i]; wetR[(size_t) i] = R[i] - wetR[(size_t) i]; }
    }
    // EQ: a low shelf (150 Hz) and a high shelf (4 kHz), +-12 dB
    if (std::abs (s.eqLow) > 0.05f || std::abs (s.eqHigh) > 0.05f)
    {
        const float aLo = 1.0f - std::exp (-twoPi * 150.0f / (float) sr), aHi = 1.0f - std::exp (-twoPi * 4000.0f / (float) sr);
        const float gLo = Decibels::decibelsToGain (s.eqLow) - 1.0f, gHi = Decibels::decibelsToGain (s.eqHigh) - 1.0f;
        for (int i = 0; i < n; ++i)
        {
            eqLoL += aLo * (L[i] - eqLoL); eqLoR += aLo * (R[i] - eqLoR);
            eqHiL += aHi * (L[i] - eqHiL); eqHiR += aHi * (R[i] - eqHiR);
            L[i] += eqLoL * gLo + (L[i] - eqHiL) * gHi;
            R[i] += eqLoR * gLo + (R[i] - eqHiR) * gHi;
        }
    }
    // COMP: a bus compressor - glues the sound together, louder quiet parts, tamer peaks (with make-up gain, so it is not just quieter)
    if (s.comp > 0.001f)
    {
        const float thr = Decibels::decibelsToGain (-6.0f - 20.0f * s.comp), ratio = 2.0f + 4.0f * s.comp;
        const float att = std::exp (-1.0f / (0.005f * (float) sr)), rel = std::exp (-1.0f / (0.12f * (float) sr));
        const float makeup = Decibels::decibelsToGain (s.comp * 8.0f);
        for (int i = 0; i < n; ++i)
        {
            const float x = jmax (std::abs (L[i]), std::abs (R[i]));
            compEnv = x > compEnv ? att * compEnv + (1.0f - att) * x : rel * compEnv + (1.0f - rel) * x;
            const float target = compEnv > thr ? std::pow (compEnv / thr, 1.0f / ratio - 1.0f) : 1.0f;
            compGain += (target - compGain) * 0.01f;
            L[i] *= compGain * makeup; R[i] *= compGain * makeup;
        }
    }
    int sp = scopePos.load();
    for (int i = 0; i < n; ++i)
    {
        const float g = outS.getNextValue();
        // a DC blocker: takes away the offset the lopsided saturation leaves (you would not hear it, but it eats headroom)
        { const float x = L[i]; dcYL = x - dcXL + 0.9995f * dcYL; dcXL = x; L[i] = dcYL; }
        { const float x = R[i]; dcYR = x - dcXR + 0.9995f * dcYR; dcXR = x; R[i] = dcYR; }
        const float mid = 0.5f * (L[i] + R[i]), side = 0.5f * (L[i] - R[i]) * (1.0f + s.width);
        // a SOFT CEILING: up to 0.8 nothing happens (the sound keeps its punch); above it the peaks are rounded off smoothly towards 1.0
        // (like tape), instead of being chopped flat by the safety limiter (that chop is the "crackle")
        auto soft = [this] (float x) { if (! useAnalog) return x; const float a = std::abs (x); return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x); };
        L[i] = soft ((mid + side) * g);
        if (buffer.getNumChannels() > 1) R[i] = soft ((mid - side) * g);
        peak = jmax (peak, std::abs (L[i]), std::abs (R[i]));
        scope[(size_t) (sp & 511)] = L[i];
        ++sp;
    }
    scopePos = sp & 0x3fffffff;
    level = peak;
    lfo1Now = lfo1; lfo2Now = lfo2;
    float c = 0.0f; for (auto& v : voices) if (v.active) { c = v.cyc; break; }
    cycNow = c;
    voicesActive = activeVoices();
}
} // namespace fat
