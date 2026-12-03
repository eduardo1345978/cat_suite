#include "PrismEngine.h"

namespace prism
{
namespace
{
    constexpr int chunk = 32;   // partial amplitudes / frequencies are worked out every 32 samples and glide in between
    constexpr float twoPi = juce::MathConstants<float>::twoPi;

    float crystal (int s, int k) noexcept
    {
        const float fk = (float) k;
        switch (s)
        {
            case 0:  return (k % 2 == 1 ? 1.0f : 0.12f) / (fk * fk) * 2.2f;                        // tetrahedron: soft, triangle-like
            case 1:  return (k % 2 == 1 ? 1.0f : 0.06f) / fk;                                      // cube: hollow, square-like
            case 2:  return 1.0f / fk;                                                             // octahedron: bright, saw-like
            case 3:  { const float f = (fk - 7.0f) / 3.2f;                                         // dodecahedron: a vocal glow around 6-9
                       return std::pow (fk, -0.75f) * (0.35f + 1.6f * std::exp (-f * f)); }
            default: return std::pow (fk, -0.55f) * (k % 5 == 0 || k == 3 ? 1.6f : 1.0f) * (k % 2 == 0 ? 0.8f : 1.0f);   // icosahedron: bells
        }
    }
}

float shapeAmp (float shape, int k) noexcept
{
    shape = juce::jlimit (0.0f, 4.0f, shape);
    const int a = (int) std::floor (shape), b = juce::jmin (4, a + 1);
    const float t = shape - (float) a;
    return crystal (a, k) * (1.0f - t) + crystal (b, k) * t;
}

//==============================================================================
void Voice::prepare (double sampleRate)
{
    sr = sampleRate;
    env.setSampleRate (sampleRate);
}

void Voice::start (int n, float vel, int ch, juce::uint32 o)
{
    const bool stolen = env.isActive();
    note = n; velocity = vel; channel = ch; order = o;
    held = true; sustained = false; time = 0.0;
    for (int k = 0; k < maxPartials; ++k)
    {
        // every note starts with its own random phases (only the fundamental starts at 0, for a firm attack)
        for (int u = 0; u < 3; ++u)
        {
            noiseSeed = noiseSeed * 1664525u + 1013904223u + (juce::uint32) (n * 31 + k * 7 + u);
            const double ph = (k == 0 && u == 0) ? 0.0 : (double) (noiseSeed >> 8) / 16777216.0 * juce::MathConstants<double>::twoPi;
            if (! stolen || u > 0) { re[(size_t) u][(size_t) k] = std::cos (ph); im[(size_t) u][(size_t) k] = std::sin (ph); }
        }
        if (! stolen) amp[(size_t) k] = 0.0f;
        spark[(size_t) k] = sparkTo[(size_t) k] = 0.0f;
    }
    drift = driftTo = 0.0f;
    subRe = 1.0; subIm = 0.0; bpLow = bpBand = 0.0f; noiseSeed = (juce::uint32) (n * 7919 + o);
    fresh = true;
    env.reset();
    env.noteOn();
}

void Voice::release() { held = false; env.noteOff(); }
void Voice::kill()    { held = false; sustained = false; env.reset(); note = -1; }

void Voice::prepareChunk (const Settings& s, float theta, float bendSemis, float wheel, int n, juce::Random& rnd)
{
    partials = juce::jlimit (1, maxPartials, juce::roundToInt (s.facets));
    const double f0 = 440.0 * std::pow (2.0, (note - 69 + bendSemis) / 12.0);
    const double B = (double) (s.refract * s.refract) * 0.0024;
    const float tilt = (s.clarity - 0.5f) * 1.3f + (velocity - 1.0f) * s.velBright * 0.9f;
    const float depth = juce::jlimit (0.0f, 1.0f, s.depth + wheel * 0.6f);
    const float rot = theta + s.angle * twoPi;
    const double nyq = sr * 0.45;
    const float dt = (float) n / (float) sr;

    // sum of squares of the base amplitudes -> every crystal ends up equally loud
    float base[maxPartials];
    float power = 0.0f;
    for (int k = 1; k <= partials; ++k)
    {
        const float a = shapeAmp (s.shape, k) * std::pow ((float) k, tilt);
        base[k - 1] = a;
        power += a * a;
    }
    const float norm = 0.2f / std::sqrt (juce::jmax (1.0e-6f, power));

    // FILTER over the partials: a 24 dB low-pass with a resonant peak, opened by its own envelope (and a bit by velocity)
    const float envF = std::exp (-(float) time / juce::jmax (0.01f, s.fdecay));
    double fc = s.cutoff * std::pow (2.0, (double) (s.fenv * 7.0f * envF * (0.5f + 0.5f * velocity)) + (note - 60) / 24.0);
    fc = juce::jlimit (20.0, 22000.0, fc);
    const float resoGain = s.reso * 6.0f;
    auto filter = [&] (double f)
    {
        const double x = f / fc;
        const double x2 = x * x;
        const double lp = 1.0 / std::sqrt (1.0 + x2 * x2 * x2 * x2);
        const double d = (x - 1.0) / 0.13;
        return (float) (lp * (1.0 + resoGain * std::exp (-d * d)));
    };

    // DRIFT: a few cents of slow wander, like an analog oscillator
    if (rnd.nextFloat() < dt * 0.8f) driftTo = (rnd.nextFloat() * 2.0f - 1.0f) * 4.0f;
    drift += (driftTo - drift) * juce::jmin (1.0f, dt * 1.5f);
    const double driftMul = std::pow (2.0, drift / 1200.0);

    // UNISON: 3 copies (centre, left, right), detuned against each other
    copies = s.unison > 0.01f ? 3 : 1;
    const double det = s.unison * 16.0;                      // cents
    const double uMul[3] { 1.0, std::pow (2.0, -det / 1200.0), std::pow (2.0, det * 1.07 / 1200.0) };
    const float uSide[3] { 0.0f, -s.unison * 0.9f, s.unison * 0.9f };
    const float copyGain = copies == 3 ? 1.0f / std::sqrt (1.0f + 2.0f * juce::jmin (1.0f, s.unison * 3.0f)) : 1.0f;
    const float sideGain = copies == 3 ? juce::jmin (1.0f, s.unison * 3.0f) : 0.0f;

    const float sparkRate = 0.5f + s.sparkle * 10.0f;
    for (int k = 1; k <= maxPartials; ++k)
    {
        const size_t i = (size_t) k - 1;
        float a = 0.0f;
        double f = f0 * k * std::sqrt (1.0 + B * k * k);
        if (k <= partials && f < nyq)
        {
            const float rel = (float) (k - 1) / (float) juce::jmax (1, partials - 1);   // 0 = fundamental .. 1 = top partial
            a = base[i] * norm;
            if (f > sr * 0.40) a *= (float) ((nyq - f) / (nyq - sr * 0.40));            // fade out near the top, never alias

            // SPIN: every partial is one face, lit when it turns towards the light (golden angle between the faces)
            const float face = 0.5f + 0.5f * std::cos (rot + (float) k * 2.39996f);
            a *= 1.0f - depth * 0.85f * (1.0f - face) * (k == 1 ? 0.3f : 1.0f);

            // SPARKLE: a slow random flicker per partial (the higher, the livelier)
            if (rnd.nextFloat() < dt * sparkRate * (0.4f + rel)) sparkTo[i] = rnd.nextFloat();
            spark[i] += (sparkTo[i] - spark[i]) * juce::jmin (1.0f, dt * sparkRate * 2.0f);
            a *= 1.0f - s.sparkle * 0.75f * spark[i] * (k == 1 ? 0.2f : 1.0f);

            // BLOOM (high partials grow in later) and DAMP (high partials die sooner)
            const float tau = 0.002f + s.bloom * 1.4f * rel * rel;
            const float rise = 1.0f - std::exp (-(float) time / tau);
            const float fallFloor = 1.0f - s.damp * 0.9f * rel;
            const float fall = fallFloor + (1.0f - fallFloor) * std::exp (-(float) time * (0.5f + s.damp * 6.0f) * rel);
            a *= rise * fall;
            a *= filter (f);

            // GLOW: odd partials lean left, even right, and drift a few cents apart
            const float side = (k % 2 == 0 ? 1.0f : -1.0f) * s.glow * 0.85f * juce::jmin (1.0f, rel * 3.0f);
            for (int u = 0; u < 3; ++u)
            {
                const float sd = juce::jlimit (-1.0f, 1.0f, side + uSide[u]);
                const float g = (u == 0 ? 1.0f : sideGain) * copyGain;
                panL[(size_t) u][i] = g * std::sqrt (0.5f * (1.0f - sd));
                panR[(size_t) u][i] = g * std::sqrt (0.5f * (1.0f + sd));
            }
            f *= std::pow (2.0, (k % 3 - 1) * s.glow * 7.0 * rel / 1200.0) * driftMul;
        }
        else for (int u = 0; u < 3; ++u) panL[(size_t) u][i] = panR[(size_t) u][i] = 0.0f;

        target[i] = a;
        for (int u = 0; u < copies; ++u)
        {
            const double w = twoPi * f * uMul[u] / sr;
            cs[(size_t) u][i] = std::cos (w);
            sn[(size_t) u][i] = std::sin (w);
            auto& x = re[(size_t) u][i]; auto& y = im[(size_t) u][i];
            const double g = 1.5 - 0.5 * (x * x + y * y);     // keep the phasor on the unit circle
            x *= g; y *= g;
        }
    }
    // BODY: a sine an octave down, a little stronger for low notes
    {
        const double w = twoPi * f0 * 0.5 / sr;
        subC = std::cos (w); subS = std::sin (w);
        const double m = subRe * subRe + subIm * subIm, g = 1.5 - 0.5 * m;
        subRe *= g; subIm *= g;
        subTarget = s.body * 0.13f * juce::jlimit (0.3f, 1.2f, (float) (300.0 / juce::jmax (40.0, f0)));
    }
    // AIR: a strike of noise right at the start, then a faint breath that follows the brightness
    {
        const float strike = std::exp (-(float) time / 0.035f);
        airTarget = s.air * (0.06f * strike * (0.4f + velocity) + 0.008f * (0.3f + s.clarity));
        const double fc = juce::jlimit (800.0, sr * 0.4, f0 * (6.0 + 6.0 * s.clarity));
        bpF = (float) (2.0 * std::sin (juce::MathConstants<double>::pi * fc / sr));
    }
    if (fresh) { fresh = false; }
    time += dt;
}

void Voice::render (float* l, float* r, int n, const Settings& s, float theta, float bendSemis, float wheel,
                    std::array<float, maxPartials>& levels, juce::Random& rnd)
{
    if (! env.isActive()) return;
    env.setParameters ({ juce::jmax (0.001f, s.attack), juce::jmax (0.01f, s.decay), s.sustain, juce::jmax (0.01f, s.release) });

    int done = 0;
    while (done < n)
    {
        const int len = juce::jmin (chunk, n - done);
        prepareChunk (s, theta, bendSemis, wheel, len, rnd);
        float envBuf[chunk];
        for (int j = 0; j < len; ++j) envBuf[j] = env.getNextSample();

        float outL[chunk] = {}, outR[chunk] = {};
        const float inv = 1.0f / (float) len;
        for (int k = 0; k < maxPartials; ++k)
        {
            const size_t i = (size_t) k;
            if (amp[i] < 1.0e-6f && target[i] < 1.0e-6f) { amp[i] = target[i]; continue; }
            const float da = (target[i] - amp[i]) * inv;
            for (int u = 0; u < copies; ++u)
            {
                float a = amp[i];
                double x = re[(size_t) u][i], y = im[(size_t) u][i];
                const double c = cs[(size_t) u][i], sN = sn[(size_t) u][i];
                const float pl = panL[(size_t) u][i], pr = panR[(size_t) u][i];
                for (int j = 0; j < len; ++j)
                {
                    const double nx = x * c - y * sN;
                    y = x * sN + y * c;
                    x = nx;
                    a += da;
                    const float v = (float) y * a;
                    outL[j] += v * pl;
                    outR[j] += v * pr;
                }
                re[(size_t) u][i] = x; im[(size_t) u][i] = y;
            }
            amp[i] = target[i];
            levels[i] = juce::jmax (levels[i], target[i] * envBuf[len - 1] * 5.0f);
        }
        {
            const float dS = (subTarget - subAmp) * inv, dA = (airTarget - airAmp) * inv;
            for (int j = 0; j < len; ++j)
            {
                const double nx = subRe * subC - subIm * subS;
                subIm = subRe * subS + subIm * subC; subRe = nx;
                subAmp += dS; airAmp += dA;
                noiseSeed = noiseSeed * 1664525u + 1013904223u;
                const float noise = (float) (int) noiseSeed * (1.0f / 2147483648.0f);
                bpLow += bpF * bpBand;
                const float high = noise - bpLow - 0.5f * bpBand;
                bpBand += bpF * high;
                const float sub = (float) subIm * subAmp, air = bpBand * airAmp;
                outL[j] += sub + air * 0.9f;
                outR[j] += sub - air * 0.9f * 0.6f + air * 0.4f;
            }
        }
        for (int j = 0; j < len; ++j)
        {
            l[done + j] += outL[j] * envBuf[j];
            r[done + j] += outR[j] * envBuf[j];
        }
        done += len;
    }
    if (! env.isActive()) note = -1;
}

//==============================================================================
void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate > 0 ? sampleRate : 48000.0;
    for (auto& v : voices) { v.prepare (sr); v.kill(); }
    reverb.setSampleRate (sr);
    reverb.reset();
    const auto len = (size_t) (sr * 2.1);
    echoL.assign (len, 0.0f);
    echoR.assign (len, 0.0f);
    echoPos = 0;
    echoLp = echoLpR = 0.0f;
}

void Engine::allNotesOff()
{
    for (auto& v : voices) if (v.active()) { v.sustained = false; v.release(); }
}

Voice* Engine::findFree()
{
    Voice* best = nullptr;
    for (auto& v : voices) if (! v.active()) return &v;
    for (auto& v : voices) if (! v.held && (best == nullptr || v.order < best->order)) best = &v;      // the oldest released one
    if (best != nullptr) return best;
    for (auto& v : voices) if (best == nullptr || v.order < best->order) best = &v;                    // else the oldest
    return best;
}

void Engine::handle (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        for (auto& v : voices)          // the same key again: retrigger that voice
            if (v.active() && v.note == m.getNoteNumber() && v.channel == m.getChannel()) { v.start (v.note, m.getFloatVelocity(), v.channel, ++orderCounter); return; }
        if (auto* v = findFree()) v->start (m.getNoteNumber(), m.getFloatVelocity(), m.getChannel(), ++orderCounter);
    }
    else if (m.isNoteOff())
    {
        for (auto& v : voices)
            if (v.held && v.note == m.getNoteNumber() && v.channel == m.getChannel())
            {
                if (pedal) { v.held = false; v.sustained = true; }
                else v.release();
            }
    }
    else if (m.isSustainPedalOn())  pedal = true;
    else if (m.isSustainPedalOff())
    {
        pedal = false;
        for (auto& v : voices) if (v.sustained) { v.sustained = false; v.release(); }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff()) { pedal = false; allNotesOff(); }
    else if (m.isPitchWheel())  bend = ((float) m.getPitchWheelValue() - 8192.0f) / 8192.0f;
    else if (m.isController() && m.getControllerNumber() == 1) modWheel = (float) m.getControllerValue() / 127.0f;
}

void Engine::renderRange (float* l, float* r, int n)
{
    if (n <= 0) return;
    int on = 0;
    for (auto& v : voices) if (v.active()) ++on;
    const float want = 1.0f / std::sqrt (1.0f + 0.45f * (float) juce::jmax (0, on - 1));
    for (auto& v : voices)
        if (v.active()) v.render (l, r, n, settings, theta, bend * settings.bendRange, modWheel, levels, random);
    // poly gain glides (down fast, up slowly) so big chords never jump
    const float coef = want < polyGain ? 0.3f : 0.01f;
    for (int i = 0; i < n; ++i)
    {
        if ((i & 15) == 0) polyGain += (want - polyGain) * coef;
        l[i] *= polyGain; r[i] *= polyGain;
    }
}

void Engine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi)
{
    const int n = buffer.getNumSamples();
    buffer.clear();
    float* l = buffer.getWritePointer (0);
    float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    std::vector<float> dummy;
    if (r == nullptr) { dummy.assign ((size_t) n, 0.0f); r = dummy.data(); }

    levels.fill (0.0f);
    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        renderRange (l + pos, r + pos, at - pos);
        pos = at;
        handle (meta.getMessage());
    }
    renderRange (l + pos, r + pos, n - pos);

    // the crystal turns (the same angle the screen shows)
    theta = std::fmod (theta + twoPi * settings.spin * (float) n / (float) sr, twoPi);

    // DRIVE: warm saturation (tanh) that glues the partials together
    if (settings.drive > 0.001f)
    {
        const float g = 1.0f + settings.drive * 6.0f, make = (1.0f + settings.drive * 1.2f) / g;
        for (int i = 0; i < n; ++i) { l[i] = std::tanh (l[i] * g) * make; r[i] = std::tanh (r[i] * g) * make; }
    }

    // ECHO: ping-pong, darker with every repeat
    if (! echoL.empty())
    {
        echoTimeNow += (settings.echoTime - echoTimeNow) * 0.05f;
        const int len = (int) echoL.size();
        const int d = juce::jlimit (1, len - 1, (int) (echoTimeNow * sr));
        const float fb = 0.42f, mix = settings.echo * 0.45f;
        for (int i = 0; i < n; ++i)
        {
            int rp = echoPos - d; if (rp < 0) rp += len;
            const float el = echoL[(size_t) rp], er = echoR[(size_t) rp];
            echoLp += (er - echoLp) * 0.35f;  echoLpR += (el - echoLpR) * 0.35f;
            echoL[(size_t) echoPos] = (l[i] + r[i]) * 0.5f + echoLp * fb;   // cross-feed = ping-pong
            echoR[(size_t) echoPos] = echoLpR * fb;
            l[i] += el * mix; r[i] += er * mix;
            if (++echoPos >= len) echoPos = 0;
        }
    }

    // SPACE: a big, soft, wide reverb
    juce::Reverb::Parameters rp;
    rp.roomSize = 0.55f + settings.space * 0.43f;
    rp.damping = 0.35f;
    rp.width = 1.0f;
    rp.wetLevel = settings.space * 0.42f;
    rp.dryLevel = 1.0f - settings.space * 0.25f;
    reverb.setParameters (rp);
    if (settings.space > 0.001f) reverb.processStereo (l, r, n);

    // level and a soft ceiling (knee 0.85): loud chords round off instead of clipping
    const float g = juce::Decibels::decibelsToGain (settings.level);
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        for (float* s : { l + i, r + i })
        {
            float x = *s * g;
            const float ax = std::abs (x);
            if (ax > 0.85f) x = std::copysign (0.85f + 0.15f * std::tanh ((ax - 0.85f) / 0.15f), x);
            *s = x;
            peak = juce::jmax (peak, std::abs (x));
        }
    }

    // for the screen
    rotation.store (theta + settings.angle * twoPi);
    int on = 0;
    for (auto& v : voices) if (v.active()) ++on;
    voicesOn.store (on);
    outLevel.store (peak);
    for (int k = 0; k < maxPartials; ++k)
    {
        const float old = uiLevels[(size_t) k].load();
        uiLevels[(size_t) k].store (juce::jmax (juce::jmin (1.0f, levels[(size_t) k]), old * 0.9f));
    }
}
} // namespace prism
