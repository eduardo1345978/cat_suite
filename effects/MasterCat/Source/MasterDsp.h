#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

/**
    Master-Cat's sound: a mastering chain, the loudness meter and the assistant's analysis.

    THE CHAIN - seven modules in the order you choose, then the limiter (always last):
      EQ          8 bands (bell, shelves, cuts), each on the whole sound, only the middle (MID) or only the sides (SIDE)
      DYNAMICS    three bands (lows, mids, highs), each with its own compressor - it "glues" and evens the song
      TRANSIENT   the attack of the drums sharper or softer, the tails longer or shorter
      SATURATION  gentle tape-like rounding - thickness and warmth
      EXCITER     makes new high harmonics from what is there - sparkle without boosting noise
      IMAGER      the width of the lows, mids and highs separately (lows at 0 % = MONO BASS)
      CLIPPER     shaves the sharpest peaks before the limiter, so the limiter has less to do
      LIMITER     loud without going over the ceiling: it looks 1.5 ms ahead, true-peak aware

    AMOUNT scales everything the modules change (0 % = the plain song, only made loud).
*/
namespace master
{
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;
    inline float process (float x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() { z1 = z2 = 0; }
    void setPeak (double sr, double f, double q, double db);
    void setLowShelf (double sr, double f, double q, double db);
    void setHighShelf (double sr, double f, double q, double db);
    void setHighPass (double sr, double f, double q);
    void setLowPass (double sr, double f, double q);
    void setFlat() { b0 = 1; b1 = b2 = a1 = a2 = 0; }
    void copyCoefficients (const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    double magnitude (double sr, double f) const;
};

/** BS.1770 loudness: momentary (0.4 s), short-term (3 s), integrated (gated), LRA (the loudness range) */
class LoudnessMeter
{
public:
    void prepare (double sampleRate);
    void reset();
    void process (const float* l, const float* r, int n);
    float momentary() const { return mom.load(); }
    float shortTerm() const { return st.load(); }
    float integrated() const;
    float range() const;                 // LRA: how much the loudness moves (10th .. 95th percentile of the short-term)
    float truePeakDb() const { return juce::Decibels::gainToDecibels (tp.load(), -100.0f); }
    void notePeak (float p) { if (p > tp.load()) tp.store (p); }
    static constexpr int bins = 800;     // -70 .. +10 LUFS in 0.1 LU steps
    int shortHist (int bin) const { return stHist[(size_t) bin].load (std::memory_order_relaxed); }

private:
    double sr = 48000.0;
    Biquad kl1, kl2, kr1, kr2;
    int subLen = 4800, subCount = 0;
    double subSum = 0.0;
    std::array<double, 30> subs {};
    int subPos = 0, subsFilled = 0;
    std::array<std::atomic<int>, bins> hist {}, stHist {};
    std::atomic<float> mom { -100.0f }, st { -100.0f }, tp { 0.0f };
};

enum Module { EQ = 0, Dyn, Transient, Sat, Exciter, Imager, Clipper, numModules };
juce::StringArray moduleNames();
enum BandType { Bell = 0, LowShelf, HighShelf, LowCut, HighCut };
juce::StringArray bandTypeNames();
juce::StringArray bandModeNames();   // Stereo, Mid, Side
constexpr int numBands = 8;

struct Band { bool on = false; int type = Bell; float freq = 1000.0f, gain = 0.0f, q = 0.8f; int mode = 0; };

struct ChainSettings
{
    std::array<int, numModules> order { EQ, Dyn, Transient, Sat, Exciter, Imager, Clipper };
    std::array<bool, numModules> on { true, true, false, true, false, true, false };
    bool limOn = true;
    std::array<Band, numBands> bands {};
    float xLow = 150.0f, xHigh = 3000.0f, thLow = -18.0f, thMid = -20.0f, thHigh = -22.0f, ratio = 2.0f, speed = 0.5f;
    float tAttack = 0.0f, tSustain = 0.0f;
    float sat = 0.1f;
    float excite = 0.2f, exciteFreq = 6000.0f;
    float wLow = 0.0f, wMid = 1.0f, wHigh = 1.1f, ixLow = 140.0f, ixHigh = 4000.0f;
    float clipDb = -3.0f, clipSoft = 0.5f;
    float gainDb = 4.0f, ceilingDb = -1.0f, release = 0.4f;
    float amount = 1.0f;
    ChainSettings();
};

class Chain
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (float* l, float* r, int n, const ChainSettings&);
    int latency() const { return look; }
    float limiterGrDb() const { return limGr.load(); }
    float clipGrDb() const { return clipGr.load(); }
    std::array<float, 3> bandGrDb() const { return { bandGr[0].load(), bandGr[1].load(), bandGr[2].load() }; }
    /** a band's filter as it sounds (with AMOUNT) - for drawing */
    static void bandFilter (double sr, const Band&, float amount, Biquad&);

private:
    void update (const ChainSettings&);
    struct LR4 { Biquad a, b; float process (float x) { return b.process (a.process (x)); } void reset() { a.reset(); b.reset(); }
                 void set (double sr, double f, bool high) { if (high) { a.setHighPass (sr, f, 0.70710678); b.setHighPass (sr, f, 0.70710678); }
                                                              else { a.setLowPass (sr, f, 0.70710678); b.setLowPass (sr, f, 0.70710678); } } };
    double sr = 48000.0;
    // EQ in mid / side: every band has a filter for the middle and one for the sides
    std::array<Biquad, numBands> eqM, eqS;
    std::array<bool, numBands> eqOnM {}, eqOnS {};
    // dynamics
    LR4 lp1L, lp1R, hp1L, hp1R, lp2L, lp2R, hp2L, hp2R, apLpL, apLpR, apHpL, apHpR;
    std::array<float, 3> env {};
    float dAtt[3] {}, dRel[3] {}, dTh[3] {}, dSlope = 0.5f;
    std::array<std::atomic<float>, 3> bandGr {};
    float grMax[3] {};
    // transient
    float tFast = 0.0f, tSlow = 0.0f, tfA = 0, tfR = 0, tsA = 0, tsR = 0;
    // exciter
    Biquad exL, exR;
    // imager (on the sides)
    LR4 iLo, iRestHp, iMid, iHi;
    // clipper
    float clipMax = 0.0f;
    std::atomic<float> clipGr { 0.0f };
    // limiter
    int look = 72;
    std::vector<float> dl, dr;
    int dpos = 0;
    std::vector<long long> qi; std::vector<float> qv; int qh = 0, qn = 0, qcap = 1;
    std::vector<float> boxBuf; double boxSum = 0.0; int boxPos = 0;
    long long sampleIndex = 0;
    float relGain = 1.0f;
    std::array<float, 4> histL {}, histR {};
    std::atomic<float> limGr { 0.0f };
};

float interPeak (float x0, float x1, float x2, float x3);

/** something the assistant found that the master can't (or shouldn't) fix alone */
struct Problem { juce::String text; float freq = 0.0f; int severity = 1; };   // severity 1 hint, 2 warning, 3 serious

struct Suggestion
{
    ChainSettings s;
    juce::StringArray notes;
    std::vector<Problem> problems;
    float inLufs = -100.0f, outLufs = -100.0f, limiterGr = 0.0f;
    int guessedStyle = 0;
    std::array<float, 6> bandDb {}, targetDb {};
};

juce::StringArray styleNames();
juce::StringArray targetNames();
float targetLufs (int targetIndex);

/** the assistant: listens to a captured piece of the song; variant 0 gentle, 1 as chosen, 2 loud */
Suggestion analyse (const std::vector<float>& l, const std::vector<float>& r, double sr, int style, float targetLufs, int variant = 1);
float measureLufs (const std::vector<float>& l, const std::vector<float>& r, double sr);
} // namespace master
