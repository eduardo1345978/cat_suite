#include "FxSynth.h"
#include <cmath>
#include <vector>

namespace fx
{
namespace
{
    constexpr float twoPi = 6.283185307f;

    // ---- one synth layer: oscillator -> filter -> envelope, everything sweeping over the sound's length ----
    struct Layer
    {
        enum Wave { Sine, Tri, Saw, Square, Noise, Pink, FM, Super };
        int wave = Sine;
        float f0 = 440, f1 = 440, curve = 1;          // pitch sweep (Hz), curve >1 = late, <1 = early
        int steps = 0; bool randomSteps = false;      // >0: pitch jumps in steps (arpeggios, beeps)
        std::vector<float> stepRatios;
        float fmRatio = 2, fm0 = 0, fm1 = 0;          // FM index sweep
        int filter = 0;                               // 0 off, 1 LP, 2 BP, 3 HP
        float cut0 = 20000, cut1 = 20000, reso = 0.1f, cutLfoRate = 0, cutLfoDepth = 0;
        float att = 0.01f, hold = 0.0f, attCurve = 1, decCurve = 1;   // fractions of the length
        float vibRate = 0, vibDepth = 0;              // semitones
        float trem = 0, tremRate = 6;
        float pan0 = 0, pan1 = 0;
        float gain = 1;
        float detune = 0.15f;                         // supersaw spread (semitones)
    };

    inline float svfStep (float x, float g, float k, float& s1, float& s2, int mode)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float v3 = x - s2;
        const float v1 = a1 * s1 + g * a1 * v3;
        const float v2 = s2 + g * v1;
        s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2;
        if (mode == 1) return v2;
        if (mode == 2) return v1 * k;
        return x - k * v1 - v2;
    }

    void renderLayer (const Layer& L, float* outL, float* outR, int n, double sr, juce::Random& rng)
    {
        double ph = rng.nextDouble(), fmPh = 0, superPh[6];
        for (auto& p : superPh) p = rng.nextDouble();
        float s1 = 0, s2 = 0, pinkB[3] {};
        const float k = 2.0f - 1.95f * juce::jlimit (0.0f, 0.97f, L.reso);
        const float dec = juce::jmax (0.001f, 1.0f - L.att - L.hold);
        float g = 0; int gCount = 0;
        for (int i = 0; i < n; ++i)
        {
            const float u = (float) i / (float) juce::jmax (1, n - 1);
            float pu = std::pow (u, L.curve);
            if (L.steps > 0) pu = std::floor (u * (float) L.steps) / (float) juce::jmax (1, L.steps - 1);
            float f;
            if (L.steps > 0 && ! L.stepRatios.empty())
                f = L.f0 * L.stepRatios[(size_t) juce::jmin ((int) L.stepRatios.size() - 1, (int) (u * (float) L.steps))];
            else
                f = L.f0 * std::pow (L.f1 / L.f0, juce::jlimit (0.0f, 1.0f, pu));
            if (L.vibDepth > 0) f *= std::pow (2.0f, L.vibDepth * std::sin (twoPi * L.vibRate * (float) i / (float) sr) / 12.0f);
            f = juce::jlimit (5.0f, (float) sr * 0.45f, f);
            const double dt = f / sr;

            float x = 0;
            switch (L.wave)
            {
                case Layer::Sine:   x = std::sin (twoPi * (float) ph); break;
                case Layer::Tri:    x = ph < 0.5 ? (float) (4 * ph - 1) : (float) (3 - 4 * ph); break;
                case Layer::Saw:    x = (float) (2 * ph - 1); break;
                case Layer::Square: x = ph < 0.5 ? 0.8f : -0.8f; break;
                case Layer::Noise:  x = rng.nextFloat() * 2 - 1; break;
                case Layer::Pink:
                {
                    const float w = rng.nextFloat() * 2 - 1;
                    pinkB[0] = 0.997f * pinkB[0] + 0.029591f * w; pinkB[1] = 0.985f * pinkB[1] + 0.032534f * w; pinkB[2] = 0.95f * pinkB[2] + 0.048056f * w;
                    x = (pinkB[0] + pinkB[1] + pinkB[2] + w * 0.05f) * 3.0f; break;
                }
                case Layer::FM:
                {
                    const float idx = L.fm0 + (L.fm1 - L.fm0) * u;
                    x = std::sin (twoPi * (float) ph + idx * std::sin (twoPi * (float) fmPh));
                    fmPh += dt * L.fmRatio; if (fmPh >= 1) fmPh -= std::floor (fmPh);
                    break;
                }
                case Layer::Super:
                    for (int v = 0; v < 6; ++v)
                    {
                        const double d = dt * std::pow (2.0, (v - 2.5) / 2.5 * L.detune / 12.0);
                        x += (float) (2 * superPh[v] - 1) / 2.4f;
                        superPh[v] += d; if (superPh[v] >= 1) superPh[v] -= 1;
                    }
                    break;
                default: break;
            }
            ph += dt; if (ph >= 1) ph -= std::floor (ph);

            if (L.filter > 0)
            {
                if (gCount-- <= 0)
                {
                    float c = L.cut0 * std::pow (L.cut1 / L.cut0, u);
                    if (L.cutLfoDepth > 0) c *= std::pow (2.0f, L.cutLfoDepth * std::sin (twoPi * L.cutLfoRate * (float) i / (float) sr));
                    g = std::tan (juce::MathConstants<float>::pi * juce::jlimit (20.0f, (float) sr * 0.45f, c) / (float) sr);
                    gCount = 16;
                }
                x = svfStep (x, g, k, s1, s2, L.filter);
            }

            float env;
            if (u < L.att) env = std::pow (u / juce::jmax (1e-6f, L.att), L.attCurve);
            else if (u < L.att + L.hold) env = 1.0f;
            else env = std::pow (juce::jmax (0.0f, 1.0f - (u - L.att - L.hold) / dec), L.decCurve);
            if (L.trem > 0) env *= 1.0f - L.trem * (0.5f + 0.5f * std::sin (twoPi * L.tremRate * (float) i / (float) sr));

            const float pan = L.pan0 + (L.pan1 - L.pan0) * u;
            const float a = x * env * L.gain;
            outL[i] += a * std::cos ((pan + 1) * 0.25f * juce::MathConstants<float>::pi);
            outR[i] += a * std::sin ((pan + 1) * 0.25f * juce::MathConstants<float>::pi);
        }
    }

    float rnd (juce::Random& r, float lo, float hi) { return lo + r.nextFloat() * (hi - lo); }
    float rndExp (juce::Random& r, float lo, float hi) { return lo * std::pow (hi / lo, r.nextFloat()); }

    // ---- a meow: a buzzing voice through moving formants, "m - i - a - u" ----
    void renderMeow (float* L, float* R, int n, double sr, juce::Random& r)
    {
        const float size = rnd (r, 0.75f, 1.35f);        // kitten (small) .. big cat
        const float fStart = rnd (r, 380, 600) / size, fPeak = fStart * rnd (r, 1.4f, 2.0f), fEnd = fStart * rnd (r, 0.7f, 1.0f);
        const float peakAt = rnd (r, 0.25f, 0.45f);
        struct V { float f1, f2, f3; };
        const V m { 300, 1100, 2500 }, i { 420, 2300, 3200 }, a { 950, 1550, 2800 }, uu { 480, 950, 2500 };
        float st[3][2] {}; double ph = 0;
        const float breath = rnd (r, 0.05f, 0.2f);
        const bool trill = r.nextFloat() < 0.3f;
        for (int s = 0; s < n; ++s)
        {
            const float u = (float) s / (float) n;
            float f = u < peakAt ? fStart + (fPeak - fStart) * std::sin (u / peakAt * 1.5708f)
                                 : fPeak + (fEnd - fPeak) * std::pow ((u - peakAt) / (1 - peakAt), 0.8f);
            if (trill) f *= 1.0f + 0.03f * std::sin (twoPi * 22.0f * (float) s / (float) sr);
            f *= 1.0f + 0.006f * std::sin (twoPi * 5.5f * (float) s / (float) sr);
            // the vowel path
            auto mix = [] (const V& x, const V& y, float t) { return V { x.f1 + (y.f1 - x.f1) * t, x.f2 + (y.f2 - x.f2) * t, x.f3 + (y.f3 - x.f3) * t }; };
            V v = u < 0.1f ? mix (m, i, u / 0.1f) : u < 0.35f ? mix (i, a, (u - 0.1f) / 0.25f) : mix (a, uu, juce::jmin (1.0f, (u - 0.35f) / 0.65f));
            const float src = (float) (2 * ph - 1) * 0.6f + (r.nextFloat() * 2 - 1) * breath;
            ph += f / sr; if (ph >= 1) ph -= 1;
            float out = 0;
            const float fs[3] { v.f1 * size, v.f2 * size, v.f3 * size }, amp[3] { 1.0f, 0.6f, 0.25f };
            for (int k = 0; k < 3; ++k)
            {
                const float g = std::tan (juce::MathConstants<float>::pi * juce::jmin (fs[k], (float) sr * 0.45f) / (float) sr);
                out += svfStep (src, g, 0.15f, st[k][0], st[k][1], 2) * amp[k];
            }
            const float env = u < 0.08f ? u / 0.08f : std::pow (1.0f - (u - 0.08f) / 0.92f, 0.7f);
            const float nasal = u < 0.1f ? 0.5f + 5.0f * u : 1.0f;
            L[s] += out * env * nasal * 0.5f; R[s] += out * env * nasal * 0.5f;
        }
    }

    // ---- a purr: low pulses (about 25 a second), breathing in and out ----
    void renderPurr (float* L, float* R, int n, double sr, juce::Random& r)
    {
        const float rate = rnd (r, 21, 29), cycle = rnd (r, 1.0f, 1.6f), tone = rnd (r, 90, 160);
        float lp = 0, lp2 = 0; double ph = 0, tph = 0;
        for (int s = 0; s < n; ++s)
        {
            const float t = (float) s / (float) sr, u = (float) s / (float) n;
            ph += rate / sr; if (ph >= 1) ph -= 1;
            tph += tone / sr; if (tph >= 1) tph -= 1;
            const float pulse = std::pow (std::max (0.0f, std::sin (twoPi * (float) ph)), 6.0f);
            const float noise = r.nextFloat() * 2 - 1;
            lp += (noise - lp) * 0.05f; lp2 += (lp - lp2) * 0.08f;
            const float breathPhase = std::fmod (t / cycle, 1.0f);
            const float breath = breathPhase < 0.55f ? 1.0f : 0.65f;               // in is a bit louder than out
            const float gap = std::sin (breathPhase * juce::MathConstants<float>::pi);
            const float x = (lp2 * 6.0f + std::sin (twoPi * (float) tph) * 0.4f) * pulse * breath * (0.3f + 0.7f * gap);
            const float env = juce::jmin (1.0f, u * 12.0f) * juce::jmin (1.0f, (1.0f - u) * 6.0f);
            L[s] += x * env * 0.8f; R[s] += x * env * 0.8f;
        }
    }

    // ---- a glitch: random little pieces of tones and noise, cut hard ----
    void renderGlitch (float* L, float* R, int n, double sr, juce::Random& r)
    {
        int pos = 0;
        while (pos < n)
        {
            const int len = juce::jmin (n - pos, (int) (sr * rnd (r, 0.015f, 0.09f)));
            Layer l; l.wave = r.nextInt (7); l.f0 = rndExp (r, 80, 4000); l.f1 = l.f0 * rndExp (r, 0.5f, 2.0f);
            l.att = 0.02f; l.decCurve = 0.3f; l.gain = r.nextFloat() < 0.2f ? 0.0f : rnd (r, 0.4f, 0.9f);
            l.pan0 = l.pan1 = rnd (r, -0.8f, 0.8f);
            renderLayer (l, L + pos, R + pos, len, sr, r);
            pos += len;
        }
    }

    // ---- the room: a small Schroeder reverb per side ----
    void addReverb (juce::AudioBuffer<float>& b, double sr, float amount, float size)
    {
        if (amount <= 0.001f) return;
        const int n = b.getNumSamples();
        static const int combMs[4] { 29, 37, 41, 43 }, apMs[2] { 5, 2 };
        for (int ch = 0; ch < 2; ++ch)
        {
            float* x = b.getWritePointer (ch);
            std::vector<float> wet ((size_t) n, 0.0f);
            for (int c = 0; c < 4; ++c)
            {
                const int len = juce::jmax (8, (int) ((float) combMs[c] * (1.0f + 0.07f * (float) ch) * (0.8f + size * 1.6f) * 0.001f * (float) sr));
                std::vector<float> d ((size_t) len, 0.0f); int p = 0; float lpS = 0;
                const float fb = 0.72f + size * 0.25f;
                for (int i = 0; i < n; ++i)
                {
                    const float y = d[(size_t) p];
                    lpS += (y - lpS) * 0.45f;
                    d[(size_t) p] = x[i] + lpS * fb;
                    if (++p >= len) p = 0;
                    wet[(size_t) i] += y * 0.25f;
                }
            }
            for (int a = 0; a < 2; ++a)
            {
                const int len = juce::jmax (4, (int) ((float) apMs[a] * 0.001f * (float) sr));
                std::vector<float> d ((size_t) len, 0.0f); int p = 0;
                for (int i = 0; i < n; ++i)
                {
                    const float buf = d[(size_t) p], in = wet[(size_t) i];
                    d[(size_t) p] = in + buf * 0.5f;
                    wet[(size_t) i] = buf - in * 0.5f;
                    if (++p >= len) p = 0;
                }
            }
            for (int i = 0; i < n; ++i) x[i] = x[i] * (1.0f - amount * 0.4f) + wet[(size_t) i] * amount;
        }
    }
}

//==============================================================================
juce::StringArray kindNames()
{
    return { "Riser", "Downlifter", "Whoosh", "Impact", "Sweep",
             "Laser", "Coin", "Explosion", "Power-Up", "Jump", "Beeps", "Glitch",
             "Wind", "Drone", "Metal", "Space",
             "Meow", "Purr", "Hiss",
             "Impossible" };
}

juce::StringArray generatorChoices()
{
    auto k = kindNames();
    k.insert (0, "Anything");
    k.insert (1, "- Transitions -");
    k.insert (2, "- Game -");
    k.insert (3, "- Atmosphere -");
    k.insert (4, "- Cat -");
    return k;
}

int pickKind (int menuIndex, juce::Random& r)
{
    switch (menuIndex)
    {
        case 0: return r.nextInt (numKinds);
        case 1: return r.nextInt (5);
        case 2: return Laser + r.nextInt (7);
        case 3: return Wind + r.nextInt (4);
        case 4: return Meow + r.nextInt (3);
        default: return juce::jlimit (0, numKinds - 1, menuIndex - 5);
    }
}

bool isTransition (int kind) { return kind == Riser || kind == Downlifter || kind == Sweep || kind == Whoosh; }

juce::String Recipe::name() const
{
    auto n = kindNames()[kind];
    if (sync && isTransition (kind)) n << " " << bars << (bars == 1 ? " bar" : " bars");
    return n;
}

juce::ValueTree Recipe::toTree() const
{
    juce::ValueTree t ("SOUND");
    t.setProperty ("kind", kind, nullptr); t.setProperty ("seed", juce::String (seed), nullptr);
    t.setProperty ("length", length, nullptr); t.setProperty ("pitch", pitch, nullptr); t.setProperty ("tone", tone, nullptr);
    t.setProperty ("grit", grit, nullptr); t.setProperty ("space", space, nullptr); t.setProperty ("reverse", reverse, nullptr);
    t.setProperty ("sync", sync, nullptr); t.setProperty ("bars", bars, nullptr);
    return t;
}

Recipe Recipe::fromTree (const juce::ValueTree& t)
{
    Recipe r;
    r.kind = juce::jlimit (0, numKinds - 1, (int) t.getProperty ("kind", 0));
    r.seed = t.getProperty ("seed", "1").toString().getLargeIntValue();
    r.length = (float) t.getProperty ("length", 1.0f); r.pitch = (float) t.getProperty ("pitch", 0.0f);
    r.tone = (float) t.getProperty ("tone", 0.0f); r.grit = (float) t.getProperty ("grit", 0.0f);
    r.space = (float) t.getProperty ("space", -1.0f); r.reverse = (bool) t.getProperty ("reverse", false);
    r.sync = (bool) t.getProperty ("sync", false); r.bars = (int) t.getProperty ("bars", 2);
    return r;
}

//==============================================================================
juce::AudioBuffer<float> render (const Recipe& rc, double sr, double bpm)
{
    juce::Random r (rc.seed);
    const int kind = rc.kind;

    // 1) the hidden details: length, layers, room
    float seconds = 1.0f, room = 0.2f, roomSize = 0.5f, drive = 0.0f, crush = 0.0f;
    std::vector<Layer> layers;
    enum Special { None, MeowS, PurrS, GlitchS } special = None;
    const float semis = std::pow (2.0f, rc.pitch / 12.0f);

    switch (kind)
    {
        case Riser:
        {
            seconds = rnd (r, 3, 8);
            Layer n; n.wave = Layer::Noise; n.filter = 2; n.cut0 = rnd (r, 200, 600); n.cut1 = rnd (r, 6000, 12000); n.reso = rnd (r, 0.2f, 0.5f);
            n.att = 0.97f; n.attCurve = rnd (r, 1.5f, 3.0f); n.gain = 0.6f; n.pan0 = -0.3f; n.pan1 = 0.3f; layers.push_back (n);
            Layer s; s.wave = r.nextBool() ? Layer::Super : Layer::Saw; s.f0 = rndExp (r, 80, 200); s.f1 = s.f0 * rnd (r, 4, 8); s.curve = rnd (r, 1.2f, 2.0f);
            s.filter = 1; s.cut0 = 400; s.cut1 = 9000; s.att = 0.97f; s.attCurve = 2; s.gain = 0.35f; s.detune = 0.3f; layers.push_back (s);
            if (r.nextBool()) { Layer t; t.wave = Layer::Sine; t.f0 = s.f0 * 2; t.f1 = s.f1 * 2; t.att = 0.97f; t.attCurve = 2.5f; t.trem = 0.6f; t.tremRate = rnd (r, 4, 12); t.gain = 0.2f; layers.push_back (t); }
            room = 0.35f; roomSize = 0.7f;
            break;
        }
        case Downlifter:
        {
            seconds = rnd (r, 2, 5);
            Layer n; n.wave = Layer::Noise; n.filter = 2; n.cut0 = rnd (r, 6000, 12000); n.cut1 = rnd (r, 150, 400); n.reso = 0.3f;
            n.att = 0.01f; n.decCurve = rnd (r, 1.2f, 2.0f); n.gain = 0.6f; n.pan0 = 0.4f; n.pan1 = -0.4f; layers.push_back (n);
            Layer s; s.wave = r.nextBool() ? Layer::Super : Layer::Sine; s.f0 = rndExp (r, 600, 1500); s.f1 = s.f0 / rnd (r, 6, 12); s.curve = 0.6f;
            s.att = 0.01f; s.decCurve = 1.5f; s.gain = 0.35f; layers.push_back (s);
            room = 0.45f; roomSize = 0.8f;
            break;
        }
        case Whoosh:
        {
            seconds = rnd (r, 0.6f, 2.2f);
            Layer n; n.wave = r.nextBool() ? Layer::Noise : Layer::Pink; n.filter = 2; n.cut0 = rnd (r, 300, 800); n.cut1 = rnd (r, 3000, 9000); n.reso = rnd (r, 0.3f, 0.6f);
            n.att = rnd (r, 0.4f, 0.7f); n.attCurve = 2.0f; n.decCurve = 2.0f; n.gain = 0.9f; n.pan0 = r.nextBool() ? -0.9f : 0.9f; n.pan1 = -n.pan0;
            layers.push_back (n);
            room = 0.25f;
            break;
        }
        case Impact:
        {
            seconds = rnd (r, 1.5f, 4.0f);
            Layer sub; sub.wave = Layer::Sine; sub.f0 = rnd (r, 110, 180); sub.f1 = rnd (r, 28, 40); sub.curve = 0.25f; sub.att = 0.002f; sub.decCurve = rnd (r, 1.5f, 3.0f); sub.gain = 1.0f; layers.push_back (sub);
            Layer hit; hit.wave = Layer::Noise; hit.filter = 1; hit.cut0 = 9000; hit.cut1 = 300; hit.att = 0.001f; hit.decCurve = 8; hit.gain = 0.9f; layers.push_back (hit);
            if (r.nextBool()) { Layer m; m.wave = Layer::FM; m.f0 = m.f1 = rnd (r, 60, 120); m.fmRatio = rnd (r, 1.4f, 3.5f); m.fm0 = 6; m.fm1 = 0; m.att = 0.002f; m.decCurve = 4; m.gain = 0.4f; layers.push_back (m); }
            room = 0.5f; roomSize = 0.9f; drive = 0.4f;
            break;
        }
        case Sweep:
        {
            seconds = rnd (r, 2, 4);
            Layer s; s.wave = Layer::Super; s.f0 = s.f1 = rndExp (r, 55, 130); s.filter = 1; s.cut0 = 150; s.cut1 = rnd (r, 8000, 14000); s.reso = rnd (r, 0.5f, 0.8f);
            s.att = 0.9f; s.attCurve = 0.7f; s.gain = 0.6f; s.detune = 0.25f; layers.push_back (s);
            if (r.nextBool()) std::swap (layers.back().cut0, layers.back().cut1), layers.back().att = 0.05f;
            room = 0.3f;
            break;
        }
        case Laser:
        {
            seconds = rnd (r, 0.15f, 0.6f);
            Layer z; z.wave = r.nextBool() ? Layer::Square : Layer::Saw; z.f0 = rndExp (r, 1200, 4000); z.f1 = rndExp (r, 60, 300); z.curve = rnd (r, 0.2f, 0.5f);
            z.att = 0.005f; z.decCurve = 1.2f; z.gain = 0.6f; z.vibDepth = r.nextBool() ? rnd (r, 0.5f, 3) : 0; z.vibRate = rnd (r, 20, 60);
            layers.push_back (z);
            if (r.nextBool()) { auto z2 = z; z2.f0 *= 1.5f; z2.f1 *= 1.5f; z2.gain = 0.3f; z2.wave = Layer::Sine; layers.push_back (z2); }
            room = 0.15f; crush = r.nextFloat() < 0.4f ? 0.5f : 0;
            break;
        }
        case Coin:
        {
            seconds = rnd (r, 0.35f, 0.7f);
            Layer c; c.wave = r.nextBool() ? Layer::Square : Layer::Tri; c.f0 = rndExp (r, 700, 1300); c.steps = 2; c.stepRatios = { 1.0f, r.nextBool() ? 1.3348f : 1.4983f };
            c.att = 0.002f; c.hold = 0.15f; c.decCurve = 1.5f; c.gain = 0.5f; layers.push_back (c);
            room = 0.1f; crush = 0.3f;
            break;
        }
        case Explosion:
        {
            seconds = rnd (r, 1.5f, 3.5f);
            Layer n; n.wave = Layer::Noise; n.filter = 1; n.cut0 = rnd (r, 3000, 7000); n.cut1 = rnd (r, 150, 300); n.att = 0.003f; n.decCurve = rnd (r, 1.2f, 2.0f); n.gain = 1.0f; layers.push_back (n);
            Layer b; b.wave = Layer::Sine; b.f0 = rnd (r, 70, 110); b.f1 = 28; b.curve = 0.3f; b.att = 0.003f; b.decCurve = 2; b.gain = 0.9f; layers.push_back (b);
            Layer c; c.wave = Layer::Pink; c.filter = 1; c.cut0 = 1200; c.cut1 = 200; c.att = 0.05f; c.decCurve = 1.0f; c.trem = 0.5f; c.tremRate = rnd (r, 8, 18); c.gain = 0.6f; layers.push_back (c);
            room = 0.35f; roomSize = 0.8f; drive = 0.6f; crush = r.nextFloat() < 0.5f ? 0.4f : 0;
            break;
        }
        case PowerUp:
        {
            seconds = rnd (r, 0.6f, 1.3f);
            Layer p; p.wave = r.nextBool() ? Layer::Square : Layer::Tri; p.f0 = rndExp (r, 200, 400);
            p.steps = 6 + r.nextInt (8);
            static const float maj[] { 1, 1.26f, 1.498f, 2, 2.52f, 2.997f, 4, 5.04f, 5.99f, 8, 10.08f, 12, 16, 20 };
            for (int s = 0; s < p.steps; ++s) p.stepRatios.push_back (maj[juce::jmin (13, s)]);
            p.att = 0.005f; p.hold = 0.7f; p.decCurve = 1; p.gain = 0.45f; p.vibDepth = 0.2f; p.vibRate = 12; layers.push_back (p);
            room = 0.15f; crush = 0.35f;
            break;
        }
        case Jump:
        {
            seconds = rnd (r, 0.18f, 0.4f);
            Layer j; j.wave = Layer::Square; j.f0 = rndExp (r, 120, 250); j.f1 = j.f0 * rnd (r, 2.5f, 4.0f); j.curve = 0.5f; j.att = 0.005f; j.decCurve = 1.2f; j.gain = 0.5f; layers.push_back (j);
            room = 0.05f; crush = 0.4f;
            break;
        }
        case Beeps:
        {
            seconds = rnd (r, 0.5f, 1.6f);
            Layer b; b.wave = r.nextBool() ? Layer::Sine : Layer::Square; b.f0 = rndExp (r, 500, 1600); b.steps = 4 + r.nextInt (10);
            for (int s = 0; s < b.steps; ++s) b.stepRatios.push_back (std::pow (2.0f, (float) (r.nextInt (13) - 6) / 12.0f * (r.nextBool() ? 1.0f : 2.0f)));
            b.att = 0.01f; b.hold = 0.8f; b.trem = r.nextBool() ? 1.0f : 0.0f; b.tremRate = (float) b.steps / seconds * 2; b.gain = 0.4f; layers.push_back (b);
            room = 0.3f;
            break;
        }
        case Glitch: seconds = rnd (r, 0.3f, 1.2f); special = GlitchS; crush = rnd (r, 0.3f, 0.8f); room = 0.1f; break;
        case Wind:
        {
            seconds = rnd (r, 5, 10);
            for (int w = 0; w < 2; ++w)
            {
                Layer n; n.wave = Layer::Pink; n.filter = 2; n.cut0 = n.cut1 = rndExp (r, 300, 1500); n.reso = rnd (r, 0.6f, 0.85f);
                n.cutLfoRate = rnd (r, 0.05f, 0.25f); n.cutLfoDepth = rnd (r, 0.6f, 1.5f);
                n.att = 0.3f; n.hold = 0.3f; n.decCurve = 1; n.gain = 0.7f; n.pan0 = w ? 0.6f : -0.6f; n.pan1 = -n.pan0; layers.push_back (n);
            }
            room = 0.4f; roomSize = 0.9f;
            break;
        }
        case Drone:
        {
            seconds = rnd (r, 6, 12);
            const float root = rndExp (r, 40, 110);
            const float ratios[] { 1.0f, 1.498f, 2.0f, 0.5f };
            for (int d = 0; d < 3; ++d)
            {
                Layer l; l.wave = r.nextBool() ? Layer::Saw : Layer::Super; l.f0 = l.f1 = root * ratios[d] * std::pow (2.0f, rnd (r, -0.08f, 0.08f) / 12.0f);
                l.filter = 1; l.cut0 = l.cut1 = rnd (r, 300, 1200); l.reso = 0.3f; l.cutLfoRate = rnd (r, 0.05f, 0.2f); l.cutLfoDepth = 1.0f;
                l.att = 0.3f; l.hold = 0.4f; l.gain = 0.35f; l.pan0 = l.pan1 = (float) (d - 1) * 0.6f; layers.push_back (l);
            }
            room = 0.45f; roomSize = 0.9f;
            break;
        }
        case Metal:
        {
            seconds = rnd (r, 1.2f, 3.5f);
            Layer m; m.wave = Layer::FM; m.f0 = rndExp (r, 150, 600); m.f1 = m.f0 * rnd (r, 0.7f, 1.4f); m.fmRatio = rnd (r, 1.41f, 3.73f); m.fm0 = rnd (r, 3, 9); m.fm1 = rnd (r, 0.5f, 4);
            m.filter = 2; m.cut0 = rnd (r, 1500, 4000); m.cut1 = rnd (r, 500, 3000); m.reso = 0.5f; m.att = rnd (r, 0.02f, 0.3f); m.decCurve = 1; m.trem = rnd (r, 0.2f, 0.7f); m.tremRate = rnd (r, 5, 30); m.gain = 0.6f;
            layers.push_back (m);
            Layer s; s.wave = Layer::Noise; s.filter = 2; s.cut0 = rnd (r, 2000, 6000); s.cut1 = s.cut0 * 0.6f; s.reso = 0.8f; s.att = 0.1f; s.gain = 0.3f; s.trem = 0.8f; s.tremRate = rnd (r, 10, 40); layers.push_back (s);
            room = 0.45f;
            break;
        }
        case Space:
        {
            seconds = rnd (r, 2, 5);
            Layer s; s.wave = Layer::Sine; s.f0 = rndExp (r, 300, 1500); s.f1 = s.f0 * rnd (r, 0.5f, 2.0f); s.vibDepth = rnd (r, 1, 7); s.vibRate = rnd (r, 0.5f, 8);
            s.att = 0.2f; s.hold = 0.4f; s.gain = 0.5f; s.pan0 = -0.7f; s.pan1 = 0.7f; layers.push_back (s);
            Layer f; f.wave = Layer::FM; f.f0 = s.f0 * 0.5f; f.f1 = s.f1 * 0.5f; f.fmRatio = rnd (r, 0.5f, 7); f.fm0 = 0; f.fm1 = rnd (r, 2, 6); f.att = 0.4f; f.gain = 0.3f; layers.push_back (f);
            room = 0.6f; roomSize = 1.0f;
            break;
        }
        case Meow: seconds = rnd (r, 0.5f, 1.2f); special = MeowS; room = 0.15f; break;
        case Purr: seconds = rnd (r, 2.0f, 4.0f); special = PurrS; room = 0.1f; break;
        case Hiss:
        {
            seconds = rnd (r, 0.7f, 1.6f);
            Layer h; h.wave = Layer::Noise; h.filter = 3; h.cut0 = h.cut1 = rnd (r, 1800, 3000); h.reso = 0.2f; h.att = rnd (r, 0.05f, 0.2f); h.decCurve = 0.7f; h.gain = 0.6f; layers.push_back (h);
            Layer b; b.wave = Layer::Noise; b.filter = 2; b.cut0 = rnd (r, 3500, 5000); b.cut1 = b.cut0 * 1.2f; b.reso = 0.6f; b.att = h.att; b.decCurve = 0.7f; b.gain = 0.5f; b.trem = 0.25f; b.tremRate = rnd (r, 15, 30); layers.push_back (b);
            room = 0.1f;
            break;
        }
        default: // Impossible: everything random
        {
            seconds = rndExp (r, 0.3f, 6.0f);
            const int count = 1 + r.nextInt (4);
            for (int l = 0; l < count; ++l)
            {
                Layer x; x.wave = r.nextInt (8); x.f0 = rndExp (r, 30, 5000); x.f1 = rndExp (r, 30, 5000); x.curve = rndExp (r, 0.2f, 4);
                if (r.nextFloat() < 0.3f) { x.steps = 2 + r.nextInt (16); for (int s = 0; s < x.steps; ++s) x.stepRatios.push_back (rndExp (r, 0.25f, 4)); }
                x.fmRatio = rndExp (r, 0.25f, 9); x.fm0 = rnd (r, 0, 10); x.fm1 = rnd (r, 0, 10);
                x.filter = r.nextInt (4); x.cut0 = rndExp (r, 100, 15000); x.cut1 = rndExp (r, 100, 15000); x.reso = rnd (r, 0, 0.9f);
                x.cutLfoRate = rndExp (r, 0.1f, 20); x.cutLfoDepth = r.nextBool() ? rnd (r, 0, 2) : 0;
                x.att = rnd (r, 0, 0.8f); x.hold = rnd (r, 0, 1 - x.att); x.attCurve = rndExp (r, 0.3f, 3); x.decCurve = rndExp (r, 0.3f, 4);
                x.vibRate = rndExp (r, 0.2f, 40); x.vibDepth = r.nextBool() ? rnd (r, 0, 12) : 0; x.trem = r.nextBool() ? rnd (r, 0, 1) : 0; x.tremRate = rndExp (r, 0.5f, 40);
                x.pan0 = rnd (r, -1, 1); x.pan1 = rnd (r, -1, 1); x.gain = rnd (r, 0.3f, 0.8f); x.detune = rnd (r, 0, 1);
                layers.push_back (x);
            }
            room = rnd (r, 0, 0.7f); roomSize = r.nextFloat(); drive = r.nextFloat() < 0.4f ? r.nextFloat() : 0; crush = r.nextFloat() < 0.3f ? r.nextFloat() : 0;
            break;
        }
    }

    // 2) the tweaks
    if (rc.sync && isTransition (kind) && bpm > 20.0) seconds = (float) (rc.bars * 4 * 60.0 / bpm);
    else seconds *= juce::jlimit (0.25f, 4.0f, rc.length);
    if (rc.space >= 0.0f) room = rc.space;
    const float toneMul = std::pow (2.0f, rc.tone * 2.0f);
    for (auto& l : layers)
    {
        l.f0 *= semis; l.f1 *= semis;
        if (l.filter == 1 || l.filter == 2) { l.cut0 *= toneMul; l.cut1 *= toneMul; }
    }
    const float tail = room > 0.02f ? 0.4f + roomSize * 1.2f : 0.05f;
    const int body = juce::jmax (16, (int) (seconds * sr)), n = body + (int) (tail * sr);

    // 3) render
    juce::AudioBuffer<float> out (2, n);
    out.clear();
    float* L = out.getWritePointer (0); float* R = out.getWritePointer (1);
    juce::Random lr (rc.seed * 7919 + 13);
    if (special == MeowS)        renderMeow (L, R, body, sr / semis, lr);
    else if (special == PurrS)   renderPurr (L, R, body, sr / semis, lr);
    else if (special == GlitchS) renderGlitch (L, R, body, sr / semis, lr);
    for (auto& l : layers) renderLayer (l, L, R, body, sr, lr);

    // 4) grit: drive + bit crush, then the tone for the specials, the room, reverse
    const float gritAll = juce::jlimit (0.0f, 1.0f, juce::jmax (crush * 0.6f, rc.grit));
    const float drv = drive + rc.grit * 2.0f;
    if (drv > 0.01f || gritAll > 0.01f)
    {
        const float bits = 16.0f - gritAll * 12.0f; const float q = std::pow (2.0f, bits - 1);
        const int hold = 1 + (int) (gritAll * gritAll * 12.0f);
        for (int ch = 0; ch < 2; ++ch)
        {
            float* x = out.getWritePointer (ch); float held = 0;
            for (int i = 0; i < body; ++i)
            {
                float v = drv > 0.01f ? std::tanh (x[i] * (1.0f + drv * 3.0f)) : x[i];
                if (gritAll > 0.01f) { if (i % hold == 0) held = std::round (v * q) / q; v = held; }
                x[i] = v;
            }
        }
    }
    if (special != None && std::abs (rc.tone) > 0.02f)
    {
        const float c = juce::jlimit (200.0f, (float) sr * 0.45f, 5000.0f * toneMul);
        const float g = std::tan (juce::MathConstants<float>::pi * c / (float) sr);
        for (int ch = 0; ch < 2; ++ch) { float s1 = 0, s2 = 0; float* x = out.getWritePointer (ch); for (int i = 0; i < n; ++i) x[i] = svfStep (x[i], g, 1.4f, s1, s2, 1); }
    }
    // gentle edges so nothing clicks
    const int fadeIn = juce::jmin (body / 4, (int) (0.002 * sr)), fadeOut = juce::jmin (body / 4, (int) (0.01 * sr));
    for (int ch = 0; ch < 2; ++ch)
    {
        float* x = out.getWritePointer (ch);
        for (int i = 0; i < fadeIn; ++i) x[i] *= (float) i / (float) fadeIn;
        for (int i = 0; i < fadeOut; ++i) x[body - 1 - i] *= (float) i / (float) fadeOut;
        for (int i = body; i < n; ++i) x[i] = 0;
    }
    addReverb (out, sr, room, roomSize);
    if (rc.reverse) for (int ch = 0; ch < 2; ++ch) { float* x = out.getWritePointer (ch); std::reverse (x, x + n); }
    // the room tail ends softly
    {
        const int f = juce::jmin (n / 3, (int) (0.3 * sr));
        for (int ch = 0; ch < 2; ++ch) { float* x = out.getWritePointer (ch); for (int i = 0; i < f; ++i) x[n - 1 - i] *= (float) i / (float) f; }
    }

    // 5) loudness: peak to -1 dBFS (quiet sounds aren't blown up more than 30 dB)
    const float peak = juce::jmax (out.getMagnitude (0, 0, n), out.getMagnitude (1, 0, n));
    if (peak > 1.0e-6f) out.applyGain (juce::jmin (31.6f, 0.89f / peak));
    return out;
}
}
