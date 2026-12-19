#include "BounceEngine.h"

namespace bounce
{
juce::StringArray materialNames() { return { "Wood", "Glass", "Bell", "Pluck", "Kalimba", "Metal" }; }
juce::StringArray scaleNames()    { return { "Major", "Minor", "Pentatonic", "Chromatic" }; }

namespace
{
    // each material rings at a few frequencies (partials): ratios to the note, how loud, how long (seconds)
    struct Mat { int n; float ratio[5], amp[5]; float ring; float click; };
    const Mat mats[numMaterials] {
        { 3, { 1.0f, 2.76f, 5.40f },               { 1.0f, 0.45f, 0.2f },              0.18f, 0.5f },   // wood: a marimba bar
        { 4, { 1.0f, 2.32f, 4.25f, 6.63f },        { 1.0f, 0.5f, 0.3f, 0.15f },         1.3f,  0.15f },  // glass
        { 5, { 0.5f, 1.0f, 1.19f, 1.5f, 2.0f },    { 0.5f, 1.0f, 0.45f, 0.35f, 0.3f },  2.6f,  0.1f },   // a church bell (minor third inside)
        { 5, { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f },     { 1.0f, 0.5f, 0.33f, 0.25f, 0.2f },  0.7f,  0.25f },  // a plucked string
        { 3, { 1.0f, 5.93f, 13.0f },               { 1.0f, 0.25f, 0.08f },              1.0f,  0.3f },   // a kalimba tine
        { 5, { 1.0f, 1.59f, 2.14f, 2.65f, 3.16f }, { 1.0f, 0.7f, 0.55f, 0.4f, 0.3f },   1.6f,  0.2f },   // a metal plate
    };
    const int scales[numScales][12] {
        { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 4, 7, 9 }, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } };
    const int scaleLen[numScales] { 7, 7, 5, 12 };
}

void Engine::prepare (double sampleRate)
{
    sr = sampleRate; dt = (float) (1.0 / sampleRate);
    reverb.setSampleRate (sampleRate); reverb.reset();
    allOff();
}

void Engine::allOff()
{
    for (auto& b : balls) b.active = false;
    for (auto& h : hits) h.active = false;
    for (int i = 0; i < maxBalls; ++i) { ballOn[(size_t) i] = false; flash[(size_t) i] = 0.0f; }
}

void Engine::drop (Ball& b, const Settings&)
{
    b.h = b.drop; b.v = 0; b.hits = 0;
}

void Engine::noteOn (int note, float vel, const Settings& s)
{
    Ball* free = nullptr;
    for (auto& b : balls) if (! b.active) { free = &b; break; }
    if (free == nullptr) { free = &balls[0]; for (auto& b : balls) if (b.hits > free->hits) free = &b; }   // steal the tiredest ball
    auto& b = *free;
    b = Ball();
    b.active = true; b.held = true; b.note = note; b.vel = vel;
    b.drop = 0.3f + 0.7f * vel;                       // a harder key drops it from higher up: a slower, longer bounce
    b.pan = juce::jlimit (-0.8f, 0.8f, ((float) note - 60.0f) / 30.0f);
    drop (b, s);
}

void Engine::noteOff (int note)
{
    for (auto& b : balls) if (b.active && b.note == note) b.held = false;
}

int Engine::pitchFor (const Ball& b, int k, const Settings& s) const
{
    // walk CLIMB steps along the scale for every bounce, starting from the key you pressed
    const int sc = juce::jlimit (0, numScales - 1, s.scale), len = scaleLen[sc];
    const int steps = s.climb * k;
    if (steps == 0) return b.note;
    int idx = 0;   // the nearest scale degree below the note (counted from C)
    const int pc = ((b.note % 12) + 12) % 12;
    for (int i = 0; i < len; ++i) if (scales[sc][i] <= pc) idx = i;
    const int offset = pc - scales[sc][idx];                 // a key outside the scale keeps its own colour
    const int d = idx + steps;
    const int oct = (int) std::floor ((float) d / (float) len);
    const int deg = d - oct * len;
    return juce::jlimit (12, 120, b.note - pc + 12 * oct + scales[sc][deg] + offset);
}

void Engine::strike (const Ball& b, float strength, const Settings& s)
{
    Hit* h = nullptr;
    for (auto& x : hits) if (! x.active) { h = &x; break; }
    if (h == nullptr) { h = &hits[0]; for (auto& x : hits) if (x.age > h->age) h = &x; }
    const auto& m = mats[juce::jlimit (0, numMaterials - 1, s.material)];
    const float hz = 440.0f * std::pow (2.0f, ((float) pitchFor (b, b.hits, s) - 69.0f) / 12.0f);
    h->active = true; h->age = 0; h->n = m.n; h->pan = b.pan;
    h->level = strength * strength * 0.35f;                   // loudness follows the energy of the hit
    h->click = m.click * strength;
    const float ring = m.ring * (0.25f + 1.75f * s.decay * s.decay) * (0.6f + 0.4f * strength);
    for (int k = 0; k < m.n; ++k)
    {
        auto& p = h->p[(size_t) k];
        const float f = juce::jmin (hz * m.ratio[k], (float) sr * 0.45f);
        const float w = 2.0f * juce::MathConstants<float>::pi * f * dt;
        p.cr = std::cos (w); p.ci = std::sin (w);
        // a hard hit and a bright TONE wake the high partials; they also die sooner
        const float bright = std::pow (0.15f + 0.85f * s.tone * (0.5f + 0.5f * strength), (float) k);
        p.re = 0; p.im = m.amp[k] * bright * (f >= (float) sr * 0.45f ? 0.0f : 1.0f);
        p.decay = std::exp (-dt / (ring / (1.0f + 0.7f * (float) k)));
    }
}

void Engine::process (juce::AudioBuffer<float>& buffer, int start, int n, const Settings& s)
{
    float* L = buffer.getWritePointer (0) + start;
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) + start : nullptr;
    const float g = 2.0f / (s.fall * s.fall);                 // gravity, so a fall from height 1 takes FALL seconds
    const float vTop = std::sqrt (2.0f * g);                  // the speed after falling from the top: a hit of strength 1

    for (int i = 0; i < n; ++i)
    {
        // ---- the balls ----
        for (int bi = 0; bi < maxBalls; ++bi)
        {
            auto& b = balls[(size_t) bi];
            if (! b.active) continue;
            b.v -= g * dt;
            b.h += b.v * dt;
            if (b.h <= 0.0f)
            {
                const float strength = juce::jmin (1.0f, -b.v / vTop);
                if (strength < 0.035f)                       // it has stopped bouncing
                {
                    if (s.repeat && b.held) drop (b, s); else b.active = false;
                    continue;
                }
                strike (b, strength * (0.4f + 0.6f * b.vel), s);
                flash[(size_t) bi] = strength;
                b.h = 0.0f; b.v = -b.v * s.bounce; ++b.hits;
            }
        }
        // ---- the ringing objects ----
        float l = 0, r = 0;
        for (auto& h : hits)
        {
            if (! h.active) continue;
            float x = 0, energy = 0;
            for (int k = 0; k < h.n; ++k)
            {
                auto& p = h.p[(size_t) k];
                const float re = p.re * p.cr - p.im * p.ci, im = p.re * p.ci + p.im * p.cr;   // rotate: a sine, with no sin()
                p.re = re * p.decay; p.im = im * p.decay;
                x += p.im; energy += std::abs (p.im) + std::abs (p.re);
            }
            if (h.click > 0.0005f) { x += rnd() * h.click * 0.6f; h.click *= 0.9f; }   // the tiny knock of the hit itself
            x *= h.level;
            l += x * (1.0f - h.pan) * 0.7f; r += x * (1.0f + h.pan) * 0.7f;
            h.age += dt;
            if (energy < 1e-4f && h.click <= 0.0005f) h.active = false;
        }
        L[i] += l;
        if (R != nullptr) R[i] += r; else L[i] += r;
    }
    for (int bi = 0; bi < maxBalls; ++bi)
    {
        const auto& b = balls[(size_t) bi];
        ballOn[(size_t) bi] = b.active; height[(size_t) bi] = b.h; ballNote[(size_t) bi] = b.note;
    }
    juce::Reverb::Parameters rp;
    rp.roomSize = 0.5f + 0.45f * s.room; rp.damping = 0.4f; rp.wetLevel = s.room * 0.5f; rp.dryLevel = 1.0f - s.room * 0.3f; rp.width = 1.0f;
    reverb.setParameters (rp);
    if (R != nullptr) reverb.processStereo (L, R, n); else reverb.processMono (L, n);
    const float gain = juce::Decibels::decibelsToGain (s.outDb);
    for (int i = 0; i < n; ++i) { L[i] *= gain; if (R != nullptr) R[i] *= gain; }
}
}
