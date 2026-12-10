#include "DriftEngine.h"

namespace drift
{
namespace
{
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    const std::vector<std::vector<int>>& scales()
    {
        static const std::vector<std::vector<int>> s {
            { 0, 3, 5, 7, 10 },           // Minor pentatonic
            { 0, 2, 3, 5, 7, 8, 10 },     // Aeolian (natural minor)
            { 0, 2, 3, 5, 7, 9, 10 },     // Dorian
            { 0, 2, 4, 6, 7, 9, 11 },     // Lydian (floating, glacial)
            { 0, 2, 4, 7, 9 },            // Major pentatonic (Eno)
            { 0, 1, 3, 6, 7, 8 },         // Dark (Phrygian with a tritone: horror)
            { 0, 2, 4, 6, 8, 10 },        // Whole tone (dreamy, no home)
            { 0, 2, 3, 7, 8 },            // Hirajoshi (Japanese)
            { 0, 2, 4, 5, 7, 9, 10 },     // Mixolydian
        };
        return s;
    }

    // polyBLEP: the small correction that rounds off a jump in a saw / square, so it does not alias
    inline double blep (double t, double dt)
    {
        if (t < dt) { t /= dt; return t + t - t * t - 1.0; }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return t * t + t + t + 1.0; }
        return 0.0;
    }
    inline double wrap (double p) { return p - std::floor (p); }

    // a state-variable band-pass (Chamberlin), normalised to 1 at the centre
    inline float svfBand (float x, float f, float q, float& s1, float& s2)
    {
        const float hp = x - s1 - q * s2;
        s2 += f * hp;
        const float bp = s2;
        s1 += f * bp;
        return bp * q;
    }

    float gaussian (juce::Random& r)
    {
        return (r.nextFloat() + r.nextFloat() + r.nextFloat() + r.nextFloat() - 2.0f) * 1.7f;
    }
}

juce::StringArray typeNames()
{
    return { "Off", "Sine", "Triangle", "Saw", "Square", "PWM", "Supersaw", "FM", "Fold", "Formant", "Glass", "Organ", "Noise" };
}

juce::StringArray scaleNames()
{
    return { "Minor Pentatonic", "Aeolian", "Dorian", "Lydian", "Major Pentatonic", "Dark", "Whole Tone", "Hirajoshi", "Mixolydian" };
}

//==============================================================================
void SlowRandom::reset (juce::Random& r, float rate)
{
    rnd = &r;
    from = r.nextFloat() * 2.0f - 1.0f;
    to = r.nextFloat() * 2.0f - 1.0f;
    pos = r.nextFloat();
    len = 1.0f / juce::jmax (0.001f, rate);
    value = from + (to - from) * pos;
}

float SlowRandom::next (int samples)
{
    pos += (float) samples / (48000.0f * len);
    while (pos >= 1.0f)
    {
        pos -= 1.0f;
        from = to;
        to = rnd != nullptr ? rnd->nextFloat() * 2.0f - 1.0f : 0.0f;
    }
    value = from + (to - from) * pos;
    return value;
}

//==============================================================================
void Osc::start (int t, juce::Random& r, double sampleRate)
{
    type = t; sr = sampleRate;
    ph = r.nextDouble(); ph2 = r.nextDouble();
    for (auto& p : sp) p = r.nextDouble();
    for (auto& p : gp) p = r.nextDouble();
    for (auto& p : op) p = r.nextDouble();
    for (int i = 0; i < 3; ++i) s1[i] = s2[i] = 0.0f;
    wobble.reset (r, type == 9 ? 0.1f : type == 5 ? 0.3f : 0.15f);
    seed = (juce::uint32) r.nextInt();
    count = 0;
}

float Osc::tick (double f)
{
    const double dt = juce::jlimit (1.0e-7, 0.49, f / sr);
    if ((++count & 63) == 0)
    {
        const float w = wobble.next (64);
        fmIdx = 1.2f + 0.9f * w;
        foldAmt = 1.6f + 1.0f * w;
        width = 0.25f + 0.2f * w;
        formantShift = 1.0f + 0.12f * w;
    }
    auto saw = [] (double p, double d) { return 2.0 * p - 1.0 - blep (p, d); };
    double out = 0.0;
    switch (type)
    {
        case 1: out = std::sin (twoPi * ph); break;
        case 2: out = 1.0 - 4.0 * std::abs (ph - 0.5); out = -out; break;                         // triangle (soft harmonics: no aliasing worth fixing)
        case 3: out = saw (ph, dt) * 0.6; break;
        case 4: out = ((ph < 0.5 ? 1.0 : -1.0) + blep (ph, dt) - blep (wrap (ph + 0.5), dt)) * 0.55; break;
        case 5:                                                                                    // PWM: two saws, one shifted by the (moving) width
        {
            const double p2 = wrap (ph + width);
            out = (saw (ph, dt) - saw (p2, dt)) * 0.5;
            break;
        }
        case 6:                                                                                    // supersaw: 7 saws a little apart
        {
            static const double det[7] { -0.19, -0.11, -0.04, 0.0, 0.05, 0.12, 0.2 };
            for (int i = 0; i < 7; ++i)
            {
                const double d = dt * std::pow (2.0, det[i] * 0.18 / 12.0);
                out += saw (sp[(size_t) i], d) * 0.5;
                sp[(size_t) i] = wrap (sp[(size_t) i] + d);
            }
            out /= 2.6;
            break;
        }
        case 7: out = std::sin (twoPi * ph + fmIdx * std::sin (twoPi * ph2)); ph2 = wrap (ph2 + dt * 2.0); break;
        case 8: out = std::sin (1.5 * std::sin (twoPi * ph) * foldAmt); break;
        case 9:                                                                                    // formant: a saw through 3 vowel bands = a choir
        {
            const float src = (float) (saw (ph, dt) * 0.6);
            static const float F[3] { 650.0f, 1080.0f, 2650.0f }, B[3] { 80.0f, 90.0f, 120.0f }, G[3] { 1.0f, 0.5f, 0.25f };
            float o = 0.0f;
            for (int i = 0; i < 3; ++i)
            {
                const float fc = F[i] * formantShift;
                const float fq = 2.0f * std::sin (juce::MathConstants<float>::pi * juce::jmin (fc, (float) sr * 0.2f) / (float) sr);
                o += G[i] * svfBand (src, fq, (2.0f * B[i]) / fc, s1[i], s2[i]);
            }
            out = o * 3.0;
            break;
        }
        case 10:                                                                                   // glass: inharmonic partials, sustained
        {
            static const double ratio[4] { 1.0, 2.76, 5.4, 8.93 }, amp[4] { 1.0, 0.5, 0.25, 0.12 };
            for (int i = 0; i < 4; ++i)
            {
                if (f * ratio[i] < sr * 0.45) out += amp[i] * std::sin (twoPi * gp[(size_t) i]);
                gp[(size_t) i] = wrap (gp[(size_t) i] + dt * ratio[i]);
            }
            out *= 0.6;
            break;
        }
        case 11:                                                                                   // organ: drawbars 1, 2, 4, 6, 8
        {
            static const double h[5] { 1, 2, 4, 6, 8 }, a[5] { 1.0, 0.6, 0.4, 0.3, 0.2 };
            for (int i = 0; i < 5; ++i)
            {
                if (f * h[i] < sr * 0.45) out += a[i] * std::sin (twoPi * op[(size_t) i]);
                op[(size_t) i] = wrap (op[(size_t) i] + dt * h[i]);
            }
            out *= 0.5;
            break;
        }
        case 12:                                                                                   // noise tuned to the note: a narrow band-pass
        {
            seed = seed * 1664525u + 1013904223u;
            const float n = (float) (int) seed * (1.0f / 2147483648.0f) * 1.7f;
            const float fq = 2.0f * std::sin (juce::MathConstants<float>::pi * (float) juce::jmin (f, sr * 0.2) / (float) sr);
            out = svfBand (n, fq, 0.06f, s1[0], s2[0]) * 12.0f * 0.25f;
            break;
        }
        default: return 0.0f;
    }
    ph = wrap (ph + dt);
    return (float) out;
}

//==============================================================================
Engine::Engine() {}

void Engine::reset()
{
    for (auto& v : voices) v.on = false;
    for (auto& d : drones) d.type = -1;
    keyDown.fill (false);
}

void Engine::prepare (double sampleRate, int bs)
{
    sr = sampleRate > 0 ? sampleRate : 48000.0;
    blockSize = juce::jmax (16, bs);
    const juce::dsp::ProcessSpec stereo { sr, (juce::uint32) blockSize, 2 };
    for (auto* f : { &lowpass, &highpass, &shimmerLp }) { f->prepare (stereo); f->reset(); }
    lowpass.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    highpass.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    shimmerLp.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    highpass.setCutoffFrequency (35.0f);
    shimmerLp.setCutoffFrequency (6000.0f);
    breathCurve.reset (rnd, 0.07f);

    smearL.assign ((size_t) (sr * 0.32), 0.0f); smearR.assign (smearL.size(), 0.0f); smearPos = 0;
    for (int k = 0; k < 10; ++k) { smearDelay[(size_t) k] = 0.03f + 0.25f * rnd.nextFloat(); smearMod[(size_t) k].reset (rnd, 0.3f); }
    shimBufL.assign ((size_t) (sr * 0.09) + 8, 0.0f); shimBufR.assign (shimBufL.size(), 0.0f); shimPos = 0; shimRead = 0;
    tapeL.assign ((size_t) (sr * 0.02), 0.0f); tapeR.assign (tapeL.size(), 0.0f); tapePos = 0; tapeT = 0; tapeRand.reset (rnd, 0.5f);
    lofiL = lofiR = 0;

    room.prepare (stereo);
    wet.setSize (2, blockSize);
    updateRoom (settings.size, true);

    limL.assign ((size_t) juce::jmax (1, (int) (0.002 * sr)), 0.0f); limR.assign (limL.size(), 0.0f);
    limPos = 0; limGain = limHold = 1.0f; limHoldCount = 0;
    limAttack = 1.0f - std::exp (-6.0f / (float) limL.size());
    limRelease = 1.0f - std::exp (-1.0f / (0.25f * (float) sr));
    loopTime.fill (0.0);
    reset();
}

void Engine::updateRoom (float wantedSize, bool force)
{
    const float size = juce::jlimit (1.0f, 15.0f, wantedSize);
    const float have = builtSize.load();
    if (! force && std::abs (size - have) < 0.05f * juce::jmax (1.0f, have)) return;
    builtSize.store (size);
    // the room: noise that dies away (the highs sooner than the lows), fading in over 50 ms - exactly as the prototype
    const int n = (int) (size * sr);
    juce::AudioBuffer<float> ir (2, n);
    juce::Random r (1234);
    auto coeffs = juce::dsp::IIR::Coefficients<float>::makeLowPass (sr, 1200.0f);
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::dsp::IIR::Filter<float> a, b;
        a.coefficients = coeffs; b.coefficients = coeffs;
        float* d = ir.getWritePointer (ch);
        double energy = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const float x = gaussian (r);
            const float lo = b.processSample (a.processSample (x));
            const float t = (float) i / (float) sr;
            float y = lo * std::exp (-6.9f * t / size) + (x - lo) * std::exp (-6.9f * t / (size * 0.4f));
            y *= juce::jmin (1.0f, t / 0.05f);
            d[i] = y;
            energy += (double) y * y;
        }
        ir.applyGain (ch, 0, n, (float) (1.0 / std::sqrt (juce::jmax (1.0e-9, energy))));
    }
    // hand it to the audio thread, which loads it at the start of its next block
    auto ready = std::make_unique<juce::AudioBuffer<float>> (std::move (ir));
    const juce::SpinLock::ScopedLockType sl (irLock);
    pendingIr = std::move (ready);
}

void Engine::startVoice (int note, float velocity, int type, bool fromKey)
{
    if (type <= 0) return;
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.on) { v = &x; break; }
    if (v == nullptr)       // all busy: the one furthest into its release
    {
        for (auto& x : voices) if (x.relStart >= 0.0f && (v == nullptr || x.t - x.relStart > v->t - v->relStart)) v = &x;
        if (v == nullptr) v = &voices[0];
    }
    v->on = true; v->held = fromKey; v->fromKey = fromKey; v->note = note;
    v->level = velocity; v->pan = 0.15f + 0.7f * rnd.nextFloat();
    v->att = settings.attack; v->hold = settings.hold; v->rel = settings.release;
    if (! fromKey)
    {
        // the loops' notes (the sparks on the orbits) must be heard over the drone: about 5 dB up and a quicker bloom,
        // so each one arrives as a clear note and then fades into the cloud
        v->level *= 1.75f;
        v->att = juce::jmin (settings.attack, 0.7f);
    }
    v->t = 0.0f; v->relStart = -1.0f; v->relFrom = 0.0f;
    v->osc.start (type, rnd, sr);
    v->drift.reset (rnd, 0.3f);
}

void Engine::renderSynth (float* l, float* r, int n)
{
    // GENERATOR: every loop, when it comes round, plays one note of the scale
    static const double ratio[maxLoops] { 1.0, 1.34, 1.68, 2.13, 1.21, 1.87 };
    static const double offset[maxLoops] { 0.075, 0.4, 0.19, 0.7, 0.98, 0.55 };
    const double dt = (double) n / sr;
    const auto& scale = scales()[(size_t) juce::jlimit (0, (int) scales().size() - 1, settings.scale)];
    for (int k = 0; k < maxLoops; ++k)
    {
        const double period = juce::jmax (0.5, (double) settings.length * ratio[k]);
        const double before = loopTime[(size_t) k];
        loopTime[(size_t) k] += dt;
        const double phaseBefore = std::fmod (before + offset[k] * period, period), phaseNow = std::fmod (loopTime[(size_t) k] + offset[k] * period, period);
        loopPos[(size_t) k].store ((float) (phaseNow / period));
        loopFlash[(size_t) k].store (loopFlash[(size_t) k].load() * 0.97f);
        if (! settings.generator || k >= settings.loops) continue;
        if (phaseNow < phaseBefore && rnd.nextFloat() < settings.density)
        {
            const int deg = scale[(size_t) rnd.nextInt ((int) scale.size())];
            const int note = settings.root + 12 + deg + (rnd.nextFloat() < settings.octJump ? 12 : 0);
            const int type = settings.voiceType[(size_t) (k % numVoiceTypes)];
            if (type > 0)
            {
                startVoice (note, settings.voiceLevel[(size_t) (k % numVoiceTypes)], type, false);
                loopNote[(size_t) k].store (note);
                loopFlash[(size_t) k].store (1.0f);
            }
        }
    }

    // DRONE: the oscillators that never stop
    for (int d = 0; d < numDrones; ++d)
    {
        auto& D = drones[(size_t) d];
        const int type = settings.droneType[(size_t) d];
        const float level = settings.droneLevel[(size_t) d];
        if (type != D.type)
        {
            if (type > 0) { D.osc.start (type, rnd, sr); D.drift.reset (rnd, 0.2f); D.breathe.reset (rnd, 0.06f); D.pan.reset (rnd, 0.04f); }
            D.type = type;
            D.fade = 0.0f;
        }
        if (type <= 0 || level <= 0.0001f) continue;
        const double f = 440.0 * std::pow (2.0, (settings.root + settings.droneInterval[(size_t) d] + bendSemis - 69.0) / 12.0)
                       * std::pow (2.0, D.drift.next (n) * 0.05 * settings.drift / 12.0);
        const float amp = level * (0.7f + 0.3f * D.breathe.next (n));
        const float p = 0.5f + 0.35f * D.pan.next (n);
        const float gl = std::sqrt (1.0f - p), gr = std::sqrt (p);
        const float fadeStep = 1.0f / (float) (sr * 2.0);
        for (int i = 0; i < n; ++i)
        {
            D.fade = juce::jmin (1.0f, D.fade + fadeStep);
            const float s = D.osc.tick (f) * amp * D.fade;
            l[i] += s * gl; r[i] += s * gr;
        }
    }

    // VOICES: slow swells (the generator's notes and your keys)
    int on = 0;
    for (auto& v : voices) if (v.on) ++on;
    const float want = 1.0f / std::sqrt (1.0f + 0.15f * (float) juce::jmax (0, on - 4));
    polyGain += (want - polyGain) * 0.05f;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        const double f = 440.0 * std::pow (2.0, (v.note + bendSemis - 69.0 + v.drift.next (n) * settings.drift * 0.12) / 12.0);
        const float g = settings.voiceGain * v.level * polyGain;
        const float gl = std::sqrt (1.0f - v.pan) * g, gr = std::sqrt (v.pan) * g;
        const float step = 1.0f / (float) sr;
        for (int i = 0; i < n; ++i)
        {
            // the envelope: rise over ATTACK, stay for HOLD (or while the key is down), fall over RELEASE
            float e = juce::jmin (1.0f, v.t / juce::jmax (0.01f, v.att));
            if (v.relStart < 0.0f && ! v.held && v.t >= v.att + v.hold) { v.relStart = v.t; v.relFrom = e; }
            if (v.relStart >= 0.0f)
            {
                const float x = juce::jlimit (0.0f, 1.0f, 1.0f - (v.t - v.relStart) / juce::jmax (0.01f, v.rel));
                e = v.relFrom * std::pow (x, 1.5f);
                if (x <= 0.0f) { v.on = false; break; }
            }
            const float s = v.osc.tick (f) * e;
            l[i] += s * gl; r[i] += s * gr;
            v.t += step;
        }
    }
}

void Engine::effects (float* l, float* r, int n)
{
    // tone: no rumble under 35 Hz, a low-pass that breathes slowly
    const float cut = juce::jlimit (60.0f, 18000.0f, settings.cutoff * std::pow (2.0f, settings.breath * 1.5f * breathCurve.next (n)));
    lowpass.setCutoffFrequency (cut);
    for (int i = 0; i < n; ++i)
    {
        l[i] = lowpass.processSample (0, highpass.processSample (0, l[i]));
        r[i] = lowpass.processSample (1, highpass.processSample (1, r[i]));
    }

    // SMEAR: ten short, slowly moving echoes, crossed between the sides = the sound blurred into a cloud
    if (settings.smear > 0.001f)
    {
        const int len = (int) smearL.size();
        float mod[10];
        for (int k = 0; k < 10; ++k) mod[k] = smearMod[(size_t) k].next (n) * 0.004f;
        for (int i = 0; i < n; ++i)
        {
            smearL[(size_t) smearPos] = l[i]; smearR[(size_t) smearPos] = r[i];
            float tl = 0.0f, tr = 0.0f;
            for (int k = 0; k < 10; ++k)
            {
                int rp = smearPos - (int) ((smearDelay[(size_t) k] + mod[k]) * (float) sr);
                while (rp < 0) rp += len;
                if (k % 2 == 0) tl += smearR[(size_t) rp] * 0.18f; else tr += smearL[(size_t) rp] * 0.18f;
            }
            l[i] = l[i] * (1.0f - settings.smear * 0.5f) + tl * settings.smear;
            r[i] = r[i] * (1.0f - settings.smear * 0.5f) + tr * settings.smear;
            if (++smearPos >= len) smearPos = 0;
        }
    }

    // TAPE: the playback speed wobbles (wow ~0.5 Hz, flutter ~6 Hz, a slow random drift)
    if (settings.warp > 0.001f)
    {
        const int len = (int) tapeL.size();
        const float drift = tapeRand.next (n);
        for (int i = 0; i < n; ++i)
        {
            tapeT += 1.0 / sr;
            const double wow = settings.warp * (0.0022 * std::sin (twoPi * 0.47 * tapeT) + 0.0007 * std::sin (twoPi * 6.3 * tapeT) + 0.0012 * drift);
            tapeL[(size_t) tapePos] = l[i]; tapeR[(size_t) tapePos] = r[i];
            double rp = tapePos - (0.0045 + wow) * sr;
            while (rp < 0) rp += len;
            const int i0 = (int) rp % len, i1 = (i0 + 1) % len;
            const float fr = (float) (rp - std::floor (rp));
            l[i] = tapeL[(size_t) i0] * (1.0f - fr) + tapeL[(size_t) i1] * fr;
            r[i] = tapeR[(size_t) i0] * (1.0f - fr) + tapeR[(size_t) i1] * fr;
            if (++tapePos >= len) tapePos = 0;
        }
    }
    // LO-FI: an old cassette - saturation, the highs rolled off, a little hiss
    if (settings.lofi > 0.001f)
    {
        const float lf = settings.lofi;
        const float cutoff = 18000.0f * std::pow (0.16f, lf);
        const float a = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * cutoff / (float) sr);
        const float drive = 1.0f + 2.0f * lf, norm = 1.0f / std::tanh (drive);
        const float hiss = 0.004f * lf * lf;
        for (int i = 0; i < n; ++i)
        {
            hissSeed = hissSeed * 1664525u + 1013904223u;
            const float h1 = (float) (int) hissSeed * (1.0f / 2147483648.0f);
            hissSeed = hissSeed * 1664525u + 1013904223u;
            const float h2 = (float) (int) hissSeed * (1.0f / 2147483648.0f);
            lofiL += (std::tanh (l[i] * drive) * norm - lofiL) * a;
            lofiR += (std::tanh (r[i] * drive) * norm - lofiR) * a;
            l[i] = lofiL + h1 * hiss; r[i] = lofiR + h2 * hiss;
        }
    }

    // the ROOM, fed with the sound and (SHIMMER) the sound an octave higher
    wet.setSize (2, n, false, false, true);
    float* wl = wet.getWritePointer (0);
    float* wr = wet.getWritePointer (1);
    const int W = (int) shimBufL.size() - 4;
    for (int i = 0; i < n; ++i)
    {
        float sl = 0.0f, sr2 = 0.0f;
        if (settings.shimmer > 0.001f)
        {
            // an octave up: two read heads sweep through a short buffer twice as fast as it fills, crossfaded
            shimBufL[(size_t) shimPos] = l[i]; shimBufR[(size_t) shimPos] = r[i];
            shimRead += 1.0 / (double) W;
            if (shimRead >= 1.0) shimRead -= 1.0;
            for (int h = 0; h < 2; ++h)
            {
                const double p = wrap (shimRead + 0.5 * h);
                const double delay = (1.0 - p) * W + 2.0;
                double rp = shimPos - delay;
                while (rp < 0) rp += (double) shimBufL.size();
                const int i0 = (int) rp % (int) shimBufL.size(), i1 = (i0 + 1) % (int) shimBufL.size();
                const float fr = (float) (rp - std::floor (rp));
                const float g = (float) std::sin (juce::MathConstants<double>::pi * p);
                sl += g * (shimBufL[(size_t) i0] * (1.0f - fr) + shimBufL[(size_t) i1] * fr);
                sr2 += g * (shimBufR[(size_t) i0] * (1.0f - fr) + shimBufR[(size_t) i1] * fr);
            }
            if (++shimPos >= (int) shimBufL.size()) shimPos = 0;
            sl = shimmerLp.processSample (0, sl); sr2 = shimmerLp.processSample (1, sr2);
        }
        wl[i] = l[i] + sl * settings.shimmer * 1.5f;
        wr[i] = r[i] + sr2 * settings.shimmer * 1.5f;
    }
    juce::dsp::AudioBlock<float> block (wet);
    room.process (juce::dsp::ProcessContextReplacing<float> (block));
    const float mix = settings.mix;
    for (int i = 0; i < n; ++i)
    {
        l[i] = l[i] * (1.0f - mix) + wl[i] * mix * 3.0f;
        r[i] = r[i] * (1.0f - mix) + wr[i] * mix * 3.0f;
    }
}

void Engine::process (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi)
{
    // a new room is ready: load it here, on the audio thread (the only thread that talks to the convolution)
    {
        std::unique_ptr<juce::AudioBuffer<float>> ir;
        if (irLock.tryEnter()) { ir = std::move (pendingIr); irLock.exit(); }
        if (ir != nullptr)
            room.loadImpulseResponse (std::move (*ir), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    }
    const int n = buffer.getNumSamples();
    buffer.clear();
    float* l = buffer.getWritePointer (0);
    std::vector<float> dummy;
    float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (r == nullptr) { dummy.assign ((size_t) n, 0.0f); r = dummy.data(); }

    // your keys play the voices too (each new key takes the next voice type)
    static int nextType = 0;
    int pos = 0;
    auto renderTo = [&] (int end)
    {
        while (pos < end)
        {
            const int len = juce::jmin (64, end - pos);
            renderSynth (l + pos, r + pos, len);
            pos += len;
        }
    };
    for (const auto meta : midi)
    {
        renderTo (juce::jlimit (0, n, meta.samplePosition));
        const auto m = meta.getMessage();
        if (m.isNoteOn())
        {
            int type = 0;
            for (int k = 0; k < numVoiceTypes && type <= 0; ++k) type = settings.voiceType[(size_t) ((nextType + k) % numVoiceTypes)];
            nextType = (nextType + 1) % numVoiceTypes;
            startVoice (m.getNoteNumber(), 0.6f + 0.4f * m.getFloatVelocity(), type > 0 ? type : 1, true);
        }
        else if (m.isPitchWheel()) bendSemis = bendRange * (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
        else if (m.isNoteOff() || m.isAllNotesOff() || m.isAllSoundOff())
        {
            for (auto& v : voices)
                if (v.on && v.held && (! m.isNoteOff() || v.note == m.getNoteNumber()))
                    v.held = false;
        }
    }
    renderTo (n);

    effects (l, r, n);

    // LIMITER (2 ms look-ahead, holds the needed gain until the peak has passed)
    const float g = juce::Decibels::decibelsToGain (settings.level);
    const int D = (int) limL.size();
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float xl = l[i] * g, xr = r[i] * g;
        const float want = juce::jmin (1.0f, 0.72f / juce::jmax (1.0e-6f, juce::jmax (std::abs (xl), std::abs (xr))));
        if (want <= limHold || limHoldCount <= 0) { limHold = want; limHoldCount = D; } else --limHoldCount;
        limGain = limHold < limGain ? limGain + (limHold - limGain) * limAttack : limGain + (limHold - limGain) * limRelease;
        const float dl = limL[(size_t) limPos], dr = limR[(size_t) limPos];
        limL[(size_t) limPos] = xl; limR[(size_t) limPos] = xr;
        if (++limPos >= D) limPos = 0;
        float ol = dl * limGain, orr = dr * limGain;
        if (! std::isfinite (ol)) ol = 0.0f;
        if (! std::isfinite (orr)) orr = 0.0f;
        l[i] = ol; r[i] = orr;
        peak = juce::jmax (peak, std::abs (ol), std::abs (orr));
    }
    outLevel.store (peak);
}
} // namespace drift
