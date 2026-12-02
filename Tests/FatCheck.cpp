// Fat-Cat's check: every oscillator kind sounds (safely), unison widens the stereo, poly plays chords and mono one note,
// the arp and the sequencer are on time, the matrix moves things, every preset (and RANDOM) is safe, the state comes back.
#include "PluginProcessor.h"
#include <juce_dsp/juce_dsp.h>
#include <cstdio>
#include <set>

using namespace juce;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}

static constexpr double sr = 48000.0;
static constexpr int block = 256;

struct Head : AudioPlayHead
{
    double ppq = 0.0;
    Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (120.0); p.setIsPlaying (true); p.setPpqPosition (ppq); return p; }
};

static std::unique_ptr<FatCatProcessor> make (int preset = 0)
{
    auto p = std::make_unique<FatCatProcessor>();
    p->setPlayConfigDetails (0, 2, sr, block);
    p->applyPreset (preset);
    p->prepareToPlay (sr, block);
    return p;
}
static int presetIndex (const char* name) { for (int i = 0; i < (int) FatCatProcessor::presets().size(); ++i) if (String (FatCatProcessor::presets()[(size_t) i].name) == name) return i; return 0; }
static void set (FatCatProcessor& p, const String& id, float v) { auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); }

struct Run { float peak = 0; bool finite = true; double side = 0, mid = 0; std::vector<float> mono; };

/** play `notes` from 0 to `holdFor` seconds, render `seconds` */
static Run run (FatCatProcessor& p, double seconds, std::vector<int> notes = { 60 }, double holdFor = 1.0)
{
    Run r;
    AudioBuffer<float> buf (2, block);
    Head head; p.setPlayHead (&head);
    for (int pos = 0; pos < (int) (seconds * sr); pos += block)
    {
        head.ppq = pos / sr * 2.0;
        MidiBuffer midi;
        if (pos == 0) for (int n : notes) midi.addEvent (MidiMessage::noteOn (1, n, (uint8) 100), 0);
        if (pos <= (int) (holdFor * sr) && pos + block > (int) (holdFor * sr)) for (int n : notes) midi.addEvent (MidiMessage::noteOff (1, n), (int) (holdFor * sr) - pos);
        buf.clear();
        p.processBlock (buf, midi);
        for (int i = 0; i < block; ++i)
        {
            const float l = buf.getSample (0, i), rr = buf.getSample (1, i);
            r.finite = r.finite && std::isfinite (l) && std::isfinite (rr);
            r.peak = jmax (r.peak, std::abs (l), std::abs (rr));
            r.side += (l - rr) * (l - rr); r.mid += (l + rr) * (l + rr);
            r.mono.push_back (0.5f * (l + rr));
        }
    }
    p.setPlayHead (nullptr);
    return r;
}

/** onsets: where the level jumps up (for timing the arp / seq) */
static std::vector<double> onsets (const std::vector<float>& x)
{
    std::vector<double> out;
    const int win = 96;
    // a note starts where the level is 2.5x the quietest of the last 6 windows (a soft attack spreads over a few windows)
    std::vector<float> hist;
    double lastOn = -1;
    for (size_t i = 0; i + win < x.size(); i += win)
    {
        float e = 0; for (int k = 0; k < win; ++k) e = jmax (e, std::abs (x[i + (size_t) k]));
        float lo = 1e9f; for (size_t k = hist.size() > 6 ? hist.size() - 6 : 0; k < hist.size(); ++k) lo = jmin (lo, hist[k]);
        if (hist.empty()) lo = 0;
        if (e > 0.02f && e > lo * 2.5f && (lastOn < 0 || (double) i / sr - lastOn > 0.06))
        {
            // back to where it began rising
            size_t j = hist.size(); while (j > 0 && hist[j - 1] > lo * 1.2f && hist.size() - j < 6) --j;
            const double t = (double) (i - (hist.size() - j) * win) / sr;
            out.push_back (t); lastOn = (double) i / sr;
        }
        hist.push_back (e);
    }
    return out;
}

/** the strongest pitch (zero crossings of the low-passed signal), for counting voices roughly */
static double pitchHz (const std::vector<float>& x, size_t from, size_t len)
{
    int crossings = 0; float lp = 0, prevLp = 0;
    for (size_t i = from; i < from + len && i < x.size(); ++i) { lp += 0.05f * (x[i] - lp); if (prevLp <= 0 && lp > 0) ++crossings; prevLp = lp; }
    return crossings / ((double) len / sr);
}

int main()
{
    ScopedJuceInitialiser_GUI gui;

    // FAT_WAV=<file> [FAT_PRESET=n]: a little phrase of a preset into a WAV (to listen to) and stop
    if (auto wav = SystemStats::getEnvironmentVariable ("FAT_WAV", {}); wav.isNotEmpty())
    {
        auto p = make (SystemStats::getEnvironmentVariable ("FAT_PRESET", "0").getIntValue());
        // FAT_AB: 1 = no chorus, 2 = no analog extras, 3 = neither (for listening tests)
        const int ab = SystemStats::getEnvironmentVariable ("FAT_AB", "0").getIntValue();
        if (ab == 1 || ab == 3) set (*p, "chorus", 0.0f);
        if (ab >= 2) p->engine.useAnalog = false;
        File f (wav); f.deleteFile();
        WavAudioFormat fmt;
        std::unique_ptr<AudioFormatWriter> w (fmt.createWriterFor (f.createOutputStream().release(), sr, 2, 16, {}, 0));
        AudioBuffer<float> buf (2, block);
        Head head; p->setPlayHead (&head);
        const int phrase[] = { 48, 55, 60, 63, 60, 55, 58, 53 };
        const bool chords = (FatCatProcessor::presets()[(size_t) p->getCurrentProgram()].category == 2 || FatCatProcessor::presets()[(size_t) p->getCurrentProgram()].category == 3)
                            && p->apvts.getRawParameterValue ("chord")->load() < 0.5f;   // a CHORD preset plays the chord from one key
        for (int pos = 0; pos < (int) (8.0 * sr); pos += block)
        {
            head.ppq = pos / sr * 2.0;
            MidiBuffer midi;
            const int beat = (int) (pos / (sr * 0.5)), beatPrev = pos == 0 ? -1 : (int) ((pos - block) / (sr * 0.5));
            if (beat != beatPrev && beat < 14)
            {
                const int n = phrase[(beat / (chords ? 4 : 1)) % 8] + 12;
                if (beat > 0) for (int k = 0; k < 128; ++k) midi.addEvent (MidiMessage::noteOff (1, k), 0);
                if (! chords || beat % 4 == 0) { midi.addEvent (MidiMessage::noteOn (1, n, (uint8) 100), 1); if (chords) { midi.addEvent (MidiMessage::noteOn (1, n + 3, (uint8) 90), 1); midi.addEvent (MidiMessage::noteOn (1, n + 7, (uint8) 90), 1); } }
            }
            if (beat == 14 && beatPrev == 13) for (int k = 0; k < 128; ++k) midi.addEvent (MidiMessage::noteOff (1, k), 0);
            p->processBlock (buf, midi);
            w->writeFromAudioSampleBuffer (buf, 0, block);
        }
        p->setPlayHead (nullptr);
        return 0;
    }

    // FAT_CALIBRATE=1: how loud every preset is (the same phrase as FAT_WAV), and the PATCH LEVEL that brings it to the target
    if (SystemStats::getEnvironmentVariable ("FAT_CALIBRATE", {}).isNotEmpty())
    {
        for (int i = 0; i < (int) FatCatProcessor::presets().size(); ++i)
        {
            auto p = make (i);
            if (SystemStats::getEnvironmentVariable ("FAT_CALIBRATE", {}) == "1") set (*p, "patchLevel", 0.0f);
            const auto& pr = FatCatProcessor::presets()[(size_t) i];
            const bool pad = pr.category == 2;
            const auto r = run (*p, 3.0, pad ? std::vector<int> { 48, 55, 64 } : std::vector<int> { 48, 60 }, 2.0);
            double sum = 0; int cnt = 0;
            for (size_t k = 0; k < r.mono.size(); ++k) if (k < (size_t) (2.0 * sr)) { sum += r.mono[k] * r.mono[k]; ++cnt; }
            const double db = 10.0 * std::log10 (sum / cnt + 1e-12);
            // every patch about as loud as the others (short sounds - keys, plucks - a bit lower: their peaks are much higher than their average)
            const double target = pad ? -20.0 : (pr.category == 3 || pr.category == 4) ? -21.0 : (pr.category == 6 || pr.category == 7) ? -21.0 : -18.0;
            // and the loudest a 6-note chord gets (measured without the soft ceiling): the level must leave room for that too
            auto q = make (i);
            set (*q, "patchLevel", 0.0f);
            q->engine.useAnalog = false;
            const auto rc = run (*q, 2.5, { 48, 55, 60, 64 }, 2.0);
            float pk = 0.0001f; for (auto x : rc.mono) pk = jmax (pk, std::abs (x));
            const double room = 20.0 * std::log10 (0.85 / pk);   // a 4-note chord stays (nearly) under the soft ceiling; bigger ones get rounded by it
            std::printf ("CAL %d %.2f %.2f\n", i, db, jlimit (-12.0, 12.0, jmin (target - db, room)));
        }
        return 0;
    }

    // FAT_HUNT=<dir>: render every preset and N random knob combinations at 5 pitches into raw files for analysis
    if (auto dir = SystemStats::getEnvironmentVariable ("FAT_HUNT", {}); dir.isNotEmpty())
    {
        File out (dir); out.createDirectory();
        const int nRandom = SystemStats::getEnvironmentVariable ("FAT_HUNT_N", "300").getIntValue();
        FileOutputStream man (out.getChildFile ("manifest.txt")); man.setPosition (0); man.truncate();
        Random rnd (4242);
        const int total = (int) FatCatProcessor::presets().size() + nRandom;
        for (int c = 0; c < total; ++c)
        {
            auto p = make (c < (int) FatCatProcessor::presets().size() ? c : 0);
            String desc = c < (int) FatCatProcessor::presets().size() ? String ("P ") + FatCatProcessor::presets()[(size_t) c].name : String ("R");
            if (c >= (int) FatCatProcessor::presets().size())
            {
                for (auto* prm : p->getParameters())
                    if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
                    {
                        const auto id = rp->getParameterID();
                        if (id == "output" || id == "patchLevel" || id == "morph" || id == "mpe" || id == "arpMode" || id == "latch") continue;
                        const float v = rnd.nextFloat();
                        rp->setValueNotifyingHost (v);
                        desc << " " << id << "=" << String (rp->convertFrom0to1 (v), 3);
                    }
            }
            for (int note : { 36, 48, 60, 72, 84 })
            {
                p->reset();
                auto q = make (0);   // fresh voices: copy the state into a new processor
                MemoryBlock mb; p->getStateInformation (mb); q->setStateInformation (mb.getData(), (int) mb.getSize());
                const auto r = run (*q, 1.2, { note }, 0.9);
                File f = out.getChildFile (String (c) + "_" + String (note) + ".raw");
                FileOutputStream fo (f); fo.setPosition (0); fo.truncate();
                fo.write (r.mono.data(), r.mono.size() * sizeof (float));
            }
            man << c << "\t" << desc << "\n";
        }
        return 0;
    }

    // FAT_SWEEP=<dir>: from 3 normal sounds, turn ONE knob at a time through its range (0, .25, .5, .75, 1) - find knob positions that break the sound
    if (auto dir = SystemStats::getEnvironmentVariable ("FAT_SWEEP", {}); dir.isNotEmpty())
    {
        File out (dir); out.createDirectory();
        FileOutputStream man (out.getChildFile ("manifest.txt")); man.setPosition (0); man.truncate();
        int c = 0;
        for (auto base : { "Fat Saw Bass", "Fat Supersaw Lead", "Fat Saw Pad", "EP Tines" })
        {
            auto ids = StringArray();
            { auto p = make (presetIndex (base)); for (auto* prm : p->getParameters()) if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm)) ids.add (rp->getParameterID()); }
            for (auto& id : ids)
            {
                if (id == "output" || id == "patchLevel" || id == "morph" || id == "arpMode" || id == "latch" || id == "mpe" || id.startsWith ("xy")) continue;
                for (float v : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
                {
                    for (int note : { 48, 72 })
                    {
                        auto p = make (presetIndex (base));
                        if (auto* prm = p->apvts.getParameter (id)) prm->setValueNotifyingHost (v);
                        const auto r = run (*p, 1.2, { note }, 0.9);
                        FileOutputStream fo (out.getChildFile (String (c) + "_" + String (note) + ".raw")); fo.setPosition (0); fo.truncate();
                        fo.write (r.mono.data(), r.mono.size() * sizeof (float));
                    }
                    man << c++ << "\t" << base << "\t" << id << "\t" << v << "\n";
                }
            }
        }
        return 0;
    }

    // FAT_LOAD=1: every preset with a 6-note chord - how loud (does it hit the ceiling?) and how heavy for the CPU
    if (SystemStats::getEnvironmentVariable ("FAT_LOAD", {}).isNotEmpty())
    {
        for (int i = 0; i < (int) FatCatProcessor::presets().size(); ++i)
        {
            auto p = make (i);
            AudioBuffer<float> buf (2, block);
            Head head; p->setPlayHead (&head);
            double worstMs = 0, total = 0; float pk = 0; int over = 0, blocks = 0, worstAt = -1;
            for (int pos = 0; pos < (int) (3.0 * sr); pos += block)
            {
                head.ppq = pos / sr * 2.0;
                MidiBuffer midi;
                if (pos == 0) for (int n : { 36, 48, 55, 60, 64, 67 }) midi.addEvent (MidiMessage::noteOn (1, n, (uint8) 110), 0);
                buf.clear();
                const double t0 = Time::getMillisecondCounterHiRes();
                p->processBlock (buf, midi);
                const double ms = Time::getMillisecondCounterHiRes() - t0;
                if (ms > worstMs) { worstMs = ms; worstAt = blocks; }
                total += ms; ++blocks;
                for (int c = 0; c < 2; ++c) for (int k = 0; k < block; ++k) { const float x = std::abs (buf.getSample (c, k)); pk = jmax (pk, x); over += x > 0.98f ? 1 : 0; }
            }
            const double budget = block / sr * 1000.0;   // 5.3 ms for 256 samples
            std::printf ("LOAD %3d %-24s cpu %5.1f%% worst %5.1f%% (block %d)  peak %.2f  near-ceiling %d\n", i, FatCatProcessor::presets()[(size_t) i].name,
                         total / blocks / budget * 100.0, worstMs / budget * 100.0, worstAt, pk, over);
        }
        return 0;
    }

    check (FatCatProcessor::presets().size() >= 60, "60+ presets: " + String ((int) FatCatProcessor::presets().size()));
    {
        int perCat[8] {};
        for (auto& pr : FatCatProcessor::presets()) ++perCat[pr.category];
        bool all = true; for (int c : perCat) all = all && c >= 5;
        check (all, "every category has 5+ presets");
    }

    // every kind of oscillator, alone, on osc A and on osc B
    for (int t = 0; t < fat::numOscTypes; ++t)
        for (String w : { "a", "b" })
        {
            auto p = make (0);
            set (*p, "aLevel", w == "a" ? 0.8f : 0.0f); set (*p, "bLevel", w == "b" ? 0.8f : 0.0f); set (*p, "sub", 0.0f); set (*p, "cutoff", 0.8f);
            set (*p, String (w) + "Type", (float) t);
            set (*p, String (w) + "Timbre", 0.8f); set (*p, String (w) + "Shape", 0.7f); set (*p, String (w) + "Wave", 0.6f);
            const auto r = run (*p, 1.5);
            check (r.finite && r.peak > 0.02f && r.peak <= 1.0f, "osc " + String (w).toUpperCase() + " " + fat::oscTypeNames()[t] + " sounds (peak " + String (r.peak, 2) + ")");
        }

    {   // IN TUNE: A4 = 440 Hz, and it stays there (the analog drift is only about a cent)
        auto p = make (0);
        for (auto [id, v] : std::vector<std::pair<const char*, float>> { { "unison", 1 }, { "bLevel", 0 }, { "sub", 0 }, { "glide", 0 }, { "cutoff", 0.55f }, { "reso", 0 },
                                                                       { "fDrive", 0 }, { "reverb", 0 }, { "delay", 0 }, { "chorus", 0 }, { "m1amt", 0 }, { "aS", 1 }, { "aD", 0 } })
            set (*p, id, v);
        AudioBuffer<float> buf (2, block); std::vector<float> x;
        for (int pos = 0; pos < (int) (4.0 * sr); pos += block)
        {
            MidiBuffer midi; if (pos == 0) midi.addEvent (MidiMessage::noteOn (1, 69, (uint8) 100), 0);
            buf.clear(); p->processBlock (buf, midi);
            for (int i = 0; i < block; ++i) x.push_back (buf.getSample (0, i));
        }
        // the exact frequency in each half second: rising zero crossings, interpolated between samples
        double worst = 0;
        for (double t0 = 0.5; t0 + 0.5 <= 4.0; t0 += 0.5)
        {
            std::vector<double> cr;
            float lp = 0, prev = 0;
            for (size_t i = (size_t) (t0 * sr) - 2000; i < (size_t) ((t0 + 0.5) * sr); ++i)
            {
                lp += 0.15f * (x[i] - lp);
                if (i >= (size_t) (t0 * sr) && prev <= 0 && lp > 0) cr.push_back ((double) i - 1.0 + prev / (prev - lp));
                prev = lp;
            }
            if (cr.size() < 10) { worst = 999; break; }
            const double hz = (double) (cr.size() - 1) / ((cr.back() - cr.front()) / sr);
            worst = jmax (worst, std::abs (1200.0 * std::log2 (hz / 440.0)));
        }
        check (worst < 3.0, "IN TUNE: A4 stays at 440 Hz (worst " + String (worst, 2) + " cents over 4 s)");
    }
    {   // UNISON: wider
        auto p1 = make (0), p7 = make (0);
        for (auto* p : { p1.get(), p7.get() }) { set (*p, "bLevel", 0.0f); set (*p, "spread", 1.0f); set (*p, "width", 0.0f); set (*p, "chorus", 0.0f); set (*p, "reverb", 0.0f); set (*p, "delay", 0.0f); }
        set (*p1, "unison", 1.0f); set (*p7, "unison", 7.0f); set (*p7, "detune", 0.5f);
        const auto a = run (*p1, 1.0), b = run (*p7, 1.0);
        const double wa = a.side / jmax (1e-9, a.mid), wb = b.side / jmax (1e-9, b.mid);
        check (wb > wa + 0.04 && wb > 0.05, "UNISON 7 is wide (side/mid " + String (wa, 3) + " -> " + String (wb, 3) + ")");
    }
    {   // poly: three notes louder than one; mono: three notes = one
        auto poly1 = make (0), poly3 = make (0), mono3 = make (0);
        for (auto* p : { poly1.get(), poly3.get(), mono3.get() }) { set (*p, "unison", 1.0f); set (*p, "voiceMode", 0.0f); set (*p, "reverb", 0.0f); set (*p, "delay", 0.0f); set (*p, "chorus", 0.0f); }
        set (*mono3, "voiceMode", 1.0f);
        const auto r1 = run (*poly1, 0.6, { 60 }), r3 = run (*poly3, 0.6, { 60, 64, 67 }), m3 = run (*mono3, 0.6, { 60, 64, 67 });
        auto rms = [] (const Run& r) { double s = 0; for (size_t i = r.mono.size() / 2; i < r.mono.size(); ++i) s += r.mono[i] * r.mono[i]; return std::sqrt (s / (double) (r.mono.size() / 2)); };
        check (rms (r3) > rms (r1) * 1.15, "POLY: a chord is fuller than one note (with POLY GAIN, so it does not overload) (" + String (rms (r1), 3) + " -> " + String (rms (r3), 3) + ")");
        check (rms (m3) < rms (r1) * 1.25, "MONO: a chord plays one note (" + String (rms (m3), 3) + " vs one note " + String (rms (r1), 3) + ", chord " + String (rms (r3), 3) + ")");
            }
    {   // glide: the pitch slides
        auto p = make (0);
        set (*p, "voiceMode", 2.0f); set (*p, "glide", 0.6f); set (*p, "bLevel", 0.0f); set (*p, "sub", 0.0f); set (*p, "unison", 1.0f); set (*p, "aType", 0.0f); set (*p, "aWave", 0.0f); set (*p, "cutoff", 1.0f); set (*p, "reverb", 0.0f); set (*p, "delay", 0.0f); set (*p, "chorus", 0.0f);
        // the legato check: a held note, then a second one - the pitch passes through the middle
        AudioBuffer<float> buf (2, block); std::vector<float> mono;
        for (int pos = 0; pos < (int) (1.5 * sr); pos += block)
        {
            MidiBuffer midi;
            if (pos == 0) midi.addEvent (MidiMessage::noteOn (1, 48, (uint8) 100), 0);
            if (pos == (int) (0.5 * sr) / block * block) midi.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
            buf.clear(); p->processBlock (buf, midi);
            for (int i = 0; i < block; ++i) mono.push_back (buf.getSample (0, i));
        }
        const double before = pitchHz (mono, (size_t) (0.25 * sr), (size_t) (0.2 * sr)), during = pitchHz (mono, (size_t) (0.56 * sr), (size_t) (0.06 * sr)),
                     after = pitchHz (mono, (size_t) (1.2 * sr), (size_t) (0.2 * sr));
        check (after > before * 1.6 && during > before * 1.05 && during < after * 0.97,
               "GLIDE: the pitch slides (" + String (before, 0) + " -> " + String (during, 0) + " -> " + String (after, 0) + " Hz)");
    }
    {   // the arp: 1/16 at 120 bpm = a note every 125 ms
        auto p = make (0);
        set (*p, "arpMode", 1.0f); set (*p, "arpRate", 2.0f); set (*p, "arpGate", 0.4f); set (*p, "aS", 0.0f); set (*p, "aD", 0.1f); set (*p, "aR", 0.05f); set (*p, "reverb", 0.0f); set (*p, "delay", 0.0f); set (*p, "chorus", 0.0f);
        const auto r = run (*p, 2.0, { 60, 64, 67 }, 2.0);
        const auto on = onsets (r.mono);
        int good = 0;
        for (double o : on) good += std::abs (o / 0.125 - std::round (o / 0.125)) * 0.125 < 0.012 ? 1 : 0;
                check (on.size() >= 12 && good >= (int) on.size() - 3, "ARP 1/16: " + String ((int) on.size()) + " notes, " + String (good) + " on the 125 ms grid");
    }
    {   // the sequencer: steps off are silent, it follows the length
        auto p = make (0);
        set (*p, "unison", 1.0f); set (*p, "fDrive", 0.0f); set (*p, "sub", 0.0f); set (*p, "bLevel", 0.0f); set (*p, "aR", 0.05f); set (*p, "patchLevel", 0.0f); set (*p, "arpMode", 6.0f); set (*p, "arpRate", 1.0f); set (*p, "seqLength", 4.0f); set (*p, "aS", 0.0f); set (*p, "aD", 0.25f); set (*p, "arpGate", 0.4f);
        set (*p, "reverb", 0.0f); set (*p, "delay", 0.0f); set (*p, "chorus", 0.0f);
        for (int i = 0; i < 16; ++i) p->engine.steps[(size_t) i].on = i != 1;
        const auto r = run (*p, 2.0, { 60 }, 2.0);
        const auto on = onsets (r.mono);   // 1/8 = 250 ms, 4 steps, step 2 off: notes at 0, 0.5, 0.75, 1.0, 1.5, 1.75
        int hits = 0;
        for (double t : { 0.0, 0.5, 0.75, 1.0, 1.5, 1.75 }) for (double o : on) if (std::abs (o - t) < 0.02) { ++hits; break; }
        int wrong = 0;
        for (double o : on) wrong += (std::abs (o - 0.25) < 0.02 || std::abs (o - 1.25) < 0.02) ? 1 : 0;
        check (hits >= 5 && wrong == 0, "SEQ: length 4, step 2 off (" + String (hits) + "/6 notes on time, " + String (wrong) + " on the silent step)");
    }
    {   // the matrix: LFO -> CUTOFF makes the level move
        auto a = make (0), b = make (0);
        for (auto* p : { a.get(), b.get() }) { set (*p, "cutoff", 0.35f); set (*p, "m1amt", 0.0f); set (*p, "reverb", 0.0f); set (*p, "delay", 0.0f); set (*p, "chorus", 0.0f); set (*p, "lfo1Rate", 2.0f); }
        set (*b, "m2src", (float) fat::SrcLfo1); set (*b, "m2dst", (float) fat::DstCutoff); set (*b, "m2amt", 0.8f);
        auto wobble = [] (const Run& r)
        {
            std::vector<double> e;
            for (size_t i = (size_t) (0.3 * sr); i + 2400 < r.mono.size(); i += 2400) { double s = 0; for (size_t k = 0; k < 2400; ++k) s += r.mono[i + k] * r.mono[i + k]; e.push_back (std::sqrt (s / 2400)); }
            auto [lo, hi] = std::minmax_element (e.begin(), e.end());
            return *hi / jmax (1e-6, *lo);
        };
        const double wa = wobble (run (*a, 1.5, { 48 }, 1.5)), wb = wobble (run (*b, 1.5, { 48 }, 1.5));
        check (wb > wa * 1.3 && wb > 1.5, "MATRIX LFO1 -> CUTOFF wobbles (" + String (wa, 2) + " -> " + String (wb, 2) + ")");
    }
    auto dry = [] (FatCatProcessor& p) { for (auto id : { "reverb", "delay", "chorus" }) set (p, id, 0.0f); };
    {   // CHORD: one key, a whole chord
        auto p = make (presetIndex ("Fat Saw Pad")); dry (*p); set (*p, "aR", 0.05f);
        set (*p, "chord", 3.0f);   // Major
        AudioBuffer<float> buf (2, block);
        MidiBuffer midi; midi.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
        p->processBlock (buf, midi);
        const int on = p->engine.activeVoices();
        MidiBuffer off; off.addEvent (MidiMessage::noteOff (1, 60), 0);
        set (*p, "chord", 7.0f);   // changing the chord while holding must still release the right notes
        p->processBlock (buf, off);
        bool released = true;
        for (int k = 0; k < 400; ++k) { MidiBuffer e; p->processBlock (buf, e); }
        released = p->engine.activeVoices() == 0;
        check (on == 3 && released, "CHORD Major: one key = 3 voices, all let go (" + String (on) + " voices)");
    }
    {   // SPICE: same pattern, played like a person - still on the grid, but not every note the same length
        auto a = make (0), b = make (0);
        for (auto* p : { a.get(), b.get() }) { dry (*p); set (*p, "arpMode", 1.0f); set (*p, "arpRate", 2.0f); set (*p, "unison", 1.0f); set (*p, "aS", 1.0f); set (*p, "aR", 0.05f); set (*p, "patchLevel", 0.0f); }
        set (*b, "spice", 1.0f);
        const auto ra = run (*a, 2.0, { 60, 64, 67 }, 2.0), rb = run (*b, 2.0, { 60, 64, 67 }, 2.0);
        double diff = 0; for (size_t i = 0; i < ra.mono.size(); ++i) diff += std::abs (ra.mono[i] - rb.mono[i]);
        const auto on = onsets (rb.mono);
        int good = 0; for (double o : on) good += std::abs (o / 0.125 - std::round (o / 0.125)) * 0.125 < 0.012 ? 1 : 0;
        check (diff / (double) ra.mono.size() > 0.002 && rb.finite && good >= (int) on.size() - 2,
               "SPICE: the arp varies itself, still on the grid (" + String (good) + "/" + String ((int) on.size()) + " notes on time)");
    }
    {   // DICE: a new sequence, the first step stays the root
        auto p = make (0);
        Random r (5);
        String before; for (auto& st : p->engine.steps) before << st.note.load() << (st.on.load() ? "+" : "-");
        p->engine.dice (r);
        String after; for (auto& st : p->engine.steps) after << st.note.load() << (st.on.load() ? "+" : "-");
        check (before != after && p->engine.steps[0].note.load() == 0 && p->engine.steps[0].on.load(), "DICE: a new sequence, step 1 is still the root");
    }
    {   // PHASER and CRUSH change the sound, safely
        auto a = make (0), b = make (0), c = make (0);
        for (auto* p : { a.get(), b.get(), c.get() }) dry (*p);
        set (*b, "phaser", 1.0f); set (*c, "crush", 1.0f);
        const auto ra = run (*a, 1.0), rb = run (*b, 1.0), rc = run (*c, 1.0);
        auto dif = [&] (const Run& x) { double d = 0; for (size_t i = 0; i < ra.mono.size(); ++i) d += std::abs (ra.mono[i] - x.mono[i]); return d / (double) ra.mono.size(); };
        check (rb.finite && rb.peak <= 1.0f && dif (rb) > 0.002, "PHASER changes the sound, safely (peak " + String (rb.peak, 2) + ")");
        check (rc.finite && rc.peak <= 1.0f && dif (rc) > 0.002, "CRUSH changes the sound, safely (peak " + String (rc.peak, 2) + ")");
    }
    {   // THE MACROS: BRIGHT = more highs, FAT = wider, SPACE = a longer tail, MOTION = it moves
        auto hf = [] (const Run& r) { double h = 0, a = 0; for (size_t i = 1; i < r.mono.size(); ++i) { const double d = r.mono[i] - r.mono[i - 1]; h += d * d; a += r.mono[i] * r.mono[i]; } return h / (a + 1e-12); };
        auto base = make (0), br = make (0), ft = make (0), spc = make (0), mo = make (0);
        for (auto* p : { base.get(), br.get(), ft.get(), spc.get(), mo.get() }) { set (*p, "unison", 1.0f); set (*p, "spread", 0.0f); set (*p, "width", 0.0f); dry (*p); }
        set (*br, "macroBright", 1.0f); set (*ft, "macroFat", 1.0f); set (*spc, "macroSpace", 1.0f); set (*mo, "macroMotion", 1.0f);
        const auto r0 = run (*base, 2.0, { 48 }, 1.0), rB = run (*br, 2.0, { 48 }, 1.0), rF = run (*ft, 2.0, { 48 }, 1.0), rS = run (*spc, 2.0, { 48 }, 1.0), rM = run (*mo, 2.0, { 48 }, 1.0);
        auto tail = [] (const Run& r) { double e = 0; for (size_t i = (size_t) (1.6 * sr); i < r.mono.size(); ++i) e += r.mono[i] * r.mono[i]; return e; };
        auto width = [] (const Run& r) { return r.side / jmax (1e-9, r.mid); };
        double d = 0; for (size_t i = 0; i < r0.mono.size(); ++i) d += std::abs (r0.mono[i] - rM.mono[i]);
        check (hf (rB) > hf (r0) * 1.3, "MACRO BRIGHT: more highs (" + String (hf (r0), 4) + " -> " + String (hf (rB), 4) + ")");
        check (width (rF) > width (r0) + 0.05, "MACRO FAT: wider (" + String (width (r0), 3) + " -> " + String (width (rF), 3) + ")");
        check (tail (rS) > tail (r0) * 4.0 + 1e-6, "MACRO SPACE: a longer tail");
        check (d / (double) r0.mono.size() > 0.002 && rM.finite, "MACRO MOTION: the sound moves");
    }
    {   // the new effects: each one changes the sound, none of them runs away
        auto base = make (presetIndex ("Square Lead")); dry (*base);
        const auto r0 = run (*base, 6.0, { 60 }, 0.5);
        auto open = make (presetIndex ("Square Lead")); dry (*open); set (*open, "cutoff", 1.0f);
        const auto rOpen = run (*open, 6.0, { 60 }, 0.5);
        for (auto [id, v, what] : std::vector<std::tuple<const char*, float, const char*>> {
                 { "tape", 1.0f, "TAPE echo" }, { "shimmer", 1.0f, "SHIMMER reverb" }, { "comp", 1.0f, "COMPRESSOR" }, { "eqLow", 12.0f, "EQ low +12" }, { "eqHigh", -12.0f, "EQ high -12" } })
        {
            auto p = make (presetIndex ("Square Lead")); dry (*p);
            if (String (id) == "tape") set (*p, "delay", 0.8f);
            if (String (id) == "eqHigh") { set (*p, "cutoff", 1.0f); }
            set (*p, id, v);
            const auto r = run (*p, 6.0, { 60 }, 0.5);
            const auto& ref = String (id) == "eqHigh" ? rOpen : r0;
            double d = 0, late = 0; for (size_t i = 0; i < r.mono.size(); ++i) { d += std::abs (r.mono[i] - ref.mono[i]); if (i > (size_t) (5.0 * sr)) late = jmax (late, (double) std::abs (r.mono[i])); }
            // EQ high: measure the highs themselves (the sample-to-sample change), they must drop
            auto hf = [] (const Run& x) { double h = 0; for (size_t i = 1; i < x.mono.size(); ++i) { const double dd = x.mono[i] - x.mono[i - 1]; h += dd * dd; } return h; };
            const bool changed = String (id) == "eqHigh" ? hf (r) < hf (ref) * 0.65 : d / (double) r.mono.size() > 0.0005;
            check (r.finite && r.peak <= 1.0f && changed && late < 0.5, String (what) + ": changes the sound, does not run away (late " + String (late, 3) + ", highs " + String (hf (r) / (hf (ref) + 1e-12), 2) + "x, peak " + String (r.peak, 2) + ")");
        }
        {   // SHIMMER: the tail climbs an octave - there is energy around 2x the note
            auto p = make (presetIndex ("Square Lead")); dry (*p); set (*p, "shimmer", 1.0f); set (*p, "voiceMode", 0.0f);
            const auto r = run (*p, 4.0, { 57 }, 0.3);
            const auto r2 = run (*base, 4.0, { 57 }, 0.3);
            double t1 = 0, t2 = 0; for (size_t i = (size_t) (1.0 * sr); i < (size_t) (3.0 * sr); ++i) { t1 += r.mono[i] * r.mono[i]; t2 += r2.mono[i] * r2.mono[i]; }
            check (t1 > t2 * 3.0, "SHIMMER: a long, rising tail after the note ends");
            const auto rl = run (*p, 16.0, { 57 }, 0.3);
            float end = 0; for (size_t i = (size_t) (15.0 * sr); i < rl.mono.size(); ++i) end = jmax (end, std::abs (rl.mono[i]));
            check (end < 0.01f, "SHIMMER: the tail dies away by itself (" + String (end, 4) + " after 15 s)");
        }
    }
    {   // FILTER 2: every type, serial and parallel - safe, and each one sounds different
        auto base = make (presetIndex ("Fat Saw Pad")); dry (*base); set (*base, "cutoff", 0.9f);
        const auto r0 = run (*base, 1.5, { 48, 55, 64 }, 1.2);
        std::vector<std::vector<float>> outs;
        bool ok = true; String info;
        for (int route = 0; route < 2; ++route)
            for (int t = 1; t <= 5; ++t)
            {
                auto p = make (presetIndex ("Fat Saw Pad")); dry (*p); set (*p, "cutoff", 0.9f);
                set (*p, "f2Type", (float) t); set (*p, "f2Route", (float) route); set (*p, "f2Cutoff", 0.5f); set (*p, "f2Reso", 0.7f);
                const auto r = run (*p, 1.5, { 48, 55, 64 }, 1.2);
                double d = 0; for (size_t i = 0; i < r.mono.size(); ++i) d += std::abs (r.mono[i] - r0.mono[i]);
                ok = ok && r.finite && r.peak <= 1.0f && r.peak > 0.01f && d / (double) r.mono.size() > 0.001;
                if (! (r.finite && r.peak <= 1.0f && r.peak > 0.01f)) info << fat::filter2Names()[t] << (route ? " par " : " ser ") << String (r.peak, 2) << " ";
            }
        check (ok, "FILTER 2: 5 types x serial / parallel - all safe, all change the sound " + info);
    }
    {   // SCALE LOCK: every note of C minor is kept, every other one snaps down into the scale
        bool ok = true;
        const std::set<int> cMinor { 0, 2, 3, 5, 7, 8, 10 };
        for (int n = 36; n < 84; ++n) { const int q = fat::snapToScale (n, 2, 0); ok = ok && cMinor.count (q % 12) == 1 && q <= n && n - q <= 2 && (cMinor.count (n % 12) == 0 || q == n); }
        check (ok && fat::snapToScale (61, 0, 0) == 61 && fat::snapToScale (66, 7, 0) == 64, "SCALE LOCK: notes snap into the scale (C minor, C pentatonic), off = untouched");
        // and it really plays that: C# in C major sounds like C
        auto pitchOf = [&] (int note, int scale)
        {
            auto p = make (presetIndex ("Square Lead")); dry (*p);
            for (auto [id, v] : std::vector<std::pair<const char*, float>> { { "unison", 1 }, { "glide", 0 }, { "cutoff", 0.45f }, { "m1amt", 0 }, { "m2amt", 0 }, { "voiceMode", 0 }, { "scale", (float) scale } }) set (*p, id, v);
            const auto r = run (*p, 1.0, { note }, 1.0);
            return pitchHz (r.mono, (size_t) (0.3 * sr), (size_t) (0.6 * sr));
        };
        const double c = pitchOf (48, 0), cs = pitchOf (49, 1), csFree = pitchOf (49, 0);
        check (std::abs (cs - c) < c * 0.02 && csFree > c * 1.03, "SCALE LOCK: C# in C major plays C (" + String (c, 1) + " / " + String (cs, 1) + " Hz; unlocked " + String (csFree, 1) + ")");
    }
    {   // XY PAD: the finger drives the macro it is set to
        auto a = make (0), b = make (0);
        set (*b, "xyXDest", 3.0f); set (*b, "xyX", 1.0f);   // X -> SPACE
        check (b->settings().reverb > a->settings().reverb + 0.4f, "XY PAD: X set to SPACE adds the reverb");
    }
    {   // MORPH: A = one preset, B = another; the knob slides between them, the state keeps all of it
        auto p = make (presetIndex ("Fat Saw Bass"));
        const float cutA = p->settings().cutoff;
        p->captureMorph (false);
        p->applyPreset (presetIndex ("Glass Wavetable"));
        const float cutB = p->settings().cutoff;
        p->captureMorph (true);
        set (*p, "morph", 0.0f); const float m0 = p->settings().cutoff;
        set (*p, "morph", 0.5f); const float m5 = p->settings().cutoff; const int t5 = p->settings().a.type;
        set (*p, "morph", 1.0f); const float m1 = p->settings().cutoff;
        check (std::abs (m0 - cutA) < 0.001f && std::abs (m1 - cutB) < 0.001f && std::abs (m5 - 0.5f * (cutA + cutB)) < 0.001f && t5 == fat::Wavetable,
               "MORPH: A at 0, B at 1, halfway in the middle; the oscillator kind flips at the middle");
        const auto r = run (*p, 1.0); check (r.finite && r.peak <= 1.0f && r.peak > 0.02f, "MORPH: plays safely");
        set (*p, "morph", 0.25f);
        MemoryBlock mb; p->getStateInformation (mb);
        auto q = make (3); q->setStateInformation (mb.getData(), (int) mb.getSize());
        check (q->morphActive() && std::abs (q->settings().cutoff - (0.75f * cutA + 0.25f * cutB)) < 0.002f, "MORPH: A, B and the knob come back with the state");
        q->applyPreset (presetIndex ("Reese"));
        check (! q->morphActive() && q->morphHas (false) && q->morphHas (true), "MORPH: loading a preset turns it off (A and B stay stored)");
    }
    {   // MPE: a note on channel 2 bends by itself (+-48 semitones), a note on channel 3 does not move
        auto pitchWith = [&] (bool mpe, int bendCh)
        {
            auto p = make (presetIndex ("Square Lead")); dry (*p);
            for (auto [id, v] : std::vector<std::pair<const char*, float>> { { "unison", 1 }, { "glide", 0 }, { "cutoff", 0.45f }, { "m1amt", 0 }, { "m2amt", 0 }, { "voiceMode", 0 }, { "mpe", mpe ? 1.0f : 0.0f } }) set (*p, id, v);
            AudioBuffer<float> buf (2, block); std::vector<float> x;
            for (int pos = 0; pos < (int) sr; pos += block)
            {
                MidiBuffer midi;
                if (pos == 0) { midi.addEvent (MidiMessage::noteOn (2, 48, (uint8) 100), 0); midi.addEvent (MidiMessage::pitchWheel (bendCh, 8192 + 2048), 1); }
                buf.clear(); p->processBlock (buf, midi);
                for (int i = 0; i < block; ++i) x.push_back (buf.getSample (0, i));
            }
            return pitchHz (x, (size_t) (0.3 * sr), (size_t) (0.6 * sr));
        };
        const double own = pitchWith (true, 2), other = pitchWith (true, 3), plain = pitchWith (false, 1);
        check (own > other * 1.9 && own < other * 2.1 && other > 125.0 && other < 137.0,
               "MPE: the note's own channel bends it an octave (" + String (other, 1) + " -> " + String (own, 1) + " Hz), another channel leaves it");
        check (plain > other * 1.02 && plain < other * 1.04, "MPE off: the bend moves the whole synth by its BEND RANGE (+0.5 semitone here: " + String (plain, 1) + " Hz)");
    }
    {   // SEQ MOD LANE 1 -> CUTOFF: steps with +1 are brighter than steps with -1
        auto p = make (presetIndex ("Square Lead")); dry (*p);
        for (auto [id, v] : std::vector<std::pair<const char*, float>> { { "arpMode", 6 }, { "arpRate", 1 }, { "seqLength", 2 }, { "lane1Dst", (float) fat::DstCutoff }, { "lane1Amt", 1.0f },
                                                                       { "cutoff", 0.4f }, { "aS", 1.0f }, { "arpGate", 0.95f }, { "unison", 1 }, { "m1amt", 0 }, { "m2amt", 0 }, { "patchLevel", 0 } }) set (*p, id, v);
        for (int i = 0; i < 16; ++i) { p->engine.steps[(size_t) i].note = 0; p->engine.steps[(size_t) i].on = true; p->engine.steps[(size_t) i].mod = i % 2 == 0 ? 1.0f : -1.0f; }
        const auto r = run (*p, 2.0, { 48 }, 2.0);
        auto hfIn = [&] (double a, double b) { double h = 0, e = 0; for (size_t i = (size_t) (a * sr) + 1; i < (size_t) (b * sr); ++i) { const double d = r.mono[i] - r.mono[i - 1]; h += d * d; e += r.mono[i] * r.mono[i]; } return h / (e + 1e-12); };
        const double up = hfIn (1.05, 1.2), down = hfIn (1.3, 1.45);
        check (up > down * 1.5, "SEQ LANE 1 -> CUTOFF: the +1 steps are brighter (" + String (up, 4) + " vs " + String (down, 4) + ")");
    }
    {   // SAMPLE: a loaded file plays at the key's pitch (C4 = as recorded), GRANULAR makes a cloud of it, the state remembers the file
        const File wav = File::getSpecialLocation (File::tempDirectory).getChildFile ("fatcheck_sine.wav");
        {
            wav.deleteFile();
            WavAudioFormat fmt;
            std::unique_ptr<AudioFormatWriter> w (fmt.createWriterFor (wav.createOutputStream().release(), 44100.0, 1, 16, {}, 0));
            AudioBuffer<float> b (1, 44100 * 2);
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.5f * (float) std::sin (MathConstants<double>::twoPi * 261.63 * i / 44100.0));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        auto p = make (presetIndex ("Square Lead")); dry (*p);
        check (p->engine.loadSample (wav) && p->engine.sampleName() == "fatcheck_sine", "SAMPLE: a WAV file loads");
        for (auto [id, v] : std::vector<std::pair<const char*, float>> { { "aType", (float) fat::SampleOsc }, { "aWave", 0 }, { "aTimbre", 0.0f }, { "aShape", 0 }, { "unison", 1 },
                                                                       { "glide", 0 }, { "cutoff", 1.0f }, { "m1amt", 0 }, { "m2amt", 0 }, { "voiceMode", 0 }, { "bLevel", 0 }, { "sub", 0 } }) set (*p, id, v);
        auto pitchAt = [&] (int note) { const auto r = run (*p, 1.0, { note }, 1.0); return std::make_pair (pitchHz (r.mono, (size_t) (0.2 * sr), (size_t) (0.6 * sr)), r); };
        const auto [c4, r4] = pitchAt (60);
        const auto [c5, r5] = pitchAt (72);
        if (auto dbg = SystemStats::getEnvironmentVariable ("FAT_DBG", {}); dbg.isNotEmpty())
        {
            const auto mode = SystemStats::getEnvironmentVariable ("FAT_DBG_MODE", "0").getIntValue();
            if (mode == 1) { set (*p, "aType", 0.0f); set (*p, "aWave", 1.0f); }
            if (mode == 2) { set (*p, "fDrive", 0.0f); }
            if (mode == 3) { set (*p, "aType", 0.0f); set (*p, "aWave", 1.0f); set (*p, "fDrive", 0.0f); set (*p, "cutoff", 0.5f); }
            const auto rr = run (*p, 1.0, { 60 }, 1.0);
            FILE* fo = fopen (dbg.toRawUTF8(), "wb"); fwrite (rr.mono.data(), 4, rr.mono.size(), fo); fclose (fo);
        }
        check (std::abs (c4 - 261.63) < 3.0 && std::abs (c5 - 523.25) < 5.0 && r4.peak <= 1.0f, "SAMPLE: C4 plays it as recorded (" + String (c4, 1) + " Hz), C5 an octave up (" + String (c5, 1) + ")");
        set (*p, "aType", (float) fat::GranularOsc); set (*p, "aWave", 0.5f); set (*p, "aTimbre", 0.5f); set (*p, "aShape", 0.4f);
        const auto rg = run (*p, 2.0, { 60 }, 2.0);
        double late = 0; for (size_t i = (size_t) (1.2 * sr); i < (size_t) (1.9 * sr); ++i) late += rg.mono[i] * rg.mono[i];
        check (rg.finite && rg.peak <= 1.0f && late > 1.0, "GRANULAR: a steady cloud of grains (safe, still sounding after 1 s)");
        MemoryBlock mb; p->getStateInformation (mb);
        auto q = make (0); q->setStateInformation (mb.getData(), (int) mb.getSize());
        check (q->engine.sampleName() == "fatcheck_sine", "SAMPLE: the project remembers which file was loaded");
        auto m = make (0);
        check (m->engine.sampleName().startsWith ("Meow"), "SAMPLE: without a file it plays the built-in MEOW");
        wav.deleteFile();
    }
    {   // BIG CHORDS: every preset with 6 notes at once stays under the ceiling (no hard clipping = no crackle)
        String bad;
        for (int i = 0; i < (int) FatCatProcessor::presets().size(); ++i)
        {
            auto p = make (i);
            const auto r = run (*p, 2.5, { 36, 48, 55, 60, 64, 67 }, 2.0);
            int hits = 0; for (auto x : r.mono) hits += std::abs (x) > 0.99f ? 1 : 0;
            if (hits > 0 || ! r.finite) bad << FatCatProcessor::presets()[(size_t) i].name << " (" << hits << ") ";
        }
        check (bad.isEmpty(), "BIG CHORDS: 6 notes at once never hit the ceiling, in every preset " + bad);
    }
    {   // NO ZIPPER: a fast, deep LFO on pitch / amp / pan / timbre must not add a whistle above 2 kHz (stepped modulation = images around 3 kHz)
        String bad, info;
        auto hfWith = [&] (int dst, float rate)
        {
            auto p = make (presetIndex ("Square Lead")); dry (*p);
            for (auto [id, v] : std::vector<std::pair<const char*, float>> { { "unison", 1 }, { "aType", (float) fat::FM }, { "aWave", 0.0f }, { "aTimbre", 0.0f }, { "cutoff", 0.35f }, { "reso", 0.0f },
                                                                           { "fDrive", 0.0f }, { "m1amt", 0 }, { "m2src", (float) fat::SrcLfo1 }, { "m2dst", (float) dst }, { "m2amt", dst == fat::DstPitch ? 0.3f : 0.9f },
                                                                           { "lfo1Rate", rate }, { "lfo1Shape", 0 }, { "voiceMode", 0 }, { "sub", 0 }, { "bLevel", 0 } }) set (*p, id, v);
            const auto r = run (*p, 1.0, { 48 }, 1.0);
            const int N = 32768;
            dsp::FFT fft (15); std::vector<float> buf (2 * N, 0.0f);
            for (int k = 0; k < N; ++k) buf[(size_t) k] = r.mono[(size_t) (4800 + k)] * (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * k / N));
            fft.performFrequencyOnlyForwardTransform (buf.data());
            double hi = 0, all = 0;
            for (int b = 1; b < N / 2; ++b) { const double f = b * sr / N, e = (double) buf[(size_t) b] * buf[(size_t) b]; all += e; if (f > 2000.0) hi += e; }
            return 10.0 * std::log10 (hi / (all + 1e-20) + 1e-20);
        };
        for (int dst : { (int) fat::DstPitch, (int) fat::DstAmp, (int) fat::DstPan, (int) fat::DstATimbre })
        {
            const double slow = hfWith (dst, 0.05f), fast = hfWith (dst, 20.0f);
            info << fat::destNames()[dst] << " " << String (slow, 0) << "->" << String (fast, 0) << " dB  ";
            if (fast > slow + 6.0 && fast > -75.0) bad << fat::destNames()[dst] << " ";   // below -75 dB: far under hearing
        }
        check (bad.isEmpty(), "NO ZIPPER: a 20 Hz LFO adds no audible whistle above 2 kHz (" + info + ")");
    }
    {   // SPICY: every press = more drive, more copies, more movement; safe at every level; UNDO goes one step back
        auto p = make (presetIndex ("Square Lead"));
        Random r (7);
        const float d0 = p->settings().drive; const int u0 = p->settings().unison;
        bool safe = true; float pkMax = 0;
        for (int k = 0; k < 8; ++k)
        {
            p->makeSpicy (r);
            const auto run1 = run (*p, 1.0, { 48, 55, 64 }, 0.8);
            safe = safe && run1.finite && run1.peak <= 1.0f && run1.peak > 0.02f; pkMax = jmax (pkMax, run1.peak);
        }
        const auto s8 = p->settings();
        check (s8.drive > d0 + 0.3f && s8.unison > u0 && p->patchName.contains ("+*"), "SPICY: 8 presses = hotter (drive " + String (d0, 2) + " -> " + String (s8.drive, 2) + ", unison " + String (u0) + " -> " + String (s8.unison) + ", " + p->patchName + ")");
        check (safe, "SPICY: safe at every level, no ceiling (peak max " + String (pkMax, 2) + ")");
        const float dBefore = p->settings().drive;
        p->makeSpicy (r); p->undo();
        check (std::abs (p->settings().drive - dBefore) < 0.001f, "SPICY: UNDO takes back the last press");
    }
    // every preset: safe, not silent, not too loud
    for (int i = 0; i < (int) FatCatProcessor::presets().size(); ++i)
    {
        auto p = make (i);
        const auto& pr = FatCatProcessor::presets()[(size_t) i];
        const auto r = run (*p, pr.category == 2 || pr.category == 6 ? 3.0 : 1.5, pr.category == 2 ? std::vector<int> { 48, 55, 64 } : std::vector<int> { 48 }, pr.category == 2 || pr.category == 6 ? 2.5 : 1.0);
        check (r.finite && r.peak > 0.05f && r.peak <= 1.0f, fat::categoryNames()[pr.category] + ": " + pr.name + " (peak " + String (r.peak, 2) + ")");
    }
    {   // RANDOM: 30 random patches, all safe; UNDO goes back
        auto p = make (5);
        Random rnd (99);
        bool ok = true; float lo = 9, hi = 0;
        for (int k = 0; k < 30; ++k)
        {
            p->randomPatch (rnd);
            const auto r = run (*p, 1.2, { 48, 60 }, 0.8);
            ok = ok && r.finite && r.peak <= 1.0f && r.peak > 0.02f;
            lo = jmin (lo, r.peak); hi = jmax (hi, r.peak);
        }
        check (ok, "RANDOM: 30 random patches, all safe and audible (peak " + String (lo, 2) + " .. " + String (hi, 2) + ")");
        auto q = make (5);
        q->randomPatch (rnd);
        check (q->undo() && q->getCurrentProgram() >= 0 && roundToInt (q->apvts.getRawParameterValue ("aType")->load()) == 7, "UNDO brings the old patch back");
    }
    {   // the state: parameters, steps and the name come back
        auto p = make (12);
        p->engine.steps[3].note = 7; p->engine.steps[5].on = false; p->engine.steps[9].accent = true; p->engine.steps[2].mod = -0.5f;
        set (*p, "cutoff", 0.123f);
        MemoryBlock mb; p->getStateInformation (mb);
        auto q = make (0);
        q->setStateInformation (mb.getData(), (int) mb.getSize());
        check (q->engine.steps[3].note.load() == 7 && ! q->engine.steps[5].on.load() && q->engine.steps[9].accent.load() && std::abs (q->engine.steps[2].mod.load() + 0.5f) < 0.01f,
               "the sequencer steps come back with the state");
        check (std::abs (q->apvts.getRawParameterValue ("cutoff")->load() - 0.123f) < 0.002f && q->getCurrentProgram() == 12, "the parameters and the preset come back");
    }

    std::printf ("\n%s\n", failures == 0 ? "ALL FAT CHECKS PASSED" : (String (failures) + " FAILED").toRawUTF8());
    return failures == 0 ? 0 : 1;
}
