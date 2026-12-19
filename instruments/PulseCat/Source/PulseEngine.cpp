#include "PulseEngine.h"

namespace pulse
{
juce::StringArray voiceNames() { return { "Kick", "Bass", "Snare", "Metal" }; }
juce::StringArray rateNames()  { return { "off", "1/4", "1/8", "1/16", "1/8T", "3/16", "5/16" }; }

namespace
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    const double rateBeats[7] { 0.0, 1.0, 0.5, 0.25, 1.0 / 3.0, 0.75, 1.25 };
    // per voice: the pitch range (Hz) and the decay range (seconds) the knobs sweep
    const float pitchLo[numVoices] { 35, 45, 120, 180 }, pitchHi[numVoices] { 95, 220, 420, 900 };
    const float decayLo[numVoices] { 0.08f, 0.08f, 0.04f, 0.02f }, decayHi[numVoices] { 1.6f, 1.4f, 0.7f, 1.2f };
    const float pans[numVoices] { 0.0f, -0.12f, 0.18f, 0.35f };
    const float metalRatios[6] { 1.0f, 1.342f, 1.2348f, 1.6787f, 1.9581f, 2.4f };   // a clang of square waves, like old drum machines
}

void Engine::prepare (double sampleRate)
{
    sr = sampleRate; dt = (float) (1.0 / sampleRate);
    reset();
}

void Engine::reset()
{
    for (auto& v : voices) v = V();
    for (auto& p : pending) p.voice = -1;
    nextTick.fill (-1.0);
    dl.fill (0.0f); dr.fill (0.0f); dpos = 0; fbLp = fbLpR = 0;
}

void Engine::hit (int voice, float vel)
{
    for (auto& p : pending) if (p.voice < 0) { p.voice = juce::jlimit (0, numVoices - 1, voice); p.at = now; p.vel = vel; p.depth = 0; return; }
}

void Engine::start (int vi, float vel, const Settings& s, int depth)
{
    auto& v = voices[(size_t) vi];
    if (v.refractory > 0) return;                               // a voice cannot fire again within a few ms - no runaway loops
    const auto& vs = s.v[(size_t) vi];
    v.vel = vel * (1.0f - 0.25f * s.life * rnd01());
    v.env = 1.0f; v.pitchEnv = 1.0f; v.refractory = 0.03f;
    const float decay = (decayLo[vi] + (decayHi[vi] - decayLo[vi]) * vs.decay * vs.decay) * (1.0f + 0.35f * s.life * rnd());
    v.envDecay = std::exp (-6.9f * dt / juce::jmax (0.01f, decay));
    if (vi == Kick) v.ph = 0;
    // the organism: this hit may fire other voices a sixteenth later (and that may fire more - up to 4 steps deep)
    if (depth < 4)
        for (int j = 0; j < numVoices; ++j)
            if (s.trig[vi][j] > 0.001f && rnd01() < s.trig[vi][j])
                for (auto& p : pending)
                    if (p.voice < 0)
                    {
                        p.voice = j; p.depth = depth + 1; p.vel = vel * 0.85f;
                        p.at = now + 0.25 + 0.03 * s.life * rnd();
                        fired[(size_t) (vi * numVoices + j)] = fired[(size_t) (vi * numVoices + j)].load() + 1;
                        break;
                    }
}

void Engine::process (juce::AudioBuffer<float>& buffer, int start0, int n, const Settings& s, double ppqStart, double ppqPerSample, bool clocked)
{
    float* L = buffer.getWritePointer (0) + start0;
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) + start0 : nullptr;
    const double beatSamples = 60.0 / s.bpm * sr;
    const int dTime = juce::jlimit (100, (int) dl.size() - 2, (int) (0.75 * beatSamples));   // a dotted-eighth echo
    const float driveG = 1.0f + 5.0f * s.drive, outG = juce::Decibels::decibelsToGain (s.outDb);
    if (clocked && std::abs (now - ppqStart) > 0.5) { now = ppqStart; nextTick.fill (-1.0); }   // the song jumped: start counting again

    for (int i = 0; i < n; ++i)
    {
        now = clocked ? ppqStart + ppqPerSample * i : now + ppqPerSample;
        // ---- clocks: every voice its own, with a chance to fire on each tick ----
        if (clocked)
            for (int v = 0; v < numVoices; ++v)
            {
                const auto& vs = s.v[(size_t) v];
                const double r = rateBeats[juce::jlimit (0, 6, vs.rate)];
                if (r <= 0) continue;
                // a new tick of this voice's clock (the clock counts in its own step size from the song's start)
                const double idx = std::floor (now / r + 1e-9);
                if (idx != nextTick[(size_t) v])
                {
                    const bool first = nextTick[(size_t) v] < -0.5;
                    nextTick[(size_t) v] = idx;
                    if ((! first || now - idx * r < ppqPerSample * 2.0) && rnd01() < vs.chance)
                        for (auto& p : pending)
                            if (p.voice < 0) { p.voice = v; p.depth = 0; p.vel = 0.75f + 0.25f * rnd01(); p.at = now + 0.015 * s.life * rnd01(); break; }
                }
            }
        for (auto& p : pending) if (p.voice >= 0 && now >= p.at) { const int v = p.voice; p.voice = -1; start (v, p.vel, s, p.depth); }

        // ---- the voices; each one's pitch is pulled by the others' envelopes (MOD matrix) ----
        float l = 0, r = 0;
        float envs[numVoices];
        for (int v = 0; v < numVoices; ++v) envs[v] = voices[(size_t) v].env;
        for (int vi = 0; vi < numVoices; ++vi)
        {
            auto& v = voices[(size_t) vi];
            const auto& vs = s.v[(size_t) vi];
            if (v.refractory > 0) v.refractory -= dt;
            if (v.env < 1e-4f) { v.env = 0; continue; }
            float modSum = 0;
            for (int j = 0; j < numVoices; ++j) modSum += s.mod[j][vi] * envs[j];
            if ((v.driftT -= dt) <= 0) { v.driftT = 0.5f + rnd01(); }
            v.drift += (rnd() * s.life * 0.4f - v.drift) * 0.0002f;
            const float base = pitchLo[vi] + (pitchHi[vi] - pitchLo[vi]) * vs.pitch;
            const float hz = base * std::pow (2.0f, modSum * 1.5f + v.drift / 12.0f);
            float x = 0;
            switch (vi)
            {
                case Kick:
                {
                    v.pitchEnv *= std::exp (-dt / 0.035f);
                    v.ph += hz * (1.0f + 3.5f * v.pitchEnv) * dt; if (v.ph > 1) v.ph -= 1;
                    x = std::tanh (std::sin (twoPi * v.ph) * (1.0f + 4.0f * vs.tone));
                    break;
                }
                case Bass:
                {
                    v.ph += hz * dt; if (v.ph > 1) v.ph -= 1;
                    v.ph2 += hz * 2.01f * dt; if (v.ph2 > 1) v.ph2 -= 1;
                    x = std::sin (twoPi * v.ph + vs.tone * 3.0f * v.env * std::sin (twoPi * v.ph2));   // FM that closes as it fades
                    break;
                }
                case Snare:
                {
                    v.pitchEnv *= std::exp (-dt / 0.02f);
                    v.ph += hz * (1.0f + 0.6f * v.pitchEnv) * dt; if (v.ph > 1) v.ph -= 1;
                    const float noise = rnd();
                    const float fc = 1200.0f + 5000.0f * vs.tone, g = std::tan (juce::MathConstants<float>::pi * fc * dt);
                    const float hpv = noise - v.bp2 - 1.2f * v.bp1, bp = g * hpv + v.bp1; v.bp1 = g * hpv + bp; const float lp = g * bp + v.bp2; v.bp2 = g * bp + lp;
                    x = std::sin (twoPi * v.ph) * 0.55f * (0.3f + v.pitchEnv) + bp * 1.4f;
                    break;
                }
                default:
                {
                    float sq = 0;
                    for (int k = 0; k < 6; ++k)
                    {
                        auto& ph = v.mph[(size_t) k];
                        ph += hz * metalRatios[k] * dt; if (ph > 1) ph -= 1;
                        sq += ph < 0.5f ? 1.0f : -1.0f;
                    }
                    const float hpOut = sq - v.hp; v.hp += (0.05f + 0.3f * (1.0f - vs.tone)) * hpOut;   // brighter TONE = thinner, hissier
                    x = hpOut * 0.18f;
                    break;
                }
            }
            v.env *= v.envDecay;
            x *= v.env * v.vel * vs.level;
            l += x * (1.0f - pans[vi]); r += x * (1.0f + pans[vi]);
        }
        l = std::tanh (l * driveG) / std::sqrt (driveG);
        r = std::tanh (r * driveG) / std::sqrt (driveG);

        // ---- SPACE: a dotted-eighth echo with dirt and darkness in its feedback ----
        const int rd = (dpos - dTime + (int) dl.size()) % (int) dl.size();
        const float el = dl[(size_t) rd], er = dr[(size_t) rd];
        fbLp += 0.25f * (er - fbLp); fbLpR += 0.25f * (el - fbLpR);
        dl[(size_t) dpos] = std::tanh (l + fbLp * s.feedback * 1.1f);     // ping-pong: left echoes come from the right
        dr[(size_t) dpos] = std::tanh (r + fbLpR * s.feedback * 1.1f);
        dpos = (dpos + 1) % (int) dl.size();
        l += el * s.space; r += er * s.space;

        L[i] += l * outG;
        if (R != nullptr) R[i] += r * outG; else L[i] += r * outG;
    }
    for (int v = 0; v < numVoices; ++v) glow[(size_t) v] = voices[(size_t) v].env * voices[(size_t) v].vel;
}
}
