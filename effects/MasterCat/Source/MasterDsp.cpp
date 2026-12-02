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
    for (auto& h : stHist) h.store (0, std::memory_order_relaxed);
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
            if (subsFilled >= 30)
            {
                const double ms = meanOf (30);
                const float S = ms > 1e-12 ? (float) (-0.691 + 10.0 * std::log10 (ms)) : -100.0f;
                st = S;
                if (S > -70.0f) stHist[(size_t) jlimit (0, bins - 1, (int) ((S + 70.0f) * 10.0f))].fetch_add (1, std::memory_order_relaxed);
            }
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


float LoudnessMeter::range() const
{
    // LRA (EBU 3342): the short-term values, minus the silent ones and those 20 LU under the average; then 95th - 10th percentile
    std::array<int, bins> h;
    long long cnt = 0; double sum = 0.0;
    for (int b = 0; b < bins; ++b) { h[(size_t) b] = stHist[(size_t) b].load (std::memory_order_relaxed); cnt += h[(size_t) b]; sum += h[(size_t) b] * std::pow (10.0, (-70.0 + (b + 0.5) * 0.1) / 10.0); }
    if (cnt < 10) return 0.0f;
    const double rel = 10.0 * std::log10 (sum / cnt) - 20.0;
    long long n = 0;
    for (int b = 0; b < bins; ++b) if (-70.0 + (b + 0.5) * 0.1 > rel) n += h[(size_t) b];
    if (n < 10) return 0.0f;
    auto percentile = [&] (double p)
    {
        long long want = (long long) (p * (double) n), seen = 0;
        for (int b = 0; b < bins; ++b)
            if (-70.0 + (b + 0.5) * 0.1 > rel) { seen += h[(size_t) b]; if (seen > want) return -70.0 + (b + 0.5) * 0.1; }
        return 10.0;
    };
    return (float) (percentile (0.95) - percentile (0.10));
}

//==============================================================================
StringArray moduleNames()   { return { "EQ", "DYNAMICS", "TRANSIENT", "SATURATION", "EXCITER", "IMAGER", "CLIPPER" }; }
StringArray bandTypeNames() { return { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut" }; }
StringArray bandModeNames() { return { "Stereo", "Mid", "Side" }; }

ChainSettings::ChainSettings()
{
    const Band def[numBands] = {
        { true, LowCut, 22.0f, 0.0f, 0.7071f, 0 }, { true, LowShelf, 90.0f, 0.0f, 0.7071f, 0 }, { true, Bell, 400.0f, 0.0f, 0.8f, 0 },
        { true, Bell, 1800.0f, 0.0f, 0.8f, 0 }, { true, Bell, 5000.0f, 0.0f, 0.8f, 0 }, { true, HighShelf, 12000.0f, 0.0f, 0.7071f, 0 },
        { false, Bell, 2500.0f, 0.0f, 4.0f, 0 }, { false, Bell, 7000.0f, 0.0f, 4.0f, 0 } };
    for (int i = 0; i < numBands; ++i) bands[(size_t) i] = def[i];
}

void Chain::bandFilter (double sr, const Band& b, float amount, Biquad& f)
{
    const double fr = jlimit (10.0, sr * 0.45, (double) b.freq), q = jlimit (0.1, 18.0, (double) b.q), g = (double) b.gain * (double) amount;
    switch (b.type)
    {
        case LowShelf:  f.setLowShelf (sr, fr, q, g); break;
        case HighShelf: f.setHighShelf (sr, fr, q, g); break;
        case LowCut:    f.setHighPass (sr, fr, q); break;
        case HighCut:   f.setLowPass (sr, fr, q); break;
        default:        f.setPeak (sr, fr, q, g); break;
    }
}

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
    for (auto& b : eqM) b.reset();
    for (auto& b : eqS) b.reset();
    for (auto* x : { &lp1L, &lp1R, &hp1L, &hp1R, &lp2L, &lp2R, &hp2L, &hp2R, &apLpL, &apLpR, &apHpL, &apHpR, &iLo, &iRestHp, &iMid, &iHi }) x->reset();
    exL.reset(); exR.reset();
    env.fill (0.0f); tFast = tSlow = 0.0f;
    std::fill (dl.begin(), dl.end(), 0.0f); std::fill (dr.begin(), dr.end(), 0.0f);
    std::fill (boxBuf.begin(), boxBuf.end(), 1.0f);
    boxSum = (double) look; boxPos = 0; dpos = 0; sampleIndex = 0; relGain = 1.0f;
    qh = 0; qn = 0;
    histL.fill (0.0f); histR.fill (0.0f);
}

void Chain::update (const ChainSettings& s)
{
    // (new coefficients, the same filter memories: turning a knob does not click)
    for (int k = 0; k < numBands; ++k)
    {
        const auto& b = s.bands[(size_t) k];
        Biquad f;
        bandFilter (sr, b, s.amount, f);
        eqM[(size_t) k].copyCoefficients (f); eqS[(size_t) k].copyCoefficients (f);
        const bool flat = (b.type == Bell || b.type == LowShelf || b.type == HighShelf) && std::abs (b.gain * s.amount) < 0.01f;
        eqOnM[(size_t) k] = b.on && ! flat && b.mode != 2;
        eqOnS[(size_t) k] = b.on && ! flat && b.mode != 1;
    }
    const double x1 = jlimit (40.0, 1000.0, (double) s.xLow), x2 = jlimit (x1 * 2.0, 12000.0, (double) s.xHigh);
    lp1L.set (sr, x1, false); lp1R.set (sr, x1, false); hp1L.set (sr, x1, true); hp1R.set (sr, x1, true);
    lp2L.set (sr, x2, false); lp2R.set (sr, x2, false); hp2L.set (sr, x2, true); hp2R.set (sr, x2, true);
    apLpL.set (sr, x2, false); apLpR.set (sr, x2, false); apHpL.set (sr, x2, true); apHpR.set (sr, x2, true);
    const float sp = 1.6f - s.speed * 1.2f;
    const float attMs[3] = { 30.0f * sp, 15.0f * sp, 6.0f * sp }, relMs[3] = { 260.0f * sp, 180.0f * sp, 110.0f * sp };
    auto coef = [this] (float ms) { return 1.0f - std::exp (-1.0f / (ms * 0.001f * (float) sr)); };
    for (int b = 0; b < 3; ++b) { dAtt[b] = coef (attMs[b]); dRel[b] = coef (relMs[b]); }
    dTh[0] = s.thLow; dTh[1] = s.thMid; dTh[2] = s.thHigh;
    dSlope = 1.0f - 1.0f / jmax (1.0f, s.ratio);
    tfA = coef (0.5f); tfR = coef (30.0f); tsA = coef (15.0f); tsR = coef (250.0f);
    exL.setHighPass (sr, jlimit (1000.0, 16000.0, (double) s.exciteFreq), 0.7071); exR.copyCoefficients (exL);
    const double i1 = jlimit (40.0, 1000.0, (double) s.ixLow), i2 = jlimit (i1 * 2.0, 12000.0, (double) s.ixHigh);
    iLo.set (sr, i1, false); iRestHp.set (sr, i1, true); iMid.set (sr, i2, false); iHi.set (sr, i2, true);
}

void Chain::process (float* L, float* R, int n, const ChainSettings& s)
{
    update (s);
    const float a = s.amount;
    const float knee = 6.0f;
    for (float& g : grMax) g = 0.0f;
    const float m = jlimit (0.0f, 1.0f, s.sat * a), satG = 1.0f + 3.0f * m;
    const float ex = s.excite * a;
    const float wl = 1.0f + (s.wLow - 1.0f) * a, wm = 1.0f + (s.wMid - 1.0f) * a, wh = 1.0f + (s.wHigh - 1.0f) * a;
    const float drive = db2g (s.gainDb), ceil = db2g (jmin (0.0f, s.ceilingDb));
    const float clipT = ceil * db2g (jlimit (0.0f, 6.0f, s.clipDb)), soft = jlimit (0.0f, 1.0f, s.clipSoft);
    const float relCoef = 1.0f - std::exp (-1.0f / ((0.03f + s.release * 0.3f) * (float) sr));
    float minG = 1.0f;
    clipMax = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        float l = L[i], r = R[i];
        for (int k = 0; k < 6; ++k)
        {
            const int mod = s.order[(size_t) k];
            if (! s.on[(size_t) mod]) continue;
            switch (mod)
            {
                case EQ:
                {
                    float M = 0.5f * (l + r), S = 0.5f * (l - r);
                    for (int b = 0; b < numBands; ++b)
                    {
                        if (eqOnM[(size_t) b]) M = eqM[(size_t) b].process (M);
                        if (eqOnS[(size_t) b]) S = eqS[(size_t) b].process (S);
                    }
                    l = M + S; r = M - S;
                    break;
                }
                case Dyn:
                {
                    const float loL = lp1L.process (l), loR = lp1R.process (r);
                    const float restL = hp1L.process (l), restR = hp1R.process (r);
                    float midL = lp2L.process (restL), midR = lp2R.process (restR);
                    float hiL = hp2L.process (restL), hiR = hp2R.process (restR);
                    float lowL = apLpL.process (loL) + apHpL.process (loL), lowR = apLpR.process (loR) + apHpR.process (loR);
                    float* bl[3] = { &lowL, &midL, &hiL };
                    float* br[3] = { &lowR, &midR, &hiR };
                    for (int b = 0; b < 3; ++b)
                    {
                        const float lev = jmax (std::abs (*bl[b]), std::abs (*br[b]));
                        env[(size_t) b] += (lev - env[(size_t) b]) * (lev > env[(size_t) b] ? dAtt[b] : dRel[b]);
                        const float over = g2db (env[(size_t) b]) - dTh[b];
                        float gr = 0.0f;
                        if (over > knee * 0.5f) gr = over * dSlope;
                        else if (over > -knee * 0.5f) gr = dSlope * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
                        gr *= a;
                        grMax[b] = jmax (grMax[b], gr);
                        const float g = db2g (-gr);
                        *bl[b] *= g; *br[b] *= g;
                    }
                    l = lowL + midL + hiL; r = lowR + midR + hiR;
                    break;
                }
                case Transient:
                {
                    // a fast and a slow follower: where the fast one is above, a hit starts; below, a tail rings out
                    const float lev = jmax (std::abs (l), std::abs (r));
                    tFast += (lev - tFast) * (lev > tFast ? tfA : tfR);
                    tSlow += (lev - tSlow) * (lev > tSlow ? tsA : tsR);
                    const float d = g2db (tFast + 1e-6f) - g2db (tSlow + 1e-6f);
                    const float gdb = jlimit (-9.0f, 9.0f, (s.tAttack * jlimit (0.0f, 12.0f, d) * 0.6f + s.tSustain * jlimit (0.0f, 12.0f, -d) * 0.5f) * a);
                    const float g = db2g (gdb);
                    l *= g; r *= g;
                    break;
                }
                case Sat:
                    if (m > 0.0005f)
                    {
                        l = (1.0f - m) * l + m * std::tanh (satG * l) / satG;
                        r = (1.0f - m) * r + m * std::tanh (satG * r) / satG;
                    }
                    break;
                case Exciter:
                    if (ex > 0.0005f)
                    {
                        // new harmonics from the highs (saturate only the highs, add them back)
                        const float hl = exL.process (l), hr = exR.process (r);
                        l += ex * 0.6f * (std::tanh (2.5f * hl) - hl * 0.5f);
                        r += ex * 0.6f * (std::tanh (2.5f * hr) - hr * 0.5f);
                    }
                    break;
                case Imager:
                {
                    const float M = 0.5f * (l + r), S = 0.5f * (l - r);
                    const float lo = iLo.process (S), rest = iRestHp.process (S);
                    const float mi = iMid.process (rest), hi = iHi.process (rest);
                    const float S2 = lo * wl + mi * wm + hi * wh;
                    l = M + S2; r = M - S2;
                    break;
                }
                default: break;
            }
        }

        // the loudness, the clipper, the limiter
        l *= drive; r *= drive;
        if (s.on[Clipper])
        {
            auto clip = [&] (float x)
            {
                const float ax = std::abs (x);
                if (ax <= clipT * (1.0f - soft * 0.5f)) return x;
                const float hard = jlimit (-clipT, clipT, x);
                const float smooth = clipT * std::tanh (x / clipT);
                return (1.0f - soft) * hard + soft * smooth;
            };
            const float cl = clip (l), cr = clip (r);
            clipMax = jmax (clipMax, std::abs (l) > 1e-9f ? -g2db (std::abs (cl) / std::abs (l)) : 0.0f, std::abs (r) > 1e-9f ? -g2db (std::abs (cr) / std::abs (r)) : 0.0f);
            l = cl; r = cr;
        }
        histL = { histL[1], histL[2], histL[3], l };
        histR = { histR[1], histR[2], histR[3], r };
        const float pk = jmax (interPeak (histL[0], histL[1], histL[2], histL[3]), interPeak (histR[0], histR[1], histR[2], histR[3]), std::abs (l), std::abs (r));
        const float need = (s.limOn && pk > ceil) ? ceil / pk : 1.0f;
        while (qn > 0 && qv[(size_t) ((qh + qn - 1) % qcap)] >= need) --qn;
        qv[(size_t) ((qh + qn) % qcap)] = need; qi[(size_t) ((qh + qn) % qcap)] = sampleIndex; ++qn;
        while (qn > 0 && qi[(size_t) qh] <= sampleIndex - (look + 1)) { qh = (qh + 1) % qcap; --qn; }
        const float winMin = qv[(size_t) qh];
        relGain = jmin (winMin, relGain + (1.0f - relGain) * relCoef);
        boxSum += relGain - boxBuf[(size_t) boxPos];
        boxBuf[(size_t) boxPos] = relGain;
        boxPos = (boxPos + 1) % look;
        const float g = (float) (boxSum / look);
        minG = jmin (minG, g);
        const float outL = dl[(size_t) dpos], outR = dr[(size_t) dpos];
        dl[(size_t) dpos] = l; dr[(size_t) dpos] = r;
        dpos = (dpos + 1) % look;
        ++sampleIndex;
        float oL = outL * g, oR = outR * g;
        if (s.limOn) { oL = jlimit (-ceil, ceil, oL); oR = jlimit (-ceil, ceil, oR); }
        L[i] = oL; R[i] = oR;
    }
    for (int b = 0; b < 3; ++b) bandGr[(size_t) b] = grMax[b];
    limGr = -g2db (minG);
    clipGr = clipMax;
}

//==============================================================================
StringArray styleNames()  { return { "Balanced", "EDM / Club", "Hip-hop / Trap", "Rock / Band", "Lo-fi / Chill", "Acoustic / Vocal", "Ambient / Cinematic" }; }
StringArray targetNames() { return { "Streaming (-14 LUFS)", "Loud / Club (-9 LUFS)", "Gentle (-17 LUFS)" }; }
float targetLufs (int t) { static const float v[] = { -14.0f, -9.0f, -17.0f }; return v[jlimit (0, 2, t)]; }

float measureLufs (const std::vector<float>& l, const std::vector<float>& r, double sr)
{
    auto m = std::make_unique<LoudnessMeter>();
    m->prepare (sr);
    m->process (l.data(), r.data(), (int) jmin (l.size(), r.size()));
    return m->integrated();
}

namespace
{
struct Style { std::array<float, 6> bands; float gr, ratio, sat, side, speed, excite; };
const Style& style (int i)
{
    // what a finished song of the style usually looks like: the power in 6 bands (sub, bass, low-mids, mids, high-mids, air),
    // how much it is compressed, how warm, how wide, how much sparkle
    static const Style st[] = {
        { { -11, -4, -8, -12, -17, -24 }, 2.0f, 2.0f, 0.10f, -10.0f, 0.5f, 0.15f },
        { {  -9, -4, -10, -13, -16, -22 }, 3.0f, 3.0f, 0.15f, -9.0f, 0.6f, 0.25f },
        { {  -7, -5, -10, -14, -18, -24 }, 3.0f, 2.5f, 0.20f, -11.0f, 0.5f, 0.15f },
        { { -15, -6, -7, -10, -15, -23 }, 2.5f, 2.5f, 0.25f, -11.0f, 0.55f, 0.20f },
        { { -12, -4, -6, -12, -20, -30 }, 2.0f, 2.0f, 0.35f, -12.0f, 0.3f, 0.0f },
        { { -18, -7, -6, -9, -14, -21 }, 1.5f, 1.8f, 0.05f, -12.0f, 0.4f, 0.15f },
        { { -12, -5, -7, -11, -16, -21 }, 1.0f, 1.5f, 0.05f, -7.0f, 0.3f, 0.20f } };
    return st[jlimit (0, 6, i)];
}
String hzText (float f) { return f >= 1000.0f ? String (f / 1000.0f, 1) + " kHz" : String (roundToInt (f)) + " Hz"; }
}

Suggestion analyse (const std::vector<float>& L, const std::vector<float>& R, double sr, int styleIndex, float target, int variant)
{
    Suggestion out;
    auto& s = out.s;
    const auto& st = style (styleIndex);
    const float vEq = variant == 0 ? 0.6f : 1.0f, vGr = variant == 0 ? 0.5f : variant == 2 ? 1.5f : 1.0f;
    if (variant == 0) target = jmax (-18.0f, target - 3.0f);
    if (variant == 2) target = jmin (-8.0f, target + 3.0f);
    const int n = (int) jmin (L.size(), R.size());
    if (n < (int) sr) { out.notes.add ("Too short to judge - play at least 5 seconds of the loudest part."); return out; }
    out.inLufs = measureLufs (L, R, sr);
    if (out.inLufs < -60.0f) { out.notes.add ("I heard (almost) silence - play the song, then LISTEN again."); return out; }

    // --- PROBLEMS the mix has (some the master can't fix - better fixed in the mix)
    {
        int clips = 0, run = 0;
        for (int i = 0; i < n; ++i)
        {
            const bool c = std::abs (L[(size_t) i]) >= 0.999f || std::abs (R[(size_t) i]) >= 0.999f;
            run = c ? run + 1 : 0;
            if (run == 3) ++clips;
        }
        if (clips > 0) out.problems.push_back ({ "Your mix CLIPS (" + String (clips) + "x): it hits 0 dB before Master-Cat. Turn the master fader / the loudest tracks down a few dB.", 0.0f, 3 });
        std::vector<float> mono ((size_t) n);
        for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (L[(size_t) i] + R[(size_t) i]);
        const float loss = out.inLufs - measureLufs (mono, mono, sr);
        if (loss > 1.5f) out.problems.push_back ({ "MONO: on a phone / one speaker the song gets " + String (loss, 1) + " dB quieter - something is out of phase (a wide synth, a stereo effect).", 0.0f, loss > 3.0f ? 3 : 2 });
        if (out.inLufs > -9.0f) out.problems.push_back ({ "Your mix is already very loud (" + String (out.inLufs, 1) + " LUFS) - is there a limiter on the master already? Mastering works best on a mix with room.", 0.0f, 2 });
    }

    // --- THE TONE: 6 bands vs the style, and a fine spectrum for resonances
    const int order = 12, N = 1 << order;
    dsp::FFT fft (order);
    std::vector<float> win ((size_t) N), buf ((size_t) N * 2);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * MathConstants<float>::pi * (float) i / (float) N);
    const double edges[] = { 20, 60, 250, 1000, 4000, 10000, 20000 };
    std::array<double, 6> pw {};
    std::vector<double> spec ((size_t) N / 2, 0.0);
    int frames = 0;
    for (int start = 0; start + N <= n; start += N / 2, ++frames)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < N; ++i) buf[(size_t) i] = 0.5f * (L[(size_t) (start + i)] + R[(size_t) (start + i)]) * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (buf.data());
        for (int k = 1; k < N / 2; ++k)
        {
            const double p = (double) buf[(size_t) k] * buf[(size_t) k];
            spec[(size_t) k] += p;
            const double f = k * sr / N;
            for (int b = 0; b < 6; ++b) if (f >= edges[b] && f < edges[b + 1]) { pw[(size_t) b] += p; break; }
        }
    }
    std::array<float, 6> meas {}, targ {}, delta {};
    float mm = 0.0f, mt = 0.0f;
    for (int b = 0; b < 6; ++b) { meas[(size_t) b] = (float) (10.0 * std::log10 (pw[(size_t) b] + 1e-20)); mm += meas[(size_t) b] / 6.0f; mt += st.bands[(size_t) b] / 6.0f; }
    for (int b = 0; b < 6; ++b) { meas[(size_t) b] -= mm; targ[(size_t) b] = st.bands[(size_t) b] - mt; delta[(size_t) b] = targ[(size_t) b] - meas[(size_t) b]; }
    out.bandDb = meas; out.targetDb = targ;
    auto move = [vEq] (float d) { return jlimit (-3.0f, 3.0f, d * 0.5f * vEq); };
    auto& B = s.bands;
    B[0] = { true, LowCut, delta[0] < -4.0f ? 32.0f : 22.0f, 0.0f, 0.7071f, 0 };
    B[1] = { true, LowShelf, 90.0f, move (0.5f * (delta[0] + delta[1])), 0.7071f, 0 };
    B[2] = { true, Bell, 400.0f, move (delta[2]), 0.8f, 0 };
    B[3] = { true, Bell, 1800.0f, move (delta[3]), 0.8f, 0 };
    B[4] = { true, Bell, 5000.0f, move (delta[4]), 0.8f, 0 };
    B[5] = { true, HighShelf, 12000.0f, move (delta[5]), 0.7071f, 0 };
    const char* where[] = { "the lows (bass + sub)", "the low mids (mud, boxiness)", "the mids (voices, snare)", "the high mids (presence, bite)", "the air (sparkle)" };
    for (int k = 1; k <= 5; ++k)
    {
        const float g = B[(size_t) k].gain;
        if (std::abs (g) >= 0.7f)
            out.notes.add (String ("EQ: ") + (g > 0 ? "+" : "") + String (g, 1) + " dB on " + where[k - 1] + " - your mix has "
                           + (g > 0 ? "less" : "more") + " there than a typical " + styleNames()[styleIndex] + " song.");
    }
    if (B[0].freq > 25.0f) out.notes.add ("EQ: a low cut at 32 Hz - rumble under the bass that only eats loudness.");
    if (delta[0] + delta[1] < -8.0f) out.problems.push_back ({ "A LOT of low end - the kick and the bass are much louder than usual. Turn them down in the mix: the EQ can only take off 3 dB.", 80.0f, 2 });
    if (delta[4] < -4.0f) out.problems.push_back ({ "HARSH: a lot of 3 - 8 kHz (it hurts at high volume). Look at bright synths, cymbals, the vocal.", 5000.0f, 2 });

    // resonances: narrow peaks that stick out of the spectrum around them (a ringing room, a drum, a synth note)
    {
        std::vector<double> db (spec.size());
        for (size_t k = 1; k < spec.size(); ++k) db[k] = 10.0 * std::log10 (spec[k] / jmax (1, frames) + 1e-20);
        struct Peak { float f, ex; };
        std::vector<Peak> peaks;
        for (size_t k = 4; k + 4 < db.size(); ++k)
        {
            const double f = k * sr / N;
            if (f < 150.0 || f > 8000.0) continue;
            if (! (db[k] > db[k - 1] && db[k] >= db[k + 1])) continue;
            // the average around it, half an octave each side (without the peak itself)
            const size_t lo = (size_t) jmax (1.0, k / 1.414), hi = (size_t) jmin ((double) db.size() - 1, k * 1.414);
            double sum = 0; int c = 0;
            for (size_t j = lo; j <= hi; ++j) if (j + 2 < k || j > k + 2) { sum += db[j]; ++c; }
            const float ex = (float) (db[k] - sum / jmax (1, c));
            if (ex > 9.0f) peaks.push_back ({ (float) f, ex });
        }
        std::sort (peaks.begin(), peaks.end(), [] (const Peak& a, const Peak& b) { return a.ex > b.ex; });
        int used = 0;
        std::vector<float> taken;
        for (auto& p : peaks)
        {
            bool near = false;
            for (float t : taken) near = near || std::abs (std::log2 (p.f / t)) < 0.5f;
            if (near) continue;
            taken.push_back (p.f);
            const float cut = -jmin (3.0f, (p.ex - 6.0f) * 0.4f) * vEq;
            B[(size_t) (6 + used)] = { true, Bell, p.f, cut, 5.0f, 0 };
            out.problems.push_back ({ "RESONANCE at " + hzText (p.f) + " (+" + String (p.ex, 0) + " dB above its neighbours) - I put a narrow cut there ("
                                      + String (cut, 1) + " dB). Better: find what rings in the mix (a drum, a synth note, the room).", p.f, 1 });
            if (++used == 2) break;
        }
    }

    // sibilance: the 5 - 10 kHz band has sharp short peaks far above its average
    {
        Biquad h1, h2; h1.setHighPass (sr, 5000.0, 0.7071); h2.setLowPass (sr, 10000.0, 0.7071);
        std::vector<float> lev;
        float e = 0.0f;
        const float at = 1.0f - std::exp (-1.0f / (0.002f * (float) sr)), rl = 1.0f - std::exp (-1.0f / (0.05f * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            const float x = std::abs (h2.process (h1.process (0.5f * (L[(size_t) i] + R[(size_t) i]))));
            e += (x - e) * (x > e ? at : rl);
            if (i % 240 == 0 && e > 1e-5f) lev.push_back (g2db (e));
        }
        if (lev.size() > 100)
        {
            std::sort (lev.begin(), lev.end());
            const float spread = lev[lev.size() * 99 / 100] - lev[lev.size() / 2];
            if (spread > 22.0f) out.problems.push_back ({ "SHARP S / T sounds (or spiky hi-hats): the 5 - 10 kHz peaks are " + String (spread, 0)
                                                          + " dB above the average. A de-esser on the vocal fixes it best.", 7000.0f, 1 });
        }
    }

    // --- DYNAMICS
    s.ratio = jmin (6.0f, st.ratio * (variant == 2 ? 1.3f : 1.0f)); s.speed = st.speed; s.xLow = 150.0f; s.xHigh = 3000.0f;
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
        float peakAll = 0.0f; double rmsAll = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (L[(size_t) i] + R[(size_t) i]);
            peakAll = jmax (peakAll, std::abs (x)); rmsAll += (double) x * x;
            const float lo = a2.process (a1.process (x)), rest = b2.process (b1.process (x));
            const float mi = c2.process (c1.process (rest)), hi = d2.process (d1.process (rest));
            const float v[3] = { std::abs (lo), std::abs (mi), std::abs (hi) };
            for (int b = 0; b < 3; ++b) envs[(size_t) b] += (v[b] - envs[(size_t) b]) * (v[b] > envs[(size_t) b] ? att : rel);
            if (i % hop == 0) for (int b = 0; b < 3; ++b) if (envs[(size_t) b] > 1e-4f) levels[(size_t) b].push_back (g2db (envs[(size_t) b]));
        }
        const float gr = st.gr * vGr;
        float* ths[3] = { &s.thLow, &s.thMid, &s.thHigh };
        for (int b = 0; b < 3; ++b)
        {
            auto& v = levels[(size_t) b];
            if (v.empty()) { *ths[b] = -20.0f; continue; }
            std::sort (v.begin(), v.end());
            *ths[b] = jlimit (-50.0f, -3.0f, v[(size_t) (v.size() * 9 / 10)] - gr / (1.0f - 1.0f / s.ratio));
        }
        out.notes.add ("Dynamics: " + String (s.ratio, 1) + ":1 in 3 bands, about " + String (gr, 1) + " dB of squeeze in the loud parts - glue, like " + styleNames()[styleIndex] + " records.");
        // a flat, over-compressed mix: the transient shaper gives the drums their punch back
        const float crest = g2db (peakAll) - (float) (10.0 * std::log10 (rmsAll / n + 1e-20));
        s.on[Transient] = crest < 10.0f;
        s.tAttack = crest < 10.0f ? 0.3f : 0.0f; s.tSustain = 0.0f;
        if (crest < 10.0f) out.notes.add ("Transient: +30 % attack - your mix is already squashed (peaks only " + String (crest, 1) + " dB over the average), this gives the drums some punch back.");
    }

    // --- STEREO: the width of the lows / mids / highs (lows: the bass in the middle)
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
        s.on[Imager] = true;
        s.wLow = 0.0f;
        s.ixLow = lowSideDb > -18.0f ? 140.0f : 100.0f;
        if (lowSideDb > -18.0f) out.notes.add ("Imager: your bass is wide - the lows (under 140 Hz) go to the middle: tighter, and safe on club speakers.");
        float w = 1.0f;
        if (std::abs (st.side - sideDb) > 1.5f) w = jlimit (0.85f, 1.3f, std::pow (10.0f, (st.side - sideDb) / 20.0f));
        if (corr < 0.3f && w > 1.0f) { w = 1.0f; out.notes.add ("Imager: left and right are very different (correlation " + String (corr, 2) + ") - I did not widen it, it could fall apart in mono."); }
        s.wMid = w; s.wHigh = jmin (1.4f, w * 1.08f); s.ixHigh = 4000.0f;
        if (w > 1.04f) out.notes.add ("Imager: " + String (roundToInt (w * 100.0f)) + " % width (highs a bit more) - your mix is narrower than usual for the style.");
        else if (w < 0.96f) out.notes.add ("Imager: " + String (roundToInt (w * 100.0f)) + " % width - your mix is wider than usual, a bit narrower holds together better.");
    }

    // --- WARMTH and SPARKLE
    s.sat = st.sat * (variant == 0 ? 0.5f : 1.0f);
    s.on[Sat] = s.sat > 0.0f;
    out.notes.add ("Saturation: " + String (roundToInt (s.sat * 100.0f)) + " % - " + (s.sat >= 0.2f ? "warm and thick, like tape." : "a touch of thickness."));
    s.excite = st.excite + (delta[5] > 2.0f ? 0.1f : 0.0f);
    s.on[Exciter] = s.excite > 0.05f;
    s.exciteFreq = 6000.0f;
    if (s.on[Exciter]) out.notes.add ("Exciter: " + String (roundToInt (s.excite * 100.0f)) + " % above 6 kHz - new sparkle made from the highs that are there (cleaner than just boosting).");

    // --- LOUDNESS: try the chain on what I heard, measure, correct - up to 4 times
    s.ceilingDb = -1.0f; s.release = 0.4f; s.amount = 1.0f;
    s.on[Clipper] = variant == 2; s.clipDb = 1.5f; s.clipSoft = 0.6f;
    s.gainDb = jlimit (0.0f, 18.0f, target - out.inLufs);
    auto ch = std::make_unique<Chain>();
    std::vector<float> l2, r2;
    for (int it = 0; it < 4; ++it)
    {
        l2 = L; r2 = R;
        ch->prepare (sr, 512);
        double grSum = 0.0; int grN = 0;
        for (int i = 0; i < n; i += 512)
        {
            const int m = jmin (512, n - i);
            ch->process (l2.data() + i, r2.data() + i, m, s);
            grSum += ch->limiterGrDb(); ++grN;
        }
        out.outLufs = measureLufs (l2, r2, sr);
        out.limiterGr = (float) (grSum / jmax (1, grN));
        const float err = target - out.outLufs;
        if (std::abs (err) < 0.2f) break;
        s.gainDb = jlimit (0.0f, 24.0f, s.gainDb + err);
    }
    out.notes.add ("Loudness: your mix was " + String (out.inLufs, 1) + " LUFS, now " + String (out.outLufs, 1) + " LUFS (target " + String (target, 0)
                   + "). +" + String (s.gainDb, 1) + " dB into the limiter, never over -1 dB true peak." + (s.on[Clipper] ? " The clipper shaves the sharpest peaks first." : ""));
    if (out.limiterGr > 5.0f)
        out.problems.push_back ({ "The limiter squeezes " + String (out.limiterGr, 1) + " dB on average - that flattens the drums. A softer target (or snapshot A) sounds better here.", 0.0f, 2 });
    return out;
}
} // namespace master
