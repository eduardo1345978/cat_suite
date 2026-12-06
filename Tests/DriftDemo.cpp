// DriftDemo: runs Drift-Cat's presets with no keys (the generator plays) and writes one WAV per preset,
// plus checks: no NaN, peak <= 1.0, the largest sample-to-sample jump, rms.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const String prefix = argc > 1 ? argv[1] : "drift";
    const double sr = 48000.0; const int block = 512;
    const double secs = SystemStats::getEnvironmentVariable ("DRIFT_SECS", "26").getDoubleValue();
    std::unique_ptr<AudioProcessor> p (createPluginFilter());
    Array<int> list;
    for (auto& s : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("DRIFT_DEMO", ""), ",", "")) if (s.isNotEmpty()) list.add (s.getIntValue());
    if (list.isEmpty()) for (int i = 0; i < p->getNumPrograms(); ++i) list.add (i);
    int fails = 0;
    for (int idx : list)
    {
        p->setCurrentProgram (idx);
        p->setPlayConfigDetails (0, 2, sr, block);
        p->prepareToPlay (sr, block);
        const int total = (int) (sr * secs);
        AudioBuffer<float> all (2, total), buf (2, block);
        float peak = 0, prevL = 0, jump = 0; double sumSq = 0; long cnt = 0; bool bad = false;
        for (int pos = 0; pos < total; pos += block)
        {
            MidiBuffer midi;
            p->processBlock (buf, midi);
            const int n = jmin (block, total - pos);
            for (int i = 0; i < n; ++i)
            {
                const float l = buf.getSample (0, i), r = buf.getSample (1, i);
                if (! std::isfinite (l) || ! std::isfinite (r)) bad = true;
                peak = jmax (peak, std::abs (l), std::abs (r));
                jump = jmax (jump, std::abs (l - prevL)); prevL = l;
                if (pos > sr * 4) { sumSq += 0.5 * (l * l + r * r); ++cnt; }
            }
            for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, pos, buf, ch, 0, n);
        }
        const bool ok = ! bad && peak <= 1.0f;
        if (! ok) ++fails;
        std::cout << (ok ? "ok   " : "FAIL ") << String (p->getProgramName (idx)).paddedRight (' ', 18) << " peak " << String (peak, 3)
                  << "  jump " << String (jump, 3) << "  rmsdb " << String (Decibels::gainToDecibels ((float) std::sqrt (sumSq / jmax (1L, cnt))), 1) << "\n";
        WavAudioFormat wav;
        File f (File::getCurrentWorkingDirectory().getChildFile (prefix + "_" + String (idx) + ".wav"));
        f.deleteFile();
        if (auto w = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (new FileOutputStream (f), sr, 2, 24, {}, 0)))
            w->writeFromAudioSampleBuffer (all, 0, total);
    }
    std::cout << (fails == 0 ? "DRIFT DEMO OK" : "DRIFT DEMO FAILED") << "\n";
    return fails == 0 ? 0 : 1;
}
