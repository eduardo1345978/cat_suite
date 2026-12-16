#include "SauceEngine.h"

namespace sauce
{
juce::StringArray recipeNames() { return { "Secret", "Butter", "Honey", "Chili", "Umami", "Truffle" }; }

juce::StringArray recipeHints()
{
    return { "The cat's own: a bit of everything - warm, clear, glued, wide. Good on almost anything.",
             "Smooth and warm: softer top, round low end, gentle glue. Vocals, keys, pads, the mix bus.",
             "Sweet air and width: shine on top without harshness. Vocals, acoustic guitar, pads, hats.",
             "Hot and punchy: bright, driven, compressed. Drums, bass, synth leads, anything that must cut.",
             "Thick and savoury: weight in the low mids and the bass, dense. 808s, bass, thin synths.",
             "Vintage tape: saturated, a rolled-off top, glued and narrow-ish. Lo-fi, drums, the whole beat." };
}

const Ingredients& ingredients (int r)
{
    //                                lowDb highDb bodyDb drive asym sparkle glue width tape
    static const Ingredients t[numRecipes] {
        /* Secret  */ {  2.0f,  2.5f,  1.0f, 0.45f, 0.35f, 0.40f, 0.45f, 0.30f, 0.15f },
        /* Butter  */ {  2.5f, -1.0f,  1.5f, 0.50f, 0.55f, 0.10f, 0.50f, 0.10f, 0.45f },
        /* Honey   */ {  0.5f,  4.0f, -0.5f, 0.25f, 0.30f, 0.70f, 0.30f, 0.55f, 0.00f },
        /* Chili   */ {  1.5f,  3.5f,  0.5f, 0.85f, 0.20f, 0.55f, 0.75f, 0.20f, 0.05f },
        /* Umami   */ {  4.0f,  0.5f,  3.0f, 0.60f, 0.50f, 0.15f, 0.55f, 0.05f, 0.25f },
        /* Truffle */ {  2.0f, -2.5f,  1.5f, 0.75f, 0.60f, 0.05f, 0.65f, -0.15f, 0.85f },
    };
    return t[juce::jlimit (0, numRecipes - 1, r)];
}

//==============================================================================
static void rbj (float& b0, float& b1, float& b2, float& a1, float& a2, double B0, double B1, double B2, double A0, double A1, double A2)
{
    b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0); a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
}

void Engine::Biquad::lowShelf (double fs, double f, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), s = std::sin (w);
    const double al = s / 2.0 * std::sqrt (2.0), sa = 2.0 * std::sqrt (A) * al;
    rbj (b0, b1, b2, a1, a2, A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
         (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
}
void Engine::Biquad::highShelf (double fs, double f, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), s = std::sin (w);
    const double al = s / 2.0 * std::sqrt (2.0), sa = 2.0 * std::sqrt (A) * al;
    rbj (b0, b1, b2, a1, a2, A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
         (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
}
void Engine::Biquad::bell (double fs, double f, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
    rbj (b0, b1, b2, a1, a2, 1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}
void Engine::Biquad::highPass (double fs, double f)
{
    const double w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071);
    rbj (b0, b1, b2, a1, a2, (1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
}
void Engine::Biquad::lowPass (double fs, double f)
{
    const double w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * 0.7071);
    rbj (b0, b1, b2, a1, a2, (1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
}

//==============================================================================
void Engine::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    os = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    os->initProcessing ((size_t) juce::jmax (1, maxBlock));
    latency = (int) std::round (os->getLatencyInSamples());
    dry.setSize (2, juce::jmax (1, maxBlock));
    for (auto& d : dryDelay) d.assign ((size_t) juce::jmax (1, latency), 0.0f);   // exactly the wet path's latency
    sparkHp.highPass (sr, 3200.0);
    sideHp.highPass (sr, 300.0);
    sauceSm.reset (sr, 0.05); mixSm.reset (sr, 0.05);
    reset();
}

void Engine::reset()
{
    for (auto* b : { &low, &high, &body, &sparkHp, &tapeLp, &sideHp }) b->clear();
    if (os) os->reset();
    for (auto& d : dryDelay) std::fill (d.begin(), d.end(), 0.0f);
    dryPos = 0;
    env = 0.0f; gainRed = 1.0f;
    dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0f; inPow = outPow = 1e-6f; autoG = 1.0f;
    lastLow = lastHigh = lastBody = 1e9f; lastTape = -1.0f;
}

void Engine::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const int n = buffer.getNumSamples(), chans = juce::jmin (2, buffer.getNumChannels());
    if (n == 0 || chans == 0) return;
    const auto& ing = ingredients (s.recipe);
    sauceSm.setTargetValue (juce::jlimit (0.0f, 1.0f, s.sauce));
    mixSm.setTargetValue (juce::jlimit (0.0f, 1.0f, s.mix));
    const float k = sauceSm.getTargetValue();
    // a sauce knob feels right when the first half is subtle: the ingredients follow k^1.3
    const float amt = std::pow (k, 1.3f);

    // the EQ follows the knob (set once per block - they change slowly)
    const float lowDb = ing.lowDb * amt, highDb = ing.highDb * amt, bodyDb = ing.bodyDb * amt;
    if (std::abs (lowDb - lastLow) > 0.01f)   { low.lowShelf (sr, 110.0, lowDb); lastLow = lowDb; }
    if (std::abs (highDb - lastHigh) > 0.01f) { high.highShelf (sr, 9000.0, highDb); lastHigh = highDb; }
    if (std::abs (bodyDb - lastBody) > 0.01f) { body.bell (sr, 250.0, 0.8, bodyDb); lastBody = bodyDb; }
    const float tape = ing.tape * amt;
    if (std::abs (tape - lastTape) > 0.005f) { tapeLp.lowPass (sr, 20000.0 * std::pow (0.4, (double) tape)); lastTape = tape; }

    // keep the dry signal (delayed by the oversampling latency, so MIX never comb-filters)
    for (int c = 0; c < 2; ++c) dry.copyFrom (c, 0, buffer, juce::jmin (c, chans - 1), 0, n);

    float inSum = 0.0f;
    for (int c = 0; c < chans; ++c)
    {
        auto* x = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i)
        {
            inSum += x[i] * x[i];
            x[i] = body.run (high.run (low.run (x[i], c), c), c);
        }
    }

    // WARMTH: 2x oversampled soft saturation with a little asymmetry (even harmonics), level-compensated
    const float drive = 1.0f + 5.0f * ing.drive * amt;
    const float bias = 0.18f * ing.asym * amt;
    const float biasOut = std::tanh (bias);
    {
        juce::dsp::AudioBlock<float> block (buffer.getArrayOfWritePointers(), (size_t) chans, (size_t) n);
        auto up = os->processSamplesUp (block);
        for (size_t c = 0; c < up.getNumChannels(); ++c)
        {
            auto* x = up.getChannelPointer (c);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
                x[i] = (std::tanh (x[i] * drive + bias) - biasOut) / std::tanh (drive);   // normalised so small signals keep their level
        }
        os->processSamplesDown (block);
        // the asymmetry (even harmonics) also makes a little DC and sub rumble: a 15 Hz high-pass takes it out
        const float dcR = 1.0f - (float) (juce::MathConstants<double>::twoPi * 15.0 / sr);
        for (int c = 0; c < chans; ++c)
        {
            auto* x = buffer.getWritePointer (c);
            for (int i = 0; i < n; ++i) { const float y = x[i] - dcX[c] + dcR * dcY[c]; dcX[c] = x[i]; dcY[c] = y; x[i] = y; }
        }
    }

    // SPARKLE, TAPE, GLUE, WIDTH, AUTO GAIN, MIX
    const float spark = ing.sparkle * amt;
    const float glue = ing.glue * amt;
    const float ratio = 1.0f + 2.5f * glue;
    const float thrDb = -10.0f - 14.0f * glue;
    const float atk = std::exp (-1.0f / (0.012f * (float) sr)), rel = std::exp (-1.0f / (0.18f * (float) sr));
    const float width = ing.width * amt;
    const float agCoef = std::exp (-1.0f / (0.45f * (float) sr));
    const float outGain = juce::Decibels::decibelsToGain (s.outDb);
    float outSum = 0.0f, grMin = 1.0f;
    const int dlen = (int) dryDelay[0].size();

    auto* L = buffer.getWritePointer (0);
    auto* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int i = 0; i < n; ++i)
    {
        float l = L[i], r = R ? R[i] : L[i];
        // sparkle: saturate only the top and add a little back
        if (spark > 0.001f)
        {
            const float hl = sparkHp.run (l, 0), hr = sparkHp.run (r, 1);
            l += spark * 0.6f * std::tanh (hl * 4.0f) * 0.5f;
            r += spark * 0.6f * std::tanh (hr * 4.0f) * 0.5f;
        }
        if (tape > 0.005f) { l = tapeLp.run (l, 0); r = tapeLp.run (r, 1); }

        // glue: a feed-forward RMS-ish compressor on the linked stereo level, soft knee
        const float lev = std::sqrt (0.5f * (l * l + r * r)) + 1e-9f;
        env = lev > env ? atk * env + (1 - atk) * lev : rel * env + (1 - rel) * lev;
        const float overDb = juce::Decibels::gainToDecibels (env) - thrDb;
        float grDb = 0.0f;
        if (glue > 0.001f && overDb > -6.0f)
        {
            const float knee = 6.0f;
            const float o = overDb < knee ? (overDb + knee) * (overDb + knee) / (4.0f * knee) : overDb;   // soft knee
            grDb = -o * (1.0f - 1.0f / ratio);
        }
        const float gr = juce::Decibels::decibelsToGain (grDb);
        grMin = juce::jmin (grMin, gr);
        l *= gr; r *= gr;

        // width: louder sides above ~300 Hz, so the bass stays centred
        if (std::abs (width) > 0.001f)
        {
            const float m = 0.5f * (l + r), sd = 0.5f * (l - r);
            const float sHi = sideHp.run (sd, 0);
            const float s2 = sd + sHi * width;
            l = m + s2; r = m - s2;
        }

        // auto gain: match the loudness of the input (slowly, so it doesn't pump)
        const float il = dryDelay[0][(size_t) dryPos], ir = dryDelay[1][(size_t) dryPos];   // the input, delayed like the wet
        inPow = agCoef * inPow + (1 - agCoef) * 0.5f * (il * il + ir * ir);
        outPow = agCoef * outPow + (1 - agCoef) * 0.5f * (l * l + r * r);
        if (s.autoGain && inPow > 1e-8f && outPow > 1e-8f)
        {
            const float target = juce::jlimit (0.25f, 2.0f, std::sqrt (inPow / outPow));
            autoG += (target - autoG) * 0.0005f;
        }
        else autoG += (1.0f - autoG) * 0.001f;
        l *= autoG; r *= autoG;

        const float mx = mixSm.getNextValue();
        sauceSm.getNextValue();
        l = (il + (l - il) * mx) * outGain;
        r = (ir + (r - ir) * mx) * outGain;

        dryDelay[0][(size_t) dryPos] = dry.getSample (0, i);
        dryDelay[1][(size_t) dryPos] = dry.getSample (1, i);
        if (++dryPos >= dlen) dryPos = 0;

        L[i] = l; if (R) R[i] = r;
        outSum += 0.5f * (l * l + r * r);
    }

    inLevel = std::sqrt (inSum / (float) (n * chans));
    outLevel = std::sqrt (outSum / (float) n);
    glueDb = juce::Decibels::gainToDecibels (grMin);
    autoGainDb = juce::Decibels::gainToDecibels (autoG);
    heat = amt * ing.drive;
}
}
