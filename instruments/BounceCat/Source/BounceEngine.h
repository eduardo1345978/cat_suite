#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

/*  Bounce-Cat. Every key drops a ball from a height (harder key = higher). Gravity pulls it down; when it hits the
    floor it loses some speed (BOUNCE) and flies up again - lower each time, so the hits come faster and faster:
    tak ... tak .. tak . tak-tak-trrrr. Every hit strikes a little resonating object (wood, glass, a bell...),
    as loud as the hit was hard. CLIMB moves each next bounce up or down the scale, so one key plays a melody. */
namespace bounce
{
    enum Material { Wood, Glass, Bell, Pluck, Kalimba, Metal, numMaterials };
    enum Scale { Major, Minor, Pentatonic, Chromatic, numScales };
    juce::StringArray materialNames();
    juce::StringArray scaleNames();

    struct Settings
    {
        int material = Glass, scale = Pentatonic, climb = 1;
        float fall = 0.45f;       // seconds for the first fall (from the top)
        float bounce = 0.78f;     // how much speed survives each hit
        float tone = 0.6f;        // dark .. bright
        float decay = 0.5f;       // short .. long ring
        bool repeat = true;       // while you hold the key, a new ball drops when the old one stops
        float room = 0.35f, outDb = 0.0f;
    };

    constexpr int maxBalls = 16;

    class Engine
    {
    public:
        void prepare (double sampleRate);
        void noteOn (int note, float velocity, const Settings&);
        void noteOff (int note);
        void allOff();
        void process (juce::AudioBuffer<float>&, int start, int n, const Settings&);

        // for the screen
        std::array<std::atomic<float>, maxBalls> height {}, flash {};
        std::array<std::atomic<int>, maxBalls> ballNote {};
        std::array<std::atomic<bool>, maxBalls> ballOn {};

    private:
        struct Ball { bool active = false, held = false; int note = 60, hits = 0; float vel = 1, h = 1, v = 0, drop = 1, pan = 0; };
        struct Partial { float re = 0, im = 0, cr = 1, ci = 0, decay = 0.999f; };
        struct Hit { bool active = false; std::array<Partial, 5> p; int n = 0; float pan = 0, level = 0, click = 0; float age = 0; };

        void drop (Ball&, const Settings&);
        void strike (const Ball&, float strength, const Settings&);
        int pitchFor (const Ball&, int hitIndex, const Settings&) const;

        std::array<Ball, maxBalls> balls;
        std::array<Hit, 64> hits;
        double sr = 44100.0;
        float dt = 1.0f / 44100.0f;
        juce::Reverb reverb;
        uint32_t seed = 22222;
        float rnd() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return (float) (seed & 0xffffff) / (float) 0x800000 - 1.0f; }
    };
}
