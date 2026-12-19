#include "RustEngine.h"

namespace rust
{
juce::StringArray soundNames() { return { "Clarinet", "Music Box", "Pump Organ", "Tin Bells", "Toy Piano" }; }

namespace
{
    constexpr float pi = juce::MathConstants<float>::pi, twoPi = juce::MathConstants<float>::twoPi;
    struct Modal { int n; float ratio[4], amp[4], ring[4]; };
    // struck and plucked metal: the frequencies it rings at (as multiples of the note), how loud and how long
    const Modal musicBox { 3, { 1.0f, 3.95f, 9.2f },         { 1.0f, 0.25f, 0.08f },        { 2.2f, 0.35f, 0.08f } };
    const Modal tinBells { 4, { 1.0f, 2.32f, 4.25f, 6.63f }, { 1.0f, 0.55f, 0.35f, 0.2f },  { 1.6f, 0.9f, 0.5f, 0.3f } };
    const Modal toyPiano { 4, { 1.0f, 2.76f, 5.4f, 8.93f },  { 1.0f, 0.5f, 0.25f, 0.12f },  { 1.1f, 0.4f, 0.2f, 0.1f } };
}

void Engine::prepare (double sampleRate)
{
    sr = sampleRate; dt = (float) (1.0 / sampleRate);
    reverb.setSampleRate (sampleRate); reverb.reset();
    clickBp.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sampleRate, 2600.0, 2.5);
    clickBp.reset();
    allOff();
}

void Engine::allOff() { for (auto& v : voices) v.active = false; }

void Engine::noteOff (int note) { for (auto& v : voices) if (v.active && v.note == note) v.released = true; }

void Engine::noteOn (int note, float vel, const Settings& s)
{
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.active) { v = &x; break; }
    if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.t > v->t) v = &x; }
    *v = Voice();
    v->active = true; v->note = note; v->vel = vel; v->sound = juce::jlimit (0, numSounds - 1, s.sound);
    v->hz = 440.0f * std::pow (2.0f, ((float) note - 69.0f) / 12.0f);
    v->pan = juce::jlimit (-0.6f, 0.6f, ((float) note - 64.0f) / 40.0f);
    v->ph1 = (rnd() + 1.0f) * 0.5f; v->ph2 = v->ph1;
    const Modal* m = v->sound == MusicBox ? &musicBox : v->sound == TinBells ? &tinBells : v->sound == ToyPiano ? &toyPiano : nullptr;
    if (m != nullptr)
        for (int k = 0; k < m->n; ++k)
        {
            auto& p = v->p[(size_t) k];
            const float f = juce::jmin (v->hz * m->ratio[k], (float) sr * 0.45f), w = twoPi * f * dt;
            p.cr = std::cos (w); p.ci = std::sin (w); p.re = 0;
            p.im = m->amp[k] * std::pow (0.35f + 0.65f * s.tone * (0.6f + 0.4f * vel), (float) k) * (f < (float) sr * 0.44f ? 1.0f : 0.0f);
            p.decay = std::exp (-dt / m->ring[k]);
        }
    click = 0.25f + 0.75f * s.creak * vel;                 // the key clacks the mechanism
    if (rnd() > 1.0f - 0.7f * s.creak) { creakLeft = 0.06f + 0.1f * (rnd() + 1.0f); creakHz = 90.0f + 60.0f * rnd(); }   // ... and sometimes it creaks
    activeVoices = activeVoices.load() + 1;
}

float Engine::renderVoice (Voice& v, float pitchMul, const Settings& s)
{
    float x = 0;
    const float hz = v.hz * pitchMul;
    switch (v.sound)
    {
        case Clarinet:
        {
            // a wobbly old clarinet: a sine bent into odd harmonics (that is what a closed tube makes), breathy, a late vibrato
            v.vib = juce::jmin (1.0f, juce::jmax (0.0f, v.t - 0.35f) * 1.5f);
            const float vib = 1.0f + 0.006f * v.vib * std::sin (twoPi * 5.2f * v.t);
            v.ph1 += hz * vib * dt; if (v.ph1 >= 1.0) v.ph1 -= 1.0;
            const float drive = 1.2f + 3.0f * s.tone * (0.5f + 0.5f * v.vel);
            x = std::tanh (drive * std::sin (twoPi * (float) v.ph1)) / std::tanh (drive);
            v.breathLp += 0.08f * (rnd() - v.breathLp);
            x = x * 0.8f + v.breathLp * 0.6f * (0.3f + 0.7f * (1.0f - v.env)) ;   // breath, most at the attack
            const float a = juce::jmin (1.0f, v.t / 0.05f);
            v.env += (a - v.env) * 0.01f;
            x *= v.env * 0.5f;
            break;
        }
        case PumpOrgan:
        {
            // two reeds a little out of tune with each other, wheezing as the bellows pump
            v.ph1 += hz * dt; if (v.ph1 >= 1.0) v.ph1 -= 1.0;
            v.ph2 += hz * 1.0035f * dt; if (v.ph2 >= 1.0) v.ph2 -= 1.0;
            const float pulse = (v.ph1 < 0.32 ? 1.0f : -0.47f) + (v.ph2 < 0.36 ? 0.8f : -0.45f);
            const float bellows = 0.85f + 0.15f * std::sin (twoPi * 0.9f * v.t + (float) v.note);
            v.toneLp += (0.08f + 0.35f * s.tone) * (pulse - v.toneLp);
            v.env += (juce::jmin (1.0f, v.t / 0.09f) - v.env) * 0.004f;
            x = (v.toneLp + 0.03f * rnd()) * bellows * v.env * 0.28f;
            break;
        }
        default:
        {
            // the metal ones ring on their own; the pitch wobble is applied by rotating a little faster or slower
            float e = 0;
            for (auto& p : v.p)
            {
                // a tiny pitch change: turn a little faster or slower - kept on the unit circle so it never grows
                float c = p.cr, sn = p.ci * pitchMul;
                const float norm = 1.0f / std::sqrt (c * c + sn * sn); c *= norm; sn *= norm;
                const float re = p.re * c - p.im * sn, im = p.re * sn + p.im * c;
                p.re = re * p.decay; p.im = im * p.decay;
                x += p.im; e += std::abs (p.im) + std::abs (p.re);
            }
            x *= 0.45f;
            if (e < 1e-4f) v.active = false;
            break;
        }
    }
    v.t += dt;
    if (v.released)
    {
        const bool metal = v.sound == MusicBox || v.sound == TinBells || v.sound == ToyPiano;
        v.rel -= dt / (metal ? 0.6f : 0.12f);
        if (v.rel <= 0) v.active = false;
        x *= juce::jmax (0.0f, v.rel);
    }
    return x * (0.4f + 0.6f * v.vel);
}

void Engine::process (juce::AudioBuffer<float>& buffer, int start, int n, const Settings& s)
{
    float* L = buffer.getWritePointer (0) + start;
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) + start : nullptr;
    int alive = 0;
    for (auto& v : voices) alive += v.active ? 1 : 0;
    activeVoices = alive;
    float lvl = 0;
    for (int i = 0; i < n; ++i)
    {
        // RUST: slow wow + nervous flutter of an old tape / mechanism
        wowPh += 0.55f * dt; if (wowPh > 1) wowPh -= 1;
        if ((flutterT -= dt) <= 0) { flutterT = 0.05f + 0.1f * (rnd() + 1.0f); }
        flutter += (rnd() * 0.5f - flutter) * 0.002f;
        const float wob = s.rust * (0.012f * std::sin (twoPi * wowPh) + 0.02f * flutter);
        const float pitchMul = 1.0f + wob;

        float l = 0, r = 0;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const float x = renderVoice (v, pitchMul, s);
            l += x * (1.0f - v.pan); r += x * (1.0f + v.pan);
        }
        // CREAK: the key clack, a creak now and then, a gear that ticks while it plays
        float mech = 0;
        if (click > 0.001f) { mech += clickBp.processSample (rnd() * click); click *= 0.985f; }
        if (creakLeft > 0)
        {
            creakLeft -= dt; creakHz *= 0.99995f;
            creakPh += creakHz * dt; if (creakPh > 1) creakPh -= 1;
            mech += (creakPh < 0.15f ? 1.0f : 0.0f) * 0.06f * s.creak * (0.6f + 0.4f * rnd());   // a stick-slip creak: little clicks in a row
        }
        airGate += ((alive > 0 ? 1.0f : 0.0f) - airGate) * (alive > 0 ? 0.0005f : 0.00003f);
        if (alive > 0 && (tickT -= dt) <= 0) { tickT = 0.35f + 0.5f * (rnd() + 1.0f); tick = 0.12f * s.creak; }
        mech += tick * rnd(); tick *= 0.9f;
        // AIR: hiss + the hum of the room, only while something plays (and a little after)
        hissLp += 0.3f * (rnd() - hissLp);
        humPh += 50.0f * dt; if (humPh > 1) humPh -= 1;
        const float airs = (hissLp * 0.05f + 0.008f * std::sin (twoPi * humPh)) * s.air * airGate;
        l += mech + airs; r += mech * 0.8f + airs;
        // LO-FI: hold each sample longer (a lower sample rate) and fewer bits
        const float holdRate = 1.0f - 0.82f * s.lofi;
        if ((holdCount += holdRate) >= 1.0f)
        {
            holdCount -= 1.0f;
            const float bits = std::pow (2.0f, 14.0f - 8.0f * s.lofi);
            holdL = std::round (l * bits) / bits; holdR = std::round (r * bits) / bits;
        }
        const float lpA = 0.12f + 0.88f * (1.0f - s.lofi * 0.8f);
        outLpL += lpA * (holdL - outLpL); outLpR += lpA * (holdR - outLpR);
        L[i] += outLpL;
        if (R != nullptr) R[i] += outLpR; else L[i] += outLpR;
        lvl = juce::jmax (lvl, std::abs (outLpL));
        if (i == 0) wobble = wob;
    }
    juce::Reverb::Parameters rp;
    rp.roomSize = 0.3f + 0.6f * s.room; rp.damping = 0.55f; rp.wetLevel = s.room * 0.5f; rp.dryLevel = 1.0f - s.room * 0.25f; rp.width = 0.9f;
    reverb.setParameters (rp);
    if (R != nullptr) reverb.processStereo (L, R, n); else reverb.processMono (L, n);
    const float g = juce::Decibels::decibelsToGain (s.outDb);
    for (int i = 0; i < n; ++i) { L[i] *= g; if (R != nullptr) R[i] *= g; }
    level = lvl;
    gear = std::fmod (gear.load() + (float) n * dt * (alive > 0 ? 0.4f : 0.02f), 1.0f);
}
}
