#include "FxSynth.h"
#include <cmath>
#include <vector>
#include "FxCatBank.h"

/*  How FX-Cat avoids the "too perfect" sound:
    - nothing sweeps in a perfect line: pitch, level and filter all wander a little (smooth random walks)
    - hits start with a real transient (a click and a falling thump)
    - every kind has several recipes; each sound mixes 2-4 of them, so no two sounds are alike
    - an analogue stage at the end: tape saturation, wow and flutter, a quiet noise floor
    - cats come from a model of a voice (glottal pulses with jitter and shimmer through moving formants)
*/
namespace fx
{
namespace
{
    constexpr float twoPi = 6.283185307f;
    constexpr float pi = 3.14159265f;

    float rnd (juce::Random& r, float lo, float hi) { return lo + r.nextFloat() * (hi - lo); }
    float rndExp (juce::Random& r, float lo, float hi) { return lo * std::pow (hi / lo, r.nextFloat()); }
    float gauss (juce::Random& r) { float s = 0; for (int i = 0; i < 4; ++i) s += r.nextFloat(); return (s - 2.0f) * 1.7f; }

    /** A value that wanders smoothly: a new random target every 'period' samples, cosine-interpolated. */
    struct Wander
    {
        float a = 0, b = 0; int pos = 0, period = 1000;
        void init (juce::Random& r, float rateHz, double sr) { period = juce::jmax (8, (int) (sr / juce::jmax (0.05f, rateHz))); a = gauss (r) * 0.5f; b = gauss (r) * 0.5f; pos = r.nextInt (period); }
        float next (juce::Random& r)
        {
            if (++pos >= period) { pos = 0; a = b; b = juce::jlimit (-1.5f, 1.5f, gauss (r) * 0.6f); }
            const float t = (float) pos / (float) period;
            return a + (b - a) * (0.5f - 0.5f * std::cos (pi * t));
        }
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
    inline float gOf (float hz, double sr) { return std::tan (pi * juce::jlimit (15.0f, (float) sr * 0.45f, hz) / (float) sr); }

    //==============================================================================
    struct Layer
    {
        enum Wave { Sine, Tri, Saw, Square, Noise, Pink, FM, Super, Brown };
        int wave = Sine;
        float f0 = 440, f1 = 440, curve = 1;
        float passAt = -1;                            // >=0: Doppler, pitch drops from f0 to f1 around this point
        std::vector<float> stepRatios;                // non-empty: pitch jumps through these
        float fmRatio = 2, fm0 = 0, fm1 = 0;
        int filter = 0;                               // 0 off, 1 LP, 2 BP, 3 HP
        float cut0 = 20000, cut1 = 20000, cutPeakAt = -1, reso = 0.1f, cutLfoRate = 0, cutLfoDepth = 0;
        float att = 0.01f, hold = 0.0f, attCurve = 1, decCurve = 1;
        float vibRate = 0, vibDepth = 0;
        float trem = 0, tremRate = 6;
        float pan0 = 0, pan1 = 0;
        float gain = 1, detune = 0.15f, start = 0;    // start: fraction of the length where this layer begins
        float length = 1;                              // fraction of the length it lasts
        // the life in it
        float jitter = 0.08f;                          // pitch wander (semitones)
        float flutter = 0.08f;                         // level wander (0..1)
        float cutWander = 0.15f;                       // filter wander (octaves)
        float wanderRate = 6;                          // how fast it all wanders (Hz)
    };

    void renderLayer (const Layer& L, float* outL, float* outR, int total, double sr, juce::Random& rng)
    {
        const int s0 = juce::jlimit (0, total - 1, (int) (L.start * (float) total));
        const int n = juce::jlimit (1, total - s0, (int) (L.length * (float) total));
        outL += s0; outR += s0;
        double ph = rng.nextDouble(), fmPh = rng.nextDouble(), sup[6];
        for (auto& p : sup) p = rng.nextDouble();
        float s1 = 0, s2 = 0, pink[3] {}, brown = 0;
        const float k = 2.0f - 1.95f * juce::jlimit (0.0f, 0.97f, L.reso);
        const float dec = juce::jmax (0.001f, 1.0f - L.att - L.hold);
        Wander wp, wa, wc; wp.init (rng, L.wanderRate, sr); wa.init (rng, L.wanderRate * 1.7f, sr); wc.init (rng, L.wanderRate * 0.6f, sr);
        float g = gOf (L.cut0, sr); int gCount = 0;
        for (int i = 0; i < n; ++i)
        {
            const float u = (float) i / (float) juce::jmax (1, n - 1);
            float f;
            if (! L.stepRatios.empty())
                f = L.f0 * L.stepRatios[(size_t) juce::jmin ((int) L.stepRatios.size() - 1, (int) (u * (float) L.stepRatios.size()))];
            else if (L.passAt >= 0)   // Doppler: a smooth drop as it passes
                f = L.f0 * std::pow (L.f1 / L.f0, 0.5f + 0.5f * std::tanh ((u - L.passAt) * 9.0f));
            else
                f = L.f0 * std::pow (L.f1 / L.f0, juce::jlimit (0.0f, 1.0f, std::pow (u, L.curve)));
            float semis = wp.next (rng) * L.jitter;
            if (L.vibDepth > 0) semis += L.vibDepth * std::sin (twoPi * L.vibRate * (float) i / (float) sr);
            f = juce::jlimit (5.0f, (float) sr * 0.45f, f * std::pow (2.0f, semis / 12.0f));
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
                    pink[0] = 0.997f * pink[0] + 0.029591f * w; pink[1] = 0.985f * pink[1] + 0.032534f * w; pink[2] = 0.95f * pink[2] + 0.048056f * w;
                    x = (pink[0] + pink[1] + pink[2] + w * 0.05f) * 3.0f; break;
                }
                case Layer::Brown: brown = juce::jlimit (-1.0f, 1.0f, brown * 0.998f + (rng.nextFloat() * 2 - 1) * 0.06f); x = brown * 2.5f; break;
                case Layer::FM:
                {
                    const float idx = L.fm0 + (L.fm1 - L.fm0) * u;
                    x = std::sin (twoPi * (float) ph + idx * std::sin (twoPi * (float) fmPh));
                    fmPh += dt * L.fmRatio; fmPh -= std::floor (fmPh);
                    break;
                }
                case Layer::Super:
                    for (int v = 0; v < 6; ++v)
                    {
                        x += (float) (2 * sup[v] - 1) / 2.4f;
                        sup[v] += dt * std::pow (2.0, (v - 2.5) / 2.5 * L.detune / 12.0); sup[v] -= std::floor (sup[v]);
                    }
                    break;
                default: break;
            }
            ph += dt; ph -= std::floor (ph);

            if (L.filter > 0)
            {
                if (gCount-- <= 0)
                {
                    float c;
                    if (L.cutPeakAt > 0) c = u < L.cutPeakAt ? L.cut0 * std::pow (L.cut1 / L.cut0, u / L.cutPeakAt)
                                                             : L.cut1 * std::pow (L.cut0 / L.cut1, (u - L.cutPeakAt) / (1 - L.cutPeakAt));
                    else c = L.cut0 * std::pow (L.cut1 / L.cut0, u);
                    float oct = wc.next (rng) * L.cutWander;
                    if (L.cutLfoDepth > 0) oct += L.cutLfoDepth * std::sin (twoPi * L.cutLfoRate * (float) i / (float) sr);
                    g = gOf (c * std::pow (2.0f, oct), sr);
                    gCount = 16;
                }
                else wc.next (rng);
                x = svfStep (x, g, k, s1, s2, L.filter);
            }

            float env;
            if (u < L.att) env = std::pow (u / juce::jmax (1e-6f, L.att), L.attCurve);
            else if (u < L.att + L.hold) env = 1.0f;
            else env = std::pow (juce::jmax (0.0f, 1.0f - (u - L.att - L.hold) / dec), L.decCurve);
            env *= juce::jmax (0.0f, 1.0f + wa.next (rng) * L.flutter);
            if (L.trem > 0) env *= 1.0f - L.trem * (0.5f + 0.5f * std::sin (twoPi * L.tremRate * (float) i / (float) sr));

            const float pan = juce::jlimit (-1.0f, 1.0f, L.pan0 + (L.pan1 - L.pan0) * u);
            const float a = x * env * L.gain;
            outL[i] += a * std::cos ((pan + 1) * 0.25f * pi);
            outR[i] += a * std::sin ((pan + 1) * 0.25f * pi);
        }
    }

    //==============================================================================
    // ---- the texture bank: real recordings (animals, a purr, kicks, hooves, a rap track) cut into grains, ----
    // ---- smeared and re-pitched offline so you can't tell what they were; they add the dirt of real air ----
    enum Bank { BVoice, BPurr, BHit, BRhythm, BOdd, numBanks };
    struct BankData { const int16_t* data = nullptr; int size = 0; };
    BankData bank (int b)
    {
        static const BankData banks[numBanks] {
            { (const int16_t*) FxCatBank::voice_raw,  FxCatBank::voice_rawSize / 2 },
            { (const int16_t*) FxCatBank::purr_raw,   FxCatBank::purr_rawSize / 2 },
            { (const int16_t*) FxCatBank::hit_raw,    FxCatBank::hit_rawSize / 2 },
            { (const int16_t*) FxCatBank::rhythm_raw, FxCatBank::rhythm_rawSize / 2 },
            { (const int16_t*) FxCatBank::odd_raw,    FxCatBank::odd_rawSize / 2 } };
        return banks[juce::jlimit (0, numBanks - 1, b)];
    }
    constexpr double bankRate = 22050.0;

    /** Grains from the bank: many short windowed pieces, each from a random spot, pitched, sometimes backwards. */
    struct Grains
    {
        int bank = BVoice;
        float gain = 0.3f, density = 40, sizeMin = 0.03f, sizeMax = 0.1f;
        float pitch0 = 1, pitch1 = 1, spread = 0.3f;    // pitch ratio from start to end, +- spread (octaves)
        float reverse = 0.3f, att = 0.1f, hold = 0.5f, decCurve = 1;
        int filter = 0; float cut0 = 2000, cut1 = 2000, reso = 0.3f;
        float pan = 0.6f, start = 0, length = 1;
        int slice = -1; float sliceLen = 0.4f;          // >=0: one single piece (a kick from the hit bank), no grains
    };

    void renderGrains (const Grains& G, float* outL, float* outR, int total, double sr, juce::Random& r)
    {
        const auto b = bank (G.bank);
        if (b.data == nullptr || b.size < 64) return;
        const int s0 = juce::jlimit (0, total - 1, (int) (G.start * (float) total));
        const int n = juce::jlimit (1, total - s0, (int) (G.length * (float) total));
        outL += s0; outR += s0;
        struct Active { double pos, step; int left, len; float gl, gr; bool rev; };
        std::vector<Active> act;
        float s1[2] {}, s2[2] {};
        const float k = 2.0f - 1.9f * G.reso;
        const float dec = juce::jmax (0.001f, 1.0f - G.att - G.hold);
        auto spawn = [&] (float u, float lenSec, int fixedStart)
        {
            const float ratio = G.pitch0 * std::pow (G.pitch1 / G.pitch0, u) * std::pow (2.0f, gauss (r) * G.spread * 0.5f);
            const double step = ratio * bankRate / sr;
            const int len = juce::jmax (16, (int) (lenSec * sr));
            const int need = (int) (len * step) + 4;
            if (need >= b.size) return;
            const double pos = fixedStart >= 0 ? (double) juce::jmin (fixedStart, b.size - need - 1) : (double) r.nextInt (b.size - need);
            const float p = (r.nextFloat() * 2 - 1) * G.pan, amp = rnd (r, 0.5f, 1.0f);
            act.push_back ({ pos, step, len, len, amp * std::cos ((p + 1) * 0.25f * pi), amp * std::sin ((p + 1) * 0.25f * pi), r.nextFloat() < G.reverse && fixedStart < 0 });
        };
        if (G.slice >= 0) spawn (0, G.sliceLen, (int) ((double) G.slice * ((double) G.sliceLen + 0.05) * bankRate));
        const float perSample = G.slice >= 0 ? 0.0f : G.density / (float) sr;
        for (int i = 0; i < n; ++i)
        {
            const float u = (float) i / (float) n;
            if (perSample > 0 && r.nextFloat() < perSample) spawn (u, rnd (r, G.sizeMin, G.sizeMax), -1);
            float l = 0, rr = 0;
            for (size_t a = 0; a < act.size();)
            {
                auto& g = act[a];
                const float t = 1.0f - (float) g.left / (float) g.len;
                const float w = G.slice >= 0 ? std::pow (1.0f - t, 0.6f) * juce::jmin (1.0f, t * 400.0f) : 0.5f - 0.5f * std::cos (twoPi * t);
                const double rp = g.rev ? g.pos + (double) g.len * g.step - (double) (g.len - g.left) * g.step : g.pos + (double) (g.len - g.left) * g.step;
                const int i0 = juce::jlimit (0, b.size - 2, (int) rp);
                const float fr = (float) (rp - i0);
                const float v = ((float) b.data[i0] + ((float) b.data[i0 + 1] - (float) b.data[i0]) * fr) / 32768.0f * w;
                l += v * g.gl; rr += v * g.gr;
                if (--g.left <= 0) { act[a] = act.back(); act.pop_back(); } else ++a;
            }
            if (G.filter > 0)
            {
                const float g = gOf (G.cut0 * std::pow (G.cut1 / G.cut0, u), sr);
                l = svfStep (l, g, k, s1[0], s2[0], G.filter); rr = svfStep (rr, g, k, s1[1], s2[1], G.filter);
            }
            float env = u < G.att ? u / juce::jmax (1e-4f, G.att) : u < G.att + G.hold ? 1.0f : std::pow (juce::jmax (0.0f, 1.0f - (u - G.att - G.hold) / dec), G.decCurve);
            if (G.slice >= 0) env = 1.0f;
            outL[i] += l * env * G.gain; outR[i] += rr * env * G.gain;
        }
    }

    /** A hit's first milliseconds: a click and a thump that falls fast. */
    void addTransient (std::vector<Layer>& layers, juce::Random& r, float lengthSeconds, float weight = 1.0f)
    {
        const float frac = 1.0f / juce::jmax (0.05f, lengthSeconds);
        Layer click; click.wave = Layer::Noise; click.filter = 3; click.cut0 = click.cut1 = rnd (r, 1500, 4000);
        click.att = 0.0005f; click.decCurve = 6; click.length = juce::jmin (1.0f, 0.012f * frac); click.gain = 0.9f * weight; click.flutter = 0;
        layers.push_back (click);
        Layer thump; thump.wave = Layer::Sine; thump.f0 = rnd (r, 140, 260); thump.f1 = rnd (r, 40, 60); thump.curve = 0.25f;
        thump.att = 0.002f; thump.decCurve = 2.5f; thump.length = juce::jmin (1.0f, rnd (r, 0.12f, 0.3f) * frac); thump.gain = 0.9f * weight; thump.jitter = 0.02f;
        layers.push_back (thump);
    }

    //==============================================================================
    // ---- the voice of a cat: glottal pulses (with jitter and shimmer) through four moving formants ----
    struct Formants { float f[4]; };
    Formants mixF (const Formants& a, const Formants& b, float t) { Formants o; for (int i = 0; i < 4; ++i) o.f[i] = a.f[i] + (b.f[i] - a.f[i]) * t; return o; }

    struct CatVoice
    {
        std::vector<std::pair<float, float>> pitch;           // (u, Hz) points
        std::vector<std::pair<float, Formants>> vowels;        // (u, formants)
        float size = 1, breath = 0.1f, jitter = 0.015f, shimmer = 0.08f, rough = 0, nasalUntil = 0.1f;
        float trillUntil = 0, trillRate = 26;                  // "rr" at the start
        float attack = 0.06f, decayPow = 0.7f;
    };

    float interpPitch (const CatVoice& v, float u)
    {
        if (u <= v.pitch.front().first) return v.pitch.front().second;
        for (size_t i = 1; i < v.pitch.size(); ++i)
            if (u <= v.pitch[i].first)
            {
                const float t = (u - v.pitch[i - 1].first) / juce::jmax (1e-4f, v.pitch[i].first - v.pitch[i - 1].first);
                const float s = 0.5f - 0.5f * std::cos (pi * t);
                return v.pitch[i - 1].second * std::pow (v.pitch[i].second / v.pitch[i - 1].second, s);
            }
        return v.pitch.back().second;
    }
    Formants interpVowel (const CatVoice& v, float u)
    {
        if (u <= v.vowels.front().first) return v.vowels.front().second;
        for (size_t i = 1; i < v.vowels.size(); ++i)
            if (u <= v.vowels[i].first)
            {
                const float t = (u - v.vowels[i - 1].first) / juce::jmax (1e-4f, v.vowels[i].first - v.vowels[i - 1].first);
                return mixF (v.vowels[i - 1].second, v.vowels[i].second, 0.5f - 0.5f * std::cos (pi * t));
            }
        return v.vowels.back().second;
    }

    void renderCatVoice (const CatVoice& v, float* L, float* R, int n, double sr, juce::Random& r, float gain = 1.0f)
    {
        float st[4][2] {}, nst[2] {};
        double ph = 0; float prevG = 0, periodAmp = 1, periodF = 1; int periodCount = 0;
        Wander drift; drift.init (r, 4.0f, sr);
        const float bw[4] { 0.25f, 0.18f, 0.14f, 0.12f }, famp[4] { 1.0f, 0.7f, 0.35f, 0.18f };
        const float pan = rnd (r, -0.25f, 0.25f);
        for (int s = 0; s < n; ++s)
        {
            const float u = (float) s / (float) n;
            float f = interpPitch (v, u) * periodF * std::pow (2.0f, drift.next (r) * 0.25f / 12.0f);
            // the glottis: open slowly, close fast (Rosenberg pulse)
            const float p = (float) ph, tp = 0.42f, tn = 0.18f;
            float glot = p < tp ? 0.5f * (1 - std::cos (pi * p / tp)) : p < tp + tn ? std::cos (0.5f * pi * (p - tp) / tn) : 0.0f;
            glot *= periodAmp;
            const float src = (glot - prevG) * 8.0f;   // radiated from the lips: the derivative
            prevG = glot;
            ph += f / sr;
            if (ph >= 1.0)
            {
                ph -= 1.0;
                // every period a little different: that's what makes a voice alive
                periodF = 1.0f + gauss (r) * v.jitter;
                periodAmp = juce::jmax (0.2f, 1.0f + gauss (r) * v.shimmer);
                if (v.rough > 0 && (++periodCount & 1)) periodAmp *= 1.0f - v.rough;   // period doubling: a rough, angry voice
            }
            // breath noise that comes in puffs with each opening
            const float noise = (r.nextFloat() * 2 - 1) * v.breath * (0.3f + glot);
            float x = src + noise;

            Formants fm = interpVowel (v, u);
            float out = 0;
            for (int k = 0; k < 4; ++k)
                out += svfStep (x, gOf (fm.f[k] / v.size, sr), bw[k] * 2.0f, st[k][0], st[k][1], 2) * famp[k];
            // the nose: a low hum before the mouth opens ("m")
            const float nasal = svfStep (x, gOf (280.0f / v.size, sr), 0.3f, nst[0], nst[1], 2);
            const float mouth = juce::jlimit (0.0f, 1.0f, (u - v.nasalUntil * 0.5f) / juce::jmax (0.01f, v.nasalUntil));
            out = out * (0.15f + 0.85f * mouth) + nasal * (1.0f - mouth) * 0.8f;

            if (u < v.trillUntil) out *= 0.55f + 0.45f * std::sin (twoPi * v.trillRate * (float) s / (float) sr);
            const float env = u < v.attack ? std::pow (u / v.attack, 1.5f) : std::pow (juce::jmax (0.0f, 1.0f - (u - v.attack) / (1 - v.attack)), v.decayPow);
            const float o = out * env * gain * 0.35f;
            L[s] += o * std::cos ((pan + 1) * 0.25f * pi);
            R[s] += o * std::sin ((pan + 1) * 0.25f * pi);
        }
    }

    // formants of a medium cat (Hz); kittens are smaller (higher), big cats lower
    const Formants fM { { 350, 1300, 2700, 3900 } }, fI { { 520, 2500, 3600, 4600 } }, fE { { 680, 2100, 3300, 4400 } },
                   fA { { 1050, 1750, 3100, 4300 } }, fO { { 700, 1150, 2900, 4100 } }, fU { { 520, 950, 2700, 4000 } };

    float meowLength (juce::Random& r, int& type)
    {
        const float w = r.nextFloat();
        type = w < 0.35f ? 0 : w < 0.55f ? 1 : w < 0.72f ? 2 : w < 0.85f ? 3 : 4;   // meow, mew, mrrow, mrrp, yowl
        static const float lo[] { 0.55f, 0.3f, 0.6f, 0.18f, 1.4f }, hi[] { 1.1f, 0.55f, 1.0f, 0.35f, 2.8f };
        return rnd (r, lo[type], hi[type]);
    }

    void renderMeow (float* L, float* R, int n, double sr, juce::Random& r, int type, float pitchMul, bool angry)
    {
        CatVoice v;
        v.size = rnd (r, 0.8f, 1.25f);
        v.breath = rnd (r, 0.05f, 0.18f);
        v.jitter = rnd (r, 0.008f, 0.025f);
        v.shimmer = rnd (r, 0.04f, 0.12f);
        const float base = rnd (r, 420, 620) / v.size * pitchMul;
        switch (type)
        {
            case 1:   // mew: a kitten, high and short
                v.size *= 0.8f;
                v.pitch = { { 0, base * 1.3f }, { rnd (r, 0.3f, 0.5f), base * rnd (r, 1.6f, 2.0f) }, { 1, base * rnd (r, 1.1f, 1.4f) } };
                v.vowels = { { 0, fI }, { 0.5f, fE }, { 1, fU } };
                v.nasalUntil = 0.05f; v.attack = 0.04f; break;
            case 2:   // mrrow: a trill, then the vowel
                v.trillUntil = rnd (r, 0.15f, 0.3f); v.trillRate = rnd (r, 22, 30);
                v.pitch = { { 0, base * 0.9f }, { 0.3f, base * 1.1f }, { 0.55f, base * rnd (r, 1.4f, 1.7f) }, { 1, base * rnd (r, 0.8f, 1.0f) } };
                v.vowels = { { 0, fM }, { 0.25f, fO }, { 0.55f, fA }, { 1, fU } };
                v.nasalUntil = 0.2f; break;
            case 3:   // mrrp: a short, rising chirp-trill (a happy hello)
                v.trillUntil = 0.7f; v.trillRate = rnd (r, 24, 32);
                v.pitch = { { 0, base * 0.85f }, { 1, base * rnd (r, 1.3f, 1.6f) } };
                v.vowels = { { 0, fM }, { 1, fE } };
                v.nasalUntil = 0.4f; v.attack = 0.15f; v.decayPow = 0.5f; break;
            case 4:   // yowl: long, wobbling, a bit rough
                v.rough = rnd (r, 0.15f, 0.4f); v.jitter *= 1.6f;
                v.pitch = { { 0, base * 0.9f }, { 0.2f, base * 1.3f }, { 0.4f, base * 1.05f }, { 0.6f, base * 1.45f }, { 0.85f, base * 1.2f }, { 1, base * 0.8f } };
                v.vowels = { { 0, fO }, { 0.3f, fA }, { 0.6f, fO }, { 0.8f, fA }, { 1, fU } };
                v.nasalUntil = 0.05f; v.attack = 0.1f; v.decayPow = 0.4f; break;
            default:  // meow
                v.pitch = { { 0, base }, { rnd (r, 0.25f, 0.45f), base * rnd (r, 1.4f, 1.9f) }, { 1, base * rnd (r, 0.75f, 1.0f) } };
                v.vowels = { { 0, fM }, { 0.12f, fI }, { 0.4f, fA }, { 1, fU } };
                break;
        }
        if (angry) { v.rough = juce::jmax (v.rough, rnd (r, 0.25f, 0.5f)); v.breath *= 1.8f; }
        renderCatVoice (v, L, R, n, sr, r);
    }

    // ---- a purr: the larynx twitching ~25 times a second, on the breath in and the breath out ----
    void renderPurr (float* L, float* R, int n, double sr, juce::Random& r, float pitchMul)
    {
        const float rateOut = rnd (r, 22, 28) * pitchMul, rateIn = rateOut * rnd (r, 1.05f, 1.15f);
        const float cycle = rnd (r, 1.1f, 1.7f), inPart = rnd (r, 0.35f, 0.45f);
        const float f1 = rnd (r, 220, 320), f2 = rnd (r, 600, 900), f3 = rnd (r, 1300, 1800);
        float st[3][2] {}; double ph = r.nextDouble(); float pulseAmp = 1, lastPh = 0;
        Wander w; w.init (r, 1.5f, sr);
        const float pan = rnd (r, -0.15f, 0.15f);
        for (int s = 0; s < n; ++s)
        {
            const float t = (float) s / (float) sr, u = (float) s / (float) n;
            const float c = std::fmod (t / cycle + 0.3f, 1.0f);
            const bool in = c < inPart;
            const float local = in ? c / inPart : (c - inPart) / (1 - inPart);
            const float breath = std::pow (std::sin (pi * local), 0.6f) * (in ? 0.7f : 1.0f);   // a tiny gap between in and out
            ph += (in ? rateIn : rateOut) * (1.0f + 0.05f * w.next (r)) / sr;
            if (ph >= 1.0) { ph -= 1.0; pulseAmp = juce::jmax (0.3f, 1.0f + gauss (r) * 0.25f); }
            const float p = (float) ph;
            const float pulse = std::exp (-p * 9.0f) * pulseAmp;                       // a twitch: sharp, then fading
            const float src = (r.nextFloat() * 2 - 1) * 0.6f * pulse + (p < lastPh ? 1.5f : 0.0f) * pulseAmp;
            lastPh = p;
            const float out = svfStep (src, gOf (f1, sr), 0.4f, st[0][0], st[0][1], 2) * 1.0f
                            + svfStep (src, gOf (f2, sr), 0.35f, st[1][0], st[1][1], 2) * 0.45f
                            + svfStep (src, gOf (f3, sr), 0.3f, st[2][0], st[2][1], 2) * 0.15f;
            const float env = juce::jmin (1.0f, u * 10.0f) * juce::jmin (1.0f, (1.0f - u) * 5.0f);
            const float o = out * breath * env * 0.9f;
            L[s] += o * std::cos ((pan + 1) * 0.25f * pi); R[s] += o * std::sin ((pan + 1) * 0.25f * pi);
        }
    }

    // ---- a hiss: a spit, then air forced through teeth, uneven; sometimes a growl underneath ----
    void renderHiss (float* L, float* R, int n, double sr, juce::Random& r, float pitchMul, bool growl)
    {
        const float spitLen = rnd (r, 0.015f, 0.04f) * (float) sr;
        const float b1 = rnd (r, 2400, 3600) * pitchMul, b2 = rnd (r, 5000, 7500) * pitchMul;
        float st[3][2] {};
        Wander w; w.init (r, rnd (r, 6, 14), sr);
        const float att = rnd (r, 0.02f, 0.08f);
        for (int s = 0; s < n; ++s)
        {
            const float u = (float) s / (float) n;
            const float noise = r.nextFloat() * 2 - 1;
            float x = svfStep (noise, gOf (b1, sr), 0.5f, st[0][0], st[0][1], 2) * 0.9f
                    + svfStep (noise, gOf (b2, sr), 0.4f, st[1][0], st[1][1], 2) * 0.7f
                    + svfStep (noise, gOf (1800, sr), 0.7f, st[2][0], st[2][1], 3) * 0.3f;
            const float spit = (float) s < spitLen ? (1.0f - (float) s / spitLen) * 2.5f : 0.0f;
            const float env = (u < att ? u / att : std::pow (1.0f - (u - att) / (1 - att), 0.6f)) * juce::jmax (0.2f, 1.0f + w.next (r) * 0.35f);
            const float o = x * env * 0.8f + noise * spit * 0.5f;
            L[s] += o; R[s] += o * rnd (r, 0.92f, 1.0f);
        }
        if (growl)
        {
            CatVoice v; v.size = 1.6f; v.rough = rnd (r, 0.3f, 0.6f); v.jitter = 0.04f; v.shimmer = 0.2f; v.breath = 0.3f;
            const float base = rnd (r, 70, 110) * pitchMul;
            v.pitch = { { 0, base }, { 0.5f, base * 1.1f }, { 1, base * 0.9f } };
            v.vowels = { { 0, fO }, { 1, fU } };
            v.nasalUntil = 0.02f; v.attack = 0.15f; v.decayPow = 0.5f;
            renderCatVoice (v, L, R, n, sr, r, 1.3f);
        }
    }

    // ---- a glitch: random little pieces, cut hard, sometimes repeated like a stuck CD ----
    void renderGlitch (float* L, float* R, int n, double sr, juce::Random& r)
    {
        int pos = 0;
        while (pos < n)
        {
            const int len = juce::jmin (n - pos, (int) (sr * rndExp (r, 0.01f, 0.12f)));
            Layer l; l.wave = r.nextInt (9); l.f0 = rndExp (r, 60, 5000); l.f1 = l.f0 * rndExp (r, 0.3f, 3.0f);
            l.att = 0.01f; l.decCurve = rnd (r, 0.2f, 2.0f); l.gain = r.nextFloat() < 0.2f ? 0.0f : rnd (r, 0.4f, 0.9f);
            l.pan0 = l.pan1 = rnd (r, -0.9f, 0.9f); l.jitter = rnd (r, 0, 1.5f);
            if (r.nextBool()) { l.filter = 1 + r.nextInt (3); l.cut0 = rndExp (r, 300, 8000); l.cut1 = rndExp (r, 300, 8000); l.reso = rnd (r, 0.3f, 0.8f); }
            renderLayer (l, L + pos, R + pos, len, sr, r);
            // stutter: repeat the piece a few times
            if (r.nextFloat() < 0.3f && pos + len * 4 < n)
                for (int rep = 1; rep < 2 + r.nextInt (4); ++rep)
                    for (int i = 0; i < len && pos + rep * len + i < n; ++i) { L[pos + rep * len + i] += L[pos + i]; R[pos + rep * len + i] += R[pos + i]; }
            pos += len;
        }
    }

    //==============================================================================
    // ---- the room: early reflections + a diffuse tail, slightly different left and right ----
    void addRoom (juce::AudioBuffer<float>& b, double sr, float amount, float size, juce::Random& r)
    {
        if (amount <= 0.001f) return;
        const int n = b.getNumSamples();
        std::vector<float> dry[2] { std::vector<float> (b.getReadPointer (0), b.getReadPointer (0) + n), std::vector<float> (b.getReadPointer (1), b.getReadPointer (1) + n) };
        static const int combMs[6] { 29, 31, 37, 41, 43, 47 }, apMs[3] { 5, 3, 2 };
        for (int ch = 0; ch < 2; ++ch)
        {
            float* x = b.getWritePointer (ch);
            const auto& in = dry[ch];
            std::vector<float> wet ((size_t) n, 0.0f);
            // early reflections: a few walls
            for (int e = 0; e < 6; ++e)
            {
                const int d = (int) (rnd (r, 4, 30) * (0.6f + size) * 0.001f * (float) sr);
                const float gn = rnd (r, 0.15f, 0.45f) * (r.nextBool() ? 1.0f : -1.0f);
                for (int i = d; i < n; ++i) wet[(size_t) i] += in[(size_t) (i - d)] * gn * 0.4f;
            }
            // the tail
            std::vector<float> tail ((size_t) n, 0.0f);
            for (int c = 0; c < 6; ++c)
            {
                const int len = juce::jmax (8, (int) ((float) combMs[c] * (1.0f + 0.05f * (float) ch + 0.01f * (float) c) * (0.8f + size * 1.8f) * 0.001f * (float) sr));
                std::vector<float> d ((size_t) len, 0.0f); int p = 0; float lp = 0;
                const float fb = 0.7f + size * 0.27f, damp = rnd (r, 0.3f, 0.6f);
                for (int i = 0; i < n; ++i)
                {
                    const float y = d[(size_t) p];
                    lp += (y - lp) * (1.0f - damp);
                    d[(size_t) p] = in[(size_t) i] + lp * fb;
                    if (++p >= len) p = 0;
                    tail[(size_t) i] += y * 0.16f;
                }
            }
            for (int a = 0; a < 3; ++a)
            {
                const int len = juce::jmax (4, (int) ((float) apMs[a] * (1.0f + 0.1f * (float) ch) * 0.001f * (float) sr));
                std::vector<float> d ((size_t) len, 0.0f); int p = 0;
                for (int i = 0; i < n; ++i)
                {
                    const float buf = d[(size_t) p], v = tail[(size_t) i];
                    d[(size_t) p] = v + buf * 0.6f; tail[(size_t) i] = buf - v * 0.6f;
                    if (++p >= len) p = 0;
                }
            }
            for (int i = 0; i < n; ++i) x[i] = in[(size_t) i] * (1.0f - amount * 0.35f) + (wet[(size_t) i] + tail[(size_t) i]) * amount;
        }
    }

    // ---- the analogue end: wow and flutter, tape saturation, a breath of hiss ----
    void analogue (juce::AudioBuffer<float>& b, double sr, juce::Random& r, float amount)
    {
        if (amount <= 0.001f) return;
        const int n = b.getNumSamples();
        const float wowRate = rnd (r, 0.3f, 0.9f), flutRate = rnd (r, 5, 9);
        const float depth = (0.0006f + 0.0015f * amount) * (float) sr;   // samples of delay modulation
        const int maxD = (int) (depth * 3) + 8;
        const float drive = 1.0f + amount * rnd (r, 0.8f, 2.0f), bias = rnd (r, 0.05f, 0.15f);
        const float norm = 1.0f / std::tanh (drive);
        for (int ch = 0; ch < 2; ++ch)
        {
            float* x = b.getWritePointer (ch);
            std::vector<float> src (x, x + n);
            const float phOff = ch * 0.13f;
            for (int i = 0; i < n; ++i)
            {
                const float t = (float) i / (float) sr;
                const float d = (float) maxD * 0.5f + depth * (std::sin (twoPi * (wowRate * t + phOff)) + 0.3f * std::sin (twoPi * flutRate * t));
                float rp = (float) i - d;
                float v = 0;
                if (rp >= 0) { const int i0 = (int) rp; const float fr = rp - (float) i0; v = src[(size_t) i0] + (src[(size_t) juce::jmin (n - 1, i0 + 1)] - src[(size_t) i0]) * fr; }
                v = (std::tanh (v * drive + bias) - std::tanh (bias)) * norm;          // asymmetric, like tape
                v += (r.nextFloat() * 2 - 1) * 0.0006f * amount;                       // the hiss of the tape
                x[i] = v;
            }
        }
    }

    float layerSecondsFor (int kind, juce::Random& r)
    {
        switch (kind)
        {
            case Riser: return rnd (r, 3, 8);
            case Downlifter: return rnd (r, 2, 5);
            case Whoosh: return rnd (r, 0.7f, 2.4f);
            case Impact: return rnd (r, 1.5f, 4.0f);
            case Sweep: return rnd (r, 2, 4);
            case Laser: return rnd (r, 0.15f, 0.7f);
            case Coin: return rnd (r, 0.35f, 0.8f);
            case Explosion: return rnd (r, 1.8f, 4.0f);
            case PowerUp: return rnd (r, 0.6f, 1.4f);
            case Jump: return rnd (r, 0.18f, 0.45f);
            case Beeps: return rnd (r, 0.5f, 1.8f);
            case Glitch: return rnd (r, 0.3f, 1.4f);
            case Wind: return rnd (r, 5, 10);
            case Drone: return rnd (r, 6, 12);
            case Metal: return rnd (r, 1.2f, 4.0f);
            case Space: return rnd (r, 2, 6);
            case Purr: return rnd (r, 2.5f, 5.0f);
            case Hiss: return rnd (r, 0.7f, 1.8f);
            default: return rndExp (r, 0.3f, 6.0f);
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

juce::StringArray realNames()
{
    return { "Cat", "Purr", "Horse", "Pig Squeal", "Pig Oink", "Pig Grunt", "Elephant", "Dog", "Voice", "Kick", "Gabber", "Hooves" };
}

namespace
{
    std::vector<float> realClip (int i)
    {
        struct C { const char* d; int n; };
        static const C clips[numReal] {
            { FxCatBank::real_cat_raw, FxCatBank::real_cat_rawSize }, { FxCatBank::real_purr_raw, FxCatBank::real_purr_rawSize },
            { FxCatBank::real_horse_raw, FxCatBank::real_horse_rawSize }, { FxCatBank::real_pig_raw, FxCatBank::real_pig_rawSize },
            { FxCatBank::real_oink_raw, FxCatBank::real_oink_rawSize }, { FxCatBank::real_grunt_raw, FxCatBank::real_grunt_rawSize },
            { FxCatBank::real_elephant_raw, FxCatBank::real_elephant_rawSize }, { FxCatBank::real_dog_raw, FxCatBank::real_dog_rawSize },
            { FxCatBank::real_voice_raw, FxCatBank::real_voice_rawSize }, { FxCatBank::real_kick_raw, FxCatBank::real_kick_rawSize },
            { FxCatBank::real_gabber_raw, FxCatBank::real_gabber_rawSize }, { FxCatBank::real_hooves_raw, FxCatBank::real_hooves_rawSize } };
        const auto& c = clips[juce::jlimit (0, numReal - 1, i)];
        const auto* d = reinterpret_cast<const int16_t*> (c.d);
        std::vector<float> v ((size_t) (c.n / 2));
        for (size_t k = 0; k < v.size(); ++k) v[k] = (float) d[k] / 32768.0f;
        return v;
    }

    /** The REAL part: a recording, pitched, stretched in time (pitch kept) and optionally chopped into grains.
        chop 0 with no stretch = the recording itself (transients intact). */
    std::vector<float> renderReal (const std::vector<float>& src, double srcRate, double sr, float pitchSemis, float stretch, float chop,
                                   float targetSeconds, juce::Random& r)
    {
        if (src.size() < 64) return {};
        const double ratio = std::pow (2.0, pitchSemis / 12.0) * srcRate / sr;        // source samples per output sample
        const double natural = (double) src.size() / ratio;                             // output length when just pitched
        const double outLen = targetSeconds > 0 ? targetSeconds * sr : natural * stretch;
        const int n = juce::jlimit (16, (int) (sr * 20), (int) outLen);
        std::vector<float> out ((size_t) n, 0.0f);
        auto read = [&src] (double p) { const int i0 = juce::jlimit (0, (int) src.size() - 2, (int) p); const float f = (float) (p - i0); return src[(size_t) i0] + (src[(size_t) i0 + 1] - src[(size_t) i0]) * f; };
        if (chop < 0.02f && std::abs (outLen / natural - 1.0) < 0.03)
        {
            for (int i = 0; i < n; ++i) { const double p = i * ratio; if (p >= (double) src.size() - 1) break; out[(size_t) i] = read (p); }
            return out;
        }
        // granular: grains follow the timeline (stretch) and, with chop, jump around, flip and detune
        const double timeScale = (double) src.size() / (double) n;                     // source position per output sample
        const int hop = juce::jmax (32, (int) (sr * (0.02 - 0.012 * chop)));
        for (int o = 0; o < n; o += hop)
        {
            const int gl = juce::jmax (64, (int) (sr * (0.085 * (1 - chop) + rnd (r, 0.015f, 0.12f) * chop)));
            const double gRatio = ratio * std::pow (2.0, gauss (r) * chop * 0.4);
            const double span = gl * gRatio;
            double p = (double) o * timeScale * (1.0 - chop) + chop * (double) r.nextFloat() * ((double) src.size() - span);
            p = juce::jlimit (0.0, juce::jmax (0.0, (double) src.size() - span - 2), p + (r.nextFloat() - 0.5f) * hop * ratio);
            const bool rev = r.nextFloat() < chop * 0.4f;
            const float amp = 1.0f - chop * 0.5f * r.nextFloat();
            for (int k = 0; k < gl && o + k < n; ++k)
            {
                const float w = 0.5f - 0.5f * std::cos (twoPi * (float) k / (float) gl);
                const double sp = rev ? p + span - k * gRatio : p + k * gRatio;
                out[(size_t) (o + k)] += read (sp) * w * amp * 0.5f;
            }
        }
        return out;
    }

    /** The production chain: weight (lows), air (highs), dirt (tape-like drive), punch (parallel compression). */
    void finish (juce::AudioBuffer<float>& b, double sr, float punch, float dirt, float weight, float air)
    {
        const int n = b.getNumSamples();
        const float gl = gOf (140, sr), gh = gOf (5500, sr);
        const float drive = 1.0f + dirt * 6.0f, norm = 1.0f / std::tanh (drive);
        const float att = std::exp (-1.0f / (0.002f * (float) sr)), rel = std::exp (-1.0f / (0.09f * (float) sr));
        for (int ch = 0; ch < 2; ++ch)
        {
            float* x = b.getWritePointer (ch);
            float l1 = 0, l2 = 0, h1 = 0, h2 = 0, env = 0;
            for (int i = 0; i < n; ++i)
            {
                float v = x[i];
                v += svfStep (v, gl, 1.0f, l1, l2, 1) * weight * 1.8f;
                v += svfStep (v, gh, 1.2f, h1, h2, 3) * air * 1.2f;
                if (dirt > 0.01f) v = (std::tanh (v * drive + 0.1f * dirt) - std::tanh (0.1f * dirt)) * norm;
                if (punch > 0.01f)
                {
                    const float a = std::abs (v);
                    env = a > env ? att * env + (1 - att) * a : rel * env + (1 - rel) * a;
                    const float thr = 0.08f;
                    const float gainC = env > thr ? (thr + (env - thr) / 10.0f) / env : 1.0f;
                    v = v + v * gainC * punch * 3.0f;       // the squashed copy, mixed in loud
                }
                x[i] = v;
            }
        }
    }
}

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
    t.setProperty ("realMix", realMix, nullptr); t.setProperty ("realSource", realSource, nullptr); t.setProperty ("realPitch", realPitch, nullptr);
    t.setProperty ("stretch", stretch, nullptr); t.setProperty ("chop", chop, nullptr);
    t.setProperty ("punch", punch, nullptr); t.setProperty ("dirt", dirt, nullptr); t.setProperty ("weight", weight, nullptr); t.setProperty ("air", air, nullptr);
    t.setProperty ("userSample", userSample, nullptr);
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
    r.realMix = (float) t.getProperty ("realMix", -1.0f); r.realSource = (int) t.getProperty ("realSource", -1); r.realPitch = (float) t.getProperty ("realPitch", 0.0f);
    r.stretch = (float) t.getProperty ("stretch", 1.0f); r.chop = (float) t.getProperty ("chop", -1.0f);
    r.punch = (float) t.getProperty ("punch", -1.0f); r.dirt = (float) t.getProperty ("dirt", -1.0f); r.weight = (float) t.getProperty ("weight", -1.0f); r.air = (float) t.getProperty ("air", -1.0f);
    r.userSample = t.getProperty ("userSample", "").toString();
    return r;
}

//==============================================================================
juce::AudioBuffer<float> render (const Recipe& rc, double sr, double bpm, const juce::AudioBuffer<float>* user, double userRate)
{
    juce::Random r (rc.seed);
    const int kind = rc.kind;
    float seconds = layerSecondsFor (kind, r);
    float room = 0.2f, roomSize = 0.5f, drive = 0.0f, crush = 0.0f, tape = rnd (r, 0.25f, 0.6f);
    std::vector<Layer> layers;
    std::vector<Grains> grains;
    enum Special { None, MeowS, PurrS, HissS, GlitchS } special = None;
    int meowType = 0; bool angry = false, growl = false;
    const float semis = std::pow (2.0f, rc.pitch / 12.0f);

    // pick 'count' different recipes out of 'pool' (each recipe adds one or more layers)
    auto pickSome = [&r] (int pool, int lo, int hi)
    {
        std::vector<int> ids; for (int i = 0; i < pool; ++i) ids.push_back (i);
        for (int i = pool - 1; i > 0; --i) std::swap (ids[(size_t) i], ids[(size_t) r.nextInt (i + 1)]);
        ids.resize ((size_t) juce::jmin (pool, lo + r.nextInt (hi - lo + 1)));
        return ids;
    };

    switch (kind)
    {
        case Riser:
        {
            const float root = rndExp (r, 70, 220);
            for (int id : pickSome (6, 2, 3))
            {
                Layer l; l.att = rnd (r, 0.9f, 0.99f); l.attCurve = rnd (r, 1.5f, 3.0f);
                switch (id)
                {
                    case 0: l.wave = r.nextBool() ? Layer::Noise : Layer::Pink; l.filter = 2; l.cut0 = rnd (r, 200, 600); l.cut1 = rnd (r, 6000, 13000); l.reso = rnd (r, 0.2f, 0.6f); l.gain = 0.6f; l.pan0 = -0.4f; l.pan1 = 0.4f; break;
                    case 1: l.wave = Layer::Super; l.f0 = root; l.f1 = root * rnd (r, 3, 8); l.curve = rnd (r, 1.2f, 2.2f); l.filter = 1; l.cut0 = 400; l.cut1 = rnd (r, 6000, 12000); l.detune = rnd (r, 0.2f, 0.5f); l.gain = 0.35f; break;
                    case 2: l.wave = Layer::Sine; l.f0 = root * 2; l.f1 = root * rnd (r, 8, 16); l.trem = rnd (r, 0.5f, 0.9f); l.tremRate = rnd (r, 3, 14); l.gain = 0.25f; break;
                    case 3: l.wave = Layer::Noise; l.filter = 3; l.cut0 = 3000; l.cut1 = 9000; l.attCurve = 4; l.gain = 0.5f; l.flutter = 0.3f; l.wanderRate = 20; break;   // a reversed cymbal
                    case 4: l.wave = Layer::FM; l.f0 = root; l.f1 = root * rnd (r, 2, 6); l.fmRatio = rnd (r, 1.0f, 3.5f); l.fm0 = 0; l.fm1 = rnd (r, 3, 8); l.gain = 0.3f; break;
                    default: l.wave = Layer::Saw; l.f0 = root * 0.5f; l.f1 = root * 0.5f; l.filter = 1; l.cut0 = 100; l.cut1 = 3000; l.reso = 0.7f; l.gain = 0.35f; l.trem = 0.4f; l.tremRate = rnd (r, 4, 16); break;
                }
                layers.push_back (l);
            }
            room = rnd (r, 0.25f, 0.5f); roomSize = 0.75f;
            break;
        }
        case Downlifter:
        {
            const float top = rndExp (r, 500, 1600);
            for (int id : pickSome (5, 2, 3))
            {
                Layer l; l.att = rnd (r, 0.005f, 0.03f); l.decCurve = rnd (r, 1.2f, 2.5f);
                switch (id)
                {
                    case 0: l.wave = Layer::Noise; l.filter = 2; l.cut0 = rnd (r, 6000, 12000); l.cut1 = rnd (r, 150, 400); l.reso = 0.35f; l.gain = 0.6f; l.pan0 = 0.5f; l.pan1 = -0.5f; break;
                    case 1: l.wave = Layer::Super; l.f0 = top; l.f1 = top / rnd (r, 6, 14); l.curve = 0.6f; l.gain = 0.3f; l.detune = 0.3f; break;
                    case 2: l.wave = Layer::Sine; l.f0 = top * 0.5f; l.f1 = 30; l.curve = 0.5f; l.gain = 0.5f; break;
                    case 3: l.wave = Layer::FM; l.f0 = top; l.f1 = top / 8; l.fmRatio = rnd (r, 1.4f, 3.0f); l.fm0 = 6; l.fm1 = 0; l.gain = 0.3f; break;
                    default: l.wave = Layer::Pink; l.filter = 1; l.cut0 = 8000; l.cut1 = 200; l.gain = 0.5f; l.trem = 0.5f; l.tremRate = rnd (r, 6, 14); break;
                }
                layers.push_back (l);
            }
            if (r.nextBool()) addTransient (layers, r, seconds, 0.6f);
            room = rnd (r, 0.35f, 0.6f); roomSize = 0.85f;
            break;
        }
        case Whoosh:
        {
            const float passAt = rnd (r, 0.45f, 0.65f);
            const float side = r.nextBool() ? 1.0f : -1.0f;
            for (int id : pickSome (4, 1, 3))
            {
                Layer l; l.att = passAt; l.attCurve = rnd (r, 1.8f, 3.0f); l.decCurve = rnd (r, 1.5f, 2.5f);
                l.pan0 = -0.9f * side; l.pan1 = 0.9f * side; l.cutPeakAt = passAt;
                switch (id)
                {
                    case 0: l.wave = Layer::Noise; l.filter = 2; l.cut0 = rnd (r, 300, 700); l.cut1 = rnd (r, 3000, 8000); l.reso = rnd (r, 0.3f, 0.6f); l.gain = 0.9f; break;
                    case 1: l.wave = Layer::Pink; l.filter = 1; l.cut0 = 400; l.cut1 = rnd (r, 5000, 12000); l.gain = 0.8f; break;
                    case 2: l.wave = Layer::Saw; l.f0 = rndExp (r, 120, 400); l.f1 = l.f0 * 0.75f; l.passAt = passAt; l.filter = 1; l.cut0 = 300; l.cut1 = 3000; l.gain = 0.25f; break;   // something with an engine
                    default: l.wave = Layer::Noise; l.filter = 3; l.cut0 = 2000; l.cut1 = 8000; l.gain = 0.35f; l.flutter = 0.5f; l.wanderRate = 30; break;               // the air tearing
                }
                layers.push_back (l);
            }
            room = rnd (r, 0.15f, 0.35f);
            break;
        }
        case Impact:
        {
            addTransient (layers, r, seconds, 1.0f);
            Layer sub; sub.wave = Layer::Sine; sub.f0 = rnd (r, 100, 170); sub.f1 = rnd (r, 28, 42); sub.curve = 0.25f; sub.att = 0.002f; sub.decCurve = rnd (r, 1.5f, 3.0f); sub.gain = 1.0f; sub.jitter = 0.05f; layers.push_back (sub);
            for (int id : pickSome (4, 1, 3))
            {
                Layer l; l.att = 0.002f;
                switch (id)
                {
                    case 0: l.wave = Layer::Noise; l.filter = 1; l.cut0 = rnd (r, 6000, 12000); l.cut1 = 250; l.decCurve = rnd (r, 4, 9); l.gain = 0.8f; break;
                    case 1: l.wave = Layer::FM; l.f0 = l.f1 = rnd (r, 60, 140); l.fmRatio = rnd (r, 1.41f, 3.7f); l.fm0 = rnd (r, 4, 9); l.fm1 = 0; l.decCurve = 4; l.gain = 0.4f; break;   // a metal body
                    case 2: l.wave = Layer::Brown; l.filter = 1; l.cut0 = 1500; l.cut1 = 120; l.decCurve = 1.5f; l.gain = 0.7f; break;                                                     // the rumble after
                    default: l.wave = Layer::Noise; l.filter = 2; l.cut0 = l.cut1 = rnd (r, 2000, 5000); l.reso = 0.5f; l.decCurve = 12; l.length = 0.3f; l.gain = 0.6f; break;           // a crack
                }
                layers.push_back (l);
            }
            room = rnd (r, 0.4f, 0.65f); roomSize = 0.9f; drive = rnd (r, 0.3f, 0.7f);
            break;
        }
        case Sweep:
        {
            const float root = rndExp (r, 45, 140);
            const bool down = r.nextFloat() < 0.35f;
            for (int id : pickSome (4, 1, 2))
            {
                Layer l; l.att = down ? 0.03f : rnd (r, 0.7f, 0.95f); l.attCurve = 0.8f; l.decCurve = down ? 1.2f : 2.0f;
                l.filter = 1; l.cut0 = down ? rnd (r, 7000, 13000) : rnd (r, 120, 250); l.cut1 = down ? rnd (r, 120, 250) : rnd (r, 7000, 13000); l.reso = rnd (r, 0.5f, 0.85f);
                switch (id)
                {
                    case 0: l.wave = Layer::Super; l.f0 = l.f1 = root; l.detune = rnd (r, 0.15f, 0.4f); l.gain = 0.55f; break;
                    case 1: l.wave = Layer::Saw; l.f0 = l.f1 = root * 0.5f; l.gain = 0.5f; break;
                    case 2: l.wave = Layer::Square; l.f0 = l.f1 = root; l.gain = 0.4f; l.filter = 2; break;
                    default: l.wave = Layer::Noise; l.gain = 0.35f; break;
                }
                layers.push_back (l);
            }
            room = rnd (r, 0.2f, 0.4f);
            break;
        }
        case Laser:
        {
            const int style = r.nextInt (4);
            Layer z; z.wave = style == 0 ? Layer::Square : style == 1 ? Layer::Saw : style == 2 ? Layer::FM : Layer::Sine;
            z.f0 = rndExp (r, 900, 4500); z.f1 = rndExp (r, 50, 350); z.curve = rnd (r, 0.15f, 0.6f);
            z.att = 0.003f; z.decCurve = rnd (r, 0.8f, 1.8f); z.gain = 0.6f; z.jitter = 0.3f; z.wanderRate = 40;
            z.fmRatio = rnd (r, 0.5f, 3.0f); z.fm0 = rnd (r, 2, 8); z.fm1 = 0;
            if (r.nextBool()) { z.vibDepth = rnd (r, 0.5f, 4); z.vibRate = rnd (r, 15, 70); }
            layers.push_back (z);
            if (r.nextBool()) { auto z2 = z; z2.wave = Layer::Sine; z2.f0 *= rnd (r, 1.4f, 2.1f); z2.f1 *= 1.5f; z2.gain = 0.3f; z2.start = rnd (r, 0, 0.1f); layers.push_back (z2); }
            if (r.nextBool()) { Layer n; n.wave = Layer::Noise; n.filter = 3; n.cut0 = n.cut1 = 3000; n.att = 0.001f; n.decCurve = 8; n.length = 0.25f; n.gain = 0.4f; layers.push_back (n); }   // the gun's crack
            room = rnd (r, 0.05f, 0.3f); crush = r.nextFloat() < 0.35f ? rnd (r, 0.3f, 0.7f) : 0;
            if (r.nextFloat() < 0.3f) seconds *= 1.5f, layers.back().trem = 0.9f, layers.back().tremRate = rnd (r, 10, 25);   // a burst
            break;
        }
        case Coin:
        {
            const int style = r.nextInt (3);
            Layer c; c.wave = style == 0 ? Layer::Square : style == 1 ? Layer::Tri : Layer::Sine; c.f0 = rndExp (r, 650, 1400);
            static const float jumps[3][3] { { 1.0f, 1.3348f, 1.3348f }, { 1.0f, 1.4983f, 2.0f }, { 1.0f, 1.2599f, 1.4983f } };
            const int j = r.nextInt (3);
            c.stepRatios = { jumps[j][0], jumps[j][1] }; if (r.nextBool()) c.stepRatios.push_back (jumps[j][2]);
            c.att = 0.002f; c.hold = rnd (r, 0.08f, 0.2f); c.decCurve = rnd (r, 1.2f, 2.5f); c.gain = 0.5f; c.jitter = 0.03f;
            layers.push_back (c);
            if (style == 2) { Layer b; b.wave = Layer::FM; b.f0 = b.f1 = c.f0 * 2; b.fmRatio = 3.5f; b.fm0 = 3; b.fm1 = 0; b.att = 0.001f; b.decCurve = 3; b.gain = 0.25f; layers.push_back (b); }   // a real coin's ring
            room = rnd (r, 0.05f, 0.25f); crush = style == 0 ? rnd (r, 0.2f, 0.5f) : 0;
            break;
        }
        case Explosion:
        {
            addTransient (layers, r, seconds, 1.0f);
            Layer n; n.wave = Layer::Noise; n.filter = 1; n.cut0 = rnd (r, 3000, 8000); n.cut1 = rnd (r, 120, 300); n.att = 0.003f; n.decCurve = rnd (r, 1.2f, 2.2f); n.gain = 0.9f; n.flutter = 0.35f; n.wanderRate = 25; layers.push_back (n);
            Layer b; b.wave = Layer::Sine; b.f0 = rnd (r, 60, 110); b.f1 = 26; b.curve = 0.3f; b.att = 0.003f; b.decCurve = 2; b.gain = 0.9f; layers.push_back (b);
            for (int id : pickSome (3, 1, 2))
            {
                Layer l;
                switch (id)
                {
                    case 0: l.wave = Layer::Brown; l.filter = 1; l.cut0 = 900; l.cut1 = 100; l.att = 0.08f; l.decCurve = 1.0f; l.gain = 0.7f; l.flutter = 0.6f; l.wanderRate = 12; break;   // the rolling rumble
                    case 1: l.wave = Layer::Noise; l.filter = 3; l.cut0 = l.cut1 = 2500; l.att = 0.1f; l.start = 0.1f; l.length = 0.6f; l.decCurve = 2; l.gain = 0.3f; l.flutter = 0.9f; l.wanderRate = 40; break;   // debris
                    default: l.wave = Layer::Pink; l.filter = 1; l.cut0 = 2000; l.cut1 = 200; l.att = 0.02f; l.trem = 0.5f; l.tremRate = rnd (r, 7, 16); l.gain = 0.5f; break;
                }
                layers.push_back (l);
            }
            room = rnd (r, 0.3f, 0.5f); roomSize = 0.85f; drive = rnd (r, 0.4f, 0.8f); crush = r.nextFloat() < 0.3f ? rnd (r, 0.3f, 0.6f) : 0;
            break;
        }
        case PowerUp:
        {
            Layer p; p.wave = r.nextBool() ? Layer::Square : Layer::Tri; p.f0 = rndExp (r, 180, 420);
            static const float scales[3][8] { { 1, 1.26f, 1.498f, 2, 2.52f, 2.997f, 4, 5.04f }, { 1, 1.122f, 1.26f, 1.498f, 1.682f, 2, 2.245f, 2.52f }, { 1, 1.335f, 1.782f, 2, 2.67f, 3.56f, 4, 5.34f } };
            const int sc = r.nextInt (3), steps = 5 + r.nextInt (4);
            for (int s = 0; s < steps; ++s) p.stepRatios.push_back (scales[sc][s]);
            p.att = 0.005f; p.hold = rnd (r, 0.5f, 0.8f); p.gain = 0.45f; p.vibDepth = rnd (r, 0.1f, 0.4f); p.vibRate = rnd (r, 8, 14); p.jitter = 0.03f;
            layers.push_back (p);
            if (r.nextBool()) { auto e = p; e.f0 *= 2.0f; e.wave = Layer::Sine; e.gain = 0.2f; e.start = 0.04f; layers.push_back (e); }   // an echo an octave up
            room = rnd (r, 0.1f, 0.3f); crush = rnd (r, 0.2f, 0.5f);
            break;
        }
        case Jump:
        {
            Layer j; j.wave = r.nextBool() ? Layer::Square : Layer::Tri; j.f0 = rndExp (r, 110, 260); j.f1 = j.f0 * rnd (r, 2.2f, 4.0f); j.curve = rnd (r, 0.35f, 0.7f);
            j.att = 0.004f; j.decCurve = rnd (r, 0.8f, 1.6f); j.gain = 0.5f; j.jitter = 0.05f; layers.push_back (j);
            if (r.nextFloat() < 0.3f) { Layer b; b.wave = Layer::Sine; b.f0 = 400; b.f1 = 80; b.curve = 0.3f; b.att = 0.002f; b.decCurve = 3; b.length = 0.4f; b.gain = 0.4f; layers.push_back (b); }   // a boing
            room = rnd (r, 0.02f, 0.15f); crush = rnd (r, 0.2f, 0.5f);
            break;
        }
        case Beeps:
        {
            Layer b; b.wave = r.nextBool() ? Layer::Sine : Layer::Square; b.f0 = rndExp (r, 400, 1800);
            const int steps = 4 + r.nextInt (12);
            for (int s = 0; s < steps; ++s) b.stepRatios.push_back (std::pow (2.0f, (float) (r.nextInt (25) - 12) / 12.0f));
            b.att = 0.01f; b.hold = 0.85f; b.trem = r.nextBool() ? 1.0f : 0.0f; b.tremRate = (float) steps / seconds * 2; b.gain = 0.4f; b.jitter = 0.02f;
            layers.push_back (b);
            if (r.nextBool()) { Layer h; h.wave = Layer::Noise; h.filter = 2; h.cut0 = h.cut1 = rnd (r, 1500, 4000); h.reso = 0.7f; h.att = 0.2f; h.hold = 0.6f; h.gain = 0.08f; layers.push_back (h); }   // the computer's hum
            room = rnd (r, 0.1f, 0.4f);
            break;
        }
        case Glitch: special = GlitchS; crush = rnd (r, 0.2f, 0.8f); room = rnd (r, 0, 0.2f); break;
        case Wind:
        {
            const int gusts = 2 + r.nextInt (2);
            for (int w = 0; w < gusts; ++w)
            {
                Layer n; n.wave = w == 0 ? Layer::Pink : Layer::Noise; n.filter = 2; n.cut0 = n.cut1 = rndExp (r, 250, 1800); n.reso = rnd (r, 0.6f, 0.9f);
                n.cutWander = rnd (r, 0.6f, 1.4f); n.wanderRate = rnd (r, 0.3f, 1.2f); n.flutter = rnd (r, 0.4f, 0.8f);
                n.att = rnd (r, 0.15f, 0.4f); n.hold = 0.3f; n.decCurve = 1; n.gain = 0.6f; n.pan0 = rnd (r, -0.8f, 0.8f); n.pan1 = rnd (r, -0.8f, 0.8f);
                layers.push_back (n);
            }
            if (r.nextBool()) { Layer whistle; whistle.wave = Layer::Noise; whistle.filter = 2; whistle.cut0 = whistle.cut1 = rnd (r, 1500, 3000); whistle.reso = 0.95f; whistle.cutWander = 0.4f; whistle.wanderRate = 0.5f; whistle.att = 0.3f; whistle.gain = 0.15f; whistle.flutter = 0.8f; layers.push_back (whistle); }
            room = rnd (r, 0.3f, 0.5f); roomSize = 0.9f;
            break;
        }
        case Drone:
        {
            const float root = rndExp (r, 38, 110);
            const float ratios[] { 1.0f, 1.498f, 2.0f, 0.5f, 2.997f };
            const int voices = 2 + r.nextInt (3);
            for (int d = 0; d < voices; ++d)
            {
                Layer l; l.wave = r.nextInt (3) == 0 ? Layer::Super : r.nextBool() ? Layer::Saw : Layer::Tri;
                l.f0 = l.f1 = root * ratios[d]; l.jitter = rnd (r, 0.08f, 0.25f); l.wanderRate = rnd (r, 0.2f, 1.0f);
                l.filter = 1; l.cut0 = l.cut1 = rnd (r, 250, 1400); l.reso = rnd (r, 0.2f, 0.5f); l.cutWander = rnd (r, 0.5f, 1.2f);
                l.att = rnd (r, 0.15f, 0.35f); l.hold = 0.4f; l.gain = 0.3f; l.pan0 = l.pan1 = rnd (r, -0.7f, 0.7f); l.flutter = 0.15f;
                layers.push_back (l);
            }
            if (r.nextBool()) { Layer t; t.wave = Layer::Brown; t.filter = 1; t.cut0 = t.cut1 = 300; t.att = 0.3f; t.gain = 0.3f; layers.push_back (t); }   // a room tone underneath
            room = rnd (r, 0.35f, 0.6f); roomSize = 0.9f; tape = rnd (r, 0.4f, 0.8f);
            break;
        }
        case Metal:
        {
            const int style = r.nextInt (3);
            Layer m; m.wave = Layer::FM; m.f0 = rndExp (r, 120, 700); m.f1 = m.f0 * rnd (r, 0.6f, 1.5f); m.fmRatio = rnd (r, 1.41f, 3.73f);
            m.fm0 = rnd (r, 3, 10); m.fm1 = rnd (r, 0.5f, 5); m.filter = 2; m.cut0 = rnd (r, 1200, 4000); m.cut1 = rnd (r, 500, 3000); m.reso = 0.5f;
            m.att = style == 0 ? 0.002f : rnd (r, 0.05f, 0.35f); m.decCurve = style == 0 ? 2.5f : 1.0f; m.gain = 0.55f; m.jitter = rnd (r, 0.2f, 1.0f); m.wanderRate = rnd (r, 3, 15);
            m.trem = style == 1 ? rnd (r, 0.3f, 0.8f) : 0; m.tremRate = rnd (r, 6, 35);
            layers.push_back (m);
            Layer s; s.wave = Layer::Noise; s.filter = 2; s.cut0 = rnd (r, 1800, 6000); s.cut1 = s.cut0 * rnd (r, 0.5f, 1.3f); s.reso = rnd (r, 0.7f, 0.9f);
            s.att = m.att; s.gain = 0.3f; s.flutter = 0.8f; s.wanderRate = rnd (r, 15, 45); layers.push_back (s);   // the scrape
            if (style == 0) addTransient (layers, r, seconds, 0.5f);
            room = rnd (r, 0.3f, 0.6f); roomSize = 0.8f;
            break;
        }
        case Space:
        {
            const int style = r.nextInt (3);
            Layer s; s.wave = Layer::Sine; s.f0 = rndExp (r, 250, 1500); s.f1 = s.f0 * rnd (r, 0.5f, 2.0f); s.vibDepth = rnd (r, 1, 8); s.vibRate = rnd (r, 0.4f, 9);
            s.att = rnd (r, 0.1f, 0.3f); s.hold = 0.4f; s.gain = 0.45f; s.pan0 = -0.7f; s.pan1 = 0.7f; s.jitter = 0.3f; layers.push_back (s);
            if (style != 1) { Layer f; f.wave = Layer::FM; f.f0 = s.f0 * 0.5f; f.f1 = s.f1 * 0.5f; f.fmRatio = rnd (r, 0.5f, 7); f.fm0 = 0; f.fm1 = rnd (r, 2, 7); f.att = 0.4f; f.gain = 0.3f; layers.push_back (f); }
            if (style != 0) { Layer d; d.wave = Layer::Noise; d.filter = 2; d.cut0 = 400; d.cut1 = 3000; d.reso = 0.9f; d.cutLfoRate = rnd (r, 0.2f, 2); d.cutLfoDepth = 1.5f; d.att = 0.3f; d.gain = 0.2f; layers.push_back (d); }   // radio static
            room = rnd (r, 0.5f, 0.75f); roomSize = 1.0f;
            break;
        }
        case Meow:
            seconds = meowLength (r, meowType); special = MeowS; room = rnd (r, 0.08f, 0.25f); roomSize = rnd (r, 0.2f, 0.5f);
            angry = meowType == 4 && r.nextBool(); tape = rnd (r, 0.1f, 0.3f);
            break;
        case Purr: special = PurrS; room = rnd (r, 0.05f, 0.15f); roomSize = 0.3f; tape = 0.2f; break;
        case Hiss: special = HissS; growl = r.nextFloat() < 0.45f; room = rnd (r, 0.05f, 0.2f); roomSize = 0.3f; tape = 0.15f; break;
        default: // Impossible: anything at all
        {
            const int count = 1 + r.nextInt (4);
            for (int l = 0; l < count; ++l)
            {
                Layer x; x.wave = r.nextInt (9); x.f0 = rndExp (r, 30, 5000); x.f1 = rndExp (r, 30, 5000); x.curve = rndExp (r, 0.2f, 4);
                if (r.nextFloat() < 0.3f) { const int st = 2 + r.nextInt (16); for (int s = 0; s < st; ++s) x.stepRatios.push_back (rndExp (r, 0.25f, 4)); }
                x.fmRatio = rndExp (r, 0.25f, 9); x.fm0 = rnd (r, 0, 10); x.fm1 = rnd (r, 0, 10);
                x.filter = r.nextInt (4); x.cut0 = rndExp (r, 100, 15000); x.cut1 = rndExp (r, 100, 15000); x.reso = rnd (r, 0, 0.9f);
                x.cutLfoRate = rndExp (r, 0.1f, 20); x.cutLfoDepth = r.nextBool() ? rnd (r, 0, 2) : 0;
                x.att = rnd (r, 0, 0.8f); x.hold = rnd (r, 0, 1 - x.att); x.attCurve = rndExp (r, 0.3f, 3); x.decCurve = rndExp (r, 0.3f, 4);
                x.vibRate = rndExp (r, 0.2f, 40); x.vibDepth = r.nextBool() ? rnd (r, 0, 12) : 0; x.trem = r.nextBool() ? rnd (r, 0, 1) : 0; x.tremRate = rndExp (r, 0.5f, 40);
                x.pan0 = rnd (r, -1, 1); x.pan1 = rnd (r, -1, 1); x.gain = rnd (r, 0.3f, 0.8f); x.detune = rnd (r, 0, 1);
                x.jitter = rndExp (r, 0.01f, 3.0f); x.flutter = rnd (r, 0, 0.8f); x.wanderRate = rndExp (r, 0.5f, 40); x.start = r.nextFloat() < 0.3f ? rnd (r, 0, 0.5f) : 0;
                layers.push_back (x);
            }
            if (r.nextFloat() < 0.4f) addTransient (layers, r, seconds, rnd (r, 0.3f, 1.0f));
            room = rnd (r, 0, 0.7f); roomSize = r.nextFloat(); drive = r.nextFloat() < 0.4f ? r.nextFloat() : 0; crush = r.nextFloat() < 0.3f ? r.nextFloat() : 0;
            tape = rnd (r, 0, 0.9f);
            break;
        }
    }

    // the dirt of real air: grains from the texture bank, chosen per kind
    {
        auto add = [&] (int b, float gainLo, float gainHi) -> Grains& { Grains g; g.bank = b; g.gain = rnd (r, gainLo, gainHi); grains.push_back (g); return grains.back(); };
        switch (kind)
        {
            case Riser: case Sweep:
            { auto& g = add (r.nextBool() ? BOdd : BVoice, 0.15f, 0.35f); g.att = 0.9f; g.hold = 0; g.pitch0 = 0.5f; g.pitch1 = rnd (r, 1.5f, 2.5f); g.density = rnd (r, 20, 80); g.sizeMax = 0.2f;
              g.filter = 2; g.cut0 = 400; g.cut1 = 6000; break; }
            case Downlifter:
            { auto& g = add (BOdd, 0.15f, 0.3f); g.att = 0.02f; g.hold = 0; g.decCurve = 1.5f; g.pitch0 = 2.0f; g.pitch1 = 0.4f; g.filter = 1; g.cut0 = 8000; g.cut1 = 300; break; }
            case Whoosh: case Wind:
            { auto& g = add (r.nextBool() ? BOdd : BRhythm, 0.12f, 0.3f); g.att = kind == Whoosh ? 0.5f : 0.3f; g.hold = 0.1f; g.decCurve = 2; g.sizeMin = 0.08f; g.sizeMax = 0.25f; g.density = 30;
              g.spread = 0.8f; g.filter = 2; g.cut0 = g.cut1 = rnd (r, 600, 3000); g.reso = 0.5f; break; }
            case Impact: case Explosion:
            { auto& h = add (BHit, 0.5f, 0.9f); h.slice = r.nextInt (7); h.pitch0 = h.pitch1 = rnd (r, 0.45f, 0.9f); h.spread = 0;
              auto& d = add (BRhythm, 0.2f, 0.45f); d.att = 0.01f; d.hold = 0.05f; d.decCurve = 1.5f; d.density = rnd (r, 40, 120); d.pitch0 = d.pitch1 = rnd (r, 0.4f, 0.9f); d.filter = 1; d.cut0 = 4000; d.cut1 = 300; break; }
            case Metal:
            { auto& g = add (BRhythm, 0.15f, 0.3f); g.pitch0 = g.pitch1 = rnd (r, 1.5f, 3.0f); g.filter = 2; g.cut0 = g.cut1 = 3000; g.reso = 0.8f; break; }
            case Drone: case Space:
            { auto& g = add (BVoice, 0.15f, 0.35f); g.att = 0.3f; g.hold = 0.4f; g.pitch0 = g.pitch1 = rnd (r, 0.25f, 0.6f); g.sizeMin = 0.15f; g.sizeMax = 0.4f; g.density = 25; g.reverse = 0.5f;
              g.filter = 1; g.cut0 = g.cut1 = rnd (r, 800, 2500); break; }   // creatures far away
            case Glitch: case Impossible:
            { for (int i = 0; i < 1 + r.nextInt (2); ++i) { auto& g = add (r.nextInt (numBanks), 0.2f, 0.6f); g.density = rndExp (r, 10, 200); g.sizeMin = 0.01f; g.sizeMax = rndExp (r, 0.02f, 0.3f);
                  g.pitch0 = rndExp (r, 0.3f, 3); g.pitch1 = rndExp (r, 0.3f, 3); g.spread = rnd (r, 0, 1.5f); g.att = rnd (r, 0, 0.5f); g.hold = rnd (r, 0, 0.5f); } break; }
            case Meow:
            { auto& g = add (BVoice, 0.12f, 0.28f); g.att = 0.08f; g.hold = 0.3f; g.decCurve = 0.8f; g.pitch0 = rnd (r, 1.0f, 1.4f); g.pitch1 = g.pitch0 * rnd (r, 0.7f, 0.9f); g.density = rnd (r, 40, 90);
              g.sizeMin = 0.02f; g.sizeMax = 0.06f; g.spread = 0.25f; g.filter = 2; g.cut0 = 1500; g.cut1 = 900; g.reso = 0.3f; g.pan = 0.2f; break; }
            case Purr:
            { auto& g = add (BPurr, 0.45f, 0.75f); g.att = 0.1f; g.hold = 0.75f; g.density = 25; g.sizeMin = 0.08f; g.sizeMax = 0.2f; g.spread = 0.15f; g.reverse = 0.2f; g.pan = 0.2f; break; }
            case Hiss:
            { if (growl) { auto& g = add (BVoice, 0.2f, 0.4f); g.pitch0 = g.pitch1 = rnd (r, 0.3f, 0.55f); g.att = 0.15f; g.hold = 0.4f; g.density = 50; g.filter = 1; g.cut0 = g.cut1 = 1200; } break; }
            default: break;   // the game sounds stay clean and synthetic, like real game sounds
        }
    }

    // REAL defaults for this kind: which recording, how much of it, how chopped; FINISH defaults
    int dSrc = 9; float dMix = 0, dChop = 0, dPitch = 0, dPunch = 0.3f, dDirt = 0.2f, dWeight = 0.3f, dAir = 0.3f; bool fit = false; int shape = 0;   // shape 1 rise, 2 fall, 3 swell
    {
        auto pick = [&r] (std::initializer_list<int> l) { return *(l.begin() + r.nextInt ((int) l.size())); };
        switch (kind)
        {
            case Riser:      dSrc = pick ({ 8, 10, 2 }); dMix = 0.35f; dChop = 0.5f; fit = true; shape = 1; break;
            case Downlifter: dSrc = pick ({ 6, 2 }); dMix = 0.35f; dChop = 0.4f; dPitch = -5; fit = true; shape = 2; break;
            case Whoosh:     dSrc = pick ({ 8, 11 }); dMix = 0.3f; dChop = 0.8f; fit = true; shape = 3; break;
            case Impact:     dSrc = 9; dMix = 0.55f; dPitch = rnd (r, -10, -4); dPunch = 0.7f; dWeight = 0.7f; break;
            case Sweep:      dSrc = 10; dMix = 0.3f; dChop = 0.3f; fit = true; shape = 1; break;
            case Explosion:  dSrc = pick ({ 9, 10 }); dMix = 0.45f; dPitch = rnd (r, -14, -8); dPunch = 0.6f; dDirt = 0.6f; dWeight = 0.7f; break;
            case Laser: case Coin: case PowerUp: case Jump: case Beeps: dSrc = pick ({ 7, 4 }); dMix = 0; dChop = 0.3f; dWeight = 0.1f; break;
            case Glitch:     dSrc = r.nextInt (numReal); dMix = 0.5f; dChop = 0.9f; dDirt = 0.4f; break;
            case Wind:       dSrc = pick ({ 8, 1 }); dMix = 0.35f; dChop = 1.0f; dPitch = -12; fit = true; shape = 3; break;
            case Drone:      dSrc = pick ({ 6, 2, 8 }); dMix = 0.4f; dChop = 0.3f; dPitch = rnd (r, -19, -12); fit = true; shape = 3; dWeight = 0.5f; break;
            case Metal:      dSrc = 10; dMix = 0.3f; dChop = 0.6f; dPitch = 5; fit = true; break;
            case Space:      dSrc = 8; dMix = 0.3f; dChop = 0.7f; dPitch = -5; fit = true; shape = 3; break;
            case Meow:       dSrc = 0; dMix = 0.65f; dPitch = rnd (r, -3, 4); dPunch = 0.2f; break;
            case Purr:       dSrc = 1; dMix = 0.7f; dChop = 0.1f; fit = true; dWeight = 0.5f; break;
            case Hiss:       dSrc = pick ({ 7, 3 }); dMix = 0.25f; dChop = 0.7f; dPitch = 5; break;
            default:         dSrc = r.nextInt (numReal); dMix = rnd (r, 0, 0.7f); dChop = r.nextFloat(); dPitch = rnd (r, -24, 12); fit = r.nextBool(); shape = r.nextInt (4);
                             dPunch = r.nextFloat(); dDirt = r.nextFloat(); dWeight = r.nextFloat(); dAir = r.nextFloat(); break;
        }
    }
    const int realSrc = rc.realSource >= 0 ? rc.realSource : dSrc;
    const float realMix = rc.realMix >= 0 ? rc.realMix : dMix;
    const float chopAmt = rc.chop >= 0 ? rc.chop : dChop;

    // the tweaks
    if (rc.sync && isTransition (kind) && bpm > 20.0) seconds = (float) (rc.bars * 4 * 60.0 / bpm);
    else seconds *= juce::jlimit (0.25f, 4.0f, rc.length);
    if (rc.space >= 0.0f) room = rc.space;
    const float toneMul = std::pow (2.0f, rc.tone * 2.0f);
    for (auto& l : layers)
    {
        l.f0 *= semis; l.f1 *= semis;
        if (l.filter == 1 || l.filter == 2) { l.cut0 *= toneMul; l.cut1 *= toneMul; }
    }
    for (auto& g : grains)
    {
        g.pitch0 *= semis; g.pitch1 *= semis;
        if (g.filter == 1 || g.filter == 2) { g.cut0 *= toneMul; g.cut1 *= toneMul; }
    }
    const float tail = room > 0.02f ? 0.4f + roomSize * 1.4f : 0.05f;
    const int body = juce::jmax (16, (int) (seconds * sr));
    int n = body + (int) (tail * sr);

    // render
    juce::AudioBuffer<float> out (2, n);
    out.clear();
    float* L = out.getWritePointer (0); float* R = out.getWritePointer (1);
    juce::Random lr (rc.seed * 7919 + 13);
    if (special == MeowS)        renderMeow (L, R, body, sr, lr, meowType, semis, angry);
    else if (special == PurrS)   renderPurr (L, R, body, sr, lr, semis);
    else if (special == HissS)   renderHiss (L, R, body, sr, lr, semis, growl);
    else if (special == GlitchS) renderGlitch (L, R, body, sr / semis, lr);
    for (auto& l : layers) renderLayer (l, L, R, body, sr, lr);
    for (auto& g : grains) renderGrains (g, L, R, body, sr, lr);

    // grit: drive + bit crush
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
        const float g = gOf (5000.0f * toneMul, sr);
        for (int ch = 0; ch < 2; ++ch) { float s1 = 0, s2 = 0; float* x = out.getWritePointer (ch); for (int i = 0; i < n; ++i) x[i] = svfStep (x[i], g, 1.4f, s1, s2, 1); }
    }
    // gentle edges so nothing clicks
    const int fadeIn = juce::jmin (body / 4, (int) (0.0015 * sr)), fadeOut = juce::jmin (body / 4, (int) (0.012 * sr));
    for (int ch = 0; ch < 2; ++ch)
    {
        float* x = out.getWritePointer (ch);
        for (int i = 0; i < fadeIn; ++i) x[i] *= (float) i / (float) fadeIn;
        for (int i = 0; i < fadeOut; ++i) x[body - 1 - i] *= (float) i / (float) fadeOut;
        for (int i = body; i < n; ++i) x[i] = 0;
    }
    { const float pk = juce::jmax (out.getMagnitude (0, 0, n), out.getMagnitude (1, 0, n)); if (pk > 1e-6f) out.applyGain (0.7f / pk); }

    // REAL: the recording, then the blend
    if (realMix > 0.005f)
    {
        std::vector<float> src; double srcRate = bankRate;
        if (realSrc >= numReal && user != nullptr && user->getNumSamples() > 64)
        {
            src.assign ((size_t) user->getNumSamples(), 0.0f);
            for (int ch = 0; ch < user->getNumChannels(); ++ch) for (int i = 0; i < user->getNumSamples(); ++i) src[(size_t) i] += user->getSample (ch, i) / (float) user->getNumChannels();
            srcRate = userRate;
        }
        else src = realClip (juce::jmin (realSrc, numReal - 1));
        juce::Random rr (rc.seed * 131 + 3);
        auto real = renderReal (src, srcRate, sr, dPitch + rc.realPitch + rc.pitch, juce::jlimit (0.25f, 4.0f, rc.stretch), chopAmt, fit ? seconds * juce::jlimit (0.25f, 4.0f, rc.stretch) : 0.0f, rr);
        const int rn = (int) real.size();
        if (rn > 0)
        {
            for (int i = 0; i < rn; ++i)
            {
                const float u = (float) i / (float) rn;
                const float e = shape == 1 ? u * u : shape == 2 ? (1 - u) * (1 - u) : shape == 3 ? std::sin (pi * u) : 1.0f;
                real[(size_t) i] *= e;
            }
            float pk = 0; for (auto v : real) pk = juce::jmax (pk, std::abs (v));
            if (pk > 1e-6f) for (auto& v : real) v *= 0.7f / pk;
            const int len = juce::jmax (n, rn + (int) (tail * sr));
            juce::AudioBuffer<float> mixed (2, len); mixed.clear();
            const float gs = std::cos (realMix * 0.5f * pi), gr = std::sin (realMix * 0.5f * pi);   // equal power
            for (int ch = 0; ch < 2; ++ch)
            {
                mixed.addFrom (ch, 0, out, ch, 0, n, gs);
                const float side = ch == 0 ? 1.0f : 0.93f;
                const int haas = ch == 0 ? 0 : (int) (0.0006 * sr);
                for (int i = 0; i < rn && i + haas < len; ++i) mixed.addSample (ch, i + haas, real[(size_t) i] * gr * side);
            }
            out = std::move (mixed);
            n = len;
        }
    }
    finish (out, sr, rc.punch >= 0 ? rc.punch : dPunch, rc.dirt >= 0 ? rc.dirt : dDirt, rc.weight >= 0 ? rc.weight : dWeight, rc.air >= 0 ? rc.air : dAir);
    { const float pk = juce::jmax (out.getMagnitude (0, 0, n), out.getMagnitude (1, 0, n)); if (pk > 1e-6f) out.applyGain (0.7f / pk); }
    juce::Random fxr (rc.seed * 31 + 7);
    addRoom (out, sr, room, roomSize, fxr);
    analogue (out, sr, fxr, tape);
    if (rc.reverse) for (int ch = 0; ch < 2; ++ch) { float* x = out.getWritePointer (ch); std::reverse (x, x + n); }
    {
        const int f = juce::jmin (n / 3, (int) (0.3 * sr));
        for (int ch = 0; ch < 2; ++ch) { float* x = out.getWritePointer (ch); for (int i = 0; i < f; ++i) x[n - 1 - i] *= (float) i / (float) f; }
    }
    // loudness: peak to -1 dBFS
    const float peak = juce::jmax (out.getMagnitude (0, 0, n), out.getMagnitude (1, 0, n));
    if (peak > 1.0e-6f) out.applyGain (juce::jmin (31.6f, 0.89f / peak));
    return out;
}
}
