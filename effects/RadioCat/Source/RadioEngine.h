#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>

/*  Radio-Cat: the sound goes "on air" and comes back through an old receiver.
      TUNE      the dial. A few stations sit on it; ON a station you hear your sound, between them only the air:
                hiss, crackle, the whistle of a station you are almost on, and on shortwave someone sending morse.
      BAND      AM (warm, narrow, whistles), FM (clean but hissy off-station), SHORTWAVE (fading, phasing, morse),
                POLICE (a squelch that cuts in and out, crushed), WALKIE (8-bit, and a beep when you stop talking)
      STATIC    how bad the reception is          FADING   the weather: the signal swells and sinks
      SPEAKER   a tiny pocket radio .. a big old wooden one          SCAN  the needle sweeps by itself, in time */
namespace radio
{
    enum Band { AM, FM, Shortwave, Police, Walkie, numBands };
    juce::StringArray bandNames();
    juce::StringArray scanNames();
    constexpr int numStations = 5;
    constexpr float stations[numStations] { 0.12f, 0.31f, 0.55f, 0.78f, 0.93f };

    struct Settings
    {
        float tune = 0.31f;
        int band = AM;
        float staticAmt = 0.4f, fading = 0.3f, speaker = 0.4f, mix = 1.0f, outDb = 0.0f;
        int scan = 0;                 // 0 off, then one sweep every 1, 2, 4, 8 bars
        double bpm = 120.0, ppq = 0.0;
        bool playing = false;
    };

    class Engine
    {
    public:
        void prepare (double sampleRate);
        void process (juce::AudioBuffer<float>&, const Settings&);
        std::atomic<float> dial { 0.31f }, signal { 0.0f }, level { 0.0f };   // for the screen

    private:
        struct Biquad
        {
            float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
            void set (bool high, double sr, float f, float q = 0.707f)
            {
                const float w = 2.0f * juce::MathConstants<float>::pi * juce::jlimit (10.0f, (float) sr * 0.45f, f) / (float) sr;
                const float c = std::cos (w), al = std::sin (w) / (2.0f * q), a0 = 1.0f + al;
                if (high) { b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = (1 + c) / 2 / a0; }
                else      { b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0;  b2 = (1 - c) / 2 / a0; }
                a1 = -2 * c / a0; a2 = (1 - al) / a0;
            }
            float run (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
            void reset() { z1 = z2 = 0; }
        };
        float rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed & 0xffffff) / (float) 0x800000 - 1.0f; }

        double sr = 44100.0;
        Biquad hp1, hp2, lp1, lp2, noiseLp, spkHp, spkLp;
        uint32_t seed = 777;
        float whistlePh = 0, crackle = 0, fadeGain = 1, fadeTarget = 1, fadeTimer = 0, phaseLfo = 0;
        std::array<float, 2048> comb {}; int combPos = 0;
        float morsePh = 0, morseTimer = 0, morseOn = 0, morseEnv = 0;
        float squelchEnv = 0, burst = 0, inEnv = 0, talking = 0, beepLeft = 0, beepPh = 0, crushHold = 0, crushCount = 0;
        float dialSmooth = 0.31f, freeScan = 0;
        bool squelchOpen = false;
    };
}
