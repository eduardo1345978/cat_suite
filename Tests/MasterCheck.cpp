// Master-Cat's check: the filters, the loudness meter (BS.1770), the chain (transparent when off, the crossovers add up
// flat, the limiter never goes over the ceiling), the assistant (hits the loudness target, sensible EQ for dark / bright
// mixes, mono bass for wide bass), LISTEN through the plug-in, COMPARE at the same loudness, presets, the state.
#include "PluginProcessor.h"
#include <cstdio>
#include <thread>

using namespace juce;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}

static constexpr double sr = 48000.0;
static constexpr int block = 512;

static std::vector<float> sine (int n, double f, float amp)
{
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i) v[(size_t) i] = amp * (float) std::sin (2.0 * MathConstants<double>::pi * f * i / sr);
    return v;
}

/** a rough "mix": pink-ish noise (filtered) + a kick every beat + a bass line; colour: <0 dark, >0 bright; wideBass: bass different in L / R */
static void mix (std::vector<float>& L, std::vector<float>& R, int n, float level, float colour = 0.0f, bool wideBass = false, int seed = 1)
{
    Random r (seed);
    L.assign ((size_t) n, 0.0f); R.assign ((size_t) n, 0.0f);
    master::Biquad tl, tr, sl, sr2;
    tl.setHighShelf (sr, 2000.0, 0.7, colour * 12.0); tr.setHighShelf (sr, 2000.0, 0.7, colour * 12.0);
    double b0 = 0, b1 = 0, b2 = 0;
    for (int i = 0; i < n; ++i)
    {
        // pink-ish noise: white through a few slow filters
        const float w = r.nextFloat() * 2.0f - 1.0f;
        b0 = 0.997 * b0 + 0.029591 * w; b1 = 0.985 * b1 + 0.032534 * w; b2 = 0.950 * b2 + 0.048056 * w;
        const float pink = (float) (b0 + b1 + b2 + 0.0555 * w) * 1.5f;
        const float wr = r.nextFloat() * 2.0f - 1.0f;
        const int ph = i % 24000;
        const float kick = (float) std::sin (2.0 * MathConstants<double>::pi * (55.0 + 80.0 * std::exp (-ph / 800.0)) * ph / sr) * std::exp (-(float) ph / 6000.0f) * 0.9f;
        const float bass = (float) std::sin (2.0 * MathConstants<double>::pi * 49.0 * i / sr) * 0.3f;
        const float bassR = wideBass ? (float) std::sin (2.0 * MathConstants<double>::pi * 49.0 * i / sr + 2.2) * 0.3f : bass;
        L[(size_t) i] = level * (tl.process (pink * 0.5f + wr * 0.05f) + kick + bass);
        R[(size_t) i] = level * (tr.process (pink * 0.5f - wr * 0.05f) + kick + bassR);
    }
}

static float peak (const std::vector<float>& v) { float m = 0; for (float x : v) m = jmax (m, std::abs (x)); return m; }

int main()
{
    ScopedJuceInitialiser_GUI gui;

    // MASTER_REPEAT=n: the host test's "Loud & Proud" scenario n times, each with a fresh processor - catches values that are sometimes uninitialised
    if (auto rep = SystemStats::getEnvironmentVariable ("MASTER_REPEAT", {}); rep.isNotEmpty())
    {
        int bad = 0;
        for (int k = 0; k < rep.getIntValue(); ++k)
        {
            // dirty the heap first: blocks of every size filled with huge numbers, then freed - like after other plug-ins ran
            {
                std::vector<std::unique_ptr<float[]>> junk;
                for (int sz = 16; sz < (1 << 20); sz = sz * 3 / 2 + 7) { junk.emplace_back (new float[(size_t) sz]); std::fill (junk.back().get(), junk.back().get() + sz, 3.0e30f); }
            }
            auto fx = std::make_unique<MasterCatProcessor>();
            fx->setPlayConfigDetails (2, 2, 48000.0, 512);
            fx->setCurrentProgram (8);
            // MASTER_OFF=onEq,onDyn,... : those modules off (to find which one passes garbage)
            for (auto& id : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("MASTER_OFF", ""), ",", ""))
                if (auto* prm = fx->apvts.getParameter (id)) prm->setValueNotifyingHost (0.0f);
            fx->prepareToPlay (48000.0, 512);
            AudioBuffer<float> audio (2, 512); Random r (2); float outPk = 0; int firstBad = -1;
            for (int b = 0; b < 400; ++b)
            {
                for (int i = 0; i < 512; ++i) { const float x = (r.nextFloat() - 0.5f) * 0.2f; audio.setSample (0, i, x); audio.setSample (1, i, x * 0.9f); }
                MidiBuffer midi; fx->processBlock (audio, midi);
                const float m = jmax (audio.getMagnitude (0, 0, 512), audio.getMagnitude (1, 0, 512));   // (channel, start, count) - the 2-number form means (start, count)!
                if ((m > 0.95f || ! std::isfinite (m)) && firstBad < 0)
                {
                    firstBad = b;
                    int cnt = 0, first = -1, ch = -1;
                    for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) if (std::abs (audio.getSample (c, i)) > 0.95f) { ++cnt; if (first < 0) { first = i; ch = c; } }
                    float man = 0; for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) man = jmax (man, std::abs (audio.getSample (c, i)));
                    std::printf ("   getMagnitude %g / ch0 %g / ch1 %g / by hand %g / buffer %d x %d\n", m, audio.getMagnitude (0, 0, 512), audio.getMagnitude (1, 0, 512), man, audio.getNumChannels(), audio.getNumSamples());
                    std::printf ("   %d bad samples, first at ch %d index %d; compare=%g role=%g latency=%d\n", cnt, ch, first,
                                 fx->apvts.getRawParameterValue ("compare")->load(), fx->apvts.getRawParameterValue ("role")->load(), fx->getLatencySamples());
                }
                if (b > 20) outPk = jmax (outPk, m);
            }
            if (firstBad >= 0) { ++bad; std::printf ("run %d: BAD from block %d (peak %g)\n", k, firstBad, outPk); }
        }
        std::printf ("%d of %d runs bad\n", bad, rep.getIntValue());
        return bad;
    }

    {   // filters
        master::Biquad b; b.setPeak (sr, 1000.0, 0.8, 6.0);
        check (std::abs (20.0 * std::log10 (b.magnitude (sr, 1000.0)) - 6.0) < 0.05 && std::abs (20.0 * std::log10 (b.magnitude (sr, 50.0))) < 0.2, "EQ bell: +6 dB at its frequency, ~0 far away");
        b.setHighShelf (sr, 8000.0, 0.7071, -3.0);
        check (std::abs (20.0 * std::log10 (b.magnitude (sr, 18000.0)) + 3.0) < 0.3, "EQ shelf: -3 dB above it");
    }
    {   // the loudness meter: a 1 kHz sine at -20 dBFS in both channels is -20 LUFS (BS.1770)
        auto s = sine ((int) sr * 6, 997.0, 0.1f);
        const float l = master::measureLufs (s, s, sr);
        check (std::abs (l + 20.0f) < 0.15f, "LUFS meter: a -20 dBFS sine = " + String (l, 2) + " LUFS (should be -20.0)");
        auto q = sine ((int) sr * 6, 997.0, 0.01f);
        check (std::abs (master::measureLufs (q, q, sr) + 40.0f) < 0.15f, "LUFS meter: 20 dB quieter = 20 LU less");
        std::vector<float> gated (s); for (size_t i = gated.size() / 2; i < gated.size(); ++i) gated[i] = 0.0f;
        check (std::abs (master::measureLufs (gated, gated, sr) + 20.0f) < 0.3f, "LUFS meter: the silent half is gated out (still -20)");
    }

    std::vector<float> L, R;
    mix (L, R, (int) sr * 8, 0.12f);
    {   // the chain with everything off and 0 dB: the sound, only 1.5 ms late
        master::Chain c; c.prepare (sr, block);
        master::ChainSettings s; s.on.fill (false); s.limOn = false; s.gainDb = 0.0f;
        auto l = L, r = R;
        for (int i = 0; i + block <= (int) l.size(); i += block) c.process (l.data() + i, r.data() + i, block, s);
        const int lat = c.latency();
        float d = 0.0f;
        for (int i = 1000; i < (int) l.size() - block; ++i) d = jmax (d, std::abs (l[(size_t) i] - L[(size_t) (i - lat)]));
        check (d < 1e-5f && lat > 0, "all off: the chain is transparent (latency " + String (lat) + " samples)");
    }
    {   // the 3-band split adds up flat (no compression at a quiet level)
        bool flat = true; String worst;
        for (double f : { 60.0, 150.0, 600.0, 3000.0, 9000.0 })
        {
            auto l = sine ((int) sr, f, 0.01f), r = l;
            master::Chain c; c.prepare (sr, block);
            master::ChainSettings s; s.on.fill (false); s.on[master::Dyn] = true; s.limOn = false; s.gainDb = 0.0f; s.thLow = s.thMid = s.thHigh = 0.0f;
            for (int i = 0; i + block <= (int) l.size(); i += block) c.process (l.data() + i, r.data() + i, block, s);
            float pk = 0; for (int i = (int) sr / 2; i < (int) sr - block; ++i) pk = jmax (pk, std::abs (l[(size_t) i]));
            const float db = 20.0f * std::log10 (pk / 0.01f);
            if (std::abs (db) > 0.3f) { flat = false; worst << f << " Hz " << String (db, 2) << " dB "; }
        }
        check (flat, "the 3 bands add back up flat (" + (worst.isEmpty() ? String ("within 0.3 dB") : worst) + ")");
    }
    {   // the limiter: +20 dB into a -1 dB ceiling - never over, also between the samples
        master::Chain c; c.prepare (sr, block);
        master::ChainSettings s; s.gainDb = 20.0f; s.ceilingDb = -1.0f;
        auto l = L, r = R;
        for (int i = 0; i + block <= (int) l.size(); i += block) c.process (l.data() + i, r.data() + i, block, s);
        float tp = 0.0f;
        for (size_t i = 3; i < l.size(); ++i) tp = jmax (tp, master::interPeak (l[i - 3], l[i - 2], l[i - 1], l[i]), master::interPeak (r[i - 3], r[i - 2], r[i - 1], r[i]));
        const float tpDb = 20.0f * std::log10 (tp), spDb = 20.0f * std::log10 (jmax (peak (l), peak (r)));
        check (spDb <= -0.99f && tpDb <= -0.85f, "limiter: +20 dB in, peaks " + String (spDb, 2) + " dB, true peak " + String (tpDb, 2) + " dB (ceiling -1)");
        check (master::measureLufs (l, r, sr) > master::measureLufs (L, R, sr) + 10.0f, "limiter: and it is much louder");
    }
    {   // AMOUNT 0: the EQ does nothing
        master::ChainSettings s; s.bands[1].gain = 5; s.bands[5].gain = -5; s.amount = 0.0f;
        double m = 1.0;
        for (int k = 1; k < 6; ++k) { master::Biquad f; master::Chain::bandFilter (sr, s.bands[(size_t) k], s.amount, f); m *= f.magnitude (sr, 15000.0); }
        check (std::abs (20.0 * std::log10 (m)) < 0.05, "AMOUNT 0 %: the EQ is flat");
    }

    // --- the assistant
    for (int t = 0; t < 3; ++t)
    {
        const float target = master::targetLufs (t);
        const auto sug = master::analyse (L, R, sr, 0, target);
        // run the suggestion on the mix and measure
        master::Chain c; c.prepare (sr, block);
        auto l = L, r = R;
        for (int i = 0; i + block <= (int) l.size(); i += block) c.process (l.data() + i, r.data() + i, block, sug.s);
        const float got = master::measureLufs (l, r, sr);
        check (std::abs (got - target) < 0.6f && peak (l) <= 0.892f, "assistant hits " + master::targetNames()[t] + ": " + String (got, 1) + " LUFS (mix was " + String (sug.inLufs, 1) + ")");
        bool small = true;
        for (int k = 1; k <= 5; ++k) small = small && std::abs (sug.s.bands[(size_t) k].gain) <= 3.0f;
        if (t == 0) check (small && sug.notes.size() >= 4, "assistant: gentle EQ moves (max 3 dB) and " + String (sug.notes.size()) + " notes why");
    }
    {   // a dark mix gets more highs than a bright one
        std::vector<float> dl, dr, bl, br;
        mix (dl, dr, (int) sr * 6, 0.12f, -0.8f);
        mix (bl, br, (int) sr * 6, 0.12f, 0.8f);
        const auto d = master::analyse (dl, dr, sr, 0, -14.0f), b = master::analyse (bl, br, sr, 0, -14.0f);
        const float dh = d.s.bands[5].gain, bh = b.s.bands[5].gain;
        check (dh > bh + 1.0f && dh > 0.0f && bh < 0.0f, "assistant: dark mix -> more highs (" + String (dh, 1) + " dB), bright mix -> less (" + String (bh, 1) + " dB)");
        std::vector<float> wl, wr;
        mix (wl, wr, (int) sr * 6, 0.12f, 0.0f, true);
        const auto w = master::analyse (wl, wr, sr, 0, -14.0f);
        const auto n = master::analyse (L, R, sr, 0, -14.0f);
        check (w.s.ixLow > n.s.ixLow && w.s.wLow == 0.0f && w.notes.joinIntoString (" ").contains ("bass is wide"), "assistant: a wide bass -> mono lows up to " + String (w.s.ixLow, 0) + " Hz");
        const auto e = master::analyse (L, R, sr, 1, -14.0f), a = master::analyse (L, R, sr, 6, -14.0f);
        check (e.s.ratio > a.s.ratio, "assistant: EDM is compressed harder than Ambient");
        std::vector<float> silent ((size_t) sr * 6, 0.0f);
        check (master::analyse (silent, silent, sr, 0, -14.0f).outLufs < -60.0f, "assistant: silence -> it says so, changes nothing");
    }

    // --- the plug-in: LISTEN, then it sets everything; COMPARE; presets; the state
    {
        MasterCatProcessor p;
        p.setPlayConfigDetails (2, 2, sr, block);
        p.prepareToPlay (sr, block);
        std::vector<float> ml, mr;
        mix (ml, mr, (int) sr * 24, 0.08f, -0.3f, false, 7);
        AudioBuffer<float> buf (2, block);
        MidiBuffer midi;
        p.listenButton();
        int pos = 0;
        auto play = [&] (int samples)
        {
            for (int k = 0; k < samples; k += block, pos = (pos + block) % ((int) ml.size() - block))
            {
                for (int i = 0; i < block; ++i) { buf.setSample (0, i, ml[(size_t) (pos + i)]); buf.setSample (1, i, mr[(size_t) (pos + i)]); }
                p.processBlock (buf, midi);
            }
        };
        play ((int) sr * 21);
        for (int i = 0; i < 300 && p.listenState() != MasterCatProcessor::Listen::idle; ++i) { p.poll(); std::this_thread::sleep_for (std::chrono::milliseconds (20)); }
        check (p.listenState() == MasterCatProcessor::Listen::idle && p.hasSuggestion && p.notes.size() >= 4, "LISTEN: 20 s heard, thought, set (" + String (p.notes.size()) + " notes)");
        check (p.snaps[0].isValid() && p.snaps[1].isValid() && p.snaps[2].isValid() && p.currentSnap.load() == 1, "LISTEN: 3 versions in snapshots A, B, C - B is on");
        {
            p.recallSnap (2); const float loudGain = p.settings().gainDb;
            p.recallSnap (0); const float softGain = p.settings().gainDb;
            p.recallSnap (1);
            check (loudGain > softGain + 3.0f, "snapshot C (loud) has much more gain than A (gentle): " + String (loudGain, 1) + " vs " + String (softGain, 1) + " dB");
        }
        play ((int) sr * 12);
        const float out = p.outMeter.integrated();
        check (std::abs (out - (-14.0f)) < 1.0f && p.outMeter.truePeakDb() <= -0.8f, "after LISTEN the plug-in plays at " + String (out, 1) + " LUFS, true peak " + String (p.outMeter.truePeakDb(), 2) + " dB");
        // COMPARE: the original comes out at (about) the same loudness
        p.apvts.getParameter ("compare")->setValueNotifyingHost (1.0f);
        play ((int) sr * 2);
        p.resetMeters(); play ((int) sr * 6);
        const float cmp = p.outMeter.shortTerm();
        p.apvts.getParameter ("compare")->setValueNotifyingHost (0.0f);
        check (std::abs (cmp - out) < 1.5f, "COMPARE: the original at the same loudness (" + String (cmp, 1) + " vs " + String (out, 1) + " LUFS)");
        // MATCH: off target, then MATCH brings it back
        auto* g = p.apvts.getParameter ("gain");
        g->setValueNotifyingHost (g->convertTo0to1 (g->convertFrom0to1 (g->getValue()) - 4.0f));
        p.resetMeters(); play ((int) sr * 6);
        const bool matched = p.matchLoudness();
        play ((int) sr * 6);
        check (matched && std::abs (p.outMeter.integrated() + 14.0f) < 1.0f, "MATCH LOUDNESS: back to " + String (p.outMeter.integrated(), 1) + " LUFS");

        MemoryBlock mb; p.getStateInformation (mb);
        MasterCatProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (q.settings().gainDb - p.settings().gainDb) < 0.01f && q.notes.size() == p.notes.size(), "the state comes back (settings and the notes)");
    }
    {   // M/S EQ: a +6 dB band on the SIDES does nothing to a mono sound, and boosts a stereo one
        master::ChainSettings s; s.on.fill (false); s.on[master::EQ] = true; s.limOn = false; s.gainDb = 0.0f;
        for (auto& b : s.bands) b.on = false;
        s.bands[2] = { true, master::Bell, 1000.0f, 6.0f, 0.8f, 2 };
        auto run1 = [&] (std::vector<float> l, std::vector<float> r)
        {
            master::Chain c; c.prepare (sr, block);
            for (int i = 0; i + block <= (int) l.size(); i += block) c.process (l.data() + i, r.data() + i, block, s);
            float pl = 0, pr = 0; for (int i = (int) sr / 2; i < (int) sr - block; ++i) { pl = jmax (pl, std::abs (l[(size_t) i])); pr = jmax (pr, std::abs (r[(size_t) i])); }
            return std::pair<float, float> { pl, pr };
        };
        const auto mono = run1 (sine ((int) sr, 1000.0, 0.1f), sine ((int) sr, 1000.0, 0.1f));
        auto neg = sine ((int) sr, 1000.0, 0.1f); for (auto& x : neg) x = -x;
        const auto side = run1 (sine ((int) sr, 1000.0, 0.1f), neg);
        check (std::abs (mono.first - 0.1f) < 0.002f && std::abs (20.0f * std::log10 (side.first / 0.1f) - 6.0f) < 0.3f,
               "SIDE EQ: mono untouched, the sides +6 dB (" + String (20.0f * std::log10 (side.first / 0.1f), 2) + " dB)");
    }
    {   // the order matters: saturation before or after a big EQ boost sounds different
        master::ChainSettings a; a.on.fill (false); a.on[master::EQ] = true; a.on[master::Sat] = true; a.sat = 1.0f; a.limOn = false; a.gainDb = 0.0f;
        for (auto& b : a.bands) b.on = false;
        a.bands[3] = { true, master::Bell, 1000.0f, 12.0f, 0.7f, 0 };
        auto b = a; b.order = { master::Sat, master::EQ, master::Dyn, master::Transient, master::Exciter, master::Imager };
        auto runS = [&] (const master::ChainSettings& s) { auto l = sine ((int) sr / 2, 1000.0, 0.2f), r = l; master::Chain c; c.prepare (sr, block);
                                                            for (int i = 0; i + block <= (int) l.size(); i += block) c.process (l.data() + i, r.data() + i, block, s); return peak (l); };
        const float pa = runS (a), pb = runS (b);
        check (std::abs (pa - pb) > 0.05f, "module ORDER changes the sound (EQ then saturation " + String (pa, 2) + ", saturation then EQ " + String (pb, 2) + ")");
    }
    {   // the assistant finds problems
        std::vector<float> cl, cr;
        mix (cl, cr, (int) sr * 6, 0.6f);
        for (auto* v : { &cl, &cr }) for (auto& x : *v) x = jlimit (-1.0f, 1.0f, x * 2.5f);
        const auto c = master::analyse (cl, cr, sr, 0, -14.0f);
        bool clip = false; for (auto& p : c.problems) clip = clip || (p.severity == 3 && p.text.contains ("CLIPS"));
        check (clip, "problems: a clipping mix is found");
        std::vector<float> pl, pr;
        mix (pl, pr, (int) sr * 6, 0.12f);
        for (size_t i = 0; i < pr.size(); ++i) pr[i] = -0.9f * pr[i] + 0.1f * pl[i];
        const auto ph = master::analyse (pl, pr, sr, 0, -14.0f);
        bool mono = false; for (auto& p : ph.problems) mono = mono || p.text.contains ("MONO");
        check (mono, "problems: out of phase (it vanishes in mono) is found");
        std::vector<float> rl, rr;
        mix (rl, rr, (int) sr * 6, 0.12f);
        auto ring = sine ((int) sr * 6, 1230.0, 0.08f);
        for (size_t i = 0; i < rl.size(); ++i) { rl[i] += ring[i]; rr[i] += ring[i]; }
        const auto rs = master::analyse (rl, rr, sr, 0, -14.0f);
        bool res = false; for (auto& p : rs.problems) res = res || (p.text.contains ("RESONANCE") && std::abs (p.freq - 1230.0f) < 30.0f);
        check (res && rs.s.bands[6].on && std::abs (rs.s.bands[6].freq - 1230.0f) < 30.0f && rs.s.bands[6].gain < 0.0f,
               "problems: a ringing 1230 Hz is found, and a narrow cut goes there (" + String (rs.s.bands[6].freq, 0) + " Hz, " + String (rs.s.bands[6].gain, 1) + " dB)");
        const auto clean = master::analyse (L, R, sr, 0, -14.0f);
        bool serious = false; for (auto& p : clean.problems) serious = serious || p.severity >= 3;
        check (! serious, "problems: a clean mix has no serious ones");
    }
    {   // TRACK role: volume, pan, mute, solo; the master can see it
        MasterCatProcessor t1, t2;
        for (auto* t : { &t1, &t2 }) { t->setPlayConfigDetails (2, 2, sr, block); t->apvts.getParameter ("role")->setValueNotifyingHost (1.0f); t->prepareToPlay (sr, block); }
        auto set = [] (MasterCatProcessor& t, const char* id, float v) { auto* p = t.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        set (t1, "tGain", -6.0f); set (t1, "tPan", 1.0f);
        AudioBuffer<float> buf (2, block); MidiBuffer midi;
        float pl = 0, pr = 0;
        for (int b = 0; b < 40; ++b)
        {
            for (int i = 0; i < block; ++i) { buf.setSample (0, i, 0.5f); buf.setSample (1, i, 0.5f); }
            t1.processBlock (buf, midi);
            if (b > 20) { pl = buf.getSample (0, 0); pr = buf.getSample (1, 0); }
        }
        check (std::abs (pl) < 1e-4f && std::abs (pr - 0.5f * 0.501f) < 0.01f && t1.getLatencySamples() == 0, "TRACK: -6 dB, panned right (L " + String (pl, 3) + ", R " + String (pr, 3) + "), no latency");
        int seen = 0; TrackRegistry::get().forEachTrack ([&] (TrackNode&) { ++seen; });
        check (seen >= 2, "TRACK: the master sees the tracks (" + String (seen) + ")");
        set (t2, "tSolo", 1.0f);
        for (int b = 0; b < 40; ++b) { for (int i = 0; i < block; ++i) { buf.setSample (0, i, 0.5f); buf.setSample (1, i, 0.5f); } t1.processBlock (buf, midi); }
        check (std::abs (buf.getSample (1, 0)) < 1e-3f, "TRACK: another track on SOLO mutes this one");
    }
    for (int i = 0; i < (int) MasterCatProcessor::presets().size(); ++i)
    {
        MasterCatProcessor p;
        p.setPlayConfigDetails (2, 2, sr, block);
        p.applyPreset (i);
        p.prepareToPlay (sr, block);
        AudioBuffer<float> buf (2, block); MidiBuffer midi;
        float pk = 0.0f; bool finite = true;
        for (int pos = 0; pos + block <= (int) L.size(); pos += block)
        {
            for (int k = 0; k < block; ++k) { buf.setSample (0, k, L[(size_t) (pos + k)] * 3.0f); buf.setSample (1, k, R[(size_t) (pos + k)] * 3.0f); }
            p.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int k = 0; k < block; ++k) { const float x = buf.getSample (c, k); finite = finite && std::isfinite (x); pk = jmax (pk, std::abs (x)); }
        }
        const float ceil = std::pow (10.0f, p.settings().ceilingDb / 20.0f);
        check (finite && pk > 0.05f && pk <= ceil + 1e-4f, String ("preset ") + MasterCatProcessor::presets()[(size_t) i].name + " (peak " + String (20.0f * std::log10 (pk), 2) + " dB)");
    }

    std::printf ("\n%s\n", failures == 0 ? "ALL MASTER CHECKS PASSED" : (String (failures) + " FAILED").toRawUTF8());
    return failures == 0 ? 0 : 1;
}
