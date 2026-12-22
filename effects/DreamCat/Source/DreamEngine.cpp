#include "DreamEngine.h"

namespace dream
{
void Engine::prepare (double sampleRate, int)
{
    sr = sampleRate;
    memory.setSize (2, (int) (sr * maxMemorySec) + 16);
    static const int combLen[4] { 1116, 1188, 1277, 1356 }, apLen[2] { 556, 441 };
    for (int c = 0; c < 2; ++c)
    {
        for (int i = 0; i < 4; ++i) combs[c][i].b.assign ((size_t) ((combLen[i] + c * 23) * sr / 44100.0), 0.0f);
        for (int i = 0; i < 2; ++i) aps[c][i].b.assign ((size_t) ((apLen[i] + c * 13) * sr / 44100.0), 0.0f);
    }
    dreamSm.reset (sr, 0.08);
    reset();
}

void Engine::reset()
{
    memory.clear();
    writePos = 0; memLen = 1; grainLen = 8000; numGrains = 1; lastGrainSettingLen = 0; lastMemorySec = 0.0f;
    for (auto& f : feat) f = {};
    for (auto& l : uiGrainLevel) l = 0.0f;
    accSq = headSq = tailSq = 0; accZc = headZc = tailZc = 0; lastIn = 0;
    for (auto& v : voices) v = {};
    nextVoice = 0; samplesToNext = 0; current = -1;
    sleepAmt = 0; inEnv = 0; quietSamples = 0;
    driftPhase = driftValue = driftTarget = 0;
    for (auto& side : combs) for (auto& c : side) { std::fill (c.b.begin(), c.b.end(), 0.0f); c.p = 0; c.lp = 0; }
    for (auto& side : aps) for (auto& a : side) { std::fill (a.b.begin(), a.b.end(), 0.0f); a.p = 0; }
    hazeLp[0] = hazeLp[1] = 0;
}

void Engine::analyseGrain (int g)
{
    // how loud and how bright (zero crossings) the whole grain, its first quarter and its last quarter are
    const int s0 = grainStart (g), q = juce::jmax (1, grainLen / 4);
    double sq = 0, hs = 0, ts = 0; int zc = 0, hz = 0, tz = 0;
    const float* m = memory.getReadPointer (0);
    const float* m2 = memory.getReadPointer (1);
    float prev = 0.5f * (m[s0] + m2[s0]);
    for (int i = 0; i < grainLen; ++i)
    {
        const double x = 0.5f * (m[s0 + i] + m2[s0 + i]);
        const bool cross = (x >= 0) != (prev >= 0);
        sq += x * x; zc += cross;
        if (i < q) { hs += x * x; hz += cross; }
        if (i >= grainLen - q) { ts += x * x; tz += cross; }
        prev = x;
    }
    auto& f = feat[(size_t) g];
    f.rms = (float) std::sqrt (sq / grainLen);
    f.zcr = (float) zc / (float) grainLen;
    f.headRms = (float) std::sqrt (hs / q); f.headZcr = (float) hz / (float) q;
    f.tailRms = (float) std::sqrt (ts / q); f.tailZcr = (float) tz / (float) q;
    f.valid = f.rms > 0.0015f;                      // silence is not worth dreaming about
    uiGrainLevel[(size_t) g] = f.valid ? juce::jmin (1.0f, f.rms * 4.0f) : 0.0f;
}

int Engine::chooseNext (int from, float weird)
{
    const int writing = writePos / grainLen;
    auto usable = [&] (int g) { return g >= 0 && g < numGrains && g != writing && feat[(size_t) g].valid; };

    // mostly the real next grain (that's what keeps it musical), less so the weirder it gets
    if (usable (from) && usable ((from + 1) % numGrains) && rng.nextFloat() < (1.0f - weird) * 0.72f)
        return (from + 1) % numGrains;

    // otherwise: of a handful of random grains, the one that STARTS most like this one ENDS
    int best = -1; float bestScore = 1e9f;
    for (int k = 0; k < 20; ++k)
    {
        const int c = rng.nextInt (numGrains);
        if (! usable (c) || c == from) continue;
        float score = rng.nextFloat() * (0.05f + 1.5f * weird);
        if (usable (from))
        {
            const auto& a = feat[(size_t) from]; const auto& b = feat[(size_t) c];
            const float lv = std::abs (std::log ((a.tailRms + 1e-4f) / (b.headRms + 1e-4f)));
            const float br = std::abs (a.tailZcr - b.headZcr) * 12.0f;
            score += lv + br;
        }
        if (score < bestScore) { bestScore = score; best = c; }
    }
    return best;
}

void Engine::startVoice (Voice& v, int grain, float weird)
{
    v.grain = grain;
    v.pos = 0.0;
    v.len = 2 * grainLen;                 // a Hann window twice the grain, started every grain: they add up to 1
    v.rate = 1.0;
    if (weird > 0.05f)
    {
        if (rng.nextFloat() < weird * 0.22f) v.rate = -1.0;                                   // backwards
        if (rng.nextFloat() < weird * 0.12f) v.rate *= rng.nextBool() ? 2.0 : 0.5;            // an octave away
    }
    v.active = grain >= 0;
}

float Engine::voiceSample (Voice& v, int ch) const
{
    const double read = v.rate >= 0.0 ? v.pos * v.rate : (double) v.len * std::abs (v.rate) - v.pos * std::abs (v.rate);
    double idx = (double) grainStart (v.grain) + read;
    idx = std::fmod (idx, (double) memLen); if (idx < 0) idx += memLen;
    const int i0 = (int) idx; const int i1 = (i0 + 1) % memLen; const float fr = (float) (idx - i0);
    const float* m = memory.getReadPointer (ch);
    return m[i0] + (m[i1] - m[i0]) * fr;
}

void Engine::process (juce::AudioBuffer<float>& buffer, const Settings& s)
{
    const int n = buffer.getNumSamples(), chans = juce::jmin (2, buffer.getNumChannels());
    if (n == 0 || chans == 0) return;

    // memory and grain size: when they change, the grain boundaries move - every grain is analysed again
    const int gl = juce::jlimit (64, (int) (sr * 2.0), (int) (s.grainMs * 0.001 * sr));
    const float memSec = juce::jlimit (1.0f, (float) maxMemorySec - 0.5f, s.memorySec);
    if (gl != lastGrainSettingLen || std::abs (memSec - lastMemorySec) > 0.25f)
    {
        grainLen = juce::jmax (gl, (int) std::ceil (memSec * sr / maxGrains));
        numGrains = juce::jlimit (2, maxGrains, (int) (memSec * sr) / grainLen);
        memLen = numGrains * grainLen;
        writePos %= memLen;
        for (int g = 0; g < maxGrains; ++g) { if (g < numGrains) analyseGrain (g); else { feat[(size_t) g] = {}; uiGrainLevel[(size_t) g] = 0.0f; } }
        for (auto& v : voices) v.active = false;
        current = -1;
        lastGrainSettingLen = gl; lastMemorySec = memSec;
    }
    uiGrains = numGrains;

    dreamSm.setTargetValue (juce::jlimit (0.0f, 1.0f, s.dream));
    const float weird = juce::jlimit (0.0f, 1.0f, s.weird);
    const float hazeAmt = juce::jlimit (0.0f, 1.0f, s.haze);
    const float hazeA = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * (float) (18000.0 * std::pow (0.12, (double) hazeAmt)) / (float) sr);
    const float envA = 1.0f - std::exp (-1.0f / (0.02f * (float) sr));
    const float sleepIn = 1.0f - std::exp (-1.0f / (1.2f * (float) sr)), sleepOut = 1.0f - std::exp (-1.0f / (0.12f * (float) sr));
    float inPeak = 0.0f;

    auto* L = buffer.getWritePointer (0);
    auto* R = chans > 1 ? buffer.getWritePointer (1) : nullptr;
    for (int i = 0; i < n; ++i)
    {
        const float inL = L[i], inR = R ? R[i] : L[i];
        const float mono = 0.5f * (inL + inR);
        inPeak = juce::jmax (inPeak, std::abs (mono));

        // ---- listen: write into the memory (unless frozen)
        if (! s.freeze)
        {
            if (writePos % grainLen == 0)
            {
                const int g = writePos / grainLen;
                feat[(size_t) g].valid = false;            // being overwritten: not part of dreams now
                uiGrainLevel[(size_t) g] = 0.0f;
            }
            memory.setSample (0, writePos, inL);
            memory.setSample (1, writePos, inR);
            if (++writePos >= memLen) writePos = 0;
            if (writePos % grainLen == 0)                  // a grain is complete: remember what it sounds like
                analyseGrain ((writePos == 0 ? memLen : writePos) / grainLen - 1);
        }

        // ---- asleep or awake? (more than 0.8 s of near silence = the cat falls asleep)
        inEnv += (std::abs (mono) - inEnv) * envA;
        quietSamples = inEnv < 0.003f ? quietSamples + 1 : 0;
        const float sleepTarget = (s.sleep && quietSamples > (int) (0.8 * sr)) ? 1.0f : 0.0f;
        sleepAmt += (sleepTarget - sleepAmt) * (sleepTarget > sleepAmt ? sleepIn : sleepOut);

        // ---- dream: a new grain starts every grain-length
        if (--samplesToNext <= 0)
        {
            samplesToNext = grainLen;
            const int next = chooseNext (current, weird);
            if (next >= 0)
            {
                current = next;
                startVoice (voices[nextVoice], next, weird);
                nextVoice ^= 1;
                const int h = (uiPathHead.load() + 1) % 16;
                uiPath[(size_t) h] = next; uiPathHead = h;
                uiCurrent = next;
            }
        }
        // drift: a slow random pitch wander, like a tired tape
        driftPhase += 1.0f / (float) sr;
        if (driftPhase > 0.7f) { driftPhase = 0.0f; driftTarget = rng.nextFloat() * 2.0f - 1.0f; }
        driftValue += (driftTarget - driftValue) * (1.0f / (0.6f * (float) sr));
        const double driftRate = std::pow (2.0, (double) (driftValue * s.drift * 0.6f) / 12.0);

        float dL = 0.0f, dR = 0.0f;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) (v.pos / v.len));
            dL += w * voiceSample (v, 0);
            dR += w * voiceSample (v, 1);
            v.pos += driftRate;
            if (v.pos >= v.len) v.active = false;
        }

        // haze: soft top, then a cloud of reverb
        hazeLp[0] += (dL - hazeLp[0]) * hazeA; hazeLp[1] += (dR - hazeLp[1]) * hazeA;
        float hl = hazeLp[0], hr = hazeLp[1];
        if (hazeAmt > 0.01f)
        {
            float rl = 0, rr = 0;
            for (int k = 0; k < 4; ++k) { rl += combs[0][k].run (hl * 0.25f, 0.84f, 0.3f); rr += combs[1][k].run (hr * 0.25f, 0.84f, 0.3f); }
            for (int k = 0; k < 2; ++k) { rl = aps[0][k].run (rl); rr = aps[1][k].run (rr); }
            hl += rl * hazeAmt * 1.2f; hr += rr * hazeAmt * 1.2f;
        }

        const float dk = dreamSm.getNextValue();
        const float wet = juce::jmax (dk, sleepAmt);
        L[i] = inL * (1.0f - dk) + hl * wet;
        if (R) R[i] = inR * (1.0f - dk) + hr * wet;
    }
    uiWrite = writePos / grainLen;
    uiSleep = sleepAmt;
    uiInLevel = inPeak;
}
}
