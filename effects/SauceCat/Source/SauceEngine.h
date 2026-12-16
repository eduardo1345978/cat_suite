#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

/**
    Sauce-Cat: the "secret sauce" - one knob that makes a sound feel finished.

    It is the handful of small things a mixing engineer does to almost everything, all at once and all gently:

        in -> TILT (low shelf + high shelf: weight and shine)
           -> BODY (a soft bell in the low mids: thickness)
           -> WARMTH (2x oversampled, slightly asymmetric saturation: even harmonics, like a valve or tape)
           -> SPARKLE (an exciter: only the highs are saturated and a little of that is added back - "air" without hiss)
           -> GLUE (a slow, gentle bus compressor: everything sits together)
           -> WIDTH (the sides above ~300 Hz get a bit louder; the bass stays in the middle)
           -> AUTO GAIN (it comes out as loud as it went in, so you hear better, not just louder)
           -> MIX -> out

    The RECIPE decides how much of each ingredient one turn of SAUCE adds.
*/
namespace sauce
{
enum Recipe { Secret, Butter, Honey, Chili, Umami, Truffle, numRecipes };
juce::StringArray recipeNames();
juce::StringArray recipeHints();

/** How much of each ingredient a recipe uses at SAUCE = 100 %. */
struct Ingredients
{
    float lowDb, highDb;     // tilt: low shelf (~110 Hz) and high shelf (~9 kHz)
    float bodyDb;            // bell around 250 Hz
    float drive;             // warmth 0..1
    float asym;              // how much even harmonics (0 symmetric .. 1 very "valve")
    float sparkle;           // exciter amount 0..1
    float glue;              // compression 0..1
    float width;             // extra side level 0..1
    float tape;              // a soft treble roll-off from the saturation (tape) 0..1
};
const Ingredients& ingredients (int recipe);

struct Settings
{
    float sauce = 0.5f;      // 0..1, the one knob
    int recipe = Secret;
    float mix = 1.0f;        // 0..1
    float outDb = 0.0f;
    bool autoGain = true;
};

class Engine
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    int latencySamples() const noexcept { return latency; }
    void process (juce::AudioBuffer<float>&, const Settings&);

    // for the screen
    std::atomic<float> inLevel { 0.0f }, outLevel { 0.0f }, glueDb { 0.0f }, autoGainDb { 0.0f }, heat { 0.0f };

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float z1[2] {}, z2[2] {};
        void lowShelf (double sr, double f, double db);
        void highShelf (double sr, double f, double db);
        void bell (double sr, double f, double q, double db);
        void highPass (double sr, double f);
        void lowPass (double sr, double f);
        void clear() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
        inline float run (float x, int ch) noexcept
        {
            const float y = b0 * x + z1[ch];
            z1[ch] = b1 * x - a1 * y + z2[ch];
            z2[ch] = b2 * x - a2 * y;
            return y;
        }
    };

    double sr = 48000.0;
    int latency = 0;
    Biquad low, high, body, sparkHp, tapeLp, sideHp;
    float lastLow = 1e9f, lastHigh = 1e9f, lastBody = 1e9f, lastTape = -1.0f;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    juce::AudioBuffer<float> dry;
    std::vector<float> dryDelay[2]; int dryPos = 0;
    float env = 0.0f, gainRed = 1.0f;          // glue
    float dcX[2] {}, dcY[2] {};                // a DC blocker after the asymmetric saturation
    float inPow = 0.0f, outPow = 0.0f, autoG = 1.0f;
    juce::SmoothedValue<float> sauceSm, mixSm;
};
}
