// SuiteCheck: loads every Cat as a real VST3 (like Cubase does) and checks what a DAW does to a plug-in:
// sample rates 44.1 / 48 / 96 kHz, odd and changing block sizes, every preset, state save + reload,
// silence after the notes stop, the output level and the CPU cost. Usage: SuiteCheck a.vst3 b.vst3 ...
#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>
#include <chrono>
using namespace juce;

struct CatResult { String name; int problems = 0, warnings = 0; StringArray notes; };

static void note (CatResult& r, bool problem, const String& s) { (problem ? r.problems : r.warnings)++; r.notes.add ((problem ? "PROBLEM " : "warn    ") + s); }

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    VST3PluginFormat fmt;
    int totalProblems = 0;
    for (int a = 1; a < argc; ++a)
    {
        CatResult res; res.name = File (argv[a]).getFileNameWithoutExtension();
        OwnedArray<PluginDescription> types;
        fmt.findAllTypesForFile (types, argv[a]);
        if (types.isEmpty()) { std::cout << res.name << ": could not scan\n"; ++totalProblems; continue; }
        String err;
        auto p = fmt.createInstanceFromDescription (*types[0], 48000.0, 512, err);
        if (! p) { std::cout << res.name << ": could not load: " << err << "\n"; ++totalProblems; continue; }
        const bool synth = types[0]->isInstrument;
        const int outs = jmax (2, p->getTotalNumOutputChannels()), ins = p->getTotalNumInputChannels();
        Random rnd (42);

        // runs `seconds` with notes held for `noteSecs` (and input noise/tone for effects for `noteSecs`), returns peak / tail rms
        struct Run { float peak = 0, tail = 0, rms = 0; bool finite = true; double cpu = 0; };
        auto run = [&] (double sr, double seconds, double noteSecs, bool randomBlocks)
        {
            Run o;
            const int maxBlock = 1024;
            p->setPlayConfigDetails (ins, outs, sr, maxBlock);
            p->prepareToPlay (sr, maxBlock);
            const int total = (int) (sr * seconds), noteEnd = (int) (sr * noteSecs), tailFrom = (int) (sr * (seconds - 1.0));
            AudioBuffer<float> buf (jmax (ins, outs), maxBlock);
            double ss = 0, tss = 0; int tn = 0, n0 = 0;
            const int chord[] { 48, 55, 60, 64, 67 };
            double spent = 0;
            for (int pos = 0; pos < total;)
            {
                const int n = randomBlocks ? jmin (total - pos, 1 + rnd.nextInt (maxBlock)) : jmin (512, total - pos);
                buf.setSize (buf.getNumChannels(), n, false, false, true);
                buf.clear();
                if (ins > 0 && pos < noteEnd)
                    for (int c = 0; c < ins; ++c) for (int i = 0; i < n; ++i)
                        buf.setSample (c, i, 0.25f * std::sin ((float) (pos + i) * 0.0314f) + 0.05f * (rnd.nextFloat() - 0.5f));
                MidiBuffer m;
                if (pos == 0) for (int k : chord) m.addEvent (MidiMessage::noteOn (1, k, (uint8) 100), 0);
                if (pos <= noteEnd && pos + n > noteEnd) for (int k : chord) m.addEvent (MidiMessage::noteOff (1, k), noteEnd - pos);
                const auto t0 = std::chrono::steady_clock::now();
                p->processBlock (buf, m);
                spent += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
                for (int c = 0; c < outs && c < buf.getNumChannels(); ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        const float v = buf.getSample (c, i);
                        if (! std::isfinite (v)) { o.finite = false; continue; }
                        o.peak = jmax (o.peak, std::abs (v)); ss += v * v; ++n0;
                        if (pos + i >= tailFrom) { tss += v * v; ++tn; }
                    }
                pos += n;
            }
            p->releaseResources();
            o.rms = (float) std::sqrt (ss / jmax (1, n0)); o.tail = (float) std::sqrt (tss / jmax (1, tn));
            o.cpu = 100.0 * spent / seconds;
            return o;
        };

        const bool stateOnly = SystemStats::getEnvironmentVariable ("SUITE_STATE_ONLY", {}).isNotEmpty()
                            || SystemStats::getEnvironmentVariable ("SUITE_MODWHEEL", {}).isNotEmpty();
        // PITCH BEND: a held note with the wheel up must sound higher (zero crossings per second up by about 12 %)
        if (SystemStats::getEnvironmentVariable ("SUITE_BEND", {}).isNotEmpty() && types[0]->isInstrument)
        {
            auto crossings = [&] (int bendValue)
            {
                p->setPlayConfigDetails (ins, outs, 48000.0, 512); p->prepareToPlay (48000.0, 512);
                AudioBuffer<float> buf (jmax (2, outs), 512); int zc = 0; float last = 0.0f;
                for (int b = 0; b < 300; ++b)
                {
                    buf.clear(); MidiBuffer m;
                    if (b == 0) { m.addEvent (MidiMessage::pitchWheel (1, bendValue), 0); m.addEvent (MidiMessage::noteOn (1, 57, (uint8) 100), 0); }
                    p->processBlock (buf, m);
                    if (b > 100) for (int i = 0; i < 512; ++i) { const float v = buf.getSample (0, i); if ((v > 0.0f) != (last > 0.0f)) ++zc; last = v; }
                }
                MidiBuffer off; off.addEvent (MidiMessage::allNotesOff (1), 0); p->processBlock (buf, off);
                p->releaseResources();
                return zc;
            };
            const int a = crossings (8192), b = crossings (16383);
            std::cout << "BEND\t" << res.name << "\t" << a << " -> " << b << "  ratio " << String (a > 0 ? (double) b / a : 0.0, 3) << "\n";
        }
        // MOD WHEEL: CC 1 must either move one of the Cat's knobs or (MIDI Cats) reach the synth after it
        if (SystemStats::getEnvironmentVariable ("SUITE_MODWHEEL", {}).isNotEmpty())
        {
            p->setPlayConfigDetails (ins, outs, 48000.0, 512); p->prepareToPlay (48000.0, 512);
            StringArray before; for (auto* prm : p->getParameters()) before.add (prm->getCurrentValueAsText());
            bool passed = false;
            for (int round = 0; round < 3; ++round)
            {
                AudioBuffer<float> buf (jmax (2, jmax (ins, outs)), 512); buf.clear();
                MidiBuffer m; m.addEvent (MidiMessage::controllerEvent (1, 1, round == 0 ? 127 : round == 1 ? 0 : 50), 0);
                p->processBlock (buf, m);
                for (const auto e : m) if (e.getMessage().isControllerOfType (1)) passed = true;
                MessageManager::getInstance()->runDispatchLoopUntil (120);
            }
            int moved = 0; String which;
            for (int k = 0; k < before.size(); ++k)
            {
                auto* prm = p->getParameters()[k];
                const auto nm = prm->getName (40);
                if (nm.startsWith ("MIDI CC") || nm == "Bypass") continue;
                if (prm->getCurrentValueAsText() != before[k]) { ++moved; which += nm + " "; }
            }
            p->releaseResources();
            std::cout << "MODWHEEL\t" << res.name << "\t" << (moved ? "moves: " + which : String()) << (passed ? " passes CC1 on" : "") << "\n";
            if (moved == 0 && ! passed && ! types[0]->isInstrument) note (res, true, "the mod wheel does nothing");
        }
        // 1) sample rates and odd block sizes
        if (! stateOnly) for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            auto o = run (sr, 3.0, 1.5, true);
            if (! o.finite) note (res, true, "NaN/inf at " + String (sr / 1000.0, 1) + " kHz with random block sizes");
        }
        // 2) every preset: level, silence afterwards, CPU
        const int progs = stateOnly ? 0 : jmax (1, p->getNumPrograms());
        double worstCpu = 0; String worstCpuName;
        for (int i = 0; i < progs; ++i)
        {
            if (p->getNumPrograms() > 0) p->setCurrentProgram (i);
            const String pn = p->getNumPrograms() > 0 ? p->getProgramName (i) : String ("default");
            auto o = run (48000.0, 9.0, 2.0, false);
            if (! o.finite) note (res, true, "preset '" + pn + "': NaN/inf");
            else if (o.peak > 1.0f) note (res, o.peak > 1.5f, "preset '" + pn + "': peak " + String (o.peak, 2) + " (above 0 dB)");
            if (o.tail > 0.003f) note (res, false, "preset '" + pn + "': still sounds 6 s after the notes/input stopped (rms " + String (o.tail, 4) + ")");
            if (SystemStats::getEnvironmentVariable ("SUITE_LEVELS", {}).isNotEmpty())
                std::cout << "LEVEL\t" << res.name << "\t" << pn << "\t" << String (Decibels::gainToDecibels (o.rms, -120.0f), 1) << "\t" << String (Decibels::gainToDecibels (o.peak, -120.0f), 1) << "\n";
            if (o.cpu > worstCpu) { worstCpu = o.cpu; worstCpuName = pn; }
        }
        if (worstCpu > 25.0) note (res, worstCpu > 60.0, "CPU " + String (worstCpu, 1) + " % of one core on '" + worstCpuName + "'");
        // 3) state: random parameters -> save -> scramble -> load -> same values?
        // only the plug-in's own parameters: not the 2048 "MIDI CC" helpers the VST3 wrapper adds, not the host's Bypass
        Array<AudioProcessorParameter*> params;
        for (auto* prm : p->getParameters())
        { const auto nm = prm->getName (64); if (! nm.startsWith ("MIDI CC") && nm != "Bypass" && ! nm.startsWithIgnoreCase ("Program")) params.add (prm); }
        for (auto* prm : params) if (prm->isAutomatable()) prm->setValue (rnd.nextFloat());
        MemoryBlock st; p->getStateInformation (st);
        StringArray before; for (auto* prm : params) before.add (prm->getCurrentValueAsText());
        for (auto* prm : params) prm->setValue (rnd.nextFloat());
        p->setStateInformation (st.getData(), (int) st.getSize());
        int wrong = 0; String firstWrong;
        for (int k = 0; k < before.size(); ++k)
            if (params[(int) k]->getCurrentValueAsText() != before[(int) k]) { if (wrong++ < 4) firstWrong += params[(int) k]->getName (40) + " (" + before[(int) k] + " -> " + params[(int) k]->getCurrentValueAsText() + ") "; }
        if (wrong > 0) note (res, true, "project reload: " + String (wrong) + " parameter(s) come back different (first: " + firstWrong + ")");
        // 4) automation storm: every parameter changing every block must not break the sound
        {
            p->setPlayConfigDetails (ins, outs, 48000.0, 512); p->prepareToPlay (48000.0, 512);
            AudioBuffer<float> buf (jmax (ins, outs), 512); bool bad = false;
            for (int b = 0; b < 400; ++b)
            {
                for (auto* prm : params) if (rnd.nextInt (4) == 0) prm->setValue (rnd.nextFloat());
                buf.clear(); MidiBuffer m; if (b % 50 == 0) m.addEvent (MidiMessage::noteOn (1, 48 + rnd.nextInt (24), (uint8) 100), 0);
                if (b % 50 == 25) m.addEvent (MidiMessage::allNotesOff (1), 0);
                for (int c = 0; c < ins; ++c) for (int i = 0; i < 512; ++i) buf.setSample (c, i, 0.2f * (rnd.nextFloat() - 0.5f));
                p->processBlock (buf, m);
                for (int c = 0; c < outs; ++c) for (int i = 0; i < 512; ++i) if (! std::isfinite (buf.getSample (c, i))) bad = true;
            }
            p->releaseResources();
            if (bad) note (res, true, "automating every parameter makes NaN/inf");
        }
        std::cout << "\n== " << res.name << (synth ? " (instrument)" : "") << ": " << progs << " presets, "
                  << res.problems << " problem(s), " << res.warnings << " warning(s), worst CPU " << String (worstCpu, 1) << " % (" << worstCpuName << ")\n";
        for (auto& s : res.notes) std::cout << "   " << s << "\n";
        totalProblems += res.problems;
        std::cout.flush();
    }
    std::cout << "\nSUITE: " << totalProblems << " problem(s)\n";
    return totalProblems > 0 ? 1 : 0;
}
