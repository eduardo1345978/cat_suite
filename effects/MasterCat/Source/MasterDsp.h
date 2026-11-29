#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

/**
    Master-Cat's sound: a mastering chain, a loudness meter and the analysis behind the assistant.

    THE CHAIN (in order):
      EQ          a low cut, a low shelf, three bells, a high shelf - small moves shape the whole song
      DYNAMICS    three bands (lows, mids, highs) each with its own compressor - it "glues" and evens the song
      SATURATION  gentle tape-like rounding - a little thickness and warmth
      STEREO      width (the sides louder or softer) and MONO BASS (the lows in the middle, like on a record / club)
      LIMITER     makes it loud without going over the ceiling: it looks 1.5 ms ahead and turns down just before a peak

    AMOUNT scales everything the chain changes (EQ gains, compression, saturation, width) - 0 % is the plain song
    (only made loud), 100 % is the full master. The loudness (GAIN into the limiter) is not scaled.
*/
namespace master
{
/** a biquad filter (two poles, two zeros), the RBJ cookbook shapes */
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
    /** the response at f (as a gain, not dB) - for drawing the EQ curve */
    double magnitude (double sr, double f) const;
};

/** BS.1770 loudness (LUFS) - momentary (0.4 s), short-term (3 s) and integrated (the whole song, gated) */
class LoudnessMeter
{
public:
    void prepare (double sampleRate);
    void reset();
    void process (const float* l, const float* r, int n);
    float momentary() const { return mom.load(); }
    float shortTerm() const { return st.load(); }
    float integrated() const;           // safe to call from another thread (approximate while it changes)
    float truePeakDb() const { return juce::Decibels::gainToDecibels (tp.load(), -100.0f); }
    void notePeak (float p) { if (p > tp.load()) tp.store (p); }

private:
    double sr = 48000.0;
    Biquad kl1, kl2, kr1, kr2;
    int subLen = 4800, subCount = 0;
    double subSum = 0.0;
    std::array<double, 30> subs {};       // the last 30 x 100 ms
    int subPos = 0, subsFilled = 0;
    static constexpr int bins = 800;     // -70 .. +10 LUFS in 0.1 LU steps: the gated blocks, counted
    std::array<std::atomic<int>, bins> hist {};
    std::atomic<float> mom { -100.0f }, st { -100.0f }, tp { 0.0f };
};

/** the settings of the chain */
struct ChainSettings
{
    bool eqOn = true, dynOn = true, satOn = true, stereoOn = true, limOn = true;
    float hpFreq = 25.0f;
    float lsFreq = 100.0f, lsGain = 0.0f, b1Freq = 300.0f, b1Gain = 0.0f, b2Freq = 1500.0f, b2Gain = 0.0f,
          b3Freq = 4500.0f, b3Gain = 0.0f, hsFreq = 10000.0f, hsGain = 0.0f;
    float xLow = 150.0f, xHigh = 3000.0f, thLow = -18.0f, thMid = -20.0f, thHigh = -22.0f, ratio = 2.0f, speed = 0.5f;
    float sat = 0.1f;
    float width = 1.0f, monoBass = 120.0f;
    float gainDb = 4.0f, ceilingDb = -1.0f, release = 0.4f;
    float amount = 1.0f;
};

/** the mastering chain; the same code runs live and offline (the assistant's test runs) */
class Chain
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    void process (float* l, float* r, int n, const ChainSettings&);
    int latency() const { return look; }
    float limiterGrDb() const { return limGr.load(); }
    std::array<float, 3> bandGrDb() const { return { bandGr[0].load(), bandGr[1].load(), bandGr[2].load() }; }
    /** for the EQ curve on the screen */
    static void eqFilters (double sr, const ChainSettings&, std::array<Biquad, 6>&);

private:
    void updateFilters (const ChainSettings&);
    double sr = 48000.0;
    ChainSettings last; bool first = true;
    std::array<Biquad, 6> eqL, eqR;
    // LR4 crossovers: each = two 2nd-order Butterworths in a row
    struct LR4 { Biquad a, b; float process (float x) { return b.process (a.process (x)); } void reset() { a.reset(); b.reset(); } };
    LR4 lp1L, lp1R, hp1L, hp1R, lp2L, lp2R, hp2L, hp2R, apLpL, apLpR, apHpL, apHpR;
    std::array<float, 3> env {};
    std::array<std::atomic<float>, 3> bandGr {};
    LR4 sideLpL;
    // limiter
    int look = 72;
    std::vector<float> dl, dr;
    int dpos = 0;
    std::vector<long long> qi; std::vector<float> qv; int qh = 0, qn = 0, qcap = 1;   // the sliding minimum (no allocation while playing)
    std::vector<float> boxBuf; double boxSum = 0.0; int boxPos = 0;
    long long sampleIndex = 0;
    float relGain = 1.0f;
    std::array<float, 4> histL {}, histR {};
    std::atomic<float> limGr { 0.0f };
};

/** intersample peak estimate between x1 and x2 (from x0..x3), for the true-peak meter and the limiter */
float interPeak (float x0, float x1, float x2, float x3);

/** what the assistant found and decided */
struct Suggestion
{
    ChainSettings s;
    juce::StringArray notes;            // "what I did and why", in plain words
    float inLufs = -100.0f, outLufs = -100.0f, limiterGr = 0.0f;
    std::array<float, 6> bandDb {}, targetDb {};
};

/** the 7 styles the assistant knows (what a finished song of that style usually looks like) */
juce::StringArray styleNames();
juce::StringArray targetNames();
float targetLufs (int targetIndex, float custom);

/** the assistant: listens to a captured piece of the song (stereo), returns settings + notes */
Suggestion analyse (const std::vector<float>& l, const std::vector<float>& r, double sr, int style, float targetLufs);

/** the integrated loudness of a whole buffer (offline) */
float measureLufs (const std::vector<float>& l, const std::vector<float>& r, double sr);
} // namespace master
