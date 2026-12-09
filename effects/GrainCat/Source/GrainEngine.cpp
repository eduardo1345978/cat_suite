#include "GrainEngine.h"
#include <algorithm>

namespace grain
{
void Engine::prepare (double sampleRate, int blockSize)
{
    sr = sampleRate > 0 ? sampleRate : 48000.0;
    memLen = (int) (sr * memorySeconds);
    memL.assign ((size_t) memLen, 0.0f);
    memR.assign ((size_t) memLen, 0.0f);
    toneFilter.prepare ({ sr, (juce::uint32) juce::jmax (16, blockSize), 2 });
    toneFilter.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    wetL.assign ((size_t) juce::jmax (16, blockSize) * 2, 0.0f);
    wetR.assign (wetL.size(), 0.0f);
    reverb.prepare ({ sr, (juce::uint32) juce::jmax (16, blockSize) * 2, 2 });
    held.reserve (32);
    reset();
}

void Engine::reset()
{
    writePos = 0; filled = 0;
    std::fill (memL.begin(), memL.end(), 0.0f);
    std::fill (memR.begin(), memR.end(), 0.0f);
    for (auto& g : grains) g.on = false;
    untilNext = 0.0;
    fbL = fbR = 0.0f;
    toneFilter.reset();
    reverb.reset();
    held.clear(); gate = 0.0f; lastSlot = -1;
    for (auto& o : overview) o.store (0.0f);
    for (auto& p : grainPos) p.store (-1.0f);
}

/** A smooth read between samples (4-point Hermite), so pitched grains stay clean. */
float Engine::read (const std::vector<float>& buf, double pos) const
{
    while (pos < 0) pos += memLen;
    const int i = (int) pos;
    const float f = (float) (pos - i);
    auto at = [&] (int k) { k %= memLen; if (k < 0) k += memLen; return buf[(size_t) k]; };
    const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}

/** The grain's fade in / out: a Hann curve (soft) ... a flat top with short fades (punchy). */
float Engine::windowAt (float x) const
{
    const float edge = 0.5f - 0.42f * settings.window;          // how much of the grain is fade
    if (x < edge)        return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * x / edge);
    if (x > 1.0f - edge) return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (1.0f - x) / edge);
    return 1.0f;
}

void Engine::noteOn (int note, float velocity)
{
    noteOff (note);
    if (held.size() < 32) held.push_back ({ note, juce::jlimit (0.05f, 1.0f, velocity) });
}

void Engine::noteOff (int note)
{
    held.erase (std::remove_if (held.begin(), held.end(), [note] (const Held& h) { return h.note == note; }), held.end());
}

/** Snap a pitch to the chosen scale (semitones from the root). */
float Engine::quantise (float semis) const
{
    static const std::vector<int> scales[] { { 0,2,4,5,7,9,11 }, { 0,2,3,5,7,8,10 }, { 0,2,4,7,9 }, { 0,2,3,5,7,9,10 }, { 0,1,5,7,8 }, { 0,2,4,6,8,10 } };
    const auto& sc = scales[juce::jlimit (0, 5, settings.scale)];
    const float oct = std::floor (semis / 12.0f);
    const float in = semis - oct * 12.0f;
    float best = 0.0f, bestD = 99.0f;
    for (int d : sc) for (int o = 0; o <= 1; ++o) { const float v = (float) d + 12.0f * (float) o; if (std::abs (v - in) < bestD) { bestD = std::abs (v - in); best = v; } }
    return oct * 12.0f + best;
}

void Engine::spawn()
{
    Grain* g = nullptr;
    for (auto& x : grains) if (! x.on) { g = &x; break; }
    if (g == nullptr) return;                                   // all busy: skip this one

    const auto& s = settings;
    g->length = juce::jmax (16, (int) (s.size * sr));
    // the pitch: PITCH plus a random SPREAD, free or locked to octaves (and fifths)
    float semis = s.pitch;
    if (s.pitchSpread > 0.0f)
    {
        const float r = (rnd.nextFloat() * 2.0f - 1.0f) * s.pitchSpread;
        if (s.pitchMode == 0 || s.pitchMode == 3) semis += r;
        else
        {
            static const float octs[] { -24, -12, 0, 12, 24 }, fifths[] { -24, -17, -12, -5, 0, 7, 12, 19, 24 };
            const float* set = s.pitchMode == 1 ? octs : fifths;
            const int n = s.pitchMode == 1 ? 5 : 9;
            float best = 0.0f, bestD = 1.0e9f;
            for (int k = 0; k < n; ++k) if (std::abs (set[k]) <= s.pitchSpread + 0.5f && std::abs (set[k] - r) < bestD) { bestD = std::abs (set[k] - r); best = set[k]; }
            semis += best;
        }
    }
    if (s.pitchMode == 3) semis = quantise (semis);
    // KEYS: every grain takes one of the held notes (C4 = the original pitch)
    float vel = 1.0f;
    if (s.keys && ! held.empty())
    {
        const auto& h = held[(size_t) rnd.nextInt ((int) held.size())];
        semis += (float) (h.note - 60);
        vel = 0.35f + 0.65f * h.vel;
    }
    semis = juce::jlimit (-36.0f, 24.0f, semis);
    double rate = std::pow (2.0, semis / 12.0);
    if (rnd.nextFloat() < s.reverse) rate = -rate;
    g->rate = rate;
    g->semis = semis;

    // where it reads: POSITION seconds back, scattered by SPRAY; far enough back that a fast grain never overtakes the writing head
    const double need = (double) g->length * juce::jmax (0.0, rate) + 64.0;
    double back = (double) s.position * sr + (rnd.nextDouble() * 2.0 - 1.0) * s.spray * sr * 0.5;
    const double far = juce::jmax (need, (double) memLen - (double) g->length * std::abs (rate) - 64.0);
    back = juce::jlimit (need, far, back + (rate < 0 ? (double) g->length * -rate : 0.0));
    g->pos = (double) writePos - back;
    if (g->pos < 0) g->pos += memLen;
    g->age = 0;

    const float pan = 0.5f + (rnd.nextFloat() - 0.5f) * s.width;
    g->gl = vel * std::cos (pan * juce::MathConstants<float>::halfPi);
    g->gr = vel * std::sin (pan * juce::MathConstants<float>::halfPi);
    g->on = true;
}

void Engine::loadSample (const juce::AudioBuffer<float>& audio, double audioRate)
{
    if (audio.getNumSamples() < 16 || audioRate <= 0.0 || memLen < 16) return;
    auto p = std::make_unique<Pending>();
    p->l.resize ((size_t) memLen); p->r.resize ((size_t) memLen);
    // resample to our rate (linear is fine for grains) and repeat the sample until the 8 s are full
    const double step = audioRate / sr;
    const int srcLen = audio.getNumSamples();
    const int outLen = juce::jmin (memLen, (int) ((double) srcLen / step));
    const float* sl = audio.getReadPointer (0);
    const float* sr2 = audio.getReadPointer (audio.getNumChannels() > 1 ? 1 : 0);
    float peak = 0.0f;
    for (int i = 0; i < memLen; ++i)
    {
        const double x = (double) (i % juce::jmax (1, outLen)) * step;
        const int a = juce::jmin (srcLen - 1, (int) x), b = juce::jmin (srcLen - 1, a + 1);
        const float f = (float) (x - a);
        p->l[(size_t) i] = sl[a] + (sl[b] - sl[a]) * f;
        p->r[(size_t) i] = sr2[a] + (sr2[b] - sr2[a]) * f;
        peak = juce::jmax (peak, std::abs (p->l[(size_t) i]), std::abs (p->r[(size_t) i]));
    }
    // a quiet sample is brought up to a normal level, a loud one is left alone
    if (peak > 1.0e-4f && peak < 0.5f)
        for (int i = 0; i < memLen; ++i) { p->l[(size_t) i] *= 0.5f / peak; p->r[(size_t) i] *= 0.5f / peak; }
    const juce::SpinLock::ScopedLockType sl3 (pendingLock);
    pending = std::move (p);
}

/** On the audio thread: a newly loaded sample goes into the memory (its end at "now"), or a cleared one goes away. */
void Engine::takePending()
{
    if (clearPending.exchange (false)) sampleHeld.store (false);
    std::unique_ptr<Pending> p;
    {
        const juce::SpinLock::ScopedTryLockType tl (pendingLock);
        if (! tl.isLocked() || pending == nullptr) return;
        p = std::move (pending);
    }
    if ((int) p->l.size() != memLen) return;
    std::copy (p->l.begin(), p->l.end(), memL.begin());
    std::copy (p->r.begin(), p->r.end(), memR.begin());
    writePos = 0; filled = memLen;
    for (int k = 0; k < overviewSize; ++k)
    {
        float pk = 0.0f;
        for (int i = k * memLen / overviewSize; i < (k + 1) * memLen / overviewSize; ++i) pk = juce::jmax (pk, std::abs (memL[(size_t) i]) + std::abs (memR[(size_t) i]));
        overview[(size_t) k].store (pk * 0.5f);
    }
    overviewHead = 0; overviewNewest.store (0); overviewCounter = 0; overviewPeak = 0.0f;
    sampleHeld.store (true);
    // (the old grains would jump - they end quickly anyway)
}

void Engine::process (juce::AudioBuffer<float>& buffer)
{
    takePending();
    const bool holding = sampleHeld.load();
    const int n = buffer.getNumSamples();
    float* l = buffer.getWritePointer (0);
    float* r = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : l;
    const auto& s = settings;

    // the louder the cloud (many long grains at once), the more each grain is turned down
    const float overlap = juce::jmax (1.0f, s.density * s.size);
    const float grainGain = 1.0f / std::sqrt (overlap);
    toneFilter.setCutoffFrequency (200.0f * std::pow (90.0f, s.tone));     // 200 Hz .. 18 kHz
    const float mix = s.mix, g = juce::Decibels::decibelsToGain (s.level);
    const float fb = s.feedback * 0.85f;

    if ((int) wetL.size() < n) { wetL.resize ((size_t) n); wetR.resize ((size_t) n); }   // (only if the host breaks its promise)
    // KEYS: a gate that opens while a key is held and fades over RELEASE
    const bool gateOpen = ! s.keys || ! held.empty();
    const float gAtt = 1.0f - std::exp (-1.0f / (0.01f * (float) sr));
    const float gRel = 1.0f - std::exp (-1.0f / (juce::jmax (0.02f, s.release) * 0.25f * (float) sr));
    // SYNC: follow the host's beat when it plays, otherwise run on our own clock
    if (s.sync && s.ppq >= 0.0) syncPpq = s.ppq;
    const double ppqStep = s.bpm / (60.0 * sr);
    const double div = juce::jmax (0.0625, (double) s.division);
    const int perTick = juce::jlimit (1, 8, (int) std::round (s.density * div * 60.0 / juce::jmax (20.0, s.bpm)));

    int active = 0;
    for (int i = 0; i < n; ++i)
    {
        const float inL = l[i], inR = r[i];
        gate += ((gateOpen ? 1.0f : 0.0f) - gate) * (gateOpen ? gAtt : gRel);

        if (s.sync)
        {
            // a grain (or a little chord of them) exactly on every step of the grid
            const long long slot = (long long) std::floor (syncPpq / div);
            if (slot != lastSlot) { lastSlot = slot; if (gateOpen) for (int k = 0; k < perTick; ++k) spawn(); }
            syncPpq += ppqStep;
        }
        else
        {
            // the next grain? (random gaps around 1 / DENSITY, so it never sounds like a machine gun)
            untilNext -= 1.0;
            if (untilNext <= 0.0)
            {
                if (gateOpen) spawn();
                const double mean = sr / juce::jmax (0.5f, s.density);
                untilNext += mean * (0.35 + 1.3 * rnd.nextDouble());
            }
        }

        float wl = 0.0f, wr = 0.0f;
        for (auto& gr : grains)
        {
            if (! gr.on) continue;
            const float w = windowAt ((float) gr.age / (float) gr.length);
            wl += read (memL, gr.pos) * w * gr.gl;
            wr += read (memR, gr.pos) * w * gr.gr;
            gr.pos += gr.rate * bend;
            if (gr.pos >= memLen) gr.pos -= memLen;
            if (gr.pos < 0) gr.pos += memLen;
            if (++gr.age >= gr.length) gr.on = false;
        }
        wl *= grainGain * 1.4f * gate; wr *= grainGain * 1.4f * gate;
        wl = toneFilter.processSample (0, wl);
        wr = toneFilter.processSample (1, wr);

        // record the input (plus FEEDBACK of the grains) unless FROZEN
        if (! holding && (! s.freeze || filled < (int) (2.0 * sr)))
        {
            fbL = std::tanh (wl * fb); fbR = std::tanh (wr * fb);
            memL[(size_t) writePos] = inL + fbL;
            memR[(size_t) writePos] = inR + fbR;
            if (++writePos >= memLen) writePos = 0;
            if (filled < memLen) ++filled;
            // the overview for the screen: one peak per slice of the memory
            overviewPeak = juce::jmax (overviewPeak, std::abs (inL) + std::abs (inR));
            if (++overviewCounter >= memLen / overviewSize)
            {
                overview[(size_t) overviewHead].store (overviewPeak * 0.5f);
                overviewHead = (overviewHead + 1) % overviewSize;
                overviewNewest.store (overviewHead);
                overviewPeak = 0.0f; overviewCounter = 0;
            }
        }

        wetL[(size_t) i] = wl; wetR[(size_t) i] = wr;
    }

    // SPACE: a reverb only on the grains, so the dry track stays clear
    if (s.space > 0.001f)
    {
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = 0.5f + 0.49f * s.spaceSize; rp.damping = 0.45f; rp.width = 1.0f;
        rp.wetLevel = 0.4f * s.space; rp.dryLevel = 1.0f - 0.45f * s.space; rp.freezeMode = 0.0f;
        reverb.setParameters (rp);
        float* ch[] { wetL.data(), wetR.data() };
        juce::dsp::AudioBlock<float> blk (ch, 2, (size_t) n);
        reverb.process (juce::dsp::ProcessContextReplacing<float> (blk));
    }
    gateLevel.store (gate);

    for (int i = 0; i < n; ++i)
    {
        float ol = (l[i] * (1.0f - mix) + wetL[(size_t) i] * mix) * g;
        float orr = (r[i] * (1.0f - mix) + wetR[(size_t) i] * mix) * g;
        if (! std::isfinite (ol)) ol = 0.0f;
        if (! std::isfinite (orr)) orr = 0.0f;
        // a soft ceiling: anything above 0.7 bends smoothly towards 1.0, so piles of grains never clip
        auto soft = [] (float x) { const float a = std::abs (x); return a <= 0.7f ? x : std::copysign (0.7f + 0.3f * std::tanh ((a - 0.7f) / 0.3f), x); };
        ol = soft (ol); orr = soft (orr);
        l[i] = ol;
        if (r != l) r[i] = orr;
    }

    // for the screen: where the grains are reading (0 = 8 s ago .. 1 = now)
    int k = 0;
    for (auto& gr : grains)
    {
        if (! gr.on) continue;
        ++active;
        if (k < (int) grainPos.size())
        {
            double back = writePos - gr.pos; if (back < 0) back += memLen;
            grainPos[(size_t) k].store (1.0f - (float) (back / memLen));
            grainAmp[(size_t) k].store (windowAt ((float) gr.age / (float) gr.length) * gate);
            grainPitch[(size_t) k].store (gr.semis);
            grainRate[(size_t) k].store ((float) gr.rate);
            ++k;
        }
    }
    for (; k < (int) grainPos.size(); ++k) grainPos[(size_t) k].store (-1.0f);
    activeGrains.store (active);
}
} // namespace grain
