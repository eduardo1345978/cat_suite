#include "GrainEngine.h"

namespace grain
{
void Engine::prepare (double sampleRate, int blockSize)
{
    sr = sampleRate > 0 ? sampleRate : 48000.0;
    memLen = (int) (sr * memorySeconds);
    memL.assign ((size_t) memLen, 0.0f);
    memR.assign ((size_t) memLen, 0.0f);
    toneFilter.prepare ({ sr, (juce::uint32) juce::jmax (16, blockSize), 2 });
    toneFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    reset();
}

void Engine::reset()
{
    writePos = 0; filled = 0;
    std::fill (memL.begin(), memL.end(), 0.0f);
    std::fill (memR.begin(), memR.end(), 0.0f);
    for (auto& g : grains) g.on = false;
    untilNext = 0.0;
    fbL = fbR = 0.0f;
    toneFilter.reset();
    for (auto& o : overview) o.store (0.0f);
    for (auto& p : grainPos) p.store (-1.0f);
}

/** A smooth read between samples (4-point Hermite), so pitched grains stay clean. */
float Engine::read (const std::vector<float>& buf, double pos) const
{
    while (pos < 0) pos += memLen;
    const int i = (int) pos;
    const float f = (float) (pos - i);
    auto at = [&] (int k) { k %= memLen; if (k < 0) k += memLen; return buf[(size_t) k]; };
    const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}

/** The grain's fade in / out: a Hann curve (soft) ... a flat top with short fades (punchy). */
float Engine::windowAt (float x) const
{
    const float edge = 0.5f - 0.42f * settings.window;          // how much of the grain is fade
    if (x < edge)        return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * x / edge);
    if (x > 1.0f - edge) return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (1.0f - x) / edge);
    return 1.0f;
}

void Engine::spawn()
{
    Grain* g = nullptr;
    for (auto& x : grains) if (! x.on) { g = &x; break; }
    if (g == nullptr) return;                                   // all busy: skip this one

    const auto& s = settings;
    g->length = juce::jmax (16, (int) (s.size * sr));
    // the pitch: PITCH plus a random SPREAD, free or locked to octaves (and fifths)
    float semis = s.pitch;
    if (s.pitchSpread > 0.0f)
    {
        const float r = (rnd.nextFloat() * 2.0f - 1.0f) * s.pitchSpread;
        if (s.pitchMode == 0) semis += r;
        else
        {
            static const float octs[] { -24, -12, 0, 12, 24 }, fifths[] { -24, -17, -12, -5, 0, 7, 12, 19, 24 };
            const float* set = s.pitchMode == 1 ? octs : fifths;
            const int n = s.pitchMode == 1 ? 5 : 9;
            float best = 0.0f, bestD = 1.0e9f;
            for (int k = 0; k < n; ++k) if (std::abs (set[k]) <= s.pitchSpread + 0.5f && std::abs (set[k] - r) < bestD) { bestD = std::abs (set[k] - r); best = set[k]; }
            semis += best;
        }
    }
    semis = juce::jlimit (-36.0f, 24.0f, semis);
    double rate = std::pow (2.0, semis / 12.0);
    if (rnd.nextFloat() < s.reverse) rate = -rate;
    g->rate = rate;

    // where it reads: POSITION seconds back, scattered by SPRAY; far enough back that a fast grain never overtakes the writing head
    const double need = (double) g->length * juce::jmax (0.0, rate) + 64.0;
    double back = (double) s.position * sr + (rnd.nextDouble() * 2.0 - 1.0) * s.spray * sr * 0.5;
    const double far = juce::jmax (need, (double) memLen - (double) g->length * std::abs (rate) - 64.0);
    back = juce::jlimit (need, far, back + (rate < 0 ? (double) g->length * -rate : 0.0));
    g->pos = (double) writePos - back;
    if (g->pos < 0) g->pos += memLen;
    g->age = 0;

    const float pan = 0.5f + (rnd.nextFloat() - 0.5f) * s.width;
    g->gl = std::cos (pan * juce::MathConstants<float>::halfPi);
    g->gr = std::sin (pan * juce::MathConstants<float>::halfPi);
    g->on = true;
}

void Engine::process (juce::AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();
    float* l = buffer.getWritePointer (0);
    float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : l;
    const auto& s = settings;

    // the louder the cloud (many long grains at once), the more each grain is turned down
    const float overlap = juce::jmax (1.0f, s.density * s.size);
    const float grainGain = 1.0f / std::sqrt (overlap);
    toneFilter.setCutoffFrequency (200.0f * std::pow (90.0f, s.tone));     // 200 Hz .. 18 kHz
    const float mix = s.mix, g = juce::Decibels::decibelsToGain (s.level);
    const float fb = s.feedback * 0.85f;

    int active = 0;
    for (int i = 0; i < n; ++i)
    {
        const float inL = l[i], inR = r[i];

        // the next grain? (random gaps around 1 / DENSITY, so it never sounds like a machine gun)
        untilNext -= 1.0;
        if (untilNext <= 0.0)
        {
            spawn();
            const double mean = sr / juce::jmax (0.5f, s.density);
            untilNext += mean * (0.35 + 1.3 * rnd.nextDouble());
        }

        float wl = 0.0f, wr = 0.0f;
        for (auto& gr : grains)
        {
            if (! gr.on) continue;
            const float w = windowAt ((float) gr.age / (float) gr.length);
            wl += read (memL, gr.pos) * w * gr.gl;
            wr += read (memR, gr.pos) * w * gr.gr;
            gr.pos += gr.rate;
            if (gr.pos >= memLen) gr.pos -= memLen;
            if (gr.pos < 0) gr.pos += memLen;
            if (++gr.age >= gr.length) gr.on = false;
        }
        wl *= grainGain * 1.4f; wr *= grainGain * 1.4f;
        wl = toneFilter.processSample (0, wl);
        wr = toneFilter.processSample (1, wr);

        // record the input (plus FEEDBACK of the grains) unless FROZEN
        if (! s.freeze || filled < (int) (2.0 * sr))
        {
            fbL = std::tanh (wl * fb); fbR = std::tanh (wr * fb);
            memL[(size_t) writePos] = inL + fbL;
            memR[(size_t) writePos] = inR + fbR;
            if (++writePos >= memLen) writePos = 0;
            if (filled < memLen) ++filled;
            // the overview for the screen: one peak per slice of the memory
            overviewPeak = juce::jmax (overviewPeak, std::abs (inL) + std::abs (inR));
            if (++overviewCounter >= memLen / overviewSize)
            {
                overview[(size_t) overviewHead].store (overviewPeak * 0.5f);
                overviewHead = (overviewHead + 1) % overviewSize;
                overviewNewest.store (overviewHead);
                overviewPeak = 0.0f; overviewCounter = 0;
            }
        }

        float ol = (inL * (1.0f - mix) + wl * mix) * g;
        float orr = (inR * (1.0f - mix) + wr * mix) * g;
        if (! std::isfinite (ol)) ol = 0.0f;
        if (! std::isfinite (orr)) orr = 0.0f;
        l[i] = ol;
        if (r != l) r[i] = orr;
    }

    // for the screen: where the grains are reading (0 = 8 s ago .. 1 = now)
    int k = 0;
    for (auto& gr : grains)
    {
        if (! gr.on) continue;
        ++active;
        if (k < (int) grainPos.size())
        {
            double back = writePos - gr.pos; if (back < 0) back += memLen;
            grainPos[(size_t) k].store (1.0f - (float) (back / memLen));
            grainAmp[(size_t) k].store (windowAt ((float) gr.age / (float) gr.length));
            ++k;
        }
    }
    for (; k < (int) grainPos.size(); ++k) grainPos[(size_t) k].store (-1.0f);
    activeGrains.store (active);
}
} // namespace grain
