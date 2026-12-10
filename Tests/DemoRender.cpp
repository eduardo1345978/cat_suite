// DemoRender: a short demo of one Cat as a .wav, the way it would sound in a DAW.
//   DemoRender out.wav inst  plugin.vst3 [preset]                 - plays a little piece (Am F C G + melody)
//   DemoRender out.wav fx    plugin.vst3 [preset] input.wav       - runs a recording through it
//   DemoRender out.wav midi  plugin.vst3 [preset] synth.vst3 [synthPreset]  - its MIDI played on a synth
//   DemoRender out.wav drums plugin.vst3 [preset]                 - its MIDI played on a little drum kit
// [preset] is part of a preset name ("" = the default). 120 bpm, the host plays from bar 1, 9 s + a short tail.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
using namespace juce;

struct Head : AudioPlayHead
{
    double sr = 48000, bpm = 120; int64 pos = 0;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setIsPlaying (true); p.setTimeInSamples (pos);
        p.setTimeInSeconds (pos / sr); p.setPpqPosition (pos / sr * bpm / 60.0);
        p.setPpqPositionOfLastBarStart (std::floor (pos / sr * bpm / 60.0 / 4.0) * 4.0);
        p.setTimeSignature (TimeSignature { 4, 4 }); return p;
    }
};

static std::unique_ptr<AudioPluginInstance> load (const String& path, const String& preset, double sr, int bs)
{
    static VST3PluginFormat fmt;
    OwnedArray<PluginDescription> t; fmt.findAllTypesForFile (t, path);
    if (t.isEmpty()) return {};
    String err; auto p = fmt.createInstanceFromDescription (*t[0], sr, bs, err);
    if (! p) return {};
    if (preset.isNotEmpty())
        for (int i = 0; i < p->getNumPrograms(); ++i)
            if (p->getProgramName (i).containsIgnoreCase (preset)) { p->setCurrentProgram (i); break; }
    MessageManager::getInstance()->runDispatchLoopUntil (50);
    return p;
}

// a tiny drum kit for MIDI drum Cats: kick 35/36, snare 38/40, clap 39, hats 42/44/46, toms, rim, cymbals
struct Kit
{
    struct Hit { int note; float vel; double t; };
    std::vector<Hit> hits; Random r { 3 };
    void trigger (int note, float vel) { hits.push_back ({ note, vel, 0.0 }); }
    void render (float* l, float* rr, int n, double sr)
    {
        for (int i = 0; i < n; ++i)
        {
            float s = 0;
            for (auto& h : hits)
            {
                const double t = h.t; h.t += 1.0 / sr;
                const int k = h.note;
                float v = 0;
                if (k == 35 || k == 36) v = (float) std::sin (2 * MathConstants<double>::pi * (50 + 120 * std::exp (-t * 30)) * t) * (float) std::exp (-t * 7);
                else if (k == 38 || k == 40 || k == 37) v = (0.6f * (r.nextFloat() * 2 - 1) + 0.4f * (float) std::sin (2 * MathConstants<double>::pi * 190 * t)) * (float) std::exp (-t * 18);
                else if (k == 39) v = (r.nextFloat() * 2 - 1) * (float) (std::exp (-t * 25) + 0.4 * std::exp (-std::abs (t - 0.012) * 300));
                else if (k == 42 || k == 44) v = 0.45f * (r.nextFloat() * 2 - 1) * (float) std::exp (-t * 60);
                else if (k == 46 || k == 49 || k == 51 || k == 57) v = 0.35f * (r.nextFloat() * 2 - 1) * (float) std::exp (-t * 9);
                else v = (float) std::sin (2 * MathConstants<double>::pi * (90 + (k - 41) * 18) * t) * (float) std::exp (-t * 10);
                s += v * h.vel;
            }
            l[i] += 0.5f * s; rr[i] += 0.5f * s;
        }
        hits.erase (std::remove_if (hits.begin(), hits.end(), [] (const Hit& h) { return h.t > 1.5; }), hits.end());
    }
};

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    if (argc < 4) { std::cout << "see the top of DemoRender.cpp\n"; return 1; }
    const File out (argv[1]); const String mode (argv[2]);
    const double sr = 48000; const int bs = 512;
    auto p = load (argv[3], argc > 4 ? argv[4] : "", sr, bs);
    if (! p) { std::cout << "cannot load " << argv[3] << "\n"; return 1; }
    std::unique_ptr<AudioPluginInstance> synth;
    if (mode == "midi" && argc > 5) synth = load (argv[5], argc > 6 ? argv[6] : "", sr, bs);
    AudioBuffer<float> input;
    if (mode == "fx" && argc > 5)
    {
        AudioFormatManager fm; fm.registerBasicFormats();
        if (std::unique_ptr<AudioFormatReader> rd { fm.createReaderFor (File (argv[5])) }) { input.setSize (2, (int) rd->lengthInSamples); rd->read (&input, 0, input.getNumSamples(), 0, true, true); }
    }
    Head head; head.sr = sr;
    for (auto* q : { p.get(), synth.get() }) if (q) { q->setPlayHead (&head); q->setPlayConfigDetails (q->getTotalNumInputChannels(), jmax (2, q->getTotalNumOutputChannels()), sr, bs); q->prepareToPlay (sr, bs); }
    const int total = (int) (sr * 10.5), notesEnd = (int) (sr * 9.0);
    AudioBuffer<float> mix (2, total); mix.clear();
    static const int chords[4][4] { { 45, 57, 60, 64 }, { 41, 57, 60, 65 }, { 48, 55, 60, 64 }, { 43, 55, 59, 62 } };
    static const int mel[] { 76, 72, 74, 69, 72, 76, 79, 74, 81, 79, 76, 74, 72, 74, 76, 69, 72, 71 };
    const bool playNotes = mode != "fx";
    int heldMel = -1; Kit kit;
    const int maxCh = jmax (2, jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()));
    for (int pos = 0; pos < total; pos += bs)
    {
        const int n = jmin (bs, total - pos);
        head.pos = pos;
        AudioBuffer<float> buf (maxCh, n); buf.clear();
        if (input.getNumSamples() > 0) for (int c = 0; c < 2 && c < maxCh; ++c) if (pos < input.getNumSamples()) buf.copyFrom (c, 0, input, c, pos, jmin (n, input.getNumSamples() - pos));
        MidiBuffer m;
        if (playNotes)
            for (int i = 0; i < n; ++i)
            {
                const int t = pos + i, chordLen = (int) (2.0 * sr), half = (int) (0.5 * sr);
                if (t % chordLen == 0)
                {
                    const int c = (t / chordLen) % 4, prev = (c + 3) % 4;
                    if (t > 0) for (int k : chords[prev]) m.addEvent (MidiMessage::noteOff (1, k), i);
                    if (t < notesEnd) for (int k : chords[c]) m.addEvent (MidiMessage::noteOn (1, k, (uint8) 85), i);
                }
                if (mode == "inst" && t % half == 0)
                {
                    if (heldMel >= 0) m.addEvent (MidiMessage::noteOff (1, heldMel), i);
                    heldMel = t < notesEnd - half ? mel[(t / half) % 18] : -1;
                    if (heldMel >= 0) m.addEvent (MidiMessage::noteOn (1, heldMel, (uint8) (80 + (t / half) % 3 * 12)), i);
                }
                if (t == notesEnd) m.addEvent (MidiMessage::allNotesOff (1), i);
            }
        p->processBlock (buf, m);
        AudioBuffer<float> sound (2, n); sound.clear();
        if (mode == "midi" || mode == "drums")
        {
            if (synth) { AudioBuffer<float> sb (jmax (2, synth->getTotalNumOutputChannels()), n); sb.clear(); synth->processBlock (sb, m); for (int c = 0; c < 2; ++c) sound.copyFrom (c, 0, sb, c, 0, n); }
            else
            {
                int at = 0;
                for (const auto e : m)
                {
                    const auto msg = e.getMessage();
                    kit.render (sound.getWritePointer (0) + at, sound.getWritePointer (1) + at, e.samplePosition - at, sr); at = e.samplePosition;
                    if (msg.isNoteOn()) kit.trigger (msg.getNoteNumber(), msg.getFloatVelocity());
                }
                kit.render (sound.getWritePointer (0) + at, sound.getWritePointer (1) + at, n - at, sr);
            }
        }
        else for (int c = 0; c < 2; ++c) sound.copyFrom (c, 0, buf, jmin (c, buf.getNumChannels() - 1), 0, n);
        for (int c = 0; c < 2; ++c) mix.copyFrom (c, pos, sound, c, 0, n);
    }
    // a gentle fade at the very end and a sensible level (peak at -1 dB)
    mix.applyGainRamp (0, (int) (sr * 9.5), (int) (sr * 1.0), 1.0f, 0.0f);
    mix.applyGainRamp (1, (int) (sr * 9.5), (int) (sr * 1.0), 1.0f, 0.0f);
    const float peak = mix.getMagnitude (0, total);
    if (peak > 1.0e-4f) mix.applyGain (0.89f / peak);
    out.deleteFile();
    WavAudioFormat wav;
    if (auto os = out.createOutputStream())
        if (std::unique_ptr<AudioFormatWriter> w { wav.createWriterFor (os.release(), sr, 2, 16, {}, 0) }) w->writeFromAudioSampleBuffer (mix, 0, total);
    std::cout << out.getFileName() << "  peak before levelling " << peak << (peak < 1.0e-4f ? "  SILENT" : "") << "\n";
    return peak < 1.0e-4f ? 2 : 0;
}
