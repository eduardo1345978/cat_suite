// Pinball-Cat's check: the balls play notes of the scale (or of the held chord), on the 1/16 grid when quantized,
// the same every time (the physics is exact), the flippers keep the game going, every sound and preset is safe,
// higher bumpers play higher notes, the table and its edits come back with the state.
#include "PluginProcessor.h"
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

static std::unique_ptr<PinballCatProcessor> make (int preset = 0)
{
    auto p = std::make_unique<PinballCatProcessor>();
    p->setPlayConfigDetails (0, 2, sr, block);
    p->applyPreset (preset);
    p->prepareToPlay (sr, block);
    return p;
}

static void set (PinballCatProcessor& p, const String& id, float v) { auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); }

struct Run { std::vector<std::pair<double, int>> notes; float peak = 0; bool finite = true; std::vector<int> aliveAt; };

static Run run (PinballCatProcessor& p, double seconds, std::vector<int> holdNotes = {}, double from = 0.0)
{
    Run r;
    AudioBuffer<float> buf (2, block);
    Head head;
    p.setPlayHead (&head);
    for (int pos = 0; pos < (int) (seconds * sr); pos += block)
    {
        head.ppq = from * 2.0 + pos / sr * 2.0;
        MidiBuffer midi;
        if (pos == 0) for (int n : holdNotes) midi.addEvent (MidiMessage::noteOn (1, n, (uint8) 100), 0);
        p.processBlock (buf, midi);
        for (const auto m : midi) if (m.getMessage().isNoteOn()) r.notes.push_back ({ from + (pos + m.samplePosition) / sr, m.getMessage().getNoteNumber() });
        for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) { const float x = buf.getSample (c, i); r.finite = r.finite && std::isfinite (x); r.peak = jmax (r.peak, std::abs (x)); }
        if (pos % (int) sr < block) { int a = 0; for (auto& b : p.engine.ballView) a += b.alive.load() ? 1 : 0; r.aliveAt.push_back (a); }
    }
    p.setPlayHead (nullptr);
    return r;
}

int main()
{
    ScopedJuceInitialiser_GUI gui;

    // PINBALL_WAV=<file> [PINBALL_PRESET=n]: 20 s of a preset into a WAV (to listen to) and stop
    if (auto wav = SystemStats::getEnvironmentVariable ("PINBALL_WAV", {}); wav.isNotEmpty())
    {
        auto p = make (SystemStats::getEnvironmentVariable ("PINBALL_PRESET", "0").getIntValue());
        File f (wav); f.deleteFile();
        WavAudioFormat fmt;
        std::unique_ptr<AudioFormatWriter> w (fmt.createWriterFor (f.createOutputStream().release(), sr, 2, 16, {}, 0));
        AudioBuffer<float> buf (2, block);
        Head head; p->setPlayHead (&head);
        MidiBuffer held;
        for (int pos = 0; pos < (int) (20.0 * sr); pos += block)
        {
            head.ppq = pos / sr * 2.0;
            MidiBuffer midi;
            if (pos == 0 && p->getCurrentProgram() == 11) for (int n : { 57, 60, 64 }) midi.addEvent (MidiMessage::noteOn (1, n, (uint8) 100), 0);
            p->processBlock (buf, midi);
            w->writeFromAudioSampleBuffer (buf, 0, block);
        }
        p->setPlayHead (nullptr);
        return 0;
    }

    {   // the notes: of C major pentatonic, on the 1/16 grid
        auto p = make (0);      // Arcade Night: pentatonic, quantize 1/16
        const auto r = run (*p, 12.0);
        bool inScale = true, onGrid = true;
        for (auto& [t, n] : r.notes)
        {
            const int pc = n % 12;
            inScale = inScale && (pc == 0 || pc == 2 || pc == 4 || pc == 7 || pc == 9);
            const double sixteenths = t * 8.0;
            onGrid = onGrid && std::abs (sixteenths - std::round (sixteenths)) * (sr / 8.0) <= 1.5;
        }
        check (r.notes.size() > 20, "the balls play notes: " + String ((int) r.notes.size()) + " in 12 s");
        check (inScale, "every note is in C major pentatonic");
        check (onGrid, "QUANTIZE 1/16: every note on the grid");
        check (r.finite && r.peak > 0.02f && r.peak <= 1.0f, "it sounds, safely (peak " + String (r.peak, 2) + ")");
        int lastHalf = 0; for (auto& n : r.notes) lastHalf += n.first > 6.0 ? 1 : 0;
        check (lastHalf > 8 && r.aliveAt.back() >= 1, "the flippers keep the game going (" + String (lastHalf) + " notes in the 2nd half)");
    }
    {   // free timing when quantize is off
        auto p = make (0);
        set (*p, "quantize", 0.0f);
        const auto r = run (*p, 8.0);
        int off = 0;
        for (auto& [t, n] : r.notes) off += std::abs (t * 8.0 - std::round (t * 8.0)) * (sr / 8.0) > 50.0 ? 1 : 0;
        check (off > 3, "QUANTIZE off: the balls' own timing (" + String (off) + " notes off the grid)");
    }
    {   // exactly the same every time
        auto a = make (0), b = make (0);
        const auto ra = run (*a, 6.0), rb = run (*b, 6.0);
        check (ra.notes == rb.notes && ! ra.notes.empty(), "the same table plays exactly the same (" + String ((int) ra.notes.size()) + " notes)");
    }
    {   // CHORD FOLLOW: hold C E G - every note is C, E or G
        auto p = make (11);
        const auto r = run (*p, 8.0, { 60, 64, 67 });
        bool ok = ! r.notes.empty();
        for (auto& [t, n] : r.notes) ok = ok && (n % 12 == 0 || n % 12 == 4 || n % 12 == 7);
        check (ok, "CHORD FOLLOW: holding C E G, the bumpers play only C, E, G (" + String ((int) r.notes.size()) + " notes)");
    }
    {   // higher bumpers, higher notes
        auto p = make (0);
        const auto s = p->settings();
        bool rising = true;
        int last = -1;
        for (float y = 1.3f; y > 0.1f; y -= 0.1f) { const int n = p->engine.noteForHeight (y, s, {}); rising = rising && n >= last; last = n; }
        check (rising && p->engine.noteForHeight (0.15f, s, {}) - p->engine.noteForHeight (1.3f, s, {}) >= 12, "a higher bumper plays a higher note (over 1+ octave)");
    }
    for (int snd = 0; snd < 5; ++snd)
    {
        auto p = make (0);
        set (*p, "sound", (float) snd);
        const auto r = run (*p, 5.0);
        check (r.finite && r.peak > 0.02f && r.peak <= 1.0f, "sound " + pinball::soundNames()[snd] + " (peak " + String (r.peak, 2) + ")");
    }
    for (int i = 0; i < (int) PinballCatProcessor::presets().size(); ++i)
    {
        auto p = make (i);
        const auto r = run (*p, 8.0, i == 11 ? std::vector<int> { 57, 60, 64 } : std::vector<int> {});
        check (r.finite && r.peak > 0.02f && r.peak <= 1.0f && r.notes.size() >= 4,
               String ("preset ") + PinballCatProcessor::presets()[(size_t) i].name + " (" + String ((int) r.notes.size()) + " notes, peak " + String (r.peak, 2) + ")");
    }
    {   // the table: the layout changes the bumpers, and your edits come back with the state
        auto p = make (0);
        set (*p, "layout", 5.0f);
        int on = 0; for (auto& b : p->engine.bumpers) on += b.on.load() ? 1 : 0;
        check (on == 20, "TABLE Rain: 20 bumpers (" + String (on) + ")");
        set (*p, "layout", 0.0f);
        p->engine.bumpers[0].x = 0.123f; p->engine.bumpers[0].y = 0.456f;
        p->engine.bumpers[9].on = true; p->engine.bumpers[9].x = 0.7f; p->engine.bumpers[9].y = 0.4f; p->engine.bumpers[9].r = 0.05f;
        MemoryBlock mb; p->getStateInformation (mb);
        auto q = make (3);
        q->setStateInformation (mb.getData(), (int) mb.getSize());
        int qOn = 0; for (auto& b : q->engine.bumpers) qOn += b.on.load() ? 1 : 0;
        check (std::abs (q->engine.bumpers[0].x.load() - 0.123f) < 0.001f && std::abs (q->engine.bumpers[0].y.load() - 0.456f) < 0.001f && qOn == 9,
               "your moved and added bumpers come back with the state (" + String (qOn) + " bumpers)");
    }

    std::printf ("\n%s\n", failures == 0 ? "ALL PINBALL CHECKS PASSED" : (String (failures) + " FAILED").toRawUTF8());
    return failures == 0 ? 0 : 1;
}
