// GrainDemo: runs a WAV through Grain-Cat with chosen presets; writes <prefix>_<idx>.wav and checks NaN / peak / rms.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    if (argc < 3) { std::cout << "GrainDemo in.wav prefix [presets]\n"; return 1; }
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (File (argv[1])));
    if (! rd) return 1;
    const double sr = rd->sampleRate; const int block = 512;
    AudioBuffer<float> src (2, (int) rd->lengthInSamples);
    rd->read (&src, 0, src.getNumSamples(), 0, true, true);
    std::unique_ptr<AudioProcessor> p (createPluginFilter());
    Array<int> list;
    for (auto& s : StringArray::fromTokens (argc > 3 ? argv[3] : "", ",", "")) if (s.isNotEmpty()) list.add (s.getIntValue());
    if (list.isEmpty()) for (int i = 0; i < p->getNumPrograms(); ++i) list.add (i);
    int fails = 0;
    for (int idx : list)
    {
        p->setCurrentProgram (idx);
        p->setPlayConfigDetails (2, 2, sr, block);
        p->prepareToPlay (sr, block);
        const int total = src.getNumSamples() + (int) (sr * 2);
        AudioBuffer<float> out (2, total), buf (2, block);
        float peak = 0; double ss = 0; bool bad = false;
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = jmin (block, total - pos);
            buf.setSize (2, n, false, false, true); buf.clear();
            for (int c = 0; c < 2; ++c) if (pos < src.getNumSamples()) buf.copyFrom (c, 0, src, c, pos, jmin (n, src.getNumSamples() - pos));
            // a slow chord progression on the keys (only heard by presets with KEYS on): Am, F, C, G, 2 s each, 0.4 s gap
            MidiBuffer m;
            static const int chords[4][3] { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
            const int step = (int) (2.0 * sr);
            for (int i = 0; i < n; ++i)
            {
                const int t = pos + i, c = (t / step) % 4, prev = (c + 3) % 4;
                if (t % step == 0) { for (int k = 0; k < 3; ++k) m.addEvent (MidiMessage::noteOff (1, chords[prev][k]), i);
                                     for (int k = 0; k < 3; ++k) m.addEvent (MidiMessage::noteOn (1, chords[c][k], (uint8) 100), i); }
                if (t % step == (int) (1.6 * sr)) for (int k = 0; k < 3; ++k) m.addEvent (MidiMessage::noteOff (1, chords[c][k]), i);
            }
            p->processBlock (buf, m);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
            { const float v = buf.getSample (c, i); if (! std::isfinite (v)) bad = true; peak = jmax (peak, std::abs (v)); ss += v * v; out.setSample (c, pos + i, v); }
        }
        const double rms = std::sqrt (ss / (2.0 * total));
        const bool ok = ! bad && peak <= 1.0f && rms > 0.005;
        if (! ok) ++fails;
        std::cout << (ok ? "OK   " : "FAIL ") << idx << " " << p->getProgramName (idx) << "  peak " << peak << "  rms " << rms << "\n";
        File f (String (argv[2]) + "_" + String (idx) + ".wav"); f.deleteFile();
        WavAudioFormat wav;
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<AudioFormatWriter> w { wav.createWriterFor (os.release(), sr, 2, 16, {}, 0) }) w->writeFromAudioSampleBuffer (out, 0, total);
    }
    return fails;
}
