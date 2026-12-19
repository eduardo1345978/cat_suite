#include "MeowEngine.h"

namespace meow
{
juce::StringArray callNames() { return { "Meow", "Mew", "Mrrp", "Yowl", "Purr", "Hiss", "Chirp", "Chatter", "Random" }; }

namespace
{
    constexpr float pi = juce::MathConstants<float>::pi;

    // the mouth shapes: three resonances (Hz) for a house cat. A cat's mouth is small - about a child's.
    struct Vowel { float f1, f2, f3; };
    const Vowel vI { 360, 2700, 3700 }, vE { 560, 2300, 3400 }, vA { 950, 1750, 3100 }, vO { 620, 1150, 3000 },
                vU { 420, 900, 2900 }, vR { 480, 1350, 2500 }, vM { 260, 1250, 2400 }, vPurr { 300, 800, 2400 }, vHiss { 2900, 5400, 7800 };
    struct Key { float u; Vowel v; };

    Vowel lerp (const Vowel& a, const Vowel& b, float x)
    {
        return { a.f1 + (b.f1 - a.f1) * x, a.f2 + (b.f2 - a.f2) * x, a.f3 + (b.f3 - a.f3) * x };
    }
    template <size_t N> Vowel path (const Key (&k)[N], float u)
    {
        if (u <= k[0].u) return k[0].v;
        for (size_t i = 1; i < N; ++i)
            if (u <= k[i].u)
            {
                float x = (u - k[i - 1].u) / juce::jmax (1e-4f, k[i].u - k[i - 1].u);
                x = x * x * (3.0f - 2.0f * x);                // the mouth moves smoothly, never in steps
                return lerp (k[i - 1].v, k[i].v, x);
            }
        return k[N - 1].v;
    }
    // the vowel path of each call: "mi-a-u" really is the word
    // every meow and mew starts with closed lips - the 'm' - then the mouth opens
    const Key meowPath[] { { 0.0f, vM }, { 0.1f, vI }, { 0.24f, vE }, { 0.42f, vA }, { 0.72f, vA }, { 1.0f, vU } };
    const Key mewPath[]  { { 0.0f, vM }, { 0.14f, vI }, { 0.5f, vE }, { 1.0f, vI } };
    const Key chirpPath[] { { 0.0f, vR }, { 0.5f, vE }, { 1.0f, vI } };
    const Key mrrpPath[] { { 0.0f, vR }, { 0.45f, vR }, { 0.7f, vA }, { 1.0f, vO } };
    const Key yowlPath[] { { 0.0f, vU }, { 0.3f, vA }, { 0.6f, vO }, { 0.85f, vA }, { 1.0f, vU } };

    float baseLength (int call)
    {
        switch (call)
        {
            case Mew:  return 0.32f;
            case Mrrp: return 0.45f;
            case Yowl: return 1.7f;
            case Hiss: return 0.9f;
            case Chirp: return 0.22f;
            case Chatter: return 1000.0f;
            case Purr: return 1000.0f;   // until you let go
            default:   return 0.75f;
        }
    }
}

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    dt = (float) (1.0 / sampleRate);
    reverb.setSampleRate (sampleRate);
    reverb.reset();
    allOff();
}

void Engine::allOff() { for (auto& v : voices) v.active = false; }

void Engine::noteOff (int note)
{
    for (auto& v : voices) if (v.active && v.note == note) v.released = true;
}

void Engine::start (Voice& v, int note, float vel, int call, float sizeOffset, float detuneCents, int delaySamples, float pan, const Settings& s)
{
    v = Voice();
    v.active = true;
    v.note = note;
    v.call = call;
    v.vel = vel;
    v.baseHz = 440.0f * std::pow (2.0f, ((float) note - 69.0f) / 12.0f);
    v.detune = std::pow (2.0f, detuneCents / 1200.0f);
    v.delay = delaySamples;
    v.size = juce::jlimit (0.0f, 1.0f, s.size + sizeOffset);
    v.drama = s.drama * (0.7f + 0.6f * vel);                  // a harder key: a more dramatic cat
    v.pan = pan;
    v.seed = (seedCounter += 0x9E3779B9u) | 1u;
    v.len = baseLength (call) * s.length * (0.9f + 0.2f * (float) random.nextFloat());
    v.phase = random.nextDouble();
}

void Engine::noteOn (int note, float vel, const Settings& s)
{
    int call = s.call;
    if (call == RandomCall)
    {
        static const int pool[] { Meow, Meow, Meow, Mew, Mew, Mrrp, Mrrp, Yowl, Chirp, Chirp };
        call = pool[random.nextInt (10)];
    }
    lastCall = call;
    const int cats = 1 + juce::roundToInt (s.choir * 3.0f);
    for (int c = 0; c < cats; ++c)
    {
        // a free voice, or the one that has sung the longest
        Voice* best = nullptr;
        for (auto& v : voices) if (! v.active) { best = &v; break; }
        if (best == nullptr) { best = &voices[0]; for (auto& v : voices) if (v.t > best->t) best = &v; }
        const bool lead = c == 0;
        start (*best, note, vel * (lead ? 1.0f : 0.75f), lead || s.call != RandomCall ? call : (random.nextBool() ? Meow : Mew),
               lead ? 0.0f : (random.nextFloat() - 0.5f) * 0.22f,                    // every cat a slightly different size
               lead ? 0.0f : (random.nextFloat() - 0.5f) * 70.0f,                    // and a little out of tune
               lead ? 0 : (int) (random.nextFloat() * 0.13f * (float) sr),          // and a little late
               lead ? (random.nextFloat() - 0.5f) * 0.3f : (random.nextFloat() - 0.5f) * 1.5f, s);
    }
}

float Engine::render (Voice& v, const Settings& s, float& mouthOut, float& bendOut)
{
    const float u = juce::jmin (1.0f, v.t / v.len);
    const float d = v.drama;
    // ---- the pitch: each call has its own little melody ----
    float st = 0.0f, trill = 1.0f;
    switch (v.call)
    {
        case Meow:
            st = u < 0.35f ? 3.0f * std::sin (0.5f * pi * u / 0.35f)
                           : 3.0f - 7.5f * std::pow ((u - 0.35f) / 0.65f, 1.6f);
            st *= d * 1.2f;
            if (u > 0.65f) st += d * 0.7f * std::sin (2.0f * pi * 4.5f * v.t);   // real cats waver at the end
            break;
        case Mew:  st = d * (4.5f * std::sin (pi * 0.5f * juce::jmin (1.0f, u / 0.6f)) - 2.0f * juce::jmax (0.0f, u - 0.6f) / 0.4f); break;
        case Mrrp:
            st = d * (-2.5f + 7.5f * u * u);
            if (u < 0.45f) trill = 0.55f + 0.45f * std::sin (v.purrPh);              // the rolled "rrr": the voice flutters ~28 times a second
            v.purrPh += 2.0f * pi * 28.0f * dt;
            break;
        case Yowl:
        {
            if (v.rnd() > 0.9993f) v.wanderTarget = v.rnd() * 1.6f;               // an old tom cat never holds a note still
            v.wander += (v.wanderTarget - v.wander) * 0.0004f;
            st = d * (2.5f * std::sin (2.0f * pi * u * 1.3f) - 1.5f * u) + 0.8f * std::sin (2.0f * pi * 5.3f * v.t) * juce::jmin (1.0f, v.t * 2.0f) + v.wander;
            break;
        }
        case Purr:
        {
            // purring: the voice gates open and shut ~26 times a second, slower breathing in (25) than out (28)
            const float breathCycle = std::fmod (v.t / 2.4f, 1.0f);
            const float rate = breathCycle < 0.45f ? 25.0f : 28.0f;
            v.purrPh += 2.0f * pi * rate * dt;
            const float gate = 0.5f + 0.5f * std::sin (v.purrPh);
            trill = std::pow (gate, 3.0f) * (0.45f + 0.55f * std::sin (pi * (breathCycle < 0.45f ? breathCycle / 0.45f : (breathCycle - 0.45f) / 0.55f)));
            st = -12.0f;                                                          // a purr lives an octave down
            break;
        }
        case Chirp:   // a quick rolled 'brrp' that jumps up - the sound a cat makes at birds or when it greets you
            st = d * (-1.0f + 9.0f * std::sqrt (u)) + 4.0f;
            trill = 0.5f + 0.5f * std::sin (v.purrPh);
            v.purrPh += 2.0f * pi * 32.0f * dt;
            break;
        case Chatter: // 'ek-ek-ek-ek' at the window: short bursts, about 9 a second, while you hold
        {
            const float period = 0.11f, ph = std::fmod (v.t, period) / period;
            trill = ph < 0.42f ? std::sin (pi * ph / 0.42f) : 0.0f;
            st = 9.0f + d * 2.0f * std::sin (2.0f * pi * 0.7f * v.t);
            break;
        }
        default: break;
    }
    // the player's hands: the pitch wheel, and the mod wheel for a nervous trembling vibrato
    st += s.bend + s.mod * 0.9f * std::sin (2.0f * pi * 6.5f * v.t);
    // a living voice never holds still: tiny pitch jitter and loudness shimmer
    v.jit += 0.002f * (v.rnd() * 0.5f - v.jit * 0.5f);
    st += v.jit * 2.0f;
    if (v.rnd() > 0.9985f) v.shimT = 0.88f + 0.12f * (v.rnd() * 0.5f + 0.5f);
    v.shim += 0.002f * (v.shimT - v.shim);
    bendOut = st;
    const float hz = juce::jlimit (20.0f, (float) sr * 0.45f, v.baseHz * v.detune * std::pow (2.0f, st / 12.0f));

    // ---- the envelope: a call swells and fades; a purr and a hiss last while you hold ----
    float env = 1.0f;
    const float att = juce::jmin (1.0f, v.t / (v.call == Hiss ? 0.06f : 0.018f));
    if (v.call == Purr || v.call == Chatter) env = att;
    else if (v.call == Hiss) env = att * (1.0f - 0.35f * u) * (u > 0.85f ? (1.0f - u) / 0.15f : 1.0f);
    else
    {
        env = att * std::pow (std::sin (pi * juce::jlimit (0.0f, 1.0f, 0.12f + 0.88f * u)), 0.55f);
        if (v.call == Yowl) env *= 0.6f + 0.4f * u;                              // a yowl grows
    }
    if (v.released) { v.rel -= dt / (v.call == Purr || v.call == Hiss || v.call == Chatter ? 0.15f : 0.08f); env *= juce::jmax (0.0f, v.rel); }
    if (v.call != Purr && v.call != Hiss && v.call != Chatter && u >= 1.0f) v.active = false;
    if (v.call == Hiss && u >= 1.0f) v.active = false;
    if (v.rel <= 0.0f) v.active = false;

    // ---- the throat: a soft buzz (a band-limited saw, dulled) plus breath ----
    const double inc = hz / sr;
    v.phase += inc; if (v.phase >= 1.0) v.phase -= 1.0;
    auto blep = [inc] (double p) -> float
    {
        if (p < inc) { const double x = p / inc; return (float) (x + x - x * x - 1.0); }
        if (p > 1.0 - inc) { const double x = (p - 1.0) / inc; return (float) (x * x + x + x + 1.0); }
        return 0.0f;
    };
    float buzz = (float) (2.0 * v.phase - 1.0) - blep (v.phase);
    const float tiltHz = juce::jlimit (600.0f, 7000.0f, hz * (2.5f + 2.0f * d));
    v.tilt += (1.0f - std::exp (-2.0f * pi * tiltHz * dt)) * (buzz - v.tilt);
    buzz = v.tilt;
    // GROWL: big cats (and yowls) add a rough half-pitch flutter
    const float growl = juce::jmax (0.0f, v.size - 0.55f) * 1.6f + (v.call == Yowl ? 0.15f : 0.0f);
    if (growl > 0.0f)
    {
        v.subPhase += hz * 0.5 / sr; if (v.subPhase >= 1.0) v.subPhase -= 1.0;
        buzz *= 1.0f - juce::jmin (0.8f, growl) * 0.5f * (1.0f + (float) std::sin (2.0 * juce::MathConstants<double>::pi * v.subPhase));
    }
    const float white = v.rnd();
    v.noiseLp += 0.35f * (white - v.noiseLp);
    const float air = v.call == Hiss ? white : v.noiseLp;
    float src = v.call == Hiss ? air * 1.4f
                               : buzz * trill + air * s.breath * (0.25f + 0.25f * (1.0f - u));

    // ---- the mouth: three resonances along the call's vowel path ----
    Vowel vw;
    switch (v.call)
    {
        case Mew:  vw = path (mewPath, u); break;
        case Mrrp: vw = path (mrrpPath, u); break;
        case Yowl: vw = path (yowlPath, u); break;
        case Purr: vw = vPurr; break;
        case Hiss: vw = vHiss; break;
        case Chirp: vw = path (chirpPath, u); break;
        case Chatter: vw = lerp (vE, vA, 0.3f); break;
        default:   vw = path (meowPath, u); break;
    }
    const float scale = 1.18f * std::pow (1.38f, (0.5f - v.size) * 2.0f);                // kitten: a small mouth, high; lion: big and low
    const float fs[3] { vw.f1 * scale, vw.f2 * scale, vw.f3 * scale };
    const float bw[3] { 90.0f, 140.0f, 230.0f }, gain[3] { 1.0f, 0.55f, 0.28f };
    float out = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        const float fc = juce::jlimit (60.0f, (float) sr * 0.45f, fs[i]);
        const float bwi = bw[i] * (0.7f + 0.6f * scale) + hz * 0.15f;             // a high note opens the resonances a little
        const float k = bwi / fc;
        const float g = std::tan (pi * fc * dt);
        out += v.f[i].band (src, g, k) * k * gain[i];
    }
    if ((v.call == Meow || v.call == Mew) && u < 0.12f) out *= 0.3f + 0.7f * (u / 0.12f);   // the hummed 'm' before the mouth opens
    out *= v.shim;
    mouthOut = juce::jlimit (0.0f, 1.0f, (vw.f1 - 360.0f) / 590.0f);

    v.t += dt;
    return out * env * v.vel * (v.call == Hiss ? 0.5f : 1.6f);
}

void Engine::process (juce::AudioBuffer<float>& buffer, int start, int n, const Settings& s)
{
    float* L = buffer.getWritePointer (0) + start;
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) + start : nullptr;
    float mouthMax = 0, bend = 0, loudest = 0;
    for (auto& v : voices)
    {
        if (! v.active) continue;
        const float pl = std::cos ((v.pan + 1.0f) * 0.25f * pi), pr = std::sin ((v.pan + 1.0f) * 0.25f * pi);
        for (int i = 0; i < n && v.active; ++i)
        {
            if (v.delay > 0) { --v.delay; continue; }
            float m = 0, b = 0;
            const float x = render (v, s, m, b);
            L[i] += x * pl;
            if (R != nullptr) R[i] += x * pr;
            if (std::abs (x) > loudest) { loudest = std::abs (x); mouthMax = m; bend = b; }
        }
    }
    // the room
    juce::Reverb::Parameters rp;
    rp.roomSize = 0.45f + 0.45f * s.room; rp.damping = 0.5f; rp.width = 1.0f;
    rp.wetLevel = s.room * 0.45f; rp.dryLevel = 1.0f - s.room * 0.25f;
    reverb.setParameters (rp);
    if (R != nullptr) reverb.processStereo (L, R, n); else reverb.processMono (L, n);
    const float gain = juce::Decibels::decibelsToGain (s.outDb);
    for (int i = 0; i < n; ++i) { L[i] *= gain; if (R != nullptr) R[i] *= gain; }
    meterSmooth = juce::jmax (loudest, meterSmooth * 0.9f);
    level = meterSmooth;
    if (loudest > 0.001f) { mouth = mouthMax; pitchBend = bend; }
    else mouth = mouth.load() * 0.9f;
}
}
