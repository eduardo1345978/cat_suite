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
        master::ChainSettings s; s.eqOn = s.dynOn = s.satOn = s.stereoOn = s.limOn = false; s.gainDb = 0.0f;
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
            master::ChainSettings s; s.eqOn = s.satOn = s.stereoOn = s.limOn = false; s.gainDb = 0.0f; s.thLow = s.thMid = s.thHigh = 0.0f;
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
        master::ChainSettings s; s.lsGain = 5; s.hsGain = -5; s.amount = 0.0f;
        std::array<master::Biquad, 6> f;
        master::Chain::eqFilters (sr, s, f);
        double m = 1.0; for (auto& q : f) m *= q.magnitude (sr, 15000.0);
        check (std::abs (20.0 * std::log10 (m)) < 0.05, "AMOUNT 0 %: the EQ is flat");
    }

    // --- the assistant
    for (int t = 0; t < 3; ++t)
    {
        const float target = master::targetLufs (t, 0);
        const auto sug = master::analyse (L, R, sr, 0, target);
        // run the suggestion on the mix and measure
        master::Chain c; c.prepare (sr, block);
        auto l = L, r = R;
        for (int i = 0; i + block <= (int) l.size(); i += block) c.process (l.data() + i, r.data() + i, block, sug.s);
        const float got = master::measureLufs (l, r, sr);
        check (std::abs (got - target) < 0.6f && peak (l) <= 0.892f, "assistant hits " + master::targetNames()[t] + ": " + String (got, 1) + " LUFS (mix was " + String (sug.inLufs, 1) + ")");
        bool small = true;
        for (float g : { sug.s.lsGain, sug.s.b1Gain, sug.s.b2Gain, sug.s.b3Gain, sug.s.hsGain }) small = small && std::abs (g) <= 3.0f;
        if (t == 0) check (small && sug.notes.size() >= 4, "assistant: gentle EQ moves (max 3 dB) and " + String (sug.notes.size()) + " notes why");
    }
    {   // a dark mix gets more highs than a bright one
        std::vector<float> dl, dr, bl, br;
        mix (dl, dr, (int) sr * 6, 0.12f, -0.8f);
        mix (bl, br, (int) sr * 6, 0.12f, 0.8f);
        const auto d = master::analyse (dl, dr, sr, 0, -14.0f), b = master::analyse (bl, br, sr, 0, -14.0f);
        check (d.s.hsGain > b.s.hsGain + 1.0f && d.s.hsGain > 0.0f && b.s.hsGain < 0.0f, "assistant: dark mix -> more highs (" + String (d.s.hsGain, 1) + " dB), bright mix -> less (" + String (b.s.hsGain, 1) + " dB)");
        std::vector<float> wl, wr;
        mix (wl, wr, (int) sr * 6, 0.12f, 0.0f, true);
        const auto w = master::analyse (wl, wr, sr, 0, -14.0f);
        const auto n = master::analyse (L, R, sr, 0, -14.0f);
        check (w.s.monoBass > n.s.monoBass && w.notes.joinIntoString (" ").contains ("bass is wide"), "assistant: a wide bass -> MONO BASS higher (" + String (w.s.monoBass, 0) + " Hz)");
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
