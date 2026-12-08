// GrainSampleCheck: a sample loaded into Grain-Cat plays with silence on the input, comes back with the project, and LIVE INPUT clears it.
#include <juce_audio_processors/juce_audio_processors.h>
#include "../effects/GrainCat/Source/PluginProcessor.h"
#include <iostream>
using namespace juce;

static float rmsOf (GrainCatProcessor& p, double secs)
{
    AudioBuffer<float> b (2, 512); double ss = 0; int n = 0;
    for (int k = 0; k < (int) (secs * 48000 / 512); ++k)
    {
        b.clear(); MidiBuffer m; p.processBlock (b, m);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const float v = b.getSample (c, i); if (! std::isfinite (v)) return -1; ss += v * v; ++n; }
    }
    return (float) std::sqrt (ss / n);
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    int fails = 0;
    auto check = [&] (bool ok, const String& what) { std::cout << (ok ? "ok   " : "FAIL ") << what << "\n"; if (! ok) ++fails; };
    GrainCatProcessor p;
    p.setPlayConfigDetails (2, 2, 48000, 512); p.prepareToPlay (48000, 512);
    check (rmsOf (p, 2) < 1e-4f, "silence in, silence out (no sample)");
    check (p.loadSampleFile (File (argv[1])), "loads " + File (argv[1]).getFileName());
    const float a = rmsOf (p, 4);
    check (a > 0.01f, "the sample plays with silence on the input (rms " + String (a, 3) + ")");
    MemoryBlock st; p.getStateInformation (st);
    GrainCatProcessor q;
    q.setPlayConfigDetails (2, 2, 44100, 256); q.prepareToPlay (44100, 256);
    q.setStateInformation (st.getData(), (int) st.getSize());
    check (q.sampleName() == File (argv[1]).getFileName(), "the project remembers the sample");
    check (rmsOf (q, 4) > 0.01f, "and plays it again after reopening (at 44.1 kHz)");
    p.clearSampleFile();
    rmsOf (p, 3);
    check (rmsOf (p, 2) < 1e-3f, "LIVE INPUT: the sample is gone, silence in = silence out");
    check (! p.loadSampleFile (File ("/nonexistent.wav")), "a missing file is refused");
    std::cout << (fails ? "GRAIN SAMPLE CHECK FAILED\n" : "GRAIN SAMPLE CHECK PASSED\n");
    return fails;
}
