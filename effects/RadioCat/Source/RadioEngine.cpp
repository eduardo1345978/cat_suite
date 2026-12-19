#include "RadioEngine.h"

namespace radio
{
juce::StringArray bandNames() { return { "AM", "FM", "Shortwave", "Police", "Walkie" }; }
juce::StringArray scanNames() { return { "Scan off", "Scan 1 bar", "Scan 2 bars", "Scan 4 bars", "Scan 8 bars" }; }

namespace
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    // how wide a station is on the dial, and the radio's own passband, per band
    const float width[numBands]  { 0.030f, 0.020f, 0.018f, 0.035f, 0.050f };
    const float lowCut[numBands] { 280.0f, 60.0f, 350.0f, 450.0f, 550.0f };
    const float highCut[numBands]{ 3600.0f, 12000.0f, 3000.0f, 2600.0f, 2400.0f };
}

void Engine::prepare (double sampleRate)
{
    sr = sampleRate;
    for (auto* b : { &hp1, &hp2, &lp1, &lp2, &noiseLp, &spkHp, &spkLp }) b->reset();
    comb.fill (0.0f);
}

void Engine::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const int n = buffer.getNumSamples(), chs = buffer.getNumChannels();
    if (n == 0 || chs == 0) return;
    float* L = buffer.getWritePointer (0);
    float* R = chs > 1 ? buffer.getWritePointer (1) : nullptr;
    const int band = juce::jlimit (0, numBands - 1, s.band);
    const float dt = 1.0f / (float) sr;

    // ---- where the needle is: the knob, or SCAN sweeping across the dial once every few bars, in time with the song ----
    float tune = s.tune;
    if (s.scan > 0)
    {
        static const double barsPerSweep[5] { 0, 1, 2, 4, 8 };
        const double beats = barsPerSweep[juce::jlimit (0, 4, s.scan)] * 4.0;
        double pos;
        if (s.playing) pos = std::fmod (s.ppq / beats, 1.0);
        else { freeScan += (float) (n / sr * s.bpm / 60.0 / beats); freeScan -= std::floor (freeScan); pos = freeScan; }
        tune = (float) (0.04 + 0.92 * (0.5 - 0.5 * std::cos (pos * juce::MathConstants<double>::twoPi)));   // there and back, slowing at the ends
    }

    // ---- the radio's passband, and the speaker it plays through ----
    hp1.set (true, sr, lowCut[band]); hp2.set (true, sr, lowCut[band]);
    lp1.set (false, sr, highCut[band]); lp2.set (false, sr, highCut[band]);
    spkHp.set (true, sr, 520.0f - 440.0f * s.speaker, 0.9f);                 // a small speaker has no bass
    spkLp.set (false, sr, 2800.0f + 7000.0f * s.speaker, 1.1f);              // ... and a little resonant bump
    noiseLp.set (false, sr, band == FM ? 9000.0f : 5000.0f);
    const float mix = s.mix, outGain = juce::Decibels::decibelsToGain (s.outDb);
    float sigMax = 0, lvl = 0;

    for (int i = 0; i < n; ++i)
    {
        dialSmooth += (tune - dialSmooth) * 0.0015f;   // the needle has a little weight
        // the nearest station: how clearly we receive it, and how far off we are (for the whistle)
        float clarity = 0, offset = 1;
        for (float st : stations)
        {
            const float d = dialSmooth - st;
            const float c = std::exp (-(d * d) / (width[band] * width[band]));
            if (c > clarity) { clarity = c; offset = d; }
        }
        // FADING: the weather - the signal slowly swells and sinks (shortwave the most)
        if ((fadeTimer -= dt) <= 0) { fadeTimer = 0.4f + 1.6f * (0.5f + 0.5f * rnd()); fadeTarget = 1.0f - s.fading * (band == Shortwave ? 0.95f : 0.6f) * (0.5f + 0.5f * rnd()); }
        fadeGain += (fadeTarget - fadeGain) * 0.00008f;
        float recv = clarity * fadeGain;
        if (band == FM) recv = juce::jlimit (0.0f, 1.0f, (recv - 0.25f) * 1.6f);   // FM "captures": a weak station simply vanishes

        const float dry = R != nullptr ? 0.5f * (L[i] + R[i]) : L[i];
        float x = dry * recv;
        // AM and shortwave: the carrier distorts a little, warm
        if (band == AM || band == Shortwave) x = std::tanh (x * 1.6f) * 0.8f;
        // shortwave: selective fading - a slowly moving notch from the signal arriving twice
        if (band == Shortwave)
        {
            phaseLfo += 0.23f * dt; if (phaseLfo > 1) phaseLfo -= 1;
            const float delay = 40.0f + 30.0f * std::sin (twoPi * phaseLfo) * s.fading;
            comb[(size_t) combPos] = x;
            const int rd = (combPos - (int) delay + (int) comb.size()) % (int) comb.size();
            x = 0.6f * x + 0.4f * comb[(size_t) rd];
            combPos = (combPos + 1) % (int) comb.size();
        }

        // ---- the air between stations ----
        const float off = 1.0f - clarity;
        const float hiss = noiseLp.run (rnd()) * (0.04f + 0.25f * s.staticAmt) * (band == FM ? (0.3f + 1.2f * off) : (0.25f + 0.75f * off));
        if (rnd() > 1.0f - (0.0004f + 0.004f * s.staticAmt) * (0.3f + off)) crackle = (0.2f + 0.6f * std::abs (rnd())) * s.staticAmt;
        crackle *= 0.93f;
        float air = hiss + crackle * rnd();
        // the whistle of a station you are almost tuned to (AM / shortwave): its pitch falls as you get closer
        if ((band == AM || band == Shortwave) && std::abs (offset) < 0.09f)
        {
            whistlePh += twoPi * (std::abs (offset) * 9000.0f + 40.0f) * dt; if (whistlePh > twoPi) whistlePh -= twoPi;
            air += std::sin (whistlePh) * 0.06f * s.staticAmt * (1.0f - clarity) * (1.0f - std::abs (offset) / 0.09f);
        }
        // shortwave: someone far away sending morse
        if (band == Shortwave)
        {
            if ((morseTimer -= dt) <= 0)
            {
                const float r = 0.5f + 0.5f * rnd();
                morseOn = morseOn > 0 ? 0.0f : 1.0f;
                morseTimer = morseOn > 0 ? (r < 0.6f ? 0.07f : 0.21f) : (r < 0.7f ? 0.07f : 0.3f);
            }
            morseEnv += (morseOn - morseEnv) * 0.01f;
            morsePh += twoPi * 720.0f * dt; if (morsePh > twoPi) morsePh -= twoPi;
            air += std::sin (morsePh) * morseEnv * 0.05f * off * (0.3f + s.staticAmt);
        }
        float y = x + air;

        // POLICE: a squelch - silent until a signal opens it, with a "kssh" burst every time it opens or closes
        if (band == Police)
        {
            const float lvlIn = std::abs (x);
            squelchEnv = juce::jmax (lvlIn, squelchEnv * 0.9995f);
            const bool nowOpen = squelchEnv > 0.02f;
            if (nowOpen != squelchOpen) { squelchOpen = nowOpen; burst = 0.5f * (0.4f + s.staticAmt); }
            burst *= 0.9993f;
            y = (squelchOpen ? std::tanh (x * 3.0f) * 0.6f + air * 0.3f : 0.0f) + burst * rnd() * (burst > 0.01f ? 1.0f : 0.0f);
        }
        // WALKIE: 8 bits at 8 kHz, and a "roger beep" when you stop talking
        if (band == Walkie)
        {
            inEnv = juce::jmax (std::abs (x), inEnv * 0.9997f);
            if (inEnv > 0.03f) talking = 1.0f;
            else if (talking > 0 && inEnv < 0.008f) { talking = 0; beepLeft = 0.13f; }
            if ((crushCount += 8000.0f / (float) sr) >= 1.0f) { crushCount -= 1.0f; crushHold = std::round (y * 127.0f) / 127.0f; }
            y = crushHold;
            if (beepLeft > 0) { beepLeft -= dt; beepPh += twoPi * 1250.0f * dt; y += std::sin (beepPh) * 0.12f; }
        }

        // through the radio's narrow passband and its little speaker
        y = lp2.run (lp1.run (hp2.run (hp1.run (y))));
        y = spkLp.run (spkHp.run (y));
        y = std::tanh (y * 1.3f) / 1.3f * 1.25f;          // a small speaker pushed a bit too hard

        const float out = (dry * (1.0f - mix) + y * mix) * outGain;
        L[i] = out; if (R != nullptr) R[i] = out;         // a radio is mono
        sigMax = juce::jmax (sigMax, recv);
        lvl = juce::jmax (lvl, std::abs (out));
    }
    for (int c = 2; c < chs; ++c) buffer.clear (c, 0, n);
    dial = dialSmooth; signal = sigMax; level = lvl;
}
}
