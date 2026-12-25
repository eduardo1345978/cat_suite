#include "CanvasEngine.h"
#include <cmath>

namespace canvas
{
namespace
{
constexpr float lowestTop = 32.70f;   // mip k plays notes up to C1 * 2^k
inline float mtof (float n) { return 440.0f * std::pow (2.0f, (n - 69.0f) / 12.0f); }
}

TableMaker::TableMaker() : a (1024, 0.0f), b (4096, 0.0f) {}

void TableMaker::make (const std::vector<Rgb>& row, Table& out, double sampleRate)
{
    // 1. the line -> one cycle: brightness, plus a little "red minus blue" so the colours matter too
    const int n = 512;
    std::fill (a.begin(), a.end(), 0.0f);
    float mean = 0;
    for (int i = 0; i < n; ++i)
    {
        const auto& c = row[(size_t) (i * (int) row.size() / n)];
        a[(size_t) i] = 0.75f * (0.3f * c.r + 0.59f * c.g + 0.11f * c.b) + 0.25f * (c.r - c.b);
        mean += a[(size_t) i];
    }
    mean /= (float) n;
    float energy = 0;
    for (int i = 0; i < n; ++i) { a[(size_t) i] -= mean; energy += a[(size_t) i] * a[(size_t) i]; }
    if (energy < 1.0e-4f)   // a flat line has no sound in it: then a soft sine, so a note is never silent
        for (int i = 0; i < n; ++i) a[(size_t) i] = 0.1f * std::sin (2 * juce::MathConstants<float>::pi * (float) i / (float) n);

    // 2. into harmonics (FFT)
    small.performRealOnlyForwardTransform (a.data());   // a = [re0, im0, re1, im1, ...]

    // 3. one table per octave: high notes get fewer harmonics, so nothing above half the sample rate (no aliasing)
    float scale = 0;
    for (int k = 0; k < numMips; ++k)
    {
        const float top = lowestTop * std::pow (2.0f, (float) k);
        const int maxH = juce::jlimit (1, 255, (int) std::floor (sampleRate * 0.45 / top));
        std::fill (b.begin(), b.end(), 0.0f);
        for (int h = 1; h <= maxH; ++h)
        {
            const float re = a[(size_t) (2 * h)], im = a[(size_t) (2 * h + 1)];
            b[(size_t) (2 * h)] = re;       b[(size_t) (2 * h + 1)] = im;
            b[(size_t) (2 * (2048 - h))] = re; b[(size_t) (2 * (2048 - h) + 1)] = -im;   // the mirror half
        }
        big.performRealOnlyInverseTransform (b.data());
        auto& t = out.mip[(size_t) k];
        if (k == 0)
        {
            float peak = 0;
            for (int i = 0; i < tableSize; ++i) peak = std::max (peak, std::abs (b[(size_t) i]));
            scale = peak > 1.0e-9f ? 1.0f / peak : 0.0f;   // every octave gets the same scale, so all notes are equally loud
        }
        for (int i = 0; i < tableSize; ++i) t[(size_t) i] = b[(size_t) i] * scale;
        t[(size_t) tableSize] = t[0];
    }
}

//==============================================================================
Engine::Engine() = default;

void Engine::prepare (double sampleRate)
{
    sr = sampleRate;
    reverb.setSampleRate (sampleRate);
    allOff();
    lvl = 0;
}

Table& Engine::tableToFill()
{
    const int p = pending.exchange (-1);   // a table the audio thread has not taken yet can be painted over
    if (p >= 0) fillSlot = p;
    else
    {
        const int mask = inUse.load();
        for (int s = 0; s < 3; ++s) if ((mask & (1 << s)) == 0) { fillSlot = s; break; }
    }
    return slots[(size_t) fillSlot];
}

void Engine::publish() { pending.store (fillSlot); }

float Engine::readTable (const Table& t, int mip, double ph) const
{
    const auto& m = t.mip[(size_t) mip];
    const double x = ph * tableSize;
    const int i = (int) x;
    const float f = (float) (x - i);
    return m[(size_t) i] + (m[(size_t) i + 1] - m[(size_t) i]) * f;
}

void Engine::start (int note, int root, float vel, float pan, const Settings& s)
{
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.age < v->age) v = &x; }   // steal the oldest
    v->note = note; v->root = root; v->on = true; v->releasing = false; v->attacking = true;
    v->target = mtof ((float) note);
    v->freq = (s.glide > 0.01f && lastFreq > 0) ? lastFreq : v->target;
    lastFreq = v->target;
    v->vel = 0.35f + 0.65f * vel; v->pan = pan; v->env = 0; v->age = ++ageCounter;
    v->phase[0] = 0; v->phase[1] = 0.37;
    v->lp1 = v->lp2 = v->lpR1 = v->lpR2 = 0;
    // strong colours = wider: the two copies of the voice drift apart up to ~14 cents
    v->detune = (0.002f + 0.006f * s.width) * (0.4f + s.mood.colourful);
}

void Engine::noteOn (int note, float velocity, const Settings& s)
{
    start (note, note, velocity, 0.0f, s);
    if (s.chord)   // the mood of the colours adds the rest of the chord
    {
        const auto iv = moodChord (s.mood.chord);
        for (size_t i = 0; i < iv.size(); ++i)
            start (note + iv[i], note, velocity * 0.8f, (i % 2 == 0 ? -0.4f : 0.4f), s);
    }
}

void Engine::noteOff (int note)
{
    for (auto& v : voices) if (v.on && v.root == note) v.releasing = true;
}

void Engine::allOff()
{
    for (auto& v : voices) { v.on = false; v.releasing = false; v.env = 0; v.note = v.root = -1; }
}

void Engine::process (juce::AudioBuffer<float>& buf, int start0, int num, const Settings& s)
{
    if (num <= 0) return;
    if (const int p = pending.exchange (-1); p >= 0)   // a new table from the picture: fade over to it
    {
        prev = cur; cur = p; fade = (prev == cur) ? 1.0f : 0.0f;
        inUse.store ((1 << cur) | (1 << prev));
    }
    const float fadeStep = 1.0f / (0.04f * (float) sr);
    const float atk = 1.0f / std::max (1.0f, s.attack * (float) sr);
    const float rel = std::exp (-1.0f / std::max (1.0f, s.release * (float) sr / 4.0f));
    const float dec = std::exp (-1.0f / (0.6f * (float) sr));
    const float glideK = s.glide > 0.01f ? 1.0f - std::exp (-1.0f / (s.glide * 0.4f * (float) sr)) : 1.0f;
    // TONE opens the filter; light pictures open it more
    const float baseCut = 180.0f * std::pow (2.0f, s.tone * 7.0f) * (0.55f + 0.9f * s.mood.bright);
    float* L = buf.getWritePointer (0, start0);
    float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1, start0) : nullptr;
    const Table& tc = slots[(size_t) cur];
    const Table& tp = slots[(size_t) prev];
    int active = 0;
    float fadeEnd = fade;

    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++active;
        float fd = fade;
        // the filter is set once per block (cheap) from where the envelope is now
        const float cut = juce::jlimit (40.0f, (float) sr * 0.42f, baseCut * (1.0f + 1.5f * v.env * v.vel));
        const float g = std::tan (juce::MathConstants<float>::pi * cut / (float) sr), G = g / (1 + g);
        const float pl = std::sqrt (0.5f * (1 - v.pan)), pr = std::sqrt (0.5f * (1 + v.pan));
        for (int i = 0; i < num; ++i)
        {
            if (v.releasing) v.env *= rel;
            else if (v.attacking) { v.env += atk; if (v.env >= 1.0f) { v.env = 1.0f; v.attacking = false; } }
            else v.env = 0.8f + (v.env - 0.8f) * dec;   // a little decay to 80 %
            if (v.releasing && v.env < 1.0e-4f) { v.on = false; break; }
            v.freq += (v.target - v.freq) * glideK;
            const int mip = juce::jlimit (0, numMips - 1, (int) std::ceil (std::log2 (std::max (1.0f, v.freq * (1 + v.detune)) / lowestTop)));
            float o[2];
            for (int c = 0; c < 2; ++c)
            {
                const float f = v.freq * (c == 0 ? 1 - v.detune : 1 + v.detune);
                const float a = readTable (tc, mip, v.phase[c]);
                o[c] = fd >= 1.0f ? a : a * fd + readTable (tp, mip, v.phase[c]) * (1 - fd);
                v.phase[c] += f / sr;
                if (v.phase[c] >= 1.0) v.phase[c] -= 1.0;
            }
            fd = std::min (1.0f, fd + fadeStep);
            // two one-pole low-passes in a row per side (12 dB / oct), the 2 copies go left and right
            v.lp1 += G * (o[0] - v.lp1); v.lp2 += G * (v.lp1 - v.lp2);
            v.lpR1 += G * (o[1] - v.lpR1); v.lpR2 += G * (v.lpR1 - v.lpR2);
            const float amp = v.env * v.vel * 0.22f;
            const float l = v.lp2 * amp, r = v.lpR2 * amp;
            const float w = 0.5f + 0.5f * s.width;
            L[i] += (l * w + r * (1 - w)) * pl * 1.414f;
            if (R != nullptr) R[i] += (r * w + l * (1 - w)) * pr * 1.414f;
        }
        fadeEnd = fd;
    }
    fade = active > 0 ? fadeEnd : std::min (1.0f, fade + fadeStep * (float) num);
    voicesOn.store (active);

    // a room around it
    revParams.roomSize = 0.55f + 0.4f * s.space; revParams.damping = 0.45f;
    revParams.wetLevel = s.space * 0.55f; revParams.dryLevel = 1.0f - s.space * 0.35f; revParams.width = 1.0f;
    reverb.setParameters (revParams);
    if (R != nullptr) reverb.processStereo (L, R, num); else reverb.processMono (L, num);

    const float out = juce::Decibels::decibelsToGain (s.outDb);
    float sum = 0;
    for (int i = 0; i < num; ++i)
    {
        L[i] *= out; if (R != nullptr) R[i] *= out;
        sum += L[i] * L[i];
    }
    const float rms = std::sqrt (sum / (float) num);
    lvl = std::max (rms, lvl * 0.9f);
    level.store (lvl);
}
}
