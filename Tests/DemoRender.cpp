// DemoRender: a short demo of one Cat as a .wav, the way it would sound in a DAW.
//   DemoRender out.wav inst  plugin.vst3 [preset]                 - plays a little piece (Am F C G + melody)
//   DemoRender out.wav fx    plugin.vst3 [preset] input.wav       - runs a recording through it
//   DemoRender out.wav midi  plugin.vst3 [preset] synth.vst3 [synthPreset]  - its MIDI played on a synth
//   DemoRender out.wav drums plugin.vst3 [preset]                 - its MIDI played on a little drum kit
//   DemoRender out.wav bass  plugin.vst3 [preset]                 - a driving bass line (D G C A roots, 8ths, octave jumps)
//   DemoRender out.wav chords plugin.vst3 [preset]                - the jazz chords held, one per bar, with the root under them
//   DemoRender out.wav jazz  plugin.vst3 [preset]                 - spicy jazz chords (Dm9 G13 Cmaj9 A7#9), Charleston rhythm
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
    Head head; head.sr = sr; head.bpm = SystemStats::getEnvironmentVariable ("DEMO_BPM", "120").getDoubleValue();
    for (auto* q : { p.get(), synth.get() }) if (q) { q->setPlayHead (&head); q->setPlayConfigDetails (q->getTotalNumInputChannels(), jmax (2, q->getTotalNumOutputChannels()), sr, bs); q->prepareToPlay (sr, bs); }
    // warm-up: some Cats (Drift's room) build their reverb on a background thread. Offline we render far faster than real time,
    // so without this pause the reverb would switch on suddenly a few seconds into the demo. Give it a real second, then start.
    for (auto* q : { p.get(), synth.get() }) if (q) { AudioBuffer<float> w (jmax (2, jmax (q->getTotalNumInputChannels(), q->getTotalNumOutputChannels())), bs); MidiBuffer none;
        for (int k = 0; k < 4; ++k) { w.clear(); q->processBlock (w, none); Thread::sleep (300); } }
    // DEMO_SECONDS: a longer render (for whole pieces); the notes stop 1.5 s before the end so the tails ring out
    const double demoSecs = jmax (2.0, SystemStats::getEnvironmentVariable ("DEMO_SECONDS", "10.5").getDoubleValue());
    const int total = (int) (sr * demoSecs), notesEnd = (int) (sr * (demoSecs - 1.5));
    AudioBuffer<float> mix (2, total); mix.clear();
    // neo-soul in A minor: Fmaj9 - Em9 - Dm9 - E7#9 (bass note + four-note voicing); the E7#9 pulls back to the start
    static const int chords[4][5] { { 41, 57, 60, 64, 67 }, { 40, 55, 59, 62, 66 }, { 38, 53, 57, 60, 64 }, { 40, 56, 62, 67, 71 } };
    // a melody that sings the colour notes of each chord (9ths and 7ths), four notes a bar
    static const int mel[16] { 79, 76, 72, 74, 78, 74, 71, 74, 76, 72, 69, 72, 71, 68, 74, 76 };
    const String notesKind = SystemStats::getEnvironmentVariable ("DEMO_NOTES", "");
    const bool playNotes = notesKind.isEmpty() && mode != "fx" && mode != "bass" && mode != "jazz";
    // DEMO_NOTES: one simple thing at a time. melody = a slow A-minor pentatonic line, pad = soft 3-note chords held 2.25 s
    // (Fmaj7 Em7 Dm7 E7, no bass), roots = one held note per chord (F E D E), none = nothing (Cats that play by themselves)
    // a fuller singing line: two notes a second, legato, phrases that rise and answer (A minor, over Fmaj7 Em7 Dm7 E7)
    static const int simpleMel[18] { 69, 72, 76, 79, 77, 76, 72, 74,  71, 74, 77, 76, 74, 72, 69, 71,  68, 69 };
    // full chords: the bass note an octave below + four voices
    static const int pads[4][5] { { 41, 57, 60, 64, 67 }, { 40, 55, 59, 62, 67 }, { 38, 53, 57, 60, 65 }, { 40, 56, 59, 62, 68 } };
    static const int padRoots[4] { 53, 52, 50, 52 };
    // BIG: the epic minor loop Am(add9) - Fmaj7#11 - C(add9) - G6/9, eight voices from the sub bass to the sky
    static const int big[4][8] { { 33, 45, 52, 59, 60, 64, 71, 76 }, { 29, 41, 48, 57, 64, 67, 71, 76 },
                                 { 36, 48, 55, 62, 64, 67, 74, 79 }, { 31, 43, 50, 57, 59, 64, 69, 74 } };
    int heldSimple = -1, lastPad = -1;
    static const int roots[4] { 33, 29, 36, 31 };                 // A F C G (low), under the BIG chords
    // spicy jazz voicings (left hand rootless): Dm9, G13, Cmaj9, A7#9
    static const int jazz[4][4] { { 53, 57, 60, 64 }, { 53, 57, 59, 64 }, { 52, 55, 59, 62 }, { 55, 60, 61, 67 } };
    std::vector<int> heldJazz;
    static const int line[16] { 0, 0, 12, 0, -1, 0, 12, 10, 0, 0, 12, 0, 7, 0, 12, 0 };   // -1 = rest
    int heldBass = -1;
    int heldMel = -1; Kit kit;
    const int maxCh = jmax (2, jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()));
    // DEMO_SET="id=0.2,id2=0.5" sets parameters (normalised 0..1) once; DEMO_BARS="id=a|b|c|d;id2=..." changes them every
    // 2.24 s bar, so one demo can show what the knobs do (Prism: glass, then steel, wood, stone)
    auto findParam = [&] (const String& pid) -> AudioProcessorParameter* {
        for (auto* q : p->getParameters()) { if (auto* h = dynamic_cast<AudioPluginInstance::HostedParameter*> (q)) if (h->getParameterID() == pid) return q;
            if (q->getName (64).equalsIgnoreCase (pid)) return q; }
        std::cout << "no parameter " << pid << "\n";
        return nullptr; };
    // DEMO_PROP="name=value": change a property on the root of the plug-in's own saved state (Talk-Cat: liveLyrics=the words).
    // A hosted VST3's state is JUCE binary XML ("VC2!" + size + text) whose IComponent child holds the plug-in's own state, base64.
    if (auto prop = SystemStats::getEnvironmentVariable ("DEMO_PROP", ""); prop.isNotEmpty())
    {
        auto readBin = [] (const MemoryBlock& b) -> std::unique_ptr<XmlElement> {
            const auto* d = static_cast<const uint8*> (b.getData());
            if (b.getSize() <= 8 || ByteOrder::littleEndianInt (d) != 0x21324356) return nullptr;
            return parseXML (String::fromUTF8 ((const char*) d + 8, (int) jmin ((size_t) ByteOrder::littleEndianInt (d + 4), b.getSize() - 8))); };
        MemoryBlock mb; p->getStateInformation (mb);
        if (auto outer = readBin (mb))
            if (auto* comp = outer->getChildByName ("IComponent"))
            {
                MemoryBlock inner; inner.fromBase64Encoding (comp->getAllSubText().trim());
                if (auto x = readBin (inner))
                {
                    x->setAttribute (prop.upToFirstOccurrenceOf ("=", false, false), prop.fromFirstOccurrenceOf ("=", false, false));
                    MemoryBlock out; AudioProcessor::copyXmlToBinary (*x, out);
                    comp->deleteAllTextElements(); comp->addTextElement (out.toBase64Encoding());
                    MemoryBlock all; AudioProcessor::copyXmlToBinary (*outer, all);
                    p->setStateInformation (all.getData(), (int) all.getSize());
                    std::cout << "state property set\n";
                }
            }
    }
    // (after DEMO_PROP, because loading a state resets every knob)
    // DEMO_MERGED=1: a two-in-one Cat (Shared/Source/MergedCat.h) switches its second section on
    if (SystemStats::getEnvironmentVariable ("DEMO_MERGED", "") == "1")
    {
        MemoryBlock mb; p->getStateInformation (mb);
        const auto* d = static_cast<const uint8*> (mb.getData());
        bool done = false;
        if (mb.getSize() > 8 && ByteOrder::littleEndianInt (d) == 0x21324356)
            if (auto outer = parseXML (String::fromUTF8 ((const char*) d + 8, (int) jmin ((size_t) ByteOrder::littleEndianInt (d + 4), mb.getSize() - 8))))
                if (auto* comp = outer->getChildByName ("IComponent"))
                {
                    MemoryBlock inner; inner.fromBase64Encoding (comp->getAllSubText().trim());
                    auto text = inner.toString();
                    if (text.startsWith ("CATMERGE"))
                    {
                        text = text.replaceFirstOccurrenceOf ("on=\"0\"", "on=\"1\"");
                        MemoryBlock out (text.toRawUTF8(), text.getNumBytesAsUTF8());
                        comp->deleteAllTextElements(); comp->addTextElement (out.toBase64Encoding());
                        MemoryBlock all; AudioProcessor::copyXmlToBinary (*outer, all);
                        p->setStateInformation (all.getData(), (int) all.getSize());
                        done = true; std::cout << "merged: second Cat on\n";
                    }
                }
        if (! done) std::cout << "DEMO_MERGED: not a two-in-one Cat\n";
    }
    for (auto kv : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("DEMO_SET", ""), ",", ""))
        if (auto* q = findParam (kv.upToFirstOccurrenceOf ("=", false, false).trim())) q->setValueNotifyingHost (kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    { // silence whatever the warm-up started, so the demo begins clean
        AudioBuffer<float> w (jmax (2, jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels())), bs); MidiBuffer off;
        off.addEvent (MidiMessage::allSoundOff (1), 0); off.addEvent (MidiMessage::allNotesOff (1), 0);
        for (int k = 0; k < 40; ++k) { w.clear(); p->processBlock (w, off); off.clear(); } }
    // DEMO_REPRESET=1: load the preset again after DEMO_SET (for plug-ins whose presets depend on a switch, e.g. Brute-Cat's DRUMS ONLY)
    if (SystemStats::getEnvironmentVariable ("DEMO_REPRESET", "") == "1") p->setCurrentProgram (p->getCurrentProgram());
    std::vector<std::pair<AudioProcessorParameter*, StringArray>> bars;
    for (auto kv : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("DEMO_BARS", ""), ";", ""))
        if (auto* q = findParam (kv.upToFirstOccurrenceOf ("=", false, false).trim())) bars.push_back ({ q, StringArray::fromTokens (kv.fromFirstOccurrenceOf ("=", false, false), "|", "") });
    int lastBar = -1;
    for (int pos = 0; pos < total; pos += bs)
    {
        const int n = jmin (bs, total - pos);
        { const int bar = (int) (pos / (sr * 2.24));
          if (bar != lastBar) { lastBar = bar; for (auto& [q, vals] : bars) if (vals.size() > 0) q->setValueNotifyingHost (vals[bar % vals.size()].getFloatValue()); } }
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
                    const std::vector<int> from = mode == "chords" ? std::vector<int> (jazz[prev], jazz[prev] + 4) : std::vector<int> (chords[prev], chords[prev] + 5);
                    const std::vector<int> to = mode == "chords" ? std::vector<int> (jazz[c], jazz[c] + 4) : std::vector<int> (chords[c], chords[c] + 5);
                    if (t > 0) { for (int k : from) m.addEvent (MidiMessage::noteOff (1, k), i);
                                 }
                    if (t < notesEnd) { for (int k : to) m.addEvent (MidiMessage::noteOn (1, k, (uint8) 85), i);
                                        }
                }
                if (mode == "inst" && t % half == 0)
                {
                    if (heldMel >= 0) m.addEvent (MidiMessage::noteOff (1, heldMel), i);
                    heldMel = t < notesEnd - half ? mel[(t / half) % 16] : -1;
                    if (heldMel >= 0) m.addEvent (MidiMessage::noteOn (1, heldMel, (uint8) (80 + (t / half) % 3 * 12)), i);
                }
                if (t == notesEnd) m.addEvent (MidiMessage::allNotesOff (1), i);
            }
        if (notesKind.isNotEmpty() && notesKind != "none")
            for (int i = 0; i < n; ++i)
            {
                const int t = pos + i;
                if (notesKind == "seq")
                {
                    static std::vector<std::pair<int, int>> seq;   // (start sample, pitch) ; pitch -1 = off
                    if (seq.empty())
                    {
                        const double beat = 60.0 / SystemStats::getEnvironmentVariable ("DEMO_BPM", "96").getDoubleValue() * sr;
                        double at = 0;
                        for (auto tok : StringArray::fromTokens (SystemStats::getEnvironmentVariable ("DEMO_SEQ", ""), " ", ""))
                        {
                            const double len = tok.fromFirstOccurrenceOf (":", false, false).getDoubleValue() * beat;
                            if (! tok.startsWith ("r"))   // "62:1" is one note, "62+65+69:4" a chord
                                for (auto pitch : StringArray::fromTokens (tok.upToFirstOccurrenceOf (":", false, false), "+", ""))
                                { seq.push_back ({ (int) at, pitch.getIntValue() }); seq.push_back ({ (int) (at + len * 0.92), -pitch.getIntValue() }); }
                            at += len;
                        }
                    }
                    for (auto& [st, pt] : seq) if (st == t && t < notesEnd + (int) sr) m.addEvent (pt > 0 ? MidiMessage::noteOn (1, pt, (uint8) 100) : MidiMessage::noteOff (1, -pt), i);
                }
                else if (notesKind == "bells")
                {
                    // a rolling arpeggio that climbs and falls through Am - F - C - G, single notes (Prism rings them into each other),
                    // accents on the beat, and a high note left to ring at the end
                    static const int arp[4][8] { { 57, 64, 69, 71, 72, 76, 72, 71 }, { 53, 60, 65, 67, 69, 72, 69, 67 },
                                                 { 55, 60, 64, 67, 72, 74, 76, 74 }, { 55, 59, 62, 67, 71, 74, 79, 83 } };
                    const int len = (int) (sr * 0.28), step = t / len, bar = (step / 8) % 4, k = step % 8;
                    if (t % len == 0)
                    {
                        if (heldSimple >= 0) m.addEvent (MidiMessage::noteOff (1, heldSimple), i);
                        heldSimple = -1;
                        if (t < notesEnd - len) { heldSimple = arp[bar][k] + (step >= 16 ? 12 : 0) * (k >= 4 ? 1 : 0);
                            m.addEvent (MidiMessage::noteOn (1, heldSimple, (uint8) (k == 0 ? 118 : k == 4 ? 104 : 70 + (k * 7) % 24)), i); }
                        else if (t < notesEnd) { heldSimple = 88; m.addEvent (MidiMessage::noteOn (1, 88, (uint8) 100), i); }
                    }
                }
                else if (notesKind == "melody")
                {
                    const int len = (int) (sr * 0.5), step = t / len;
                    const bool last = step >= 17;   // the last note rings
                    if (t % len == 0 && step <= 17) { if (heldSimple >= 0) m.addEvent (MidiMessage::noteOff (1, heldSimple), i);
                                        heldSimple = t < notesEnd ? simpleMel[step % 18] : -1;
                                        if (heldSimple >= 0) m.addEvent (MidiMessage::noteOn (1, heldSimple, (uint8) (step % 4 == 0 ? 108 : step % 2 == 0 ? 92 : 80)), i); }
                    if (! last && t % len == (int) (sr * 0.47) && heldSimple >= 0) { m.addEvent (MidiMessage::noteOff (1, heldSimple), i); heldSimple = -1; }
                }
                else
                {
                    const int len = (int) (sr * 2.25), c = (t / len) % 4;
                    if (t % len == 0)
                    {
                        if (lastPad >= 0) { if (notesKind == "big") for (int k : big[lastPad]) m.addEvent (MidiMessage::noteOff (1, k), i);
                                            else if (notesKind == "pad") for (int k : pads[lastPad]) m.addEvent (MidiMessage::noteOff (1, k), i); else m.addEvent (MidiMessage::noteOff (1, padRoots[lastPad]), i); }
                        lastPad = t < notesEnd ? c : -1;
                        if (lastPad >= 0) { if (notesKind == "big") for (int j = 0; j < 8; ++j) m.addEvent (MidiMessage::noteOn (1, big[c][j], (uint8) (j < 2 ? 110 : 96)), i);
                                            else if (notesKind == "pad") for (int k : pads[c]) m.addEvent (MidiMessage::noteOn (1, k, (uint8) 80), i); else m.addEvent (MidiMessage::noteOn (1, padRoots[c], (uint8) 90), i); }
                    }
                }
                if (t == notesEnd) m.addEvent (MidiMessage::allNotesOff (1), i);
            }
        if (mode == "bass")
            for (int i = 0; i < n; ++i)
            {
                const int t = pos + i, eighth = (int) (sr * 0.25), gate = (int) (sr * 0.2);
                if (t % eighth == 0)
                {
                    const int step = (t / eighth) % 16, c = (t / (int) (2.0 * sr)) % 4;
                    // legato: the new note starts before the old one ends, so the synth glides on instead of restarting (no click)
                    const int prevBass = heldBass;
                    heldBass = (t < notesEnd && line[step] >= 0) ? roots[c] + line[step] : -1;
                    if (heldBass >= 0 && heldBass != prevBass) m.addEvent (MidiMessage::noteOn (1, heldBass, (uint8) (step % 4 == 0 ? 120 : 95)), i);
                    if (prevBass >= 0 && prevBass != heldBass) m.addEvent (MidiMessage::noteOff (1, prevBass), jmin (n - 1, i + 1));
                }
                (void) gate;
            }
        if (mode == "jazz")
            for (int i = 0; i < n; ++i)
            {
                // Charleston: a stab on 1 (short) and on the "and" of 2 (held), every bar of 2 s
                const int t = pos + i, bar = (int) (2.0 * sr), c = (t / bar) % 4, in = t % bar;
                const int hit1 = 0, off1 = (int) (sr * 0.3), hit2 = (int) (sr * 0.75), off2 = (int) (sr * 1.85);
                if ((in == hit1 || in == hit2) && t < notesEnd) { for (int k : jazz[c]) m.addEvent (MidiMessage::noteOn (1, k, (uint8) (in == hit1 ? 100 : 82)), i); heldJazz.assign (jazz[c], jazz[c] + 4); }
                if (in == off1 || in == off2) { for (int k : heldJazz) m.addEvent (MidiMessage::noteOff (1, k), i); heldJazz.clear(); }
            }
        // DEMO_PRESSURE=1: aftertouch rises from 0 to full over the render (tests the instruments' aftertouch)
        if (SystemStats::getEnvironmentVariable ("DEMO_PRESSURE", "") == "1")
            m.addEvent (MidiMessage::channelPressureChange (1, jlimit (0, 127, (int) (127.0 * pos / jmax (1.0, (double) notesEnd)))), 0);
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
    mix.applyGainRamp (0, total - (int) sr, (int) sr, 1.0f, 0.0f);     // the last second (works for any DEMO_SECONDS)
    mix.applyGainRamp (1, total - (int) sr, (int) sr, 1.0f, 0.0f);
    const float peak = mix.getMagnitude (0, total);
    std::cout << "RAWPEAK " << juce::Decibels::gainToDecibels (peak) << "\n";
    if (peak > 1.0e-4f) mix.applyGain (0.89f / peak);
    out.deleteFile();
    WavAudioFormat wav;
    if (auto os = out.createOutputStream())
        if (std::unique_ptr<AudioFormatWriter> w { wav.createWriterFor (os.release(), sr, 2, 16, {}, 0) }) w->writeFromAudioSampleBuffer (mix, 0, total);
    std::cout << out.getFileName() << "  peak before levelling " << peak << (peak < 1.0e-4f ? "  SILENT" : "") << "\n";
    return peak < 1.0e-4f ? 2 : 0;
}
