#include "PadEngine.h"
#include <cmath>

namespace pad
{
namespace
{
    constexpr float twoPi = 6.283185307f;

    inline float polyBlep (double t, double dt)
    {
        if (t < dt)       { const double x = t / dt;         return (float) (x + x - x * x - 1.0); }
        if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; return (float) (x * x + x + x + 1.0); }
        return 0.0f;
    }

    /** One oscillator sample at phase t (0..1): shape 0 sine, 1/3 triangle, 2/3 saw, 1 square, morphing in between. */
    inline float osc (double t, double dt, float shape)
    {
        const float seg = shape * 3.0f;
        auto sine = [&] { return std::sin (twoPi * (float) t); };
        auto tri  = [&] { const float x = (float) t; return x < 0.5f ? 4.0f * x - 1.0f : 3.0f - 4.0f * x; };
        auto saw  = [&] { return (float) (2.0 * t - 1.0) - polyBlep (t, dt); };
        auto sq   = [&] { double t2 = t + 0.5; if (t2 >= 1.0) t2 -= 1.0;
                          return (t < 0.5 ? 1.0f : -1.0f) + polyBlep (t, dt) - polyBlep (t2, dt); };
        if (seg < 1.0f) { const float f = seg;        return sine() * (1.0f - f) + tri() * f; }
        if (seg < 2.0f) { const float f = seg - 1.0f; return tri() * (1.0f - f) + saw() * f; }
        const float f = juce::jmin (1.0f, seg - 2.0f); return saw() * (1.0f - f) + sq() * 0.8f * f;
    }

    /** Zavalishin's trapezoidal state-variable filter: one step; returns low-pass (band-pass in bp). */
    inline float svf (float x, float g, float k, float& ic1, float& ic2, float* bp = nullptr)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + g * a1 * v3;
        const float v2 = ic2 + g * v1;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        if (bp) *bp = v1;
        return v2;
    }

    inline float midiHz (float n) { return 440.0f * std::pow (2.0f, (n - 69.0f) / 12.0f); }
}

Engine::Engine()
{
    for (auto& a : uiLevel) a = 0.0f;
    for (auto& a : uiNote) a = -1;
}

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& v : voices) v = Voice();
    const int chLen = (int) (sr * 0.05) + 4;
    for (auto& b : chBuf) b.assign ((size_t) chLen, 0.0f);
    chPos = 0;
    const int maxLine = (int) (sr * 0.2) + 8;
    for (int i = 0; i < lines; ++i) { dl[i].assign ((size_t) maxLine, 0.0f); dlPos[i] = 0; dlLP[i] = 0; }
    preL.assign ((size_t) (sr * 0.05) + 2, 0.0f);
    preR.assign (preL.size(), 0.0f);
    prePos = 0;
    std::fill (std::begin (held), std::end (held), false);
}

void Engine::allOff()
{
    for (auto& v : voices) if (v.active) v.releasing = true, v.envStage = 2;
}

//==============================================================================
void Engine::start (Voice& v, int note, float vel)
{
    const bool wasActive = v.active;
    v.active = true; v.releasing = false; v.stealing = false; v.pendingNote = -1;
    v.note = note; v.vel = vel; v.age = ++counter;
    v.envStage = 0; v.fade = 1.0f;
    if (! wasActive) { v.env = 0; v.fenv = 0; v.ic1[0] = v.ic1[1] = v.ic2[0] = v.ic2[1] = 0; }
    // random start phases: a real oscillator is never at zero when you press a key
    for (auto& p : v.phase) p = rng.nextDouble();
    for (auto& p : v.airPhase) p = rng.nextDouble();
    v.subPhase = rng.nextDouble();
    v.vibAge = 0;
    v.lfoPhase = rng.nextFloat();
    v.lfoRate = 0.08f + rng.nextFloat() * 0.22f;
    // this note's own little differences (that's the soul: no two notes are the same)
    v.attackMul = 0.85f + rng.nextFloat() * 0.3f;
    v.cutMul = 0.9f + rng.nextFloat() * 0.2f;
    v.pan = (rng.nextFloat() - 0.5f) * 0.35f;
    v.driftVal = (rng.nextFloat() - 0.5f) * 2.0f * set.drift;
    v.driftTarget = v.driftVal; v.driftCount = 0;
}

void Engine::noteOn (int note, float vel)
{
    held[note] = true;
    // the same key again: retrigger that voice (no doubled notes)
    for (auto& v : voices)
        if (v.active && v.note == note && ! v.stealing) { start (v, note, vel); return; }
    for (auto& v : voices)
        if (! v.active) { start (v, note, vel); return; }
    // all busy: steal the oldest releasing voice, or else the oldest; fade it out in 5 ms first
    Voice* best = nullptr;
    for (auto& v : voices)
        if (v.releasing && ! v.stealing && (best == nullptr || v.age < best->age)) best = &v;
    if (best == nullptr)
        for (auto& v : voices)
            if (! v.stealing && (best == nullptr || v.age < best->age)) best = &v;
    if (best == nullptr) best = &voices[0];
    best->stealing = true; best->pendingNote = note; best->pendingVel = vel;
}

void Engine::noteOff (int note)
{
    held[note] = false;
    for (auto& v : voices)
    {
        if (v.active && v.note == note && ! v.releasing) { v.releasing = true; v.envStage = 2; }
        if (v.stealing && v.pendingNote == note) v.pendingNote = -1;   // released before it even started
    }
}

//==============================================================================
void Engine::renderVoice (Voice& v, float* outL, float* outR, int n)
{
    const float fs = (float) sr;
    const int uni = juce::jlimit (1, 7, set.unison);
    const float uniNorm = 1.0f / std::sqrt ((float) uni);
    const float shape = set.shape;
    const float attackS = juce::jmax (0.003f, set.attack * v.attackMul);
    const float decayCoef = std::exp (-1.0f / (juce::jmax (0.01f, set.decay) * fs * 0.3f));
    const float relCoef = std::exp (-1.0f / (juce::jmax (0.01f, set.release) * fs * 0.25f));
    const float bloomCoef = 1.0f - std::exp (-1.0f / (juce::jmax (0.05f, set.bloomTime) * fs * 0.4f));
    const float k = 2.0f - 1.9f * juce::jlimit (0.0f, 0.95f, set.reso);
    const float fadeStep = 1.0f / (0.005f * fs);

    // the stack: spread detune evenly around the note, pan alternating left / right
    float detCents[7], panL[7], panR[7];
    for (int u = 0; u < uni; ++u)
    {
        const float pos = uni == 1 ? 0.0f : (float) u / (float) (uni - 1) * 2.0f - 1.0f;   // -1..1
        detCents[u] = pos * set.detune * 35.0f + (u % 2 ? 1.3f : -0.9f) * set.detune;     // never perfectly symmetric
        const float p = juce::jlimit (-1.0f, 1.0f, pos * set.spread + v.pan);
        panL[u] = std::cos ((p + 1.0f) * 0.25f * juce::MathConstants<float>::pi);
        panR[u] = std::sin ((p + 1.0f) * 0.25f * juce::MathConstants<float>::pi);
    }
    const float vpL = std::cos ((v.pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi);
    const float vpR = std::sin ((v.pan + 1.0f) * 0.25f * juce::MathConstants<float>::pi);

    // control rate: every 32 samples
    float peak = 0.0f;
    for (int blockStart = 0; blockStart < n; blockStart += 32)
    {
        const int m = juce::jmin (32, n - blockStart);
        const float dtBlock = (float) m / fs;

        // analogue drift: a slow random walk, new target every ~0.7 s
        if (--v.driftCount <= 0)
        {
            v.driftTarget = (rng.nextFloat() - 0.5f) * 2.0f * set.drift;
            v.driftCount = (int) (fs * (0.5f + rng.nextFloat() * 0.6f) / 32.0f);
        }
        v.driftVal += (v.driftTarget - v.driftVal) * 0.004f;

        // vibrato arrives only after the note has settled, like a singer
        v.vibAge += dtBlock;
        const float settle = attackS * 0.8f + 0.3f;
        const float vibDepth = set.motion * 9.0f * juce::jlimit (0.0f, 1.0f, (v.vibAge - settle) / 1.5f);
        v.lfoPhase += v.lfoRate * dtBlock; if (v.lfoPhase >= 1.0f) v.lfoPhase -= 1.0f;
        const float vib = std::sin (twoPi * (v.vibAge * (4.6f + v.lfoRate * 4.0f))) * vibDepth;
        const float breathe = std::sin (twoPi * v.lfoPhase) * set.motion * 0.35f;

        const float cents = v.driftVal * 12.0f + vib;
        const float noteF = (float) v.note + bend + cents / 100.0f;
        const float hz = midiHz (noteF);

        // the bloom: the filter opens slowly on each note, closes on release
        float target = v.releasing ? 0.0f : 1.0f;
        for (int s = 0; s < m; s += 8) v.fenv += (target - v.fenv) * bloomCoef * 8.0f;
        float cut = set.cutoff * v.cutMul
                    * std::pow (2.0f, set.bloom * (2.6f * v.fenv - 1.4f) + breathe)
                    * std::pow (2.0f, ((float) v.note - 60.0f) / 24.0f)      // half key tracking
                    * (0.7f + 0.6f * v.vel);
        cut = juce::jlimit (30.0f, fs * 0.45f, cut);
        const float g = std::tan (juce::MathConstants<float>::pi * cut / fs);

        double dts[7];
        for (int u = 0; u < uni; ++u) dts[u] = hz * std::pow (2.0f, detCents[u] / 1200.0f) / fs;
        const double subDt = hz * 0.5 / fs;

        // the air layer
        static const float glassRatio[6] { 2.0f, 3.0f, 4.01f, 5.98f, 8.03f, 12.02f };
        static const float glassAmp[6]   { 0.5f, 0.32f, 0.22f, 0.12f, 0.08f, 0.04f };
        static const float choirF[3] { 730.0f, 1090.0f, 2440.0f }, choirA[3] { 1.0f, 0.55f, 0.3f };

        for (int s = 0; s < m; ++s)
        {
            const int idx = blockStart + s;
            // envelope
            if (v.envStage == 0) { v.env += 1.0f / (attackS * fs); if (v.env >= 1.0f) { v.env = 1.0f; v.envStage = 1; } }
            else if (v.envStage == 1) v.env = set.sustain + (v.env - set.sustain) * decayCoef;
            else v.env *= relCoef;
            if (v.stealing) v.fade -= fadeStep;
            const float shaped = v.envStage == 0 ? v.env * v.env * (3.0f - 2.0f * v.env) : v.env;   // smooth S-curve attack
            const float amp = shaped * v.fade * (0.35f + 0.65f * v.vel);

            float l = 0.0f, r = 0.0f;
            for (int u = 0; u < uni; ++u)
            {
                const float o = osc (v.phase[u], dts[u], shape) * uniNorm;
                v.phase[u] += dts[u]; if (v.phase[u] >= 1.0) v.phase[u] -= 1.0;
                l += o * panL[u]; r += o * panR[u];
            }
            const float sub = std::sin (twoPi * (float) v.subPhase) * set.sub;
            v.subPhase += subDt; if (v.subPhase >= 1.0) v.subPhase -= 1.0;
            l += sub * 0.7f; r += sub * 0.7f;

            // filter (24 dB: resonant stage then a gentle one)
            l = svf (l, g, k, v.ic1[0], v.ic2[0]);
            r = svf (r, g, k, v.ic1[1], v.ic2[1]);

            // air goes on top of the filter, so it stays airy
            float a = 0.0f;
            if (set.air > 0.001f)
            {
                if (set.airType == 0)        // glass: bell-like partials, a little out of tune with each other
                {
                    for (int p = 0; p < 6; ++p)
                    {
                        a += std::sin (twoPi * (float) v.airPhase[p]) * glassAmp[p];
                        v.airPhase[p] += hz * glassRatio[p] / fs; if (v.airPhase[p] >= 1.0) v.airPhase[p] -= 1.0;
                    }
                    a *= 0.6f;
                }
                else if (set.airType == 1)   // choir: a soft buzz through the "ah" formants
                {
                    const float buzz = (float) (2.0 * v.airPhase[0] - 1.0) - polyBlep (v.airPhase[0], hz / fs);
                    v.airPhase[0] += hz / fs; if (v.airPhase[0] >= 1.0) v.airPhase[0] -= 1.0;
                    const float src = buzz * 0.6f + (rng.nextFloat() - 0.5f) * 0.25f;
                    for (int f = 0; f < 3; ++f)
                    {
                        float bp = 0.0f;
                        const float gf = std::tan (juce::MathConstants<float>::pi * juce::jmin (choirF[f], fs * 0.4f) / fs);
                        svf (src, gf, 0.12f, v.formant[f][0][0], v.formant[f][0][1], &bp);
                        a += bp * choirA[f] * 0.35f;
                    }
                }
                else                          // breath: noise that follows the note, like air through a flute
                {
                    float bp = 0.0f;
                    const float gf = std::tan (juce::MathConstants<float>::pi * juce::jmin (hz * 2.0f, fs * 0.4f) / fs);
                    svf ((rng.nextFloat() - 0.5f) * 2.0f, gf, 0.25f, v.formant[0][0][0], v.formant[0][0][1], &bp);
                    a = bp * 0.9f;
                }
                a *= set.air;
            }
            l += a * vpL * 1.4f; r += a * vpR * 1.4f;

            // a soft tube
            if (set.warmth > 0.001f)
            {
                const float drive = 1.0f + set.warmth * 3.0f, comp = 1.0f / std::tanh (drive);
                l = std::tanh (l * drive) * comp; r = std::tanh (r * drive) * comp;
            }
            outL[idx] += l * amp * 0.22f;
            outR[idx] += r * amp * 0.22f;
            peak = juce::jmax (peak, amp);
        }

        if (v.stealing && v.fade <= 0.0f)
        {
            const int pn = v.pendingNote; const float pv = v.pendingVel;
            v.active = false; v.stealing = false;
            if (pn >= 0) { v.env = 0; start (v, pn, pv); }
            else return;
        }
        if (v.envStage == 2 && v.env < 0.0003f) { v.active = false; return; }
    }
    (void) peak;
}

//==============================================================================
void Engine::effects (float* L, float* R, int n)
{
    const float fs = (float) sr;
    // ensemble chorus: two slowly moving taps per side
    if (set.chorus > 0.001f)
    {
        const int len = (int) chBuf[0].size();
        const float wet = set.chorus * 0.6f;
        for (int i = 0; i < n; ++i)
        {
            chBuf[0][(size_t) chPos] = L[i]; chBuf[1][(size_t) chPos] = R[i];
            chPhase += 0.43f / fs; if (chPhase >= 1.0f) chPhase -= 1.0f;
            auto tap = [&] (int ch, float ph)
            {
                const float d = (0.009f + 0.0035f * std::sin (twoPi * ph)) * fs;
                float rp = (float) chPos - d; while (rp < 0) rp += (float) len;
                const int i0 = (int) rp; const float fr = rp - (float) i0;
                const float a = chBuf[ch][(size_t) i0], b = chBuf[ch][(size_t) ((i0 + 1) % len)];
                return a + (b - a) * fr;
            };
            const float cl = tap (0, chPhase) * 0.6f + tap (1, chPhase + 0.33f) * 0.4f;
            const float cr = tap (1, chPhase + 0.5f) * 0.6f + tap (0, chPhase + 0.83f) * 0.4f;
            L[i] = L[i] * (1.0f - wet * 0.5f) + cl * wet;
            R[i] = R[i] * (1.0f - wet * 0.5f) + cr * wet;
            if (++chPos >= len) chPos = 0;
        }
    }

    // the room: 8 delay lines, mixed by a Hadamard matrix, each line damped
    if (set.mix > 0.001f)
    {
        static const float baseMs[lines] { 37.1f, 41.3f, 47.9f, 53.3f, 59.9f, 67.7f, 73.1f, 79.3f };
        const float scale = 0.55f + set.size * 1.4f;
        const float rt60 = 1.2f + set.size * 9.0f;
        float gain[lines];
        for (int i = 0; i < lines; ++i)
        {
            dlLen[i] = juce::jlimit (8, (int) dl[i].size() - 1, (int) (baseMs[i] * scale * 0.001f * fs));
            gain[i] = std::pow (10.0f, -3.0f * (float) dlLen[i] / (rt60 * fs));
        }
        const float dampCoef = 0.15f + set.damp * 0.8f;
        const int preLen = juce::jmin ((int) preL.size() - 1, (int) (0.022f * fs));
        const float wet = set.mix, dry = 1.0f - set.mix * 0.55f;
        for (int i = 0; i < n; ++i)
        {
            // pre-delay
            const int rp = (prePos - preLen + (int) preL.size()) % (int) preL.size();
            const float inL = preL[(size_t) rp], inR = preR[(size_t) rp];
            preL[(size_t) prePos] = L[i]; preR[(size_t) prePos] = R[i];
            if (++prePos >= (int) preL.size()) prePos = 0;

            float o[lines];
            for (int j = 0; j < lines; ++j)
            {
                const int len = (int) dl[j].size();
                o[j] = dl[j][(size_t) ((dlPos[j] - dlLen[j] + len) % len)];
                dlLP[j] += (o[j] - dlLP[j]) * (1.0f - dampCoef);
                o[j] = dlLP[j] * gain[j];
            }
            // fast Walsh-Hadamard transform, normalised
            for (int h = 1; h < lines; h <<= 1)
                for (int a = 0; a < lines; a += h << 1)
                    for (int b = a; b < a + h; ++b) { const float x = o[b], y = o[b + h]; o[b] = x + y; o[b + h] = x - y; }
            const float norm = 1.0f / std::sqrt ((float) lines);
            float wl = 0.0f, wr = 0.0f;
            for (int j = 0; j < lines; ++j)
            {
                const float y = o[j] * norm;
                const float in = (j % 2 ? inR : inL) * 0.35f;
                const int len = (int) dl[j].size();
                dl[j][(size_t) dlPos[j]] = y + in;
                if (++dlPos[j] >= len) dlPos[j] = 0;
                if (j % 2) wr += y; else wl += y;
            }
            L[i] = L[i] * dry + wl * wet * 0.55f;
            R[i] = R[i] * dry + wr * wet * 0.55f;
        }
    }
}

//==============================================================================
void Engine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi)
{
    const int n = buffer.getNumSamples();
    buffer.clear();
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : L;
    std::vector<float> tmpR;
    if (R == L) { tmpR.assign ((size_t) n, 0.0f); R = tmpR.data(); }

    int pos = 0;
    auto renderTo = [&] (int end)
    {
        if (end <= pos) return;
        for (auto& v : voices) if (v.active) renderVoice (v, L + pos, R + pos, end - pos);
        pos = end;
    };
    for (const auto meta : midi)
    {
        renderTo (juce::jlimit (0, n, meta.samplePosition));
        const auto m = meta.getMessage();
        if (m.isNoteOn()) noteOn (m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff()) noteOff (m.getNoteNumber());
        else if (m.isPitchWheel()) bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * set.bendRange;
        else if (m.isAllNotesOff() || m.isAllSoundOff()) allOff();
    }
    renderTo (n);

    effects (L, R, n);

    const float target = juce::Decibels::decibelsToGain (set.level);
    float pk = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        levelSmoothed += (target - levelSmoothed) * 0.001f;
        L[i] *= levelSmoothed; R[i] *= levelSmoothed;
        pk = juce::jmax (pk, std::abs (L[i]), std::abs (R[i]));
    }
    if (tmpR.size()) for (int i = 0; i < n; ++i) L[i] = 0.5f * (L[i] + R[i]);

    for (size_t i = 0; i < voices.size(); ++i)
    {
        uiLevel[i] = voices[i].active ? voices[i].env * (0.35f + 0.65f * voices[i].vel) : 0.0f;
        uiNote[i] = voices[i].active ? voices[i].note : -1;
    }
    uiOut = juce::jmax (pk, uiOut.load() * 0.9f);
}
}
