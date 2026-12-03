// PrismDemo: plays every factory preset of Prism-Cat (or the ones listed in PRISM_DEMO=1,6,...) through the real processor
// with a short chord progression and writes one WAV, plus checks: no NaN, no peak over 1.0, no click between blocks.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include "../instruments/PrismCat/Source/PluginProcessor.h"
using namespace juce;
AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const String out = argc > 1 ? argv[1] : "prism-demo.wav";
    const double sr = 48000.0; const int block = 256;
    std::unique_ptr<AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (0, 2, sr, block);
    p->prepareToPlay (sr, block);

    Array<int> list;
    for (auto& s : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("PRISM_DEMO", ""), ",", "")) if (s.isNotEmpty()) list.add (s.getIntValue());
    if (list.isEmpty()) for (int i = 0; i < p->getNumPrograms(); ++i) list.add (i);
    const double secsPer = SystemStats::getEnvironmentVariable ("PRISM_SECS", "7").getDoubleValue();

    // Am - F - C - G (one bar each at 2 s), a melody note on top
    const int chords[4][4] { { 57, 60, 64, 69 }, { 53, 57, 60, 65 }, { 48, 55, 60, 64 }, { 55, 59, 62, 67 } };
    AudioBuffer<float> all (2, (int) (sr * secsPer * list.size()) + 10);
    all.clear();
    int writePos = 0, fails = 0;
    float peakAll = 0;
    for (int idx : list)
    {
        p->setCurrentProgram (idx);
        const bool bass = String (p->getProgramName (idx)).containsIgnoreCase ("Bass") || String (p->getProgramName (idx)).containsIgnoreCase ("Sub");
        const int total = (int) (sr * secsPer);
        float peak = 0, prevL = 0; bool bad = false; float maxJump = 0; double sumSq = 0; long cnt = 0; long hot = 0;
        AudioBuffer<float> buf (2, block);
        for (int pos = 0; pos < total; pos += block)
        {
            MidiBuffer midi;
            const double t0 = pos / sr, t1 = (pos + block) / sr;
            const double playFor = secsPer - 2.0;                 // the last 2 s = the tail
            if (SystemStats::getEnvironmentVariable ("PRISM_BIG", "").isNotEmpty())
            {
                // the worst case: an 8-note chord, hard, twice, with the pedal down
                const int notes[] { 36, 43, 48, 55, 60, 64, 67, 72 };
                if (pos == 0) midi.addEvent (MidiMessage::controllerEvent (1, 64, 127), 0);
                for (double at : { 0.0, 1.5 })
                    for (int k = 0; k < 8; ++k)
                        if (at >= t0 && at < t1) midi.addEvent (MidiMessage::noteOn (1, notes[k], (uint8) 120), (int) ((at - t0) * sr));
                const double up = secsPer - 2.5;
                if (up >= t0 && up < t1) for (int k = 0; k < 8; ++k) midi.addEvent (MidiMessage::noteOff (1, notes[k]), (int) ((up - t0) * sr));
                if (up >= t0 && up < t1) midi.addEvent (MidiMessage::controllerEvent (1, 64, 0), (int) ((up - t0) * sr));
            }
            else if (SystemStats::getEnvironmentVariable ("PRISM_AMBIENT", "").isNotEmpty())
            {
                // ambient: an open fifth chord held, one note added later, all let go 2.5 s before the end
                const double hold = secsPer - 2.5;
                const int notes[] { 45, 52, 59, 64 };
                const double at[] { 0.0, 0.15, 0.4, hold * 0.45 };
                for (int k = 0; k < 4; ++k)
                {
                    if (at[k] >= t0 && at[k] < t1) midi.addEvent (MidiMessage::noteOn (1, notes[k], (uint8) (70 + k * 8)), (int) ((at[k] - t0) * sr));
                    if (hold >= t0 && hold < t1) midi.addEvent (MidiMessage::noteOff (1, notes[k]), (int) ((hold - t0) * sr));
                }
            }
            else if (SystemStats::getEnvironmentVariable ("PRISM_MELODY", "").isNotEmpty())
            {
                // the prototype's melody: A minor pentatonic in eighths at 100 bpm, single notes, a slightly human timing
                static const int pent[] { 57, 60, 62, 64, 67, 69, 72, 74 };
                static const int line[] { 0, 2, 4, 5, 4, 2, 3, 1, 0, 2, 4, 7, 6, 4, 5, 3 };
                const double eighth = 60.0 / 100.0 / 2.0;
                for (int k = 0; k < 16; ++k)
                {
                    const double on = k * eighth + 0.004 * std::sin (k * 2.3), off = on + eighth * 0.9;
                    const int note = pent[line[k]];
                    if (on >= t0 && on < t1)  midi.addEvent (MidiMessage::noteOn (1, note, (uint8) (85 + (k * 37) % 40)), (int) ((on - t0) * sr));
                    if (off >= t0 && off < t1) midi.addEvent (MidiMessage::noteOff (1, note), (int) ((off - t0) * sr));
                }
            }
            else if (SystemStats::getEnvironmentVariable ("PRISM_FLOOD", "").isNotEmpty())
            {
                // 40 fast notes with the sustain pedal down: forces voice stealing
                if (pos == 0) midi.addEvent (MidiMessage::controllerEvent (1, 64, 127), 0);
                for (int k = 0; k < 40; ++k)
                {
                    const double on = k * 0.08;
                    if (on >= t0 && on < t1) midi.addEvent (MidiMessage::noteOn (1, 48 + (k * 7) % 36, (uint8) 100), (int) ((on - t0) * sr));
                    if (on + 0.05 >= t0 && on + 0.05 < t1) midi.addEvent (MidiMessage::noteOff (1, 48 + (k * 7) % 36), (int) ((on + 0.05 - t0) * sr));
                }
            }
            else
            for (int c = 0; c < 4; ++c)
            {
                const double on = c * playFor / 4.0, off = on + playFor / 4.0 * 0.92;
                for (int n = 0; n < (bass ? 1 : 4); ++n)
                {
                    const int note = bass ? chords[c][0] - 12 : chords[c][n];
                    if (on >= t0 && on < t1)  midi.addEvent (MidiMessage::noteOn (1, note, (uint8) (90 + n * 6)), (int) ((on - t0) * sr));
                    if (off >= t0 && off < t1) midi.addEvent (MidiMessage::noteOff (1, note), (int) ((off - t0) * sr));
                }
            }
            p->processBlock (buf, midi);
            const int n = jmin (block, total - pos);
            for (int i = 0; i < n; ++i)
            {
                const float l = buf.getSample (0, i), r = buf.getSample (1, i);
                if (! std::isfinite (l) || ! std::isfinite (r)) bad = true;
                peak = jmax (peak, std::abs (l), std::abs (r));
                if (std::abs (l) > 0.8f || std::abs (r) > 0.8f) ++hot;
                maxJump = jmax (maxJump, std::abs (l - prevL)); prevL = l;
                if (pos < (int) (sr * (secsPer - 2.0))) { sumSq += 0.5 * (l * l + r * r); ++cnt; }
            }
            for (int ch = 0; ch < 2; ++ch) all.copyFrom (ch, writePos + pos, buf, ch, 0, n);
        }
        // a smooth fade over the last 0.25 s, so presets never butt against each other in the demo file
        {
            const int fade = (int) (sr * 0.25);
            for (int i = 0; i < fade; ++i)
            {
                const float gfade = 1.0f - (float) i / (float) fade;
                for (int ch = 0; ch < 2; ++ch) all.setSample (ch, writePos + total - fade + i, all.getSample (ch, writePos + total - fade + i) * gfade * gfade);
            }
        }
        // silence between presets
        MidiBuffer off; off.addEvent (MidiMessage::allNotesOff (1), 0);
        AudioBuffer<float> b2 (2, block);
        for (int i = 0; i < 200; ++i) { p->processBlock (b2, off); off.clear(); }
        writePos += total;
        peakAll = jmax (peakAll, peak);
        const bool ok = ! bad && peak <= 1.0f && maxJump < 0.9f;
        if (! ok) ++fails;
        if (auto* pc = dynamic_cast<PrismCatProcessor*> (p.get()))
            std::cout << "      swaps while ringing " << pc->engine.modelSwapsWhileRinging.exchange (0) << ", steals " << pc->engine.steals.exchange (0) << "\n";
        std::cout << (ok ? "ok   " : "FAIL ") << String (p->getProgramName (idx)).paddedRight (' ', 18) << " peak " << String (peak, 3) << "  jump " << String (maxJump, 3) << "  ceiling " << String (100.0 * hot / jmax (1L, (long) total), 2) << "%  rmsdb " << String (Decibels::gainToDecibels ((float) std::sqrt (sumSq / jmax (1L, cnt))), 1) << (bad ? "  NaN!" : "") << "\n";
    }
    all.setSize (2, writePos, true);
    WavAudioFormat wav;
    File f (File::getCurrentWorkingDirectory().getChildFile (out));
    f.deleteFile();
    if (auto w = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (new FileOutputStream (f), sr, 2, 24, {}, 0)))
        w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
    std::cout << (fails == 0 ? "PRISM DEMO OK" : "PRISM DEMO FAILED") << "  peak " << peakAll << "  -> " << f.getFullPathName() << "\n";
    return fails == 0 ? 0 : 1;
}
