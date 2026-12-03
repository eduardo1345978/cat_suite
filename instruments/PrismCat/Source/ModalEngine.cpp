#include "ModalEngine.h"

namespace modal
{
namespace
{
    //  The prototype's physics: name, ring time, loss per kHz, stiffness (0 skin .. 1 plate), imperfection
    const Material materials[numMaterials] {
        { "Glass",     2.2f,  0.35f, 0.55f, 0.0008f },
        { "Crystal",   2.8f,  0.25f, 0.60f, 0.0005f },
        { "Steel",     6.0f,  0.08f, 0.75f, 0.0006f },
        { "Bronze",    5.0f,  0.12f, 0.70f, 0.0015f },
        { "Aluminium", 3.5f,  0.15f, 0.72f, 0.0010f },
        { "Ice",       1.2f,  0.60f, 0.60f, 0.0012f },
        { "Ceramic",   0.9f,  0.80f, 0.50f, 0.0020f },
        { "Wood",      0.55f, 1.60f, 0.35f, 0.0020f },
        { "Bamboo",    0.8f,  1.20f, 0.40f, 0.0015f },
        { "Stone",     0.35f, 0.90f, 0.65f, 0.0030f },
    };

    /** A repeatable "random" number -1..1 per mode (the object's own imperfection: the same every time you play). */
    float modeJitter (int m)
    {
        juce::uint32 x = (juce::uint32) m * 2654435761u + 12345u;
        x ^= x >> 13; x *= 0x5bd1e995u; x ^= x >> 15;
        return (float) (x & 0xffff) / 32767.5f - 1.0f;
    }

    struct Blend { float t60, loss, stiff, split; };
    Blend blendAt (float x)
    {
        x = juce::jlimit (0.0f, (float) (numMaterials - 1), x);
        const int i = juce::jmin (numMaterials - 2, (int) x);
        const float t = x - (float) i;
        const auto& A = materials[i];
        const auto& B = materials[i + 1];
        auto lg = [t] (float p, float q) { return std::exp (std::log (p) * (1.0f - t) + std::log (q) * t); };
        return { lg (A.t60, B.t60), lg (A.loss, B.loss), A.stiff * (1.0f - t) + B.stiff * t, lg (A.split, B.split) };
    }
}

const Material& material (int i) { return materials[juce::jlimit (0, numMaterials - 1, i)]; }
juce::StringArray materialNames() { juce::StringArray n; for (auto& m : materials) n.add (m.name); return n; }

//==============================================================================
Engine::Engine() { current = builder.latest(); }

void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate > 0 ? sampleRate : 48000.0;
    for (auto& v : voices) v.on = false;
    fdn.prepare (sr);
    limL.assign ((size_t) juce::jmax (1, (int) (0.002 * sr)), 0.0f);
    limR.assign (limL.size(), 0.0f);
    limPos = 0; limGain = 1.0f; limHold = 1.0f; limHoldCount = 0;
    limAttack = 1.0f - std::exp (-6.0f / (float) limL.size());          // reaches the target (99.7 %) within the look-ahead
    limRelease = 1.0f - std::exp (-1.0f / (0.25f * (float) sr));       // lets go over ~0.25 s
    const auto len = (size_t) (sr * 2.1);
    echoL.assign (len, 0.0f);
    echoR.assign (len, 0.0f);
    echoPos = 0;
}

void Engine::strikeAt (int node, float velocity)
{
    pendingVel.store (velocity);
    pendingNode.store (node);
}

Engine::Voice* Engine::voiceFor (int note, int channel)
{
    // the same key on a ringing voice: strike that same object again (the energy adds up, like a real one)
    for (auto& v : voices) if (v.on && ! v.fading && v.note == note && v.channel == channel) return &v;
    int sounding = 0;
    for (auto& v : voices) if (v.on && ! v.fading) ++sounding;
    if (sounding >= maxSounding)
    {
        // too many: the oldest (released first) fades out in ~10 ms instead of being cut (a cut = a click)
        Voice* old = nullptr;
        for (auto& v : voices) if (v.on && ! v.fading && ! v.held && (old == nullptr || v.order < old->order)) old = &v;
        if (old == nullptr) for (auto& v : voices) if (v.on && ! v.fading && (old == nullptr || v.order < old->order)) old = &v;
        if (old != nullptr) { old->fading = true; old->held = old->sustained = false; old->bowTarget = 0.0f; updateVoice (*old); steals.fetch_add (1); }
    }
    for (auto& v : voices) if (! v.on) return &v;
    Voice* best = nullptr;                 // every slot busy (very rare): take the quietest fading one
    for (auto& v : voices) if (v.fading && (best == nullptr || v.order < best->order)) best = &v;
    if (best == nullptr) for (auto& v : voices) if (best == nullptr || v.order < best->order) best = &v;
    return best;
}

void Engine::start (Voice& v, int note, float velocity, int channel, int node)
{
    if (! v.on || v.note != note)
    {
        v.re.fill (0.0f); v.im.fill (0.0f);
        v.lp = 0.0f;
    }
    v.on = true; v.held = true; v.sustained = false; v.fading = false;
    v.drift = (rnd.nextFloat() * 2.0f - 1.0f) * 9.0f; v.driftTo = v.drift;     // every note starts a little out of tune (WARP)
    v.note = note; v.channel = channel; v.velocity = velocity; v.order = ++orderCounter;
    v.seed = (juce::uint32) (note * 7919 + (int) v.order * 31 + 1);

    // where the mallet lands: POSITION, plus a little SPREAD so every note is a slightly different spot
    v.model = current;
    if (node < 0 && current != nullptr)
    {
        const float pos = juce::jlimit (0.0f, 1.0f, settings.position + settings.move * 0.45f * (float) std::sin (movePhase)
                                                    + (rnd.nextFloat() * 2.0f - 1.0f) * settings.spread * 0.35f);
        node = current->nodeFor (pos);
    }
    v.node = juce::jmax (0, node);
    lastNode.store (v.node);
    strikes.fetch_add (1);
    lastHit.store (velocity);

    // the mallet: a harder strike = a shorter contact = a brighter sound (0.15 .. 3.2 ms)
    const float h = juce::jlimit (0.0f, 1.0f, settings.hardness + settings.velHard * (velocity - 0.6f) * 0.8f);
    v.hard = h;
    v.contactLen = juce::jmax (2, (int) (0.00025 * sr));     // a very short push; the mallet's softness is a filter (as in the prototype)
    v.contactPos = settings.bow > 0.99f ? v.contactLen : 0;           // pure bowing: no strike
    v.contactSum = 0.0f;
    for (int i = 0; i < v.contactLen; ++i) v.contactSum += std::sin (juce::MathConstants<float>::pi * (i + 0.5f) / (float) v.contactLen);
    v.bowTarget = settings.bow;
    v.bowAmt = 0.0f;
    updateVoice (v);
}

void Engine::updateVoice (Voice& v)
{
    if (v.model == nullptr) v.model = current;
    if (v.model == nullptr) return;
    const auto& M = *v.model;
    const Blend mat = blendAt (settings.material);
    // STIFFNESS: the spring net between a skin (tones close together) and a plate (tones far apart), as in the prototype
    const double st = juce::jlimit (0.0, 0.98, (double) mat.stiff + (settings.stiffness - 0.5) * 0.6);
    const double D = juce::jmax (1.0e-6f, M.maxDiag);
    auto stiffK = [st, D] (double lam) { return (1.0 - st) * lam + st * lam * lam / D; };
    const double k1 = stiffK (juce::jmax (1.0e-9f, M.eigen[0]));
    const float decayMul = std::pow (4.0f, (settings.decay - 0.5f) * 2.0f);        // 0.25x .. 4x as long
    const float dampMul = std::pow (4.0f, (settings.damping - 0.5f) * 2.0f);       // highs die 0.25x .. 4x as fast
    const float split = mat.split * std::pow (4.0f, (settings.imperfection - 0.5f) * 2.0f);
    const bool damped = ! v.held && ! v.sustained;
    const float damperLoss = v.fading ? 700.0f : damped ? settings.damper * settings.damper * 60.0f : 0.0f;
    // WARP: the tape's wow / flutter (shared) plus this note's own drift, in cents
    const double warpSemis = (tapeCents + v.drift * settings.warp) / 100.0;
    const double f0 = 440.0 * std::pow (2.0, (v.note - 69 + bend * settings.bendRange + warpSemis) / 12.0);
    const float width = settings.stereo;
    const double fc = 600.0 + v.hard * 9000.0;                                     // the mallet: a soft one lets fewer highs through

    int count = 0;
    for (int m = 0; m < maxModes; ++m)
    {
        const size_t i = (size_t) m;
        const float e = M.eigen[i];
        double ratio0 = e > 0.0f ? std::sqrt (stiffK (e) / k1) : 0.0;
        // TUNE: pull every tone towards the nearest whole multiple of the note (the harmonic series)
        if (ratio0 > 0.0) ratio0 += settings.tune * (std::max (1.0, std::round (ratio0)) - ratio0);
        double f = f0 * ratio0;
        f *= 1.0 + (double) (split * modeJitter (m));
        if (e <= 0.0f || f >= sr * 0.45)
        {
            v.cr[i] = v.ci[i] = v.gl[i] = v.gr[i] = v.push[i] = 0.0f;
            continue;
        }
        count = m + 1;
        const float T = mat.t60 * decayMul / (1.0f + mat.loss * dampMul * (float) (f / 1000.0));
        const float loss = 6.9f / juce::jmax (0.01f, T) + damperLoss;
        const double radius = std::exp (-loss / sr);
        const double w = juce::MathConstants<double>::twoPi * f / sr;
        v.cr[i] = (float) (radius * std::cos (w));
        v.ci[i] = (float) (radius * std::sin (w));
        // pushed as much as the object moves where it is struck; heard as much as it moves at the microphones
        v.push[i] = M.at (v.node, m) * (float) (1.0 / (1.0 + (f / fc) * (f / fc)));
        const float sl = M.at (M.micL, m), sr2 = M.at (M.micR, m);
        const float centre = 0.5f * (std::abs (sl) + std::abs (sr2));
        v.gl[i] = centre * (1.0f - width) + sl * width;
        v.gr[i] = centre * (1.0f - width) + sr2 * width;
    }
    v.modes = count;
}

void Engine::renderVoice (Voice& v, float* l, float* r, int n)
{
    const float strikeGain = v.velocity * 0.9f;
    const float bowGain = settings.bowPressure * (0.5f + 0.5f * v.velocity) * (0.6f + 0.8f * juce::jmax (wheel, pressure));
    float energy = 0.0f;
    for (int j = 0; j < n; ++j)
    {
        // the force on the object this sample: the mallet's half-sine pulse, and / or the bow's friction noise
        float force = 0.0f, tick = 0.0f;
        if (v.contactPos < v.contactLen)
        {
            const float s = std::sin (juce::MathConstants<float>::pi * (v.contactPos + 0.5f) / (float) v.contactLen) / v.contactSum;
            force += s * strikeGain * 40.0f;
            tick = (s - v.tickPrev) * strikeGain * 1.5f;               // the mallet's own little "tick"
            v.tickPrev = s;
            ++v.contactPos;
        }
        v.bowAmt += ((v.held || v.sustained ? v.bowTarget : 0.0f) - v.bowAmt) * 0.0004f;   // the bow swells in / out slowly
        if (v.bowAmt > 1.0e-4f)
        {
            v.seed = v.seed * 1664525u + 1013904223u;
            const float noise = (float) (int) v.seed * (1.0f / 2147483648.0f);
            v.lp += (noise - v.lp) * 0.25f;                            // friction noise, a bit darker than white
            force += v.lp * v.bowAmt * bowGain * 1.25f;
        }
        float outL = tick, outR = tick;
        for (int m = 0; m < v.modes; ++m)
        {
            const size_t i = (size_t) m;
            const float x = v.re[i] + force * v.push[i];
            const float y = v.im[i];
            const float nx = x * v.cr[i] - y * v.ci[i];
            const float ny = x * v.ci[i] + y * v.cr[i];
            v.re[i] = nx; v.im[i] = ny;
            outL += ny * v.gl[i];
            outR += ny * v.gr[i];
        }
        l[j] += outL * 0.0667f;
        r[j] += outR * 0.0667f;
    }
    for (int m = 0; m < v.modes; ++m)
    {
        const size_t i = (size_t) m;
        const float a = v.re[i] * v.re[i] + v.im[i] * v.im[i];
        energy += a;
        const float shown = std::sqrt (a) * 0.6f;
        if (shown > modeLevel[i].load (std::memory_order_relaxed)) modeLevel[i].store (shown, std::memory_order_relaxed);
    }
    if (energy < 1.0e-9f && v.contactPos >= v.contactLen && v.bowAmt < 1.0e-4f && ! v.held && ! v.sustained) { v.on = false; v.fading = false; v.note = -1; }
}

void Engine::handle (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
    {
        // STRUM: notes that arrive together (a chord) are played one after another, like a hand across strings
        if (settings.strum > 0.001f)
        {
            chordIndex = (clock - lastOnAt) < (juce::int64) (0.03 * sr) ? chordIndex + 1 : 0;
            lastOnAt = clock;
            if (chordIndex > 0)
            {
                pending.push_back ({ m.getNoteNumber(), m.getChannel(), (int) (chordIndex * settings.strum * 0.09 * sr), m.getFloatVelocity(), false });
                return;
            }
        }
        if (auto* v = voiceFor (m.getNoteNumber(), m.getChannel())) start (*v, m.getNoteNumber(), m.getFloatVelocity(), m.getChannel(), -1);
    }
    else if (m.isNoteOff())
    {
        for (auto& p : pending) if (p.note == m.getNoteNumber() && p.channel == m.getChannel()) p.released = true;
        for (auto& v : voices)
            if (v.on && v.held && v.note == m.getNoteNumber() && v.channel == m.getChannel())
            {
                v.held = false;
                v.sustained = pedal;
                updateVoice (v);          // the damper falls on it
            }
    }
    else if (m.isSustainPedalOn())  pedal = true;
    else if (m.isSustainPedalOff())
    {
        pedal = false;
        for (auto& v : voices) if (v.sustained) { v.sustained = false; updateVoice (v); }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        pedal = false;
        pending.clear();
        for (auto& v : voices) if (v.on) { v.held = v.sustained = false; updateVoice (v); }
    }
    else if (m.isPitchWheel()) bend = ((float) m.getPitchWheelValue() - 8192.0f) / 8192.0f;
    else if (m.isController() && m.getControllerNumber() == 1) wheel = (float) m.getControllerValue() / 127.0f;
    else if (m.isChannelPressure()) pressure = (float) m.getChannelPressureValue() / 127.0f;
}

void Engine::restrike (Voice& v, float velocity)
{
    if (v.model == nullptr) return;
    v.node = rnd.nextInt ((int) v.model->nodes.size());
    v.velocity = velocity;
    v.hard = juce::jlimit (0.0f, 1.0f, settings.hardness * (0.6f + 0.4f * velocity));
    v.contactPos = 0;
    lastNode.store (v.node);
    strikes.fetch_add (1);
    updateVoice (v);
}

void Engine::renderRange (float* l, float* r, int n)
{
    while (n > 0)
    {
        int step = n;
        for (auto& p : pending) step = juce::jmin (step, juce::jmax (0, p.wait));
        if (step > 0) { renderSegment (l, r, step); l += step; r += step; n -= step; clock += step; }
        for (auto& p : pending) p.wait -= step;
        for (size_t i = 0; i < pending.size();)
        {
            if (pending[i].wait <= 0)
            {
                const auto p = pending[i];
                pending.erase (pending.begin() + (long) i);
                if (auto* v = voiceFor (p.note, p.channel))
                {
                    start (*v, p.note, p.velocity, p.channel, -1);
                    if (p.released) { v->held = false; v->sustained = pedal; updateVoice (*v); }
                }
            }
            else ++i;
        }
        if (step == 0 && pending.empty()) continue;
    }
}

void Engine::renderSegment (float* l, float* r, int n)
{
    if (n <= 0) return;
    movePhase = std::fmod (movePhase + (double) n / sr * 0.13 * juce::MathConstants<double>::twoPi, juce::MathConstants<double>::twoPi);
    // WARP: worn tape - a slow wow (~0.5 Hz) and a quick flutter (~6 Hz), and every note wanders on its own
    if (settings.warp > 0.001f)
    {
        const double dt = (double) n / sr;
        wowPhase = std::fmod (wowPhase + dt * 0.47 * juce::MathConstants<double>::twoPi, juce::MathConstants<double>::twoPi);
        flutterPhase = std::fmod (flutterPhase + dt * 6.3 * juce::MathConstants<double>::twoPi, juce::MathConstants<double>::twoPi);
        const float w = settings.warp;
        tapeCents = w * w * 22.0f * (float) std::sin (wowPhase) + w * 3.5f * (float) std::sin (flutterPhase)
                  + w * 6.0f * (float) std::sin (wowPhase * 0.37 + 1.3);
        for (auto& v : voices)
            if (v.on)
            {
                if (rnd.nextFloat() < (float) dt * 0.7f) v.driftTo = (rnd.nextFloat() * 2.0f - 1.0f) * 14.0f;
                v.drift += (v.driftTo - v.drift) * juce::jmin (1.0f, (float) dt * 0.8f);
            }
    }
    else tapeCents = 0.0f;
    // CHIME: while a key is held (or the pedal is down), the object is struck again now and then, softly, somewhere else
    if (settings.chime > 0.001f)
    {
        const float perSecond = settings.chime * settings.chime * 7.0f;
        for (auto& v : voices)
            if (v.on && ! v.fading && (v.held || v.sustained) && rnd.nextFloat() < perSecond * (float) n / (float) sr)
                restrike (v, 0.15f + 0.45f * rnd.nextFloat() * rnd.nextFloat());
    }
    int on = 0;
    for (auto& v : voices) if (v.on) ++on;
    const float want = 1.0f / std::sqrt (1.0f + 0.7f * (float) juce::jmax (0, on - 1));     // 8 notes = about as loud as 2.6, not 8
    for (auto& v : voices) if (v.on) renderVoice (v, l, r, n);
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
    std::vector<float> dummy;
    float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (r == nullptr) { dummy.assign ((size_t) n, 0.0f); r = dummy.data(); }

    // a new shape finished in the background: re-tune every ringing voice to it
    if (auto latest = builder.latest(); latest != current)
    {
        current = latest;        // new notes use the new shape; ringing ones keep theirs (no jump in pitch mid-note)
    }
    for (auto& v : voices) if (v.on) updateVoice (v);            // knobs / bend may have moved

    for (auto& lv : modeLevel) lv.store (lv.load (std::memory_order_relaxed) * 0.85f, std::memory_order_relaxed);

    // a strike from the screen
    if (const int node = pendingNode.exchange (-1); node >= 0 && current != nullptr)
    {
        static int notePick = 0;
        const int note = 60;
        juce::ignoreUnused (notePick);
        if (auto* v = voiceFor (note, 17)) { start (*v, note, pendingVel.load(), 17, juce::jmin (node, (int) current->nodes.size() - 1)); v->held = false; updateVoice (*v); }
    }

    int pos = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        renderRange (l + pos, r + pos, at - pos);
        pos = at;
        handle (meta.getMessage());
    }
    renderRange (l + pos, r + pos, n - pos);

    // ECHO: ping-pong, darker with every repeat
    if (settings.echo > 0.001f && ! echoL.empty())
    {
        echoTimeNow += (settings.echoTime - echoTimeNow) * 0.05f;
        const int len = (int) echoL.size();
        const int d = juce::jlimit (1, len - 1, (int) (echoTimeNow * sr));
        const float fb = 0.4f, mix = settings.echo * 0.45f;
        for (int i = 0; i < n; ++i)
        {
            int rp = echoPos - d; if (rp < 0) rp += len;
            const float el = echoL[(size_t) rp], er = echoR[(size_t) rp];
            echoLp += (er - echoLp) * 0.35f;  echoLpR += (el - echoLpR) * 0.35f;
            echoL[(size_t) echoPos] = (l[i] + r[i]) * 0.5f + echoLp * fb;
            echoR[(size_t) echoPos] = echoLpR * fb;
            l[i] += el * mix; r[i] += er * mix;
            if (++echoPos >= len) echoPos = 0;
        }
    }
    fdn.process (l, r, n, settings.space, settings.tail);

    // LOFI: an old cassette - warm saturation, the highs rolled off, a little hiss
    if (settings.lofi > 0.001f)
    {
        const float lf = settings.lofi;
        const float cutoff = 18000.0f * std::pow (0.16f, lf);                  // 18 kHz .. ~2.9 kHz
        const float a = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * cutoff / (float) sr);
        const float drive = 1.0f + lf * 2.5f, make = 1.0f / std::tanh (drive * 0.5f) * 0.5f;
        const float hiss = lf * lf * 0.004f;
        for (int i = 0; i < n; ++i)
        {
            hissSeed = hissSeed * 1664525u + 1013904223u;
            const float h1 = (float) (int) hissSeed * (1.0f / 2147483648.0f);
            hissSeed = hissSeed * 1664525u + 1013904223u;
            const float h2 = (float) (int) hissSeed * (1.0f / 2147483648.0f);
            lofiL += (std::tanh (l[i] * drive) * make - lofiL) * a;
            lofiR += (std::tanh (r[i] * drive) * make - lofiR) * a;
            l[i] = lofiL + h1 * hiss;
            r[i] = lofiR + h2 * hiss;
        }
    }

    // LIMITER (2 ms look-ahead): when many notes pile up, the volume is turned down smoothly before the peak arrives,
    // so the waveform keeps its shape (a ceiling would bend it = distortion). A safety ceiling stays far above it.
    const float g = juce::Decibels::decibelsToGain (settings.level);
    const int D = (int) limL.size();
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float xl = l[i] * g, xr = r[i] * g;
        const float want = juce::jmin (1.0f, 0.72f / juce::jmax (1.0e-6f, juce::jmax (std::abs (xl), std::abs (xr))));
        // hold the lowest gain needed for the whole look-ahead: the peak that asked for it is still on its way to the output
        if (want <= limHold || limHoldCount <= 0) { limHold = want; limHoldCount = D; }
        else --limHoldCount;
        limGain = limHold < limGain ? limGain + (limHold - limGain) * limAttack : limGain + (limHold - limGain) * limRelease;
        const float dl = limL[(size_t) limPos], dr = limR[(size_t) limPos];
        limL[(size_t) limPos] = xl; limR[(size_t) limPos] = xr;
        if (++limPos >= D) limPos = 0;
        for (auto [src, dst] : { std::pair<float, float*> { dl * limGain, l + i }, std::pair<float, float*> { dr * limGain, r + i } })
        {
            float x = src;
            const float ax = std::abs (x);
            if (ax > 0.92f) x = std::copysign (0.92f + 0.08f * std::tanh ((ax - 0.92f) / 0.08f), x);
            if (! std::isfinite (x)) x = 0.0f;
            *dst = x;
            peak = juce::jmax (peak, std::abs (x));
        }
    }
    outLevel.store (peak);
}

//==============================================================================
void Engine::Fdn::prepare (double sampleRate)
{
    rate = sampleRate;
    static const int base[8] { 1123, 1381, 1597, 1831, 2053, 2339, 2617, 2963 };
    for (int i = 0; i < 8; ++i)
    {
        len[(size_t) i] = (int) (base[i] * sampleRate / 48000.0);
        line[(size_t) i].assign ((size_t) len[(size_t) i] + 2, 0.0f);
        modPhase[(size_t) i] = (float) i * 0.7f;
        pos[(size_t) i] = 0;
        damp[(size_t) i] = 0.0f;
    }
    ap1.assign ((size_t) (int) (241 * sampleRate / 48000.0), 0.0f);
    ap2.assign ((size_t) (int) (373 * sampleRate / 48000.0), 0.0f);
    ap1p = ap2p = 0;
}

void Engine::Fdn::process (float* l, float* r, int n, float amount, float tail)
{
    if (amount < 0.001f) return;
    const float t = 1.0f + tail * tail * 14.0f;          // TAIL: T60 1 .. 15 s
    const float wet = amount * 0.5f;
    std::array<float, 8> g;
    for (int i = 0; i < 8; ++i) g[(size_t) i] = std::pow (10.0f, -3.0f * (float) len[(size_t) i] / (float) (t * rate));
    for (int s = 0; s < n; ++s)
    {
        // input: mono, through two all-pass diffusers (smears the attack into a cloud)
        float in = (l[s] + r[s]) * 0.5f;
        auto allpass = [] (std::vector<float>& buf, int& p, float x, float k)
        {
            const float y = buf[(size_t) p];
            const float o = -k * x + y;
            buf[(size_t) p] = x + k * o;
            if (++p >= (int) buf.size()) p = 0;
            return o;
        };
        in = allpass (ap1, ap1p, in, 0.6f);
        in = allpass (ap2, ap2p, in, 0.6f);

        std::array<float, 8> o;
        float sum = 0.0f;
        for (int i = 0; i < 8; ++i)
        {
            const size_t k = (size_t) i;
            // every line's length drifts by a few samples, slowly: the tail turns into a cloud instead of ringing like metal
            modPhase[k] += (0.07f + 0.031f * (float) i) / (float) rate * juce::MathConstants<float>::twoPi;
            if (modPhase[k] > juce::MathConstants<float>::twoPi) modPhase[k] -= juce::MathConstants<float>::twoPi;
            const float delay = (float) len[k] - 9.0f + 8.0f * std::sin (modPhase[k]);
            const int size = (int) line[k].size();
            float rpf = (float) pos[k] - delay;
            while (rpf < 0.0f) rpf += (float) size;
            const int r0 = (int) rpf % size, r1 = (r0 + 1) % size;
            const float fr = rpf - std::floor (rpf);
            float y = line[k][(size_t) r0] * (1.0f - fr) + line[k][(size_t) r1] * fr;
            damp[k] += (y - damp[k]) * 0.45f;            // each trip around darkens the tail a little
            o[k] = damp[k] * g[k];
            sum += o[k];
        }
        const float h = sum * (2.0f / 8.0f);              // Householder mixing: every line feeds every other
        for (int i = 0; i < 8; ++i)
        {
            const size_t k = (size_t) i;
            line[k][(size_t) pos[k]] = o[k] - h + in * (i % 2 == 0 ? 0.5f : -0.5f);
            if (++pos[k] >= (int) line[k].size()) pos[k] = 0;
        }
        const float outL = o[0] - o[2] + o[4] - o[6] + o[1] * 0.5f;
        const float outR = o[1] - o[3] + o[5] - o[7] + o[2] * 0.5f;
        l[s] += outL * wet;
        r[s] += outR * wet;
    }
}
} // namespace modal
