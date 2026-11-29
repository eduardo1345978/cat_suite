#include "MasterDsp.h"
#include <juce_dsp/juce_dsp.h>
#include <complex>

using namespace juce;

namespace master
{
namespace
{
constexpr double pi = MathConstants<double>::pi;
inline float db2g (float db) { return std::pow (10.0f, db * 0.05f); }
inline float g2db (float g) { return 20.0f * std::log10 (jmax (1.0e-9f, g)); }

void norm (Biquad& q, double b0, double b1, double b2, double a0, double a1, double a2)
{
    q.b0 = b0 / a0; q.b1 = b1 / a0; q.b2 = b2 / a0; q.a1 = a1 / a0; q.a2 = a2 / a0;
}
}

//==============================================================================
void Biquad::setPeak (double sr, double f, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
    norm (*this, 1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}
void Biquad::setLowShelf (double sr, double f, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q), s = 2 * std::sqrt (A) * al;
    norm (*this, A * ((A + 1) - (A - 1) * c + s), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - s),
          (A + 1) + (A - 1) * c + s, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - s);
}
void Biquad::setHighShelf (double sr, double f, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q), s = 2 * std::sqrt (A) * al;
    norm (*this, A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
          (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s);
}
void Biquad::setHighPass (double sr, double f, double q)
{
    const double w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
    norm (*this, (1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
}
void Biquad::setLowPass (double sr, double f, double q)
{
    const double w = 2 * pi * f / sr, c = std::cos (w), al = std::sin (w) / (2 * q);
    norm (*this, (1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
}
double Biquad::magnitude (double sr, double f) const
{
    const std::complex<double> z = std::polar (1.0, -2 * pi * f / sr), z2 = z * z;
    return std::abs ((b0 + b1 * z + b2 * z2) / (1.0 + a1 * z + a2 * z2));
}

float interPeak (float x0, float x1, float x2, float x3)
{
    // a Catmull-Rom curve through the samples, looked at in 3 places between x1 and x2: the peak a DAC would make
    float m = jmax (std::abs (x1), std::abs (x2));
    for (float t : { 0.25f, 0.5f, 0.75f })
    {
        const float t2 = t * t, t3 = t2 * t;
        const float v = 0.5f * ((2.0f * x1) + (-x0 + x2) * t + (2.0f * x0 - 5.0f * x1 + 4.0f * x2 - x3) * t2 + (-x0 + 3.0f * x1 - 3.0f * x2 + x3) * t3);
        m = jmax (m, std::abs (v));
    }
    return m;
}

//==============================================================================
void LoudnessMeter::prepare (double sampleRate)
{
    sr = sampleRate;
    // K-weighting (BS.1770): a +4 dB shelf above ~1.7 kHz (how the head hears) and a low cut at 38 Hz,
    // designed for any sample rate the way the standard's 48 kHz filters are (as in libebur128)
    {
        const double G = 3.999843853973347, Q = 0.7071752369554196, fc = 1681.974450955533;
        const double K = std::tan (pi * fc / sr), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        for (auto* b : { &kl1, &kr1 })
        {
            b->b0 = (Vh + Vb * K / Q + K * K) / a0; b->b1 = 2.0 * (K * K - Vh) / a0; b->b2 = (Vh - Vb * K / Q + K * K) / a0;
            b->a1 = 2.0 * (K * K - 1.0) / a0; b->a2 = (1.0 - K / Q + K * K) / a0;
        }
    }
    {
        const double Q = 0.5003270373253953, fc = 38.13547087613982;
        const double K = std::tan (pi * fc / sr), a0 = 1.0 + K / Q + K * K;
        for (auto* b : { &kl2, &kr2 }) { b->b0 = 1.0; b->b1 = -2.0; b->b2 = 1.0; b->a1 = 2.0 * (K * K - 1.0) / a0; b->a2 = (1.0 - K / Q + K * K) / a0; }
    }
    subLen = jmax (1, (int) (sr / 10.0));
    reset();
}

void LoudnessMeter::reset()
{
    for (auto* b : { &kl1, &kl2, &kr1, &kr2 }) b->reset();
    subCount = 0; subSum = 0.0; subs.fill (0.0); subPos = 0; subsFilled = 0;
    for (auto& h : hist) h.store (0, std::memory_order_relaxed);
    mom = -100.0f; st = -100.0f; tp = 0.0f;
}

void LoudnessMeter::process (const float* l, const float* r, int n)
{
    for (int i = 0; i < n; ++i)
    {
        const float a = kl2.process (kl1.process (l[i])), b = kr2.process (kr1.process (r[i]));
        subSum += (double) a * a + (double) b * b;
        if (++subCount >= subLen)
        {
            subs[(size_t) subPos] = subSum / subLen;
            subPos = (subPos + 1) % 30; subsFilled = jmin (30, subsFilled + 1);
            subSum = 0.0; subCount = 0;
            auto meanOf = [this] (int count)
            {
                double s = 0.0;
                for (int k = 1; k <= count; ++k) s += subs[(size_t) ((subPos - k + 30) % 30)];
                return s / count;
            };
            if (subsFilled >= 4)
            {
                const double ms = meanOf (4);
                const float L = ms > 1e-12 ? (float) (-0.691 + 10.0 * std::log10 (ms)) : -100.0f;
                mom = L;
                if (L > -70.0f)       // a 400 ms block (every 100 ms, so they overlap 75 %) for the integrated loudness
                {
                    const int bin = jlimit (0, bins - 1, (int) ((L + 70.0f) * 10.0f));
                    hist[(size_t) bin].fetch_add (1, std::memory_order_relaxed);
                }
            }
            if (subsFilled >= 30) { const double ms = meanOf (30); st = ms > 1e-12 ? (float) (-0.691 + 10.0 * std::log10 (ms)) : -100.0f; }
        }
    }
}

float LoudnessMeter::integrated() const
{
    // the gating: forget the silent parts (< -70), then the parts 10 LU under the average - what is left is "the song"
    auto blockPower = [] (int bin) { const double L = -70.0 + (bin + 0.5) * 0.1; return std::pow (10.0, (L + 0.691) / 10.0); };
    double sum = 0.0; long long cnt = 0;
    std::array<int, bins> h;
    for (int b = 0; b < bins; ++b) h[(size_t) b] = hist[(size_t) b].load (std::memory_order_relaxed);
    for (int b = 0; b < bins; ++b) { sum += h[(size_t) b] * blockPower (b); cnt += h[(size_t) b]; }
    if (cnt == 0) return -100.0f;
    const double rel = -0.691 + 10.0 * std::log10 (sum / cnt) - 10.0;
    sum = 0.0; cnt = 0;
    for (int b = 0; b < bins; ++b)
        if (-70.0 + (b + 0.5) * 0.1 > rel) { sum += h[(size_t) b] * blockPower (b); cnt += h[(size_t) b]; }
    return cnt == 0 ? -100.0f : (float) (-0.691 + 10.0 * std::log10 (sum / cnt));
}

//==============================================================================
void Chain::prepare (double sampleRate, int)
{
    sr = sampleRate;
    look = jmax (8, (int) (sr * 0.0015));
    dl.assign ((size_t) look, 0.0f); dr.assign ((size_t) look, 0.0f);
    boxBuf.assign ((size_t) look, 1.0f);
    qcap = look + 4;
    qi.assign ((size_t) qcap, 0); qv.assign ((size_t) qcap, 1.0f);
    reset();
}

void Chain::reset()
{
    for (auto& b : eqL) b.reset();
    for (auto& b : eqR) b.reset();
    for (auto* x : { &lp1L, &lp1R, &hp1L, &hp1R, &lp2L, &lp2R, &hp2L, &hp2R, &apLpL, &apLpR, &apHpL, &apHpR, &sideLpL }) x->reset();
    env.fill (0.0f);
    std::fill (dl.begin(), dl.end(), 0.0f); std::fill (dr.begin(), dr.end(), 0.0f);
    std::fill (boxBuf.begin(), boxBuf.end(), 1.0f);
    boxSum = (double) look; boxPos = 0; dpos = 0; sampleIndex = 0; relGain = 1.0f;
    qh = 0; qn = 0;
    histL.fill (0.0f); histR.fill (0.0f);
    first = true;
}

void Chain::eqFilters (double sr, const ChainSettings& s, std::array<Biquad, 6>& f)
{
    const float a = s.amount;
    f[0].setHighPass (sr, s.hpFreq, 0.7071);
    f[1].setLowShelf (sr, s.lsFreq, 0.7071, s.lsGain * a);
    f[2].setPeak (sr, s.b1Freq, 0.8, s.b1Gain * a);
    f[3].setPeak (sr, s.b2Freq, 0.8, s.b2Gain * a);
    f[4].setPeak (sr, s.b3Freq, 0.8, s.b3Gain * a);
    f[5].setHighShelf (sr, s.hsFreq, 0.7071, s.hsGain * a);
}

void Chain::updateFilters (const ChainSettings& s)
{
    // (the coefficients change, the filter memories stay - so turning a knob does not click)
    std::array<Biquad, 6> f;
    eqFilters (sr, s, f);
    for (size_t i = 0; i < 6; ++i)
    {
        for (auto* q : { &eqL[i], &eqR[i] }) { q->b0 = f[i].b0; q->b1 = f[i].b1; q->b2 = f[i].b2; q->a1 = f[i].a1; q->a2 = f[i].a2; }
    }
    auto lr = [this] (LR4& x, double fc, bool high)
    {
        if (high) { x.a.setHighPass (sr, fc, 0.70710678); x.b.setHighPass (sr, fc, 0.70710678); }
        else { x.a.setLowPass (sr, fc, 0.70710678); x.b.setLowPass (sr, fc, 0.70710678); }
    };
    const double x1 = jlimit (40.0, 1000.0, (double) s.xLow), x2 = jlimit (x1 * 2.0, 12000.0, (double) s.xHigh);
    lr (lp1L, x1, false); lr (lp1R, x1, false); lr (hp1L, x1, true); lr (hp1R, x1, true);
    lr (lp2L, x2, false); lr (lp2R, x2, false); lr (hp2L, x2, true); lr (hp2R, x2, true);
    lr (apLpL, x2, false); lr (apLpR, x2, false); lr (apHpL, x2, true); lr (apHpR, x2, true);
    lr (sideLpL, jmax (20.0, (double) s.monoBass), false);
}

void Chain::process (float* L, float* R, int n, const ChainSettings& s)
{
    updateFilters (s);
    const float a = s.amount;
    // compressor timing: lows slower, highs faster; SPEED makes them all faster
    const float sp = 1.6f - s.speed * 1.2f;
    const float attMs[3] = { 30.0f * sp, 15.0f * sp, 6.0f * sp }, relMs[3] = { 260.0f * sp, 180.0f * sp, 110.0f * sp };
    float att[3], rel[3];
    for (int b = 0; b < 3; ++b) { att[b] = 1.0f - std::exp (-1.0f / (attMs[b] * 0.001f * (float) sr)); rel[b] = 1.0f - std::exp (-1.0f / (relMs[b] * 0.001f * (float) sr)); }
    const float th[3] = { s.thLow, s.thMid, s.thHigh };
    const float ratio = jmax (1.0f, s.ratio), slope = 1.0f - 1.0f / ratio, knee = 6.0f;
    float maxGr[3] = { 0, 0, 0 };
    const float m = jlimit (0.0f, 1.0f, s.sat * a), satG = 1.0f + 3.0f * m;
    const float width = 1.0f + (s.width - 1.0f) * a;
    const float drive = db2g (s.gainDb), ceil = db2g (jmin (0.0f, s.ceilingDb));
    const float relCoef = 1.0f - std::exp (-1.0f / ((0.03f + s.release * 0.3f) * (float) sr));
    float minG = 1.0f;

    for (int i = 0; i < n; ++i)
    {
        float l = L[i], r = R[i];
        if (s.eqOn) for (size_t k = 0; k < 6; ++k) { l = eqL[k].process (l); r = eqR[k].process (r); }

        if (s.dynOn)
        {
            // three bands (Linkwitz-Riley crossovers: added back together they are flat)
            const float loL = lp1L.process (l), loR = lp1R.process (r);
            const float restL = hp1L.process (l), restR = hp1R.process (r);
            float midL = lp2L.process (restL), midR = lp2R.process (restR);
            float hiL = hp2L.process (restL), hiR = hp2R.process (restR);
            // the low band goes through the same 2nd crossover (as an all-pass) so its phase matches the others
            float lowL = apLpL.process (loL) + apHpL.process (loL), lowR = apLpR.process (loR) + apHpR.process (loR);
            float* bl[3] = { &lowL, &midL, &hiL };
            float* br[3] = { &lowR, &midR, &hiR };
            for (int b = 0; b < 3; ++b)
            {
                const float lev = jmax (std::abs (*bl[b]), std::abs (*br[b]));       // both sides together (the picture stays in place)
                env[(size_t) b] += (lev - env[(size_t) b]) * (lev > env[(size_t) b] ? att[b] : rel[b]);
                const float over = g2db (env[(size_t) b]) - th[b];
                float gr = 0.0f;
                if (over > knee * 0.5f) gr = over * slope;
                else if (over > -knee * 0.5f) gr = slope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
                gr *= a;
                maxGr[b] = jmax (maxGr[b], gr);
                const float g = db2g (-gr);
                *bl[b] *= g; *br[b] *= g;
            }
            l = lowL + midL + hiL; r = lowR + midR + hiR;
        }

        if (s.satOn && m > 0.0005f)
        {
            l = (1.0f - m) * l + m * std::tanh (satG * l) / satG;
            r = (1.0f - m) * r + m * std::tanh (satG * r) / satG;
        }

        if (s.stereoOn)
        {
            const float mid = 0.5f * (l + r);
            float side = 0.5f * (l - r);
            if (s.monoBass > 20.0f) side -= sideLpL.process (side);     // the lows of the sides go: the bass is in the middle
            side *= width;
            l = mid + side; r = mid - side;
        }

        // the limiter
        l *= drive; r *= drive;
        histL = { histL[1], histL[2], histL[3], l };
        histR = { histR[1], histR[2], histR[3], r };
        const float pk = jmax (interPeak (histL[0], histL[1], histL[2], histL[3]), interPeak (histR[0], histR[1], histR[2], histR[3]), std::abs (l), std::abs (r));
        const float need = (s.limOn && pk > ceil) ? ceil / pk : 1.0f;
        // the smallest gain needed anywhere in the next 1.5 ms ...
        while (qn > 0 && qv[(size_t) ((qh + qn - 1) % qcap)] >= need) --qn;
        qv[(size_t) ((qh + qn) % qcap)] = need; qi[(size_t) ((qh + qn) % qcap)] = sampleIndex; ++qn;
        while (qn > 0 && qi[(size_t) qh] <= sampleIndex - (look + 1)) { qh = (qh + 1) % qcap; --qn; }
        const float winMin = qv[(size_t) qh];
        // ... let go slowly (RELEASE), and glide down smoothly over the look-ahead (a box average)
        relGain = jmin (winMin, relGain + (1.0f - relGain) * relCoef);
        boxSum += relGain - boxBuf[(size_t) boxPos];
        boxBuf[(size_t) boxPos] = relGain;
        boxPos = (boxPos + 1) % look;
        const float g = (float) (boxSum / look);
        minG = jmin (minG, g);
        // the sound, 1.5 ms late (so the gain is down before the peak arrives)
        const int rp = dpos;
        const float outL = dl[(size_t) rp], outR = dr[(size_t) rp];
        dl[(size_t) dpos] = l; dr[(size_t) dpos] = r;
        dpos = (dpos + 1) % look;
        ++sampleIndex;
        float oL = outL * g, oR = outR * g;
        if (s.limOn) { oL = jlimit (-ceil, ceil, oL); oR = jlimit (-ceil, ceil, oR); }
        L[i] = oL; R[i] = oR;
    }
    for (int b = 0; b < 3; ++b) bandGr[(size_t) b] = maxGr[b];
    limGr = -g2db (minG);
}

//==============================================================================
StringArray styleNames()  { return { "Balanced", "EDM / Club", "Hip-hop / Trap", "Rock / Band", "Lo-fi / Chill", "Acoustic / Vocal", "Ambient / Cinematic" }; }
StringArray targetNames() { return { "Streaming (-14 LUFS)", "Loud / Club (-9 LUFS)", "Gentle (-17 LUFS)" }; }
float targetLufs (int t, float) { static const float v[] = { -14.0f, -9.0f, -17.0f }; return v[jlimit (0, 2, t)]; }

float measureLufs (const std::vector<float>& l, const std::vector<float>& r, double sr)
{
    LoudnessMeter m;
    m.prepare (sr);
    m.process (l.data(), r.data(), (int) jmin (l.size(), r.size()));
    return m.integrated();
}

namespace
{
struct Style { std::array<float, 6> bands; float gr, ratio, sat, side, speed; };
const Style& style (int i)
{
    // what a finished song of the style usually looks like: the power in 6 bands (sub, bass, low-mids, mids, high-mids, air),
    // how much it is compressed, how warm, how wide
    static const Style st[] = {
        { { -11, -4, -8, -12, -17, -24 }, 2.0f, 2.0f, 0.10f, -10.0f, 0.5f },
        { {  -9, -4, -10, -13, -16, -22 }, 3.0f, 3.0f, 0.15f, -9.0f, 0.6f },
        { {  -7, -5, -10, -14, -18, -24 }, 3.0f, 2.5f, 0.20f, -11.0f, 0.5f },
        { { -15, -6, -7, -10, -15, -23 }, 2.5f, 2.5f, 0.25f, -11.0f, 0.55f },
        { { -12, -4, -6, -12, -20, -30 }, 2.0f, 2.0f, 0.35f, -12.0f, 0.3f },
        { { -18, -7, -6, -9, -14, -21 }, 1.5f, 1.8f, 0.05f, -12.0f, 0.4f },
        { { -12, -5, -7, -11, -16, -21 }, 1.0f, 1.5f, 0.05f, -7.0f, 0.3f } };
    return st[jlimit (0, 6, i)];
}
const char* bandName (int b) { static const char* n[] = { "sub bass", "bass", "low mids", "mids", "high mids", "air" }; return n[b]; }
}

Suggestion analyse (const std::vector<float>& L, const std::vector<float>& R, double sr, int styleIndex, float target)
{
    Suggestion out;
    auto& s = out.s;
    const auto& st = style (styleIndex);
    const int n = (int) jmin (L.size(), R.size());
    if (n < (int) sr) { out.notes.add ("Too short to judge - play at least 5 seconds of the loudest part."); return out; }
    out.inLufs = measureLufs (L, R, sr);
    if (out.inLufs < -60.0f) { out.notes.add ("I heard (almost) silence - play the song, then LISTEN again."); return out; }

    // 1. THE TONE: the power in 6 bands, compared with the style (only the shape counts, not the level)
    const int order = 12, N = 1 << order;
    dsp::FFT fft (order);
    std::vector<float> win ((size_t) N), buf ((size_t) N * 2);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * MathConstants<float>::pi * (float) i / (float) N);
    const double edges[] = { 20, 60, 250, 1000, 4000, 10000, 20000 };
    std::array<double, 6> pw {};
    for (int start = 0; start + N <= n; start += N / 2)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < N; ++i) buf[(size_t) i] = 0.5f * (L[(size_t) (start + i)] + R[(size_t) (start + i)]) * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int k = 1; k < N / 2; ++k)
        {
            const double f = k * sr / N;
            for (int b = 0; b < 6; ++b) if (f >= edges[b] && f < edges[b + 1]) { pw[(size_t) b] += (double) buf[(size_t) k] * buf[(size_t) k]; break; }
        }
    }
    std::array<float, 6> meas {}, targ {};
    float mm = 0.0f, mt = 0.0f;
    for (int b = 0; b < 6; ++b) { meas[(size_t) b] = (float) (10.0 * std::log10 (pw[(size_t) b] + 1e-20)); mm += meas[(size_t) b] / 6.0f; mt += st.bands[(size_t) b] / 6.0f; }
    std::array<float, 6> delta {};
    for (int b = 0; b < 6; ++b) { meas[(size_t) b] -= mm; targ[(size_t) b] = st.bands[(size_t) b] - mt; delta[(size_t) b] = targ[(size_t) b] - meas[(size_t) b]; }
    out.bandDb = meas; out.targetDb = targ;
    // mastering moves are small: half of the difference, at most 3 dB
    auto move = [] (float d) { return jlimit (-3.0f, 3.0f, d * 0.5f); };
    s.lsFreq = 90.0f;  s.lsGain = move (0.5f * (delta[0] + delta[1]));
    s.b1Freq = 400.0f; s.b1Gain = move (delta[2]);
    s.b2Freq = 1800.0f; s.b2Gain = move (delta[3]);
    s.b3Freq = 5000.0f; s.b3Gain = move (delta[4]);
    s.hsFreq = 12000.0f; s.hsGain = move (delta[5]);
    s.hpFreq = delta[0] < -4.0f ? 32.0f : 22.0f;
    const float moves[] = { s.lsGain, s.b1Gain, s.b2Gain, s.b3Gain, s.hsGain };
    const char* where[] = { "the lows (bass + sub)", "the low mids (mud, boxiness)", "the mids (voices, snare)", "the high mids (presence, bite)", "the air (sparkle)" };
    for (int k = 0; k < 5; ++k)
        if (std::abs (moves[k]) >= 0.7f)
            out.notes.add (String ("EQ: ") + (moves[k] > 0 ? "+" : "") + String (moves[k], 1) + " dB on " + where[k] + " - your mix has "
                           + (moves[k] > 0 ? "less" : "more") + " there than a typical " + styleNames()[styleIndex] + " song.");
    if (s.hpFreq > 25.0f) out.notes.add ("EQ: a low cut at 32 Hz - there is rumble under the bass that only eats loudness.");
    ignoreUnused (bandName);

    // 2. DYNAMICS: how loud each band gets in its loud moments (the 90th percentile), threshold so they squeeze ~gr dB
    s.ratio = st.ratio; s.speed = st.speed; s.xLow = 150.0f; s.xHigh = 3000.0f;
    {
        Biquad a1, a2, b1, b2, c1, c2, d1, d2;
        a1.setLowPass (sr, s.xLow, 0.7071); a2.setLowPass (sr, s.xLow, 0.7071);
        b1.setHighPass (sr, s.xLow, 0.7071); b2.setHighPass (sr, s.xLow, 0.7071);
        c1.setLowPass (sr, s.xHigh, 0.7071); c2.setLowPass (sr, s.xHigh, 0.7071);
        d1.setHighPass (sr, s.xHigh, 0.7071); d2.setHighPass (sr, s.xHigh, 0.7071);
        std::array<std::vector<float>, 3> levels;
        std::array<float, 3> envs {};
        const float att = 1.0f - std::exp (-1.0f / (0.01f * (float) sr)), rel = 1.0f - std::exp (-1.0f / (0.15f * (float) sr));
        const int hop = (int) (sr * 0.01);
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (L[(size_t) i] + R[(size_t) i]);
            const float lo = a2.process (a1.process (x)), rest = b2.process (b1.process (x));
            const float mi = c2.process (c1.process (rest)), hi = d2.process (d1.process (rest));
            const float v[3] = { std::abs (lo), std::abs (mi), std::abs (hi) };
            for (int b = 0; b < 3; ++b) envs[(size_t) b] += (v[b] - envs[(size_t) b]) * (v[b] > envs[(size_t) b] ? att : rel);
            if (i % hop == 0) for (int b = 0; b < 3; ++b) if (envs[(size_t) b] > 1e-4f) levels[(size_t) b].push_back (g2db (envs[(size_t) b]));
        }
        float* ths[3] = { &s.thLow, &s.thMid, &s.thHigh };
        for (int b = 0; b < 3; ++b)
        {
            auto& v = levels[(size_t) b];
            if (v.empty()) { *ths[b] = -20.0f; continue; }
            std::sort (v.begin(), v.end());
            const float p90 = v[(size_t) (v.size() * 9 / 10)];
            *ths[b] = jlimit (-50.0f, -3.0f, p90 - st.gr / (1.0f - 1.0f / s.ratio));
        }
        out.notes.add ("Dynamics: " + String (s.ratio, 1) + ":1 in 3 bands, about " + String (st.gr, 1)
                       + " dB of squeeze in the loud parts - it glues the mix together like " + styleNames()[styleIndex] + " records.");
    }

    // 3. STEREO: how wide it is (side vs middle), and whether the bass is wide (it should not be)
    {
        Biquad lpS, lpM;
        lpS.setLowPass (sr, 150.0, 0.7071); lpM.setLowPass (sr, 150.0, 0.7071);
        double pm = 0, ps = 0, pml = 0, psl = 0, lr = 0, ll = 0, rr = 0;
        for (int i = 0; i < n; ++i)
        {
            const double a = L[(size_t) i], b = R[(size_t) i], mid = 0.5 * (a + b), side = 0.5 * (a - b);
            pm += mid * mid; ps += side * side;
            const double sl = lpS.process ((float) side), ml = lpM.process ((float) mid);
            pml += ml * ml; psl += sl * sl;
            lr += a * b; ll += a * a; rr += b * b;
        }
        const float sideDb = (float) (10.0 * std::log10 ((ps + 1e-20) / (pm + 1e-20)));
        const float lowSideDb = (float) (10.0 * std::log10 ((psl + 1e-20) / (pml + 1e-20)));
        const float corr = (float) (lr / std::sqrt (ll * rr + 1e-20));
        s.monoBass = lowSideDb > -18.0f ? 140.0f : 100.0f;
        if (lowSideDb > -18.0f) out.notes.add ("Stereo: your bass is wide - MONO BASS puts everything under 140 Hz in the middle (tighter, and safe on club speakers).");
        float w = 1.0f;
        if (std::abs (st.side - sideDb) > 1.5f) w = jlimit (0.85f, 1.3f, std::pow (10.0f, (st.side - sideDb) / 20.0f));
        if (corr < 0.3f && w > 1.0f) { w = 1.0f; out.notes.add ("Stereo: the left and right are very different (correlation " + String (corr, 2) + ") - I did not widen it, it could fall apart in mono."); }
        s.width = w;
        if (w > 1.04f) out.notes.add ("Stereo: " + String (roundToInt (w * 100.0f)) + " % width - your mix is narrower than usual for the style.");
        else if (w < 0.96f) out.notes.add ("Stereo: " + String (roundToInt (w * 100.0f)) + " % width - your mix is wider than usual, a bit narrower holds together better.");
    }

    // 4. WARMTH
    s.sat = st.sat;
    out.notes.add ("Saturation: " + String (roundToInt (st.sat * 100.0f)) + " % - " + (st.sat >= 0.2f ? "warm and thick, like tape." : "just a touch of thickness."));

    // 5. LOUDNESS: try the chain on what I heard, measure, correct the gain - three times
    s.ceilingDb = -1.0f; s.release = 0.4f; s.amount = 1.0f;
    s.gainDb = jlimit (0.0f, 18.0f, target - out.inLufs);
    Chain ch;
    std::vector<float> l2, r2;
    for (int it = 0; it < 4; ++it)
    {
        l2 = L; r2 = R;
        ch.prepare (sr, 512);
        double grSum = 0.0; int grN = 0;
        for (int i = 0; i < n; i += 512)
        {
            const int m = jmin (512, n - i);
            ch.process (l2.data() + i, r2.data() + i, m, s);
            grSum += ch.limiterGrDb(); ++grN;
        }
        out.outLufs = measureLufs (l2, r2, sr);
        out.limiterGr = (float) (grSum / jmax (1, grN));
        const float err = target - out.outLufs;
        if (std::abs (err) < 0.2f) break;
        s.gainDb = jlimit (0.0f, 24.0f, s.gainDb + err);
    }
    out.notes.add ("Loudness: your mix was " + String (out.inLufs, 1) + " LUFS, now " + String (out.outLufs, 1) + " LUFS (the target is "
                   + String (target, 0) + "). The limiter adds " + String (s.gainDb, 1) + " dB and never goes over -1 dB true peak.");
    if (out.limiterGr > 5.0f)
        out.notes.add ("Careful: the limiter squeezes " + String (out.limiterGr, 1) + " dB on average - that much flattens the drums. A softer target sounds better here.");
    if (out.inLufs > target + 1.0f)
        out.notes.add ("Your mix is already louder than the target - streaming services turn loud songs down anyway, so nothing is lost.");
    return out;
}
} // namespace master
